#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <unordered_set>

#include "mutt/basenji/handle.h"

using namespace mutt;

TEST_CASE("a default handle is always invalid") {
    SlotMap<int> map;
    map.insert(1);
    CHECK_FALSE(Handle<int>{});
    CHECK(map.get(Handle<int>{}) == nullptr);
}

TEST_CASE("a handle stops working once its object is erased") {
    SlotMap<int> map;
    const Handle<int> first = map.insert(1);

    CHECK(map.erase(first));
    const Handle<int> second = map.insert(2);

    CHECK(second.index == first.index);
    CHECK(map.get(first) == nullptr);
    CHECK_FALSE(map.erase(first));
    REQUIRE(map.get(second));
    CHECK(*map.get(second) == 2);
}

TEST_CASE("handles stay unique through 100,000 create and destroy cycles") {
    SlotMap<int> map;
    std::unordered_set<Handle<int>> seen;
    for (int i = 0; i < 100'000; ++i) {
        const Handle<int> handle = map.insert(i);
        REQUIRE(seen.insert(handle).second);
        REQUIRE(map.erase(handle));
    }
    CHECK(map.size() == 0);
}

TEST_CASE("a slot at its last generation is retired") {
    SlotMap<int, int, 3> map;
    for (int i = 0; i < 3; ++i) {
        const Handle<int> handle = map.insert(i);
        CHECK(handle.index == 0);
        map.erase(handle);
    }
    CHECK(map.insert(4).index == 1);
}

TEST_CASE("an erased slot can be reused while its old value is being destroyed") {
    struct Reentrant {
        SlotMap<std::unique_ptr<Reentrant>, Reentrant>* map;
        explicit Reentrant(SlotMap<std::unique_ptr<Reentrant>, Reentrant>* m) : map(m) {}
        ~Reentrant() {
            if (map) {
                map->insert(std::make_unique<Reentrant>(nullptr));
            }
        }
    };
    SlotMap<std::unique_ptr<Reentrant>, Reentrant> map;
    const auto handle = map.insert(std::make_unique<Reentrant>(&map));
    map.erase(handle);
    CHECK(map.size() == 1);
}
