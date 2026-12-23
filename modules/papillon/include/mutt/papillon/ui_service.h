#pragma once

#include <array>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "mutt/corgi/world.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/papillon/elements.h"
#include "mutt/vizsla/input_service.h"

namespace mutt::papillon {

class CanvasLayout;

// Lays out, draws, and controls the UI of one world. What scripts know as UI. See docs/specs/papillon.md §5.
class UiService final : public collie::Reflected, public vizsla::InputFilter {
public:
    UiService(corgi::World& world, dalmatian::RenderingService& rendering, vizsla::InputService& input);
    ~UiService() override;

    // The object must have a UIButton. If it cannot be used once the canvas is drawn, the focus goes elsewhere.
    Result<void> focus(Handle<corgi::GameObject> object);
    // Empty if nothing is in focus.
    Handle<corgi::GameObject> focused() const { return focused_.object; }
    void clearFocus();

    // Where an element was in the last frame, in pixels of the picture from its top left, with Y down. This is the box
    // around it if it is turned. Empty if it is not shown.
    std::optional<Rect> place(Handle<corgi::GameObject> object) const;

    // --- Used by the systems of Papillon ---

    Decision decide(const Pointer& pointer) override;
    // Handles the actions of the UI, and then sends the events of the frame.
    void update(const corgi::FrameTime& time);
    void draw();

private:
    struct Focus {
        Handle<corgi::GameObject> object;
        Handle<corgi::GameObject> canvas;
        // In the picture. For finding the nearest element when this one is gone.
        Vec2 center;
    };
    // An element of a canvas, by their indices.
    struct Element {
        std::size_t canvas;
        std::size_t node;
    };
    using Event = std::variant<Clicked, Hovered, Focused, Cancelled>;

    // Positions inside this class are pixels of the picture from its bottom left, with Y up.
    void arrange();
    void resolveFocus();
    void drawElements();
    void drawImage(const UIImage& image, const UIButton* button, UIButton::State state, const Affine2& matrix, Vec2 size,
                   std::uint64_t number);

    const UIButton* interactive(const CanvasLayout& canvas, std::size_t node) const;
    std::optional<Element> find(Handle<corgi::GameObject> object) const;
    // The topmost element at a point that keeps the pointer from what is behind it.
    std::optional<Element> hit(Vec2 point) const;
    // Whether the canvas takes part in input now.
    bool listens(const CanvasLayout& canvas) const;
    // The modal canvas on top. Those below it receive no input.
    std::optional<std::size_t> modal() const;
    std::size_t firstListening() const { return modal().value_or(0); }

    Rect boundsOf(Element element) const;
    void setFocus(Element element);
    void focusFirst(std::size_t canvas);
    void focusNearest(std::size_t canvas, Vec2 center);
    // Goes back to what was in focus before another canvas took over, if there is something.
    void restoreFocus();
    // Up, down, left, and right are 0 to 3.
    std::optional<Element> neighbour(Element from, int direction) const;
    void move(int direction);
    void navigate(const corgi::FrameTime& time);
    UIButton::State stateOf(Handle<corgi::GameObject> object, const UIButton& button) const;
    Vec2 toPicture(Vec2 window) const;
    void sendEvents();

    corgi::World& world_;
    dalmatian::RenderingService& rendering_;
    vizsla::InputService& input_;

    std::vector<std::unique_ptr<CanvasLayout>> canvases_;  // from back to front
    std::uint64_t structureRevision_ = 0;
    Vec2 picture_;
    dalmatian::TextureId white_ = dalmatian::TextureId::None;
    dalmatian::RenderList list_;

    Focus focused_;
    bool requested_ = false;       // by a script, since the last frame
    bool focusFromPointer_ = false;  // while nothing else had it
    Handle<corgi::GameObject> modalObject_;
    Handle<corgi::GameObject> hovered_;
    Handle<corgi::GameObject> pointed_;  // under the pointer, whether or not it is highlighted
    Handle<corgi::GameObject> pressed_;  // by the pointer
    Handle<corgi::GameObject> accepted_;  // while the action is held
    std::optional<int> repeating_;
    float untilRepeat_ = 0.0f;
    std::vector<Event> events_;
};

}  // namespace mutt::papillon
