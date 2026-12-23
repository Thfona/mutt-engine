#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mutt/papillon/ui_service.h"
#include "mutt/shepherd/game_platform.h"
#include "mutt/shepherd/transform_tool.h"

// Editing the elements of a canvas, which the Scene view shows on its own. See docs/specs/shepherd.md §9.4.
//
// Positions on a canvas are UI units from its centre, with Y up.

namespace mutt::shepherd {

// The canvas that the most recently selected object belongs to. nullptr if it is outside of any.
const corgi::GameObject* canvasOf(const SceneObjects& scene, const Selection& selection);

// Window shapes to test a layout with. The first one is the window of the project.
std::vector<GameSize> canvasShapes(newfoundland::PixelSize projectWindow);
// The canvas in a window of this shape. Empty if the object has no Canvas.
std::optional<papillon::CanvasPreview> previewCanvas(const SceneObjects& scene, Id64 canvas, const GameSize& window);
// The size of the game's picture in that window, in pixels.
Vec2 pictureFor(const SceneObjects& scene, const GameSize& window);

// Its element for an object. nullptr if it shows none.
const papillon::CanvasPreview::Element* elementOf(const SceneObjects& scene, const papillon::CanvasPreview& canvas,
                                                  Id64 object);
// The elements at a point, from front to back, without the canvas itself.
std::vector<Id64> elementsAt(const SceneObjects& scene, const papillon::CanvasPreview& canvas, Vec2 point);
// Everything that touches an area, from front to back.
std::vector<Id64> elementsIn(const SceneObjects& scene, const papillon::CanvasPreview& canvas, const Rect& area);
// The box around the selected elements. Empty if none is shown.
std::optional<Rect> boundsOnCanvas(const SceneObjects& scene, const papillon::CanvasPreview& canvas,
                                   const Selection& selection);

// The middle and the axes of the most recently selected element. Empty for the canvas itself, which always covers the
// screen, and with the tool for moving also for an element whose place comes from a stack.
std::optional<HandleFrame> canvasFrame(const SceneObjects& scene, const papillon::CanvasPreview& canvas,
                                       const Selection& selection, TransformTool tool);
// The side or corner of an element at a point. The square in its middle is no part of it.
std::optional<AreaHandle> sideAt(const papillon::CanvasPreview::Element& element, const HandleSize& size, Vec2 point);

// Lines from an element to what it is anchored to. Empty for elements in a stack.
struct AnchorLine {
    Vec2 from;
    Vec2 to;
};
std::vector<AnchorLine> anchorLines(const SceneObjects& scene, const papillon::CanvasPreview& canvas, Id64 object);
// Gives elements other anchors, and changes their offsets and margins so that they stay where they are.
Result<void> setAnchors(Document& document, const papillon::CanvasPreview& canvas, std::span<const Id64> objects,
                        papillon::HorizontalAnchor horizontal, papillon::VerticalAnchor vertical);

// Moves, resizes, or turns the selected elements. Lengths land on whole units, or on the grid.
class CanvasDrag final : public HandleDrag {
public:
    // The tool must have the handle, and canvasFrame must not be empty.
    static std::unique_ptr<CanvasDrag> withTool(Document& document, const papillon::CanvasPreview& canvas,
                                                const Selection& selection, TransformTool tool, TransformHandle handle,
                                                Vec2 start);
    // Moves a side or corner of the most recently selected element. The opposite one stays where it is.
    static std::unique_ptr<CanvasDrag> withSide(Document& document, const papillon::CanvasPreview& canvas,
                                                const Selection& selection, AreaHandle side, Vec2 start);

    void update(Vec2 pointer, const SnapSettings& snap) override;
    TransformHandle handle() const override { return handle_; }

private:
    struct Target {
        Id64 object;
        Id64 rect;
        papillon::HorizontalAnchor horizontal{};
        papillon::VerticalAnchor vertical{};
        papillon::RectPlace place{};
        bool stacked = false;
        Vec2 parentSize{};
        Affine2 parent{};  // to the canvas
        Vec2 center{};     // from the one of the parent
        Vec2 size{};
        Vec2 scale{};
        float rotation = 0.0f;
    };

    CanvasDrag(Document& document, const papillon::CanvasPreview& canvas, const std::vector<Id64>& objects,
               const char* verb, const HandleFrame& frame, Vec2 start);

    void move(Vec2 pointer, float step);
    void resize(Vec2 pointer, float step);
    void rotate(Vec2 pointer, const SnapSettings& snap);
    void place(const Target& target, const papillon::RectPlace& place);

    TransformHandle handle_ = TransformHandle::None;
    std::optional<AreaHandle> side_;
    HandleFrame frame_;
    std::vector<Target> targets_;  // the most recently selected one is the last
    Vec2 start_;
    Vec2 last_;
    float angle_ = 0.0f;
};

}  // namespace mutt::shepherd
