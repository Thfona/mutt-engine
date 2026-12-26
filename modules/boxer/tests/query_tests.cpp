#include "physics_fixture.h"

using namespace mutt;
using namespace mutt::boxer;
using namespace mutt::boxer::test;

namespace {

struct Scene : Physics {
    GameObject& near_ = box("Near", {3, 0}, {1, 1});
    GameObject& far_ = box("Far", {6, 0}, {1, 1});
    GameObject& zone = box("Zone", {1, 0}, {0.5f, 0.5f});
    Scene() {
        far_.getComponent<BoxCollider>()->setLayer("enemy");
        zone.getComponent<BoxCollider>()->setTrigger(true);
        step();
    }
    std::string name(const Hit& hit) const { return world->find(hit.gameObject)->name(); }
    std::vector<std::string> names(const std::vector<Handle<corgi::Component>>& colliders) const {
        std::vector<std::string> result;
        for (const auto collider : colliders) {
            result.push_back(world->find(collider)->gameObject().name());
        }
        std::ranges::sort(result);
        return result;
    }
};
using Names = std::vector<std::string>;

}  // namespace

TEST_CASE("a raycast finds the nearest solid collider") {
    Scene scene;
    const auto hit = *scene.service().raycast({0, 0}, {10, 0});
    REQUIRE(hit);
    CHECK(scene.name(*hit) == "Near");
    CHECK(hit->collider == scene.near_.getComponent<BoxCollider>()->handle());
    CHECK(hit->point.x == Approx(2.5f));
    CHECK(hit->normal == Vec2{-1, 0});
    CHECK(hit->distance == Approx(2.5f));
    CHECK_FALSE(scene.service().raycast({0, 5}, {10, 5})->has_value());
    CHECK_FALSE(scene.service().raycast({0, 0}, {0, 0})->has_value());
}

TEST_CASE("raycastAll sorts by distance") {
    Scene scene;
    const auto hits = *scene.service().raycastAll({10, 0}, {0, 0});
    REQUIRE(hits.size() == 2);
    CHECK(scene.name(hits[0]) == "Far");
    CHECK(scene.name(hits[1]) == "Near");
}

TEST_CASE("query options filter the results") {
    Scene scene;
    const PhysicsService& physics = scene.service();
    CHECK(scene.name(**physics.raycast({0, 0}, {10, 0}, QueryOptions{.layers = {{"enemy"}}})) == "Far");
    CHECK(scene.name(**physics.raycast({0, 0}, {10, 0}, QueryOptions{.includeTriggers = true})) == "Zone");
    CHECK(scene.name(**physics.raycast({0, 0}, {10, 0}, QueryOptions{.ignore = scene.near_.handle()})) == "Far");
    const auto unknown = physics.raycast({0, 0}, {10, 0}, QueryOptions{.layers = {{"nope"}}});
    REQUIRE_FALSE(unknown.ok());
    CHECK(unknown.error().message().find("nope") != std::string::npos);
}

TEST_CASE("overlap queries return each collider once") {
    Scene scene;
    const PhysicsService& physics = scene.service();
    CHECK(scene.names(*physics.overlapBox({4.5f, 0}, {3, 1})) == Names{"Far", "Near"});
    CHECK(scene.names(*physics.overlapCircle({1, 0}, 1.6f)) == Names{"Near"});
    CHECK(scene.names(*physics.overlapCircle({1, 0}, 1.6f, QueryOptions{.includeTriggers = true})) ==
          Names{"Near", "Zone"});
    CHECK(scene.names(*physics.overlapPoint({3.2f, 0.2f})) == Names{"Near"});
    CHECK(physics.overlapPoint({4, 0})->empty());
}

TEST_CASE("shape casts find what a moving shape would hit") {
    Scene scene;
    const auto box = *scene.service().castBox({0, 0.9f}, {10, 0.9f}, {1, 1});
    REQUIRE(box);
    CHECK(scene.name(*box) == "Near");
    CHECK(box->distance == Approx(2.0f).margin(0.02));
    const auto circle = *scene.service().castCircle({0, 0}, {10, 0}, 0.25f);
    REQUIRE(circle);
    CHECK(circle->distance == Approx(2.25f).margin(0.02));
    CHECK_FALSE(scene.service().castCircle({0, 2}, {10, 2}, 0.25f)->has_value());
}

TEST_CASE("colliders on a layer that ignores everything are still found by queries") {
    Physics physics(R"({"layers": ["default"], "ignore": [["default", "default"]]})");
    physics.box("Box", {0, 0}, {1, 1});
    physics.step();
    CHECK(physics.service().overlapPoint({0, 0})->size() == 1);
}

TEST_CASE("the nearest hit is the first of all hits, also among many") {
    Physics physics;
    for (int i = 0; i < 40; ++i) {
        // Not in the order of their distance, and always two at the same distance.
        const auto x = static_cast<float>(2 + (i * 17) % 40);
        physics.box("Upper", {x, 0.5f}, {0.5f, 1});
        physics.box("Lower", {x, -0.5f}, {0.5f, 1});
    }
    physics.step();
    const PhysicsService& service = physics.service();
    for (int start = 0; start < 42; ++start) {
        // Some start inside a box.
        const Vec2 from{static_cast<float>(start), 0.0f};
        const Vec2 to{60, 0};
        const auto all = *service.raycastAll(from, to);
        const auto nearest = *service.raycast(from, to);
        INFO(start);
        REQUIRE(nearest.has_value() == !all.empty());
        if (nearest) {
            CHECK(nearest->collider == all.front().collider);
            CHECK(nearest->distance == all.front().distance);
            CHECK(nearest->normal == all.front().normal);
        }
    }
    CHECK(service.castBox({0, 0}, {60, 0}, {0.5f, 0.5f})->value().distance == Approx(1.5f).margin(0.02));
    CHECK(service.castCircle({60, 0}, {0, 0}, 0.25f)->value().distance == Approx(18.5f).margin(0.02));
}
