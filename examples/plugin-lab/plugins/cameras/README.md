# Cameras

Shots that take over when their moment comes and glide from one to the next.
They are in `cameras.txt`, each under its name:

```
[bell]
stand = 5.5 2.2 -6.5
look = bell up 0.3
when = used bell
stay = 2.5
glide = 0.6
```

A shot has one of these:

| | |
|---|---|
| `stand` | the camera is at a place: three numbers, or a thing and how far above it, `tower up 3` |
| `follow` | it goes behind a thing or `player`. With `behind`, `up`, `side` in metres |
| `around` | it circles a thing. With `far`, `up` and `turn` in degrees a second |

and may have:

| | |
|---|---|
| `look` | what it looks at: a thing, `player`, or three numbers |
| `when` | `start`, `used <thing>`, `event <name>`, `key <key>`, `near <thing> <metres>`, `talking` or `always`. There can be several lines |
| `stay` | seconds, for all but near, talking and always (4) |
| `glide` | seconds to get there; 0 is a cut |
| `first` | when two shots want the picture, the higher number has it (0) |
| `soft` | follows this many seconds behind, so it feels less stiff |
| `walls` | `no` lets it go through walls |

**Photo mode**: P. WASD flies, E and Q go up and down, the arrows look, Shift is
faster, H hides the help. The world goes on meanwhile.

Commands: `shot <name> [seconds]`, `photo`, `shake [how much] [seconds]`.
Other plugins: `game.tell("cameras:show", { shot = "bell", seconds = 3 })` and
`game.tell("cameras:shake", { much = 0.5, seconds = 1 })`.
