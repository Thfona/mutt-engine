#include <algorithm>
#include <iterator>
#include <utility>

#include "tile_fixture.h"

using namespace mutt;
using namespace mutt::dachshund;
using namespace mutt::dachshund::test;
using boxer::ColliderShape;

namespace {

struct Segment {
    Vec2 from;
    Vec2 to;
};

// The solid parts of an outline, without the neighbours at the ends of an open one.
std::vector<Segment> segmentsOf(const ColliderShape& shape) {
    std::vector<Segment> segments;
    const auto& points = shape.points;
    if (shape.kind == ColliderShape::Kind::Chain) {
        for (std::size_t i = 0; i < points.size(); ++i) {
            segments.push_back({points[i], points[(i + 1) % points.size()]});
        }
    } else {
        REQUIRE(shape.kind == ColliderShape::Kind::OpenChain);
        REQUIRE(points.size() >= 4);
        for (std::size_t i = 1; i + 2 < points.size(); ++i) {
            segments.push_back({points[i], points[i + 1]});
        }
    }
    return segments;
}

struct Summary {
    std::size_t corners = 0;  // where the direction changes
    float area = 0;           // solid areas are on the left, so it is right only if every direction is
};
// Also checks that the parts fit together.
Summary summarize(const Tilemap& map) {
    const std::vector<ColliderShape> shapes = map.shapes();
    std::vector<Segment> all;
    for (const ColliderShape& shape : shapes) {
        std::ranges::copy(segmentsOf(shape), std::back_inserter(all));
    }
    const auto direction = [](Vec2 from, Vec2 to) { return normalized(to - from); };
    const auto isSame = [](Vec2 a, Vec2 b) { return length(a - b) < 1e-4f; };
    Summary summary;
    for (const Segment& segment : all) {
        summary.area += cross(segment.from, segment.to) * 0.5f;
        CHECK(std::ranges::count(all, segment.from, &Segment::to) == std::ranges::count(all, segment.from, &Segment::from));
    }
    const auto addCorner = [&](Vec2 before, Vec2 at, Vec2 after) {
        summary.corners += isSame(direction(before, at), direction(at, after)) ? 0 : 1;
    };
    for (const ColliderShape& shape : shapes) {
        const auto& points = shape.points;
        const bool closed = shape.kind == ColliderShape::Kind::Chain;
        for (std::size_t i = closed ? 0 : 2; i < points.size() - (closed ? 0 : 1); ++i) {
            // The first point of an open part is the last of another one.
            addCorner(points[(i + points.size() - 1) % points.size()], points[i], points[(i + 1) % points.size()]);
        }
        if (!closed) {
            CHECK(std::ranges::any_of(all, [&](const Segment& other) {
                return other.to == points[1] && isSame(direction(other.from, other.to), direction(points[0], points[1]));
            }));
            const Vec2 end = points[points.size() - 2];
            CHECK(std::ranges::any_of(all, [&](const Segment& other) {
                return other.from == end && isSame(direction(other.from, other.to), direction(end, points.back()));
            }));
        }
    }
    return summary;
}

// Every outline, whatever their order and the corner that each closed one begins with.
std::vector<std::vector<std::pair<float, float>>> outlinesOf(const Tilemap& map) {
    std::vector<std::vector<std::pair<float, float>>> outlines;
    for (const ColliderShape& shape : map.shapes()) {
        auto& outline = outlines.emplace_back();
        for (const Vec2 point : shape.points) {
            outline.emplace_back(point.x, point.y);
        }
        if (shape.kind == ColliderShape::Kind::Chain) {
            std::ranges::rotate(outline, std::ranges::min_element(outline));
        }
    }
    std::ranges::sort(outlines);
    return outlines;
}

}  // namespace

TEST_CASE("solid tiles are merged into outlines") {
    struct Example {
        std::vector<std::string> picture;
        std::size_t outlines;
        std::size_t corners;
    };
    const Example example = GENERATE(Example{{"#"}, 1, 4},                          //
                                     Example{{"####"}, 1, 4},                       //
                                     Example{{"#..", "#..", "###"}, 1, 6},          //
                                     Example{{"###", "#.#", "###"}, 2, 8},          // a hole
                                     Example{{"#.", ".#"}, 2, 8},                   // touching at a corner
                                     Example{{"##.", "#.#", "###"}, 1, 10},         // a hole that touches the outside
                                     Example{{"#.#", "...", "#.#"}, 4, 16},         //
                                     Example{{".#.", "###", ".#."}, 1, 12},         //
                                     Example{{"#####", "#...#", "#.#.#", "#...#", "#####"}, 3, 12});
    // In one chunk, and where four of them meet.
    const bool isAtBorder = GENERATE(false, true);
    Tiles tiles;
    Tilemap& map = tiles.map();
    float solid = 0;
    for (std::size_t row = 0; row < example.picture.size(); ++row) {
        for (std::size_t x = 0; x < example.picture[row].size(); ++x) {
            if (example.picture[row][x] == '#') {
                const int offset = isAtBorder ? -1 : 0;
                REQUIRE(map.setTile(static_cast<int>(x) + offset, static_cast<int>(row) + offset, 1).ok());
                ++solid;
            }
        }
    }
    const Summary summary = summarize(map);
    if (!isAtBorder) {
        CHECK(map.shapes().size() == example.outlines);
    }
    CHECK(summary.corners == example.corners);
    CHECK(summary.area == Approx(solid));
}

TEST_CASE("changing tiles gives the same outlines as starting over") {
    Tiles tiles;
    tiles.write("shapes.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
        "tileSize": [16, 16], "tiles": {"1": {"collision": "full"},
          "2": {"collision": [[0, 0], [16, 0], [16, 16]]}, "3": {"collision": [[0, 0], [16, 0], [16, 8], [0, 16]]},
          "4": {"collision": [[4, 0], [16, 5], [8, 16], [0, 12]]}, "5": {"collision": [[0, 0], [0, 8], [16, 8], [16, 0]]}}})");
    const float areas[] = {0, 0, 1, 0.5f, 0.75f, 0.5546875f, 0.5f};
    Tilemap& map = tiles.map();
    map.setTileset(tiles.tileset("shapes.tileset"));
    // A fixed sequence that looks random. It crosses the borders of four chunks.
    std::uint32_t state = 12345;
    const auto next = [&](std::uint32_t limit) {
        state = state * 1664525u + 1013904223u;
        return static_cast<int>((state >> 8) % limit);
    };
    for (int round = 0; round < 60; ++round) {
        for (int i = 0; i < 6; ++i) {
            const int tile = next(2) == 0 ? 1 : next(7) - 1;
            REQUIRE(map.setTile(next(9) - 4, next(9) - 4, tile).ok());
        }
        float solid = 0;
        for (int y = -4; y <= 4; ++y) {
            for (int x = -4; x <= 4; ++x) {
                solid += areas[map.getTile(x, y) + 1];
            }
        }
        CHECK(summarize(map).area == Approx(solid).margin(1e-3));
        Tilemap& fresh = tiles.map();
        fresh.setTileset(map.tileset());
        REQUIRE(fresh.setCells(map.cells()).ok());
        CHECK(outlinesOf(map) == outlinesOf(fresh));
        fresh.gameObject().destroy();
    }
}

TEST_CASE("changing a tile concerns only the chunks around it") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    for (int x = -100; x < 100; ++x) {
        REQUIRE(map.setTile(x, 0, 1).ok());
    }
    const auto changed = [&](const std::vector<boxer::ShapeGroup>& before) {
        return std::ranges::count_if(map.shapeGroups(), [&](const boxer::ShapeGroup& group) {
            return std::ranges::find(before, group) == before.end();
        });
    };
    auto before = map.shapeGroups();
    CHECK(before.size() == 8);
    REQUIRE(map.setTile(10, 0, -1).ok());
    CHECK(changed(before) == 1);
    before = map.shapeGroups();
    REQUIRE(map.setTile(31, 0, -1).ok());  // beside a border
    CHECK(changed(before) == 2);
    before = map.shapeGroups();
    REQUIRE(map.setTile(5, 0, 3).ok());  // just as solid as the one before
    CHECK(changed(before) == 1);
    REQUIRE(map.setCellSize(Vec2{2, 2}).ok());
    CHECK(changed(before) == 8);
}

TEST_CASE("solid tiles block a character, and others do not") {
    Tiles tiles;
    Tilemap& map = tiles.map({-5, -1});
    paint(map, {"##########"});
    REQUIRE(map.setTile(2, 1, 0).ok());  // scenery at x = -2.5
    REQUIRE(map.setTile(8, 1, 3).ok());  // a wall that starts at x = 3
    GameObject* player = tiles.world->scene().createObject("Player");
    player->transform().setPosition({-4, 2});
    auto* controller = player->addComponent<boxer::CharacterController>();
    controller->setSize({0.8f, 1});
    tiles.step();
    Vec2 velocity;
    for (int i = 0; i < 240; ++i) {
        velocity = controller->move({4, velocity.y - 20.0f / 60.0f}, 1.0f / 60.0f).velocity;
        tiles.step();
    }
    CHECK(controller->grounded());
    CHECK(player->transform().worldPosition().y == Approx(0.5f).margin(0.01));
    CHECK(player->transform().worldPosition().x == Approx(2.6f).margin(0.01));
}

TEST_CASE("a character and a sliding box cross 100 tiles without catching, also from two tilesets") {
    const bool isCombined = GENERATE(false, true);
    Tiles tiles;
    Tilemap& map = tiles.map({0, -1});
    // Two solid tiles take turns, and three chunks meet along the way.
    if (isCombined) {
        map.setTileset(tiles.combined());
    }
    for (int x = 0; x < 110; ++x) {
        REQUIRE(map.setTile(x, 0, x % 2 == 0 ? 1 : isCombined ? 101 : 3).ok());
    }

    SECTION("a character") {
        GameObject* player = tiles.world->scene().createObject("Player");
        player->transform().setPosition({2, 0.52f});
        auto* controller = player->addComponent<boxer::CharacterController>();
        controller->setSize({0.8f, 1});
        tiles.step();
        Vec2 velocity;
        for (int i = 0; i < 600; ++i) {
            const float before = player->transform().worldPosition().x;
            const auto result = controller->move({10, velocity.y - 20.0f / 60.0f}, 1.0f / 60.0f);
            velocity = result.velocity;
            tiles.step();
            REQUIRE_FALSE(result.hitWall);
            REQUIRE(player->transform().worldPosition().x - before == Approx(10.0f / 60.0f).margin(1e-3));
        }
        CHECK(player->transform().worldPosition().x > 101);
    }
    SECTION("a sliding box") {
        GameObject* box = tiles.world->scene().createObject("Box");
        box->transform().setPosition({2, 0.5f});
        box->addComponent<boxer::BoxCollider>();
        auto* body = box->addComponent<boxer::Rigidbody>();
        tiles.step(10);
        float highest = 0;
        for (int i = 0; i < 600; ++i) {
            // Friction would slow it down, so its speed is kept up. A seam would lift or turn it.
            body->setVelocity({10, body->velocity().y});
            tiles.step();
            highest = std::max(highest, box->transform().worldPosition().y);
            REQUIRE(std::abs(body->velocity().y) < 0.05f);
        }
        CHECK(box->transform().worldPosition().x > 100);
        CHECK(highest < 0.51f);
        CHECK(std::abs(box->transform().worldRotation()) < 0.5f);
    }
}

TEST_CASE("changing a tile updates collision before the next step") {
    Tiles tiles;
    Tilemap& map = tiles.map({-5, -1});
    paint(map, {"##########"});
    GameObject* box = tiles.world->scene().createObject("Box");
    box->transform().setPosition({0.5f, 0.45f});
    box->addComponent<boxer::BoxCollider>()->setSize({0.9f, 0.9f});
    box->addComponent<boxer::Rigidbody>();
    tiles.step(60);
    CHECK(box->transform().worldPosition().y == Approx(0.45f).margin(0.02));
    REQUIRE(map.setTile(5, 0, -1).ok());
    tiles.step(60);
    CHECK(box->transform().worldPosition().y < -2);
}

TEST_CASE("a slope is solid in its own shape") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(3, 0, 2).ok());
    REQUIRE(map.setCellSize(Vec2{2, 2}).ok());
    CHECK(outlinesOf(map) == std::vector<std::vector<std::pair<float, float>>>{{{6.0f, 0.0f}, {8.0f, 0.0f}, {8.0f, 2.0f}}});
}

TEST_CASE("the shape of a tile is mirrored and turned with it") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    // The slope leaves out the top left corner of its cell.
    const auto [orientation, empty] = GENERATE(table<TileOrientation, Vec2>({{{false, 0}, {0, 1}},
                                                                            {{true, 0}, {1, 1}},
                                                                            {{false, 90}, {0, 0}},
                                                                            {{true, 90}, {0, 1}},
                                                                            {{false, 180}, {1, 0}},
                                                                            {{true, 180}, {0, 0}},
                                                                            {{false, 270}, {1, 1}},
                                                                            {{true, 270}, {1, 0}}}));
    REQUIRE(map.setTile(0, 0, 2, orientation).ok());
    const auto shapes = map.shapes();
    REQUIRE(shapes.size() == 1);
    REQUIRE(shapes[0].points.size() == 3);
    CHECK(std::ranges::find(shapes[0].points, empty) == shapes[0].points.end());
    CHECK(summarize(map).area == Approx(0.5f));
}

TEST_CASE("a tile that is turned in its place has the new shape in the next step") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 2).ok());
    const auto before = map.shapes().at(0).points;
    REQUIRE(map.setTile(0, 0, 2, TileOrientation{false, 180}).ok());
    CHECK(map.shapes().at(0).points != before);
}

TEST_CASE("slopes join the outlines of their neighbours") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    paint(map, {"####"});
    REQUIRE(map.setTile(1, 1, 2).ok());
    REQUIRE(map.setTile(2, 1, 1).ok());
    // Up the slope, over the solid tile, and down its side.
    CHECK(outlinesOf(map) == std::vector<std::vector<std::pair<float, float>>>{
                                 {{0.0f, 0.0f}, {4.0f, 0.0f}, {4.0f, 1.0f}, {3.0f, 1.0f}, {3.0f, 2.0f}, {2.0f, 2.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}}});
}

TEST_CASE("each unbroken row of one-way tiles is one thin box") {
    Tiles tiles;
    tiles.write("oneway.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
        "tileSize": [16, 16], "tiles": {"1": {"collision": "full"}, "2": {"oneWay": true}}})");
    Tilemap& map = tiles.map();
    map.setTileset(tiles.tileset("oneway.tileset"));
    for (int x = 20; x < 50; ++x) {
        REQUIRE(map.setTile(x, 3, x == 40 ? -1 : 2).ok());
    }
    REQUIRE(map.setTile(19, 3, 1).ok());

    auto shapes = map.shapes();
    REQUIRE(shapes.size() == 3);
    CHECK(shapes[0].kind == ColliderShape::Kind::Chain);  // whole, although a one-way tile is beside it
    CHECK(shapes[0].points.size() == 4);
    CHECK(shapes[1].oneWay);
    CHECK(shapes[1].points == std::vector<Vec2>{{20, 3.75f}, {40, 3.75f}, {40, 4}, {20, 4}});
    CHECK(shapes[2].points == std::vector<Vec2>{{41, 3.75f}, {50, 3.75f}, {50, 4}, {41, 4}});

    REQUIRE(map.setTile(40, 3, 2).ok());
    CHECK(map.shapes().size() == 2);
}

TEST_CASE("a character crosses slopes and one-way tiles without catching, also at the border of a chunk") {
    Tiles tiles;
    tiles.write("walk.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
        "tileSize": [16, 16], "tiles": {"1": {"collision": "full"}, "2": {"oneWay": true},
          "4": {"collision": [[0, 0], [16, 0], [16, 16]]}, "5": {"collision": [[0, 0], [16, 0], [0, 16]]}}})");
    Tilemap& map = tiles.map();
    map.setTileset(tiles.tileset("walk.tileset"));
    for (int x = 0; x < 64; ++x) {
        REQUIRE(map.setTile(x, 0, x >= 45 && x < 55 ? 2 : 1).ok());  // a row of one-way tiles between solid ones
    }
    // Up two tiles, flat across the border at 32, and down again.
    REQUIRE(map.setTile(28, 1, 4).ok());
    for (int x = 29; x < 37; ++x) {
        REQUIRE(map.setTile(x, 1, 1).ok());
        REQUIRE(map.setTile(x, 2, x == 29 ? 4 : x == 36 ? 5 : 1).ok());
    }
    REQUIRE(map.setTile(37, 1, 5).ok());
    GameObject* player = tiles.world->scene().createObject("Player");
    const bool toTheRight = GENERATE(true, false);
    const float speed = toTheRight ? 6.0f : -6.0f;
    player->transform().setPosition({toTheRight ? 20.0f : 62.0f, 1.55f});
    auto* controller = player->addComponent<boxer::CharacterController>();
    controller->setSize({0.8f, 1});
    tiles.step();
    Vec2 velocity;
    const auto walk = [&](float along) {
        velocity = controller->move({along, velocity.y - 20.0f / 60.0f}, 1.0f / 60.0f).velocity;
        tiles.step();
    };
    for (int i = 0; i < 20; ++i) {
        walk(0);
    }
    float highest = 0.0f;
    for (int i = 0; i < 420; ++i) {
        const Vec2 before = player->transform().worldPosition();
        walk(speed);
        const Vec2 after = player->transform().worldPosition();
        INFO("at " << before.x << ", " << before.y);
        REQUIRE(controller->grounded());
        REQUIRE_FALSE(controller->lastResult().hitWall);
        REQUIRE(velocity.x == Approx(speed));
        const bool isNearSlope = before.x > 27 && before.x < 39;
        if (!isNearSlope) {
            REQUIRE(after.x - before.x == Approx(speed / 60.0f).epsilon(0.001));
            REQUIRE(after.y == Approx(1.5f).margin(0.01));
        }
        highest = std::max(highest, after.y);
    }
    CHECK(highest == Approx(3.5f).margin(0.02));
}
