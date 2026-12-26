#include "mutt/boxer/rigidbody.h"

#include <cmath>

#include "simulation.h"

namespace mutt::boxer {
namespace {

bool isFinite(Vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); }

// Pushes that wait for a body that never comes, because the component is disabled, are dropped at some point.
constexpr std::size_t maximumWaiting = 64;

}  // namespace

void Rigidbody::setBodyType(BodyType type) {
    // Afterwards, the members say how fast it is. They still have what a script set last.
    velocity_ = velocity();
    angularVelocity_ = angularVelocity();
    change(type_, type);
}

Vec2 Rigidbody::velocity() const {
    return body_ && type_ == BodyType::Dynamic ? detail::Simulation::velocity(*body_) : velocity_;
}

void Rigidbody::setVelocity(Vec2 velocity) {
    if (!isFinite(velocity)) {
        return;
    }
    velocity_ = velocity;
    if (body_) {
        detail::Simulation::setVelocity(*this);
    }
}

float Rigidbody::angularVelocity() const {
    return body_ && type_ == BodyType::Dynamic ? detail::Simulation::angularVelocity(*body_) : angularVelocity_;
}

void Rigidbody::setAngularVelocity(float degreesPerSecond) {
    if (!std::isfinite(degreesPerSecond)) {
        return;
    }
    angularVelocity_ = degreesPerSecond;
    if (body_) {
        detail::Simulation::setAngularVelocity(*this);
    }
}

void Rigidbody::applyForce(Vec2 force, std::optional<Vec2> point) {
    push({.kind = Push::Kind::Force, .vector = force, .point = point});
}
void Rigidbody::applyImpulse(Vec2 impulse, std::optional<Vec2> point) {
    push({.kind = Push::Kind::Impulse, .vector = impulse, .point = point});
}
void Rigidbody::applyTorque(float torque) { push({.kind = Push::Kind::Torque, .amount = torque}); }
void Rigidbody::applyAngularImpulse(float impulse) { push({.kind = Push::Kind::AngularImpulse, .amount = impulse}); }

void Rigidbody::push(const Push& push) {
    if (!isFinite(push.vector) || !std::isfinite(push.amount) || (push.point && !isFinite(*push.point))) {
        return;
    }
    if (body_) {
        detail::Simulation::push(*body_, push);
    } else if (waiting_.size() < maximumWaiting) {
        waiting_.push_back(push);
    }
}

}  // namespace mutt::boxer
