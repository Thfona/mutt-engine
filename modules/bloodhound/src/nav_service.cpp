#include "mutt/bloodhound/nav_service.h"

#include <utility>

#include "mutt/corgi/world.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::bloodhound {
namespace {

collie::Var toVar(const std::optional<NavPath>& path) {
    if (!path) {
        return {};
    }
    collie::VarList points;
    points.reserve(path->points.size());
    for (const Vec2 point : path->points) {
        points.emplace_back(point);
    }
    return collie::VarStruct{{{"points", std::move(points)},
                              {"cost", static_cast<double>(path->cost)},
                              {"complete", path->complete}}};
}

bool isClear(const NavMap& map, const CellPath& path, int size) {
    for (std::size_t i = 0; i < path.cells.size(); ++i) {
        if (!map.isClear(path.cells[i == 0 ? 0 : i - 1], path.cells[i], size)) {
            return false;
        }
    }
    return true;
}

NavPath toWorld(const CellPath& path, const NavGrid::Frame& frame, const NavService::Search& search) {
    NavPath result{.points = {}, .cost = static_cast<float>(path.cost), .complete = path.complete};
    const float middle = static_cast<float>(search.options.size) * 0.5f;
    for (const Cell cell : path.cells) {
        result.points.push_back(
            frame.toWorld({static_cast<float>(cell.x) + middle, static_cast<float>(cell.y) + middle}));
    }
    if (path.complete && search.options.size == 1) {
        if (result.points.size() == 1) {
            result.points.push_back(search.to);
        } else {
            result.points.back() = search.to;
        }
    }
    return result;
}

}  // namespace

NavService::~NavService() {
    for (Pending& pending : pending_) {
        pending.job.cancel();
    }
}

std::shared_ptr<PathRequest> NavService::add(NavGrid& grid, Search search) {
    Pending& pending = pending_.emplace_back();
    pending.search = std::move(search);
    pending.request = std::make_shared<PathRequest>();
    pending.grid = grid.handle();
    start(pending, grid);
    return pending.request;
}

void NavService::start(Pending& pending, NavGrid& grid) {
    const FindPathOptions& options = pending.search.options;
    pending.map = grid.share();
    pending.job = {};
    const auto from = pending.map->freeCellNear(grid.frame().toCells(pending.search.from), options.size);
    if (!from) {
        return;
    }
    const Cell to = NavMap::cellUnder(grid.frame().toCells(pending.search.to), options.size);
    pending.job = world_.assets().jobs().submit(
        Priority::Normal,
        [map = pending.map, start = *from, to,
         search = SearchOptions{options.size, grid.diagonal(), options.nearest, options.maxCost}](
            JobContext& context) -> Result<std::optional<CellPath>> {
            return map->findPath(start, to, search, [&] { return context.cancelled(); });
        });
}

void NavService::deliver() {
    // The functions can begin new searches, which end in a later frame.
    for (std::size_t count = pending_.size(); count > 0; --count) {
        Pending& front = pending_.front();
        auto* grid = static_cast<NavGrid*>(world_.find(front.grid));
        if (front.request->isCancelled() || !grid || grid->isDestroyed()) {
            front.job.cancel();
            const Pending ended = std::move(front);
            pending_.pop_front();
            if (ended.search.always) {
                ended.search.function->call({}, {collie::Var()});
            }
            continue;
        }
        std::optional<NavPath> path;
        if (front.job) {
            if (!front.job.isDone()) {
                return;
            }
            const auto found = front.job.wait();
            if (found && *found) {
                if (!front.repeated && grid->update().ok() && front.map.get() != &grid->map() &&
                    !isClear(grid->map(), **found, front.search.options.size)) {
                    front.repeated = true;
                    start(front, *grid);
                    return;
                }
                path = toWorld(**found, grid->frame(), front.search);
            }
        }
        const Pending ended = std::move(front);
        pending_.pop_front();
        ended.search.function->call({}, {toVar(path)});
    }
}

}  // namespace mutt::bloodhound
