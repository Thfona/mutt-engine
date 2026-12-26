# Install Mutt

## What you need

| | Windows | Linux |
|---|---|---|
| System | Windows 10 22H2 or newer, 64-bit | 64-bit with glibc 2.39 or newer, such as Ubuntu 24.04 or Linux Mint 22 |
| Graphics | Direct3D 12 or Vulkan | Vulkan |

Players of your games need the same.

## Download

| System | For most people | For games with C++ code |
|---|---|---|
| Windows | [mutt-windows-x64.zip](https://github.com/Thfona/mutt-engine/releases/latest/download/mutt-windows-x64.zip) | [mutt-cpp-windows-x64.zip](https://github.com/Thfona/mutt-engine/releases/latest/download/mutt-cpp-windows-x64.zip) |
| Linux | [mutt-linux-x64.tar.gz](https://github.com/Thfona/mutt-engine/releases/latest/download/mutt-linux-x64.tar.gz) | [mutt-cpp-linux-x64.tar.gz](https://github.com/Thfona/mutt-engine/releases/latest/download/mutt-cpp-linux-x64.tar.gz) |

These links lead to the newest version. The [list of releases](https://github.com/Thfona/mutt-engine/releases) has all of them, and says what is new. If a link leads nowhere, there is no release yet. You can then [build the engine](#building-it-yourself).

The second download also has what the first one has. It is much larger, and you only need it for [C++ modules](manual/cpp.md).

## Install and start

There is nothing to install. Unpack the file into a folder of your choice, and start the editor:

**Windows.** Click the file with the right mouse button, and choose **Extract all...**. Then double-click `Mutt` in the new folder. Windows may show a warning, because the program is not signed. Choose **More info**, and then **Run anyway**.

**Linux.** In a terminal:

```text
tar -xzf mutt-linux-x64.tar.gz
cd mutt-v*
./Mutt
```

The editor shows your projects, and lets you create a new one. You are ready for [your first game](tutorial/first-game.md).

| File or folder | Contents |
|---|---|
| `Mutt` | Opens the editor |
| `bin` | The editor itself, `shepherd`, and the other [programs](reference/programs.md) |
| `samples` | [Finished games](samples.md) to open in the editor |
| `licenses` | The licences of the engine, and of the libraries in it |

You can move the folder at any time. Keep everything in it together, because the programs need each other.

## Update

Unpack the new version into a folder of its own, and use it in place of the old one. Your projects are not in there, unless you have put them there yourself. The start screen shows which version you have.

The version has three numbers, such as 0.2.2. If only the last one is higher, there are only corrections. If the middle one is higher, there is something new. A higher first number means that you may have to change your game. Before version 1.0.0, a higher middle number can mean that too. Read the notes of the release first, and keep a copy of your project, or use version control. An older version cannot always open a project that a newer one has saved.

## Building it yourself

If there is no release that suits you, or if you want the latest changes, build the engine from its source code. The [README of the repository](https://github.com/Thfona/mutt-engine#building) says how. Then copy the programs into a folder of your choice:

```text
cmake --install build/dev --prefix <folder> --component tools
cmake --install build/release --prefix <folder> --component tools
```

## Remove

Delete the folder. The editor keeps preferences in [another one](reference/files.md#folders-outside-of-the-project).
