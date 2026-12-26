#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/corgi/component.h"

// See docs/specs/boxer.md §2.

namespace mutt::boxer {

namespace detail {
struct Body;
class Simulation;
}  // namespace detail

enum class BodyType { Dynamic, Kinematic, Static };

class Rigidbody final : public corgi::Component {
public:
    BodyType bodyType() const { return type_; }
    // Keeps the velocity that the body has at this moment.
    void setBodyType(BodyType type);
    float mass() const { return mass_; }
    void setMass(float mass) { change(mass_, mass); }
    float gravityScale() const { return gravityScale_; }
    void setGravityScale(float scale) { change(gravityScale_, scale); }
    float linearDamping() const { return linearDamping_; }
    void setLinearDamping(float damping) { change(linearDamping_, damping); }
    float angularDamping() const { return angularDamping_; }
    void setAngularDamping(float damping) { change(angularDamping_, damping); }
    bool fixedRotation() const { return fixedRotation_; }
    void setFixedRotation(bool fixed) { change(fixedRotation_, fixed); }

    // World units per second.
    Vec2 velocity() const;
    void setVelocity(Vec2 velocity);
    // Degrees per second, counterclockwise.
    float angularVelocity() const;
    void setAngularVelocity(float degreesPerSecond);

    // These only affect dynamic bodies. They act on the centre of mass unless a world point is given.
    void applyForce(Vec2 force, std::optional<Vec2> point = {});
    void applyImpulse(Vec2 impulse, std::optional<Vec2> point = {});
    void applyTorque(float torque);
    void applyAngularImpulse(float impulse);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    friend class detail::Simulation;

    struct Push {
        enum class Kind { Force, Impulse, Torque, AngularImpulse } kind;
        Vec2 vector{};
        float amount = 0.0f;
        std::optional<Vec2> point{};
    };

    template <class T>
    void change(T& member, T value) {
        member = value;
        ++revision_;
    }
    void push(const Push& push);

    BodyType type_ = BodyType::Dynamic;
    float mass_ = 1.0f;
    float gravityScale_ = 1.0f;
    float linearDamping_ = 0.0f;
    float angularDamping_ = 0.0f;
    bool fixedRotation_ = false;

    // What the body starts with. Kinematic bodies keep moving at this velocity.
    Vec2 velocity_;
    float angularVelocity_ = 0.0f;
    std::uint32_t revision_ = 0;
    // Set while the simulation contains the body. Until then, pushes wait here.
    detail::Body* body_ = nullptr;
    std::vector<Push> waiting_;
};

}  // namespace mutt::boxer
