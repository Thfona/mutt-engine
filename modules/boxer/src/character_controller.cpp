#include "mutt/boxer/character_controller.h"

#include <algorithm>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "simulation.h"

namespace mutt::boxer {

ColliderShape CharacterController::shape() const {
    const float radius = size_.x * 0.5f;
    const Vec2 end{0.0f, std::max(size_.y * 0.5f - radius, 0.0f)};
    return {.kind = ColliderShape::Kind::Capsule, .points = {offset_ - end, offset_ + end}, .radius = radius};
}

MoveResult CharacterController::move(Vec2 velocity, float seconds) {
    corgi::World& world = this->world();
    const PhysicsService* physics = world.service<PhysicsService>();
    MUTT_ASSERT_MSG(physics, "the world has no Physics service");
#if MUTT_DEV
    if (world.currentPhase() != corgi::Phase::FixedUpdate) {
        beagle::logger().writeRepeating(
            "boxer.move:" + gameObject().name(), beagle::Severity::Warning, "boxer",
            "\"" + gameObject().name() + "\" is moved outside OnFixedUpdate, so its speed depends on the frame rate");
    }
#endif
    result_ = physics->simulation().move(*this, velocity, seconds);
    return result_;
}

void CharacterController::dropThrough() {
    if (const PhysicsService* physics = world().service<PhysicsService>()) {
        physics->simulation().dropThrough(*this);
    }
}

}  // namespace mutt::boxer
