# Exporting

An export is a folder with the finished game. Players need nothing else, neither Mutt nor any other program.

1. Fill in the page **Export** of the project settings: the version, which begins with a digit, a copyright notice, and a square icon with at least 512 pixels.
2. Choose **Project > Export...**, and choose a folder outside of the project.
3. Click **Export game**.

The editor checks all assets, writes the game, and starts it once without a window to test it. If something is wrong, it names the problem and leaves an earlier export as it was.

| File | Contents |
|---|---|
| `Good Boy.exe` on Windows, `good-boy` on Linux | The program |
| `game.pack` | All assets |
| `licenses` | The licences of the libraries in the engine. Always include this folder |
| `good-boy.png`, only on Linux | The icon |

You export for the system that the editor runs on. For the other one, export there.

## Which assets are included

The export contains the first scene and everything that it refers to, directly or through other assets, and all scripts. It also contains assets whose whole path is in a script, such as `"res://sounds/coin.wav"`.

It cannot recognize a path that a script puts together, such as `"res://levels/" .. number .. ".scene"`. Add such files or folders to **Always included files and folders** in the settings. After an export, the window lists what was left out, so look through that list.

## Licences of your own assets

Put the licence texts of fonts and other assets that you did not make into a folder called `licenses` in your project. The export copies it.

## Sending it to others

Pack the folder into a `.zip` file, or upload it to a store. Windows may warn players about a downloaded program that is not signed. You can sign the `.exe` with your own certificate after the export.

Test the game on a computer without development tools before you publish it. It needs Windows 10 22H2 or newer with Direct3D 12 or Vulkan, or a Linux system with glibc 2.39 or newer and Vulkan, such as Ubuntu 24.04.

## Without the editor

The program `bernard` exports from the command line, for example on a build server:

```text
bernard --project <folder of the project> --out <folder for the game>
```

`--loose` writes the assets as single files instead of `game.pack`. For a game with C++ code, add `--program` with the path of its own release build.
