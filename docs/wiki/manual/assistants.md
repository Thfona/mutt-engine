# AI assistants

An AI program such as Claude can look at your project, change it, and try your game. It needs `mutt_mcp`, which comes with the engine and speaks the Model Context Protocol (MCP). You bring the AI program yourself. Mutt contains no AI, and uses no network.

## Connecting

The AI program starts `mutt_mcp`, so you only have to enter it there once. It works on one project:

```text
mutt_mcp --project <folder of the project>
```

In Claude Code in a terminal:

```text
claude mcp add mutt -- <folder of the engine>/bin/mutt_mcp --project <folder of the project>
```

In the Code tab of the Claude desktop app, there is no such command. Save the text below as a file with the name `.mcp.json` in the folder of the project. Then start a new session with that folder, and allow the server if the app asks.

Many other programs have a settings file with the same part:

```text
{
  "mcpServers": {
    "mutt": {
      "command": "<folder of the engine>/bin/mutt_mcp",
      "args": ["--project", "<folder of the project>"]
    }
  }
}
```

On Windows, the file is `mutt_mcp.exe`. Write the folders in full, and in a settings file with `/` in place of `\`.

Then ask for something small first, such as "Which mutt tools do you have?" or "What is in the first scene of my game?".

## What an assistant can do

- Read scenes, objects, scripts, settings, this manual, and the Lua reference.
- Look at a scene, or at the running game.
- Edit scenes and prefabs, paint tilemaps, write scripts, and move or delete files.
- Run the game without a window, press keys, and see whether the change works.

It cannot draw images, make sounds, or export the game.

## Staying in control

- **Looking only.** Add `--read-only` after the folder, and the assistant can change nothing.
- **Undo.** Every change is one step. Ask the assistant to undo it. This works until the AI program ends, so save your work in version control such as Git before larger changes.
- **The editor can stay open.** Changes are saved at once. If they concern the scene that is open, the editor asks whether to load it again. If you save something, the assistant does not overwrite it, but reads it first.
- **Only this project.** The assistant cannot read or change other folders with these tools, and cannot start programs. Your AI program may have tools of its own that can.
- **Your saves are safe.** The game that an assistant plays saves in a folder of its own.

## Games with C++ modules

`mutt_add_game(my_game MODULES my_module)` also builds `my_game_mcp`. Enter it in place of `mutt_mcp`, so that the assistant knows [your components](cpp.md). After a change in C++, build it again and restart the AI program.
