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
        world.each<Animator>([&](Animator& animator) {
            if (!time.paused || animator.gameObject().runsWhilePaused()) {
                animator.advance(time.deltaFor(animator.gameObject()));
            }
        });
    }
};

}  // namespace

void PoodleModule::registerTypes(collie::TypeRegistry& registry) {
    registry.component<Animator>("Animator")
        .category("Animation")
        .requires_<dalmatian::SpriteRenderer>()
        .description("Plays an animation clip with the SpriteRenderer of its object.")
        .property("clip", &Animator::clip, &Animator::setClip, Attr::tooltip("The current clip"))
        .property("playOnStart", &Animator::playOnStart, &Animator::setPlayOnStart, Attr::tooltip("Starts by itself"))
        .property("speed", &Animator::speed, &Animator::setSpeed, Attr::tooltip("1 is normal speed, and 0 freezes"))
        .property("loop", &Animator::loop, &Animator::setLoop, Attr::tooltip("The clip decides if empty"))
        .method("play", &Animator::play, {"clip"},
                "Starts a clip. Playing the current clip again does not restart it.")
        .method("restart", &Animator::restart, {}, "Plays the current clip from its first frame.")
        .method("stop", &Animator::stop, {}, "Stops on the current frame.")
        .method("isPlaying", &Animator::isPlaying, {}, "False once a clip without looping has ended.");
}

void PoodleModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<Clip>("animation", {".anim"}, std::make_unique<ClipLoader>());
}

void PoodleModule::addSystems(corgi::World& world) { world.addSystem<AnimationSystem>(); }

}  // namespace mutt::poodle
