#include "mutt/poodle/poodle_module.h"

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/poodle/animator.h"

namespace mutt::poodle {
namespace {

using collie::Attr;

class AnimationSystem final : public corgi::System {
public:
    corgi::Phase phase() const override { return corgi::Phase::Animation; }
    void run(corgi::World& world, const corgi::FrameTime& time) override {
        const auto eachRunning = [&](auto&& function) {
            world.each<Animator>([&](Animator& animator) {
                if (!time.paused || animator.gameObject().runsWhilePaused()) {
                    function(animator);
                }
            });
        };
        eachRunning([&](Animator& animator) { animator.advance(time.deltaFor(animator.gameObject())); });
        eachRunning([](Animator& animator) { animator.sendEvents(); });
    }
};

}  // namespace

void PoodleModule::registerTypes(collie::TypeRegistry& registry) {
    registry.component<Animator>("Animator")
        .category("Animation")
        .requires_<dalmatian::SpriteRenderer>()
        .description("Plays an animation clip with the SpriteRenderer of its object.")
        .property("clip", &Animator::clip, &Animator::setClip, Attr::tooltip("The current clip"))
        .property("states", &Animator::states, &Animator::setStates,
                  Attr::tooltip("States that choose the clip. Used instead of a single clip"))
        .property("playOnStart", &Animator::playOnStart, &Animator::setPlayOnStart, Attr::tooltip("Starts by itself"))
        .property("speed", &Animator::speed, &Animator::setSpeed, Attr::tooltip("1 is normal speed, and 0 freezes"))
        .property("loop", &Animator::loop, &Animator::setLoop, Attr::tooltip("The clip decides if empty"))
        .property("state", &Animator::state, Attr::tooltip("The name of the current state"))
        .method("play", &Animator::play, {"clip"},
                "Starts a clip. Playing the current clip again does not restart it.")
        .method("restart", &Animator::restart, {}, "Plays the current clip from its first frame.")
        .method("stop", &Animator::stop, {}, "Stops on the current frame.")
        .method("isPlaying", &Animator::isPlaying, {}, "False once a clip without looping has ended.")
        .method("set", &Animator::set, {"parameter", "value"},
                "Changes a parameter of the states: a number, or true or false.")
        .method("trigger", &Animator::trigger, {"parameter"},
                "Sets a trigger of the states, until a transition uses it or the transitions have been checked.");
    registry.event<AnimationEvent>("AnimationEvent")
        .description("Sent to the object of an Animator when a frame begins that names an event.")
        .property("name", &AnimationEvent::name, Attr::tooltip("The name in the clip"))
        .property("clip", &AnimationEvent::clip, Attr::tooltip("The clip"));
    registry.event<AnimationFinished>("AnimationFinished")
        .description("Sent to the object of an Animator when a clip without looping has ended.")
        .property("clip", &AnimationFinished::clip, Attr::tooltip("The clip"));
}

void PoodleModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<Clip>("animation", {".anim"}, std::make_unique<ClipLoader>());
    assets.addLoader<AnimationStates>("animationStates", {".states"}, std::make_unique<StatesLoader>());
}

void PoodleModule::addSystems(corgi::World& world) { world.addSystem<AnimationSystem>(); }

}  // namespace mutt::poodle
