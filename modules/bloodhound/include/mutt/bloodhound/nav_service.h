#pragma once

#include <deque>
#include <memory>
#include <optional>

#include "mutt/basenji/jobs.h"
#include "mutt/bloodhound/nav_grid.h"

namespace mutt::bloodhound {

// The searches of a world that have not been answered yet.
class NavService final : public collie::Reflected {
public:
    explicit NavService(corgi::World& world) : world_(world) {}
    ~NavService() override;

    struct Search {
        Vec2 from;
        Vec2 to;
        FindPathOptions options;
        std::shared_ptr<collie::Callback> function;
        bool always = false;  // whether the function is called without a path if the grid is gone
    };
    // The grid is up to date.
    std::shared_ptr<PathRequest> add(NavGrid& grid, Search search);
    // In step 1 of a frame: answers searches that have ended, in the order in which they began.
    void deliver();

private:
    struct Pending {
        Search search;
        std::shared_ptr<PathRequest> request;
        Handle<corgi::Component> grid;
        std::shared_ptr<const NavMap> map;
        Job<std::optional<CellPath>> job;
        bool repeated = false;
    };

    void start(Pending& pending, NavGrid& grid);

    corgi::World& world_;
    std::deque<Pending> pending_;
};

}  // namespace mutt::bloodhound
