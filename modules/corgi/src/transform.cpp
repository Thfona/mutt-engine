#include "mutt/corgi/transform.h"

#include <cmath>
#include <numbers>
#include <string>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"

namespace mutt::corgi {
namespace {

// Below this, a skewed matrix is only the result of rounding.
constexpr float skewTolerance = 1e-4f;

Affine2 poseMatrix(const Transform::Pose& pose) {
    return Affine2::fromTransform(pose.position, toRadians(pose.rotation), {1, 1});
}

bool isFinite(float number) { return std::isfinite(number); }
bool isFinite(Vec2 v) { return isFinite(v.x) && isFinite(v.y); }

}  // namespace

bool Transform::accepts(bool finite) const {
    if (!finite) {
        beagle::logger().writeRepeating("corgi.transform." + gameObject().name(), beagle::Severity::Error, "corgi",
                                        "\"" + gameObject().name() +
                                            "\" was not moved, because the new position, rotation, or scale is "
                                            "infinite or undefined");
    }
    return finite;
}

void Transform::setPosition(Vec2 position) {
    if (!accepts(isFinite(position))) {
        return;
    }
    position_ = position;
    markDirty();
}

void Transform::setRotation(float degrees) {
    if (!accepts(isFinite(degrees))) {
        return;
    }
    rotation_ = degrees;
    markDirty();
}

void Transform::setScale(Vec2 scale) {
    if (!accepts(isFinite(scale))) {
        return;
    }
    scale_ = scale;
    markDirty();
}

void Transform::markDirty() {
    // The children of a dirty transform are always dirty as well.
    if (dirty_) {
        return;
    }
    dirty_ = true;
    for (const auto& child : gameObject().children()) {
        child->transform().markDirty();
    }
}

Affine2 Transform::localMatrix() const {
    return Affine2::fromTransform(position_, toRadians(rotation_), scale_);
}

const Transform* Transform::parentTransform() const {
    const GameObject* parent = gameObject().parent();
    return parent ? &parent->transform() : nullptr;
}

const Affine2& Transform::worldMatrix() const {
    if (dirty_) {
        const Transform* parent = parentTransform();
        world_ = parent ? parent->worldMatrix() * localMatrix() : localMatrix();
        dirty_ = false;
    }
    return world_;
}

float Transform::worldRotation() const {
    // Exact for objects without a parent, which avoids jumps between 180 and -180 degrees.
    return parentTransform() ? toDegrees(decompose(worldMatrix()).radians) : rotation_;
}

Vec2 Transform::worldScale() const {
    return parentTransform() ? decompose(worldMatrix()).scale : scale_;
}

void Transform::setWorldPose(const Pose& pose) {
    if (!accepts(isFinite(pose.position) && isFinite(pose.rotation))) {
        return;
    }
    const Transform* parent = parentTransform();
    if (!parent) {
        position_ = pose.position;
        rotation_ = pose.rotation;
    } else if (const auto inverse = parent->worldMatrix().inverse()) {
        position_ = inverse->transformPoint(pose.position);
        // The direction of the X axis is converted instead of the angle, so that mirrored parents work too.
        const Vec2 axis = inverse->transformVector(rotated({1, 0}, toRadians(pose.rotation)));
        rotation_ = toDegrees(std::atan2(axis.y, axis.x));
        if (scale_.x < 0) {
            rotation_ += 180.0f;
        }
    }
    markDirty();
}

bool Transform::setWorldMatrix(const Affine2& matrix) {
    Affine2 local = matrix;
    if (const Transform* parent = parentTransform()) {
        const auto inverse = parent->worldMatrix().inverse();
        if (!inverse) {
            return false;
        }
        local = *inverse * matrix;
    }
    Decomposed parts = decompose(local);
    if (scale_.x < 0.0f) {
        // The same matrix can be described in two ways. An object that faces left stays one that is not turned.
        parts.radians += parts.radians > 0.0f ? -std::numbers::pi_v<float> : std::numbers::pi_v<float>;
        parts.scale = -parts.scale;
    }
    if (!accepts(isFinite(parts.position) && isFinite(parts.radians) && isFinite(parts.scale))) {
        return false;
    }
    position_ = parts.position;
    rotation_ = toDegrees(parts.radians);
    scale_ = parts.scale;
    markDirty();
    return std::abs(parts.skew) <= skewTolerance;
}

void Transform::teleport(Vec2 worldPosition) {
    const Transform* parent = parentTransform();
    if (!parent) {
        setPosition(worldPosition);
    } else if (const auto inverse = parent->worldMatrix().inverse()) {
        setPosition(inverse->transformPoint(worldPosition));
    }
    ++teleportCount_;
    resetFixedPose();
}

Vec2 Transform::toLocal(Vec2 worldPoint) const {
    const auto inverse = worldMatrix().inverse();
    return inverse ? inverse->transformPoint(worldPoint) : Vec2{};
}

void Transform::setFixedStepMover(bool mover) {
    if (mover && !mover_) {
        resetFixedPose();
    }
    mover_ = mover;
}

void Transform::recordFixedPose() {
    previousPose_ = currentPose_;
    currentPose_ = worldPose();
}

void Transform::resetFixedPose() {
    previousPose_ = currentPose_ = worldPose();
}

Affine2 Transform::renderMatrix(float alpha) const {
    const Transform* mover = this;
    while (mover && !mover->mover_) {
        mover = mover->parentTransform();
    }
    if (!mover) {
        return worldMatrix();
    }
    const Pose blended{lerp(mover->previousPose_.position, mover->currentPose_.position, alpha),
                       toDegrees(lerpAngle(toRadians(mover->previousPose_.rotation),
                                           toRadians(mover->currentPose_.rotation), alpha))};
    const Pose pose = mover->worldPose();
    if (blended == pose) {
        return worldMatrix();
    }
    // Moves the mover, and everything below it, from its real pose to the blended one. There is no way back from a pose
    // that is too far away for its parents.
    const auto inverse = poseMatrix(pose).inverse();
    return inverse ? poseMatrix(blended) * *inverse * worldMatrix() : worldMatrix();
}

}  // namespace mutt::corgi
