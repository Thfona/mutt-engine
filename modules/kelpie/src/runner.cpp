#include "mutt/kelpie/runner.h"

#include <cstdio>
#include <format>
#include <optional>
#include <thread>
#include <utility>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "mutt/basenji/assert.h"
#include "mutt/engine/version.h"
#include "mutt/kelpie/server.h"
#include "mutt/kelpie/tools.h"
#include "mutt/kelpie/workspace.h"

namespace mutt::kelpie {
namespace {

constexpr const char* usage =
    "usage: mutt_mcp --project <folder> [--read-only] [--gpu d3d12|vulkan|none] [--log-level debug|info|warning|error]";

constexpr const char* instructions =
    "These tools work on one project of Mutt, a 2D game engine with scenes, objects, components, and Lua scripts. Start "
    "with project_info, and read_scene for the first scene. World units are not pixels, and Y points up. The Lua API "
    "belongs to this engine alone, so look functions up with search_docs or describe_component instead of guessing them. "
    "Paths start with res://, which is the project folder.";

// Standard output belongs to the protocol.
class ErrorSink final : public beagle::LogSink {
public:
    void write(const beagle::LogMessage& message) override {
        const std::string line = beagle::formatMessage(message) + "\n";
        std::fwrite(line.data(), 1, line.size(), stderr);
        std::fflush(stderr);
    }
};

void readMessages(Inbox& inbox) {
    std::string line;
    bool isTooLong = false;
    const auto finish = [&] {
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        if (isTooLong) {
            inbox.add(std::nullopt);
        } else if (!line.empty()) {
            inbox.add(std::move(line));
        }
        line = {};
        isTooLong = false;
    };
    for (int c = std::getc(stdin); c != EOF; c = std::getc(stdin)) {
        if (c == '\n') {
            finish();
        } else if (line.size() < Server::maximumLength) {
            line += static_cast<char>(c);
        } else {
            isTooLong = true;
        }
    }
    finish();
    inbox.close();
}

bool send(std::string line) {
    line += '\n';
    return std::fwrite(line.data(), 1, line.size(), stdout) == line.size() && std::fflush(stdout) == 0;
}

}  // namespace

Result<ProgramArguments> parseArguments(const std::vector<std::string>& arguments) {
    const auto invalid = [](std::string text) { return Error(ErrorCode::InvalidArgument, std::move(text)); };
    ProgramArguments result;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& option = arguments[i];
        if (option == "--read-only") {
            result.readOnly = true;
            continue;
        }
        if (option != "--project" && option != "--gpu" && option != "--log-level") {
            return invalid("unknown option " + option);
        }
        if (i + 1 == arguments.size()) {
            return invalid(option + " needs a value");
        }
        const std::string& value = arguments[++i];
        if (option == "--project") {
            result.project = value;
        } else if (option == "--gpu") {
            if (value != "d3d12" && value != "vulkan" && value != "none") {
                return invalid("--gpu must be d3d12, vulkan, or none");
            }
            result.gpu = value;
        } else {
            const auto level = beagle::parseSeverity(value);
            if (!level) {
                return invalid("--log-level must be debug, info, warning, or error");
            }
            result.logLevel = *level;
        }
    }
    if (result.project.empty()) {
        return invalid("--project is missing");
    }
    // Paths have forward slashes everywhere in the engine.
#ifdef _WIN32
    for (char& c : result.project) {
        c = c == '\\' ? '/' : c;
    }
#endif
    while (result.project.size() > 1 && result.project.ends_with('/') && !result.project.ends_with(":/")) {
        result.project.pop_back();
    }
    return result;
}

int runServer(const std::vector<std::string>& arguments, Host host) {
    basenji::setMainThread();
    const auto sink = std::make_shared<ErrorSink>();
    beagle::logger().addSink(sink);
    const auto options = parseArguments(arguments);
    if (!options) {
        MUTT_LOG_ERROR("kelpie", "{}\n{}", options.error().text(), usage);
        beagle::logger().removeSink(sink.get());
        return 1;
    }
    beagle::logger().setMinimumSeverity(options->logLevel);
#ifdef _WIN32
    // Otherwise, line ends would change on their way.
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    Workspace workspace({.folder = options->project,
                         .readOnly = options->readOnly,
                         .gpu = options->gpu == "none" ? "" : options->gpu,
                         .withoutGpu = options->gpu == "none",
                         .modules = std::move(host.modules)});
    Server server({std::string(engineVersion()), instructions}, makeTools(workspace));
    Inbox inbox;
    std::thread reader([&inbox] { readMessages(inbox); });
    bool canSend = true;
    while (const auto message = inbox.next()) {
        const auto answer = message->text ? server.answer(*message->text) : std::optional(Server::answerTooLong());
        if (answer && canSend) {
            // If nobody listens any more, the input ends soon as well.
            canSend = send(*answer);
        }
    }
    reader.join();
    beagle::logger().removeSink(sink.get());
    return 0;
}

}  // namespace mutt::kelpie
