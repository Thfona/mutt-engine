#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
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
class FieldEdit;

// A canvas on its own, as the editor shows it. Lengths are in UI units, and positions count from the centre of the canvas,
// with Y up.
struct CanvasPreview {
    static constexpr std::size_t none = static_cast<std::size_t>(-1);

    struct Element {
        Handle<corgi::GameObject> object{};
        std::size_t parent = none;
        // A UIStack decides about its place.
        bool stacked = false;
        Vec2 size{};
        // From the centre of the element, before it is turned and scaled, to the canvas.
        Affine2 matrix{};

        Rect box() const { return {-size.x * 0.5f, -size.y * 0.5f, size.x, size.y}; }
    };
    Vec2 size{};
    // From back to front, and parents first. The first one is the canvas itself.
    std::vector<Element> elements{};
};

// Lays out, draws, and controls the UI of one world. What scripts know as UI. See docs/specs/papillon.md §5.
class UiService final : public collie::Reflected, public vizsla::InputFilter {
public:
    UiService(corgi::World& world, dalmatian::RenderingService& rendering, vizsla::InputService& input);
    ~UiService() override;

    // The object must have a UIButton or UITextField. If it cannot be used once the canvas is drawn, the focus goes elsewhere.
    Result<void> focus(Handle<corgi::GameObject> object);
    // Empty if nothing is in focus.
    Handle<corgi::GameObject> focused() const { return focused_.object; }
    void clearFocus();
    // Lets only one player use the UI, or everyone without one. As long as that player has no device, everyone can use it.
    Result<void> setPlayer(vizsla::InputService::Player player);
    // Empty if everyone can use the UI now.
    vizsla::InputService::Player player() const;

    // Where an element was in the last frame, in pixels of the picture from its top left, with Y down. This is the box
    // around it if it is turned. Empty if it is not shown.
    std::optional<Rect> place(Handle<corgi::GameObject> object) const;

    // --- For the editor. The canvas does not have to be active, and nothing in the world changes ---

    // How a canvas looks in a picture of this size, in pixels. Empty if the object has no Canvas.
    std::optional<CanvasPreview> preview(Handle<corgi::GameObject> canvas, Vec2 picture) const;
    // The view is in UI units around the centre of the canvas. Between beginFrame and endFrame only.
    Result<void> drawPreview(Handle<corgi::GameObject> canvas, Vec2 picture, const dalmatian::View& view,
                             const dalmatian::RenderTarget& target);

    // --- Used by the systems of Papillon ---

    Decision decide(const Pointer& pointer) override;
    void write(const std::string& text) override;
    void compose(const vizsla::Composition& composition) override;
    void edit(const vizsla::TextKey& key) override;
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
    using Event = std::variant<Clicked, Hovered, Focused, Cancelled, TextChanged, TextSubmitted>;

    // Positions inside this class are pixels of the picture from its bottom left, with Y up.
    void arrange();
    void resolveFocus();
    void drawElements();
    // The number is the one of the last element.
    void collect(const CanvasLayout& canvas, std::uint64_t& number);
    Result<void> prepareDrawing();
    std::unique_ptr<CanvasLayout> layoutAlone(Handle<corgi::GameObject> canvas, Vec2 picture, const Affine2& matrix) const;
    // The look of its button, if it has one.
    void drawImage(const UIImage& image, const UIButton::Look* look, const Affine2& matrix, Vec2 size,
                   std::uint64_t number);

    // --- Text fields ---

    void beginEditing(UITextField& field);
    // The field that the player is changing. Ends it if that is no longer possible.
    UITextField* editedField();
    void endEditing();
    // Tells the system where the text appears.
    void showTextInput(const UITextField::CaretPlace& place);
    // Takes over what an edit made of the text.
    void change(UITextField& field, std::optional<std::string> text);
    // The offset in its text that a point leads to.
    std::size_t offsetAt(const UITextField& field, Element element, Vec2 point) const;

    const UIControl* interactive(const CanvasLayout& canvas, std::size_t node) const;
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
    UIButton::State stateOf(Handle<corgi::GameObject> object, const UIControl& control) const;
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

    vizsla::InputService::Player player_;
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
    std::unique_ptr<FieldEdit> edit_;
};

}  // namespace mutt::papillon
