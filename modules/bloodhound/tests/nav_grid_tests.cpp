#include "mutt/bloodhound/nav_grid.h"

#include "../../dachshund/tests/tile_fixture.h"
#include "mutt/bloodhound/bloodhound_module.h"

using namespace mutt;
using namespace mutt::bloodhound;
using dachshund::test::paint;
using dachshund::test::Tiles;
using Catch::Matchers::ContainsSubstring;
using Points = std::vector<Vec2>;

namespace {

// Tile 0 is grass, 1 is a wall, 5 is mud that costs 4, and 6 is a platform.
constexpr const char* landTileset = R"({"format": "mutt.tileset", "version": 1,
  "texture": {"path": "res://tiles.png"}, "tileSize": [16, 16],
  "tiles": {"1": {"collision": "full"}, "2": {"collision": [[0, 0], [16, 0], [16, 16]]},
            "5": {"properties": {"cost": 4, "swim": 2}}, "6": {"oneWay": true}}})";

struct Answers final : collie::Callback {
    mutable std::vector<std::optional<NavPath>> list;
    mutable std::vector<int> order;
    int number = 0;
    std::shared_ptr<std::vector<int>> all = std::make_shared<std::vector<int>>();
    void call(collie::ComponentRef self, const collie::VarList& arguments) const override {
        CHECK(self.index == 0);
        REQUIRE(arguments.size() == 1);
        all->push_back(number);
        const auto* found = arguments[0].get<collie::VarStruct>();
        if (!found) {
            list.emplace_back();
            return;
        }
        NavPath& path = list.emplace_back().emplace();
        for (const collie::Var& point : *found->find("points")->get<collie::VarList>()) {
            path.points.push_back(*point.get<Vec2>());
        }
        path.cost = static_cast<float>(*found->find("cost")->get<double>());
        path.complete = *found->find("complete")->get<bool>();
    }
};

struct Land {
    BloodhoundModule module;
    JobSystem jobs;
    Tiles tiles;
    dachshund::Tilemap& map;
    NavGrid& grid;

    // Without workers, a search ends in the next frame.
    explicit Land(int workers = 0)
        : jobs(workers), tiles({&module}, &jobs), map(newMap()), grid(*map.gameObject().addComponent<NavGrid>()) {
        fill(map, {{0, 0}, {9, 5}}, 0);
    }
    dachshund::Tilemap& newMap(Vec2 position = {}) {
        tiles.write("land.tileset", landTileset);
        dachshund::Tilemap& made = tiles.map(position);
        made.setTileset(tiles.tileset("land.tileset"));
        return made;
    }
    static void fill(dachshund::Tilemap& target, const CellArea& area, int tile) {
        for (int y = area.low.y; y <= area.high.y; ++y) {
            for (int x = area.low.x; x <= area.high.x; ++x) {
                REQUIRE(target.setTile(x, y, tile).ok());
            }
        }
    }
    void frame() {
        jobs.poll();
        tiles.run(corgi::Phase::Input);
        tiles.run(corgi::Phase::Structure);
    }
    std::optional<NavPath> find(Vec2 from, Vec2 to, const FindPathOptions& options = {}) {
        const auto answers = std::make_shared<Answers>();
        const auto request = grid.findPath(from, to, answers, options);
        INFO((request.ok() ? "" : request.error().text()));
        REQUIRE(request.ok());
        CHECK(answers->list.empty());
        frame();
        REQUIRE(answers->list.size() == 1);
        return answers->list.front();
    }
};

}  // namespace

TEST_CASE("a path across a tilemap has world positions and ends at the target itself") {
    Land land;
    land.map.transform().setPosition({100, 50});
    Land::fill(land.map, {{4, 0}, {4, 4}}, 1);
    const auto path = land.find({100.2f, 50.9f}, {109.7f, 50.1f});
    REQUIRE(path);
    CHECK(path->complete);
    CHECK(path->points.front() == Vec2{100.5f, 50.5f});
    CHECK(path->points.back() == Vec2{109.7f, 50.1f});
    for (const Vec2 point : path->points) {
        CHECK(land.grid.costAt(point)->has_value());
    }
    CHECK(land.grid.isPathClear(*path, {}).value());

    // Within one cell, it goes from the middle to the target.
    CHECK(land.find({100.2f, 50.9f}, {100.1f, 50.1f})->points == Points{{100.5f, 50.5f}, {100.1f, 50.1f}});
    CHECK_FALSE(land.find({100, 50}, {104.5f, 50.5f}));
    CHECK(land.find({100, 50}, {104.5f, 50.5f}, {.nearest = true})->points.back() == Vec2{103.5f, 50.5f});
    // A character that stands partly in the wall starts beside it.
    CHECK(land.find({104.1f, 50.5f}, {100.5f, 50.5f})->points.front() == Vec2{103.5f, 50.5f});
    CHECK_FALSE(land.find({500, 500}, {100, 50}));
}

TEST_CASE("the tileset decides what is blocked and what a step costs") {
    Land land;
    REQUIRE(land.map.setTile(1, 0, 1).ok());
    REQUIRE(land.map.setTile(2, 0, 2).ok());
    REQUIRE(land.map.setTile(3, 0, 5).ok());
    REQUIRE(land.map.setTile(4, 0, 6).ok());
    const auto cost = [&](int x) { return land.grid.costAt({static_cast<float>(x) + 0.5f, 0.5f}).value(); };
    CHECK(cost(0) == 1.0f);
    CHECK_FALSE(cost(1));
    CHECK_FALSE(cost(2));
    CHECK(cost(3) == 4.0f);
    CHECK(cost(4) == 1.0f);  // a platform does not block
    CHECK_FALSE(cost(10));   // there is no tile
    CHECK_FALSE(cost(-1));
    land.grid.setCostProperty("swim");
    CHECK(cost(3) == 2.0f);
    land.map.setSolid(true);
    CHECK_FALSE(cost(0));
    CHECK(cost(4) == 1.0f);
}

TEST_CASE("several layers form one grid, also if one is moved by whole cells") {
    Land land;
    dachshund::Tilemap& walls = land.newMap({2, 1});
    REQUIRE(walls.gameObject().setParent(&land.map.gameObject()).ok());
    REQUIRE(walls.setTile(0, 0, 1).ok());
    REQUIRE(walls.setTile(1, 0, 5).ok());
    REQUIRE(walls.setTile(20, 0, 0).ok());
    CHECK_FALSE(land.grid.costAt({2.5f, 1.5f}).value());
    CHECK(land.grid.costAt({3.5f, 1.5f}).value() == 4.0f);
    CHECK(land.grid.costAt({22.5f, 1.5f}).value() == 1.0f);
    CHECK(land.grid.problem().empty());

    walls.setEnabled(false);
    CHECK(land.grid.costAt({2.5f, 1.5f}).value() == 1.0f);
    walls.setEnabled(true);
    CHECK_FALSE(land.grid.costAt({2.5f, 1.5f}).value());

    walls.transform().setPosition({2.5f, 1});
    CHECK_THAT(land.grid.problem(), ContainsSubstring("do not have the same grid"));
    CHECK_FALSE(land.grid.costAt({0, 0}).ok());
    walls.transform().setPosition({2, 1});
    walls.transform().setRotation(90);
    CHECK_THAT(land.grid.problem(), ContainsSubstring("turned"));
    CHECK_FALSE(land.grid.findPath({}, {}, std::make_shared<Answers>(), {}).ok());
}

TEST_CASE("all tilemaps of one object count") {
    Land land;
    auto& walls = *land.map.gameObject().addComponent<dachshund::Tilemap>();
    walls.setTileset(land.tiles.tileset("land.tileset"));
    REQUIRE(walls.setTile(2, 1, 1).ok());
    const Vec2 wall{2.5f, 1.5f};
    CHECK_FALSE(land.grid.costAt(wall).value());

    REQUIRE(walls.setTile(2, 1, 5).ok());
    CHECK(land.grid.costAt(wall).value() == 4.0f);
    land.map.setEnabled(false);
    CHECK(land.grid.costAt(wall).value() == 4.0f);
    CHECK(land.grid.problem().empty());
}

TEST_CASE("a grid without a tilemap says so") {
    Land land;
    auto* grid = land.tiles.world->scene().createObject("Empty")->addComponent<NavGrid>();
    CHECK_THAT(grid->problem(), ContainsSubstring("needs a Tilemap"));
    CHECK_FALSE(grid->findPath({}, {}, std::make_shared<Answers>(), {}).ok());
}

TEST_CASE("a unit of several tiles goes where all of it fits") {
    Land land;
    Land::fill(land.map, {{4, 1}, {5, 5}}, 1);  // leaves a row
    CHECK(land.find({1, 1}, {8, 1}));
    CHECK_FALSE(land.find({1, 1}, {8, 1}, {.size = 2}));
    Land::fill(land.map, {{4, 1}, {5, 1}}, 0);
    const auto path = land.find({1, 1}, {8, 1}, {.size = 2});
    REQUIRE(path);
    CHECK(path->points == Points{{1, 1}, {8, 1}});  // the middle of the unit
    CHECK(land.grid.isPathClear(*path, PathUnit{2}).value());
    CHECK_FALSE(land.grid.isPathClear(*path, PathUnit{3}).value());
    const auto refused = land.grid.findPath({}, {}, std::make_shared<Answers>(), FindPathOptions{.size = 0});
    CHECK_THAT(refused.error().text(), ContainsSubstring("size must be from 1 to 255"));
}

TEST_CASE("a changed tile is reported once, with the area around the change") {
    Land land;
    std::vector<Rect> areas;
    land.map.gameObject().events().subscribe<NavChanged>(
        land.grid, [&](const NavChanged& event) { areas.push_back(event.area); });
    land.frame();  // creates the component
    land.frame();
    CHECK(areas.empty());  // the first grid is no change
    REQUIRE(land.map.setTile(2, 1, 1).ok());
    REQUIRE(land.map.setTile(4, 2, 1).ok());
    CHECK_FALSE(land.grid.costAt({2.5f, 1.5f}).value());  // at once
    CHECK(areas.empty());
    land.frame();
    land.frame();
    CHECK(areas == std::vector<Rect>{{2, 1, 3, 2}});

    // A tile that makes no difference is no change.
    areas.clear();
    REQUIRE(land.map.setTile(0, 0, 6).ok());
    land.frame();
    CHECK(areas.empty());
    // One outside of the known area.
    REQUIRE(land.map.setTile(50, -3, 0).ok());
    land.frame();
    CHECK(areas == std::vector<Rect>{{50, -3, 1, 1}});
    // The last tile of a chunk.
    areas.clear();
    REQUIRE(land.map.setTile(50, -3, dachshund::Tilemap::empty).ok());
    land.frame();
    CHECK(areas == std::vector<Rect>{{50, -3, 1, 1}});
}

TEST_CASE("a search that a change blocks is repeated once") {
    Land land;
    const auto answers = std::make_shared<Answers>();
    REQUIRE(land.grid.findPath({0.5f, 0.5f}, {9.5f, 0.5f}, answers, {}).ok());
    Land::fill(land.map, {{4, 0}, {4, 4}}, 1);
    land.frame();
    CHECK(answers->list.empty());
    // It is not repeated again, so the answer is out of date.
    Land::fill(land.map, {{6, 1}, {6, 5}}, 1);
    land.frame();
    REQUIRE(answers->list.size() == 1);
    REQUIRE(answers->list.front());
    CHECK(answers->list.front()->cost > 9.0f);
    CHECK_FALSE(land.grid.isPathClear(*answers->list.front(), {}).value());

    // A change elsewhere does not matter.
    Land::fill(land.map, {{0, 0}, {9, 5}}, 0);
    REQUIRE(land.grid.findPath({0.5f, 0.5f}, {9.5f, 0.5f}, answers, {}).ok());
    REQUIRE(land.map.setTile(5, 5, 1).ok());
    land.frame();
    CHECK(answers->list.size() == 2);
}

TEST_CASE("a cancelled search, and one of a destroyed grid, get no answer") {
    Land land;
    const auto cancelled = std::make_shared<Answers>();
    const auto dropped = std::make_shared<Answers>();
    const auto waiting = std::make_shared<Answers>();
    land.grid.findPath({0, 0}, {5, 0}, cancelled, {}).value()->cancel();
    REQUIRE(land.grid.findPath({0, 0}, {5, 0}, dropped, {}).ok());
    REQUIRE(land.grid.waitForPath({0, 0}, {5, 0}, {}, waiting).ok());
    REQUIRE(land.grid.destroy().ok());
    land.frame();
    land.frame();
    CHECK(cancelled->list.empty());
    CHECK(dropped->list.empty());
    // A task would wait forever otherwise.
    REQUIRE(waiting->list.size() == 1);
    CHECK_FALSE(waiting->list.front());
}

TEST_CASE("searches are answered in their order, and the same with any number of workers") {
    std::vector<Points> expected;
    for (const int workers : {0, 1, 4}) {
        CAPTURE(workers);
        Land land(workers);
        Land::fill(land.map, {{0, 0}, {63, 63}}, 0);
        for (int i = 0; i < 60; ++i) {
            Land::fill(land.map, {{i, (i * 7) % 50}, {i, (i * 7) % 50 + 8}}, i % 3 == 0 ? 5 : 1);
        }
        std::vector<std::shared_ptr<Answers>> answers;
        const auto order = std::make_shared<std::vector<int>>();
        for (int i = 0; i < 40; ++i) {
            answers.push_back(std::make_shared<Answers>());
            answers.back()->number = i;
            answers.back()->all = order;
            REQUIRE(land.grid.findPath({0.5f, static_cast<float>(i) + 0.5f}, {63.5f, 60.5f - static_cast<float>(i)},
                                       answers.back(), FindPathOptions{.nearest = true}).ok());
        }
        CHECK(order->empty());
        while (order->size() < 40) {
            land.frame();
        }
        for (int i = 0; i < 40; ++i) {
            CHECK((*order)[static_cast<std::size_t>(i)] == i);
        }
        std::vector<Points> paths;
        for (const auto& answer : answers) {
            paths.push_back(answer->list.front()->points);
        }
        if (expected.empty()) {
            expected = paths;
        }
        CHECK(paths == expected);
    }
}

TEST_CASE("the grid can be shown with the debug shapes") {
    Land land;
    REQUIRE(land.map.setTile(3, 3, 5).ok());
    land.frame();
    beagle::DebugDraw& draw = land.tiles.world->debugDraw();
    CHECK(draw.lines().empty());
    draw.setEnabled("navigation", true);
    if (!draw.isEnabled("navigation")) {
        return;  // release builds have no debug shapes
    }
    land.frame();
    CHECK(draw.lines().size() == 4);  // around the whole map
    REQUIRE(draw.labels().size() == 1);
    CHECK(draw.labels().front().text == "4");
}

TEST_CASE("a grid that would need too much memory is an error that names the tilemap") {
    Land land;
    land.map.gameObject().setName("Ground");
    REQUIRE(land.map.setTile(1'000'000, 1'000'000, 0).ok());
    CHECK_THAT(land.grid.problem(), ContainsSubstring("tilemap Ground") && ContainsSubstring("far away"));
    const auto request = land.grid.findPath({0, 0}, {1, 1}, std::make_shared<Answers>(), {});
    REQUIRE_FALSE(request.ok());
    CHECK_THAT(request.error().text(), ContainsSubstring("tilemap Ground"));

    REQUIRE(land.map.setTile(1'000'000, 1'000'000, -1).ok());
    CHECK(land.find({0.5f, 0.5f}, {5.5f, 0.5f}));
}
