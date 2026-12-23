#pragma once

#include <array>
#include <cstddef>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/world.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/vizsla/actions.h"

namespace mutt::vizsla {

// The state of every device and action, for one world. What scripts know as Input. See docs/specs/vizsla.md §3.
class InputService final : public collie::Reflected {
public:
    // The settings must outlive the service.
    InputService(const corgi::World& world, const InputSettings& settings);

    // An unknown action, or one of another type, is an error.
    Result<bool> isDown(const std::string& action) const;
    // Since the last check point, which is the previous fixed step during a fixed step, and otherwise the previous frame.
    Result<bool> wasPressed(const std::string& action) const;
    Result<bool> wasReleased(const std::string& action) const;
    Result<float> axis(const std::string& action) const;
    Result<Vec2> vector(const std::string& action) const;

    // In pixels from the top left of the window, with Y down.
    Vec2 mousePosition() const { return mouse_; }
    Vec2 mouseDelta() const { return recent().mouseDelta; }
    // Positive is away from the player.
    float mouseWheel() const { return recent().wheel; }

    // --- Used by the systems of Vizsla ---

    // Starts a frame with the events that arrived since the last one.
    void beginFrame(std::span<const newfoundland::PlatformEvent> events, bool paused);
    void endFixedStep() { fixedStep_.clear(); }

private:
    struct Gamepad {
        std::array<bool, static_cast<std::size_t>(newfoundland::GamepadButton::Count)> buttons{};
        std::array<float, static_cast<std::size_t>(newfoundland::GamepadAxis::Count)> axes{};
    };
    // What has changed since a check point.
    struct Changes {
        std::vector<bool> pressed;
        std::vector<bool> released;
        Vec2 mouseDelta;
        float wheel = 0.0f;
        void clear();
    };

    Result<std::size_t> find(const std::string& action, ActionType type) const;
    const Changes& recent() const;
    void apply(const newfoundland::PlatformEvent& event);
    // Repeats what the devices say, and records presses and releases.
    void updateActions();
    float valueOf(const Source& source) const;
    Vec2 stick(const Gamepad& gamepad, Stick stick) const;

    const corgi::World& world_;
    const InputSettings& settings_;
    std::array<bool, static_cast<std::size_t>(newfoundland::Key::Count)> keys_{};
    std::array<bool, static_cast<std::size_t>(newfoundland::MouseButton::Count)> mouseButtons_{};
    // All of them control the same actions.
    std::map<newfoundland::GamepadId, Gamepad> gamepads_;
    Vec2 mouse_;

    // For each action. Buttons are 0 or 1 in x, and axes use x.
    std::vector<Vec2> values_;
    Changes frame_;
    Changes fixedStep_;
};

}  // namespace mutt::vizsla
