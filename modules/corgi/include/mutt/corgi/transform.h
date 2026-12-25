#pragma once

#include <cstdint>

#include "mutt/basenji/math.h"
#include "mutt/corgi/component.h"

// Position, rotation, and scale. See docs/specs/corgi.md §2. Every object has exactly one. Angles are in degrees.

namespace mutt::corgi {

class Transform final : public Component {
public:
    // A position and rotation without scale.
    struct Pose {
        Vec2 position;
        float rotation = 0.0f;
        friend bool operator==(const Pose&, const Pose&) = default;
    };

    Vec2 position() const { return position_; }
    float rotation() const { return rotation_; }
    Vec2 scale() const { return scale_; }
    // Infinite and undefined numbers are refused with an error in the log, here and in the functions below.
    void setPosition(Vec2 position);
    void setRotation(float degrees);
    void setScale(Vec2 scale);

    Affine2 localMatrix() const;
    // Always up to date, even right after a change. Rotation and scale are approximate if the matrix is skewed.
    const Affine2& worldMatrix() const;
    Vec2 worldPosition() const { return worldMatrix().translation; }
    float worldRotation() const;
    Vec2 worldScale() const;
    Pose worldPose() const { return {worldPosition(), worldRotation()}; }

    // Changes the local values so that the object has this pose in the world.
    void setWorldPose(const Pose& pose);
    // Changes the local values to match a world matrix as closely as possible. Returns false if it is not exact.
    bool setWorldMatrix(const Affine2& matrix);
    // Moves the object without blending, so that it does not streak across the screen.
    void teleport(Vec2 worldPosition);

    Vec2 toWorld(Vec2 localPoint) const { return worldMatrix().transformPoint(localPoint); }
    Vec2 toLocal(Vec2 worldPoint) const;

    // --- Blending between fixed steps (docs/specs/corgi.md §2.1), used by Boxer and Dalmatian ---

    // Marks an object that moves in fixed steps, and starts at its current pose.
    void setFixedStepMover(bool mover);
    bool isFixedStepMover() const { return mover_; }
    // Stores the current pose as the newest one. Called after each fixed step.
    void recordFixedPose();
    // Forgets the older pose, so that the object appears at its current one at once.
    void resetFixedPose();
    // Increases with every call to teleport.
    std::uint32_t teleportCount() const { return teleportCount_; }
    // The matrix to draw with. alpha is the position between the last two fixed steps, from 0 to 1.
    Affine2 renderMatrix(float alpha) const;

protected:
    Callbacks callbacks() const override { return Callbacks::None; }

private:
    friend class GameObject;
    void markDirty();
    bool accepts(bool finite) const;
    const Transform* parentTransform() const;

    Vec2 position_;
    float rotation_ = 0.0f;
    Vec2 scale_{1.0f, 1.0f};
    mutable Affine2 world_;
    mutable bool dirty_ = false;

    bool mover_ = false;
    std::uint32_t teleportCount_ = 0;
    Pose previousPose_;
    Pose currentPose_;
};

}  // namespace mutt::corgi
