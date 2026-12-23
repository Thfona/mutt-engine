#pragma once

#include <memory>
#include <optional>
#include <span>
#include <vector>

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
class TransformDrag {
public:
    // The tool must have the handle, and something must be selected.
    TransformDrag(Document& document, const Selection& selection, TransformTool tool, TransformHandle handle,
                  HandleAxes axes, const HandleSize& size, Vec2 start);

    void update(Vec2 pointer, const SnapSettings& snap);
    Result<void> commit() { return edit_.commit(); }
    void cancel() { edit_.cancel(); }

    const HandleFrame& frame() const { return frame_; }
    TransformHandle handle() const { return handle_; }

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
    CommandScope edit_;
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

}  // namespace mutt::shepherd
