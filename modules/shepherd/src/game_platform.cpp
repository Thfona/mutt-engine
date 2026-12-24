#include "mutt/shepherd/game_platform.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace mutt::shepherd {

using namespace newfoundland;

std::vector<GameSize> gameSizes(PixelSize projectWindow) {
    using Kind = GameSize::Kind;
    return {{"Panel", Kind::Panel, {}},
            {std::format("Project window ({} x {})", projectWindow.width, projectWindow.height), Kind::Resolution,
             projectWindow},
            {"1280 x 720", Kind::Resolution, {1280, 720}},
            {"1920 x 1080", Kind::Resolution, {1920, 1080}},
            {"2560 x 1440", Kind::Resolution, {2560, 1440}},
            {"16:9", Kind::Shape, {16, 9}},
            {"16:10", Kind::Shape, {16, 10}},
            {"21:9", Kind::Shape, {21, 9}},
            {"4:3", Kind::Shape, {4, 3}},
            {"1:1", Kind::Shape, {1, 1}}};
}

GameArea fitGame(const GameSize& choice, PixelSize panel) {
    const auto width = static_cast<float>(std::max(panel.width, 1));
    const auto height = static_cast<float>(std::max(panel.height, 1));
    if (choice.kind == GameSize::Kind::Panel || choice.size.width <= 0 || choice.size.height <= 0) {
        return {{0, 0, width, height}, {static_cast<int>(width), static_cast<int>(height)}};
    }
    const auto wanted = Vec2{static_cast<float>(choice.size.width), static_cast<float>(choice.size.height)};
    const float scale = std::min(width / wanted.x, height / wanted.y);
    // Whole pixels, so that nothing is blurred without need.
    const PixelSize shown{std::max(1, static_cast<int>(std::lround(wanted.x * scale))),
                          std::max(1, static_cast<int>(std::lround(wanted.y * scale)))};
    const Rect area{std::floor((width - static_cast<float>(shown.width)) / 2),
                    std::floor((height - static_cast<float>(shown.height)) / 2), static_cast<float>(shown.width),
                    static_cast<float>(shown.height)};
    return {area, choice.kind == GameSize::Kind::Resolution ? choice.size : shown};
}

namespace {

// The editor uses these while a game runs.
bool belongsToEditor(Key key) { return key == Key::F5 || key == Key::F6 || key == Key::F7; }

}  // namespace

void GamePlatform::Devices::apply(const PlatformEvent& event) {
    const auto change = [](auto& set, auto item, bool down) {
        if (down) {
            set.insert(item);
        } else {
            set.erase(item);
        }
    };
    if (const auto* key = std::get_if<KeyEvent>(&event)) {
        change(keys, key->key, key->down);
    } else if (const auto* button = std::get_if<MouseButtonEvent>(&event)) {
        change(mouseButtons, button->button, button->down);
    } else if (const auto* move = std::get_if<MouseMoveEvent>(&event)) {
        pointer = move->position;
    } else if (const auto* press = std::get_if<GamepadButtonEvent>(&event)) {
        change(gamepads[press->gamepad].buttons, press->button, press->down);
    } else if (const auto* axis = std::get_if<GamepadAxisEvent>(&event)) {
        gamepads[axis->gamepad].axes[axis->axis] = axis->value;
    } else if (const auto* found = std::get_if<GamepadConnectedEvent>(&event)) {
        gamepads[found->gamepad].name = found->name;
    } else if (const auto* focus = std::get_if<WindowFocusEvent>(&event)) {
        windowFocused = focus->focused;
    } else if (const auto* gone = std::get_if<GamepadDisconnectedEvent>(&event)) {
        gamepads.erase(gone->gamepad);
    }
}

GamePlatform::Devices GamePlatform::Devices::released() const {
    Devices result;
    result.pointer = pointer;
    result.windowFocused = windowFocused;
    for (const auto& [id, gamepad] : gamepads) {
        result.gamepads[id].name = gamepad.name;
    }
    return result;
}

Vec2 GamePlatform::toGame(Vec2 window) const {
    const Rect& shown = area_.shown;
    if (shown.width <= 0 || shown.height <= 0) {
        return {};
    }
    return {(window.x - shown.x) * static_cast<float>(area_.size.width) / shown.width,
            (window.y - shown.y) * static_cast<float>(area_.size.height) / shown.height};
}

void GamePlatform::route(const Focus& focus) {
    focused_ = focus.focused;
    const bool deliver = focus.focused && focus.running;
    if (!deliver) {
        queued_.clear();
    }
    for (const PlatformEvent& event : platform_.events()) {
        PlatformEvent forGame = event;
        if (const auto* key = std::get_if<KeyEvent>(&event)) {
            if (belongsToEditor(key->key)) {
                continue;
            }
        } else if (const auto* button = std::get_if<MouseButtonEvent>(&event)) {
            if (button->down && !focus.hovered) {
                continue;
            }
        } else if (const auto* move = std::get_if<MouseMoveEvent>(&event)) {
            const Vec2 position = toGame(move->position);
            forGame = MouseMoveEvent{position, position - toGame(move->position - move->delta)};
        } else if (!std::holds_alternative<MouseWheelEvent>(event) &&
                   !std::holds_alternative<TextInputEvent>(event) &&
                   !std::holds_alternative<TextCompositionEvent>(event) &&
                   !std::holds_alternative<GamepadButtonEvent>(event) &&
                   !std::holds_alternative<GamepadAxisEvent>(event) &&
                   !std::holds_alternative<GamepadConnectedEvent>(event) &&
                   !std::holds_alternative<GamepadDisconnectedEvent>(event) &&
                   !std::holds_alternative<WindowFocusEvent>(event)) {
            continue;  // about the window or the editor
        }
        real_.apply(forGame);
        if (deliver && (focus.hovered || !std::holds_alternative<MouseWheelEvent>(event))) {
            queued_.push_back(std::move(forGame));
        }
    }
}

std::span<const PlatformEvent> GamePlatform::pumpEvents() {
    current_ = std::exchange(queued_, {});
    for (const PlatformEvent& event : current_) {
        known_.apply(event);
    }
    // What changed while the game did not listen.
    Devices wanted = focused_ ? real_ : real_.released();
    if (!focused_) {
        wanted.pointer = known_.pointer;
    }
    if (wanted.windowFocused != known_.windowFocused) {
        current_.emplace_back(WindowFocusEvent{wanted.windowFocused});
    }
    if (wanted.pointer != known_.pointer) {
        current_.emplace_back(MouseMoveEvent{wanted.pointer, {}});
    }
    const auto compare = [&](const auto& before, const auto& after, auto makeEvent) {
        for (const auto item : before) {
            if (!after.contains(item)) {
                current_.emplace_back(makeEvent(item, false));
            }
        }
        for (const auto item : after) {
            if (!before.contains(item)) {
                current_.emplace_back(makeEvent(item, true));
            }
        }
    };
    compare(known_.keys, wanted.keys, [](Key key, bool down) { return KeyEvent{key, down}; });
    compare(known_.mouseButtons, wanted.mouseButtons,
            [](MouseButton button, bool down) { return MouseButtonEvent{button, down}; });
    for (const auto& [id, gamepad] : known_.gamepads) {
        if (!wanted.gamepads.contains(id)) {
            current_.emplace_back(GamepadDisconnectedEvent{id});
        }
    }
    for (const auto& entry : wanted.gamepads) {
        const GamepadId id = entry.first;
        const Gamepad& gamepad = entry.second;
        const auto it = known_.gamepads.find(id);
        if (it == known_.gamepads.end()) {
            current_.emplace_back(GamepadConnectedEvent{id, gamepad.name});
        }
        const Gamepad before = it != known_.gamepads.end() ? it->second : Gamepad{};
        compare(before.buttons, gamepad.buttons,
                [id](GamepadButton button, bool down) { return GamepadButtonEvent{id, button, down}; });
        for (const auto& entryBefore : before.axes) {
            if (entryBefore.second != 0.0f && !gamepad.axes.contains(entryBefore.first)) {
                current_.emplace_back(GamepadAxisEvent{id, entryBefore.first, 0.0f});
            }
        }
        for (const auto& [axis, value] : gamepad.axes) {
            const auto old = before.axes.find(axis);
            if (old == before.axes.end() || old->second != value) {
                current_.emplace_back(GamepadAxisEvent{id, axis, value});
            }
        }
    }
    known_ = wanted;
    return current_;
}

void GamePlatform::showTextInput(const Rect& line, float caret) {
    if (!focused_ || area_.size.width <= 0) {
        // The keys belong to the editor now.
        hideTextInput();
        return;
    }
    typing_ = true;
    const float scale = area_.shown.width / static_cast<float>(area_.size.width);
    platform_.showTextInput({area_.shown.x + line.x * scale, area_.shown.y + line.y * scale, line.width * scale,
                             line.height * scale},
                            caret * scale);
}

void GamePlatform::hideTextInput() {
    if (std::exchange(typing_, false)) {
        platform_.hideTextInput();
    }
}

Result<WindowId> GamePlatform::createWindow(const WindowDesc&) {
    return Error(ErrorCode::Unavailable, "a game in the editor has no window of its own");
}

Result<void> GamePlatform::setFullscreen(WindowId, bool) {
    return Error(ErrorCode::Unavailable, "a game cannot fill the screen while it runs in the editor");
}

Result<void> GamePlatform::openExternally(const std::string&) {
    return Error(ErrorCode::Unavailable, "a game cannot open other programs");
}

Result<void> GamePlatform::runCommand(const std::vector<std::string>&) {
    return Error(ErrorCode::Unavailable, "a game cannot start other programs");
}

}  // namespace mutt::shepherd
