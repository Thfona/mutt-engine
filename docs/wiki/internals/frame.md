# A frame

A game draws one picture after another, often 60 per second or more. All the work for one picture is a frame. It always has the same order:

| Step | What happens |
|---|---|
| 1. Input | Keys, mouse, and gamepads are read, and become actions |
| 2. Start | `OnStart` runs for components that are new |
| 3. Fixed steps | `OnFixedUpdate`, then physics, then collision events. This runs as often as needed, also not at all |
| 4. Update | `OnUpdate`, and tasks that have waited |
| 5. Presentation | Animations go on, and then the cameras follow |
| 6. Structure | Objects are created and destroyed, and scenes change |
| 7. Drawing | Everything visible is drawn |

## Two kinds of time

Computers draw at different speeds, and the same computer is not always equally fast. Physics needs equal steps, or a jump would be higher on one computer than on another. So there are two clocks:

- **`OnUpdate(dt)`** runs once in each frame. `dt` is the time since the last one, and it changes.
- **`OnFixedUpdate(dt)`** runs 60 times per second of the game, and its `dt` is always the same. At 144 frames per second, many frames have no fixed step. At 30, each has two.

Move bodies and characters in `OnFixedUpdate`, and everything that is only seen in `OnUpdate`.

**Between two steps.** At 144 frames per second, a body that moves 60 times per second would seem to jerk. The engine therefore draws it between its last two places. Scripts always see the real place. `transform:teleport` skips this, so that a character does not fly across the screen.

**Presses.** `Input.wasPressed` knows where it is asked. In `OnFixedUpdate`, a press counts for exactly one fixed step, so no jump is lost or done twice.

**When the computer is too slow.** At most 8 fixed steps run in one frame, and a frame never counts for more than a quarter of a second. After that, the game becomes slower instead of falling further and further behind. Only the fixed steps lose this time: `Time.elapsed` counts the whole frame, so after such a frame it is ahead of physics.

## Creating and destroying

`destroy()` does not remove an object at once. It gets no more updates, and disappears in step 6. New objects are there immediately, but their `OnCreate` runs in step 6, and their `OnStart` in the next frame. This way, nothing changes in the middle of a loop over objects.

## Pausing

`Time.setPaused(true)` stops steps 3 and 4 for all objects that are not marked **Run while paused**. Drawing goes on, so a pause menu can be moved and animated. The pause of the editor, F6, stops everything.

## Several processor cores

All scripts, components, and physics run on one thread, so you never have to think about threads. Work that takes long and stands on its own is done on others, such as reading files, unpacking images, searching paths, and preparing large tilemaps. The results arrive at the beginning of a frame.

The details are in the specifications of the [frame](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/mutt.md#3-frame-order) and the [game loop](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/greyhound.md).
