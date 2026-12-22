# plugin-lab example

![plugin-lab: talking to Mara at her stall](preview.png)

A village square for trying [plugins](../../docs/plugins-for-games.md): folders
that add to a finished PC game without building it again. The game itself is
only the square, five people, a bell and a stall. Everything that happens there
comes from the five plugins in [`plugins`](plugins).

**PC only.** PS2 and Xbox games have no plugins, so there the square is quiet.

## Building it

Build the project once in the editor (`F5`, or `tyrax-editor --build <this
folder>`), so its pictures and models are in `bin`. Then, from the repository:

```sh
cmake -S vendor/tyra/pc -B build-lab -DTYRA_PS2SDK=$PS2SDK \
      -DTYRA_PC_GAME=$PWD/examples/plugin-lab
cmake --build build-lab -j --target tyra-pc-game
cd examples/plugin-lab/bin && ../../../build-lab/tyra-pc-game
```

## What to do

Walk with WASD, look around with J, L, I and K. **R** uses what is in front
of you.

- **Talk to Mara** at the stall and to **Odd Tom**. Pick answers with up and
  down and Enter, or with 1, 2, 3. Mara remembers you the next time, even after
  you quit.
- **Ring the bell.** The camera looks at it, and the guard comes to see who it
  was. If he sees you first he comes over.
- **Go near Pip**, the boy. He runs.
- **Pick up the coins** by walking into them, and open the two chests.
- **G** looks over the guard's shoulder. **P** is photo mode.
- **`** (the key above Tab) opens the command window. Try `help`, `thoughts`,
  `names`, `go bell`, `bring pip`.

## Changing it

Everything people say is in `plugins/conversations/talks`, what they do in
`plugins/minds/minds.txt`, the shots in `plugins/cameras/cameras.txt`, and what lies where in
`plugins/treasures/treasures.txt`.
Change a line while the game runs, then type `plugin conversations again` in
the command window.

The people are examples from the editor's character generator.
