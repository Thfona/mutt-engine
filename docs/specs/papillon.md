# Papillon: In-Game UI

| | |
|---|---|
| Target | `mutt_papillon` |
| First needed | M2 |
| Depends on | Basenji, Beagle, Collie, Labrador, Corgi, Vizsla, Dalmatian |

Papillon provides menus and in-game displays for players. The editor's own interface uses Dear ImGui and is unrelated. **Status: direction only**, to be detailed before M2.

## 1. Design

- UI elements are components on ordinary GameObjects under a `Canvas`. Scenes, prefabs, the Inspector, and Lua therefore work with them unchanged.
- `UIRect` positions an element using anchors on its parent's edges, plus offsets and a size.
- A `Canvas` has a reference resolution and scales to the window. It draws after the world and ignores the camera.
- M2 elements are `UIText`, `UIImage`, `UIButton`, and simple row and column layouts.
- Buttons have normal, hover, pressed, and disabled states, and send a `Clicked` event.
- The topmost element under the pointer receives the click. UI uses a high-priority input context in Vizsla, so gameplay does not see input the UI has used.
- A gamepad moves focus to the nearest element in the pressed direction. An element can name its neighbours explicitly.

M3 adds language tables, switched while the game runs, and a text field with input method support.

## 2. To settle before M2

- UI units and Y direction. The world is Y-up, but UI is often laid out from the top.
- Whether a canvas can be placed in the world, for example as a health bar.

## 3. Requirements owned

| Requirement | Where |
|---|---|
| UI-001 | §1 |
| UI-002 | §1 |
| UI-003 | §1 |
| UI-004 | §1 |
| UI-005 | §1 |
| UI-006 | §1 |
| UI-007 | §1 |
| UI-008 | §1 |
| UI-009 | §1 |
| UI-010 | §1 |
