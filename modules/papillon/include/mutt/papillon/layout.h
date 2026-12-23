#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/basenji/math.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/component.h"

// Where the elements of a canvas are. See docs/specs/papillon.md §2 and §3. Lengths are in UI units.

namespace mutt::papillon {

enum class HorizontalAnchor : std::uint8_t { Left, Center, Right, Stretch };
enum class VerticalAnchor : std::uint8_t { Top, Center, Bottom, Stretch };
enum class StackDirection : std::uint8_t { Row, Column };
enum class StackAlign : std::uint8_t { Start, Center, End, Stretch };
enum class StackDistribute : std::uint8_t { Start, Center, End, Space };

// One length for each side. Files and scripts write it as a list: left, top, right, bottom.
struct Sides {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    friend bool operator==(const Sides&, const Sides&) = default;
};

// Shows the elements among its descendants on the screen, above the world.
class Canvas final : public corgi::Component {
public:
    Vec2 referenceSize() const { return referenceSize_; }
    void setReferenceSize(Vec2 size);
    int order() const { return order_; }
    void setOrder(int order) { order_ = order; }
    bool modal() const { return modal_; }
    void setModal(bool modal) { modal_ = modal; }
    Handle<corgi::GameObject> firstFocus() const { return firstFocus_; }
    void setFirstFocus(Handle<corgi::GameObject> object) { firstFocus_ = object; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    Vec2 referenceSize_{1280, 720};
    int order_ = 0;
    bool modal_ = false;
    Handle<corgi::GameObject> firstFocus_;
};

// The place of an element in its parent.
class UIRect final : public corgi::Component {
public:
    HorizontalAnchor horizontal() const { return horizontal_; }
    void setHorizontal(HorizontalAnchor anchor) { change(horizontal_, anchor); }
    VerticalAnchor vertical() const { return vertical_; }
    void setVertical(VerticalAnchor anchor) { change(vertical_, anchor); }
    // Inwards from the anchored edge. For a centred element, to the right and up.
    Vec2 offset() const { return offset_; }
    void setOffset(Vec2 offset) { change(offset_, offset); }
    Vec2 size() const { return size_; }
    void setSize(Vec2 size) { change(size_, size); }
    // The gaps in a direction that stretches.
    Sides margins() const { return margins_; }
    void setMargins(Sides margins) { change(margins_, margins); }
    bool blocksPointer() const { return blocksPointer_; }
    void setBlocksPointer(bool blocks) { change(blocksPointer_, blocks); }

    // Increases with every change.
    std::uint64_t revision() const { return revision_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    template <class T>
    void change(T& member, const T& value) {
        if (member != value) {
            member = value;
            ++revision_;
        }
    }

    HorizontalAnchor horizontal_ = HorizontalAnchor::Center;
    VerticalAnchor vertical_ = VerticalAnchor::Center;
    Vec2 offset_;
    Vec2 size_{100, 100};
    Sides margins_;
    bool blocksPointer_ = false;
    std::uint64_t revision_ = 0;
};

// The part of a UIRect that says where an element is.
struct RectPlace {
    Vec2 offset{};
    Vec2 size{};
    Sides margins{};
    friend bool operator==(const RectPlace&, const RectPlace&) = default;
};
// What an element needs to cover a box inside a parent of this size, for the editor. The centre counts from the centre of
// the parent, with Y up. What has no effect with these anchors stays as it is.
RectPlace placeFor(HorizontalAnchor horizontal, VerticalAnchor vertical, RectPlace current, Vec2 parent, Vec2 center,
                   Vec2 size);

// Arranges the children of its object in a row or a column.
class UIStack final : public corgi::Component {
public:
    StackDirection direction() const { return direction_; }
    void setDirection(StackDirection direction) { change(direction_, direction); }
    float spacing() const { return spacing_; }
    void setSpacing(float spacing) { change(spacing_, spacing); }
    Sides padding() const { return padding_; }
    void setPadding(Sides padding) { change(padding_, padding); }
    // Across the direction.
    StackAlign align() const { return align_; }
    void setAlign(StackAlign align) { change(align_, align); }
    // Along the direction.
    StackDistribute distribute() const { return distribute_; }
    void setDistribute(StackDistribute distribute) { change(distribute_, distribute); }
    bool fit() const { return fit_; }
    void setFit(bool fit) { change(fit_, fit); }

    std::uint64_t revision() const { return revision_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    template <class T>
    void change(T& member, const T& value) {
        if (member != value) {
            member = value;
            ++revision_;
        }
    }

    StackDirection direction_ = StackDirection::Column;
    float spacing_ = 0.0f;
    Sides padding_;
    StackAlign align_ = StackAlign::Center;
    StackDistribute distribute_ = StackDistribute::Start;
    bool fit_ = false;
    std::uint64_t revision_ = 0;
};

}  // namespace mutt::papillon

namespace mutt::collie {

template <>
struct TypeTraits<papillon::Sides> {
    static PropertyType describe(const TypeRegistry& registry) {
        return {.kind = Kind::Array, .element = std::make_shared<const PropertyType>(TypeTraits<float>::describe(registry)),
                .parts = {"Left", "Top", "Right", "Bottom"}};
    }
    static Var toVar(const TypeRegistry& registry, const papillon::Sides& value) {
        return TypeTraits<std::vector<float>>::toVar(registry, {value.left, value.top, value.right, value.bottom});
    }
    static Result<papillon::Sides> fromVar(const TypeRegistry& registry, const Var& var) {
        MUTT_TRY_ASSIGN(const auto list, TypeTraits<std::vector<float>>::fromVar(registry, var));
        if (list.size() != 4) {
            return Error(ErrorCode::InvalidArgument, "expected four numbers: left, top, right, bottom");
        }
        return papillon::Sides{list[0], list[1], list[2], list[3]};
    }
};

}  // namespace mutt::collie
