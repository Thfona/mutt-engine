# Papillon: In-Game UI

| | |
|---|---|
| Target | `mutt_papillon` |
| First needed | M2 |
| Depends on | Basenji, Beagle, Collie, Labrador, Corgi, Vizsla, Dalmatian |

Papillon provides menus and in-game displays for players. The editor's own interface uses Dear ImGui and is unrelated.

## 1. Structure

UI elements are components on ordinary GameObjects under an object with a `Canvas`. Scenes, prefabs, the Inspector, and Lua therefore work with them unchanged.

```text
PauseMenu        Canvas (modal), runWhilePaused
└─ Panel         UIRect, UIImage
   └─ Buttons    UIRect, UIStack
      ├─ Resume  UIRect, UIImage, UIButton
      │  └─ Label   UIRect, UIText
      └─ Quit    UIRect, UIImage, UIButton
         └─ Label   UIRect, UIText
```

Every element needs a `UIRect`, which is added automatically through [component requirements](corgi.md#71-m1-component-requirements). Elements inside an object without one are not shown, and a warning names that object.

The object of the canvas is an element as well. It covers the whole canvas, so a `UIImage` on it can darken the world. A canvas inside another one is independent of it.

## 2. Canvas

| Property | Default | Meaning |
|---|---|---|
| `referenceSize` | `[1280, 720]` | Size the layout is designed for, in UI units |
| `order` | `0` | Higher canvases are drawn on top and receive input first |
| `modal` | `false` | While active, blocks all input to gameplay and to canvases below. During a pause, only if it is marked `runWhilePaused` (§5.4) |
| `firstFocus` | None | Element that receives focus when the canvas becomes active |

The canvas is scaled so that the whole reference size fits the game area, and is extended along the longer side:

```text
scale       = min(areaWidth / referenceWidth, areaHeight / referenceHeight)
canvas size = area size / scale
```

| Window | Scale | Canvas size |
|---|---|---|
| 1280 × 720 | 1 | 1280 × 720 |
| 2560 × 1440 | 2 | 1280 × 720 |
| 3440 × 1440 | 2 | 1720 × 720 |

Elements anchored to edges move outwards on wide screens, and nothing overlaps that did not overlap before. The game area is the part inside any bars, as set by the [resolution mode](dalmatian.md#75-m2-game-resolution).

A canvas always covers the screen, is drawn after the world, and ignores the camera (DEC-052). Labels and health bars in the world use `TextRenderer` and `SpriteRenderer`.

## 3. Layout

### 3.1 UIRect

| Property | Default | Meaning |
|---|---|---|
| `horizontal` | `center` | `left`, `center`, `right`, or `stretch` |
| `vertical` | `center` | `top`, `center`, `bottom`, or `stretch` |
| `offset` | `[0, 0]` | Distance from the anchored edge |
| `size` | `[100, 100]` | Ignored in a direction that stretches |
| `margins` | `[0, 0, 0, 0]` | Left, top, right, and bottom gaps when stretching |
| `blocksPointer` | `false` | Stops clicks from reaching anything behind, even without a button |

**Offsets point inwards (DEC-051).** An element anchored to the top right with offset `[20, 10]` is 20 units from the right edge and 10 from the top. Designers never need negative numbers to stay on screen. For centred elements, positive offsets move right and up, like the world. Offsets are ignored in a direction that stretches.

Papillon sets the object's position from this layout, so changing `transform.position` has no effect. `rotation` and `scale` still work, around the element's centre, and suit animation. They do not affect other elements.

### 3.2 UIStack

Arranges its direct children in a row or column. Children keep their `size`, and their `offset` and their anchor in the stack's direction are ignored. Across it, `align` applies to all of them, except that a child with `stretch` there fills the stack within its own margins.

| Property | Default | Meaning |
|---|---|---|
| `direction` | `column` | `row` or `column` |
| `spacing` | `0` | Gap between children |
| `padding` | `[0, 0, 0, 0]` | Left, top, right, bottom |
| `align` | `center` | `start`, `center`, `end`, or `stretch`, across the stack's direction |
| `distribute` | `start` | `start`, `center`, `end`, or `space`, along the stack's direction |
| `fit` | `false` | Resize the stack to its contents, except in a direction in which it stretches itself |

Inactive children take no space. Layout is recalculated only for canvases where something changed.

## 4. Elements

### 4.1 UIImage

| Property | Default | Meaning |
|---|---|---|
| `sprite` | None | Without one, a plain rectangle is drawn |
| `tint` | `#FFFFFFFF` | |
| `border` | `[0, 0, 0, 0]` | Left, top, right, and bottom edges in pixels of the image that do not stretch, for panels and buttons. One pixel covers one UI unit there |
| `keepAspect` | `false` | Fit inside the rectangle without distortion |
| `fill` | `1` | 0 to 1. Draws only part of the image, for health bars |
| `fillDirection` | `right` | `right`, `left`, `up`, or `down` |

### 4.2 UIText

| Property | Default | Meaning |
|---|---|---|
| `text` | `""` | UTF-8. `\n` starts a new line |
| `font` | The project's default | |
| `size` | `24` | Line height in UI units |
| `color` | `#FFFFFFFF` | |
| `align` | `center` | `left`, `center`, or `right` |
| `verticalAlign` | `middle` | `top`, `middle`, or `bottom` |
| `wrap` | `true` | Break lines at the element's width |
| `overflow` | `show` | `show`, or `shrink`, which reduces the size until the text fits |

Fonts and fallback are described in [dalmatian.md §7.3](dalmatian.md#73-m2-text).

### 4.3 UIButton

A button changes the `UIImage` on the same object.

| Property | Default |
|---|---|
| `interactable` | `true` |
| `hoverTint`, `pressedTint`, `disabledTint`, `focusTint` | Slightly lighter, darker, faded, and lighter |
| `hoverSprite`, `pressedSprite`, `disabledSprite`, `focusSprite` | None: the normal sprite is kept |
| `up`, `down`, `left`, `right` | None. The object that a gamepad goes to next in this direction |

A tint is laid over the visible part of the image, as strongly as its opacity. Multiplying, as `UIImage.tint` does, could not make a white image change. A button that is already white cannot get lighter, so it needs another `hoverTint` and `focusTint`.

A click counts when the button is pressed and released over the same element. With a keyboard or gamepad, it counts as soon as `uiAccept` is pressed. The object then receives `Clicked { button }`.

```lua
function PauseMenu:OnCreate()
    self.resume.gameObject:subscribe(self, "Clicked", self.onResume)
end

function PauseMenu:onResume()
    Time.setPaused(false)
    self.gameObject.active = false
end
```

`Hovered` and `Focused` events are also sent, for sounds. Moving the pointer onto a button gives it the focus, so it sends both. A menu that plays a sound for every player only needs `Focused`.

Events are sent in step 1 of the frame, once the input of the frame is complete. What a handler causes in turn, such as `Focused` after `UI.focus`, is sent in the next frame.

## 5. Input

### 5.1 Pointer

In step 1, Papillon runs between two parts of Vizsla: after devices are read, and before actions are updated. It finds the topmost interactive element under the pointer, using the layout that was last drawn, and tells Vizsla which inputs to keep from gameplay. Canvases are checked from the highest `order` down, and elements from front to back.

- Buttons are interactive. Images and text are not, so what is behind them can be clicked, unless `blocksPointer` is set on their `UIRect`. A disabled button also blocks the pointer.
- Only the topmost element receives the click.
- While the pointer is over an interactive element, mouse buttons and the wheel do not reach gameplay.
- Moving the pointer moves the focus, so only one element is ever highlighted.
- In a menu, the focus stays when the pointer leaves. If nothing was in focus before the pointer came to a canvas that is not modal, it ends instead. Otherwise, brushing over a button of a display would take the arrow keys away from the game.

### 5.2 Gamepad and keyboard

A built-in [input context](vizsla.md#43-m2-contexts) named `ui` has these actions, which a project can change like any others:

| Action | Default bindings |
|---|---|
| `uiUp`, `uiDown`, `uiLeft`, `uiRight` | Arrow keys, D-pad, left stick |
| `uiAccept` | `key:Enter`, `key:Space`, `pad:South` |
| `uiCancel` | `key:Escape`, `pad:East` |

- The context is active while any element has focus, or a modal canvas is active. In a modal canvas without focus, the first direction goes to its first button.
- A direction moves focus to the nearest interactive element that way, measured from the edges and favouring elements in line with the current one. An object in `up`, `down`, `left`, or `right` takes priority, unless it cannot be used now. Focus never leaves a modal canvas.
- Holding a direction repeats after 0.4 seconds, then every 0.1 seconds.
- `uiCancel` sends `Cancelled { canvas }` to the canvas with the focus, or to the modal one.
- If the focused element is disabled or destroyed, focus moves to the nearest one left. When a canvas closes, focus returns to the element that had it in the one below.

Lua can use `UI.focus(object)`, `UI.focused()`, and `UI.clearFocus()`. The object must have a `UIButton` or a `UITextField`, and be inside a canvas.

**One player (M4).** Everyone can use menus. `UI.setPlayer(2)` limits them to one of [several players](vizsla.md#45-m4-several-players), for example to the one who paused, and `UI.setPlayer()` ends this. The mouse then only works if it belongs to this player. In a canvas that is not modal, the others keep all their inputs. While the player has no device, everyone can use the UI, or a game could get stuck in a menu. Any keyboard can fill in a text field.

### 5.3 Keeping input separate

| Canvas | Effect on gameplay |
|---|---|
| Not modal, nothing focused, such as a health display | Only clicks on interactive elements are blocked |
| Not modal, with focus | Inputs bound to `ui` actions are also blocked |
| Modal, such as a pause menu | All gameplay input is blocked |

The input that opens or closes a menu is never used twice, because a held input must be released before it counts in another context.

### 5.4 Pausing

Papillon handles input during a game pause only for canvases marked `runWhilePaused`. A pause menu therefore needs that setting.

## 6. In the editor

Shepherd shows canvases separately from the world, as described in [shepherd.md §9.4](shepherd.md#94-m2-ui-editing).

## 7. Later milestones

- **Not planned for M2.** Scrolling lists, sliders, and canvases placed in the world. A volume setting can use two buttons and a `UIImage` with `fill`.

### 7.1 M3: Languages

Each language has one `.strings` file, and the project file lists them:

```json
{ "format": "mutt.strings", "version": 1, "strings": { "menu.start": "Start", "bones": "{count} of {total} bones" } }
```

```json
"localization": { "default": "en", "languages": { "en": { "path": "res://text/en.strings" }, "de": { "path": "res://text/de.strings" } } }
```

| Lua | Effect |
|---|---|
| `Text.get(key, values)` | The text in the current language. `{count}` is replaced by `values.count` |
| `Text.language()`, `Text.setLanguage(name)` | The name of the current language |
| `Text.languages()` | Names from the project file, in its order |
| `World.subscribe(self, "LanguageChanged", handler)` | |

- `LocalizedText { key }` keeps the text of the `UIText` or `TextRenderer` on its object up to date. `localized:setValues({ count = 3 })` sets the values to insert. On an object with a `UITextField`, it sets the placeholder, because the text belongs to the player. In the editor, scenes keep the texts that they were saved with.
- A new language is visible in the same frame. `LanguageChanged { language }` is sent on the channel of the world, for text that scripts have put together.
- If a text is missing, the default language is used, and without it the key itself. Each missing text is logged once for each language.
- The first start uses the first language of the system that the game has, and otherwise `default`. The choice of the player is not saved by itself, so a game keeps it in its own save data, like the volume.
- `{{` stands for a bracket. A value that is not given stays visible as `{count}`, with a warning.
- Rules for plurals are not included (DEC-080). A game can use two keys.
- All tables are loaded at the start, because they are small. Fonts for other scripts come from the [fallback fonts](dalmatian.md#73-m2-text).

### 7.2 M3: Text field

`UITextField` needs a `UIText`, which says how the content looks, and is usually on an object with a `UIImage`. The own text of the `UIText` is not shown. There is a margin of a quarter of a line at both sides. The image is tinted like that of a button in its default look, except while the player types.

| Property | Default | Meaning |
|---|---|---|
| `text` | `""` | |
| `placeholder` | `""` | Shown faded while it is empty |
| `maxLength` | `0` | Visible characters. 0 is no limit |
| `password` | `false` | Shows dots. Copying is then not possible |
| `interactable` | `true` | |
| `caretColor`, `selectionColor` | White, and blue at half strength | |
| `up`, `down`, `left`, `right` | None | As for a button |

- It is one line. Longer text scrolls so that the caret stays visible.
- A click or `uiAccept` begins editing, and `Enter` ends it. `Escape` ends it and restores the old text. With a gamepad, `uiAccept` and `uiCancel` do the same. Editing also ends, and keeps the text, when something else is clicked or comes into focus, or when the field cannot be used any more.
- `TextChanged { field }` is sent for each change that the player makes, including the one by `Escape`, and not for changes by scripts. `TextSubmitted { field }` is sent for `Enter` only.
- While a field is edited, the pointer does not move the focus. Clicking does. A field sends `Hovered` and `Focused` as a button does, but not `Clicked`.
- The usual keys work: arrows, Home, End, with Ctrl for words and Shift to select, Ctrl+A, C, X, and V, Backspace, and Delete. A pointer places the caret and selects. The caret moves by visible characters, so an accent is never cut off its letter. In a password, all of it counts as one word. Line breaks and tabs that are pasted become spaces.
- While editing, no key reaches gameplay or the `ui` actions.
- **Input methods.** SDL reports the text that is being composed. The field shows it underlined at the caret and does not count it as content until it is confirmed. The system's own window for candidates is placed at the caret.
- Papillon gets all of this from Vizsla, and does not use Newfoundland directly. `Platform` gains text input: beginning and ending it, the place of the caret, and events for composed and confirmed text. `NullPlatform` can send all of them, so tests cover composing without an input method.
- On a Steam Deck and similar, SDL opens the keyboard on the screen if the system has one.

## 8. Tests

- Every anchor and stretch combination gives the right rectangle at 1280 × 720, 2560 × 1440, and 3440 × 1440.
- Stacks arrange, align, and resize correctly, and skip inactive children.
- A click reaches only the topmost element. Clicking a button does not trigger a gameplay action bound to the same mouse button.
- Pressing a button, moving off it, and releasing does nothing.
- Opening a modal menu with `Escape` does not close it in the same press.
- Every element in the sample menus can be reached and used with a gamepad.
- The pause menu works while the game is paused.
- In M3: changing the language changes every visible text in the same frame. A missing text falls back and is logged once.
- In M3: a scripted composition of a Japanese name shows each stage, and ends with the right text. Cancelling leaves the old one.
- In M3, by hand on each platform: a Japanese name can be entered with an input method, and its window appears at the caret.
- Reference images match for borders, fills, text alignment, and all button states.

## 9. Requirements owned

| Requirement | Where |
|---|---|
| UI-001 | §1 |
| UI-002 | §2, §4 |
| UI-003 | §4.3 |
| UI-004 | §5.1 |
| UI-005 | §5.2 |
| UI-006 | §3 |
| UI-007 | §2 |
| UI-008 | §5.3 |
| UI-009 | §7.1 |
| UI-010 | §7.2 |
