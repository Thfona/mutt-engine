#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <functional>
#include <set>

#include "mutt/basset/audio_service.h"
#include "mutt/beagle/log.h"
#include "mutt/bloodhound/nav_grid.h"
#include "mutt/corgi/game_object.h"
#include "mutt/papillon/elements.h"
#include "mutt/papillon/ui_service.h"
#include "mutt/terrier/headless_engine.h"

// Plays the sample game of M3 with nothing but input. See docs/specs/whippet.md §3.3.

using namespace mutt;
using namespace mutt::terrier;
using corgi::GameObject;

namespace {

float distanceBetween(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

const std::string farm = "res://scenes/farm.scene";
const std::string forest = "res://scenes/forest.scene";

struct Player {
    std::string userFolder =
        (std::filesystem::temp_directory_path() / ("mutt-night-watch-" + Id64::random().toString())).generic_string();
    std::unique_ptr<HeadlessEngine> game;

    Player() { start(); }
    ~Player() {
        game.reset();
        std::error_code ignored;
        std::filesystem::remove_all(userFolder, ignored);
    }
    // Starts the program, also a second time.
    void start() {
        held_.clear();
        game.reset();
        HeadlessOptions options;
        options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/night_watch";
        options.userFolder = userFolder;
        game = std::make_unique<HeadlessEngine>(std::move(options));
        game->loadScene("res://scenes/menu.scene");
        game->run(5);
    }

    std::string scene() const { return game->world().scene().path(); }
    GameObject* find(const std::string& name) const {
        for (const auto& loaded : game->world().scenes()) {
            if (GameObject* object = loaded->find(name)) {
                return object;
            }
        }
        return nullptr;
    }
    GameObject* focused() const { return game->world().find(game->world().service<papillon::UiService>()->focused()); }
    std::string text(const std::string& name) const { return find(name)->getComponent<papillon::UIText>()->text(); }
    std::string label(const std::string& button) const {
        return find(button)->findChild("Label")->getComponent<papillon::UIText>()->text();
    }
    Vec2 position(const std::string& name) const { return find(name)->transform().worldPosition(); }
    bool shows(const std::string& name) const { return find(name) && find(name)->activeInHierarchy(); }

    void press(const std::string& input) {
        game->press(input);
        game->run(2);
        game->release(input);
        game->run(2);
    }
    void select(const std::string& name) {
        for (int i = 0; i < 20 && !(focused() && focused()->name() == name); ++i) {
            press(i < 10 ? "key:Up" : "key:Down");
        }
        INFO(name);
        REQUIRE(focused());
        REQUIRE(focused()->name() == name);
    }
    void choose(const std::string& name) {
        select(name);
        press("key:Enter");
        game->run(5);
    }

    // Walks around everything that is in the way, and barks at wolves. Returns whether it got there within a minute.
    bool walk(Vec2 target, const std::function<bool()>& arrived) {
        const std::string from = scene();
        for (int frame = 0; frame < 90 * 60; ++frame) {
            if (arrived()) {
                release();
                return true;
            }
            if (scene() != from) {
                break;
            }
            steer(target);
            game->run(1);
        }
        release();
        if (find("Dog")) {
            UNSCOPED_INFO("stopped in " << scene() << " at " << position("Dog").x << ", " << position("Dog").y);
        }
        return false;
    }
    bool walkTo(Vec2 target) {
        return walk(target, [this, target] { return distanceBetween(position("Dog"), target) < 0.7f; });
    }
    // Goes through an exit.
    bool leaveFor(const std::string& exit, const std::string& next) {
        const Vec2 target = position(exit);
        const bool found = walk(target, [&] { return scene() == next; }) || scene() == next;
        game->run(5);
        return found;
    }
    void noProblems() const {
        std::string problems;
        for (const auto& message : game->log().messages()) {
            if (message.severity >= beagle::Severity::Warning) {
                problems += beagle::formatMessage(message) + "\n";
            }
        }
        INFO(problems);
        CHECK(problems.empty());
    }

    // Reads everything that the farmer has to say.
    void listen() {
        for (int i = 0; i < 10 && shows("Talk"); ++i) {
            press("key:Enter");
        }
        REQUIRE_FALSE(shows("Talk"));
    }
    void visitFarmer() {
        REQUIRE(walk(position("House door"), [this] { return find("Farmer") != nullptr; }));
        game->run(10);
        REQUIRE(walk({111.5f, 4.4f}, [this] { return shows("Talk"); }));
        listen();
        REQUIRE(walk(position("House exit"), [this] { return find("Farmer") == nullptr; }));
        game->run(5);
    }

private:
    void steer(Vec2 target) {
        const Vec2 at = position("Dog");
        Vec2 next = target;
        if (auto* grid = find("Map")->getComponent<bloodhound::NavGrid>(); at.x < 90) {
            REQUIRE(grid->update().ok());
            const bloodhound::NavMap& map = grid->map();
            const auto from = map.freeCellNear(at - Vec2(0, 0.2f), 1);
            const auto to = map.freeCellNear(target, 1);
            const auto path = from && to ? map.findPath(*from, *to, {}) : std::nullopt;
            if (path && path->cells.size() > 1) {
                const auto middle = [](dachshund::Cell cell) {
                    return Vec2(static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.7f);
                };
                next = middle(path->cells[1]);
                // Not around a corner before the middle of its cell has been reached.
                const Vec2 first = middle(path->cells[0]);
                const Vec2 way = next - first;
                const float length = distanceBetween(next, first);
                const float aside = std::abs((at.x - first.x) * way.y - (at.y - first.y) * way.x) / length;
                next = aside > 0.25f ? first : next;
            }
        }
        const auto wants = [](float way) { return std::abs(way) > 0.08f; };
        hold("key:D", wants(next.x - at.x) && next.x > at.x);
        hold("key:A", wants(next.x - at.x) && next.x < at.x);
        hold("key:W", wants(next.y - at.y) && next.y > at.y);
        hold("key:S", wants(next.y - at.y) && next.y < at.y);
        const auto wolves = game->world().scene().findAll("Wolf");
        const bool danger = std::ranges::any_of(
            wolves, [&](const GameObject* wolf) { return distanceBetween(wolf->transform().worldPosition(), at) < 3; });
        hold("key:Space", danger && !held_.contains("key:Space"));
    }
    void release() {
        for (const char* key : {"key:A", "key:D", "key:W", "key:S", "key:Space"}) {
            hold(key, false);
        }
    }
    void hold(const std::string& input, bool wanted) {
        if (held_.contains(input) != wanted) {
            wanted ? game->press(input) : game->release(input);
            wanted ? static_cast<void>(held_.insert(input)) : static_cast<void>(held_.erase(input));
        }
    }

    std::set<std::string> held_;
};

}  // namespace

TEST_CASE("Night Watch can be completed from the menu to the ending, and goes on after a restart") {
    Player player;
    // The name is typed as on a keyboard.
    player.select("Name");
    player.press("key:Enter");
    player.game->platform().push(newfoundland::TextInputEvent{"Rex"});
    player.press("key:Enter");
    REQUIRE(player.focused()->name() == "New game");
    player.press("key:Enter");
    player.game->run(5);
    REQUIRE(player.scene() == farm);
    CHECK(player.text("Name") == "Rex");
    CHECK(player.text("Home") == "0 of 5 sheep home");
    CHECK_FALSE(player.find("Lantern")->active());

    // Without the lantern, the forest is too dark.
    REQUIRE(player.walk(player.position("To the forest"), [&] { return player.text("Message").starts_with("It is too dark"); }));
    player.visitFarmer();
    CHECK(player.scene() == farm);
    CHECK(player.find("Lantern")->active());

    // The first sheep is behind the trees.
    REQUIRE(player.walk(player.position("Sheep"), [&] { return player.shows("Behind"); }));
    REQUIRE(player.walk(player.position("Pen"), [&] { return player.text("Home").starts_with("1 of 5"); }));
    CHECK(player.text("Message") == "Good boy, Rex!");
    player.noProblems();

    player.start();
    REQUIRE(player.focused());
    CHECK(player.focused()->name() == "Continue");
    player.press("key:Enter");
    player.game->run(5);
    REQUIRE(player.scene() == farm);
    CHECK(player.text("Name") == "Rex");
    CHECK(player.text("Home").starts_with("1 of 5"));
    CHECK(player.find("Lantern")->active());

    REQUIRE(player.leaveFor("To the forest", forest));
    std::vector<Vec2> places;
    for (const GameObject* sheep : player.game->world().scene().findAll("Sheep")) {
        places.push_back(sheep->transform().worldPosition());
    }
    REQUIRE(places.size() == 4);
    int found = 0;
    for (const Vec2 place : places) {
        ++found;
        REQUIRE(player.walk(place, [&] {
            return player.shows("Behind") && player.text("Behind") == std::to_string(found) + " behind you";
        }));
    }
    // By now the bridge has fallen, so the way home is another one.
    auto* grid = player.find("Map")->getComponent<bloodhound::NavGrid>();
    CHECK_FALSE(grid->costAt(player.position("Bridge area")).value());
    REQUIRE(player.leaveFor("To the farm", farm));
    CHECK(player.text("Behind") == "4 behind you");
    REQUIRE(player.walk(player.position("Pen"), [&] { return player.text("Home").starts_with("5 of 5"); }));
    player.game->run(60 * 5);
    REQUIRE(player.scene() == "res://scenes/ending.scene");
    CHECK(player.text("Title") == "Good night, Rex!");
    player.press("key:Enter");
    player.game->run(5);
    REQUIRE(player.scene() == "res://scenes/menu.scene");
    CHECK_FALSE(player.find("Continue")->getComponent<papillon::UIButton>()->interactable());
    player.noProblems();
}

TEST_CASE("wolves in Night Watch hurt a dog that does not bark, and it wakes up at home without its sheep") {
    Player player;
    player.choose("New game");
    player.visitFarmer();
    REQUIRE(player.leaveFor("To the forest", forest));
    player.game->run(5);
    const Vec2 wolf = player.position("Wolf");

    // A bark drives it away.
    player.find("Dog")->transform().teleport(wolf + Vec2(2.5f, 0));
    player.game->run(10);
    const float before = distanceBetween(player.position("Wolf"), player.position("Dog"));
    player.press("key:Space");
    player.game->run(60);
    CHECK(distanceBetween(player.position("Wolf"), player.position("Dog")) > before + 1.0f);
    CHECK(player.scene() == forest);

    player.game->run(60 * 40);
    REQUIRE(player.scene() == farm);
    CHECK(player.text("Message").starts_with("You wake up at home"));
    CHECK(player.find("Lantern")->active());
    player.noProblems();
}

TEST_CASE("Night Watch can be played in two languages, and remembers the choice") {
    Player player;
    CHECK(player.label("New game") == "New game");
    player.choose("Language");
    CHECK(player.label("New game") == "Neues Spiel");
    player.choose("Sound");
    CHECK(player.label("Sound") == "Ton: 0%");

    player.start();
    CHECK(player.label("New game") == "Neues Spiel");
    CHECK(player.game->world().service<basset::AudioService>()->volume("master").value() == 0.0f);
    player.choose("New game");
    CHECK(player.text("Name") == "Bruno");
    CHECK(player.text("Home") == "0 von 5 Schafen zu Hause");
    player.press("key:Escape");
    CHECK(player.label("Resume") == "Weiter");
    player.choose("Language");
    CHECK(player.label("Resume") == "Go on");
    CHECK(player.text("Home") == "0 of 5 sheep home");
    player.choose("Resume");
    CHECK_FALSE(player.shows("Pause menu"));
    player.noProblems();
}

TEST_CASE("each place in Night Watch can be started by itself") {
    Player player;
    for (const std::string& scene : {farm, forest}) {
        CAPTURE(scene);
        player.game->loadScene(scene);
        player.game->run(120);
        const Vec2 dog = player.position("Dog");
        CHECK(player.find("Map")->getComponent<bloodhound::NavGrid>()->costAt(dog).value());
    }
    player.noProblems();
}
