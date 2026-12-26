#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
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
    std::string device;                  // such as "gamepad1"
    std::optional<std::int64_t> player;  // who gets it back, because they lost one
};
struct GamepadDisconnected {
    std::string name;
    std::string device;
    std::optional<std::int64_t> player;  // whose it was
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
        // Only this player uses the UI. The inputs of the others go to the game, unless blockAll is set.
        std::optional<std::int64_t> uiPlayer = std::nullopt;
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
    static constexpr std::int64_t mostPlayers = 8;
    // From 1 to mostPlayers. Without one, all devices count, whether or not they belong to a player.
    using Player = std::optional<std::int64_t>;

    // The settings are copied. The platform must outlive the service. In play mode, bindings that the player has changed
    // are read from the user's folder.
    InputService(corgi::World& world, newfoundland::Platform& platform, const InputSettings& settings);

    // --- Actions ---

    // An unknown action, or one of another type, is an error. If several contexts have the action, the newest active one
    // counts. "context/action" names one of them.
    Result<bool> isDown(const std::string& action, Player player = {}) const;
    // Since the last check point, which is the previous fixed step during a fixed step, and otherwise the previous frame.
    Result<bool> wasPressed(const std::string& action, Player player = {}) const;
    Result<bool> wasReleased(const std::string& action, Player player = {}) const;
    Result<float> axis(const std::string& action, Player player = {}) const;
    Result<Vec2> vector(const std::string& action, Player player = {}) const;

    // In pixels from the top left of the window, with Y down.
    Vec2 mousePosition() const { return mouse_; }
    Vec2 mouseDelta() const { return recent().mouseDelta; }
    // Positive is away from the player.
    float mouseWheel() const { return recent().wheel; }
    // "keyboard", "mouse", or "gamepad".
    Result<std::string> lastDevice(Player player = {}) const;

    // --- Players. See docs/specs/vizsla.md §4.5 ---

    // A device is "keyboard", which includes the mouse, or a gamepad, such as "gamepad1".

    // The devices that pressed a button action, over the same time as wasPressed. Also those that did it while another
    // one held it.
    Result<std::vector<std::string>> pressedBy(const std::string& action) const;
    // Gives a device to a player, or to nobody. What is held on it counts once it was released.
    Result<void> assignDevice(const std::string& device, Player player);
    Result<Player> playerOf(const std::string& device) const;
    // Those that are connected.
    Result<std::vector<std::string>> devicesOf(std::int64_t player) const;
    // Whether one is connected. A lost gamepad does not count.
    bool hasDevice(std::int64_t player) const { return hasDevices(static_cast<std::size_t>(player)); }
    bool hasKeyboard(std::int64_t player) const { return keyboardPlayer_ == static_cast<std::size_t>(player); }
    static Result<void> checkPlayer(Player player);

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
        std::size_t seat = 0;  // the index of its seat
    };
    // What scripts call "gamepad1" and so on. It stays with its player while no gamepad is connected.
    struct Seat {
        std::string name;  // of the gamepad that is or was here
        bool connected = false;
        std::size_t player = 0;
    };
    // Every action has one value for all devices together, and one for each player. These are the views 0 and 1 to 8.
    static constexpr std::size_t viewCount = static_cast<std::size_t>(mostPlayers) + 1;
    // 0 is the keyboard with the mouse, and the others are the seats.
    using Device = std::size_t;
    struct Press {
        std::size_t action;  // the index of its value
        Device device;
    };
    // What has changed since a check point.
    struct Changes {
        std::vector<bool> pressed;
        std::vector<bool> released;
        Vec2 mouseDelta;
        float wheel = 0.0f;
        std::vector<Press> presses;
        void clear();
    };
    struct ContextState {
        struct View {
            InputSet received = InputSet().set();
            // Held since before the context received them. They count again once they were released.
            InputSet waiting;
        };
        std::array<View, viewCount> views;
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
    Result<std::size_t> find(const std::string& name, ActionType type, Player player) const;
    Result<std::size_t> findContext(const std::string& name) const;
    // The active contexts, from the one that receives input first.
    // Valid until the next call.
    const std::vector<std::size_t>& order() const;
    mutable std::vector<std::size_t> order_{};

    const Changes& recent() const;
    // Whether an event counts at all.
    bool isIgnored(const newfoundland::PlatformEvent& event) const;
    void apply(const newfoundland::PlatformEvent& event);
    // The inputs that an event starts to use, as they would be bound to an action of a type. Several only for a stick,
    // whose directions depend on each other.
    std::vector<Source> startedBy(const newfoundland::PlatformEvent& event, ActionType type) const;
    // Passes what the player types to the filter.
    void type(const newfoundland::PlatformEvent& event);
    // Whether a listener took the event.
    bool hear(const newfoundland::PlatformEvent& event);
    void update();
    void updateView(std::size_t view);
    void updateActions(std::size_t context, std::size_t view);
    InputSet held(std::size_t view) const;
    InputSet heldOnKeyboard() const;
    InputSet heldOn(const Gamepad& gamepad) const;
    float valueOf(const Source& source, const InputSet& usable, std::size_t view) const;
    Vec2 stick(const Gamepad& gamepad, Stick stick, const InputSet& usable) const;

    bool hasDevices(std::size_t view) const;
    bool belongsTo(const Gamepad& gamepad, std::size_t view) const { return view == 0 || seats_[gamepad.seat].player == view; }
    bool hasKeyboardIn(std::size_t view) const { return view == 0 || keyboardPlayer_ == view; }
    // The gamepad of an event. One that was not announced takes a seat now.
    Gamepad& gamepad(newfoundland::GamepadId id, const std::string& name = {});
    // Empty for an event that is not of a device.
    std::optional<Device> deviceOf(const newfoundland::PlatformEvent& event) const;
    Result<Device> findDevice(const std::string& name) const;
    static std::string nameOf(Device device);
    // Remembers which actions an input pressed, for pressedBy.
    void addPresses(const Source& source, Device device);

    void loadChanges();
    void saveChanges() const;

    corgi::World& world_;
    newfoundland::Platform& platform_;
    float deadZone_;
    std::vector<InputContext> defaults_;
    std::vector<InputContext> contexts_;
    std::vector<ContextState> states_;
    std::vector<Pushed> pushed_;  // the newest is last
    std::vector<std::size_t> turnedOn_;  // their contexts when the frame began, so that all scripts see the same ones
    InputFilter* filter_ = nullptr;
    InputFilter::Decision decision_;

    bool focused_ = true;
    std::array<bool, static_cast<std::size_t>(newfoundland::Key::Count)> keys_{};
    std::array<bool, static_cast<std::size_t>(newfoundland::MouseButton::Count)> mouseButtons_{};
    std::map<newfoundland::GamepadId, Gamepad> gamepads_;
    Vec2 mouse_;
    std::vector<Seat> seats_;
    std::size_t keyboardPlayer_ = 0;
    std::array<const char*, viewCount> lastDevice_{};
    std::array<bool, viewCount> hadDevices_{};
    float wheelRest_ = 0.0f;  // what is left of the last step of the wheel, because some mice report less than one
    std::optional<Listener> listener_;
    std::vector<std::variant<GamepadConnected, GamepadDisconnected>> connections_;

    // For each action of the first view, then of the next. Buttons are 0 or 1 in x, and axes use x.
    std::vector<Vec2> values_;
    Changes frame_;
    Changes fixedStep_;
};

}  // namespace mutt::vizsla
