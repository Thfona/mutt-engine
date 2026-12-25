#include "mutt/shepherd/run_editor.h"

#include <chrono>
#include <format>
#include <span>
#include <thread>

#include "editor.h"
#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/engine/version.h"
#include "mutt/newfoundland/process.h"
#include "sdl_gui.h"
#include "window_icon.h"

namespace mutt::shepherd {
namespace {

constexpr const char* usage =
    "usage: shepherd [--project <folder>] [--gpu d3d12|vulkan] [--log-level debug|info|warning|error]";

struct Arguments {
    std::string project{};
    std::string gpu{};
};

Result<Arguments> parseArguments(const std::vector<std::string>& arguments) {
    const auto invalid = [](std::string text) { return Error(ErrorCode::InvalidArgument, std::move(text)); };
    Arguments result;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& name = arguments[i];
        if (name != "--project" && name != "--gpu" && name != "--log-level") {
            return invalid(std::format("unknown option {}\n{}", name, usage));
        }
        if (i + 1 >= arguments.size()) {
            return invalid(std::format("{} needs a value\n{}", name, usage));
        }
        const std::string& value = arguments[++i];
        if (name == "--project") {
            result.project = value;
#ifdef _WIN32
            for (char& c : result.project) {
                c = c == '\\' ? '/' : c;
            }
#endif
        } else if (name == "--gpu") {
            if (value != "d3d12" && value != "vulkan") {
                return invalid(std::format("--gpu must be d3d12 or vulkan, not \"{}\"", value));
            }
            result.gpu = value;
        } else {
            const auto severity = beagle::parseSeverity(value);
            if (!severity) {
                return invalid(std::format("\"{}\" is not a log level\n{}", value, usage));
            }
            beagle::logger().setMinimumSeverity(*severity);
        }
    }
    return result;
}

Result<void> run(const Arguments& arguments, EditorHost host, newfoundland::Platform& platform) {
    MUTT_TRY_ASSIGN(const std::string userFolder, platform.files().userDataFolder("Mutt Editor"));
    MUTT_TRY(platform.files().createFolder(newfoundland::joinPath(userFolder, "logs")));
    MUTT_TRY(beagle::logger().openFile(newfoundland::joinPath(userFolder, "logs/editor.log")));
    MUTT_LOG_INFO("shepherd", "Mutt {}", engineVersion());
    MUTT_TRY_ASSIGN(const auto window, platform.createWindow({.title = "Mutt",
                                                                .width = 1600,
                                                                .height = 900,
                                                                .icon = std::as_bytes(std::span(resources::window_icon))}));
    MUTT_TRY_ASSIGN(const auto gpu, dalmatian::createGpuDevice(platform, window, {.backend = arguments.gpu}));
    MUTT_TRY_ASSIGN(const auto gui, ui::SdlGui::create(&platform, window, *gpu));
    ui::Editor editor(platform, window, *gpu,
                      {.userFolder = userFolder,
                       .project = arguments.project,
                       .host = std::move(host),
                       .textures = [&](dalmatian::TextureId id) { return gui->texture(id); }});
    // An error or an exception must not cost the user their work.
    struct Guard {
        ui::Editor& editor;
        ~Guard() {
            if (!editor.isFinished()) {
                editor.keepForRecovery();
            }
        }
    } guard{editor};
    while (!editor.isFinished()) {
        const std::uint64_t start = platform.ticksNs();
        platform.pumpEvents();
        gui->beginFrame();
        ImGui::NewFrame();
        editor.update();
        ImGui::Render();

        MUTT_TRY_ASSIGN(const auto target, gpu->beginFrame());
        editor.render();
        if (target) {
            MUTT_TRY(gui->draw(*target));
        }
        MUTT_TRY(gpu->endFrame());
        beagle::logger().flushRepeated();
        if (platform.ticksNs() - start < 1'000'000) {
            // Nothing waited for the display, for example because the window is minimized.
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    return {};
}

}  // namespace

int runEditor(const std::vector<std::string>& arguments, EditorHost host) {
    basenji::setMainThread();
    newfoundland::useConsoleOfParent();
    const auto console = std::make_shared<beagle::ConsoleSink>();
    beagle::logger().addSink(console);
    int code = 0;
    const auto parsed = parseArguments(arguments);
    if (!parsed) {
        MUTT_LOG_ERROR("shepherd", "{}", parsed.error().text());
        code = 2;
    } else if (auto platform = newfoundland::createSdlPlatform(); !platform) {
        MUTT_LOG_ERROR("shepherd", "{}", platform.error().text());
        code = 3;
    } else if (const auto result = run(*parsed, std::move(host), **platform); !result) {
        MUTT_LOG_ERROR("shepherd", "{}", result.error().text());
        (*platform)->showError("Mutt", result.error().text());
        code = 1;
    }
    beagle::logger().closeFile();
    beagle::logger().removeSink(console.get());
    return code;
}

}  // namespace mutt::shepherd
