#include "mutt/shepherd/canvas_tools.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/basenji/assert.h"
#include "mutt/dalmatian/rendering_service.h"

namespace mutt::shepherd {
namespace {

using corgi::GameObject;
using papillon::CanvasPreview;
using papillon::HorizontalAnchor;
using papillon::RectPlace;
using papillon::Sides;
using papillon::UIRect;
using papillon::VerticalAnchor;

float roundTo(float value, float step) { return step > 0.0f ? std::round(value / step) * step : value; }

Id64 idOf(const SceneObjects& scene, const CanvasPreview::Element& element) {
    const GameObject* object = scene.world().find(element.object);
    return object ? object->fileId() : Id64{};
}

// From front to back, without the canvas itself.
template <class Condition>
std::vector<Id64> elementsWhere(const SceneObjects& scene, const CanvasPreview& canvas, Condition condition) {
    std::vector<Id64> result;
    for (std::size_t i = canvas.elements.size(); i-- > 1;) {
        if (const Id64 id = idOf(scene, canvas.elements[i]); id && condition(canvas.elements[i])) {
            result.push_back(id);
        }
    }
    return result;
}

RectPlace placeOf(const UIRect& rect) { return {rect.offset(), rect.size(), rect.margins()}; }

collie::Var listOf(const Sides& sides) {
    return collie::VarList{static_cast<double>(sides.left), static_cast<double>(sides.top),
                           static_cast<double>(sides.right), static_cast<double>(sides.bottom)};
}

// Elements below another selected one move with it.
std::vector<Id64> movable(const SceneObjects& scene, const CanvasPreview& canvas, const Selection& selection) {
    std::vector<Id64> result;
    for (const Id64 id : topmost(scene, selection.ids())) {
        const auto* element = elementOf(scene, canvas, id);
        if (element && element->parent != CanvasPreview::none) {
            result.push_back(id);
        }
    }
    return result;
}

const CanvasPreview::Element* lastSelected(const SceneObjects& scene, const CanvasPreview& canvas,
                                           const Selection& selection) {
    const std::vector<Id64> selected = selection.existing(scene);
    return selected.empty() ? nullptr : elementOf(scene, canvas, selected.back());
}

HandleFrame frameOf(const CanvasPreview& canvas, const CanvasPreview::Element& element, TransformTool tool) {
    HandleFrame frame{.center = element.matrix.translation};
    // Offsets follow the parent, and sizes the element.
    const Affine2& axes = tool == TransformTool::Move ? canvas.elements[element.parent].matrix : element.matrix;
    if (const Vec2 x = normalized(axes.xAxis); x != Vec2{}) {
        frame.xAxis = x;
    }
    if (const Vec2 y = normalized(axes.yAxis); y != Vec2{}) {
        frame.yAxis = y;
    }
    return frame;
}

}  // namespace

const GameObject* canvasOf(const SceneObjects& scene, const Selection& selection) {
    const std::vector<Id64> selected = selection.existing(scene);
    const GameObject* object = selected.empty() ? nullptr : scene.find(selected.back());
    while (object && !object->hasComponent<papillon::Canvas>()) {
        object = object->parent();
    }
    return object;
}

std::vector<GameSize> canvasShapes(newfoundland::PixelSize projectWindow) {
    std::vector<GameSize> shapes = gameSizes(projectWindow);
    // The panel has no meaning for a canvas.
    std::erase_if(shapes, [](const GameSize& shape) { return shape.kind == GameSize::Kind::Panel; });
    return shapes;
}

Vec2 pictureFor(const SceneObjects& scene, const GameSize& window) {
    newfoundland::PixelSize size = window.size;
    if (window.kind == GameSize::Kind::Shape) {
        size = {size.width * 120, size.height * 120};
    }
    const auto picture = scene.world().service<dalmatian::RenderingService>()->layoutFor(size).picture;
    return {static_cast<float>(picture.width), static_cast<float>(picture.height)};
}

std::optional<CanvasPreview> previewCanvas(const SceneObjects& scene, Id64 canvas, const GameSize& window) {
    const GameObject* object = scene.find(canvas);
    return object ? scene.world().service<papillon::UiService>()->preview(object->handle(), pictureFor(scene, window))
                  : std::nullopt;
}

const CanvasPreview::Element* elementOf(const SceneObjects& scene, const CanvasPreview& canvas, Id64 id) {
    const GameObject* object = scene.find(id);
    if (!object) {
        return nullptr;
    }
    const auto found = std::ranges::find(canvas.elements, object->handle(), &CanvasPreview::Element::object);
    return found == canvas.elements.end() ? nullptr : &*found;
}

std::vector<Id64> elementsAt(const SceneObjects& scene, const CanvasPreview& canvas, Vec2 point) {
    return elementsWhere(scene, canvas, [&](const CanvasPreview::Element& element) {
        const auto inverse = element.matrix.inverse();
        return inverse && element.box().contains(inverse->transformPoint(point));
    });
}

std::vector<Id64> elementsIn(const SceneObjects& scene, const CanvasPreview& canvas, const Rect& area) {
    return elementsWhere(scene, canvas, [&](const CanvasPreview::Element& element) {
        const Rect box = element.matrix.transformBounds(element.box());
        return box.x <= area.max().x && area.x <= box.max().x && box.y <= area.max().y && area.y <= box.max().y;
    });
}

std::optional<Rect> boundsOnCanvas(const SceneObjects& scene, const CanvasPreview& canvas, const Selection& selection) {
    std::optional<Rect> result;
    for (const Id64 id : selection.existing(scene)) {
        if (const auto* element = elementOf(scene, canvas, id)) {
            const Rect box = element->matrix.transformBounds(element->box());
            if (!result) {
                result = box;
                continue;
            }
            const Vec2 low{std::min(result->x, box.x), std::min(result->y, box.y)};
            const Vec2 high{std::max(result->max().x, box.max().x), std::max(result->max().y, box.max().y)};
            result = Rect{low.x, low.y, high.x - low.x, high.y - low.y};
        }
    }
    return result;
}

std::optional<HandleFrame> canvasFrame(const SceneObjects& scene, const CanvasPreview& canvas, const Selection& selection,
                                       TransformTool tool) {
    const CanvasPreview::Element* element = lastSelected(scene, canvas, selection);
    if (!element || element->parent == CanvasPreview::none || (tool == TransformTool::Move && element->stacked)) {
        return std::nullopt;
    }
    return frameOf(canvas, *element, tool);
}

std::optional<AreaHandle> sideAt(const CanvasPreview::Element& element, const HandleSize& size, Vec2 point) {
    const auto inverse = element.matrix.inverse();
    if (!inverse) {
        return std::nullopt;
    }
    // Measured along each axis on the canvas, so that a scaled element is as easy to grab.
    const Vec2 scale{length(element.matrix.xAxis), length(element.matrix.yAxis)};
    const Vec2 local = inverse->transformPoint(point);
    const Rect box{-element.size.x * scale.x * 0.5f, -element.size.y * scale.y * 0.5f, element.size.x * scale.x,
                   element.size.y * scale.y};
    const auto side = areaHandleAt(box, {.length = size.length, .square = -1.0f, .tolerance = size.tolerance},
                                   {local.x * scale.x, local.y * scale.y});
    return side == AreaHandle{} ? std::nullopt : side;
}

std::vector<AnchorLine> anchorLines(const SceneObjects& scene, const CanvasPreview& canvas, Id64 id) {
    const CanvasPreview::Element* element = elementOf(scene, canvas, id);
    const UIRect* rect = element ? scene.find(id)->getComponent<UIRect>() : nullptr;
    if (!rect || element->parent == CanvasPreview::none || element->stacked) {
        return {};
    }
    const CanvasPreview::Element& parent = canvas.elements[element->parent];
    const auto toParent = parent.matrix.inverse();
    if (!toParent) {
        return {};
    }
    const Vec2 center = toParent->transformPoint(element->matrix.translation);
    const Rect around = parent.box();
    const Rect box{center.x - element->size.x * 0.5f, center.y - element->size.y * 0.5f, element->size.x, element->size.y};
    std::vector<AnchorLine> lines;
    const auto add = [&](Vec2 from, Vec2 to) {
        lines.push_back({parent.matrix.transformPoint(from), parent.matrix.transformPoint(to)});
    };
    const HorizontalAnchor x = rect->horizontal();
    const VerticalAnchor y = rect->vertical();
    if (x == HorizontalAnchor::Left || x == HorizontalAnchor::Stretch) {
        add({box.x, center.y}, {around.x, center.y});
    }
    if (x == HorizontalAnchor::Right || x == HorizontalAnchor::Stretch) {
        add({box.max().x, center.y}, {around.max().x, center.y});
    }
    if (x == HorizontalAnchor::Center) {
        add(center, {0.0f, center.y});
    }
    if (y == VerticalAnchor::Top || y == VerticalAnchor::Stretch) {
        add({center.x, box.max().y}, {center.x, around.max().y});
    }
    if (y == VerticalAnchor::Bottom || y == VerticalAnchor::Stretch) {
        add({center.x, box.y}, {center.x, around.y});
    }
    if (y == VerticalAnchor::Center) {
        add(center, {center.x, 0.0f});
    }
    return lines;
}

Result<void> setAnchors(Document& document, const CanvasPreview& canvas, std::span<const Id64> objects,
                        HorizontalAnchor horizontal, VerticalAnchor vertical) {
    const collie::TypeRegistry& registry = document.world().registry();
    CommandScope edit(document, "Change Anchors");
    for (const Id64 id : objects) {
        const CanvasPreview::Element* element = elementOf(document, canvas, id);
        const UIRect* rect = element ? document.find(id)->getComponent<UIRect>() : nullptr;
        const auto toParent = rect && element->parent != CanvasPreview::none
                                  ? canvas.elements[element->parent].matrix.inverse() : std::nullopt;
        if (!toParent) {
            continue;
        }
        const Id64 component = rect->fileId();
        ObjectEdit object = edit.object(id);
        object.set(component, "horizontal", collie::TypeTraits<HorizontalAnchor>::toVar(registry, horizontal));
        object.set(component, "vertical", collie::TypeTraits<VerticalAnchor>::toVar(registry, vertical));
        if (element->stacked) {
            continue;  // its place does not come from the anchors
        }
        const RectPlace place = placeFor(horizontal, vertical, placeOf(*rect), canvas.elements[element->parent].size,
                                         toParent->transformPoint(element->matrix.translation), element->size);
        object.set(component, "offset", place.offset);
        object.set(component, "size", place.size);
        object.set(component, "margins", listOf(place.margins));
    }
    return edit.commit();
}

// --- Dragging ---

std::unique_ptr<CanvasDrag> CanvasDrag::withTool(Document& document, const CanvasPreview& canvas,
                                                 const Selection& selection, TransformTool tool, TransformHandle handle,
                                                 Vec2 start) {
    MUTT_ASSERT(tool == TransformTool::Move || tool == TransformTool::Rotate);
    const auto frame = canvasFrame(document, canvas, selection, tool);
    MUTT_ASSERT_MSG(frame.has_value(), "no element is selected");
    std::vector<Id64> objects = movable(document, canvas, selection);
    // The element that has the handles can be below another selected one, which then moves both.
    const GameObject* last = document.find(selection.existing(document).back());
    while (last && std::ranges::find(objects, last->fileId()) == objects.end()) {
        last = last->parent();
    }
    MUTT_ASSERT_MSG(last, "no element is selected");
    std::erase(objects, last->fileId());
    objects.push_back(last->fileId());
    std::unique_ptr<CanvasDrag> drag(new CanvasDrag(document, canvas, objects,
                                                    tool == TransformTool::Move ? "Move" : "Rotate", *frame, start));
    drag->handle_ = tool == TransformTool::Rotate ? TransformHandle::Ring : handle;
    return drag;
}

std::unique_ptr<CanvasDrag> CanvasDrag::withSide(Document& document, const CanvasPreview& canvas,
                                                 const Selection& selection, AreaHandle side, Vec2 start) {
    const auto frame = canvasFrame(document, canvas, selection, TransformTool::Scale);
    MUTT_ASSERT_MSG(frame.has_value() && side != AreaHandle{}, "no element is selected");
    std::unique_ptr<CanvasDrag> drag(
        new CanvasDrag(document, canvas, {selection.existing(document).back()}, "Resize", *frame, start));
    drag->side_ = side;
    return drag;
}

CanvasDrag::CanvasDrag(Document& document, const CanvasPreview& canvas, const std::vector<Id64>& objects,
                       const char* verb, const HandleFrame& frame, Vec2 start)
    : HandleDrag(document, objects.size() == 1 ? std::format("{} {}", verb, document.find(objects.front())->name())
                                               : std::format("{} {} Objects", verb, objects.size())),
      frame_(frame),
      start_(start),
      last_(start) {
    for (const Id64 id : objects) {
        const GameObject& object = *document.find(id);
        const CanvasPreview::Element& element = *elementOf(document, canvas, id);
        const CanvasPreview::Element& parent = canvas.elements[element.parent];
        const auto* rect = object.getComponent<UIRect>();
        const auto toParent = parent.matrix.inverse();
        targets_.push_back({.object = id,
                            .rect = rect->fileId(),
                            .horizontal = rect->horizontal(),
                            .vertical = rect->vertical(),
                            .place = placeOf(*rect),
                            .stacked = element.stacked,
                            .parentSize = parent.size,
                            .parent = parent.matrix,
                            .center = toParent ? toParent->transformPoint(element.matrix.translation) : Vec2{},
                            .size = element.size,
                            .scale = object.transform().scale(),
                            .rotation = object.transform().rotation()});
    }
}

void CanvasDrag::place(const Target& target, const RectPlace& wanted) {
    // Without the small errors of the calculation.
    const auto tidy = [](float value) {
        return static_cast<float>(std::round(static_cast<double>(value) * 1000.0) / 1000.0);
    };
    const RectPlace place{{tidy(wanted.offset.x), tidy(wanted.offset.y)},
                          {tidy(wanted.size.x), tidy(wanted.size.y)},
                          {tidy(wanted.margins.left), tidy(wanted.margins.top), tidy(wanted.margins.right),
                           tidy(wanted.margins.bottom)}};
    ObjectEdit object = edit_.object(target.object);
    // Only what has an effect, so that the rest does not differ from a prefab without need.
    if (target.horizontal == HorizontalAnchor::Stretch || target.vertical == VerticalAnchor::Stretch) {
        object.set(target.rect, "margins", listOf(place.margins));
    }
    if (target.horizontal != HorizontalAnchor::Stretch || target.vertical != VerticalAnchor::Stretch) {
        object.set(target.rect, "offset", place.offset);
        object.set(target.rect, "size", place.size);
    }
}

void CanvasDrag::update(Vec2 pointer, const SnapSettings& snap) {
    const float step = snap.enabled ? std::max(snap.canvas, 1.0f) : 1.0f;
    if (side_) {
        resize(pointer, step);
    } else if (handle_ == TransformHandle::Ring) {
        rotate(pointer, snap);
    } else {
        move(pointer, step);
    }
}

void CanvasDrag::move(Vec2 pointer, float step) {
    Vec2 delta = pointer - start_;
    if (handle_ == TransformHandle::X) {
        delta = frame_.xAxis * dot(delta, frame_.xAxis);
    } else if (handle_ == TransformHandle::Y) {
        delta = frame_.yAxis * dot(delta, frame_.yAxis);
    }
    const auto placeAt = [](const Target& target, Vec2 center) {
        return placeFor(target.horizontal, target.vertical, target.place, target.parentSize, center, target.size);
    };
    // The most recently selected element lands on the grid, and the others keep their distance to it.
    const Target& primary = targets_.back();
    const auto toParent = primary.parent.inverse();
    if (!toParent) {
        return;
    }
    const Vec2 wanted = toParent->transformVector(delta);
    // How far the edge that counts may go. The far edges run the other way.
    const auto along = [step](float distance, float value, float sign) {
        return distance == 0.0f ? 0.0f : (roundTo(value + sign * distance, step) - value) * sign;
    };
    const auto snapped = [&](Vec2 distance) {
        const RectPlace& now = primary.place;
        const float x = primary.horizontal == HorizontalAnchor::Right     ? along(distance.x, now.offset.x, -1.0f)
                        : primary.horizontal == HorizontalAnchor::Stretch ? along(distance.x, now.margins.left, 1.0f)
                                                                          : along(distance.x, now.offset.x, 1.0f);
        const float y = primary.vertical == VerticalAnchor::Top       ? along(distance.y, now.offset.y, -1.0f)
                        : primary.vertical == VerticalAnchor::Stretch ? along(distance.y, now.margins.bottom, 1.0f)
                                                                      : along(distance.y, now.offset.y, 1.0f);
        return Vec2{x, y};
    };
    const Vec2 moved = snapped(wanted);
    const Vec2 onCanvas = primary.parent.transformVector(moved);
    for (const Target& target : targets_) {
        const auto inverse = target.parent.inverse();
        if (target.stacked || !inverse) {
            continue;
        }
        const Vec2 distance = &target == &primary ? moved : inverse->transformVector(onCanvas);
        place(target, placeAt(target, target.center + distance));
    }
}

void CanvasDrag::resize(Vec2 pointer, float step) {
    const Target& target = targets_.back();
    const Affine2 turned = Affine2::fromTransform({}, toRadians(target.rotation), target.scale);
    const auto toElement = (target.parent * turned).inverse();
    if (!toElement) {
        return;
    }
    const Vec2 delta = toElement->transformVector(pointer - start_);
    const auto along = [step](int side, float length, float distance) {
        return side == 0 ? length : std::max(roundTo(length + static_cast<float>(side) * distance, step), step);
    };
    const Vec2 size{along(side_->x, target.size.x, delta.x), along(side_->y, target.size.y, delta.y)};
    // The opposite side stays, also if the element is turned.
    const Vec2 grown = (size - target.size) * 0.5f;
    const Vec2 center = target.center + turned.transformVector({grown.x * static_cast<float>(side_->x),
                                                                grown.y * static_cast<float>(side_->y)});
    RectPlace result = placeFor(target.horizontal, target.vertical, target.place, target.parentSize, center, size);
    if (target.stacked) {
        // The stack decides about the place, and only the size counts.
        result.offset = target.place.offset;
        result.size = {side_->x != 0 ? size.x : target.place.size.x, side_->y != 0 ? size.y : target.place.size.y};
    }
    place(target, result);
}

void CanvasDrag::rotate(Vec2 pointer, const SnapSettings& snap) {
    const Vec2 before = last_ - frame_.center;
    const Vec2 now = pointer - frame_.center;
    if (now == Vec2{}) {
        return;  // no direction
    }
    angle_ += toDegrees(std::atan2(cross(before, now), dot(before, now)));
    last_ = pointer;
    const auto sign = [](const Target& target) { return target.parent.determinant() < 0.0f ? -1.0f : 1.0f; };
    const Target& primary = targets_.back();
    float turn = angle_;
    if (snap.enabled) {
        turn = (roundTo(primary.rotation + sign(primary) * angle_, snap.rotation) - primary.rotation) * sign(primary);
    }
    for (const Target& target : targets_) {
        edit_.object(target.object).set("transform.rotation", static_cast<double>(target.rotation + sign(target) * turn));
    }
}

}  // namespace mutt::shepherd
