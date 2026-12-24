
#include "mutt/basenji/assert.h"
#include "mutt/basset/audio_source.h"
#include "mutt/dalmatian/lights.h"
#include "mutt/shepherd/transform_tool.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace mutt::shepherd {
namespace {

using corgi::GameObject;

float roundTo(float value, float step) { return step > 0.0f ? std::round(value / step) * step : value; }

Vec2 directionOr(Vec2 vector, Vec2 fallback) {
    const Vec2 result = normalized(vector);
    return result == Vec2{} ? fallback : result;
}

// The topmost selected object that is or contains the most recently selected one.
std::size_t primaryOf(const SceneObjects& document, const Selection& selection, const std::vector<Id64>& top) {
    const std::vector<Id64> selected = selection.existing(document);
    for (const GameObject* object = selected.empty() ? nullptr : document.find(selected.back()); object;
         object = object->parent()) {
        const auto it = std::ranges::find(top, object->fileId());
        if (it != top.end()) {
            return static_cast<std::size_t>(it - top.begin());
        }
    }
    return 0;
}

std::string commandName(const SceneObjects& document, TransformTool tool, const std::vector<Id64>& top) {
    const char* verb = tool == TransformTool::Move ? "Move" : tool == TransformTool::Rotate ? "Rotate" : "Scale";
    return top.size() == 1 ? std::format("{} {}", verb, document.find(top.front())->name())
                           : std::format("{} {} Objects", verb, top.size());
}

}  // namespace

std::optional<HandleFrame> handleFrame(const SceneObjects& document, const Selection& selection, TransformTool tool,
                                       HandleAxes axes) {
    const std::vector<Id64> top = topmost(document, selection.ids());
    if (top.empty()) {
        return std::nullopt;
    }
    constexpr float limit = std::numeric_limits<float>::max();
    Vec2 low{limit, limit};
    Vec2 high{-limit, -limit};
    for (const Id64 id : top) {
        const Vec2 position = document.find(id)->transform().worldPosition();
        low = {std::min(low.x, position.x), std::min(low.y, position.y)};
        high = {std::max(high.x, position.x), std::max(high.y, position.y)};
    }
    HandleFrame frame;
    // Exact for a single object.
    frame.center = low == high ? low : (low + high) * 0.5f;
    if (axes == HandleAxes::Object || tool == TransformTool::Scale) {
        const Affine2& matrix = document.find(top[primaryOf(document, selection, top)])->transform().worldMatrix();
        frame.xAxis = directionOr(matrix.xAxis, frame.xAxis);
        frame.yAxis = directionOr(matrix.yAxis, frame.yAxis);
    }
    return frame;
}

TransformHandle handleAt(const HandleFrame& frame, const HandleSize& size, TransformTool tool, Vec2 point) {
    const Vec2 offset = point - frame.center;
    if (tool == TransformTool::Select) {
        return TransformHandle::None;
    }
    if (tool == TransformTool::Rotate) {
        return std::abs(length(offset) - size.length) <= size.tolerance ? TransformHandle::Ring : TransformHandle::None;
    }
    if (std::max(std::abs(offset.x), std::abs(offset.y)) <= size.square) {
        return TransformHandle::Both;
    }
    const auto isOn = [&](Vec2 axis) {
        const float along = dot(offset, axis);
        return along >= 0.0f && along <= size.length + size.tolerance && std::abs(cross(axis, offset)) <= size.tolerance;
    };
    return isOn(frame.xAxis) ? TransformHandle::X : isOn(frame.yAxis) ? TransformHandle::Y : TransformHandle::None;
}

TransformDrag::TransformDrag(Document& document, const Selection& selection, TransformTool tool,
                             TransformHandle handle, HandleAxes axes, const HandleSize& size, Vec2 start)
    : HandleDrag(document, commandName(document, tool, topmost(document, selection.ids()))),
      document_(document),
      handle_(tool == TransformTool::Rotate ? TransformHandle::Ring : handle),
      size_(size),
      start_(start),
      last_(start) {
    MUTT_ASSERT(tool != TransformTool::Select && handle != TransformHandle::None);
    const auto frame = handleFrame(document, selection, tool, axes);
    MUTT_ASSERT_MSG(frame.has_value(), "nothing is selected");
    frame_ = *frame;
    scaling_ = tool == TransformTool::Scale;
    const std::vector<Id64> top = topmost(document, selection.ids());
    for (const Id64 id : top) {
        const corgi::Transform& transform = document.find(id)->transform();
        targets_.push_back({id, transform.worldPosition(), transform.worldRotation(), transform.rotation(),
                            transform.scale()});
    }
    primary_ = primaryOf(document, selection, top);
}

void TransformDrag::update(Vec2 pointer, const SnapSettings& snap) {
    if (handle_ == TransformHandle::Ring) {
        rotate(pointer, snap);
    } else if (scaling_) {
        scale(pointer, snap);
    } else {
        move(pointer, snap);
    }
}

void TransformDrag::place(const Target& target, Vec2 worldPosition) {
    const GameObject* object = document_.find(target.id);
    if (!object) {
        return;
    }
    const GameObject* parent = object->parent();
    edit_.object(target.id)
        .set("transform.position", parent ? parent->transform().toLocal(worldPosition) : worldPosition);
}

void TransformDrag::move(Vec2 pointer, const SnapSettings& snap) {
    const Vec2 from = targets_[primary_].position;
    Vec2 delta = pointer - start_;
    Vec2 to;
    if (handle_ == TransformHandle::Both) {
        to = from + delta;
        if (snap.enabled) {
            to = {roundTo(to.x, snap.grid), roundTo(to.y, snap.grid)};
        }
    } else {
        const Vec2 axis = handle_ == TransformHandle::X ? frame_.xAxis : frame_.yAxis;
        const float along = dot(delta, axis);
        constexpr float straight = 1e-4f;
        if (std::abs(axis.y) < straight) {
            const float x = from.x + along * axis.x;
            to = {snap.enabled ? roundTo(x, snap.grid) : x, from.y};
        } else if (std::abs(axis.x) < straight) {
            const float y = from.y + along * axis.y;
            to = {from.x, snap.enabled ? roundTo(y, snap.grid) : y};
        } else {
            // A slanted line does not go through the points of the grid, so the distance is rounded instead.
            to = from + axis * (snap.enabled ? roundTo(along, snap.grid) : along);
        }
    }
    delta = to - from;
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        place(targets_[i], i == primary_ ? to : targets_[i].position + delta);
    }
}

void TransformDrag::rotate(Vec2 pointer, const SnapSettings& snap) {
    const Vec2 before = last_ - frame_.center;
    const Vec2 now = pointer - frame_.center;
    if (now == Vec2{}) {
        return;  // no direction
    }
    // Added up from small steps, so that several turns are possible.
    angle_ += toDegrees(std::atan2(cross(before, now), dot(before, now)));
    last_ = pointer;

    const Target& primary = targets_[primary_];
    float turn = angle_;
    float snapped = primary.rotation + turn;
    if (snap.enabled) {
        snapped = roundTo(snapped, snap.rotation);
        turn = snapped - primary.rotation;
    }
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        const Target& target = targets_[i];
        const GameObject* object = document_.find(target.id);
        if (!object) {
            continue;
        }
        // Inside a mirrored parent, turning goes the other way.
        const GameObject* parent = object->parent();
        const float sign = parent && parent->transform().worldMatrix().determinant() < 0.0f ? -1.0f : 1.0f;
        float rotation = target.localRotation + sign * turn;
        if (snap.enabled && i == primary_ && !parent) {
            // The rounded value itself, plus whole turns.
            rotation = snapped + std::round((rotation - snapped) / 360.0f) * 360.0f;
        }
        edit_.object(target.id).set("transform.rotation", static_cast<double>(rotation));
        if (targets_.size() > 1) {
            place(target, frame_.center + rotated(target.position - frame_.center, toRadians(turn)));
        }
    }
}

void TransformDrag::scale(Vec2 pointer, const SnapSettings& snap) {
    const Vec2 delta = pointer - start_;
    // Dragging the end of a handle to twice its length doubles the size.
    Vec2 factor{1.0f, 1.0f};
    const Vec2 current = targets_[primary_].scale;
    const auto along = [&](Vec2 axis, float value) {
        float result = 1.0f + dot(delta, axis) / size_.length;
        if (snap.enabled && value != 0.0f) {
            float rounded = roundTo(value * result, snap.scale);
            if (rounded == 0.0f) {
                rounded = std::copysign(snap.scale, value * result);
            }
            result = rounded / value;
        }
        // An object without a size could never get one back this way.
        constexpr float smallest = 1e-3f;
        return std::abs(result) < smallest ? std::copysign(smallest, result) : result;
    };
    switch (handle_) {
        case TransformHandle::X: factor.x = along(frame_.xAxis, current.x); break;
        case TransformHandle::Y: factor.y = along(frame_.yAxis, current.y); break;
        default: factor.x = factor.y = along(normalized(Vec2{1.0f, 1.0f}), current.x); break;
    }
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        const Target& target = targets_[i];
        Vec2 value{target.scale.x * factor.x, target.scale.y * factor.y};
        if (snap.enabled && i == primary_) {
            // Without the rounding error of the factor.
            if (handle_ != TransformHandle::Y) {
                value.x = roundTo(value.x, snap.scale);
            }
            if (handle_ == TransformHandle::Y) {
                value.y = roundTo(value.y, snap.scale);
            }
        }
        edit_.object(target.id).set("transform.scale", value);
        if (targets_.size() > 1) {
            const Vec2 offset = target.position - frame_.center;
            const float determinant = cross(frame_.xAxis, frame_.yAxis);
            if (determinant == 0.0f) {
                continue;
            }
            const float x = cross(offset, frame_.yAxis) / determinant;
            const float y = cross(frame_.xAxis, offset) / determinant;
            place(target, frame_.center + frame_.xAxis * (x * factor.x) + frame_.yAxis * (y * factor.y));
        }
    }
}

// --- Bounds of a camera ---

std::optional<AreaHandle> areaHandleAt(const Rect& area, const HandleSize& size, Vec2 point) {
    const Vec2 fromCenter = point - area.center();
    if (std::abs(fromCenter.x) <= size.square && std::abs(fromCenter.y) <= size.square) {
        return AreaHandle{};
    }
    const float t = size.tolerance;
    if (point.x < area.x - t || point.x > area.max().x + t || point.y < area.y - t || point.y > area.max().y + t) {
        return std::nullopt;
    }
    // The nearer one of two sides that are close together.
    const auto side = [t](float value, float low, float high) {
        const float toLow = std::abs(value - low);
        const float toHigh = std::abs(value - high);
        return std::min(toLow, toHigh) > t ? 0 : toLow < toHigh ? -1 : 1;
    };
    const AreaHandle handle{side(point.x, area.x, area.max().x), side(point.y, area.y, area.max().y)};
    return handle == AreaHandle{} ? std::nullopt : std::optional(handle);
}

BoundsDrag::BoundsDrag(Document& document, const dalmatian::Camera& camera, AreaHandle handle, Vec2 start)
    : HandleDrag(document, "Change the bounds of " + camera.gameObject().name()),
      object_(camera.gameObject().fileId()),
      camera_(camera.fileId()),
      area_(camera.bounds()),
      handle_(handle),
      start_(start) {}

void BoundsDrag::update(Vec2 pointer, const SnapSettings& snap) {
    const Vec2 delta = pointer - start_;
    const auto place = [&](float value) { return snap.enabled ? roundTo(value, snap.grid) : value; };
    const float smallest = snap.enabled ? std::max(snap.grid, 0.01f) : 0.01f;
    const auto along = [&](int side, float& low, float& length, float distance) {
        if (side == 0) {
            return;
        }
        const float high = low + length;
        if (side < 0) {
            low = std::min(place(low + distance), high - smallest);
            length = high - low;
        } else {
            length = std::max(place(high + distance), low + smallest) - low;
        }
    };
    Rect area = area_;
    if (handle_ == AreaHandle{}) {
        area.x = place(area.x + delta.x);
        area.y = place(area.y + delta.y);
    } else {
        along(handle_.x, area.x, area.width, delta.x);
        along(handle_.y, area.y, area.height, delta.y);
    }
    edit_.object(object_).set(camera_, "bounds", area);
}

// --- Distances ---

std::vector<Reach> reachesOf(const SceneObjects& objects, Id64 object) {
    std::vector<Reach> reaches;
    const corgi::GameObject& found = *objects.find(object);
    for (const auto* source : found.getComponents<basset::AudioSource>()) {
        if (source->positional()) {
            const auto add = [&](const char* property, float radius) {
                reaches.push_back({object, source->fileId(), property, found.transform().worldPosition(), radius});
            };
            add("minDistance", source->minDistance());
            add("maxDistance", source->maxDistance());
        }
    }
    for (const auto* light : found.getComponents<dalmatian::PointLight>()) {
        reaches.push_back({object, light->fileId(), "radius", found.transform().worldPosition(), light->radius()});
    }
    return reaches;
}

const Reach* reachAt(const std::vector<Reach>& reaches, const HandleSize& size, Vec2 point) {
    const Reach* nearest = nullptr;
    float least = size.tolerance;
    for (const Reach& reach : reaches) {
        if (const float away = std::abs(distance(point, reach.center) - reach.radius); away <= least) {
            nearest = &reach;
            least = away;
        }
    }
    return nearest;
}

ReachDrag::ReachDrag(Document& document, Reach reach)
    : HandleDrag(document, "Change a distance of " + document.find(reach.object)->name()), reach_(std::move(reach)) {}

void ReachDrag::update(Vec2 pointer, const SnapSettings& snap) {
    const float radius = distance(pointer, reach_.center);
    edit_.object(reach_.object).set(reach_.component, reach_.property, snap.enabled ? roundTo(radius, snap.grid) : radius);
}

}  // namespace mutt::shepherd
