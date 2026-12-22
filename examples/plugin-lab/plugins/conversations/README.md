# Conversations

People talk, you answer, and they remember. `talks/mara.txt` is what the thing
called `mara` says when the player uses it.

```
: start
* if met -> again
Mara (smile): Good morning! You're new here, aren't you?
? I just arrived. -> new
? [coins >= 5] Can I buy the whole stall? -> shop

: new
* set met yes
Mara: Then mind the guard by the long wall.
-> shop

: shop
Mara: One apple is one coin.
```

| A line that starts with | is |
|---|---|
| `:` | the name of a part. The talk begins at the first one |
| a name and `:` | somebody says something. A mood can follow the name: `(calm)`, `(smile)`, `(angry)`, `(surprised)`, `(sad)` |
| `>` | words without a speaker |
| `?` | an answer to pick, and after `->` the part it goes to. `end` ends the talk |
| `[...]` after `?` | the answer is only there when this is true |
| `->` | go to another part |
| `*` | do something, see below |
| `#` | a note to yourself |

`{coins}` in a text is replaced by what is known as `coins`.

**Questions**, for `* if` and `[...]`: `met`, `not met`, `coins >= 5`,
`day = 3`, `name ~= Tom`, and several with `and` between them.

| Order | What it does |
|---|---|
| `* if met -> again` | go there if it is true |
| `* set met yes` | remember something: yes, no, a number or a word |
| `* add coins -1` | add to a number |
| `* value health 3` | change one of the game's own saved values |
| `* send door-opens 1` | send one of the game's events |
| `* sound bell`, `* music night` | play it |
| `* mood guard angry` | another person's face |
| `* animate guard wave` | play a clip of their model once |
| `* shot bell 3` | show a shot of the Cameras plugin for 3 seconds |
| `* wait 2.5` | say nothing for a while |
| `* scene cellar` | go to another scene |
| `* command names` | run a command of the command window |

What the game has as a saved value (*Project > Save data*) is used from there;
everything else the plugin remembers by itself.

Other plugins can start a talk with `game.tell("conversations:start", { name =
"mara" })` and hear `conversations:started` and `conversations:over`. In the
command window: `talk mara`, and `forget` to start from nothing.

Settings: `speed` (letters a second), `close_up`, `head` (how high a face is),
`turn`.
