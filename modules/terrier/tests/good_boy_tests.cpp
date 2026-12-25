#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <optional>
#include <set>

#include "mutt/basset/audio_service.h"
#include "mutt/boxer/character_controller.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/greyhound/window_service.h"
#include "mutt/papillon/elements.h"
#include "mutt/papillon/ui_service.h"
#include "mutt/terrier/headless_engine.h"
#include "mutt/vizsla/input_service.h"

// Plays the sample game of M2 with nothing but input. See docs/specs/whippet.md §3.2.

using namespace mutt;
using namespace mutt::terrier;
using corgi::GameObject;

namespace {

struct Player {
    std::string userFolder =
        (std::filesystem::temp_directory_path() / ("mutt-good-boy-" + Id64::random().toString())).generic_string();
    std::unique_ptr<HeadlessEngine> game;

    Player() { start(); }
    ~Player() {
        game.reset();
        std::error_code ignored;
        std::filesystem::remove_all(userFolder, ignored);
    }
    // Starts the program, also a second time.
    void start() {
        game.reset();
        HeadlessOptions options;
        options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/good_boy";
        options.userFolder = userFolder;
        game = std::make_unique<HeadlessEngine>(std::move(options));
        game->loadScene("res://scenes/menu.scene");
        game->run(5);
    }
    std::string scene() const { return game->world().scene().path(); }
    GameObject* focused() const { return game->world().find(game->world().service<papillon::UiService>()->focused()); }
    void press(const std::string& input) {
        game->press(input);
        game->run(2);
        game->release(input);
        game->run(2);
    }
    // Presses this direction until the button with this name is in focus.
    void select(const std::string& name, const std::string& direction = "key:Down") {
        for (int i = 0; i < 30 && !(focused() && focused()->name() == name); ++i) {
            press(direction);
        }
        INFO(name);
        REQUIRE(focused());
        REQUIRE(focused()->name() == name);
    }
    void choose(const std::string& name) {
        select(name);
        press("key:Enter");
        game->run(3);
    }
    std::string text(const std::string& name) const {
        return game->find(name)->getComponent<papillon::UIText>()->text();
    }
    void noProblems() const {
        CHECK(game->log().errorCount() == 0);
        CHECK(game->log().warningCount() == 0);
    }
};

// Runs to the right, and jumps over whatever is in the way. Waits for platforms.
class Runner {
public:
    explicit Runner(HeadlessEngine& game) : game_(game) {}

    // Returns whether the level was completed within two minutes of the game.
    bool play() {
        const std::string level = game_.world().scene().path();
        for (int frame = 0; frame < 120 * 60; ++frame) {
            step();
            game_.run(1);
            if (game_.world().scene().path() != level) {
                hold("key:D", false);
                hold("key:Space", false);
                game_.run(3);
                return true;
            }
        }
        const Vec2 end = game_.find("Player")->transform().worldPosition();
        UNSCOPED_INFO("stuck at " << end.x << ", " << end.y);
        return false;
    }

private:
    static constexpr int spikes = 7;

    int tile(int x, int y) const { return ground_->getTile(x, y); }
    bool isGround(int x, int y) const { return tile(x, y) >= 0 && tile(x, y) != spikes; }
    bool isWall(int x, int y) const { return tile(x, y) >= 0 && tile(x, y) < 4; }
    // Whether a character can stand in this column, with its feet between these rows.
    bool canStand(int x, int lowest, int highest) const {
        for (int y = highest; y >= lowest; --y) {
            if (isGround(x, y - 1) && tile(x, y) != spikes && !isWall(x, y)) {
                return true;
            }
        }
        return false;
    }

    void step() {
        const GameObject& player = *game_.find("Player");
        ground_ = game_.find("Ground")->getComponent<dachshund::Tilemap>();
        const Vec2 at = player.transform().worldPosition();
        const auto* body = player.getComponent<boxer::CharacterController>();
        const auto [x, feet] = ground_->worldToCell(at - Vec2(0, 0.3f));
        if (!body->grounded()) {
            // Stops in the air above the last safe place.
            const bool falling = body->lastResult().velocity.y < 0;
            hold("key:D", !(falling && canStand(x, feet - 5, feet) && !canStand(x + 1, feet - 5, feet)));
            return;
        }
        hold("key:Space", false);
        const bool onTiles = canStand(x, feet - 1, feet + 1);
        if (onTiles && canStand(x + 1, feet - 1, feet + 1)) {
            hold("key:D", true);
            return;
        }
        const GameObject* near = nullptr;
        for (const GameObject* platform : game_.world().scene().findAll("Platform")) {
            const float ahead = platform->transform().worldPosition().x - at.x;
            near = onTiles && ahead > 0 && ahead < 2.3f ? platform : near;  // it may be leaving
        }
        bool reachable = false;
        for (int column = x + 1; column <= x + 4; ++column) {
            reachable = reachable || canStand(column, feet - 3, feet + 2);
        }
        if (near) {
            hold("key:D", true);  // the platform is level with the ground
        } else if (reachable) {
            hold("key:D", true);
            hold("key:Space", true);
        } else {
            hold("key:D", false);  // waits on the edge, or on the platform
        }
    }
    void hold(const std::string& input, bool wanted) {
        if (held_.contains(input) != wanted) {
            wanted ? game_.press(input) : game_.release(input);
            wanted ? static_cast<void>(held_.insert(input)) : static_cast<void>(held_.erase(input));
        }
    }

    HeadlessEngine& game_;
    const dachshund::Tilemap* ground_ = nullptr;
    std::set<std::string> held_;
};

}  // namespace

TEST_CASE("Good Boy can be completed from the menu to the ending, and remembers it after a restart") {
    Player player;
    player.press("key:Enter");  // New game is in focus, because there is nothing to go on with
    player.game->run(5);
    REQUIRE(player.scene() == "res://scenes/level1.scene");
    REQUIRE(Runner(*player.game).play());
    REQUIRE(player.scene() == "res://scenes/level2.scene");
    player.noProblems();

    player.start();
    REQUIRE(player.focused());
    CHECK(player.focused()->name() == "Continue");
    player.press("key:Enter");
    player.game->run(5);
    REQUIRE(player.scene() == "res://scenes/level2.scene");
    REQUIRE(Runner(*player.game).play());
    REQUIRE(player.scene() == "res://scenes/level3.scene");
    REQUIRE(Runner(*player.game).play());
    REQUIRE(player.scene() == "res://scenes/ending.scene");
    CHECK(player.text("Bones").starts_with("You found "));
    CHECK(player.text("Bones") != "You found 0 bones");
    player.press("key:Enter");
    player.game->run(5);
    CHECK(player.scene() == "res://scenes/menu.scene");
    player.noProblems();
}

TEST_CASE("Good Boy hides the cursor in a level, and shows it in its menus") {
    Player player;
    CHECK(player.game->platform().isCursorVisible());
    player.press("key:Enter");
    player.game->run(5);
    REQUIRE(player.scene() == "res://scenes/level1.scene");
    CHECK_FALSE(player.game->platform().isCursorVisible());
    player.press("key:Escape");
    CHECK(player.game->platform().isCursorVisible());
    player.choose("Resume");
    CHECK_FALSE(player.game->platform().isCursorVisible());
    player.press("key:Escape");
    player.choose("Menu");
    player.game->run(5);
    REQUIRE(player.scene() == "res://scenes/menu.scene");
    CHECK(player.game->platform().isCursorVisible());
    player.noProblems();
}

TEST_CASE("Good Boy keeps the volume, the screen, and the keys that the player has chosen") {
    Player player;
    const auto open = [&] {
        player.choose("Options");
        player.game->run(3);
    };
    open();
    player.press("key:Enter");  // less music
    player.press("key:Enter");
    CHECK(player.game->world().service<basset::AudioService>()->volume("music").value() == Catch::Approx(0.4));
    player.press("key:Down");
    player.press("key:Down");
    CHECK(player.focused()->name() == "Switch");
    player.press("key:Enter");
    CHECK(player.game->platform().isFullscreen(newfoundland::WindowId::None));
    const auto window = [&] { return player.game->world().service<greyhound::WindowService>(); };
    player.press("key:Down");
    player.press("key:Enter");
    CHECK_FALSE(window()->vsync());
    player.press("key:Down");
    player.press("key:Enter");
    CHECK(window()->maxFps() == 30);
    player.press("key:Enter");
    CHECK(window()->maxFps() == 60);
    for (int i = 0; i < 3; ++i) {
        player.press("key:Down");  // to the key for a jump
    }
    player.press("key:Enter");
    player.press("key:K");
    player.game->run(3);
    CHECK(player.game->world().service<vizsla::InputService>()->bindings("jump").value()[0].binding == "key:K");
    player.press("key:Escape");
    CHECK(player.focused()->name() == "Options");

    player.start();
    CHECK(player.game->platform().isFullscreen(newfoundland::WindowId::None));
    CHECK_FALSE(window()->vsync());
    CHECK(window()->maxFps() == 60);
    CHECK(player.game->world().service<basset::AudioService>()->volume("music").value() == Catch::Approx(0.4));
    CHECK(player.game->world().service<vizsla::InputService>()->bindings("jump").value()[0].binding == "key:K");
    open();
    player.choose("Reset");
    CHECK(player.game->world().service<vizsla::InputService>()->bindings("jump").value()[0].binding == "key:Space");
    player.noProblems();
}

TEST_CASE("the pause menu of Good Boy stops the level, and every button can be reached with a gamepad") {
    Player player;
    player.press("pad:South");
    player.game->run(60);
    REQUIRE(player.scene() == "res://scenes/level1.scene");
    player.press("pad:Start");
    player.game->run(5);
    REQUIRE(player.focused());
    CHECK(player.focused()->name() == "Resume");
    const Vec2 bone = player.game->find("Bone")->transform().position();
    player.game->run(30);
    CHECK(player.game->find("Bone")->transform().position() == bone);

    std::set<std::string> seen;
    for (int i = 0; i < 8; ++i) {
        seen.insert(player.focused()->name());
        player.press("pad:DPadDown");
    }
    CHECK(seen == std::set<std::string>{"Resume", "Restart", "Options", "Menu"});

    player.select("Options", "pad:DPadUp");
    player.press("pad:South");
    player.game->run(3);
    std::set<std::string> rows;
    for (const char* direction : {"pad:DPadDown", "pad:DPadRight", "pad:DPadUp"}) {
        for (int i = 0; i < 12; ++i) {
            rows.insert(player.focused()->parent()->name() + "/" + player.focused()->name());
            player.press(direction);
        }
    }
    CHECK(rows == std::set<std::string>{"Music/Less", "Music/More", "Effects/Less", "Effects/More", "Fullscreen/Switch",
                                        "Vertical sync/Switch", "Frame limit/Switch",
                                        "Left/Key", "Right/Key", "Jump/Key", "Pad jump/Key", "Panel/Reset", "Panel/Back"});
    player.press("pad:East");
    CHECK(player.focused()->name() == "Options");
    player.press("pad:East");
    player.game->run(30);
    CHECK_FALSE(player.focused());
    CHECK(player.game->find("Bone")->transform().position() != bone);
    player.noProblems();
}

TEST_CASE("spikes hurt the dog, and the level starts again without health") {
    Player player;
    player.game->loadScene("res://scenes/level1.scene");
    player.game->run(5);
    const auto stand = [&] {
        player.game->find("Player")->transform().teleport({41.5f, 3.5f});
        player.game->run(30);
    };
    const auto health = [&] { return player.game->find("Bar")->getComponent<papillon::UIImage>()->fill(); };
    CHECK(health() == Catch::Approx(1));
    stand();
    CHECK(health() == Catch::Approx(2.0 / 3));
    player.game->find("Player")->transform().teleport({41.5f, -5});
    player.game->run(5);
    CHECK(health() == Catch::Approx(1.0 / 3));
    player.game->find("Player")->transform().teleport({41.5f, -5});
    player.game->run(5);
    CHECK(health() == Catch::Approx(1));
    CHECK(player.scene() == "res://scenes/level1.scene");
    player.noProblems();
}
