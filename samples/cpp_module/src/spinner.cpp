#include "spinner.h"

#include <cmath>

#include "mutt/corgi/game_object.h"

namespace sample {

using mutt::collie::Attr;

void Spinner::OnUpdate(float dt) {
    angle_ += speed_ * dt;
    transform().setRotation(angle_);
    const int turns = static_cast<int>(std::abs(angle_) / 360.0f);
    if (turns > turns_) {
        turns_ = turns;
        gameObject().events().emit(SpinnerTurned{gameObject().handle(), turns_});
    }
}

void SpinnerModule::registerTypes(mutt::collie::TypeRegistry& registry) {
    registry.component<Spinner>("Spinner")
        .description("Turns its object at a constant speed.")
        .property("speed", &Spinner::speed, &Spinner::setSpeed, Attr::tooltip("Degrees per second"),
                  Attr::control("turnRate"))
        .property("turns", &Spinner::turns, Attr::tooltip("Full turns so far"))
        .method("reverse", &Spinner::reverse, {}, "Turns the other way.");
    registry.event<SpinnerTurned>("SpinnerTurned")
        .description("A spinner completed a full turn.")
        .property("spinner", &SpinnerTurned::spinner)
        .property("turns", &SpinnerTurned::turns);
}

}  // namespace sample

MUTT_GAME_MODULE(spinner, sample::SpinnerModule);
