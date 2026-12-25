# Languages

A game in several languages does not contain its texts directly. Scenes and scripts name a **key**, such as `menu.start`, and a file for each language has the text for it.

## Setting it up

1. In the Assets panel, choose **+ > String table** once for each language, and call the files `en` and `de`, for example.
2. Under **Edit > Project settings > Languages**, add each language with its file. The marked one is the default.
3. Double-click one of the files, or choose **Project > Strings...**. The table has a row for each key and a column for each language. Texts that are missing are marked.

Press Enter to finish a text, and Ctrl+Enter for a new line in it.

The names of languages are short, such as `en` for English, or `pt-BR` for Portuguese as in Brazil. A new player gets the language of their system if the game has it, and otherwise the default.

This is `text/en.strings`:

```json
{
  "format": "mutt.strings",
  "version": 1,
  "strings": {
    "bones": "{count} of {total} bones",
    "language": "English"
  }
}
```

## Texts in scenes

Add **Localized Text** to an object with a UI Text or a Text Renderer, and enter the key. The text then follows the language by itself. With a UI Text Field, it is the placeholder that does.

## Texts in scripts

`{count}` in a text is replaced by a value of that name. This script belongs to an object with a UI Text:

```lua
local BoneCounter = {}

BoneCounter.requires = { "UIText", "LocalizedText" }

function BoneCounter:OnCreate()
    self.text = self.gameObject:getComponent("LocalizedText")
    self.text.key = "bones"
    self:show(0, 5)
end

function BoneCounter:show(count, total)
    self.text:setValues({ count = count, total = total })
end

return BoneCounter
```

`Text.get(key, values)` returns a text for anything else. It does not change by itself, so get it again when the language changes.

## Letting the player choose

```lua
local LanguageButton = {}

LanguageButton.requires = { "UIButton", "UIText" }

function LanguageButton:OnCreate()
    self:subscribe("Clicked", self.onClicked)
    World.subscribe(self, "LanguageChanged", self.show)
    local saved = Save.read("options")
    if saved then
        Text.setLanguage(saved.language)
    end
    self:show()
end

function LanguageButton:show()
    self.gameObject:getComponent("UIText").text = Text.get("language")
end

function LanguageButton:onClicked()
    local names = Text.languages()
    for i, name in ipairs(names) do
        if name == Text.language() then
            Text.setLanguage(names[i % #names + 1])
            break
        end
    end
    Save.write("options", { language = Text.language() })
end

return LanguageButton
```

The engine does not remember the choice, so the script saves it.

## Good to know

- If a text is missing, the game shows the one of the default language, or the key. The log says so once.
- `{{` in a text stands for one `{`.
- There are no rules for plurals. Use two keys, such as `bone.one` and `bone.many`.
- Texts have different lengths. Leave room, or set the **Overflow** of a UI Text to `shrink`.
- The built-in font has Latin letters only. For others, add fonts under **Fallback fonts** on the Rendering page of the project settings.
