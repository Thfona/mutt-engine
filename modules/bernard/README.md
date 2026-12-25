# Bernard: export

Bernard turns a project into a game that runs on its own: a folder with a program, the assets that the game needs, and the licences.

It is a library that the editor uses for **File > Export game...**, and a program for the command line.

## What is in it

| Place | Contents |
|---|---|
| `include/mutt/bernard/export.h` | `planExport` finds what the game needs, and `runExport` writes it |
| `app` | The program `bernard` |

## How to use it

```text
bernard --project <folder> --out <folder> [--loose] [--program <release build of the game>]
```

`--loose` writes single files instead of one archive. In a build folder, the `release` preset must be built too, because players get its `whippet`. To make a game for Linux, export on Linux, and for Windows on Windows.

## More

- [Specification](../../docs/specs/bernard.md): all details, and the reasons behind them
- [Exporting](https://thfona.github.io/mutt-engine/manual/exporting/), in the wiki
