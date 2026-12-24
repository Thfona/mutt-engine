#include <cstdio>
#include <exception>
#include <format>
#include <string>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/bernard/export.h"
#include "mutt/engine/engine.h"
#include "mutt/newfoundland/platform.h"

// Exports a game from the command line. See docs/specs/bernard.md §2.

namespace {

using namespace mutt;

constexpr const char* usage =
    "usage: bernard --project <folder> --out <folder> [--loose] [--program <release build of the game>]";

struct Arguments {
    std::string project;
    std::string out;
    std::string program;
    bool loose = false;
};

Result<Arguments> parse(const std::vector<std::string>& given) {
    Arguments arguments;
    for (std::size_t i = 0; i < given.size(); ++i) {
        std::string* value = given[i] == "--project"   ? &arguments.project
                             : given[i] == "--out"     ? &arguments.out
                             : given[i] == "--program" ? &arguments.program
                                                       : nullptr;
        if (given[i] == "--loose") {
            arguments.loose = true;
        } else if (!value) {
            return Error(ErrorCode::InvalidArgument, std::format("unknown option {}\n{}", given[i], usage));
        } else if (++i == given.size()) {
            return Error(ErrorCode::InvalidArgument, std::format("{} needs a value\n{}", given[i - 1], usage));
        } else {
            *value = given[i];
#ifdef _WIN32
            for (char& c : *value) {
                c = c == '\\' ? '/' : c;
            }
#endif
        }
    }
    if (arguments.project.empty() || arguments.out.empty()) {
        return Error(ErrorCode::InvalidArgument, usage);
    }
    return arguments;
}

Result<void> run(const std::vector<std::string>& given) {
    MUTT_TRY_ASSIGN(Arguments arguments, parse(given));
    // The loaders of the engine decide which files are assets.
    const auto platform = newfoundland::createNullPlatform();
    const newfoundland::FileSystem& files = platform->files();
    MUTT_TRY_ASSIGN(Project project, loadProject(files, arguments.project));
    if (arguments.program.empty()) {
        if (!project.modules.empty()) {
            return Error(ErrorCode::InvalidArgument,
                         "the game has C++ code of its own, so it needs --program with the release build of its program");
        }
        MUTT_TRY_ASSIGN(arguments.program, bernard::findProgram(files, files.programFolder()));
    }
    EngineOptions options;
    options.project = std::move(project);
    options.userFolder = arguments.project;  // not used, because no game runs
    options.indexSource = labrador::IndexSource::Scan;
    MUTT_TRY_ASSIGN(const std::unique_ptr<Engine> engine, Engine::create(*platform, std::move(options)));

    MUTT_TRY_ASSIGN(bernard::ExportPlan plan, bernard::planExport(engine->assets()));
    plan.settings.archive = plan.settings.archive && !arguments.loose;
    std::string shown;
    MUTT_TRY_ASSIGN(const bernard::ExportResult result,
                    bernard::runExport(files, plan,
                                       {.folder = arguments.out,
                                        .program = arguments.program,
                                        .progress = [&](float, std::string_view step) {
                                            if (step != shown) {
                                                shown = step;
                                                MUTT_LOG_INFO("bernard", "{}", step);
                                            }
                                            return true;
                                        }}));
    for (const std::string& warning : plan.warnings) {
        MUTT_LOG_WARN("bernard", "{}", warning);
    }
    for (const std::string& path : plan.leftOut) {
        MUTT_LOG_INFO("bernard", "{} is not used, so it was left out", path);
    }
    MUTT_LOG_INFO("bernard", "\"{}\" is in {} ({:.1f} MB)", plan.name, result.program,
                  static_cast<double>(result.bytes) / 1e6);
    return {};
}

}  // namespace

int main(int count, char** arguments) {
    basenji::setMainThread();
    beagle::logger().addSink(std::make_shared<beagle::ConsoleSink>());
    try {
        if (const auto result = run({arguments + 1, arguments + count}); !result) {
            MUTT_LOG_ERROR("bernard", "{}", result.error().text());
            return 1;
        }
    } catch (const std::exception& error) {
        MUTT_LOG_ERROR("bernard", "the export stopped: {}", error.what());
        return 1;
    }
    return 0;
}
