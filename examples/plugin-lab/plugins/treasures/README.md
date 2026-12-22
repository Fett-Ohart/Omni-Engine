# Treasures

Coins to pick up and chests to open. It brings everything it needs, so it is
also the example of a plugin with its own models, picture and sounds.

![Taking coins from an opened chest](../../../../docs/img/plugins-treasures.png)

`treasures.txt` says where they lie, scene by scene:

```
[main]
coins from 1.5 -6.5 to 6.5 -8.5 count 6
coins around 4 8 far 2.5 count 5
coin at 7 1.5
chest at 5.5 -9.5 turn 200 holds 10
```

| Line | What it puts there |
|---|---|
| `coin at <x> <z>` | one coin |
| `coins from <x> <z> to <x> <z> count <n>` | a row of them |
| `coins around <x> <z> far <metres> count <n>` | a ring |
| `chest at <x> <z> turn <degrees> holds <n>` | a chest, opened with the game's use button |

`holds` is how many coins one is worth (1). They stand on the ground by
themselves. What was found stays found, also after quitting.

| Setting | |
|---|---|
| `value` | the game's saved value that coins go into (`coins`). Without one of that name the plugin counts for itself |
| `keep` | bring that value back when the game starts again. Turn it off for a game that saves it itself |
| `count` | show how many there are when some are found |

Commands: `treasures` says how many are left here, `treasures again` puts them
all back. Other plugins hear `treasures:found` with `coins` and `now`.

## Your own chest

Replace `chest.glb` with yours: any model with a clip called `open`. The coin
wants a clip called `spin`. `made_with/make.py` is the script that made these
models, the picture and the sounds, if you would rather change it than draw.
