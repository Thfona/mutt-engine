#include "mutt/vizsla/input_service.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/beagle/log.h"

namespace mutt::vizsla {
namespace {

using namespace newfoundland;

// An analog input counts as pressed above this.
constexpr float pressThreshold = 0.5f;

constexpr const char* changesFile = "user://input.json";
constexpr const char* changesFormat = "mutt.input";
constexpr int changesVersion = 1;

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

const char* describe(ActionType type) {
    return type == ActionType::Button ? "a button" : type == ActionType::Axis ? "an axis" : "a vector";
}

std::string kindOf(const Source& source) {
    return std::holds_alternative<Key>(source) ? "keyboard"
           : std::holds_alternative<MouseButton>(source) ? "mouse"
                                                         : "gamepad";
}

Error noAction(const std::string& name) {
    return Error(ErrorCode::NotFound, std::format("the project has no input action called \"{}\"", name));
}

std::optional<std::size_t> indexOfAction(const InputContext& context, std::string_view name) {
    const auto it = std::ranges::find(context.actions, name, &Action::name);
    return it != context.actions.end() ? std::optional(static_cast<std::size_t>(it - context.actions.begin()))
                                       : std::nullopt;
}

}  // namespace

InputService::InputService(corgi::World& world, Platform& platform, const InputSettings& settings)
    : world_(world),
      platform_(platform),
      deadZone_(settings.deadZone),
      defaults_(settings.contexts),
      contexts_(settings.contexts),
      states_(settings.contexts.size()) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < contexts_.size(); ++i) {
        states_[i].firstAction = count;
        count += contexts_[i].actions.size();
    }
    states_.front().active = true;
    lastDevice_.fill("keyboard");
    values_.resize(count * viewCount);
    for (Changes* changes : {&frame_, &fixedStep_}) {
        changes->pressed.resize(count * viewCount);
        changes->released.resize(count * viewCount);
    }
    if (!world.isEditMode()) {
        loadChanges();
    }
}

void InputService::Changes::clear() {
    std::fill(pressed.begin(), pressed.end(), false);
    std::fill(released.begin(), released.end(), false);
    mouseDelta = {};
    wheel = 0.0f;
    presses.clear();
}

// --- Finding actions -----------------------------------------------------------------------------------------------

const std::vector<std::size_t>& InputService::order() const {
    std::vector<std::size_t>& result = order_;
    result.clear();
    if (decision_.uiActive) {
        result.push_back(1);
    }
    for (std::size_t i = turnedOn_.size(); i-- > 0;) {
        // Several scripts can use the same context.
        if (std::ranges::find(result, turnedOn_[i]) == result.end()) {
            result.push_back(turnedOn_[i]);
        }
    }
    result.push_back(0);
    return result;
}

Result<InputService::Place> InputService::place(const std::string& name) const {
    std::optional<Place> found;
    const auto look = [&](std::size_t context) {
        if (!found) {
            if (const auto action = indexOfAction(contexts_[context], name)) {
                found = Place{context, *action};
            }
        }
    };
    for (const std::size_t context : order()) {
        if (states_[context].active) {
            look(context);
        }
    }
    for (std::size_t i = 0; i < contexts_.size(); ++i) {
        look(i);
    }
    if (const auto slash = name.find('/'); !found && slash != std::string::npos) {
        const auto context = std::ranges::find(contexts_, name.substr(0, slash), &InputContext::name);
        if (context != contexts_.end()) {
            if (const auto action = indexOfAction(*context, std::string_view(name).substr(slash + 1))) {
                found = Place{static_cast<std::size_t>(context - contexts_.begin()), *action};
            }
        }
    }
    return found ? Result<Place>(*found) : noAction(name);
}

Result<std::size_t> InputService::find(const std::string& name, ActionType type, Player player) const {
    MUTT_TRY(checkPlayer(player));
    MUTT_TRY_ASSIGN(const Place found, place(name));
    if (at(found).type != type) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the action \"{}\" is {}, not {}", name, describe(at(found).type), describe(type)));
    }
    return static_cast<std::size_t>(player.value_or(0)) * (values_.size() / viewCount) + indexOfValue(found);
}

const InputService::Changes& InputService::recent() const {
    switch (world_.currentPhase()) {
        case corgi::Phase::FixedUpdate:
        case corgi::Phase::Physics:
        case corgi::Phase::PhysicsEvents: return fixedStep_;
        default: return frame_;
    }
}

Result<bool> InputService::isDown(const std::string& action, Player player) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button, player));
    return values_[index].x > 0.0f;
}

Result<bool> InputService::wasPressed(const std::string& action, Player player) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button, player));
    return static_cast<bool>(recent().pressed[index]);
}

Result<bool> InputService::wasReleased(const std::string& action, Player player) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button, player));
    return static_cast<bool>(recent().released[index]);
}

Result<float> InputService::axis(const std::string& action, Player player) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Axis, player));
    return values_[index].x;
}

Result<Vec2> InputService::vector(const std::string& action, Player player) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Vector, player));
    return values_[index];
}

Result<std::string> InputService::lastDevice(Player player) const {
    MUTT_TRY(checkPlayer(player));
    return std::string(lastDevice_[static_cast<std::size_t>(player.value_or(0))]);
}

// --- Players -------------------------------------------------------------------------------------------------------

Result<void> InputService::checkPlayer(Player player) {
    if (player && (*player < 1 || *player > mostPlayers)) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("players have the numbers 1 to {}, so there is no player {}", mostPlayers, *player));
    }
    return {};
}

std::string InputService::nameOf(Device device) {
    return device == 0 ? "keyboard" : std::format("gamepad{}", device);
}

Result<InputService::Device> InputService::findDevice(const std::string& name) const {
    for (Device device = 0; device <= seats_.size(); ++device) {
        if (name == nameOf(device)) {
            return device;
        }
    }
    return Error(ErrorCode::NotFound,
                 std::format("there is no device \"{}\". The devices are \"keyboard\", which includes the mouse, and one "
                             "for each gamepad that was connected, such as \"gamepad1\"",
                             name));
}

Result<std::vector<std::string>> InputService::pressedBy(const std::string& action) const {
    MUTT_TRY_ASSIGN(const std::size_t index, find(action, ActionType::Button, std::nullopt));
    std::vector<std::string> names;
    for (const Press& press : recent().presses) {
        if (press.action == index && std::ranges::find(names, nameOf(press.device)) == names.end()) {
            names.push_back(nameOf(press.device));
        }
    }
    return names;
}

Result<void> InputService::assignDevice(const std::string& device, Player player) {
    MUTT_TRY(checkPlayer(player));
    MUTT_TRY_ASSIGN(const Device index, findDevice(device));
    const auto view = static_cast<std::size_t>(player.value_or(0));
    std::size_t& owner = index == 0 ? keyboardPlayer_ : seats_[index - 1].player;
    if (owner == view) {
        return {};
    }
    owner = view;
    if (view == 0) {
        return {};
    }
    // The button that a player joined with must not also make them jump.
    InputSet inputs = index == 0 ? heldOnKeyboard() : InputSet();
    for (const auto& entry : gamepads_) {
        if (index != 0 && entry.second.seat == index - 1) {
            inputs |= heldOn(entry.second);
        }
    }
    for (ContextState& state : states_) {
        state.views[view].waiting |= inputs;
    }
    lastDevice_[view] = index == 0 ? "keyboard" : "gamepad";
    return {};
}

Result<InputService::Player> InputService::playerOf(const std::string& device) const {
    MUTT_TRY_ASSIGN(const Device index, findDevice(device));
    const std::size_t player = index == 0 ? keyboardPlayer_ : seats_[index - 1].player;
    return player != 0 ? Player(static_cast<std::int64_t>(player)) : Player();
}

Result<std::vector<std::string>> InputService::devicesOf(std::int64_t player) const {
    MUTT_TRY(checkPlayer(player));
    std::vector<std::string> names;
    if (hasKeyboard(player)) {
        names.push_back(nameOf(0));
    }
    for (std::size_t i = 0; i < seats_.size(); ++i) {
        if (seats_[i].connected && seats_[i].player == static_cast<std::size_t>(player)) {
            names.push_back(nameOf(i + 1));
        }
    }
    return names;
}

bool InputService::hasDevices(std::size_t view) const {
    return hasKeyboardIn(view) ||
           std::ranges::any_of(gamepads_, [&](const auto& entry) { return belongsTo(entry.second, view); });
}

InputService::Gamepad& InputService::gamepad(GamepadId id, const std::string& name) {
    if (const auto it = gamepads_.find(id); it != gamepads_.end()) {
        return it->second;
    }
    // A player who has lost a gamepad gets the next one, and best the same.
    const auto isFree = [](const Seat& seat) { return !seat.connected; };
    const auto isLost = [&](const Seat& seat) { return isFree(seat) && seat.player != 0; };
    auto seat = std::ranges::find_if(seats_, [&](const Seat& s) { return isLost(s) && s.name == name; });
    if (seat == seats_.end()) {
        seat = std::ranges::find_if(seats_, isLost);
    }
    if (seat == seats_.end()) {
        seat = std::ranges::find_if(seats_, isFree);
    }
    if (seat == seats_.end()) {
        seat = seats_.insert(seats_.end(), Seat{});
    }
    seat->name = name;
    seat->connected = true;
    Gamepad& added = gamepads_[id];
    added.name = name;
    added.seat = static_cast<std::size_t>(seat - seats_.begin());
    return added;
}

std::optional<InputService::Device> InputService::deviceOf(const PlatformEvent& event) const {
    const auto seat = [&](GamepadId id) {
        const auto it = gamepads_.find(id);
        return it != gamepads_.end() ? std::optional<Device>(it->second.seat + 1) : std::nullopt;
    };
    if (const auto* button = std::get_if<GamepadButtonEvent>(&event)) {
        return seat(button->gamepad);
    }
    if (const auto* axis = std::get_if<GamepadAxisEvent>(&event)) {
        return seat(axis->gamepad);
    }
    if (std::holds_alternative<KeyEvent>(event) || std::holds_alternative<MouseMoveEvent>(event) ||
        std::holds_alternative<MouseButtonEvent>(event) || std::holds_alternative<MouseWheelEvent>(event)) {
        return 0;
    }
    return std::nullopt;
}

void InputService::addPresses(const Source& source, Device device) {
    for (const std::size_t context : order()) {
        const ContextState::View& view = states_[context].views[0];
        if ((inputsOf(source) & view.received & ~view.waiting).none()) {
            continue;
        }
        for (std::size_t a = 0; a < contexts_[context].actions.size(); ++a) {
            const Action& action = contexts_[context].actions[a];
            if (action.type == ActionType::Button && std::ranges::find(action.bindings, source, &Binding::positive) !=
                                                         action.bindings.end()) {
                for (Changes* changes : {&frame_, &fixedStep_}) {
                    changes->presses.push_back({indexOfValue({context, a}), device});
                }
            }
        }
    }
}

// --- Contexts ------------------------------------------------------------------------------------------------------

Result<std::size_t> InputService::findContext(const std::string& name) const {
    if (name == defaultContext || name == uiContext) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the context \"{}\" is not one that a script turns on or off", name));
    }
    const auto it = std::ranges::find(contexts_, name, &InputContext::name);
    if (it == contexts_.end()) {
        return Error(ErrorCode::NotFound, std::format("the project has no input context called \"{}\"", name));
    }
    return static_cast<std::size_t>(it - contexts_.begin());
}

Result<void> InputService::pushContext(Handle<corgi::Component> owner, const std::string& context) {
    MUTT_TRY_ASSIGN(const std::size_t index, findContext(context));
    const corgi::Component* component = world_.find(owner);
    if (!component) {
        return Error(ErrorCode::InvalidArgument, "a context needs the script that uses it, which is usually self");
    }
    std::erase_if(pushed_, [&](const Pushed& p) { return p.owner == owner && p.context == index; });
    pushed_.push_back({owner, component->lifetime(), index});
    return {};
}

Result<void> InputService::popContext(Handle<corgi::Component> owner, const std::string& context) {
    MUTT_TRY_ASSIGN(const std::size_t index, findContext(context));
    std::erase_if(pushed_, [&](const Pushed& p) { return p.owner == owner && p.context == index; });
    return {};
}

// --- Changing bindings ---------------------------------------------------------------------------------------------

Result<std::vector<BindingNames>> InputService::bindings(const std::string& action) const {
    MUTT_TRY_ASSIGN(const Place found, place(action));
    std::vector<BindingNames> names;
    for (const Binding& binding : at(found).bindings) {
        BindingNames entry;
        if (binding.negative) {
            entry.negative = sourceName(*binding.negative);
            entry.positive = sourceName(binding.positive);
        } else {
            entry.binding = sourceName(binding.positive);
        }
        names.push_back(std::move(entry));
    }
    return names;
}

Result<void> InputService::listen(Handle<corgi::Component> owner, ListenOptions options,
                                  std::shared_ptr<collie::Callback> handler) {
    const corgi::Component* component = world_.find(owner);
    if (!component) {
        return Error(ErrorCode::InvalidArgument, "listening needs the script that waits, which is usually self");
    }
    Listener listener;
    listener.owner = owner;
    listener.lifetime = component->lifetime();
    listener.handler = std::move(handler);
    listener.type = options.type;
    if (options.device) {
        if (*options.device != "keyboard" && *options.device != "mouse" && *options.device != "gamepad") {
            return Error(ErrorCode::InvalidArgument,
                         std::format("device must be \"keyboard\", \"mouse\", or \"gamepad\", and not \"{}\"",
                                     *options.device));
        }
        listener.device = *options.device;
    }
    if (options.cancel) {
        MUTT_TRY_ASSIGN(const Source cancel, parseSource(*options.cancel));
        MUTT_TRY(checkBinding({cancel, std::nullopt}, ActionType::Button));
        listener.cancel = cancel;
    }
    listener_ = std::move(listener);
    return {};
}

Result<std::vector<std::string>> InputService::conflicts(const std::string& action, const std::string& binding) const {
    MUTT_TRY_ASSIGN(const Place found, place(action));
    MUTT_TRY_ASSIGN(const Source source, parseSource(binding));
    std::vector<std::string> names;
    for (const Action& other : contexts_[found.first].actions) {
        const auto uses = [&](const Binding& b) {
            return overlap(b.positive, source) || (b.negative && overlap(*b.negative, source));
        };
        if (&other != &at(found) && std::ranges::any_of(other.bindings, uses)) {
            names.push_back(other.name);
        }
    }
    return names;
}

Result<void> InputService::rebind(const std::string& action, std::int64_t index, const std::string& binding,
                                  const std::optional<std::string>& part) {
    MUTT_TRY_ASSIGN(const Place found, place(action));
    MUTT_TRY_ASSIGN(const Source source, parseSource(binding));
    Action& target = contexts_[found.first].actions[found.second];
    if (index < 1 || index > static_cast<std::int64_t>(target.bindings.size())) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the action \"{}\" has {} binding(s), so there is no number {}", action,
                                 target.bindings.size(), index));
    }
    Binding& old = target.bindings[static_cast<std::size_t>(index - 1)];
    Binding changed{source, std::nullopt};
    if (part) {
        if (*part != "negative" && *part != "positive") {
            return Error(ErrorCode::InvalidArgument,
                         std::format("the part must be \"negative\" or \"positive\", and not \"{}\"", *part));
        }
        if (!old.negative) {
            return Error(ErrorCode::InvalidArgument,
                         std::format("binding {} of the action \"{}\" is one input, without parts", index, action));
        }
        changed = old;
        (*part == "negative" ? *changed.negative : changed.positive) = source;
    }
    MUTT_TRY(checkBinding(changed, target.type));
    old = changed;
    saveChanges();
    return {};
}

Result<void> InputService::resetBindings(const std::optional<std::string>& action) {
    if (action) {
        MUTT_TRY_ASSIGN(const Place found, place(*action));
        contexts_[found.first].actions[found.second] = defaults_[found.first].actions[found.second];
    } else {
        contexts_ = defaults_;
    }
    saveChanges();
    return {};
}

Result<std::string> InputService::displayName(const std::string& binding) const {
    MUTT_TRY_ASSIGN(const Source source, parseSource(binding));
    std::string label;
    if (const auto* key = std::get_if<Key>(&source)) {
        label = platform_.keyLabel(*key);
    } else if (source == Source(MouseButton::WheelUp) || source == Source(MouseButton::WheelDown)) {
        return source == Source(MouseButton::WheelUp) ? "Mouse wheel up" : "Mouse wheel down";
    } else if (const auto* button = std::get_if<GamepadButton>(&source)) {
        label = platform_.buttonLabel(*button);
    }
    if (!label.empty()) {
        return label;
    }
    const std::string name = sourceName(source);
    label = collie::labelFor(std::string_view(name).substr(name.find(':') + 1));
    if (std::holds_alternative<MouseButton>(source)) {
        label += " mouse button";
    } else if (label.starts_with("D Pad")) {
        label[1] = '-';
    }
    return label;
}

void InputService::loadChanges() {
    const auto text = world_.assets().readText(changesFile);
    if (!text) {
        if (text.error().code() != ErrorCode::NotFound) {
            MUTT_LOG_WARN("vizsla", "the player's bindings could not be read: {}", text.error().text());
        }
        return;
    }
    const auto file = collie::parseFile(*text, changesFormat, changesVersion, &world_.registry().migrations());
    const collie::Value* changed = file ? file->find("changed") : nullptr;
    if (!changed || !changed->asObject()) {
        MUTT_LOG_WARN("vizsla", "the player's bindings could not be read: {}",
                      file ? "\"changed\" is missing" : file.error().text());
        return;
    }
    for (const auto& [contextName, actions] : *changed->asObject()) {
        const auto context = std::ranges::find(contexts_, contextName, &InputContext::name);
        if (context == contexts_.end() || !actions.asObject()) {
            continue;  // from another version of the game
        }
        for (const auto& [name, list] : *actions.asObject()) {
            const auto action = indexOfAction(*context, name);
            if (!action || !list.asArray()) {
                continue;
            }
            std::vector<Binding> bindings;
            for (const collie::Value& value : *list.asArray()) {
                auto binding = readBinding(value, context->actions[*action].type);
                if (!binding) {
                    MUTT_LOG_WARN("vizsla", "the player's bindings of \"{}\" are not used: {}", name,
                                  binding.error().text());
                    break;
                }
                bindings.push_back(std::move(binding).value());
            }
            if (bindings.size() == list.asArray()->size()) {
                context->actions[*action].bindings = std::move(bindings);
            }
        }
    }
}

void InputService::saveChanges() const {
    collie::Object changed;
    for (std::size_t c = 0; c < contexts_.size(); ++c) {
        collie::Object actions;
        for (std::size_t a = 0; a < contexts_[c].actions.size(); ++a) {
            const Action& action = contexts_[c].actions[a];
            if (action.bindings != defaults_[c].actions[a].bindings) {
                collie::Array list;
                for (const Binding& binding : action.bindings) {
                    list.push_back(writeBinding(binding));
                }
                actions.set(action.name, std::move(list));
            }
        }
        if (!actions.empty()) {
            changed.set(contexts_[c].name, std::move(actions));
        }
    }
    collie::Object file = collie::makeFile(changesFormat, changesVersion);
    file.set("changed", std::move(changed));
    const auto save = [&]() -> Result<void> {
        MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(file)));
        return world_.assets().writeUserFile(changesFile, text);
    };
    // The bindings work all the same until the game ends.
    if (const auto saved = save(); !saved) {
        MUTT_LOG_WARN("vizsla", "the bindings could not be saved: {}", saved.error().text());
    }
}

// --- Frames --------------------------------------------------------------------------------------------------------

void InputService::beginFrame(std::span<const PlatformEvent> events, bool paused) {
    frame_.clear();
    if (paused) {
        // No fixed step runs, so what is pressed in a menu must not wait for the end of the pause.
        fixedStep_.clear();
    }
    std::erase_if(pushed_, [](const Pushed& p) { return p.lifetime.expired(); });
    turnedOn_.clear();
    std::ranges::transform(pushed_, std::back_inserter(turnedOn_), &Pushed::context);
    if (listener_ && listener_->lifetime.expired()) {
        listener_.reset();
    }
    decision_ = filter_ ? filter_->decide({.position = mouse_}) : InputFilter::Decision{};
    update();
    // Actions are updated after each event, so a press and release within one frame still counts.
    for (const PlatformEvent& event : events) {
        if (isIgnored(event)) {
            continue;
        }
        const bool heard = hear(event);
        std::vector<Source> started = heard ? std::vector<Source>() : startedBy(event, ActionType::Button);
        apply(event);
        if (heard) {
            // It does nothing until it is released. For a stick, that means all of it.
            InputSet inputs = inputsOf(*listener_->heard);
            for (const Stick side : {Stick::Left, Stick::Right}) {
                inputs |= overlap(side, *listener_->heard) ? inputsOf(side) : InputSet();
            }
            for (ContextState& state : states_) {
                for (ContextState::View& view : state.views) {
                    view.waiting |= inputs;
                }
            }
        } else if (filter_) {
            if (decision_.typing) {
                type(event);
            }
            InputFilter::Pointer pointer{.position = mouse_};
            if (std::holds_alternative<MouseMoveEvent>(event)) {
                pointer.moved = true;
            } else if (const auto* button = std::get_if<MouseButtonEvent>(&event)) {
                pointer.pressed = button->button == MouseButton::Left && button->down;
                pointer.released = button->button == MouseButton::Left && !button->down;
            } else if (const auto* focus = std::get_if<WindowFocusEvent>(&event)) {
                pointer.cancelled = !focus->focused;
            }
            decision_ = filter_->decide(pointer);
        }
        if (const auto* move = std::get_if<MouseMoveEvent>(&event); move && focused_ && !decision_.blockAll) {
            frame_.mouseDelta += move->delta;
            fixedStep_.mouseDelta += move->delta;
        }
        if (const auto* wheel = std::get_if<MouseWheelEvent>(&event);
            wheel && !decision_.blockAll && !decision_.blockPointer) {
            frame_.wheel += wheel->amount.y;
            fixedStep_.wheel += wheel->amount.y;
        }
        if (const auto* wheel = std::get_if<MouseWheelEvent>(&event)) {
            // Pressed and released at once, for each whole step.
            wheelRest_ = wheelRest_ * wheel->amount.y < 0.0f ? wheel->amount.y : wheelRest_ + wheel->amount.y;
            if (std::abs(wheelRest_) < 1.0f || heard) {
                started.clear();
            } else {
                bool& button = mouseButtons_[indexOf(wheelRest_ > 0.0f ? MouseButton::WheelUp : MouseButton::WheelDown)];
                button = true;
                update();
                button = false;
            }
            wheelRest_ = std::fmod(wheelRest_, 1.0f);
        }
        update();
        if (const auto device = deviceOf(event)) {
            for (const Source& source : started) {
                addPresses(source, *device);
            }
        }
    }
    if (paused) {
        fixedStep_.clear();
    }
}

void InputService::type(const PlatformEvent& event) {
    if (const auto* text = std::get_if<TextInputEvent>(&event)) {
        filter_->write(text->text);
        return;
    }
    if (const auto* composition = std::get_if<TextCompositionEvent>(&event)) {
        // From characters to bytes.
        const std::string& text = composition->text;
        const auto after = [&](std::size_t from, int characters) {
            for (; characters > 0 && from < text.size(); --characters) {
                do {
                    ++from;
                } while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80);
            }
            return from;
        };
        const std::size_t start = after(0, composition->start);
        filter_->compose({text, start, after(start, composition->length) - start});
        return;
    }
    const auto* key = std::get_if<KeyEvent>(&event);
    if (!key || !key->down) {
        return;
    }
    const auto held = [&](Key left, Key right) { return keys_[indexOf(left)] || keys_[indexOf(right)]; };
    // Many keyboards write letters with AltGr, which is Ctrl and Alt on Windows.
    const bool control = held(Key::LeftCtrl, Key::RightCtrl) && !held(Key::LeftAlt, Key::RightAlt);
    const bool shift = held(Key::LeftShift, Key::RightShift);
    const auto send = [&](TextKey::Kind kind) { filter_->edit({kind, control, shift}); };
    switch (key->key) {
        case Key::Left: send(TextKey::Kind::Left); return;
        case Key::Right: send(TextKey::Kind::Right); return;
        case Key::Home: send(TextKey::Kind::Home); return;
        case Key::End: send(TextKey::Kind::End); return;
        case Key::Backspace: send(TextKey::Kind::Backspace); return;
        case Key::Delete: send(TextKey::Kind::Delete); return;
        // These may still be held from before the player began to type.
        case Key::Enter:
        case Key::NumpadEnter:
        case Key::Escape:
            if (!key->repeat) {
                send(key->key == Key::Escape ? TextKey::Kind::Escape : TextKey::Kind::Enter);
            }
            return;
        default: break;
    }
    if (!control || key->key < Key::A || key->key > Key::Z) {
        return;
    }
    // The letter that is printed on the key. Without a Latin one, the letter at the same place of an English keyboard.
    const std::string label = platform_.keyLabel(key->key);
    char letter = static_cast<char>('A' + (indexOf(key->key) - indexOf(Key::A)));
    if (label.size() == 1 && ((label[0] >= 'A' && label[0] <= 'Z') || (label[0] >= 'a' && label[0] <= 'z'))) {
        letter = static_cast<char>(label[0] & ~0x20);
    }
    switch (letter) {
        case 'A': send(TextKey::Kind::SelectAll); break;
        case 'C': send(TextKey::Kind::Copy); break;
        case 'X': send(TextKey::Kind::Cut); break;
        case 'V': send(TextKey::Kind::Paste); break;
        default: break;
    }
}

void InputService::setClipboardText(const std::string& text) {
    if (const auto copied = platform_.setClipboardText(text); !copied) {
        MUTT_LOG_WARN("vizsla", "the text was not copied: {}", copied.error().text());
    }
}

void InputService::notify() {
    for (const auto& connection : std::exchange(connections_, {})) {
        std::visit([&](const auto& event) { world_.events().emit(event); }, connection);
    }
    if (listener_ && listener_->done) {
        // The handler may listen again.
        const Listener listener = std::move(*std::exchange(listener_, std::nullopt));
        const bool cancelled = listener.cancel && listener.heard == listener.cancel;
        if (!listener.lifetime.expired()) {
            listener.handler->call({listener.owner.index, listener.owner.generation},
                                   {cancelled ? collie::Var() : collie::Var(sourceName(*listener.heard))});
        }
    }
}

bool InputService::isIgnored(const PlatformEvent& event) const {
    // Some systems still send these to a window without the focus. Gamepads are followed, so that what is held on them
    // is known when the focus returns.
    return !focused_ && (std::holds_alternative<KeyEvent>(event) || std::holds_alternative<MouseButtonEvent>(event) ||
                         std::holds_alternative<MouseWheelEvent>(event));
}

void InputService::apply(const PlatformEvent& event) {
    const auto used = [&](bool active, const char* device) {
        if (active && focused_) {
            lastDevice_[0] = device;
            const auto index = deviceOf(event);
            // Nobody, which is 0, is written twice.
            lastDevice_[index.value_or(0) == 0 ? keyboardPlayer_ : seats_[*index - 1].player] = device;
        }
    };
    const auto playerOfSeat = [&](std::size_t seat) {
        const std::size_t player = seats_[seat].player;
        return player != 0 ? Player(static_cast<std::int64_t>(player)) : Player();
    };
    std::visit(Overloaded{
                   [&](const KeyEvent& e) {
                       keys_[indexOf(e.key)] = e.down;
                       used(e.down, "keyboard");
                   },
                   [&](const MouseMoveEvent& e) {
                       mouse_ = e.position;
                       used(e.delta != Vec2{}, "mouse");
                   },
                   [&](const MouseButtonEvent& e) {
                       mouseButtons_[indexOf(e.button)] = e.down;
                       used(e.down, "mouse");
                   },
                   [&](const MouseWheelEvent&) { used(true, "mouse"); },
                   [&](const GamepadButtonEvent& e) {
                       gamepad(e.gamepad).buttons[indexOf(e.button)] = e.down;
                       used(e.down, "gamepad");
                   },
                   [&](const GamepadAxisEvent& e) {
                       gamepad(e.gamepad).axes[indexOf(e.axis)] = e.value;
                       used(std::abs(e.value) > deadZone_, "gamepad");
                   },
                   [&](const GamepadConnectedEvent& e) {
                       const std::size_t seat = gamepad(e.gamepad, e.name).seat;
                       seats_[seat].name = e.name;
                       connections_.emplace_back(GamepadConnected{e.name, nameOf(seat + 1), playerOfSeat(seat)});
                   },
                   [&](const GamepadDisconnectedEvent& e) {
                       const std::size_t seat = gamepad(e.gamepad).seat;
                       seats_[seat].connected = false;
                       connections_.emplace_back(
                           GamepadDisconnected{seats_[seat].name, nameOf(seat + 1), playerOfSeat(seat)});
                       gamepads_.erase(e.gamepad);
                   },
                   [&](const WindowFocusEvent& e) {
                       focused_ = e.focused;
                       // Their releases may go to another window.
                       keys_.fill(false);
                       mouseButtons_.fill(false);
                   },
                   [](const auto&) {},
               },
               event);
}

std::vector<Source> InputService::startedBy(const PlatformEvent& event, ActionType type) const {
    const auto stateOf = [&](GamepadId id) {
        const auto it = gamepads_.find(id);
        return it != gamepads_.end() ? it->second : Gamepad{};
    };
    std::vector<Source> result;
    std::visit(Overloaded{
                   [&](const KeyEvent& e) {
                       if (e.down && !keys_[indexOf(e.key)]) {
                           result.emplace_back(e.key);
                       }
                   },
                   [&](const MouseButtonEvent& e) {
                       if (e.down && !mouseButtons_[indexOf(e.button)]) {
                           result.emplace_back(e.button);
                       }
                   },
                   [&](const MouseWheelEvent& e) {
                       if (e.amount.y != 0.0f) {
                           result.emplace_back(e.amount.y > 0.0f ? MouseButton::WheelUp : MouseButton::WheelDown);
                       }
                   },
                   [&](const GamepadButtonEvent& e) {
                       if (e.down && !stateOf(e.gamepad).buttons[indexOf(e.button)]) {
                           result.emplace_back(e.button);
                       }
                   },
                   [&](const GamepadAxisEvent& e) {
                       Gamepad state = stateOf(e.gamepad);
                       const float before = state.axes[indexOf(e.axis)];
                       if (e.axis == GamepadAxis::LeftTrigger || e.axis == GamepadAxis::RightTrigger) {
                           if (e.value > pressThreshold && before <= pressThreshold) {
                               result.emplace_back(e.axis);
                           }
                           return;
                       }
                       const bool left = e.axis == GamepadAxis::LeftStickX || e.axis == GamepadAxis::LeftStickY;
                       const Stick side = left ? Stick::Left : Stick::Right;
                       const InputSet all = InputSet().set();
                       const Vec2 from = stick(state, side, all);
                       state.axes[indexOf(e.axis)] = e.value;
                       const Vec2 to = stick(state, side, all);
                       using Side = StickDirection::Side;
                       const auto check = [&](GamepadAxis axis, float old, float now, Side negative, Side positive) {
                           const float sign = now < 0.0f ? -1.0f : 1.0f;
                           if (now * sign <= pressThreshold || old * sign > pressThreshold) {
                               return;
                           }
                           switch (type) {
                               case ActionType::Vector: result.emplace_back(side); break;
                               case ActionType::Axis: result.emplace_back(axis); break;
                               case ActionType::Button:
                                   result.emplace_back(StickDirection{side, now < 0.0f ? negative : positive});
                                   break;
                           }
                       };
                       // One axis also changes how far the other one is outside the dead zone.
                       check(left ? GamepadAxis::LeftStickX : GamepadAxis::RightStickX, from.x, to.x, Side::Left,
                             Side::Right);
                       check(left ? GamepadAxis::LeftStickY : GamepadAxis::RightStickY, from.y, to.y, Side::Down,
                             Side::Up);
                   },
                   [](const auto&) {},
               },
               event);
    if (type == ActionType::Vector) {
        std::erase_if(result, [](const Source& source) { return !std::holds_alternative<Stick>(source); });
    }
    return result;
}

bool InputService::hear(const PlatformEvent& event) {
    if (!listener_ || listener_->done || !focused_) {
        return false;
    }
    auto sources = startedBy(event, ActionType::Button);
    if (listener_->cancel && std::ranges::find(sources, *listener_->cancel) != sources.end()) {
        sources = {*listener_->cancel};
    } else {
        sources = startedBy(event, listener_->type);
        if (sources.empty() || (!listener_->device.empty() && listener_->device != kindOf(sources.front()))) {
            return false;
        }
    }
    listener_->heard = sources.front();
    listener_->done = true;
    return true;
}

InputSet InputService::heldOnKeyboard() const {
    InputSet result;
    for (std::size_t i = 1; i < keys_.size(); ++i) {
        if (keys_[i]) {
            result |= inputsOf(static_cast<Key>(i));
        }
    }
    for (std::size_t i = 0; i < mouseButtons_.size(); ++i) {
        if (mouseButtons_[i]) {
            result |= inputsOf(static_cast<MouseButton>(i));
        }
    }
    return result;
}

InputSet InputService::heldOn(const Gamepad& gamepad) const {
    InputSet result;
    for (std::size_t i = 0; i < gamepad.buttons.size(); ++i) {
        if (gamepad.buttons[i]) {
            result |= inputsOf(static_cast<GamepadButton>(i));
        }
    }
    for (const GamepadAxis trigger : {GamepadAxis::LeftTrigger, GamepadAxis::RightTrigger}) {
        if (gamepad.axes[indexOf(trigger)] > deadZone_) {
            result |= inputsOf(trigger);
        }
    }
    for (const Stick side : {Stick::Left, Stick::Right}) {
        if (stick(gamepad, side, InputSet().set()) != Vec2{}) {
            result |= inputsOf(side);
        }
    }
    return result;
}

InputSet InputService::held(std::size_t view) const {
    InputSet result = hasKeyboardIn(view) ? heldOnKeyboard() : InputSet();
    for (const auto& entry : gamepads_) {
        if (belongsTo(entry.second, view)) {
            result |= heldOn(entry.second);
        }
    }
    return result;
}

void InputService::update() {
    for (std::size_t view = 0; view < viewCount; ++view) {
        // One more time after the last device is gone, so that what was held is released.
        if (const bool has = hasDevices(view); has || hadDevices_[view]) {
            hadDevices_[view] = has;
            updateView(view);
        }
    }
}

void InputService::updateView(std::size_t view) {
    const InputSet all = InputSet().set();
    const InputSet nowHeld = held(view);
    InputSet blocked;
    const std::vector<std::size_t>& active = order();
    // The menu of one player takes nothing from the others.
    const auto takesPart = [&](std::size_t context) {
        return context != 1 || view == 0 || !decision_.uiPlayer || static_cast<std::size_t>(*decision_.uiPlayer) == view;
    };
    for (std::size_t i = 0; i < states_.size(); ++i) {
        const bool isActive = std::ranges::find(active, i) != active.end();
        if (view == 0) {
            states_[i].active = isActive;
        }
        if (!isActive || !takesPart(i)) {
            states_[i].views[view].received.reset();
        }
    }
    for (const std::size_t index : active) {
        if (!takesPart(index)) {
            continue;
        }
        ContextState::View& state = states_[index].views[view];
        InputSet received = focused_ ? ~blocked : InputSet();
        if (index != 1) {
            if (decision_.blockAll) {
                received.reset();
            } else if (decision_.blockPointer) {
                received &= ~allMouseButtons();
            }
        }
        if (decision_.typing) {
            received &= ~allKeys();
        }
        state.waiting |= received & ~state.received & nowHeld;
        state.waiting &= nowHeld;
        state.received = received;
        const InputContext& context = contexts_[index];
        if (context.blocks == Blocks::All) {
            blocked = all;
        } else if (context.blocks == Blocks::Bound && index != 0) {
            for (const Action& action : context.actions) {
                for (const Binding& binding : action.bindings) {
                    blocked |= inputsOf(binding.positive);
                    if (binding.negative) {
                        blocked |= inputsOf(*binding.negative);
                    }
                }
            }
        }
    }
    for (std::size_t i = 0; i < contexts_.size(); ++i) {
        updateActions(i, view);
    }
}

void InputService::updateActions(std::size_t context, std::size_t view) {
    const InputSet usable = states_[context].views[view].received & ~states_[context].views[view].waiting;
    const std::size_t first = view * (values_.size() / viewCount) + states_[context].firstAction;
    for (std::size_t a = 0; a < contexts_[context].actions.size(); ++a) {
        const Action& action = contexts_[context].actions[a];
        const std::size_t i = first + a;
        Vec2 value;
        for (const Binding& binding : action.bindings) {
            if (action.type == ActionType::Vector) {
                for (const auto& entry : gamepads_) {
                    if (!belongsTo(entry.second, view)) {
                        continue;
                    }
                    const Vec2 candidate = stick(entry.second, std::get<Stick>(binding.positive), usable);
                    value = lengthSquared(candidate) > lengthSquared(value) ? candidate : value;
                }
            } else {
                const float amount = valueOf(binding.positive, usable, view) -
                                     (binding.negative ? valueOf(*binding.negative, usable, view) : 0.0f);
                value.x = action.type == ActionType::Button ? std::max(value.x, amount > pressThreshold ? 1.0f : 0.0f)
                                                            : furthest(value.x, std::clamp(amount, -1.0f, 1.0f));
            }
        }
        if (action.type == ActionType::Button && value.x != values_[i].x) {
            (value.x > 0.0f ? frame_.pressed : frame_.released)[i] = true;
            (value.x > 0.0f ? fixedStep_.pressed : fixedStep_.released)[i] = true;
        }
        values_[i] = value;
    }
}

float InputService::valueOf(const Source& source, const InputSet& usable, std::size_t view) const {
    if ((inputsOf(source) & usable).none()) {
        return 0.0f;
    }
    const auto fromGamepads = [&](auto&& read) {
        float value = 0.0f;
        for (const auto& entry : gamepads_) {
            if (belongsTo(entry.second, view)) {
                value = furthest(value, read(entry.second));
            }
        }
        return value;
    };
    return std::visit(
        Overloaded{
            [&](Key key) { return hasKeyboardIn(view) && keys_[indexOf(key)] ? 1.0f : 0.0f; },
            [&](MouseButton button) { return hasKeyboardIn(view) && mouseButtons_[indexOf(button)] ? 1.0f : 0.0f; },
            [&](GamepadButton button) {
                return fromGamepads([&](const Gamepad& pad) { return pad.buttons[indexOf(button)] ? 1.0f : 0.0f; });
            },
            [&](GamepadAxis axis) {
                return fromGamepads([&](const Gamepad& pad) {
                    switch (axis) {
                        case GamepadAxis::LeftStickX: return stick(pad, Stick::Left, usable).x;
                        case GamepadAxis::LeftStickY: return stick(pad, Stick::Left, usable).y;
                        case GamepadAxis::RightStickX: return stick(pad, Stick::Right, usable).x;
                        case GamepadAxis::RightStickY: return stick(pad, Stick::Right, usable).y;
                        default: return pad.axes[indexOf(axis)];
                    }
                });
            },
            [&](StickDirection direction) {
                return fromGamepads([&](const Gamepad& pad) {
                    const Vec2 value = stick(pad, direction.stick, usable);
                    switch (direction.side) {
                        case StickDirection::Side::Up: return std::max(value.y, 0.0f);
                        case StickDirection::Side::Down: return std::max(-value.y, 0.0f);
                        case StickDirection::Side::Left: return std::max(-value.x, 0.0f);
                        case StickDirection::Side::Right: return std::max(value.x, 0.0f);
                    }
                    return 0.0f;
                });
            },
            [](Stick) { return 0.0f; },
        },
        source);
}

Vec2 InputService::stick(const Gamepad& gamepad, Stick stick, const InputSet& usable) const {
    const bool left = stick == Stick::Left;
    const GamepadAxis x = left ? GamepadAxis::LeftStickX : GamepadAxis::RightStickX;
    const GamepadAxis y = left ? GamepadAxis::LeftStickY : GamepadAxis::RightStickY;
    const Vec2 raw{gamepad.axes[indexOf(x)], gamepad.axes[indexOf(y)]};
    const float length = basenji::length(raw);
    if (length <= deadZone_) {
        return {};
    }
    // Starts from zero at the edge of the dead zone. The corners of some sticks are further out than 1.
    const Vec2 value = raw * (std::min((length - deadZone_) / (1.0f - deadZone_), 1.0f) / length);
    return {(inputsOf(x) & usable).any() ? value.x : 0.0f, (inputsOf(y) & usable).any() ? value.y : 0.0f};
}

}  // namespace mutt::vizsla
