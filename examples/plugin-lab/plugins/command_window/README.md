# Command window

Press **`** (above Tab; the setting `key` changes it) and type. Tab finishes a
word, up brings back an earlier line, page up scrolls, Escape closes it.

| Command | What it does |
|---|---|
| `help [word]` | all commands, also those of other plugins |
| `things [word]`, `where` | what is in the scene, where you are |
| `go <thing>`, `go x z`, `go x y z` | be there |
| `bring <thing>`, `move <thing> x y z`, `hide <thing>` | |
| `scene [name]` | go to another scene |
| `value [name] [number]` | see or change the game's saved values |
| `send <event> [number]`, `sound <name>` | |
| `names`, `numbers` | names over things; pictures a second and where you are |
| `plugins`, `plugin <name> on`, `off`, `again` | |
| `clear` | empty the window |

What plugins print shows up here too. **Turn this plugin off before you give
your game to people who shouldn't cheat.**

Your own plugin adds a command with one call:

```lua
game.command("night", "make it dark", function() game.fade(0.6) return "Good night." end)
```
