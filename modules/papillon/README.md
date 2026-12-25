# Papillon: UI in games

Papillon has the menus and displays of a game: texts, images, buttons, and text fields that fit every window, in the language of the player. The editor does not use it for its own windows.

## What is in it

| Header | Contents |
|---|---|
| `layout.h` | `Canvas`, `UIRect`, and `UIStack`, which say where things are |
| `elements.h` | `UIImage`, `UIText`, `UIButton`, and `UITextField` |
| `ui_service.h` | `UI` in Lua. Moves the focus with the keyboard, the mouse, or a gamepad |
| `localization.h` | `LocalizedText`, and `Text` in Lua, with texts from `.strings` files |

## How to use it

Elements are components on ordinary objects below one with a `Canvas`. Build a menu in the editor, and connect its buttons to functions of a script. In Lua:

```lua
self.score:getComponent("UIText").text = Text.get("score", { points = self.points })
```

## More

- [Specification](../../docs/specs/papillon.md): all details, and the reasons behind them
- [Menus and displays](https://thfona.github.io/mutt-engine/manual/ui/), in the wiki
- [Languages](https://thfona.github.io/mutt-engine/manual/languages/), in the wiki
