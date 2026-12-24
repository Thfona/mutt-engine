#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/text.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/papillon/layout.h"

// What is drawn in the place of an element, and what players can press. See docs/specs/papillon.md §4.

namespace mutt::papillon {

enum class FillDirection : std::uint8_t { Right, Left, Up, Down };

// An image, or a plain rectangle.
class UIImage final : public corgi::Component {
public:
    const labrador::AssetRef<dalmatian::Texture>& sprite() const { return sprite_; }
    void setSprite(labrador::AssetRef<dalmatian::Texture> sprite) { sprite_ = std::move(sprite); }
    Color tint() const { return tint_; }
    void setTint(Color tint) { tint_ = tint; }
    // Edges that do not stretch, in pixels of the image. A pixel covers one UI unit there.
    Sides border() const { return border_; }
    void setBorder(Sides border) { border_ = border; }
    bool keepAspect() const { return keepAspect_; }
    void setKeepAspect(bool keep) { keepAspect_ = keep; }
    float fill() const { return fill_; }
    void setFill(float fill) { fill_ = fill; }
    FillDirection fillDirection() const { return fillDirection_; }
    void setFillDirection(FillDirection direction) { fillDirection_ = direction; }
    // Draws with the shader of a game in place of the engine's own.
    const labrador::AssetRef<dalmatian::MaterialAsset>& material() const { return material_.asset(); }
    void setMaterial(labrador::AssetRef<dalmatian::MaterialAsset> material) { material_.setAsset(std::move(material)); }
    // Changes a value of the material for this component only.
    Result<void> setValue(const std::string& name, const collie::Var& value) { return material_.setValue(name, value); }
    void clearValues() { material_.clearValues(); }
    const dalmatian::MaterialChoice& materialChoice() const { return material_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    labrador::AssetRef<dalmatian::Texture> sprite_;
    Color tint_;
    Sides border_;
    bool keepAspect_ = false;
    float fill_ = 1.0f;
    FillDirection fillDirection_ = FillDirection::Right;
    dalmatian::MaterialChoice material_;
};

enum class VerticalAlign : std::uint8_t { Top, Middle, Bottom };
enum class TextOverflow : std::uint8_t { Show, Shrink };

class UIText final : public corgi::Component {
public:
    const std::string& text() const { return block_.text(); }
    void setText(std::string text);
    // Empty means the default font of the project.
    const labrador::AssetRef<dalmatian::Font>& font() const { return block_.font(); }
    void setFont(labrador::AssetRef<dalmatian::Font> font);
    // The height of a line.
    float size() const { return size_; }
    void setSize(float size);
    Color color() const { return color_; }
    void setColor(Color color) { color_ = color; }
    dalmatian::TextAlign align() const { return align_; }
    void setAlign(dalmatian::TextAlign align) { align_ = align; }
    VerticalAlign verticalAlign() const { return verticalAlign_; }
    void setVerticalAlign(VerticalAlign align) { verticalAlign_ = align; }
    bool wrap() const { return wrap_; }
    void setWrap(bool wrap);
    TextOverflow overflow() const { return overflow_; }
    void setOverflow(TextOverflow overflow);

    // The height of a line that is used in an element of this size.
    float usedSize(dalmatian::TextFonts& fonts, Vec2 element);
    // The matrix has its origin at the centre of the element, and leads to pixels of the screen.
    void draw(dalmatian::TextFonts& fonts, const dalmatian::SortKey& key, const Affine2& matrix, Vec2 element,
              dalmatian::RenderList& list);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    // Whether the text fits with lines of this height. Also prepares it for drawing.
    bool fits(dalmatian::TextFonts& fonts, Vec2 element, float size);

    dalmatian::TextBlock block_;
    float size_ = 24.0f;
    Color color_;
    dalmatian::TextAlign align_ = dalmatian::TextAlign::Center;
    VerticalAlign verticalAlign_ = VerticalAlign::Middle;
    bool wrap_ = true;
    TextOverflow overflow_ = TextOverflow::Show;
    // What usedSize found out last, and for what.
    float usedSize_ = 0.0f;
    Vec2 usedFor_;
    const dalmatian::Font* usedFont_ = nullptr;
};

// What a player can choose with a pointer, a keyboard, or a gamepad.
class UIControl : public corgi::Component {
public:
    bool interactable() const { return interactable_; }
    void setInteractable(bool interactable) { interactable_ = interactable; }

    // The element that a direction leads to. Empty means the nearest one that way.
    Handle<corgi::GameObject> up() const { return up_; }
    void setUp(Handle<corgi::GameObject> object) { up_ = object; }
    Handle<corgi::GameObject> down() const { return down_; }
    void setDown(Handle<corgi::GameObject> object) { down_ = object; }
    Handle<corgi::GameObject> left() const { return left_; }
    void setLeft(Handle<corgi::GameObject> object) { left_ = object; }
    Handle<corgi::GameObject> right() const { return right_; }
    void setRight(Handle<corgi::GameObject> object) { right_ = object; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    bool interactable_ = true;
    Handle<corgi::GameObject> up_;
    Handle<corgi::GameObject> down_;
    Handle<corgi::GameObject> left_;
    Handle<corgi::GameObject> right_;
};

// Can be pressed. It changes how the UIImage on the same object looks.
class UIButton final : public UIControl {
public:
    enum class State { Normal, Hover, Pressed, Disabled, Focus };
    struct Look {
        // Laid over the visible part of the image, as strongly as its opacity.
        Color tint;
        // The normal one if empty.
        labrador::AssetRef<dalmatian::Texture> sprite{};
    };

    template <State state>
    Color tint() const {
        return look(state).tint;
    }
    template <State state>
    void setTint(Color tint) {
        look(state).tint = tint;
    }
    template <State state>
    const labrador::AssetRef<dalmatian::Texture>& sprite() const {
        return look(state).sprite;
    }
    template <State state>
    void setSprite(labrador::AssetRef<dalmatian::Texture> sprite) {
        look(state).sprite = std::move(sprite);
    }
    const Look& look(State state) const { return looks_[static_cast<std::size_t>(state)]; }

    // Of a button that nobody has changed.
    static Color defaultTint(State state) {
        constexpr Color tints[5]{{1, 1, 1, 0}, {1, 1, 1, 0.25f}, {0, 0, 0, 0.35f}, {0.5f, 0.5f, 0.5f, 0.6f}, {1, 1, 1, 0.25f}};
        return tints[static_cast<std::size_t>(state)];
    }

private:
    Look& look(State state) { return looks_[static_cast<std::size_t>(state)]; }

    Look looks_[5]{{defaultTint(State::Normal)},
                   {defaultTint(State::Hover)},
                   {defaultTint(State::Pressed)},
                   {defaultTint(State::Disabled)},
                   {defaultTint(State::Focus)}};
};

class FieldEdit;

// One line that the player can change. The UIText on the same object says how it looks, and its own text is not shown.
class UITextField final : public UIControl {
public:
    const std::string& text() const { return text_; }
    // In one line. The length does not matter here.
    void setText(const std::string& text);
    const std::string& placeholder() const { return placeholder_; }
    void setPlaceholder(std::string text) { placeholder_ = std::move(text); }
    // In visible characters. 0 is no limit.
    int maxLength() const { return maxLength_; }
    void setMaxLength(int length) { maxLength_ = length; }
    bool password() const { return password_; }
    void setPassword(bool password) { password_ = password; }
    Color caretColor() const { return caretColor_; }
    void setCaretColor(Color color) { caretColor_ = color; }
    Color selectionColor() const { return selectionColor_; }
    void setSelectionColor(Color color) { selectionColor_ = color; }

    // --- Used by the UiService ---

    struct Drawing {
        dalmatian::TextFonts& fonts;
        dalmatian::RenderList& list;
        // Three numbers from here on are free.
        std::uint64_t number;
        Affine2 matrix;  // as for UIText
        Vec2 element;
        dalmatian::TextureId white;
    };
    // The line, and the caret from its left, after the matrix.
    struct CaretPlace {
        Rect line;
        float caret = 0.0f;
    };
    // The edit is empty unless the player is changing this field.
    CaretPlace draw(const UIText& style, const FieldEdit* edit, const Drawing& drawing);
    // The offset in the text that is closest to a place in the element, as it was drawn last.
    std::size_t offsetAt(float x) const;
    // Where visible characters start, and the end.
    std::vector<std::size_t> stopsOf(dalmatian::TextFonts& fonts, const UIText& style, const std::string& text) const;

private:
    std::string text_;
    std::string placeholder_;
    int maxLength_ = 0;
    bool password_ = false;
    Color caretColor_ = Color::white();
    Color selectionColor_{0.2f, 0.45f, 1.0f, 0.5f};

    dalmatian::TextBlock block_;
    float scroll_ = 0.0f;
    // From the centre of the element, with offsets in the text.
    std::vector<std::pair<std::size_t, float>> drawn_;
};

// --- Events. They are sent to the object of the button or text field, and the last one to that of the canvas. ---

struct Clicked {
    Handle<corgi::Component> button;
};
struct Hovered {
    Handle<corgi::Component> button;
};
struct Focused {
    Handle<corgi::Component> button;
};
// These two are sent to the object of the field.
struct TextChanged {
    Handle<corgi::Component> field;
};
struct TextSubmitted {
    Handle<corgi::Component> field;
};
struct Cancelled {
    Handle<corgi::Component> canvas;
};

}  // namespace mutt::papillon
