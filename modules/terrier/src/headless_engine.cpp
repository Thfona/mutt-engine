#include "mutt/terrier/headless_engine.h"

#include <filesystem>
#include <format>
#include <stdexcept>

namespace mutt::terrier {
namespace {

using namespace newfoundland;

[[noreturn]] void failAssertion(const basenji::AssertInfo& info) {
    throw std::logic_error(std::format("{}:{}: assertion failed: {} {}", info.file, info.line, info.condition,
                                       info.message));
}

template <class T>
T orThrow(Result<T> result) {
    if (!result) {
        throw std::runtime_error(result.error().text());
    }
    if constexpr (!std::is_void_v<T>) {
        return std::move(result).value();
    }
}

}  // namespace

HeadlessEngine::HeadlessEngine(HeadlessOptions options) : folder_(options.projectFolder) {
    basenji::setMainThread();
    basenji::setAssertHandler(failAssertion);
    beagle::logger().addSink(log_);
    const FileSystem& files = platform_->files();

    temporary_ = (std::filesystem::temp_directory_path() / ("mutt-headless-" + Id64::random().toString())).generic_string();
    orThrow(files.createFolder(temporary_ + "/user"));
    if (!options.copyOf.empty()) {
        folder_ = temporary_ + "/project";
        std::filesystem::copy(options.copyOf, folder_, std::filesystem::copy_options::recursive);
    } else if (folder_.empty()) {
        folder_ = temporary_ + "/project";
        options.files.try_emplace("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test"})");
        for (const auto& [name, text] : options.files) {
            const std::string path = joinPath(folder_, name);
            orThrow(files.createFolder(path.substr(0, path.rfind('/'))));
            orThrow(files.writeAtomic(path, text));
        }
    }

    EngineOptions engineOptions;
    const std::string archive = joinPath(folder_, labrador::Archive::fileName);
    engineOptions.project = orThrow(files.isFile(archive) ? loadPackedProject(files, archive) : loadProject(files, folder_));
    engineOptions.userFolder = options.userFolder.empty() ? temporary_ + "/user" : options.userFolder;
    // Tests write their files just before, so there is never a saved index, not even in a release build.
    engineOptions.indexSource = labrador::IndexSource::Scan;
    engineOptions.gpu = options.gpu;
    engineOptions.workers = options.workers;
    engineOptions.modules = std::move(options.modules);
    engine_ = orThrow(Engine::create(*platform_, std::move(engineOptions)));
    world_ = engine_->createWorld();
}

HeadlessEngine::~HeadlessEngine() {
    // Throwing from a destructor would hide the reason why a test failed.
    basenji::setAssertHandler(nullptr);
    world_.reset();
    engine_.reset();
    beagle::logger().removeSink(log_.get());
    std::error_code ignored;
    std::filesystem::remove_all(temporary_, ignored);
}

corgi::World& HeadlessEngine::loadScene(const std::string& path) {
    orThrow(world_->loadScene(path));
    return *world_;
}

void HeadlessEngine::run(int frames, double secondsPerFrame) {
    for (int i = 0; i < frames; ++i) {
        platform_->advance(static_cast<std::uint64_t>(secondsPerFrame * 1e9));
        quit_ = engine_->loop().runFrame(*world_, secondsPerFrame).quit;
    }
}

void HeadlessEngine::setPressed(std::string_view input, bool pressed) {
    const std::size_t colon = input.find(':');
    const std::string_view device = input.substr(0, colon);
    const std::string_view name = colon == std::string_view::npos ? "" : input.substr(colon + 1);
    if (device == "key") {
        if (const auto key = findKey(name)) {
            platform_->push(KeyEvent{*key, pressed});
            return;
        }
    } else if (device == "mouse") {
        if (const auto button = findMouseButton(name)) {
            platform_->push(MouseButtonEvent{*button, pressed});
            return;
        }
    } else if (device == "pad") {
        if (const auto button = findGamepadButton(name)) {
            platform_->push(GamepadButtonEvent{1, *button, pressed});
            return;
        }
        if (const auto axis = findGamepadAxis(name)) {
            platform_->push(GamepadAxisEvent{1, *axis, pressed ? 1.0f : 0.0f});
            return;
        }
    }
    throw std::invalid_argument(std::format("there is no input called \"{}\"", input));
}

}  // namespace mutt::terrier
