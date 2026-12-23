#include <algorithm>
#include <numeric>

#include "tile_fixture.h"

using namespace mutt;
using namespace mutt::dachshund;
using namespace mutt::dachshund::test;
using boxer::ColliderShape;

namespace {

float areaOf(const ColliderShape& shape) {
    float area = 0;
    for (std::size_t i = 0; i < shape.points.size(); ++i) {
        area += cross(shape.points[i], shape.points[(i + 1) % shape.points.size()]) * 0.5f;
    }
    return area;
}

// The corners of each outline, the ones around solid areas first.
struct Summary {
    std::vector<std::size_t> corners;
    float area = 0;  // holes are negative
};
Summary summarize(const Tilemap& map) {
    std::vector<ColliderShape> shapes = map.shapes();
    std::ranges::stable_sort(shapes, std::greater(), areaOf);
    Summary summary;
    for (const ColliderShape& shape : shapes) {
        REQUIRE(shape.kind == ColliderShape::Kind::Chain);
        summary.corners.push_back(shape.points.size());
        summary.area += areaOf(shape);
        // No outline touches itself.
        for (std::size_t i = 0; i < shape.points.size(); ++i) {
            CHECK(std::ranges::count(shape.points, shape.points[i]) == 1);
        }
    }
    return summary;
}

// Every outline, whatever their order and the corner that each begins with.
std::vector<std::vector<std::pair<float, float>>> outlinesOf(const Tilemap& map) {
    std::vector<std::vector<std::pair<float, float>>> outlines;
    for (const ColliderShape& shape : map.shapes()) {
        auto& outline = outlines.emplace_back();
        for (const Vec2 point : shape.points) {
            outline.emplace_back(point.x, point.y);
        }
        std::ranges::rotate(outline, std::ranges::min_element(outline));
    }
    std::ranges::sort(outlines);
    return outlines;
}

}  // namespace

TEST_CASE("solid tiles are merged into outlines") {
    struct Example {
        std::vector<std::string> picture;
        std::vector<std::size_t> corners;
    };
    const Example example = GENERATE(Example{{"#"}, {4}},                          //
                                     Example{{"####"}, {4}},                       //
                                     Example{{"#..", "#..", "###"}, {6}},          //
                                     Example{{"###", "#.#", "###"}, {4, 4}},       // a hole
                                     Example{{"#.", ".#"}, {4, 4}},                // touching at a corner
                                     Example{{"##.", "#.#", "###"}, {6, 4}},       // a hole that touches the outside
                                     Example{{"#.#", "...", "#.#"}, {4, 4, 4, 4}}, //
                                     Example{{".#.", "###", ".#."}, {12}},         //
                                     Example{{"#####", "#...#", "#.#.#", "#...#", "#####"}, {4, 4, 4}});
    Tiles tiles;
    Tilemap& map = tiles.map();
    paint(map, example.picture);
    const Summary summary = summarize(map);
    CHECK(summary.corners.size() == example.corners.size());
    CHECK(std::accumulate(summary.corners.begin(), summary.corners.end(), std::size_t{0}) ==
          std::accumulate(example.corners.begin(), example.corners.end(), std::size_t{0}));
    std::ptrdiff_t solid = 0;
    for (const std::string& row : example.picture) {
        solid += std::ranges::count(row, '#');
    }
    // Solid areas are on the left, so the areas add up only if every outline has the right direction.
    CHECK(summary.area == static_cast<float>(solid));
}

TEST_CASE("changing tiles gives the same outlines as starting over") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    // A fixed sequence that looks random. It crosses the borders of four chunks.
    std::uint32_t state = 12345;
    const auto next = [&](std::uint32_t limit) {
        state = state * 1664525u + 1013904223u;
        return static_cast<int>((state >> 8) % limit);
    };
    for (int round = 0; round < 60; ++round) {
        for (int i = 0; i < 6; ++i) {
            REQUIRE(map.setTile(next(9) - 4, next(9) - 4, next(5) < 3 ? 1 : -1).ok());
        }
        summarize(map);  // checks that none touches itself
        Tilemap& fresh = tiles.map();
        REQUIRE(fresh.setCells(map.cells()).ok());
        CHECK(outlinesOf(map) == outlinesOf(fresh));
        fresh.gameObject().destroy();
    }
}

TEST_CASE("an outline continues across the border of a chunk") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    for (int x = -40; x < 60; ++x) {
        REQUIRE(map.setTile(x, 0, 1).ok());
    }
    const auto shapes = map.shapes();
    REQUIRE(shapes.size() == 1);
    CHECK(shapes[0].points.size() == 4);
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

TEST_CASE("a character and a sliding box cross 100 tiles without catching") {
    Tiles tiles;
    Tilemap& map = tiles.map({0, -1});
    // Two solid tiles take turns, and three chunks meet along the way.
    for (int x = 0; x < 110; ++x) {
        REQUIRE(map.setTile(x, 0, x % 2 == 0 ? 1 : 3).ok());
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
    const auto shapes = map.shapes();
    REQUIRE(shapes.size() == 1);
    CHECK(shapes[0].kind == ColliderShape::Kind::Polygon);
    CHECK(shapes[0].points == std::vector<Vec2>{{6, 0}, {8, 0}, {8, 2}});
}
