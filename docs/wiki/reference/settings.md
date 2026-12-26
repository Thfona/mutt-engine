# Project settings

The file `project.mutt` contains the settings of a project. **Edit > Project settings...** in the editor changes them, so you rarely need to open the file. This page lists what is in it.

```text
{
  "format": "mutt.project",
  "version": 1,
  "name": "Good Boy",
  "identifier": "com.example.goodboy",
  "saveVersion": 1,
  "startScene": "res://scenes/menu.scene",
  "sections": {
    "window": { "width": 1280, "height": 720 },
    "physics": { "gravity": [0, -20] }
  }
}
```

A setting that is missing has its default. A key that the engine does not know is reported in the log.

## The project

| Key | Meaning |
|---|---|
| `name` | The name of the game |
| `identifier` | Names the folder for saves, such as `com.example.goodboy`. Letters, digits, dots, `-`, and `_`. Do not change it after the release, or players lose their saves |
| `saveVersion` | A whole number, 1 by default. Raise it when the content of your [saves](../manual/saving.md) changes |
| `startScene` | The first scene |
| `modules` | The [C++ modules](../manual/cpp.md) that the project needs, such as `["my_module"]` |

## `window`

| Key | Default | Meaning |
|---|---|---|
| `title` | The name of the project | Title of the window |
| `width`, `height` | `1280`, `720` | Size at the start. The system enlarges it on displays with a high density |
| `resizable` | `true` | The player can change the size |
| `fullscreen` | `false` | Start in full screen, without a border |
| `vsync` | `true` | Wait for the display, which avoids tearing |
| `maxFps` | `0` | The most frames per second, up to 1000. 0 is no limit |
| `cursor` | `"visible"` | `"visible"`, `"hidden"`, or `"autoHide"`, which hides the cursor while the mouse is not used |

Scripts can [change the last four](../manual/input.md#the-full-screen) while the game runs.

## `time`

| Key | Default | Meaning |
|---|---|---|
| `fixedRate` | `60` | Fixed steps per second, for physics and `OnFixedUpdate` |
| `maxFixedSteps` | `8` | The most steps in one frame. If a computer needs more, the game slows down |
| `pauseWhenUnfocused` | `false` | Pause the game while another window is in use |

## `rendering`

| Key | Default | Meaning |
|---|---|---|
| `pixelsPerUnit` | `32` | Pixels of an image that cover one world unit |
| `layers` | `["default"]` | Drawing layers, from back to front. An entry is a name, or an object as below |
| `defaultFont` | The built-in font | For text without a font of its own |
| `fallbackFonts` | None | Fonts to try, in this order, for characters that other fonts lack |
| `resolution` | None | The size that the game is designed for. Without it, a wider window shows more of the world |
| `aliases` | None | Old names of layers, such as `{ "back": "background" }`. The editor adds one when you rename a layer, so that scenes still find it |

A layer with options is written as `{ "name": "world", "sort": "vertical", "lit": false }`:

- `"sort": "vertical"` draws what is lower on the screen on top, for [games seen from above](../manual/sprites.md#a-view-from-above).
- `"lit": false` keeps the layer bright when a scene has [lights](../manual/particles.md#light).

The resolution is written as `{ "size": [1280, 720], "mode": "expand", "barColor": "#000000FF" }`:

| Mode | In a window of another shape |
|---|---|
| `expand` | The whole size stays visible, and more of the world is shown at the sides or the top |
| `letterbox` | Exactly this shape is shown, with bars |
| `integer` | Like `letterbox`, but the picture is drawn at this size and enlarged by whole numbers. For pixel art |

## `physics`

| Key | Default | Meaning |
|---|---|---|
| `gravity` | `[0, -10]` | World units per second squared. Games seen from above use `[0, 0]` |
| `layers` | `["default"]` | Up to 32 collision layers |
| `ignore` | None | Pairs of layers that do not touch, such as `[["pickup", "default"]]` |
| `aliases` | None | Old names of layers, as in `rendering` |

## `input`

`actions` has an entry for each action:

```text
"input": {
  "deadZone": 0.15,
  "actions": {
    "jump": { "type": "button", "bindings": ["key:Space", "pad:South"] },
    "move": { "type": "axis", "bindings": [{ "negative": "key:A", "positive": "key:D" }, "pad:LeftStickX"] },
    "aim":  { "type": "vector", "bindings": ["pad:RightStick"] }
  },
  "contexts": {
    "vehicle": { "blocks": "bound", "actions": { "brake": { "type": "button", "bindings": ["key:Space"] } } }
  }
}
```

These are the names of inputs. Scripts use the same ones, for example in [`Input.rebind`](../manual/input.md#changing-keys).

| Begins with | Names |
|---|---|
| `key:` | `A` to `Z`, `0` to `9`, `F1` to `F12`, `Space`, `Enter`, `Escape`, `Tab`, `Backspace`, `Delete`, `Left`, `Right`, `Up`, `Down`, `Home`, `End`, `LeftShift`, `RightShift`, `LeftCtrl`, `RightCtrl`, `LeftAlt`, `RightAlt`, `Insert`, `PageUp`, `PageDown`, `CapsLock`, `NumLock`, `ScrollLock`, `PrintScreen`, `Pause`, `Menu`, and others by their name on a US keyboard, such as `Comma` |
| `key:`, number pad | `Numpad0` to `Numpad9`, `NumpadEnter`, `NumpadPlus`, `NumpadMinus`, `NumpadMultiply`, `NumpadDivide`, `NumpadPeriod`, `NumpadComma`, `NumpadEquals` |
| `mouse:` | `Left`, `Middle`, `Right`, and `Back` and `Forward` on the side of many mice. `WheelUp` and `WheelDown` press once for each step of the wheel |
| `pad:`, buttons | `South`, `East`, `West`, `North`, `Start`, `Back`, `LeftShoulder`, `RightShoulder`, `LeftStickPress`, `RightStickPress`, `DPadUp`, `DPadDown`, `DPadLeft`, `DPadRight` |
| `pad:`, directions of a stick | `LeftStickUp`, `LeftStickDown`, `LeftStickLeft`, `LeftStickRight`, and the same for `RightStick` |
| `pad:`, analog | `LeftTrigger`, `RightTrigger`, `LeftStickX`, `LeftStickY`, `RightStickX`, `RightStickY`, and the vectors `LeftStick` and `RightStick` |

- Keys mean the place on the keyboard, so WASD is the same block of keys everywhere. `pad:South` is A on an Xbox controller, and Cross on one for PlayStation.
- `deadZone` is how far a stick has to move before it counts.
- `blocks` of a [context](../manual/input.md#contexts) decides what the actions below it still receive: `nothing` blocks nothing, `bound` blocks the inputs that the context uses, and `all` blocks everything.

## `audio`

| Key | Default | Meaning |
|---|---|---|
| `voices` | `64` | Sounds that can play at the same time, up to 256 |
| `muteWhenUnfocused` | `false` | Silence while another window is in use |
| `groups` | `music`, `effects`, and `ui` | Each has a `volume`, and `playsWhilePaused`. By default, music has a volume of 0.8, and music and `ui` go on in a pause |

## `localization`

```text
"localization": {
  "default": "en",
  "languages": { "en": { "path": "res://text/en.strings" }, "de": { "path": "res://text/de.strings" } }
}
```

[Languages](../manual/languages.md) explains it.

## `export`

| Key | Default | Meaning |
|---|---|---|
| `version` | `"0.1.0"` | Version of the game, shown in the properties of its file |
| `icon` | The one of Mutt | A square PNG with at least 512 pixels |
| `copyright` | None | Shown in the properties of the file |
| `include` | `"used"` | `"used"` for assets that something refers to, or `"all"` |
| `alwaysInclude` | None | More files and folders, such as `["res://levels/"]` |
| `archive` | `true` | All assets in one file. Otherwise, they are single files |

[Exporting](../manual/exporting.md) explains when you need `alwaysInclude`.
