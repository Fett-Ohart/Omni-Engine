# The Plugins tab

The **Plugins** tab in the editor's top bar lists what is added to a game
without changing the game itself, with a switch to turn each one on or off.

![The Plugins tab: two extensions of the open project, each a card with a switch, and below them a finished game's fishing contest plugin with its settings open](img/plugins-tab.png)

It has two lists. They look alike, but they work differently:

| | In this project | In a finished game |
|---|---|---|
| What | [Script extensions](script-extensions.md): scripts and flow nodes | Plugins: more content and a script |
| Where | the project's `src/extensions` | the game's `plugins` folder |
| Works on | PC, PS2 and Xbox | PC |
| A change shows | after the next Run | at the game's next start |

Picking another tab brings your windows back as they were. The page is not a
window layout and nothing about it is saved in the project.

## In this project

- **The switch** moves the extension's folder between `src/extensions` and
  `extensions-off`, next to `src`. Nothing outside `src` is built, so an
  extension that is off costs nothing on any console.
- **One that is in use can't be turned off.** The card names the objects whose
  scripts or flow graphs need it. Take it off there first; otherwise the game
  would not build, and flow nodes would be lost. Code of your own that uses an
  extension is not looked at: the build tells you.
- **Add from a folder** copies in a folder that holds an `extension.json`.
  *Project > Scripts > Extensions* makes a new one, or removes one for good.

## In a finished game

Choose the game's folder once; the editor remembers it for this computer. Each
folder in its `plugins` folder is a plugin with a `plugin.json`:

```
{
  "name": "Fishing contest",
  "version": "1.0",
  "about": "One line on what it does.",
  "author": "...",
  "settings": { "closes": { "is": 18, "what": "The hour the fish are weighed" } }
}
```

The editor writes only `plugins.json` in the `plugins` folder, which says what
is on and how it is set:

```
{ "fishing_contest": { "on": true, "settings": { "closes": 20 } } }
```

PC games read both files when they start. New plugins are off until you turn
them on. Five ready-made plugins, and how to write your own, are in
[Plugins for your game](plugins-for-games.md). If `plugins.json` has a mistake in it, the editor
leaves it alone and says so. A game that is running may write the same file,
so close it before changing plugins here.

A plugin can carry a script that the game runs. Only add plugins from people
you trust.
