# Whippet: game runner

Whippet runs a game without the editor. An exported game is this program under another name, together with its assets.

`mutt_whippet` is the library that does the work. A game with C++ code calls the same `runGame`, and adds its own modules.

## How to use it

```text
whippet --project samples/good_boy
```

| Option | Effect |
|---|---|
| `--scene <path>` | Begins with another scene |
| `--headless --frames <n>` | Runs without a window for some frames, such as in a test |
| `--check` | Loads every asset, and reports the ones that do not work |
| `--profile <frames> <file>` | Records what takes how long |
| `--resource-report <file>` | Lists the assets that are loaded at the end, with their size |
| `--build-index` | Writes the list of assets that release builds need to run a project |

The [page about programs](https://thfona.github.io/mutt-engine/reference/programs/) has all of them. In a development build, F3 shows colliders.

## More

- [Specification](../../docs/specs/whippet.md): all details, and the reasons behind them
- [Programs](https://thfona.github.io/mutt-engine/reference/programs/), in the wiki
