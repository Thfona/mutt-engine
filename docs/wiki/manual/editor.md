# The editor

![The editor with a painted level](../tutorial/images/level.png)

| Panel | Use it to |
|---|---|
| Hierarchy | See which object is inside which, and put objects in another one |
| Scene | Look at the scene, and move, turn, and scale objects |
| Game | Play |
| Inspector | Change the selected objects, assets, and their import settings |
| Tiles | Paint levels, and set up tilesets |
| Assets | Find, create, rename, move, and delete files. Drop files from other programs here to import them |
| Animation | Make clips and states |
| Log | Read messages and errors |
| Stats | See how long a frame takes, and what uses memory |

Drag the tab of a panel to put it elsewhere. **Window > Reset layout** brings everything back.

## Moving around in a scene

| To | Do this |
|---|---|
| Move the view | Drag with the middle mouse button, or hold Space and drag |
| Zoom | Turn the wheel |
| Select | Click. Click again to reach what is behind it |
| Select several | Drag a box from an empty place, or hold Shift and click |
| Find a selected object | F |

The tools **Select**, **Move**, **Rotate**, and **Scale** are above the scene. **World axes** and **Object axes** decide in which direction the arrows point. **Snap** moves in steps, and the arrow next to it sets how large they are. Hold Ctrl to turn it on or off for a moment.

**Show** hides the grid, icons, outlines of colliders, and lighting. These switches change the view only, and never the game.

**Edit > Drop to ground** puts the selected objects on whatever is below them.

## Changing objects

**Add component** at the bottom of the Inspector gives an object a new ability, or a script. A value that differs from its default is bold, with a button to bring the default back. Drag a number to change it slowly, or double-click it to type.

With several objects selected, a change applies to all of them.

Assets and objects can be dropped on the property that needs them. You can also drop an image into the scene to make an object with it.

## Files

The Assets panel shows the folder of the project. Rename and move files here and not in another program. The editor then updates the scenes that use them, and tells you which scripts and shaders contain the old path.

- **Find uses** in the menu of an asset shows what needs it.
- Deleted files go to a trash folder for 30 days, and **Ctrl+Z** brings them back.
- Scripts open in the program that your system uses for `.lua` files. **Edit > Preferences...** can name another command, such as `code -g {file}:{line}` for Visual Studio Code. A click on an error in the Log then opens the right line.

## Playing

| | |
|---|---|
| **Play scene**, F5 | Plays the open scene, also if it is not saved |
| **Play project**, Shift+F5 | Plays from the first scene of the project |
| **Pause**, F6, and **Step**, F7 | Stops the time, and goes on by one step |
| **Stop**, Shift+Escape | Ends the game |

The game gets keys and the mouse only while the Game panel is in use, so click into it.

You can select objects and change values while the game runs. Those changes are lost when it stops. Scripts and images are different: when you save one of them, the running game uses it at once.

## Undo

Almost everything can be undone, including changes to files. There is one history for the project, and it is cleared when you open another scene.

**After a crash.** The editor keeps copies of unsaved scenes, and offers them the next time you open the project. Preferences say how often it makes one.

## Shortcuts

| Keys | Effect |
|---|---|
| F5, Shift+F5 | Play the scene, play the project |
| F6, F7, Shift+Escape | Pause, one step, stop |
| Q, W, E, R | Select, move, rotate, scale |
| B, D, U, G, I | In the [Tiles panel](tilemaps.md): brush, eraser, rectangle, fill, pick |
| F | Show the selection |
| End | Drop to ground |
| F2 | Rename |
| Delete | Delete |
| Ctrl+N, Ctrl+O, Ctrl+S | New scene, open a scene, save |
| Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | Undo, redo |
| Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+D | Copy, cut, paste, duplicate |
| Ctrl+A | Select all |
| Ctrl+P | Find an asset by its name |
