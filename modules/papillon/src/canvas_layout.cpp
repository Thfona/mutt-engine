#include "canvas_layout.h"

#include <algorithm>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/papillon/elements.h"

namespace mutt::papillon {
namespace {

template <class T>
const T* find(const corgi::World& world, Handle<corgi::Component> handle) {
    return static_cast<const T*>(world.find(handle));
}

// A start and a length.
struct Span {
    float start = 0.0f;
    float length = 0.0f;
};

enum class Side { Near, Middle, Far, Both };

// Along one direction of the parent. The offset leads inwards, and to the far side from the middle.
Span placeAlong(Side side, float parent, float length, float offset, float nearMargin, float farMargin) {
    switch (side) {
        case Side::Near: return {offset, length};
        case Side::Far: return {parent - offset - length, length};
        case Side::Both: return {nearMargin, std::max(parent - nearMargin - farMargin, 0.0f)};
        case Side::Middle: break;
    }
    return {(parent - length) * 0.5f + offset, length};
}

// From the top left of the parent, with Y down, to its centre, with Y up.
void put(CanvasLayout::Node& node, Vec2 parent, Span x, Span y) {
    node.size = {x.length, y.length};
    node.center = {x.start + (x.length - parent.x) * 0.5f, (parent.y - y.length) * 0.5f - y.start};
}

void placeInParent(CanvasLayout::Node& node, const UIRect& rect, Vec2 parent) {
    const Sides margins = rect.margins();
    // From the top, so the offset of a centred element is turned around.
    const float down = rect.vertical() == VerticalAnchor::Center ? -rect.offset().y : rect.offset().y;
    put(node, parent,
        placeAlong(static_cast<Side>(rect.horizontal()), parent.x, node.wanted.x, rect.offset().x, margins.left,
                   margins.right),
        placeAlong(static_cast<Side>(rect.vertical()), parent.y, node.wanted.y, down, margins.top, margins.bottom));
}

static_assert(static_cast<int>(HorizontalAnchor::Left) == static_cast<int>(Side::Near));
static_assert(static_cast<int>(HorizontalAnchor::Center) == static_cast<int>(Side::Middle));
static_assert(static_cast<int>(HorizontalAnchor::Right) == static_cast<int>(Side::Far));
static_assert(static_cast<int>(HorizontalAnchor::Stretch) == static_cast<int>(Side::Both));
static_assert(static_cast<int>(VerticalAnchor::Top) == static_cast<int>(Side::Near));
static_assert(static_cast<int>(VerticalAnchor::Center) == static_cast<int>(Side::Middle));
static_assert(static_cast<int>(VerticalAnchor::Bottom) == static_cast<int>(Side::Far));
static_assert(static_cast<int>(VerticalAnchor::Stretch) == static_cast<int>(Side::Both));
static_assert(static_cast<int>(StackAlign::Start) == static_cast<int>(Side::Near));
static_assert(static_cast<int>(StackAlign::Center) == static_cast<int>(Side::Middle));
static_assert(static_cast<int>(StackAlign::End) == static_cast<int>(Side::Far));
static_assert(static_cast<int>(StackAlign::Stretch) == static_cast<int>(Side::Both));

}  // namespace

RectPlace placeFor(HorizontalAnchor horizontal, VerticalAnchor vertical, RectPlace current, Vec2 parent, Vec2 center,
                   Vec2 size) {
    // The distances between the sides of the box and those of the parent.
    const Sides gaps{.left = (parent.x - size.x) * 0.5f + center.x,
                     .top = (parent.y - size.y) * 0.5f - center.y,
                     .right = (parent.x - size.x) * 0.5f - center.x,
                     .bottom = (parent.y - size.y) * 0.5f + center.y};
    if (horizontal == HorizontalAnchor::Stretch) {
        current.margins.left = gaps.left;
        current.margins.right = gaps.right;
    } else {
        current.size.x = size.x;
        current.offset.x = horizontal == HorizontalAnchor::Left    ? gaps.left
                           : horizontal == HorizontalAnchor::Right ? gaps.right
                                                                   : center.x;
    }
    if (vertical == VerticalAnchor::Stretch) {
        current.margins.top = gaps.top;
        current.margins.bottom = gaps.bottom;
    } else {
        current.size.y = size.y;
        current.offset.y = vertical == VerticalAnchor::Top      ? gaps.top
                           : vertical == VerticalAnchor::Bottom ? gaps.bottom
                                                                : center.y;
    }
    return current;
}

CanvasLayout::CanvasLayout(const Canvas& canvas, bool alone)
    : object_(canvas.gameObject().handle()), canvas_(canvas.handle()), alone_(alone) {}

template <class T>
Handle<corgi::Component> CanvasLayout::shownOn(const corgi::GameObject& object) const {
    const T* component = object.getComponent<T>();
    // On its own, only what is inside the canvas decides.
    const bool shown = component && (alone_ ? component->enabled() && (object.active() || object.handle() == object_)
                                            : component->isActive());
    return shown ? component->handle() : Handle<corgi::Component>();
}

const Canvas* CanvasLayout::canvas(const corgi::World& world) const { return find<Canvas>(world, canvas_); }

void CanvasLayout::add(corgi::GameObject& object, std::size_t parent) {
    const std::size_t index = nodes_.size();
    const auto button = shownOn<UIButton>(object);
    nodes_.push_back({.object = object.handle(),
                      .rect = shownOn<UIRect>(object),
                      .stack = shownOn<UIStack>(object),
                      .image = shownOn<UIImage>(object),
                      .text = shownOn<UIText>(object),
                      .control = button ? button : shownOn<UITextField>(object),
                      .parent = parent});
    std::size_t last = none;
    for (const auto& child : object.children()) {
        if (shownOn<Canvas>(*child)) {
            continue;  // on its own
        }
        if (!shownOn<UIRect>(*child)) {
            const bool hidesElements = child->active() && !child->isDestroyed() &&
                                       std::ranges::any_of(child->children(), [this](const auto& grandchild) {
                                           return static_cast<bool>(shownOn<UIRect>(*grandchild));
                                       });
            if (hidesElements) {
                beagle::logger().writeRepeating(
                    "papillon.rect", beagle::Severity::Warning, "papillon",
                    std::format("the elements in \"{}\" are not shown, because it has no UIRect", child->name()));
            }
            continue;
        }
        const std::size_t position = nodes_.size();
        (last == none ? nodes_[index].firstChild : nodes_[last].nextSibling) = position;
        last = position;
        add(*child, index);
    }
}

void CanvasLayout::rebuild(corgi::World& world) {
    nodes_.clear();
    rebuilt_ = true;
    if (corgi::GameObject* object = world.find(object_)) {
        treeRevision_ = object->treeRevision();
        add(*object, none);
    }
}

bool CanvasLayout::isOutdated(const corgi::World& world) const {
    const corgi::GameObject* object = world.find(object_);
    return !object || object->treeRevision() != treeRevision_;
}

void CanvasLayout::measure(const corgi::World& world, Node& node) {
    if (const auto* rect = find<UIRect>(world, node.rect)) {
        node.wanted = rect->size();
    }
    const auto* stack = find<UIStack>(world, node.stack);
    if (!stack || !stack->fit()) {
        return;
    }
    const bool isRow = stack->direction() == StackDirection::Row;
    float along = 0.0f;
    float across = 0.0f;
    for (std::size_t i = node.firstChild; i != none; i = nodes_[i].nextSibling) {
        const Vec2 child = nodes_[i].wanted;
        along += (isRow ? child.x : child.y) + (i == node.firstChild ? 0.0f : stack->spacing());
        across = std::max(across, isRow ? child.y : child.x);
    }
    const Sides padding = stack->padding();
    node.wanted = (isRow ? Vec2{along, across} : Vec2{across, along}) +
                  Vec2{padding.left + padding.right, padding.top + padding.bottom};
}

void CanvasLayout::placeInStack(const corgi::World& world, const Node& node, const UIStack& stack) {
    const bool isRow = stack.direction() == StackDirection::Row;
    const Sides padding = stack.padding();
    const Vec2 inner{std::max(node.size.x - padding.left - padding.right, 0.0f),
                     std::max(node.size.y - padding.top - padding.bottom, 0.0f)};
    const float room = isRow ? inner.x : inner.y;

    float used = 0.0f;
    int count = 0;
    for (std::size_t i = node.firstChild; i != none; i = nodes_[i].nextSibling) {
        used += isRow ? nodes_[i].wanted.x : nodes_[i].wanted.y;
        ++count;
    }
    float gap = stack.spacing();
    used += gap * static_cast<float>(std::max(count - 1, 0));
    const float left = room - used;
    float position = isRow ? padding.left : padding.top;
    switch (stack.distribute()) {
        case StackDistribute::Start: break;
        case StackDistribute::Center: position += left * 0.5f; break;
        case StackDistribute::End: position += left; break;
        case StackDistribute::Space:
            gap += count > 1 ? std::max(left, 0.0f) / static_cast<float>(count - 1) : 0.0f;
            break;
    }
    for (std::size_t i = node.firstChild; i != none; i = nodes_[i].nextSibling) {
        Node& child = nodes_[i];
        const auto* rect = find<UIRect>(world, child.rect);
        const bool stretches = rect && (isRow ? rect->vertical() == VerticalAnchor::Stretch
                                              : rect->horizontal() == HorizontalAnchor::Stretch);
        const Sides margins = stretches ? rect->margins() : Sides();
        const Side side = stretches ? Side::Both : static_cast<Side>(stack.align());
        const Span along{position, isRow ? child.wanted.x : child.wanted.y};
        Span across = placeAlong(side, isRow ? inner.y : inner.x, isRow ? child.wanted.y : child.wanted.x, 0.0f,
                                 isRow ? margins.top : margins.left, isRow ? margins.bottom : margins.right);
        across.start += isRow ? padding.top : padding.left;
        put(child, node.size, isRow ? along : across, isRow ? across : along);
        position += along.length + gap;
    }
}

float CanvasLayout::scaleFor(const Canvas& canvas, Vec2 picture) {
    const Vec2 reference = canvas.referenceSize();
    return std::min(picture.x / reference.x, picture.y / reference.y);
}

void CanvasLayout::update(corgi::World& world, Vec2 picture) {
    if (const Canvas* canvas = this->canvas(world)) {
        const float scale = scaleFor(*canvas, picture);
        update(world, picture / scale, {{scale, 0}, {0, scale}, picture * 0.5f});
    }
}

void CanvasLayout::update(corgi::World& world, Vec2 size, const Affine2& matrix) {
    if (nodes_.empty()) {
        return;
    }
    Inputs inputs{size};
    for (const Node& node : nodes_) {
        // Each only increases, so the sum differs after any change.
        const auto* rect = find<UIRect>(world, node.rect);
        const auto* stack = find<UIStack>(world, node.stack);
        inputs.revisions += (rect ? rect->revision() : 0) + (stack ? stack->revision() : 0);
    }
    if (rebuilt_ || inputs != inputs_) {
        rebuilt_ = false;
        inputs_ = inputs;
        for (std::size_t i = nodes_.size(); i-- > 0;) {
            measure(world, nodes_[i]);
        }
        nodes_[0].size = size;
        for (const Node& node : nodes_) {
            if (const auto* stack = find<UIStack>(world, node.stack)) {
                placeInStack(world, node, *stack);
                continue;
            }
            for (std::size_t i = node.firstChild; i != none; i = nodes_[i].nextSibling) {
                if (const auto* rect = find<UIRect>(world, nodes_[i].rect)) {
                    placeInParent(nodes_[i], *rect, node.size);
                }
            }
        }
    }

    nodes_[0].matrix = matrix;
    for (std::size_t i = 1; i < nodes_.size(); ++i) {
        Node& node = nodes_[i];
        const corgi::GameObject* object = world.find(node.object);
        if (!object) {
            continue;
        }
        corgi::Transform& transform = object->transform();
        if (!alone_ && transform.position() != node.center) {
            transform.setPosition(node.center);
        }
        node.matrix = nodes_[node.parent].matrix *
                      Affine2::fromTransform(node.center, toRadians(transform.rotation()), transform.scale());
    }
}

}  // namespace mutt::papillon
