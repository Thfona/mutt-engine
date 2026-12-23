#include "mutt/vizsla/vizsla_module.h"

#include "mutt/vizsla/input_service.h"

namespace mutt::vizsla {
namespace {

using corgi::Phase;

class ReadInput final : public corgi::System {
public:
    ReadInput(InputService& input, const newfoundland::Platform& platform) : input_(input), platform_(platform) {}
    Phase phase() const override { return Phase::Input; }
    void run(corgi::World&, const corgi::FrameTime& time) override {
        input_.beginFrame(platform_.events(), time.paused);
    }

private:
    InputService& input_;
    const newfoundland::Platform& platform_;
};

// Runs after everything else in a fixed step, so that only the first step of a frame sees a press.
class EndFixedStep final : public corgi::System {
public:
    explicit EndFixedStep(InputService& input) : input_(input) {}
    Phase phase() const override { return Phase::PhysicsEvents; }
    int order() const override { return 1000; }
    void run(corgi::World&, const corgi::FrameTime&) override { input_.endFixedStep(); }

private:
    InputService& input_;
};

}  // namespace

void VizslaModule::registerTypes(collie::TypeRegistry& registry) {
    registry.service<InputService>("Input")
        .description("The actions of the project file, and the mouse.")
        .method("isDown", &InputService::isDown, {"action"}, "Whether a button action is held now.")
        .method("wasPressed", &InputService::wasPressed, {"action"},
                "Whether a button action was pressed since the previous frame, or the previous fixed step in "
                "OnFixedUpdate.")
        .method("wasReleased", &InputService::wasReleased, {"action"},
                "Whether a button action was released since the previous frame, or the previous fixed step in "
                "OnFixedUpdate.")
        .method("axis", &InputService::axis, {"action"}, "The value of an axis action, from -1 to 1.")
        .method("vector", &InputService::vector, {"action"},
                "The value of a vector action, with a length of at most 1.")
        .method("mousePosition", &InputService::mousePosition, {},
                "The position of the pointer in pixels from the top left of the window.")
        .method("mouseDelta", &InputService::mouseDelta, {},
                "The movement of the pointer in pixels, over the same time as wasPressed.")
        .method("mouseWheel", &InputService::mouseWheel, {},
                "The movement of the wheel, over the same time as wasPressed. Positive is away from the player.");
}

Result<void> VizslaModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(settings_, readInputSettings(section));
    return {};
}

void VizslaModule::addSystems(corgi::World& world) {
    auto& input = world.addService<InputService>(world, settings_);
    world.addSystem<ReadInput>(input, platform_);
    world.addSystem<EndFixedStep>(input);
}

}  // namespace mutt::vizsla
