# Whippet: Game Runner

| | |
|---|---|
| Target | `whippet` (program) |
| First needed | M0 |
| Depends on | all runtime modules, through `mutt_engine` |

Whippet is a small, fast Greyhound: the program that runs a game without the editor. An exported game is a copy of Whippet and its assets.

## 1. Usage

```text
whippet --project <folder> [options]
```

| Option | Effect |
|---|---|
| `--project <folder>` | The project to run. By default, the folder containing the program |
| `--scene <path>` | Start with this scene instead of `startScene` |
| `--headless` | No window or GPU |
| `--frames <n>` | Exit after n frames |
| `--gpu <name>` | `d3d12`, `vulkan`, or `metal` |
| `--log-level <level>` | Lowest severity to log |

Release builds accept only `--gpu` and `--log-level`, so players cannot load other content into an exported game by passing arguments.

## 2. Startup

1. Start logging and the platform layer.
2. Find and read `project.mutt`.
3. Start the engine and its modules.
4. Create the window and GPU device, unless headless.
5. Load the first scene and run the loop until the window closes or the game quits.

If a step fails, Whippet logs the reason, shows a message box unless headless, and exits.

| Exit code | Meaning |
|---|---|
| 0 | Normal exit |
| 1 | Invalid arguments or project |
| 2 | No usable display or GPU |
| 3 | The first scene failed to load |

## 3. The M0 sample

`samples/platformer` is the M0 exit test: a hand-written scene with a tilemap level, an animated player using the character controller, coins, a goal that loads a second scene, a following camera, and keyboard and gamepad control.

## 4. Tests

- Whippet builds and runs with Shepherd excluded.
- The sample runs headless for 600 frames in CI without errors.
- By hand: the sample can be completed on Windows and Linux.
- A missing project and an invalid scene return the documented exit codes.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| SER-006 | §4 and [mutt.md §1.1](mutt.md#11-dependencies) |
