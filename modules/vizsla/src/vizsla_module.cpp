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
        input_.notify();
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
    using collie::Attr;
    registry.event<GamepadConnected>("GamepadConnected")
        .description("Sent on the world channel when a gamepad was connected.")
        .property("name", &GamepadConnected::name, Attr::tooltip("The name of the gamepad"))
        .property("device", &GamepadConnected::device, Attr::tooltip("What Input calls it, such as \"gamepad1\""))
        .property("player", &GamepadConnected::player,
                  Attr::tooltip("The player who gets it because they lost one, or nil"));
    registry.event<GamepadDisconnected>("GamepadDisconnected")
        .description("Sent on the world channel when a gamepad was removed.")
        .property("name", &GamepadDisconnected::name, Attr::tooltip("The name of the gamepad"))
        .property("device", &GamepadDisconnected::device, Attr::tooltip("What Input called it, such as \"gamepad1\""))
        .property("player", &GamepadDisconnected::player, Attr::tooltip("The player who has lost it, or nil"));
    registry.enum_<ActionType>("ActionType")
        .description("What an action gives.")
        .value("button", ActionType::Button)
        .value("axis", ActionType::Axis)
        .value("vector", ActionType::Vector);
    registry.struct_<BindingNames>("Binding")
        .description("One binding of an action. It has either binding, or both negative and positive.")
        .property("binding", &BindingNames::binding, Attr::tooltip("The input, such as \"key:Space\""))
        .property("negative", &BindingNames::negative, Attr::tooltip("The input towards -1, for an axis of two inputs"))
        .property("positive", &BindingNames::positive, Attr::tooltip("The input towards 1, for an axis of two inputs"));
    registry.struct_<ListenOptions>("ListenOptions")
        .description("What Input.listen waits for.")
        .property("type", &ListenOptions::type,
                  Attr::tooltip("The type of the action that the input is for. It decides what a stick gives: one "
                                "direction, an axis, or the whole stick"))
        .property("device", &ListenOptions::device,
                  Attr::tooltip("\"keyboard\", \"mouse\", or \"gamepad\". Any of them if empty"))
        .property("cancel", &ListenOptions::cancel, Attr::tooltip("An input that stops waiting"));

    registry.service<InputService>("Input")
        .description("The actions of the project file, the mouse, and which device belongs to which player. A player is a "
                     "number from 1 to 8. Without one, all devices count together.")
        .method("isDown", &InputService::isDown, {"action", "player"}, "Whether a button action is held now.")
        .method("wasPressed", &InputService::wasPressed, {"action", "player"},
                "Whether a button action was pressed since the previous frame, or the previous fixed step in "
                "OnFixedUpdate.")
        .method("wasReleased", &InputService::wasReleased, {"action", "player"},
                "Whether a button action was released since the previous frame, or the previous fixed step in "
                "OnFixedUpdate.")
        .method("axis", &InputService::axis, {"action", "player"}, "The value of an axis action, from -1 to 1.")
        .method("vector", &InputService::vector, {"action", "player"},
                "The value of a vector action, with a length of at most 1.")
        .method("mousePosition", &InputService::mousePosition, {},
                "The position of the pointer in pixels from the top left of the window.")
        .method("mouseDelta", &InputService::mouseDelta, {},
                "The movement of the pointer in pixels, over the same time as wasPressed.")
        .method("mouseWheel", &InputService::mouseWheel, {},
                "The movement of the wheel, over the same time as wasPressed. Positive is away from the player.")
        .method("lastDevice", &InputService::lastDevice, {"player"},
                "What was used last: \"keyboard\", \"mouse\", or \"gamepad\".")
        .method("pressedBy", &InputService::pressedBy, {"action"},
                "The devices that pressed a button action, over the same time as wasPressed. A device is \"keyboard\", "
                "which includes the mouse, or a gamepad, such as \"gamepad1\".")
        .method("assignDevice", &InputService::assignDevice, {"device", "player"},
                "Gives a device to a player, or to nobody without one. A player can have several.")
        .method("playerOf", &InputService::playerOf, {"device"}, "The player that a device belongs to, or nil.")
        .method("devicesOf", &InputService::devicesOf, {"player"},
                "The connected devices of a player. Empty if they have lost their gamepad.")
        .method("pushContext", &InputService::pushContext, {"self", "context"},
                "Activates an input context above the others from the next frame, until popContext or until the script "
                "is destroyed.")
        .method("popContext", &InputService::popContext, {"self", "context"},
                "Ends an input context that this script has activated, from the next frame.")
        .method("bindings", &InputService::bindings, {"action"}, "The bindings of an action, in order.")
        .method("listen", &InputService::listen, {"self", "options", "handler"},
                "Waits for the next key, button, or stick movement, and calls handler(self, binding) with its name, or "
                "with nil if it was the one that cancels. The input does nothing else.")
        .method("conflicts", &InputService::conflicts, {"action", "binding"},
                "The names of other actions in the same context that already use an input.")
        .method("rebind", &InputService::rebind, {"action", "index", "binding", "part"},
                "Replaces a binding of an action and saves it for the player. The part is \"negative\" or "
                "\"positive\", for an axis of two inputs.")
        .method("resetBindings", &InputService::resetBindings, {"action"},
                "Restores the bindings of the project, for all actions if none is given.")
        .method("displayName", &InputService::displayName, {"binding"},
                "The name of an input for players. Keys are named as on the player's keyboard.");
}

Result<void> VizslaModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(settings_, readInputSettings(section));
    return {};
}

void VizslaModule::addSystems(corgi::World& world) {
    auto& input = world.addService<InputService>(world, platform_, settings_);
    world.addSystem<ReadInput>(input, platform_);
    world.addSystem<EndFixedStep>(input);
}

}  // namespace mutt::vizsla
