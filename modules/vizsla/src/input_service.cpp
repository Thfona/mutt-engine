#include "mutt/vizsla/input_service.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace mutt::vizsla {
namespace {

using namespace newfoundland;

// An analog trigger counts as pressed above this.
constexpr float triggerThreshold = 0.5f;

template <class E>
constexpr std::size_t indexOf(E value) {
    return static_cast<std::size_t>(value);
}

template <class... F>
struct Overloaded : F... {
    using F::operator()...;
};
template <class... F>
Overloaded(F...) -> Overloaded<F...>;

float furthest(float a, float b) { return std::abs(b) > std::abs(a) ? b : a; }

const char* nameOf(ActionType type) {
    return type == ActionType::Button ? "a button" : type == ActionType::Axis ? "an axis" : "a vector";
}

}  // namespace

InputService::InputService(const corgi::World& world, const InputSettings& settings)
    : world_(world), settings_(settings), values_(settings.actions.size()) {
    for (Changes* changes : {&frame_, &fixedStep_}) {
        changes->pressed.resize(settings.actions.size());
        changes->released.resize(settings.actions.size());
    }
}

void InputService::Changes::clear() {
    std::fill(pressed.begin(), pressed.end(), false);
    std::fill(released.begin(), released.end(), false);
    mouseDelta = {};
    wheel = 0.0f;
}

Result<std::size_t> InputService::find(const std::string& name, ActionType type) const {
    const auto it = std::ranges::find(settings_.actions, name, &Action::name);
    if (it == settings_.actions.end()) {
        return Error(ErrorCode::NotFound, std::format("the project has no input action called \"{}\"", name));
    }
    if (it->type != type) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the action \"{}\" is {}, not {}", name, nameOf(it->type), nameOf(type)));
    }
    return static_cast<std::size_t>(it - settings_.actions.begin());
}

const InputService::Changes& InputService::recent() const {
    switch (world_.currentPhase()) {
        case corgi::Phase::FixedUpdate:
        case corgi::Phase::Physics:
        case corgi::Phase::PhysicsEvents: return fixedStep_;
        default: return frame_;
    }
}

Result<bool> InputService::isDown(const std::string& action) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button));
    return values_[index].x > 0.0f;
}

Result<bool> InputService::wasPressed(const std::string& action) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button));
    return static_cast<bool>(recent().pressed[index]);
}

Result<bool> InputService::wasReleased(const std::string& action) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button));
    return static_cast<bool>(recent().released[index]);
}

Result<float> InputService::axis(const std::string& action) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Axis));
    return values_[index].x;
}

Result<Vec2> InputService::vector(const std::string& action) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Vector));
    return values_[index];
}

void InputService::beginFrame(std::span<const PlatformEvent> events, bool paused) {
    frame_.clear();
    if (paused) {
        // No fixed step runs, so what is pressed in a menu must not wait for the end of the pause.
        fixedStep_.clear();
    }
    // Actions are updated after each event, so a press and release within one frame still counts.
    for (const PlatformEvent& event : events) {
        apply(event);
        updateActions();
    }
    if (paused) {
        fixedStep_.clear();
    }
}

void InputService::apply(const PlatformEvent& event) {
    std::visit(Overloaded{
                   [&](const KeyEvent& e) { keys_[indexOf(e.key)] = e.down; },
                   [&](const MouseMoveEvent& e) {
                       mouse_ = e.position;
                       frame_.mouseDelta += e.delta;
                       fixedStep_.mouseDelta += e.delta;
                   },
                   [&](const MouseButtonEvent& e) { mouseButtons_[indexOf(e.button)] = e.down; },
                   [&](const MouseWheelEvent& e) {
                       frame_.wheel += e.amount.y;
                       fixedStep_.wheel += e.amount.y;
                   },
                   [&](const GamepadButtonEvent& e) { gamepads_[e.gamepad].buttons[indexOf(e.button)] = e.down; },
                   [&](const GamepadAxisEvent& e) { gamepads_[e.gamepad].axes[indexOf(e.axis)] = e.value; },
                   [&](const GamepadDisconnectedEvent& e) { gamepads_.erase(e.gamepad); },
                   [](const auto&) {},
               },
               event);
}

void InputService::updateActions() {
    for (std::size_t i = 0; i < settings_.actions.size(); ++i) {
        const Action& action = settings_.actions[i];
        Vec2 value;
        for (const Binding& binding : action.bindings) {
            if (action.type == ActionType::Vector) {
                for (const auto& [id, gamepad] : gamepads_) {
                    const Vec2 candidate = stick(gamepad, std::get<Stick>(binding.positive));
                    value = lengthSquared(candidate) > lengthSquared(value) ? candidate : value;
                }
            } else {
                const float amount =
                    valueOf(binding.positive) - (binding.negative ? valueOf(*binding.negative) : 0.0f);
                value.x = action.type == ActionType::Button ? std::max(value.x, amount > triggerThreshold ? 1.0f : 0.0f)
                                                            : furthest(value.x, std::clamp(amount, -1.0f, 1.0f));
            }
        }
        if (action.type == ActionType::Button && value.x != values_[i].x) {
            const bool down = value.x > 0.0f;
            (down ? frame_.pressed : frame_.released)[i] = true;
            (down ? fixedStep_.pressed : fixedStep_.released)[i] = true;
        }
        values_[i] = value;
    }
}

float InputService::valueOf(const Source& source) const {
    const auto fromGamepads = [&](auto&& read) {
        float value = 0.0f;
        for (const auto& [id, gamepad] : gamepads_) {
            value = furthest(value, read(gamepad));
        }
        return value;
    };
    return std::visit(
        Overloaded{
            [&](Key key) { return keys_[indexOf(key)] ? 1.0f : 0.0f; },
            [&](MouseButton button) { return mouseButtons_[indexOf(button)] ? 1.0f : 0.0f; },
            [&](GamepadButton button) {
                return fromGamepads([&](const Gamepad& pad) { return pad.buttons[indexOf(button)] ? 1.0f : 0.0f; });
            },
            [&](GamepadAxis axis) {
                return fromGamepads([&](const Gamepad& pad) {
                    switch (axis) {
                        case GamepadAxis::LeftStickX: return stick(pad, Stick::Left).x;
                        case GamepadAxis::LeftStickY: return stick(pad, Stick::Left).y;
                        case GamepadAxis::RightStickX: return stick(pad, Stick::Right).x;
                        case GamepadAxis::RightStickY: return stick(pad, Stick::Right).y;
                        default: return pad.axes[indexOf(axis)];
                    }
                });
            },
            [](Stick) { return 0.0f; },
        },
        source);
}

Vec2 InputService::stick(const Gamepad& gamepad, Stick stick) const {
    const bool left = stick == Stick::Left;
    const Vec2 raw{gamepad.axes[indexOf(left ? GamepadAxis::LeftStickX : GamepadAxis::RightStickX)],
                   gamepad.axes[indexOf(left ? GamepadAxis::LeftStickY : GamepadAxis::RightStickY)]};
    const float length = basenji::length(raw);
    if (length <= settings_.deadZone) {
        return {};
    }
    // Starts from zero at the edge of the dead zone. The corners of some sticks are further out than 1.
    return raw * (std::min((length - settings_.deadZone) / (1.0f - settings_.deadZone), 1.0f) / length);
}

}  // namespace mutt::vizsla
