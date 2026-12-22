# Conversations

A conversation is what a character says, what the player may answer, and what
the game remembers of it - written in *Tools > Conversations*, given to an
object in *Properties*, and playing the same on PS2, Xbox and PC. No script and
no flow graph is needed for the usual "walk up, press USE, talk".

![Talking to Mara at her stall in the conversations example: her name on a plate, her words in the box, and two answers above it.](img/conversations-game.png)

[examples/conversations](../examples/conversations) is a small village built on
this: a shop that takes your coins, an old man who opens a gate for an apple, a
boy who only listens once you have met his mother, and a notice board.

## Your first conversation

1. Select a character in the scene. In *Properties > Gameplay*, open
   **Conversation** and pick **New conversation...**.
2. The window opens with a first line. Write what is said, and who says it.
3. Press **+ Answer** for each thing the player can say, and pick where it
   leads: another part, or the end of the conversation.
4. Press **Try it** on the right to play it right there.
5. Run the game, walk up to the character and press USE.

An object with a conversation is usable by itself; the *Usable* switch is not
needed.

## The window

![Tools > Conversations on the example's Mara: the conversations along the top, her parts on the left, the part "shop" written out in the middle with three answers that have conditions, and Try it with the look settings on the right.](img/conversations-window.png)

The chips along the top are the project's conversations, with the number of
parts in each; **+** adds one and **...** renames, copies, deletes, opens and
saves them. The line under the chips says which objects and graphs start it.

A conversation is made of **parts**. It starts at the first one. A part is a
list of things that happen from top to bottom, then the player's answers. A part
without answers ends the conversation.

| Step | What it does |
|---|---|
| **Words** | Somebody says something. Leave the name empty for narration, write `You` for the player. The mood changes the face of a generated character |
| **Remember** | Sets or adds to a [saved value](save-editor.md) or a [World Fact](world-facts.md) |
| **Send event** | Every *On Event* node of that name fires: a cutscene, a camera, a door |
| **Sound** | Plays one of the project's sounds |
| **Go to part** | Goes on in another part, or ends the conversation |

**Map**, above the parts, shows them as boxes with lines for what leads where. Click
a box to pick it, and pull the dot at an answer onto another box to lead there;
*Write* goes back to the words of the picked part. The [Story Map](story-map.md)
does the same for a game that keeps its story in files of its own.

A small orange dot marks what is not right yet: words that are empty, a part
nothing leads to, a value that does not exist.

*Try it* remembers between tries, as the game does. **Forget everything** starts
over. It never changes the project.

### Only if

Every step and every answer can have a condition: **...** beside it, then *Only
if*. It compares a saved value or a fact with a number. An answer whose
condition does not hold is not offered, and a step is skipped.

That is also how somebody remembers you. Mara's first step is "only if
`met_mara` is not 0, go to *again*", and a few lines later *Remember* sets
`met_mara` to 1.

What is remembered lasts as long as the value does: a saved value goes into the
memory-card save, a World Fact follows its own persistence.

### Values and buttons in the words

`{coins}` in a text is replaced by the saved value, fact or saved text of that
name, and `{{use}}` by the picture of the button ([text icons](text-icons.md)).

## Voice recordings

Words can carry a recording, for a game with voice actors: import the WAV on the
Project panel's **Audio** page and pick it beside the mood, where it says *no
recording*. It is heard while those words are on screen, the character's mouth
moves for as long as it lasts, and it stops when the player goes on. Lines
without a recording stay text, so a game can have a voice for the important
lines only, or get its voices later.

Recordings are sound effects, with the same limits (see [sound.md](sound.md)):
mono, 22050 Hz, and on the PS2 about 1.98 MB for everything loaded at once,
which is about two and a half minutes. A conversation can start in any scene, so
its sounds are loaded for the whole game - unless they are in a **sound bank**.
Put a character's lines in a bank and load it (*Set Sound Bank Loaded*) a little
before the player meets them.

## How it looks

Each conversation has its own font, text size, letters per second (0 = all at
once), box and name colour. The box holds three lines; longer words go on after
a press. Without a font in the project the built-in capitals are used.

*Player stands still* holds the controls while the conversation lasts.
*Character turns to the player* turns a model towards them; a box or a sign
stays as it hangs.

## In the game

USE starts the conversation. Confirm or USE shows all the words at once, then
goes on. Up and down pick an answer. The buttons are the
[Input Map's](input-bindings.md).

When somebody speaks whose name is that of another object in the scene, that
one's mouth moves, so three people can talk in one conversation.

## From a flow graph or a script

| Node | |
|---|---|
| *Start Conversation* | Starts one without USE. The target is the character who talks |
| *End Conversation* | Closes the one on screen |
| *On Conversation Ended* | Fires when one ends; its bool output is "one is on screen now" |

Scripts include `scripts/conversations.gen.hpp`:

```cpp
#include "scripts/conversations.gen.hpp"

conversations::start(ctx, conversations::Mara, selfIndex);
if (conversations::active()) return;             // one is on screen
int times = conversations::endedCount(conversations::Mara);
```

## As a text file

A conversation can be written in any text editor. *... > Open a text file* and
*Save as a text file* read and write it, and so does the command line:

```sh
tyrax-editor --talk <projectDir> mara            # print it
tyrax-editor --talk <projectDir> mara mara.txt   # replace it, or make a new one
```

```
# Mara keeps the stall.

: start
[met_mara != 0] -> again
Mara (smile): Good morning! You're new here, aren't you?
* voice res/sfx/mara-hello.wav
* set met_mara 1
? What do you sell? -> shop
? Nothing, thank you. -> end

: again
Mara (smile): Back again! You have {coins} coins.
-> shop

: shop
Mara: One apple is one coin.
? [coins >= 1] An apple, please. -> buy
? Not today. -> end
```

| Line | Means |
|---|---|
| `: name` | A new part |
| `Name: words`, `Name (smile): words` | Words; the moods are neutral, smile, angry, surprised and sad |
| `> words` | Narration |
| `* voice sound` | The recording of the words above it |
| `* set name 1`, `* add name -1` | Remember |
| `* send event name`, `* sound file` | Send event, Sound |
| `-> part`, `-> end` | Go to part, or end |
| `? words -> part` | An answer |
| `[name >= 2]` in front | Only if. `==`, `!=`, `>=`, `<=`, `>` and `<` work; `[name]` and `[not name]` mean "is not 0" and "is 0" |
| `# ...` | A note, not kept |

## Limits

- Six answers are shown at a time; more than that are left out.
- One text is at most 767 letters and 24 lines. Letters outside plain English
  text lose their accent or are left out, as in all text of the game.
- Undo covers the scene, not this window (as with menus and facts). Save a
  conversation as a text file before a big change.
- In a two-player game the first controller talks.
- A project that took ownership of `src/terrain_game.cpp` does not run
  conversations: that file is where the game's loop calls them.
- The *Conversations* plugin in [plugin-lab](plugins-for-games.md) is something
  else: it adds talks to a finished PC game without building it. For your own
  game use this page.

A project without conversations generates exactly the code it did before they
existed. The box, the words and the answers live in
`src/gen/conversations.gen.cpp` of the generated game.
