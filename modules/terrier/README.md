# Terrier: testing

Terrier tests the engine as a whole. It has the tools that tests share, the tests that need several modules, and the benchmarks. The tests of a single module are in the folder of that module.

## What is in it

| Place | Contents |
|---|---|
| `include` | `HeadlessEngine`, which runs a project without a window, and `CallbackRecorder` |
| `tests` | Tests across modules. They also play the samples to their end |
| `images` | Compares drawn scenes with the pictures in `images/references` |
| `bench` | `mutt_bench`, and the scripts for the speed tests |
| `smoke` | `mutt_gpu_smoke`, which only checks whether this machine can draw |

## How to use it

```cpp
TEST_CASE("the player moves to the right") {
    terrier::HeadlessOptions options;
    options.copyOf = "samples/platformer";  // the sample itself stays as it is
    terrier::HeadlessEngine game(std::move(options));
    game.loadScene("res://scenes/level1.scene");
    const float before = game.find("Player")->transform().position().x;

    game.press("key:D");
    game.run(30);

    REQUIRE(game.find("Player")->transform().position().x > before);
}
```

To run the tests, choose them by label or by name:

```text
ctest --preset dev -L terrier
ctest --preset dev -R "Good Boy"
```

Two targets write files that tests compare with. Look at the difference before you commit it.

| Target | Writes |
|---|---|
| `mutt_update_reference` | The [Lua reference](../../docs/wiki/reference/lua.md), after a change to what scripts can use |
| `mutt_update_images` | The reference images, after a change to what is drawn |

## More

- [Specification](../../docs/specs/terrier.md): all details, and the reasons behind them
