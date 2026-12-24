#include "mutt/bloodhound/bloodhound_module.h"

#include <format>
#include <map>
#include <utility>
#include <vector>

#include "mutt/bloodhound/nav_service.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::bloodhound {
namespace {

using collie::Attr;

class NavSystem final : public corgi::System {
public:
    explicit NavSystem(NavService& service) : service_(service) {}
    corgi::Phase phase() const override { return corgi::Phase::Input; }
    // After a new version of a tileset is in use.
    int order() const override { return 10; }
    void run(corgi::World& world, const corgi::FrameTime&) override {
        // The handlers can change anything, so that the list is made first.
        std::vector<std::pair<Handle<corgi::Component>, Rect>> changes;
        world.each<NavGrid>([&](NavGrid& grid) {
            static_cast<void>(grid.update());  // a problem is reported to whoever searches
            if (const auto area = grid.takeChange()) {
                changes.emplace_back(grid.handle(), *area);
            }
        });
        for (const auto& [handle, area] : changes) {
            if (const corgi::Component* grid = world.find(handle)) {
                grid->gameObject().events().emit(NavChanged{area});
            }
        }
        service_.deliver();
    }

private:
    NavService& service_;
};

// Shows the edges of what can be walked on, and the costs that are not 1.
class NavDebugDraw final : public corgi::System {
public:
    static constexpr const char* channel = "navigation";
    corgi::Phase phase() const override { return corgi::Phase::Structure; }
    void run(corgi::World& world, const corgi::FrameTime&) override {
        beagle::DebugDraw& draw = world.debugDraw();
        if (!draw.isEnabled(channel)) {
            return;
        }
        world.each<NavGrid>([&](NavGrid& grid) {
            if (grid.update().ok() && grid.map().area()) {
                show(grid, draw);
            }
        });
    }

private:
    static void show(const NavGrid& grid, beagle::DebugDraw& draw) {
        constexpr Color color{0.3f, 0.8f, 1.0f, 0.8f};
        const NavMap& map = grid.map();
        const CellArea area = *map.area();
        const auto point = [&](std::int32_t x, std::int32_t y) {
            return grid.frame().toWorld({static_cast<float>(x), static_cast<float>(y)});
        };
        const auto isFree = [&](std::int32_t x, std::int32_t y) { return map.cost({x, y}) > 0.0f; };
        // Edges in a line are drawn as one.
        for (std::int32_t y = area.low.y; y <= area.high.y + 1; ++y) {
            for (std::int32_t x = area.low.x; x <= area.high.x; ++x) {
                const std::int32_t first = x;
                while (x <= area.high.x && isFree(x, y) != isFree(x, y - 1)) {
                    ++x;
                }
                if (x > first) {
                    draw.line(channel, point(first, y), point(x, y), color);
                }
            }
        }
        for (std::int32_t x = area.low.x; x <= area.high.x + 1; ++x) {
            for (std::int32_t y = area.low.y; y <= area.high.y; ++y) {
                const std::int32_t first = y;
                while (y <= area.high.y && isFree(x, y) != isFree(x - 1, y)) {
                    ++y;
                }
                if (y > first) {
                    draw.line(channel, point(x, first), point(x, y), color);
                }
            }
        }
        for (std::int32_t y = area.low.y; y <= area.high.y; ++y) {
            for (std::int32_t x = area.low.x; x <= area.high.x; ++x) {
                if (const float cost = map.cost({x, y}); cost > 1.0f) {
                    draw.text(channel, point(x, y), std::format("{:g}", cost), color);
                }
            }
        }
    }
};

}  // namespace

void BloodhoundModule::registerTypes(collie::TypeRegistry& registry) {
    registry.struct_<FindPathOptions>("FindPathOptions")
        .description("How NavGrid searches a path.")
        .property("size", &FindPathOptions::size,
                  Attr::tooltip("How many tiles the unit is wide and high. 1 by default"))
        .property("nearest", &FindPathOptions::nearest,
                  Attr::tooltip("Whether a target that cannot be reached is replaced by the nearest place that can"))
        .property("maxCost", &FindPathOptions::maxCost, Attr::tooltip("Gives up beyond this cost"));
    registry.struct_<PathUnit>("PathUnit")
        .description("Who follows a path.")
        .property("size", &PathUnit::size, Attr::tooltip("How many tiles the unit is wide and high. 1 by default"));
    registry.struct_<NavPath>("NavPath")
        .description("A path that NavGrid has found.")
        .property("points", &NavPath::points,
                  Attr::tooltip("World positions, from the start to the end. Those in a straight line are left out"))
        .property("cost", &NavPath::cost, Attr::tooltip("The sum of the costs of all steps"))
        .property("complete", &NavPath::complete, Attr::tooltip("False if it only leads near the target"));
    registry.object<PathRequest>("PathRequest")
        .description("A search for a path that is going on.")
        .method("cancel", &PathRequest::cancel, {}, "Ends the search. Its function is not called.");
    registry.event<NavChanged>("NavChanged")
        .description("Sent to the object of a NavGrid when changed tiles make a difference for paths, once per frame.")
        .property("area", &NavChanged::area, Attr::tooltip("The world area around the changed tiles"));
    registry.component<NavGrid>("NavGrid")
        .category("Tiles")
        .description("Finds paths across the tilemaps of its object and everything below it.")
        .property("diagonal", &NavGrid::diagonal, &NavGrid::setDiagonal,
                  Attr::tooltip("Allows diagonal steps, which cost 1.41 times as much"))
        .property("costProperty", &NavGrid::costProperty, &NavGrid::setCostProperty,
                  Attr::tooltip("The tile property that says how much a step onto the tile costs. 1 without it"))
        .method("findPath", &NavGrid::findPath, {"from", "to", "onPath", "options"},
                "Searches a path in the background, and calls the function with a NavPath in a later frame, or with nil "
                "if there is none.")
        .waitMethod<std::optional<NavPath>>("waitForPath", &NavGrid::waitForPath, {"from", "to", "options", "onPath"},
                                            "The same in a task, which waits for the path.")
        .method("isPathClear", &NavGrid::isPathClear, {"path", "options"},
                "Whether every step of a path is still free.")
        .method("costAt", &NavGrid::costAt, {"position"},
                "The cost of a step onto the tile at a world position, or nil if it is blocked.");
}

void BloodhoundModule::addSystems(corgi::World& world) {
    auto& service = world.addService<NavService>(world);
    world.addSystem<NavSystem>(service);
    world.addSystem<NavDebugDraw>();
}

}  // namespace mutt::bloodhound
