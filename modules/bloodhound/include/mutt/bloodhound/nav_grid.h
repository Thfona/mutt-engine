#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mutt/bloodhound/nav_map.h"
#include "mutt/corgi/component.h"

namespace mutt::bloodhound {

struct FindPathOptions {
    int size = 1;
    bool nearest = false;
    std::optional<float> maxCost{};
};
struct PathUnit {
    int size = 1;
};

// What a search finds.
struct NavPath {
    std::vector<Vec2> points;  // in the world
    float cost = 0.0f;
    bool complete = true;
};

// Sent to the object of a grid when tiles have changed what can be walked on.
struct NavChanged {
    Rect area;  // in the world
};

// A search that is going on.
class PathRequest final : public collie::Reflected {
public:
    // Its function will not be called.
    void cancel() { cancelled_ = true; }
    bool isCancelled() const { return cancelled_; }

private:
    bool cancelled_ = false;
};

// Finds paths across the tilemaps of its object and the descendants. See docs/specs/bloodhound.md.
class NavGrid final : public corgi::Component {
public:
    // Where the cells are in the world.
    struct Frame {
        Vec2 origin;
        Vec2 cell{1.0f, 1.0f};
        // Measured in cells.
        Vec2 toCells(Vec2 position) const { return {(position.x - origin.x) / cell.x, (position.y - origin.y) / cell.y}; }
        Vec2 toWorld(Vec2 cells) const { return {origin.x + cells.x * cell.x, origin.y + cells.y * cell.y}; }
    };

    bool diagonal() const { return diagonal_; }
    void setDiagonal(bool diagonal) { diagonal_ = diagonal; }
    const std::string& costProperty() const { return costProperty_; }
    void setCostProperty(std::string name);

    // Calls the function in a later frame, with a path or nothing.
    Result<std::shared_ptr<PathRequest>> findPath(Vec2 from, Vec2 to, std::shared_ptr<collie::Callback> function,
                                                  const std::optional<FindPathOptions>& options);
    // The same for a task. The function is called in any case, also if the grid is destroyed.
    Result<void> waitForPath(Vec2 from, Vec2 to, const std::optional<FindPathOptions>& options,
                             std::shared_ptr<collie::Callback> function);
    Result<bool> isPathClear(const NavPath& path, const std::optional<PathUnit>& options);
    // Empty if the cell is blocked.
    Result<std::optional<float>> costAt(Vec2 position);

    std::string problem() const override;

    // Follows the tiles. The error says why there is no grid.
    Result<void> update();
    // As of the last update. It never changes, because a changed grid gets a new one.
    std::shared_ptr<const NavMap> share();
    const NavMap& map() const { return *map_; }
    const Frame& frame() const { return frame_; }
    // Around what has changed since the last call, in the world.
    std::optional<Rect> takeChange();

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    struct Layer {
        Handle<corgi::Component> tilemap;
        Cell offset;  // of its cells on the grid
        std::uint64_t revision = 0;
        bool sameAs(const Layer& other) const { return tilemap == other.tilemap && offset == other.offset; }
    };
    struct Found {
        Frame frame;
        std::vector<Layer> layers;
        std::vector<dachshund::Tilemap*> tilemaps;
    };

    Result<void> findLayers(Found& found) const;
    // The cells that the tiles cover. Empty if there are no tiles, and an error if there are too many cells.
    static Result<std::optional<CellArea>> areaOf(const Found& found);
    void rebuild(const Found& found, const std::optional<CellArea>& area);
    // Calculates the cells of an area again, and returns the area that differs.
    std::optional<CellArea> refill(NavMap& map, const Found& found, const CellArea& area) const;
    void noteChange(const CellArea& cells);

    bool diagonal_ = true;
    std::string costProperty_ = "cost";

    std::shared_ptr<NavMap> map_ = std::make_shared<NavMap>();
    bool isShared_ = false;   // so a change needs a copy
    bool isKnown_ = false;    // whether the map belongs to the layers
    bool isStale_ = false;    // because of the cost property
    std::vector<Layer> layers_;
    Found found_;  // by the last update. Kept so that a frame without changes needs no memory
    Frame frame_;
    std::optional<Rect> change_;
};

}  // namespace mutt::bloodhound
