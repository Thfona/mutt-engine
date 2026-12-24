#include <catch2/catch_test_macros.hpp>
#include <memory>

#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/greyhound/game_loop.h"
#include "mutt/greyhound/greyhound_module.h"
#include "mutt/greyhound/window_service.h"
#include "mutt/labrador/asset_manager.h"

using namespace mutt;
using namespace mutt::greyhound;

namespace {

struct Game {
    std::unique_ptr<newfoundland::NullPlatform> platform = newfoundland::createNullPlatform();
    newfoundland::WindowId window = *platform->createWindow({});
    collie::TypeRegistry registry;
    labrador::AssetManager assets{platform->files(), {"unused", "unused"}};
    GreyhoundModule module;
    GameLoop loop{*platform};
    std::unique_ptr<corgi::World> world;

    explicit Game(CursorMode cursor, corgi::WorldMode mode = corgi::WorldMode::Play) {
        basenji::setMainThread();
        corgi::CorgiModule core;
        core.registerTypes(registry);
        module.registerTypes(registry);
        REQUIRE(registry.finish().ok());
        REQUIRE(module.configure(collie::Value(collie::Object())).ok());
        world = std::make_unique<corgi::World>(registry, assets, mode);
        module.addSystems(*world);
        addWindow(*world, *platform, window, cursor);
    }
    WindowService& service() const { return *world->service<WindowService>(); }
    void run(double seconds) {
        for (; seconds > 0.0; seconds -= 0.125) {
            loop.runFrame(*world, 0.125);
        }
    }
};

}  // namespace

TEST_CASE("the cursor is visible or hidden as the project says, and scripts change it") {
    Game game(CursorMode::Hidden);
    game.run(0.125);
    CHECK_FALSE(game.platform->isCursorVisible());
    game.service().setCursor(CursorMode::Visible);
    game.run(0.125);
    CHECK(game.platform->isCursorVisible());
}

TEST_CASE("the cursor hides while the mouse is not used, also during a pause") {
    Game game(CursorMode::AutoHide);
    game.world->service<TimeService>()->setPaused(true);
    game.run(1.5);
    CHECK(game.platform->isCursorVisible());
    game.run(1.0);
    CHECK_FALSE(game.platform->isCursorVisible());

    game.platform->push(newfoundland::KeyEvent{newfoundland::Key::A, true});
    game.run(0.125);
    CHECK_FALSE(game.platform->isCursorVisible());
    game.platform->push(newfoundland::MouseMoveEvent{{5, 5}, {1, 0}});
    game.run(0.125);
    CHECK(game.platform->isCursorVisible());
}

TEST_CASE("a hidden cursor comes back without the focus, and when the game ends") {
    Game game(CursorMode::Hidden);
    game.run(0.125);
    game.platform->push(newfoundland::WindowFocusEvent{false});
    game.run(0.125);
    CHECK(game.platform->isCursorVisible());
    game.platform->push(newfoundland::WindowFocusEvent{true});
    game.run(0.125);
    CHECK_FALSE(game.platform->isCursorVisible());
    game.world.reset();
    CHECK(game.platform->isCursorVisible());
}

TEST_CASE("the window fills the screen and gets its title bar back") {
    Game game(CursorMode::Visible);
    CHECK_FALSE(game.service().isFullscreen());
    game.service().setFullscreen(true);
    CHECK(game.service().isFullscreen());
    CHECK(game.platform->isFullscreen(game.window));
    game.service().setFullscreen(false);
    CHECK_FALSE(game.platform->isFullscreen(game.window));
}

TEST_CASE("a world that is only edited leaves the window and the cursor alone") {
    Game game(CursorMode::Hidden, corgi::WorldMode::Edit);
    game.service().update(1.0f);
    game.service().setFullscreen(true);
    CHECK(game.platform->isCursorVisible());
    CHECK_FALSE(game.platform->isFullscreen(game.window));
}
