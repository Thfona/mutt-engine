# Projects and the editor

A project is a folder with a file called `project.mutt`. Everything else in the folder is up to you. A common layout is one folder each for `scenes`, `scripts`, `art`, and `sounds`.

Files are named by their path from the project folder, such as `res://art/dog.png`. Upper and lower case matter on every system, so a game that works on Windows also works on Linux.

**`.meta` files.** The engine writes a small file next to each asset, such as `dog.png.meta`. It contains the import settings and an ID, by which scenes find the asset after it was renamed. Keep these files, and put them under version control. The folder `.mutt-cache` can be deleted at any time and does not belong there.

## Panels

| Panel | Use it to |
|---|---|
| Scene | Look at the scene, and move, turn, and scale objects |
| Game | Play |
| Hierarchy | See which object is inside which, and put objects in another one |
| Inspector | Change the selected objects, assets, and their import settings |
| Assets | Find, create, rename, move, and delete files. Drop files from other programs here to import them |
| Tiles | Paint levels, and set up tilesets |
| Animation | Make clips and states |
| Log | Read messages and errors |
| Stats | See how long a frame takes, and what uses memory |

## Shortcuts

| Keys | Effect |
|---|---|
| F5, Shift+F5 | Play the open scene, or the project from its first scene |
| F6, F7, Shift+Escape | Pause, one step, stop |
| Q, W, E, R | Select, move, rotate, scale |
| F | Show the selection |
| Ctrl+S | Save |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+D | Copy, cut, paste, duplicate |
| Ctrl+P | Find an asset by its name |

Hold the middle mouse button to move the view, and turn the wheel to zoom.

**Playing.** The game runs in a copy of the scene. Changes that you make while it runs are lost when it stops. Scripts are different: a script that you save while the game runs is used at once.

**Unsaved work.** The editor keeps copies of unsaved scenes. After a crash, it offers them the next time you open the project.

## Project settings

**Edit > Project settings...** has these pages:

| Page | Contents |
|---|---|
| Project | Name, first scene, and the identifier that names the folder for saves |
| Window | Title, size, full screen, and when the mouse cursor is shown |
| Time | How often physics runs per second |
| Rendering | Drawing layers, from back to front, and the default font |
| Resolution | The size that the game is designed for, and what happens on other screens |
| Physics | Gravity, and which collision layers touch each other |
| Input | Actions and their keys |
| Audio | Groups of sounds with their volume |
| Languages | The [languages of the game](languages.md) and their files |
| Export | Version, icon, and assets of the [finished game](exporting.md) |

Choose the identifier, such as `com.example.goodboy`, before you publish the game. If it changes later, players lose their saves.
