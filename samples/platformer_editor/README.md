# Platformer, made with the editor

The same game as [`platformer`](../platformer/README.md), but built only with functions of the editor.

It proves that a whole level can be made without writing a file by hand. Look here for the next step after [your first game](https://thfona.github.io/mutt-engine/tutorial/first-game/), whose dog, tiles, and script are similar.

## Try it

Open this folder in the editor with **Open project...**, and press **Shift+F5**. Or start it from the main folder of the repository, after [building](../../README.md#building):

```text
build/dev/modules/whippet/whippet --project samples/platformer_editor
```

The [keys](https://thfona.github.io/mutt-engine/samples/#the-platformer) are in the wiki.

## How it is made

The folders are those of `platformer`. A test builds this project again with the commands of the editor, and compares the result with these files. If you want to change the level to try something out, work on a copy. If the change should stay, [the test](../../modules/shepherd/tests/sample_project_tests.cpp) has to make it too. Delete this folder, and run the test with the environment variable `MUTT_UPDATE_SAMPLE` set to 1, which writes the project again. Then get this README back from Git.
