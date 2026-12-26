# Projects

A project is a folder with a file called `project.mutt`. Everything else in the folder is up to you. A common layout is one folder each for `scenes`, `scripts`, `art`, and `sounds`.

Files are named by their path from the project folder, such as `res://art/dog.png`. Upper and lower case matter on every system, so a game that works on Windows also works on Linux.

**`.meta` files.** The engine writes a small file next to each asset, such as `dog.png.meta`. It contains the import settings and an ID, by which scenes find the asset after it was renamed. Keep these files, and put them under version control. The folder [`.mutt-cache`](../reference/files.md#mutt-cache) does not belong there. You can delete it while the editor is closed, but the trash and copies of unsaved scenes are in it.

## Project settings

**Edit > Project settings...** has these pages. The [reference](../reference/settings.md) lists every setting.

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
