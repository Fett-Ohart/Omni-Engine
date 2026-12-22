# Minds

What a character does, most important first. `minds.txt` is an indented list,
known elsewhere as a behaviour tree:

```
guard
  clips idle walk run
  speed 1.5
  first
    all
      hears bell
      say "Who rang that?"
      go bell 4
    patrol round-1 round-2 round-3
```

The guard walks his round. When the bell rings he drops that, speaks and runs
there; then he goes back to his round where he left it. Names are the names
things have in the editor, and `player`. `clips` are the names of the model's
animations for standing, walking and running; `speed` is metres a second.

**What holds others**

| | |
|---|---|
| `first` | the first one that works. It looks again from the top all the time, so something more important takes over at once |
| `all` | one after the other, until one doesn't work |
| `not` | works when the one under it doesn't |
| `chance 30` | tries the one under it 30 times out of 100 |
| `rest 6` | does the one under it, then not again for 6 seconds |

**Questions**

| | |
|---|---|
| `sees player 9 110` | within 9 metres and 110 degrees, with nothing in between |
| `near player 3`, `far player 8` | closer or further than that |
| `hears bell` | an event of that name was sent, or a thing of that name was used, just now |
| `value coins >= 5` | one of the game's saved values |
| `remembers angry` | see `remember` |

**Deeds**

| | |
|---|---|
| `go bell 4`, `go 3 -5 4` | go there; the last number is how fast |
| `patrol a b c` | from one to the next, for ever |
| `chase player 3.4 1.6` | how fast, and how close is close enough |
| `follow player 3` | stay within 3 metres |
| `flee player 8 3.2` | until it is 8 metres away, how fast |
| `wander 5` | here and there, up to 5 metres from where it started |
| `home` | back to where it started |
| `face player`, `wait 2` | |
| `say "Hey!" 3` | a bubble over the head, for 3 seconds |
| `mood angry`, `animate wave`, `color #ff0000` | |
| `sound bell`, `send alarm 1` | play a sound, send one of the game's events |
| `tell cameras:show bell 3` | tell another plugin |
| `remember angry`, `forget angry` | until the game ends |

They have no map: they feel their way around what stands before them. That is
enough for houses, walls and trees, but a maze will catch them. For long ways
through a level use the engine's own [navigation](../../../../docs/navigation-ai.md).

The command `thoughts` writes over everyone's head what they are doing. Who is
in a talk of the Conversations plugin stands still.
