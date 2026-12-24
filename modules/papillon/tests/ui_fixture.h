#pragma once

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/dalmatian_module.h"
#include "mutt/papillon/papillon_module.h"
#include "mutt/papillon/ui_service.h"
#include "mutt/vizsla/vizsla_module.h"

namespace mutt::papillon::test {

using Catch::Approx;
using corgi::GameObject;
using corgi::Phase;
using namespace newfoundland;

// Remembers the events of the UI.
class Listener final : public corgi::Component {
public:
    std::vector<std::string>* log = nullptr;
    // Called for each click.
    std::function<void()> onClick;

protected:
    void OnCreate() override {
        gameObject().events().subscribe<Clicked>(*this, [this](const Clicked&) {
            add("clicked");
            if (onClick) {
                onClick();
            }
        });
        gameObject().events().subscribe<Hovered>(*this, [this](const Hovered&) { add("hovered"); });
        gameObject().events().subscribe<Focused>(*this, [this](const Focused&) { add("focused"); });
        gameObject().events().subscribe<TextChanged>(*this, [this](const TextChanged&) { add("changed"); });
        gameObject().events().subscribe<TextSubmitted>(*this, [this](const TextSubmitted&) { add("submitted"); });
        gameObject().events().subscribe<Cancelled>(*this, [this](const Cancelled&) { add("cancelled"); });
    }

private:
    void add(const std::string& what) { log->push_back(gameObject().name() + " " + what); }
};

struct UiOptions {
    std::string rendering = "{}";
    std::string localization = "{}";
    // Of the player.
    std::vector<std::string> languages{};
    // Of the project, with their contents.
    std::map<std::string, std::string> files{};
};

// A world with a UI in a window of 1280 x 720 pixels, without a GPU.
struct Ui {
    static constexpr const char* input = R"({"actions": {
        "fire": {"type": "button", "bindings": ["mouse:Left", "key:F"]},
        "jump": {"type": "button", "bindings": ["key:Space"]},
        "pause": {"type": "button", "bindings": ["key:Escape"]}}})";

    NullPlatform platform;
    dalmatian::NullGpuDevice gpu;
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    collie::TypeRegistry registry;
    dalmatian::DalmatianModule rendering{gpu};
    vizsla::VizslaModule controls{platform};
    PapillonModule module;
    std::string folder;
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;
    corgi::FrameTime time;
    std::vector<std::string> events;

    explicit Ui(const std::string& renderingSection) : Ui(UiOptions{.rendering = renderingSection}) {}
    explicit Ui(const UiOptions& options = {}) : module(options.languages) {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        corgi::CorgiModule core;
        core.registerTypes(registry);
        rendering.registerTypes(registry);
        controls.registerTypes(registry);
        module.registerTypes(registry);
        registry.component<Listener>("Listener").description("For tests.");
        const auto finished = registry.finish();
        INFO((finished ? std::string() : finished.error().text()));
        REQUIRE(finished.ok());
        if (!options.files.empty()) {
            const auto path = std::filesystem::temp_directory_path() / ("mutt-ui-" + basenji::Id128::random().toString());
            std::filesystem::create_directories(path);
            folder = path.generic_string();
        }
        for (const auto& [name, text] : options.files) {
            writeFile(name, text);
        }
        assets = std::make_unique<labrador::AssetManager>(platform.files(), labrador::AssetFolders{folder, {}, {}});
        rendering.registerLoaders(*assets);
        REQUIRE(rendering.configure(*collie::parse(options.rendering)).ok());
        module.registerLoaders(*assets);
        if (!folder.empty()) {
            REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        }
        REQUIRE(module.configure(*collie::parse(options.localization)).ok());
        REQUIRE(controls.configure(*collie::parse(input)).ok());
        world = std::make_unique<corgi::World>(registry, *assets);
        rendering.addSystems(*world);
        controls.addSystems(*world);
        module.addSystems(*world);
        time.delta = time.unscaledDelta = 1.0f / 60.0f;
    }
    ~Ui() {
        world.reset();
        module.shutdown();
        rendering.shutdown();
        assets.reset();
        if (!folder.empty()) {
            std::error_code ignored;
            std::filesystem::remove_all(folder, ignored);
        }
        beagle::logger().removeSink(log.get());
    }

    UiService& service() { return *world->service<UiService>(); }
    TextService& text() { return *world->service<TextService>(); }
    void writeFile(const std::string& name, const std::string& text) {
        REQUIRE(platform.files().writeAtomic(folder + "/" + name, std::string_view(text)).ok());
    }
    vizsla::InputService& controlsService() { return *world->service<vizsla::InputService>(); }

    void frame(int count = 1) {
        for (int i = 0; i < count; ++i) {
            platform.pumpEvents();
            for (const Phase phase : {Phase::Input, Phase::Start, Phase::Update, Phase::Animation, Phase::Camera,
                                      Phase::Structure, Phase::Render}) {
                world->runPhase(phase, time);
            }
        }
    }

    // --- Building ---

    Canvas& canvas(const std::string& name = "Canvas") {
        GameObject& object = *world->scene().createObject(name);
        listen(object);
        return *object.addComponent<Canvas>();
    }
    UIRect& element(const std::string& name, const corgi::Component& parent, Vec2 size = {100, 100}, Vec2 offset = {},
                    HorizontalAnchor horizontal = HorizontalAnchor::Center,
                    VerticalAnchor vertical = VerticalAnchor::Center) {
        GameObject& object = *world->scene().createObject(name);
        REQUIRE(object.setParent(&parent.gameObject(), corgi::Keep::Local).ok());
        UIRect& rect = *object.addComponent<UIRect>();
        rect.setSize(size);
        rect.setOffset(offset);
        rect.setHorizontal(horizontal);
        rect.setVertical(vertical);
        return rect;
    }
    UIButton& button(const std::string& name, const corgi::Component& parent, Vec2 offset = {}, Vec2 size = {100, 40}) {
        GameObject& object = element(name, parent, size, offset).gameObject();
        object.addComponent<UIImage>();
        listen(object);
        return *object.addComponent<UIButton>();
    }
    void listen(GameObject& object) { object.addComponent<Listener>()->log = &events; }

    // --- Asking ---

    Rect place(const corgi::Component& component) {
        const auto place = service().place(component.gameObject().handle());
        REQUIRE(place.has_value());
        return *place;
    }
    // Empty if nothing is in focus.
    std::string focused() {
        const GameObject* object = world->find(service().focused());
        return object ? object->name() : std::string();
    }
    std::vector<std::string> takeEvents() { return std::exchange(events, {}); }
    bool isDown(const char* action) { return *controlsService().isDown(action); }
    bool wasPressed(const char* action) { return *controlsService().wasPressed(action); }

    // --- Playing. Each takes a frame. ---

    void moveMouse(Vec2 position) {
        platform.push(MouseMoveEvent{.position = position});
        frame();
    }
    void mouse(bool down) {
        platform.push(MouseButtonEvent{MouseButton::Left, down});
        frame();
    }
    void key(Key key, bool down) {
        platform.push(KeyEvent{key, down});
        frame();
    }
    void tap(Key which) {
        key(which, true);
        key(which, false);
    }
    void tap(GamepadButton which) {
        platform.push(GamepadButtonEvent{1, which, true});
        frame();
        platform.push(GamepadButtonEvent{1, which, false});
        frame();
    }
};

}  // namespace mutt::papillon::test
