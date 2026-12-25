# Kelpie: access for AI assistants

Kelpie lets an AI assistant work on a project: look at scenes, change them, play the game, and see a picture of it. It speaks the Model Context Protocol (MCP), which many assistants understand.

Its program is called `mutt_mcp`. It uses the parts of [Shepherd](../shepherd/README.md) without a window, so a change by an assistant is the same as one in the editor.

## What is in it

| Place | Contents |
|---|---|
| `server.h` | The protocol |
| `tool.h`, `tools.h` | What a tool is, and the list of all tools |
| `workspace.h` | The project that is open, and the game that runs |
| `documentation.h` | The manual and the reference of the wiki, which are built into the program |
| `src/*_tools.cpp` | The tools, by what they are for: learning, looking, changing, running |

## How to use it

```text
mutt_mcp --project <folder> [--read-only]
```

An assistant starts this itself. The page about [AI assistants](https://thfona.github.io/mutt-engine/manual/assistants/) shows how to set it up. A new tool is a `Tool` with a name, a description, its arguments, and a function. Add it to one of the lists in `src`.

## More

- [Specification](../../docs/specs/kelpie.md): all details, and the reasons behind them
- [AI assistants](https://thfona.github.io/mutt-engine/manual/assistants/), in the wiki
