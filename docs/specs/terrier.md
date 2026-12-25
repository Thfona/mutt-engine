# Terrier: Testing

| | |
|---|---|
| Target | `mutt_terrier` |
| First needed | M0 |
| Depends on | all runtime modules |
| Third-party | Catch2 |

Terrier digs out bugs. It provides the shared test tools, the integration tests, and the benchmarks.

## 1. Kinds of test

| Kind | Location | Links |
|---|---|---|
| Unit | `modules/<breed>/tests` | That module, its dependencies, and Catch2 |
| Integration | `modules/terrier/tests` | Everything |
| Image | `modules/terrier/images` | Everything, with a software or real GPU |
| Benchmark | `modules/terrier/bench` | Everything, on the reference machine |

Unit tests do not use Terrier, because it depends on every module. Each module's tests can be built and run separately, for example with `ctest -L boxer`.

## 2. Headless engine

```cpp
HeadlessEngine engine;
World& world = engine.loadScene("res://tests/falling_box.scene");
engine.press("key:Space");
engine.run(60, 1.0 / 60.0);        // 60 frames
CHECK(engine.find("Box")->transform().position().y < 0.0f);
CHECK(engine.log().errorCount() == 0);
```

It uses the null platform and null GPU device, supplied time, and an in-memory log. Results never depend on the speed of the machine.

The project is either an existing folder or a temporary one made from files that the test supplies. A failed assertion throws an exception, which fails the test.

A test can also run a copy of a project such as a sample, with `copyOf`, or an exported game, whose folder has a `game.pack`. With `userFolder`, a second engine finds the saves of the first, as after a restart.

`CallbackRecorder` records lifecycle callbacks and frame phases for the ordering tests.

## 3. Image tests

A scene is drawn to a texture and compared with a stored PNG, using the tolerance in [dalmatian.md §8](dalmatian.md#8-tests). On failure, the test saves the actual image and a difference image. Reference images change only by building the target `mutt_update_images`, and the change is reviewed like code. The images from a failed test are in `test-output` in the build folder.

`drawImage` draws the world alone. `drawFrame` runs a frame of the game into a texture, so it includes the UI.

## 4. Benchmarks

| Scene | Content | Limit on the reference machine |
|---|---|---|
| `sprites_10k` | 10,000 visible sprites | 8.3 ms |
| `gameplay_1k` | 1,000 active bodies and 500 Lua `OnUpdate` callbacks | 8.3 ms |

Each runs in a release build with vertical sync off, after CMake has built the [asset index](labrador.md#21-asset-index). If vertical sync cannot be turned off, the benchmark fails instead of reporting a capped result. A run has 5 seconds of warm-up, then 30 seconds measured. The report gives the median, 99th percentile, and maximum frame time, with the machine and commit. From M2 the same scenes and `tilemap_1m` run on the low-end machine with a limit of 16.6 ms.

`mutt_bench` in the release build runs all benchmarks except `frame_rate`, or the one that is named: `build/release/modules/terrier/mutt_bench gameplay_1k`. It opens a window, and fails if a scene is over its limit. With `--low-end`, it runs the three scenes that have a limit on the low-end machine, and uses that limit. CI packs the program with its project as `speed-test-Linux` and `speed-test-Windows`, so such a machine needs no compiler. The window may be covered, but not minimized, because nothing is drawn then. `frame_rate` only runs when it is named, and the packages have a script for it. It switches vertical sync and the frame rate limit while a game runs, and fails if a limit is missed by more than 1% or the speed of the game changes. Builds with a sanitizer leave it out, because a sanitizer has its own memory allocator, which the benchmark would have to replace to count allocations.

From M1, Shepherd's own tests build a `HeadlessEditor` on top of this. It opens a project, runs commands, and compares serialized scenes without a window. It lives in `modules/shepherd/tests`, so the library of Terrier does not depend on the editor. Only some of its own tests do, which use Kelpie and Bernard.

On December 25, 2026, the low-end machine stayed within its limit of 16.6 ms, which completes the exit test of M2:

| Scene | Median | 99th percentile | Maximum |
|---|---|---|---|
| `sprites_10k` | 4.0 ms | 5.1 ms | 5.5 ms |
| `gameplay_1k` | 2.1 ms | 5.7 ms | 6.3 ms |
| `tilemap_1m` | 0.7 ms | 3.1 ms | 45.7 ms |

The longest frame of `tilemap_1m` comes from the engine, and not from the machine. It is a single one, seconds after the start, in a fixed step that changes a tile. On the reference machine it takes 13 ms in every run.

### 4.1 M2: Additions

| Benchmark | Content | Limit on the reference machine |
|---|---|---|
| `tilemap_1m` | A 1,000 × 1,000 map with a moving camera | 8.3 ms |
| `background_load` | A scene with 200 MB of images loads while another runs | No frame above 33 ms |

From M3, `paths_100` starts 100 [searches](bloodhound.md#2-tests) in one frame on a map of 256 × 256 tiles, again and again. No frame may take longer than 33 ms. `particles_10k` moves 10,000 particles, which may take 1 ms of a frame, and `lights_100` draws 10,000 sprites under 100 lights. Both have the limit of 8.3 ms for a whole frame.

`sprites_10k`, `gameplay_1k`, and `tilemap_1m` also fail if frames after the warm-up [allocate memory](greyhound.md#52-m2-no-allocations-in-a-steady-frame) again and again. The report shows the number of allocations.

Text tests need fonts with Cyrillic and Japanese characters. They use Noto Sans and Noto Sans JP, both under the SIL Open Font License. CMake downloads them by hash for tests only, because the Japanese font alone is about 4.5 MB.

## 5. Required integration tests

| Area | Example |
|---|---|
| Physics and transforms | A child of a falling body follows it |
| Lua and components | A script changes a `Rigidbody` and the body responds |
| Scenes and assets | Unloading a scene releases its textures |
| Serialization | Round trips, invalid files, and newer versions. Older versions once they exist |
| Lifecycle | All OBJ-019 callbacks across create, enable, disable, and destroy |

## 6. Requirements owned

| Requirement | Where |
|---|---|
| DBG-008 | §2 |
| TST-001 | §1 |
| TST-002 | §5 |
| TST-004 | §5 |
| TST-005 | §2, §5 |
| TST-006 | §1 |
