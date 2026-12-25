#include "running_game.h"

#include <format>
#include <utility>

#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/husky/script.h"
#include "mutt/husky/script_service.h"
#include "mutt/newfoundland/keys.h"
#include "picture.h"

namespace mutt::kelpie {
namespace {

using namespace newfoundland;

// The gamepad of an input such as "pad:South", which is the first one, or "pad2:South".
std::optional<GamepadId> gamepadOf(std::string_view device) {
    if (device == "pad") {
        return 1;
    }
    if (device.size() == 4 && device.starts_with("pad") && device[3] >= '1' && device[3] <= '8') {
        return static_cast<GamepadId>(device[3] - '0');
    }
    return std::nullopt;
}

// What happens when an input such as "key:Space" is pressed or released.
Result<PlatformEvent> eventOf(const std::string& input, bool pressed) {
    const std::size_t colon = input.find(':');
    const std::string device = input.substr(0, colon);
    const std::string name = colon == std::string::npos ? "" : input.substr(colon + 1);
    if (device == "key") {
        if (const auto key = findKey(name)) {
            return PlatformEvent(KeyEvent{*key, pressed});
        }
    } else if (device == "mouse") {
        if (name == "WheelUp" || name == "WheelDown") {
            return PlatformEvent(MouseWheelEvent{{0.0f, name == "WheelUp" ? 1.0f : -1.0f}});
        }
        if (const auto button = findMouseButton(name)) {
            return PlatformEvent(MouseButtonEvent{*button, pressed});
        }
    } else if (const auto pad = gamepadOf(device)) {
        if (const auto button = findGamepadButton(name)) {
            return PlatformEvent(GamepadButtonEvent{*pad, *button, pressed});
        }
        // A stick goes all the way to the right or up, or with a minus to the left or down.
        const bool isNegative = name.starts_with('-');
        if (const auto axis = findGamepadAxis(isNegative ? name.substr(1) : name)) {
            const float value = isNegative ? -1.0f : 1.0f;
            return PlatformEvent(GamepadAxisEvent{*pad, *axis, pressed ? value : 0.0f});
        }
    }
    return Error(ErrorCode::NotFound,
                 std::format("there is no input \"{}\". Inputs look like key:Space, mouse:Left, pad:South, "
                             "pad:LeftStickX, or pad:-LeftStickX. pad2:South is that of the second gamepad",
                             input));
}

}  // namespace

Result<std::unique_ptr<RunningGame>> RunningGame::start(const WorkspaceOptions& options, dalmatian::GpuDevice* gpu,
                                                        std::string name, const GameStart& how) {
    std::unique_ptr<RunningGame> game(new RunningGame());
    game->name_ = std::move(name);
    game->size_ = how.size;
    const FileSystem& files = game->platform_->files();

    EngineOptions engine;
    MUTT_TRY_ASSIGN(engine.project, loadProject(files, options.folder));
    const std::string scene = how.scene.empty() ? engine.project.startScene : how.scene;
    if (scene.empty()) {
        return Error(ErrorCode::InvalidArgument, "the project has no first scene. Say which one to run");
    }
    engine.gpu = gpu;
    engine.userFolder = userFolderOf(options);
    if (!how.keepSaves) {
        MUTT_TRY(files.removeAll(engine.userFolder));
    }
    MUTT_TRY(files.createFolder(engine.userFolder));
    // Whoever opened the project has already made what is missing.
    engine.indexSource = labrador::IndexSource::View;
    // Without threads, background work always takes the same number of frames.
    engine.workers = 0;
    engine.scriptTimeLimit = options.scriptTimeLimit;
    if (options.modules) {
        engine.modules = options.modules();
    }
    MUTT_TRY_ASSIGN(engine.window, game->platform_->createWindow(
                                       {.title = engine.project.name, .width = how.size.width, .height = how.size.height}));
    MUTT_TRY_ASSIGN(game->engine_, Engine::create(*game->platform_, std::move(engine)));

    game->objects_ = std::make_unique<shepherd::SceneObjects>(game->engine_->createWorld(corgi::WorldMode::Play));
    corgi::World& world = game->objects_->world();
    auto& rendering = *world.service<dalmatian::RenderingService>();
    MUTT_TRY_ASSIGN(game->texture_, rendering.renderer().gpu().createTexture({.size = how.size, .target = true}));
    rendering.setTarget(dalmatian::RenderTarget{game->texture_, how.size, dalmatian::TextureFormat::Rgba8});
    MUTT_TRY(world.loadScene(scene));
    game->runFrame();
    return game;
}

RunningGame::~RunningGame() {
    if (objects_ && texture_ != dalmatian::TextureId::None) {
        objects_->world().service<dalmatian::RenderingService>()->renderer().gpu().destroyTexture(texture_);
    }
    objects_.reset();
    engine_.reset();
}

Result<void> RunningGame::checkInput(const std::string& input) {
    MUTT_TRY(eventOf(input, true));
    return {};
}

void RunningGame::setPressed(const std::string& input, bool pressed) {
    const auto event = eventOf(input, pressed);
    MUTT_ASSERT_MSG(event.ok(), "the input was not checked");
    if (std::holds_alternative<MouseWheelEvent>(*event)) {
        // The wheel cannot be held.
        if (pressed) {
            platform_->push(*event);
        }
        return;
    }
    if (held_.contains(input) == pressed) {
        return;
    }
    if (const auto pad = gamepadOf(std::string_view(input).substr(0, input.find(':')))) {
        // The ones before it as well, so that the engine gives them the same numbers.
        while (gamepads_ < *pad) {
            platform_->push(GamepadConnectedEvent{++gamepads_, "Gamepad"});
        }
    }
    platform_->push(*event);
    if (pressed) {
        held_.insert(input);
    } else {
        held_.erase(input);
    }
}

void RunningGame::movePointer(Vec2 position) {
    platform_->push(MouseMoveEvent{position, position - pointer_});
    pointer_ = position;
}

bool RunningGame::type(const std::string& text) {
    if (!platform_->textInput()) {
        return false;
    }
    platform_->push(TextInputEvent{text});
    return true;
}

void RunningGame::takeChanges() {
    std::vector<std::string> scripts;
    for (const std::string& path : engine_->assets().refresh().loaded) {
        if (engine_->assets().typeOf(path) == husky::ScriptAsset::assetTypeName) {
            scripts.push_back(path);
        }
    }
    if (!scripts.empty()) {
        objects_->world().service<husky::ScriptService>()->reload(scripts);
    }
}

bool RunningGame::runFrame() {
    if (hasEnded_) {
        return false;
    }
    dalmatian::GpuDevice& gpu = objects_->world().service<dalmatian::RenderingService>()->renderer().gpu();
    if (const auto begun = gpu.beginFrame(); !begun) {
        MUTT_LOG_ERROR("kelpie", "{}", begun.error().text());
    }
    platform_->advance(static_cast<std::uint64_t>(secondsPerFrame * 1e9));
    hasEnded_ = engine_->loop().runFrame(objects_->world(), secondsPerFrame).quit;
    if (const auto ended = gpu.endFrame(); !ended) {
        MUTT_LOG_ERROR("kelpie", "{}", ended.error().text());
    }
    ++frames_;
    return !hasEnded_;
}

Result<std::vector<std::byte>> RunningGame::picture() {
    dalmatian::GpuDevice& gpu = objects_->world().service<dalmatian::RenderingService>()->renderer().gpu();
    return readPicture(gpu, texture_, size_);
}

}  // namespace mutt::kelpie
