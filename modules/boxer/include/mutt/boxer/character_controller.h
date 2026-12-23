#pragma once

#include <cstdint>
#include <string>
#include <utility>

#include "mutt/boxer/collider.h"
#include "mutt/corgi/component.h"

// See docs/specs/boxer.md §5.

namespace mutt::boxer {

namespace detail {
class Simulation;
}  // namespace detail

struct MoveResult {
    // The velocity that is left after motion into surfaces is removed.
    Vec2 velocity;
    bool grounded = false;
    bool hitWall = false;
    bool hitCeiling = false;
    // Zero if the character is not on the ground.
    Vec2 groundNormal;
    // Of the surface under the character. Zero in the air.
    Vec2 groundVelocity;
};

// Moves an upright capsule under direct control, stopped by solid colliders.
class CharacterController final : public corgi::Component {
public:
    Vec2 size() const { return size_; }
    void setSize(Vec2 size) { change(size_, size); }
    Vec2 offset() const { return offset_; }
    void setOffset(Vec2 offset) { change(offset_, offset); }
    const std::string& layer() const { return layer_; }
    void setLayer(std::string layer) { change(layer_, std::move(layer)); }
    float maxGroundAngle() const { return maxGroundAngle_; }
    void setMaxGroundAngle(float degrees) { maxGroundAngle_ = degrees; }
    // How far the character is moved down to stay on the ground, such as at the start of a slope.
    float snapDistance() const { return snapDistance_; }
    void setSnapDistance(float distance) { snapDistance_ = distance; }
    // Without ground, as in games seen from above, every surface is a wall.
    bool hasGround() const { return hasGround_; }
    void setHasGround(bool hasGround) { hasGround_ = hasGround; }
    // The result of the last move.
    bool grounded() const { return result_.grounded; }
    const MoveResult& lastResult() const { return result_; }

    // Moves by velocity * seconds as far as possible. Belongs in OnFixedUpdate.
    MoveResult move(Vec2 velocity, float seconds);
    // Falls through the one-way platforms that the character stands on.
    void dropThrough();

    // The capsule in the space of the object, without rotation.
    ColliderShape shape() const;

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    friend class detail::Simulation;

    template <class T>
    void change(T& member, T value) {
        member = std::move(value);
        ++revision_;
    }

    Vec2 size_{0.8f, 1.8f};
    Vec2 offset_;
    std::string layer_ = "default";
    float maxGroundAngle_ = 50.0f;
    float snapDistance_ = 0.2f;
    bool hasGround_ = true;
    std::uint32_t revision_ = 0;
    MoveResult result_;
};

}  // namespace mutt::boxer
