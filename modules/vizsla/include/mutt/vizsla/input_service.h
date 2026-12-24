#pragma once

#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/component.h"
#include "mutt/corgi/world.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/vizsla/actions.h"

namespace mutt::vizsla {

// Sent on the world channel.
struct GamepadConnected {
    std::string name;
};
struct GamepadDisconnected {
    std::string name;
};

// One binding of an action, for scripts. Either the first is set, or both others.
struct BindingNames {
    std::optional<std::string> binding;
    std::optional<std::string> negative;
    std::optional<std::string> positive;
};

struct ListenOptions {
    ActionType type = ActionType::Button;  // of the action that the input is for
    std::optional<std::string> device;     // any if empty
    std::optional<std::string> cancel;
};

// A key that edits text, for a field that is being filled in.
struct TextKey {
    enum class Kind { Left, Right, Home, End, Backspace, Delete, Enter, Escape, SelectAll, Copy, Cut, Paste };
    Kind kind;
    bool word = false;    // with Ctrl
    bool select = false;  // with Shift
};

// Text that an input method is still composing.
struct Composition {
    std::string text;
    // The caret, or the part that is being chosen. In bytes of the text.
    std::size_t start = 0;
    std::size_t length = 0;
};

// Decides which inputs are kept from gameplay. The UI has one. See docs/specs/vizsla.md §4.3.
class InputFilter {
public:
    struct Decision {
        bool uiActive = false;      // whether the UI context receives input
        bool blockAll = false;      // no other context receives any
        bool blockPointer = false;  // no other context receives mouse buttons or the wheel
        bool typing = false;        // no context receives keys. They write text instead
    };
    // What an event did to the pointer. Other events change nothing but the time of the decision.
    struct Pointer {
        Vec2 position;  // in pixels of the window
        bool moved = false;
        bool pressed = false;  // the left button
        bool released = false;
        bool cancelled = false;  // the window lost the focus, so there may be no release
    };
    virtual ~InputFilter() = default;
    // Called at the start of a frame, and then for each event, once the devices have changed. It must not run scripts,
    // which would see half of a frame.
    virtual Decision decide(const Pointer& pointer) = 0;

    // Called before decide, and only while the last decision was that the player types.
    virtual void write(const std::string&) {}
    virtual void compose(const Composition&) {}
    virtual void edit(const TextKey&) {}
};

// The state of every device and action, for one world. What scripts know as Input. See docs/specs/vizsla.md.
class InputService final : public collie::Reflected {
public:
    // The settings are copied. The platform must outlive the service. In play mode, bindings that the player has changed
    // are read from the user's folder.
    InputService(corgi::World& world, newfoundland::Platform& platform, const InputSettings& settings);

    // --- Actions ---

    // An unknown action, or one of another type, is an error. If several contexts have the action, the newest active one
    // counts. "context/action" names one of them.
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
    // "keyboard", "mouse", or "gamepad".
    const std::string& lastDevice() const { return lastDevice_; }

    // --- Contexts ---

    // Both take effect at the start of the next frame, so that a frame is never half in one context. The context ends
    // with the component. Pushing it again moves it to the top.
    Result<void> pushContext(Handle<corgi::Component> owner, const std::string& context);
    // Does nothing if the component has not pushed it.
    Result<void> popContext(Handle<corgi::Component> owner, const std::string& context);

    // --- Changing bindings ---

    Result<std::vector<BindingNames>> bindings(const std::string& action) const;
    // Calls the handler with the name of the next input, or with nothing for the one that cancels. The input does nothing
    // else. A new call replaces the one before.
    Result<void> listen(Handle<corgi::Component> owner, ListenOptions options,
                        std::shared_ptr<collie::Callback> handler);
    // The names of other actions in the same context that already use an input.
    Result<std::vector<std::string>> conflicts(const std::string& action, const std::string& binding) const;
    // Counts from 1. The part is "negative" or "positive", for a binding of two inputs.
    Result<void> rebind(const std::string& action, std::int64_t index, const std::string& binding,
                        const std::optional<std::string>& part);
    // Of all actions if none is given.
    Result<void> resetBindings(const std::optional<std::string>& action);
    // What to call an input in front of players.
    Result<std::string> displayName(const std::string& binding) const;

    // --- Used by the systems of Vizsla, and by Papillon ---

    // The filter must outlive the last frame, or be removed with nullptr.
    void setFilter(InputFilter* filter) { filter_ = filter; }
    // See newfoundland::Platform. Needed in every frame in which the player types.
    void showTextInput(const Rect& line, float caret) { platform_.showTextInput(line, caret); }
    void hideTextInput() { platform_.hideTextInput(); }
    std::string clipboardText() const { return platform_.clipboardText(); }
    void setClipboardText(const std::string& text);
    // Starts a frame with the events that arrived since the last one.
    void beginFrame(std::span<const newfoundland::PlatformEvent> events, bool paused);
    // Tells scripts what happened. Runs after beginFrame, once the state of the frame is complete.
    void notify();
    void endFixedStep() { fixedStep_.clear(); }

private:
    struct Gamepad {
        std::string name;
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
    struct ContextState {
        InputSet received = InputSet().set();
        // Held since before the context received them. They count again once they were released.
        InputSet waiting;
        bool active = false;
        std::size_t firstAction = 0;  // in the values of all actions
    };
    struct Pushed {
        Handle<corgi::Component> owner;
        std::weak_ptr<const void> lifetime;
        std::size_t context;
    };
    struct Listener {
        Handle<corgi::Component> owner;
        std::weak_ptr<const void> lifetime;
        std::shared_ptr<collie::Callback> handler;
        ActionType type = ActionType::Button;
        std::string device;
        std::optional<Source> cancel;
        std::optional<Source> heard;
        bool done = false;
    };
    // The context and the action in it.
    using Place = std::pair<std::size_t, std::size_t>;

    Result<Place> place(const std::string& name) const;
    const Action& at(Place place) const { return contexts_[place.first].actions[place.second]; }
    std::size_t indexOfValue(Place place) const { return states_[place.first].firstAction + place.second; }
    Result<std::size_t> find(const std::string& name, ActionType type) const;
    Result<std::size_t> findContext(const std::string& name) const;
    // The active contexts, from the one that receives input first.
    // Valid until the next call.
    const std::vector<std::size_t>& order() const;
    mutable std::vector<std::size_t> order_{};

    const Changes& recent() const;
    // Whether an event counts at all.
    bool isIgnored(const newfoundland::PlatformEvent& event) const;
    void apply(const newfoundland::PlatformEvent& event);
    // The input that an event starts to use, as it would be bound to an action of a type.
    std::optional<Source> startedBy(const newfoundland::PlatformEvent& event, ActionType type) const;
    // Passes what the player types to the filter.
    void type(const newfoundland::PlatformEvent& event);
    // Whether a listener took the event.
    bool hear(const newfoundland::PlatformEvent& event);
    void update();
    void updateActions(std::size_t context);
    InputSet held() const;
    float valueOf(const Source& source, const InputSet& usable) const;
    Vec2 stick(const Gamepad& gamepad, Stick stick, const InputSet& usable) const;

    void loadChanges();
    void saveChanges() const;

    corgi::World& world_;
    newfoundland::Platform& platform_;
    float deadZone_;
    std::vector<InputContext> defaults_;
    std::vector<InputContext> contexts_;
    std::vector<ContextState> states_;
    std::vector<Pushed> pushed_;  // the newest is last
    InputFilter* filter_ = nullptr;
    InputFilter::Decision decision_;

    bool focused_ = true;
    std::array<bool, static_cast<std::size_t>(newfoundland::Key::Count)> keys_{};
    std::array<bool, static_cast<std::size_t>(newfoundland::MouseButton::Count)> mouseButtons_{};
    // All of them control the same actions.
    std::map<newfoundland::GamepadId, Gamepad> gamepads_;
    Vec2 mouse_;
    std::string lastDevice_ = "keyboard";
    std::optional<Listener> listener_;
    std::vector<std::pair<bool, std::string>> connections_;  // whether connected, and the name

    // For each action. Buttons are 0 or 1 in x, and axes use x.
    std::vector<Vec2> values_;
    Changes frame_;
    Changes fixedStep_;
};

}  // namespace mutt::vizsla
