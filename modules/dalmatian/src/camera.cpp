#include "mutt/dalmatian/camera.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::dalmatian {
namespace {

// The size of the box around a rotated area.
Vec2 enclosing(Vec2 size, float degrees) {
    const float c = std::abs(std::cos(toRadians(degrees)));
    const float s = std::abs(std::sin(toRadians(degrees)));
    return {c * size.x + s * size.y, s * size.x + c * size.y};
}

// Keeps an interval around a centre inside another one. If it does not fit, it goes to the middle.
float clampInside(float center, float size, float low, float length) {
    const float half = size * 0.5f;
    return low + half < low + length - half ? std::clamp(center, low + half, low + length - half)
                                            : low + length * 0.5f;
}

// The same for an interval whose ends are multiples of a step.
float clampOnGrid(float center, float size, float low, float length, float step) {
    const float half = size * 0.5f;
    const float first = std::ceil(low / step - 1e-3f);
    const float last = std::floor((low + length - size) / step + 1e-3f);
    const float edge = std::round((center - half) / step);
    return (first <= last ? std::clamp(edge, first, last) : first) * step + half;
}

}  // namespace

View Camera::view(float alpha, const ScreenLayout& layout) const {
    const Affine2 drawn = transform().renderMatrix(alpha);
    // How far the blended pose is turned from the real one, which has the exact angle.
    const Vec2 axis = transform().worldMatrix().xAxis;
    const float turned = std::atan2(cross(axis, drawn.xAxis), dot(axis, drawn.xAxis));
    View view{.position = drawn.translation,
              .height = height_ * layout.heightScale / zoom_,
              .rotation = transform().worldRotation() + toDegrees(turned)};
    const float pixel = layout.pixelUnits.value_or(0.0f);
    float zoom = std::max(1.0f, std::round(zoom_));  // of pixels
    const auto heightAt = [&](float pixelZoom) { return static_cast<float>(layout.picture.height) * pixel / pixelZoom; };
    if (layout.pixelUnits) {
        view.height = heightAt(zoom);
    }
    const bool hasBounds = bounds_.width > 0.0f && bounds_.height > 0.0f;
    if (hasBounds) {
        const Vec2 shown = enclosing(view.size(layout.picture), view.rotation);
        const float excess = std::max(shown.x / bounds_.width, shown.y / bounds_.height);
        if (excess > 1.0f) {
            // Rounding errors must not ask for the next whole number.
            zoom = std::ceil(zoom * excess - 1e-4f);
            view.height = layout.pixelUnits ? heightAt(zoom) : view.height / excess;
        }
    }
    const Vec2 box = enclosing(view.size(layout.picture), view.rotation);
    if (hasBounds) {
        view.position = {clampInside(view.position.x, box.x, bounds_.x, bounds_.width),
                         clampInside(view.position.y, box.y, bounds_.y, bounds_.height)};
    }
    // The edges of the view are on whole pixels of the world, so that those of the images are too. In a view that is
    // not turned by a right angle, no pixels line up.
    if (layout.pixelUnits && std::abs(std::remainder(view.rotation, 90.0f)) < 1e-3f) {
        const float step = pixel / zoom;
        const Rect area = hasBounds ? bounds_
                                    : Rect{view.position.x - box.x, view.position.y - box.y, 2 * box.x, 2 * box.y};
        view.position = {clampOnGrid(view.position.x, box.x, area.x, area.width, step),
                         clampOnGrid(view.position.y, box.y, area.y, area.height, step)};
    }
    return view;
}

void Camera::updateFollow(float alpha, float seconds) {
    const corgi::GameObject* object = world().find(follow_);
    if (!object) {
        followed_ = {};
        return;
    }
    const corgi::Transform& target = object->transform();
    const Vec2 wanted = target.renderMatrix(alpha).translation + followOffset_;
    const bool isNew = followed_ != follow_;
    const bool jumps = std::exchange(snap_, false) || (!isNew && target.teleportCount() != teleports_);
    followed_ = follow_;
    teleports_ = target.teleportCount();
    if (jumps) {
        goal_ = wanted;
        transform().setWorldPose({goal_, transform().worldRotation()});
        return;
    }

    const Vec2 position = transform().worldPosition();
    const Vec2 before = isNew ? position : goal_;
    // The goal only moves as far as the target has left the dead zone around it.
    const float angle = toRadians(transform().worldRotation());
    const Vec2 distance = rotated(wanted - before, -angle);
    const Vec2 half = deadZone_ * 0.5f;
    goal_ = before + rotated({distance.x - std::clamp(distance.x, -half.x, half.x),
                              distance.y - std::clamp(distance.y, -half.y, half.y)},
                             angle);
    Vec2 next = goal_;
    if (smoothTime_ > 0.0f) {
        if (seconds <= 0.0f) {
            next = position;
        } else {
            // The exact solution of x' = (goal - x) / smoothTime for a goal that moves in a straight line during the
            // frame. The path is therefore the same at every frame rate. A new target is where it is all the time.
            const Vec2 start = isNew ? goal_ : before;
            const Vec2 lag = (goal_ - start) * (smoothTime_ / seconds);
            next = goal_ - lag + (position - start + lag) * std::exp(-seconds / smoothTime_);
        }
    }
    transform().setWorldPose({next, transform().worldRotation()});
}

Camera* Camera::find(corgi::World& world) {
    Camera* best = nullptr;
    world.each<Camera>([&](Camera& camera) {
        if (!best || camera.priority() > best->priority()) {
            best = &camera;
        }
    });
    return best;
}

}  // namespace mutt::dalmatian
