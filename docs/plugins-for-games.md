# Plugins for your game

A plugin is a folder that adds to a finished PC game without building the game
again: people to talk to, camera shots, characters with a mind of their own, a
new rule. Every PC game made with Omni Engine can load them. Drop the folder
in, turn it on, start the game.

![A talk with Mara at her stall: her words in a box, two answers to pick from, and the camera beside the player's shoulder](img/plugins-for-games.png)

Five come ready made in [examples/plugin-lab](../examples/plugin-lab), a small
village square where you can try them:

| Plugin | What it does | You write |
|---|---|---|
| [Conversations](../examples/plugin-lab/plugins/conversations/README.md) | People talk, you answer, and they remember (your own game has this [built in](conversations.md), on PS2 and Xbox too) | one text file for each person |
| [Cameras](../examples/plugin-lab/plugins/cameras/README.md) | Shots that take over when their moment comes, and a photo mode | one text file with the shots |
| [Minds](../examples/plugin-lab/plugins/minds/README.md) | Characters that patrol, notice, chase, flee and chat | a few lines for each character |
| [Treasures](../examples/plugin-lab/plugins/treasures/README.md) | Coins to pick up and chests to open, with their own models, picture and sounds | a line for each |
| [Command window](../examples/plugin-lab/plugins/command_window/README.md) | Type commands while you play: move things, change values | nothing |

To use one in your own game, copy its folder into your project's `plugins`
folder and put your own things' names in its text file.

Plugins are for extras. What most games need, such as cutscenes, characters
that find their way, menus and saves, is in the engine itself and works without
any.

**Plugins work on PC only.** On PS2 and Xbox a game has no plugins; use
[script extensions](script-extensions.md) for additions that must work there.

## Where they go

```
my-game/
  bin/                 the game runs here
  plugins/
    plugins.json       which are on, and their settings
    conversations/
      plugin.json      its name and settings
      main.lua         its script
      talks/mara.txt   whatever else it reads (.txt, .json, .lua)
    treasures/
      chest.glb        and its own models, pictures and sounds
```

The game looks for a folder called `plugins` where it runs, then one folder
up. `TYRA_PC_PLUGINS=<folder>` names another one. When you give your game to
people, put `plugins` next to the game's other folders, and add the notices for
Lua, cgltf and the Lexend font from
[THIRD-PARTY-LICENSES.md](../THIRD-PARTY-LICENSES.md).

Turn them on and change their settings in the editor's
[Plugins tab](plugins.md) (*Choose the game's folder*), by editing
`plugins.json`, or while playing, in the command window:

| Command | What it does |
|---|---|
| `plugins` | the plugins, and which are on |
| `plugin <name> on` / `off` | turn one on or off now |
| `plugin <name> again` | read its files again and restart it: the quick way to try a change |
| `plugin <name> <setting> <value>` | change a setting |

A plugin that makes a mistake is turned off, with a message on the screen that
says which file and line. The game goes on without it. Everything a plugin
prints is also in the game's own output.

A game without a `plugins` folder behaves as if there were no such thing. To
leave the whole part out of your game, build it with `-DTYRA_PC_PLUGINS=OFF`.

## Your first plugin

Make a folder `plugins/hello` with two files. The folder's name is the
plugin's id: letters, digits and `_`.

`plugin.json`:

```
{
  "api": 1,
  "name": "Hello",
  "version": "1.0",
  "about": "Counts how often you ring the bell.",
  "author": "you",
  "settings": { "loud": { "is": true, "what": "The camera shakes too" } }
}
```

`main.lua`:

```lua
saved.rings = saved.rings or 0          -- kept when you quit

game.on("used", function(e)             -- the player used something
  if e.thing ~= "bell" then return end
  saved.rings = saved.rings + 1
  game.say("Rung " .. saved.rings .. " times")
  if game.setting("loud") then game.shake(0.3) end
end)
```

Turn it on, start the game and ring the bell. Scripts are written in
[Lua 5.4](https://www.lua.org/manual/5.4/); its `string`, `table`, `math`,
`utf8` and `coroutine` are there.

`plugin.json` may also have `"needs": ["conversations"]`: plugins that must be
on for this one to work.

## When something happens

`game.on(event, function(e) ... end)`:

| Event | When | `e` has |
|---|---|---|
| `start` | a scene begins | `scene` |
| `frame` | every picture | `seconds` since the last, `fps` |
| `draw` | time to draw; what you drew before is gone | `seconds` |
| `used` | the player used a thing | `thing` |
| `event` | one of the game's events was sent | `name`, `value` |
| `key` | a key went down | `key`, like `"p"`, `"1"`, `"enter"`, `"escape"` |
| `typed` | letters were typed | `text` |
| `printed` | a plugin printed a line | `plugin`, `text` |

| Call | What it does |
|---|---|
| `game.after(seconds, f)` | once, later |
| `game.every(seconds, f)` | again and again |
| `game.time()` | seconds since the plugin started |
| `game.tell("my_plugin:done", { ... })` | tells all plugins, in the next picture. They hear it with `game.on("my_plugin:done", f)` |

## Things

Things go by the names they have in the editor. `game.things()` lists them,
`game.thing("bell")` gives one, or `nil`.

| Call | What it does |
|---|---|
| `t:where()` | x, y, z |
| `t:move_to(x, y, z)` | puts it there |
| `t:facing()`, `t:turn_to(degrees)` | where it looks; 0 is along z |
| `t:there()`, `t:seen()`, `t:show(yes)` | does it exist, is it visible, show or hide it |
| `t:color("#ffcc00")` | tints it |
| `t:animate("walk", loop, speed, blend)` | plays a clip of its model |
| `t:mood("smile", seconds)` | calm, smile, angry, surprised or sad, for characters with a face |
| `t:talk(seconds)` | the mouth moves |

## Its own models, pictures and sounds

They lie in the plugin's folder and are read when they are first asked for.

![A chest that a plugin brought, opened: its coins inside, more in a row behind it, and the plugin's own picture in the corner](img/plugins-treasures.png)

```lua
game.on("start", function()
  local lamp = game.add("lamp.glb", "lamp", 2, game.ground(2, 5), 5)
  lamp:usable(true)
end)

game.on("used", function(e)
  if e.thing == "my_plugin:lamp" then game.sound("click.wav") end
end)
```

| Call | What it does |
|---|---|
| `game.add(file, name, x, y, z)` | puts a `.glb` model into the scene and gives the thing. The same name again replaces it |
| `t:size(n)` | 1 is as it was made |
| `t:usable(yes)` | the player can use it: `used` comes with its name |
| `t:clips()` | the names of its movements, for `t:animate`. `t:animate("")` puts it back as it was made |
| `t:remove()` | takes it away |
| `game.picture(file, x, y, w, h, look)` | a `.png` or `.jpg` on the screen, in `draw`. `color` tints it |
| `game.picture_size(file)` | how wide and high it is |
| `game.sound("ding.wav", volume)` | a name that ends in `.wav` is a file of the plugin |
| `game.music("song.wav")` | the same, over and over until `game.music()` |

Such a thing is called `<plugin>:<name>`, so two plugins can both have a lamp.
In its own plugin the short name does too. Everything a thing can do works for
it, for all plugins: `game.thing`, `where`, `move_to`, `animate`, `game.ray`,
a talk in Conversations. Things last as long as the scene and the plugin, so add
them in `start`.

- **Models** are `.glb` files with everything inside, up to a million
  triangles: colors, one picture for each material, bones and moving parts.
  Compressed ones (Draco, meshopt) and shape keys are not read. The game's light
  and lamps fall on them, and they get a soft round shadow.
- **The player walks through them.** They stop `game.ray`, not feet.
- `t:mood` and `t:talk` only work for the game's own characters.
- **Sounds** are plain WAV files, 16 or 8 bit. Music goes up to 48000 Hz.
- No file may be larger than 64 MB.

## The player and the camera

| Call | What it does |
|---|---|
| `game.player()` | where the player's feet are |
| `game.put_player(x, y, z, degrees)` | puts the player there |
| `game.hold_player(yes)` | the player can't walk |
| `game.eye()`, `game.look()` | the game's own camera: where it is, which way it looks |
| `game.camera(x, y, z, atx, aty, atz)` | the picture is taken from there; `game.camera()` gives it back |
| `game.shake(how_much, seconds)` | shakes the camera |
| `game.fade(0 to 1)` | darkens the picture |
| `game.hud(yes)` | shows or hides the game's own HUD |

## The world

| Call | What it does |
|---|---|
| `game.ground(x, z)` | how high the ground is |
| `game.ray(x, y, z, dx, dy, dz, far, thick, skip)` | what is in the way: distance, x, y, z, and the thing's name; nothing if it is free. `skip` is a thing to ignore |
| `game.scene()`, `game.scenes()`, `game.go(name)` | this scene, all of them, go to one |
| `game.values()`, `game.value(name)`, `game.value(name, number)` | the game's saved values |
| `game.send(event, number)` | sends one of the game's events |
| `game.sound(name, volume)`, `game.music(name)` | plays; `game.music()` stops the music |

## Keys

| Call | What it does |
|---|---|
| `game.pressed(action)`, `game.held(action)` | one of the game's actions, on whatever button it is |
| `game.key("shift")` | a key of the keyboard is down |
| `game.typing(yes)` | the keyboard is yours: the game and other plugins get no keys |

## The screen

The screen is 720 high; how wide depends on the window: `local w, h =
game.screen()`. Draw in `draw`:

| Call | What it does |
|---|---|
| `game.box(x, y, w, h, look)` | a filled box |
| `game.line(x1, y1, x2, y2, look)` | a line |
| `game.text(x, y, text, look)` | words |
| `game.text_size(text, look)` | how wide and high they would be |
| `game.on_screen(x, y, z)` | where a place in the world is on the screen; nothing if it is behind you |
| `game.show(text)` | a line in the corner until you change it |
| `game.say(text, seconds)` | a message at the bottom for a while |

`look` is optional: `{ color = "#ffffff", alpha = 0.8, size = 22, bold = true,
align = "middle", width = 400, round = 8 }`.

## Settings, files and memory

| | |
|---|---|
| `game.setting(name)` | one of the settings from `plugin.json`, as the player set it |
| `game.read("talks/mara.txt")`, `game.files("talks/")` | the plugin's own `.txt`, `.json` and `.lua` files |
| `saved` | a table that is kept when the game ends, next to the game's saves |
| `print(...)` | a line in the command window and the game's output |
| `game.command(name, help, f)` | adds a command to the command window; what `f` returns is the answer |
| `game.commands()`, `game.run_command(line)` | the commands there are, run one |

## What a plugin can't do

- **Put up walls.** What it adds doesn't stop the player.
- **Reach outside the game.** A script has no files but its own, no network and
  no other programs. One that runs too long or takes more than 32 MB is
  stopped. That guards against mistakes. It has not been tested against someone
  who means harm, so only add plugins from people you trust.
- **Use a project last saved by an older editor.** Open and save the project
  once; the build says so when it is needed.

## How it works

For people who change the engine. The code is in `vendor/tyra/pc/plugins`:

| File | What it does |
|---|---|
| `plugins.hpp/.cpp` | finds, starts, stops and tells plugins; knows nothing of the engine |
| `script.hpp/.cpp` | one plugin's Lua and the `game` calls |
| `screen.hpp/.cpp` | boxes, lines and text, drawn into small pictures only when they change |
| `model.hpp/.cpp` | reads a plugin's `.glb`, pictures and WAV files, moves the models and packs the sounds the way the engine wants them |
| `world.hpp` | everything a plugin can reach, as one interface |
| `game_link.cpp` | that interface for an Omni game: a [global script](script-cookbook.md) compiled into the PC game |
| `names.cmake` | turns the project's `names.gen.hpp` into names a script can look up |
| `tests/plugins_test.cpp` | the whole of it against a made-up world, with the five plugins above |

`plugin.json` and `plugins.json` are read by `src/gameplugins.cpp`, the same
file the editor's Plugins tab uses. The engine itself has one hook,
`Platform::Pc::overlay()` in `pc_internal.hpp`: `scene` is called once the game
has drawn its 3D and before its 2D, `draw` at the end of a picture.
Nothing of this is compiled for PS2 or Xbox. Lua comes from `setup.sh` /
`setup.ps1` (`vendor/lua`); without it the game is built without plugins.

```sh
cmake -S vendor/tyra/pc/plugins -B build-plugins
cmake --build build-plugins -j
ctest --test-dir build-plugins --output-on-failure
```
