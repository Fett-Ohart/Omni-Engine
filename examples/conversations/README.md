# conversations example

![conversations: talking to Mara at her stall](preview.png)

A small village where people talk, for trying
[conversations](../../docs/conversations.md) on PS2, Xbox and PC. There is no
script in it, and only one object has a flow graph: the gate.

## What to do

Walk up to somebody and press USE (Square; **R** on a PC keyboard). Confirm
goes on, up and down pick an answer.

- **Mara** keeps the stall. She greets you differently the second time, and
  sells apples: you have three coins, and she counts them.
- **Odd Tom**, by the house, wants an apple. Bring him one and the gate behind
  the house opens.
- **Pip** does not talk to strangers. Meet Mara first.
- **The notice board** can be read. Nobody says it, so it has no name.
- **The blue save point** keeps all of it: your coins, who you met, the gate.

## How it is made

| | |
|---|---|
| Who says what | *Tools > Conversations*: mara, tom, pip, notice |
| Who starts it | *Properties > Gameplay > Conversation* of each character |
| Coins, apples, who you met | *saved values*: `coins`, `apples`, `met_mara`, `gate_open` |
| The gate | Tom's conversation sets `gate_open` and sends the event *open gate*. The gate's flow graph shakes the camera on that event, and goes away while `gate_open` is 1, so it is still open after loading a save |

The folder [`talks`](talks) has the same conversations as text files. To try
that way of writing, change one and read it in:

```sh
tyrax-editor --talk examples/conversations mara examples/conversations/talks/mara.txt
```

The people are from the editor's character generator.
