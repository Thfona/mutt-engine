# Install Mutt

## What you need

| | Windows | Linux |
|---|---|---|
| System | Windows 10 22H2 or newer, 64-bit | 64-bit with glibc 2.39 or newer, such as Ubuntu 24.04 or Linux Mint 22 |
| Graphics | Direct3D 12 or Vulkan | Vulkan |

Players of your games need the same.

## Building it

There is no release to download yet, so you build the engine yourself once. This takes a few minutes, and the [README of the repository](https://github.com/Thfona/mutt-engine#building) says how.

Afterwards, copy the programs into a folder of your choice:

```text
cmake --install build/dev --prefix <folder>
cmake --install build/release --prefix <folder>
```

The second one is needed to [export](manual/exporting.md) games.

## Starting the editor

Start `shepherd` in the folder `bin`. It shows your projects, and lets you create a new one. Now you are ready for [your first game](tutorial/first-game.md).

The names of the programs are explained [here](reference/programs.md).
