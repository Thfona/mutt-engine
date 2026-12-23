#include "mutt/whippet/runner.h"

#include <charconv>
#include <chrono>
#include <format>
#include <thread>

#include "mutt/basenji/assert.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/engine/engine.h"
#include "mutt/engine/window_settings.h"

namespace mutt::whippet {
namespace {

constexpr const char* usage =
    "usage: whippet --project <folder> [--scene <path>] [--headless] [--frames <n>] [--build-index] "
    "[--gpu d3d12|vulkan] [--log-level debug|info|warning|error]";

Error invalid(std::string text) { return Error(ErrorCode::InvalidArgument, std::move(text)); }

struct Failure {
    int code = InvalidStart;
    Error error;
};

// Everything between starting the platform and leaving the loop.
class Runner {
public:
    Runner(const Arguments& arguments, Host host) : arguments_(arguments), host_(std::move(host)) {}

    int run() {
        const std::optional<Failure> failure = start();
        if (failure) {
            MUTT_LOG_ERROR("whippet", "{}", failure->error.text());
            if (platform_ && !withoutWindow()) {
                platform_->showError(title_, failure->error.text());
            }
        } else if (!arguments_.buildIndex) {
            loop();
        }
        world_.reset();
        engine_.reset();
        gpu_.reset();
        if (platform_ && window_ != newfoundland::WindowId::None) {
            platform_->destroyWindow(window_);
        }
        return failure ? failure->code : Success;
    }

private:
    bool withoutWindow() const { return arguments_.headless || arguments_.buildIndex; }

    std::optional<Failure> start() {
        if (withoutWindow()) {
            platform_ = newfoundland::createNullPlatform();
        } else if (auto platform = newfoundland::createSdlPlatform()) {
            platform_ = std::move(platform).value();
        } else {
            return Failure{NoDisplay, std::move(platform).error()};
        }

        auto project = loadProject(platform_->files(), arguments_.project);
        if (!project) {
            return Failure{InvalidStart, std::move(project).error()};
        }
        title_ = project->name;
        const std::string scene = arguments_.scene.empty() ? project->startScene : arguments_.scene;
        if (scene.empty() && !arguments_.buildIndex) {
            return Failure{InvalidStart, invalid("the project has no startScene, and --scene was not given")};
        }

        EngineOptions options;
        options.modules = std::move(host_.modules);
        options.userFolder = host_.userFolder;
        if (arguments_.buildIndex) {
            // Any folder will do, because no game runs.
            options.userFolder = arguments_.project;
            options.indexSource = labrador::IndexSource::Scan;
        } else if (auto opened = openLog(*project, options.userFolder); !opened) {
            return Failure{InvalidStart, std::move(opened).error()};
        }
        if (!withoutWindow()) {
            if (auto opened = openWindow(*project); !opened) {
                return Failure{NoDisplay, std::move(opened).error()};
            }
            options.gpu = gpu_.get();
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

    Result<void> openLog(const Project& project, std::string& userFolder) {
        const newfoundland::FileSystem& files = platform_->files();
        if (userFolder.empty()) {
            MUTT_TRY_ASSIGN(userFolder, files.userDataFolder(project.dataFolderName()));
        }
        const std::string folder = newfoundland::joinPath(userFolder, "logs");
        MUTT_TRY(files.createFolder(folder));
        return beagle::logger().openFile(newfoundland::joinPath(folder, "game.log"));
    }

    Result<void> openWindow(const Project& project) {
        MUTT_TRY_ASSIGN(const WindowSettings settings, readWindowSettings(project));
        MUTT_TRY_ASSIGN(window_, platform_->createWindow({.title = settings.title,
                                                          .width = settings.width,
                                                          .height = settings.height,
                                                          .resizable = settings.resizable,
                                                          .fullscreen = settings.fullscreen}));
        verticalSync_ = settings.vsync;
        MUTT_TRY_ASSIGN(gpu_, dalmatian::createGpuDevice(
                                  *platform_, window_, {.backend = arguments_.gpu, .verticalSync = settings.vsync}));
        return {};
    }

    void loop() {
        using namespace std::chrono_literals;
        constexpr double fixed = 1.0 / 60.0;
        std::uint64_t last = platform_->ticksNs();
        for (int frame = 0; !arguments_.frames || frame < *arguments_.frames; ++frame) {
            double elapsed = fixed;
            if (!arguments_.headless) {
                const std::uint64_t now = platform_->ticksNs();
                elapsed = static_cast<double>(now - last) * 1e-9;
                last = now;
            }
            if (engine_->loop().runFrame(*world_, elapsed).quit) {
                break;
            }
            switchDebugDrawing(*world_, platform_->events());
            beagle::logger().flushRepeated();
            if (arguments_.headless) {
                // Frames are always equally long. With a given number of them, there is no reason to wait.
                if (!arguments_.frames) {
                    std::this_thread::sleep_for(std::chrono::duration<double>(fixed));
                }
            } else if (verticalSync_ && platform_->ticksNs() - last < 1'000'000) {
                // Nothing waited for the display, for example because the window is minimized.
                std::this_thread::sleep_for(5ms);
            }
        }
    }

    const Arguments& arguments_;
    Host host_;
    std::string title_ = "Mutt";
    bool verticalSync_ = true;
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
        if (besideGame && name != "--gpu" && name != "--log-level") {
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
            int frames = 0;
            const auto [end, code] = std::from_chars(text.data(), text.data() + text.size(), frames);
            if (code != std::errc() || end != text.data() + text.size() || frames < 1) {
                return invalid(std::format("--frames needs a whole number greater than zero, not \"{}\"", text));
            }
            result.frames = frames;
        } else if (name == "--build-index") {
            result.buildIndex = true;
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
            world.debugDraw().setEnabled("physics", !world.debugDraw().isEnabled("physics"));
        }
    }
}

int runGame(const std::vector<std::string>& arguments, Host host) {
    basenji::setMainThread();
    const auto console = std::make_shared<beagle::ConsoleSink>();
    beagle::logger().addSink(console);
    const newfoundland::FileSystem files;
    if (host.programFolder.empty()) {
        host.programFolder = files.programFolder();
    }
    const bool besideGame = files.isFile(newfoundland::joinPath(host.programFolder, "project.mutt")) ||
                            files.isFile(newfoundland::joinPath(host.programFolder, "game.pack"));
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
        code = Runner(*parsed, std::move(host)).run();
    }
    beagle::logger().closeFile();
    beagle::logger().removeSink(console.get());
    return code;
}

}  // namespace mutt::whippet
