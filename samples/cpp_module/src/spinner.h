#pragma once

#include "mutt/corgi/component.h"
#include "mutt/corgi/module.h"

// Everything a game needs to add its own component in C++. Nothing in the engine knows about it.

namespace sample {

// Turns its object at a constant speed.
class Spinner final : public mutt::corgi::Component {
public:
    float speed() const { return speed_; }
    void setSpeed(float degreesPerSecond) { speed_ = degreesPerSecond; }
    int turns() const { return turns_; }
    void reverse() { speed_ = -speed_; }

protected:
    mutt::corgi::Callbacks callbacks() const override { return mutt::corgi::Callbacks::Update; }
    void OnUpdate(float dt) override;

private:
    float speed_ = 90.0f;
    float angle_ = 0.0f;
    int turns_ = 0;
};

// Sent to the object after each full turn.
struct SpinnerTurned {
    mutt::Handle<mutt::corgi::GameObject> spinner;
    int turns = 0;
};

class SpinnerModule final : public mutt::corgi::Module {
public:
    std::string_view name() const override { return "spinner"; }
    void registerTypes(mutt::collie::TypeRegistry& registry) override;
};

}  // namespace sample
