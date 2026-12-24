#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "mutt/dalmatian/camera.h"
#include "mutt/shepherd/command.h"
#include "mutt/shepherd/selection.h"

// Moving, turning, and scaling the selection with handles. See docs/specs/shepherd.md §4.2.

namespace mutt::shepherd {

enum class TransformTool { Select, Move, Rotate, Scale };
// Whether handles follow the world or the most recently selected object. Scaling always follows the object.
enum class HandleAxes { World, Object };
// Both moves freely or scales both axes together. Ring turns.
enum class TransformHandle { None, X, Y, Both, Ring };

struct SnapSettings {
    bool enabled = false;
    float grid = 0.5f;
    float rotation = 15.0f;  // degrees
    float scale = 0.1f;
    float canvas = 10.0f;    // UI units
    friend bool operator==(const SnapSettings&, const SnapSettings&) = default;
};

// Where the handles are.
struct HandleFrame {
    Vec2 center;
    Vec2 xAxis{1.0f, 0.0f};  // of length 1
    Vec2 yAxis{0.0f, 1.0f};
};

// The lengths of the handles in world units. The Scene view keeps them the same size on the screen.
struct HandleSize {
    float length = 1.0f;     // of the arrows, and the radius of the ring
    float square = 0.15f;    // half the side of the square in the middle
    float tolerance = 0.1f;  // how far from a line the pointer can be
};

// Empty if nothing that exists is selected.
std::optional<HandleFrame> handleFrame(const SceneObjects& document, const Selection& selection, TransformTool tool,
                                       HandleAxes axes);
// The handle at a world position.
TransformHandle handleAt(const HandleFrame& frame, const HandleSize& size, TransformTool tool, Vec2 point);

// One drag of a handle, which is one undo step. Values always come from the state at the start, so that errors do not
// add up and snapped objects land exactly on the grid.
class HandleDrag {
public:
    virtual ~HandleDrag() = default;
    HandleDrag(const HandleDrag&) = delete;
    HandleDrag& operator=(const HandleDrag&) = delete;

    virtual void update(Vec2 pointer, const SnapSettings& snap) = 0;
    Result<void> commit() { return edit_.commit(); }
    void cancel() { edit_.cancel(); }
    // None if it is no handle of the transform tools.
    virtual TransformHandle handle() const { return TransformHandle::None; }

protected:
    HandleDrag(Document& document, std::string name) : edit_(document, std::move(name)) {}
    CommandScope edit_;
};

class TransformDrag final : public HandleDrag {
public:
    // The tool must have the handle, and something must be selected.
    TransformDrag(Document& document, const Selection& selection, TransformTool tool, TransformHandle handle,
                  HandleAxes axes, const HandleSize& size, Vec2 start);

    void update(Vec2 pointer, const SnapSettings& snap) override;
    const HandleFrame& frame() const { return frame_; }
    TransformHandle handle() const override { return handle_; }

private:
    struct Target {
        Id64 id;
        Vec2 position;  // in the world
        float rotation;
        float localRotation;
        Vec2 scale;  // local
    };

    void move(Vec2 pointer, const SnapSettings& snap);
    void rotate(Vec2 pointer, const SnapSettings& snap);
    void scale(Vec2 pointer, const SnapSettings& snap);
    void place(const Target& target, Vec2 worldPosition);

    Document& document_;
    TransformHandle handle_;
    bool scaling_ = false;
    HandleSize size_;
    Vec2 start_;
    HandleFrame frame_;
    std::vector<Target> targets_;
    std::size_t primary_ = 0;  // the most recently selected one, which snaps
    float angle_ = 0.0f;       // turned so far, in degrees
    Vec2 last_;
};

// --- The bounds of a camera ---

// A side or corner, such as {-1, 1} for the top left. {0, 0} moves the whole area.
struct AreaHandle {
    int x = 0;
    int y = 0;
    friend bool operator==(const AreaHandle&, const AreaHandle&) = default;
};
// The whole area is moved by a square in its middle.
std::optional<AreaHandle> areaHandleAt(const Rect& area, const HandleSize& size, Vec2 point);

class BoundsDrag final : public HandleDrag {
public:
    // The camera must have bounds.
    BoundsDrag(Document& document, const dalmatian::Camera& camera, AreaHandle handle, Vec2 start);
    // Snapped sides land on the grid. A side stops before the opposite one.
    void update(Vec2 pointer, const SnapSettings& snap) override;

private:
    Id64 object_;
    Id64 camera_;
    Rect area_;
    AreaHandle handle_;
    Vec2 start_;
};

// --- Distances ---

// A property that is a distance around an object, such as how far a sound reaches. Its circle can be dragged.
struct Reach {
    Id64 object;
    Id64 component;
    std::string property;
    Vec2 center;
    float radius = 0.0f;
};
// Those of the object, which must exist.
std::vector<Reach> reachesOf(const SceneObjects& objects, Id64 object);
// The one with its circle under the point. nullptr if there is none.
const Reach* reachAt(const std::vector<Reach>& reaches, const HandleSize& size, Vec2 point);

class ReachDrag final : public HandleDrag {
public:
    ReachDrag(Document& document, Reach reach);
    // A snapped distance is a multiple of the grid.
    void update(Vec2 pointer, const SnapSettings& snap) override;

private:
    Reach reach_;
};

}  // namespace mutt::shepherd
