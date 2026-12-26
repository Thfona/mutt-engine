#include "mutt/whippet/runner.h"

#include <charconv>
#include <chrono>
#include <format>
#include <thread>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/profiler.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/resource_report.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/engine/check.h"
#include "mutt/engine/engine.h"
#include "mutt/engine/version.h"
#include "mutt/engine/window_settings.h"
#include "mutt/greyhound/frame_limiter.h"
#include "mutt/greyhound/window_service.h"
#include "mutt/labrador/archive.h"
#include "mutt/newfoundland/process.h"

namespace mutt::whippet {
namespace {

constexpr const char* usage =
    "usage: whippet --project <folder> [--scene <path>] [--headless] [--frames <n>] [--build-index] [--check] "
    "[--gpu d3d12|vulkan] [--log-level debug|info|warning|error] [--profile <frames> <file>] "
    "[--resource-report <file>]";

Error invalid(std::string text) { return Error(ErrorCode::InvalidArgument, std::move(text)); }

Result<int> frameCount(const std::string& option, const std::string& text) {
    int frames = 0;
    const auto [end, code] = std::from_chars(text.data(), text.data() + text.size(), frames);
    if (code != std::errc() || end != text.data() + text.size() || frames < 1) {
        return invalid(std::format("{} needs a whole number greater than zero, not \"{}\"", option, text));
    }
    return frames;
}

struct Failure {
    int code = InvalidStart;
    Error error;
};

// Everything between starting the platform and leaving the loop.
class Runner {
public:
    Runner(const Arguments& arguments, bool besideGame, Host host)
        : arguments_(arguments), besideGame_(besideGame), host_(std::move(host)) {}

    int run() {
        const std::optional<Failure> failure = start();
        int code = failure ? failure->code : Success;
        if (failure) {
            MUTT_LOG_ERROR("whippet", "{}", failure->error.text());
            if (platform_ && !withoutWindow()) {
                platform_->showError(title_, failure->error.text());
            }
        } else if (arguments_.check) {
            code = checkAssets();
        } else if (!arguments_.buildIndex) {
            loop();
            writeProfile();
            writeResources();
        }
        world_.reset();
        engine_.reset();
        gpu_.reset();
        if (platform_ && window_ != newfoundland::WindowId::None) {
            platform_->destroyWindow(window_);
        }
        return code;
    }

private:
    bool withoutWindow() const { return arguments_.headless || arguments_.buildIndex || arguments_.check; }
    // Any folder will do for the player's data then, because no game runs.
    bool withoutGame() const { return arguments_.buildIndex || arguments_.check; }

    std::optional<Failure> start() {
        if (withoutWindow()) {
            platform_ = newfoundland::createNullPlatform();
        } else if (auto platform = newfoundland::createSdlPlatform()) {
            platform_ = std::move(platform).value();
        } else {
            return Failure{NoDisplay, std::move(platform).error()};
        }

        // An exported game has its assets in one file.
        const newfoundland::FileSystem& files = platform_->files();
        const std::string archive = newfoundland::joinPath(arguments_.project, labrador::Archive::fileName);
        auto project = files.isFile(archive) ? loadPackedProject(files, archive) : loadProject(files, arguments_.project);
        if (!project) {
            return Failure{InvalidStart, std::move(project).error()};
        }
        title_ = project->name;
        // Read in every mode, and before the window opens, because the project is wrong then, and not the display.
        const auto window = readWindowSettings(*project);
        if (!window) {
            return Failure{InvalidStart, Error(window.error())};
        }
        const std::string scene = arguments_.scene.empty() ? project->startScene : arguments_.scene;
        if (scene.empty() && !arguments_.buildIndex) {
            return Failure{InvalidStart, invalid("the project has no startScene, and --scene was not given")};
        }

        EngineOptions options;
        options.modules = std::move(host_.modules);
        options.userFolder = host_.userFolder;
        if (arguments_.buildIndex) {
            options.indexSource = labrador::IndexSource::Scan;
        } else if (besideGame_ && files.isFile(newfoundland::joinPath(arguments_.project,
                                                                       labrador::AssetIndex::relativePath))) {
            // The folder of an exported game stays as it is, in every build type.
            options.indexSource = labrador::IndexSource::Saved;
        }
        if (withoutGame()) {
            options.userFolder = arguments_.project;
        } else if (auto opened = openLog(*project, options.userFolder); !opened) {
            return Failure{InvalidStart, std::move(opened).error()};
        }
        if (!withoutWindow()) {
            if (auto opened = openWindow(*window); !opened) {
                return Failure{NoDisplay, std::move(opened).error()};
            }
            options.gpu = gpu_.get();
            options.window = window_;
        }

        options.project = std::move(project).value();
        auto engine = Engine::create(*platform_, std::move(options));
        if (!engine) {
            return Failure{InvalidStart, std::move(engine).error()};
        }
        engine_ = std::move(engine).value();
        if (arguments_.buildIndex) {
            MUTT_LOG_INFO("whippet", "the asset index of \"{}\" is ready", title_);
            return std::nullopt;
        }

        world_ = engine_->createWorld();
        if (auto loaded = world_->loadScene(scene); !loaded) {
            return Failure{NoScene, std::move(loaded).error().withContext("the first scene did not load")};
        }
        return std::nullopt;
    }

    int checkAssets() {
        const AssetCheck check = mutt::checkAssets(*engine_);
        if (check.failed > 0) {
            MUTT_LOG_ERROR("whippet", "{} of {} asset(s) have mistakes", check.failed, check.checked);
            return BadAssets;
        }
        MUTT_LOG_INFO("whippet", "all {} asset(s) of \"{}\" load", check.checked, title_);
        return Success;
    }

    Result<void> openLog(const Project& project, std::string& userFolder) {
        const newfoundland::FileSystem& files = platform_->files();
        if (userFolder.empty()) {
            MUTT_TRY_ASSIGN(userFolder, files.userDataFolder(project.dataFolderName()));
        }
        const std::string folder = newfoundland::joinPath(userFolder, "logs");
        auto opened = files.createFolder(folder);
        if (opened) {
            opened = beagle::logger().openFile(newfoundland::joinPath(folder, "game.log"));
        }
        if (!opened) {
            // Players can live without a log, but not without the game.
            MUTT_LOG_WARN("whippet", "the game runs without a log file: {}", opened.error().text());
        }
        MUTT_LOG_INFO("whippet", "Mutt {}", engineVersion());
        return {};
    }

    Result<void> openWindow(const WindowSettings& settings) {
        MUTT_TRY_ASSIGN(window_, platform_->createWindow({.title = settings.title,
                                                          .width = settings.width,
                                                          .height = settings.height,
                                                          .resizable = settings.resizable,
                                                          .fullscreen = settings.fullscreen}));
        MUTT_TRY_ASSIGN(gpu_, dalmatian::createGpuDevice(
                                  *platform_, window_, {.backend = arguments_.gpu, .verticalSync = settings.vsync}));
        return {};
    }

    void write(const std::string& file, std::string_view text, const char* what) {
        if (const auto written = platform_->files().writeAtomic(file, text); !written) {
            MUTT_LOG_ERROR("whippet", "the {} was not saved: {}", what, written.error().text());
        } else {
            MUTT_LOG_INFO("whippet", "the {} is in {}", what, file);
        }
    }

    // As soon as the capture is complete, or with fewer frames when the game ends.
    void writeProfile() {
        if (!arguments_.profile || profileWritten_) {
            return;
        }
        profiler_.finish();
        profileWritten_ = true;
        write(arguments_.profile->file, beagle::chromeTrace(profiler_.capture()), "capture");
    }

    void writeResources() {
        if (arguments_.resourceReport.empty()) {
            return;
        }
        const corgi::ReportedWorld worlds[] = {{world_.get()}};
        const auto text = collie::write(corgi::toValue(corgi::resourceReport(engine_->assets(), worlds)));
        if (!text) {
            MUTT_LOG_ERROR("whippet", "the resource report was not saved: {}", text.error().text());
            return;
        }
        write(arguments_.resourceReport, *text, "resource report");
    }

    // Returns false once the game ends.
    bool runFrame(double elapsed) {
        if (arguments_.profile && !profileWritten_) {
            profiler_.nextFrame();
            if (!profiler_.isCapturing()) {
                writeProfile();
            }
        }
        const beagle::ProfilerScope recording(&profiler_);
        return !engine_->loop().runFrame(*world_, elapsed).quit;
    }

    void loop() {
        using namespace std::chrono_literals;
        constexpr double fixed = 1.0 / 60.0;
        if (arguments_.profile) {
            profiler_.start(arguments_.profile->frames);
        }
        greyhound::FrameLimiter limiter;
        const auto* window = world_->service<greyhound::WindowService>();
        std::uint64_t last = platform_->ticksNs();
        for (int frame = 0; !arguments_.frames || frame < *arguments_.frames; ++frame) {
            double elapsed = fixed;
            if (!arguments_.headless) {
                const std::uint64_t now = platform_->ticksNs();
                elapsed = static_cast<double>(now - last) * 1e-9;
                last = now;
            }
            if (!runFrame(elapsed)) {
                break;
            }
            switchDebugDrawing(*world_, platform_->events());
            beagle::logger().flushRepeated();
            if (arguments_.headless) {
                // Frames are always equally long. With a given number of them, there is no reason to wait.
                if (!arguments_.frames) {
                    std::this_thread::sleep_for(std::chrono::duration<double>(fixed));
                }
            } else {
                limiter.wait(*platform_, window->maxFps());
                const std::uint64_t used = platform_->ticksNs() - last;
                if (platform_->isMinimized(window_)) {
                    // Nothing is drawn, so that nothing waits for the display either.
                    if (used < 10'000'000) {
                        std::this_thread::sleep_for(10ms);
                    }
                } else if (gpu_->verticalSync()) {
                    limiter.waitWithoutDisplay(*platform_, used);
                }
            }
        }
    }

    const Arguments& arguments_;
    bool besideGame_;
    Host host_;
    std::string title_ = "Mutt";
    beagle::Profiler profiler_;
    bool profileWritten_ = false;
    std::unique_ptr<newfoundland::Platform> platform_;
    newfoundland::WindowId window_ = newfoundland::WindowId::None;
    std::unique_ptr<dalmatian::GpuDevice> gpu_;
    std::unique_ptr<Engine> engine_;
    std::unique_ptr<corgi::World> world_;
};

}  // namespace

Result<Arguments> parseArguments(const std::vector<std::string>& arguments, bool besideGame) {
    Arguments result;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& name = arguments[i];
        if (besideGame && name != "--gpu" && name != "--log-level" && name != "--check") {
            return invalid(std::format("{} cannot be used in the folder of a game", name));
        }
        const auto value = [&]() -> Result<std::string> {
            if (i + 1 >= arguments.size()) {
                return invalid(std::format("{} needs a value\n{}", name, usage));
            }
            return arguments[++i];
        };
        if (name == "--project") {
            MUTT_TRY_ASSIGN(result.project, value());
            // Windows allows both kinds of slash.
#ifdef _WIN32
            for (char& c : result.project) {
                c = c == '\\' ? '/' : c;
            }
#endif
        } else if (name == "--scene") {
            MUTT_TRY_ASSIGN(result.scene, value());
        } else if (name == "--headless") {
            result.headless = true;
        } else if (name == "--frames") {
            MUTT_TRY_ASSIGN(const std::string text, value());
            MUTT_TRY_ASSIGN(result.frames, frameCount(name, text));
        } else if (name == "--profile") {
            Arguments::Profile profile;
            MUTT_TRY_ASSIGN(const std::string text, value());
            MUTT_TRY_ASSIGN(profile.frames, frameCount(name, text));
            MUTT_TRY_ASSIGN(profile.file, value());
            if (!MUTT_DEV) {
                return invalid("--profile only works in development builds, because others measure nothing");
            }
            result.profile = std::move(profile);
        } else if (name == "--resource-report") {
            MUTT_TRY_ASSIGN(result.resourceReport, value());
        } else if (name == "--build-index") {
            result.buildIndex = true;
        } else if (name == "--check") {
            result.check = true;
        } else if (name == "--gpu") {
            MUTT_TRY_ASSIGN(result.gpu, value());
            if (result.gpu != "d3d12" && result.gpu != "vulkan") {
                return invalid(std::format("--gpu must be d3d12 or vulkan, not \"{}\"", result.gpu));
            }
        } else if (name == "--log-level") {
            MUTT_TRY_ASSIGN(const std::string text, value());
            result.logLevel = beagle::parseSeverity(text);
            if (!result.logLevel) {
                return invalid(std::format("\"{}\" is not a log level\n{}", text, usage));
            }
        } else {
            return invalid(std::format("unknown option {}\n{}", name, usage));
        }
    }
    return result;
}

void switchDebugDrawing(corgi::World& world, std::span<const newfoundland::PlatformEvent> events) {
    for (const newfoundland::PlatformEvent& event : events) {
        const auto* key = std::get_if<newfoundland::KeyEvent>(&event);
        if (key && key->key == newfoundland::Key::F3 && key->down && !key->repeat) {
            const bool shown = !world.debugDraw().isEnabled("physics");
            for (const char* channel : {"physics", "navigation"}) {
                world.debugDraw().setEnabled(channel, shown);
            }
        }
    }
}

int runGame(const std::vector<std::string>& arguments, Host host) {
    basenji::setMainThread();
    newfoundland::useConsoleOfParent();
    const auto console = std::make_shared<beagle::ConsoleSink>();
    beagle::logger().addSink(console);
    const newfoundland::FileSystem files;
    if (host.programFolder.empty()) {
        host.programFolder = files.programFolder();
    }
    const bool besideGame = files.isFile(newfoundland::joinPath(host.programFolder, "project.mutt")) ||
                            files.isFile(newfoundland::joinPath(host.programFolder, labrador::Archive::fileName));
    int code = InvalidStart;
    auto parsed = parseArguments(arguments, besideGame);
    if (!parsed) {
        MUTT_LOG_ERROR("whippet", "{}", parsed.error().text());
    } else {
        if (parsed->project.empty()) {
            parsed->project = host.programFolder;
        }
        if (parsed->logLevel) {
            beagle::logger().setMinimumSeverity(*parsed->logLevel);
        }
        code = Runner(*parsed, besideGame, std::move(host)).run();
    }
    beagle::logger().closeFile();
    beagle::logger().removeSink(console.get());
    return code;
}

}  // namespace mutt::whippet
