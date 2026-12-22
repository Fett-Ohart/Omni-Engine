# The Story Map

The Story Map shows a game's conversations and quests as boxes with lines
between them, and is where they are written - for a game that keeps its story in
files of its own instead of inside the project. Open it with *Tools > Story Map*.

![The Story Map: the conversations and quests on the left, the baker's conversation as boxes with lines in the middle, and the picked box written out on the right.](img/story-map.png)

A conversation that belongs to an Omni project and runs on PS2, Xbox and PC is
something else: that is [Conversations](conversations.md), which can show the
same kind of map.

## Where the story is

A project says it with a file `story.txt` beside its `.tyra` file: one line, the
folder of the story, seen from the project (`..` is the folder above). *Folder...*
in the window writes it. A project without that file has no story, and nothing
about it changes: the game Omni builds from the project doesn't read any of this.
It is for a game with its own reader, such as one that is
[written against the Modern engine](pc-target.md) and uses an Omni project for
its places and logic only.

| In that folder | Is |
|---|---|
| `talk/<name>.talk` | A conversation, as text |
| `quests.json` | The quests |
| `text/en.json` | The words of the quests, under `quest` |

## Working with it

- **Pick** something on the left. The first box says how it begins.
- **Click a box** to see what is written in it, on the right, and change it.
- **Pull the dot** at the end of a line onto another box to lead there; onto the
  empty ground, and the conversation ends there. *leads to* on the right does the
  same, and *+ a new one* makes the box too.
- **Drag the ground** to look around, **wheel** to come closer. *Show all of it*
  fits the whole map in. The boxes put themselves in order: what comes later
  stands further right.
- A **dashed line** is only there sometimes: it has a condition, or it is an
  answer that is offered once. Where a line would run back to the left, the
  name of the box stands there instead (`< ask`).
- The **...** at a row moves or deletes it and gives it a condition (*Only if*).

There is no save button. Every change is written as soon as it is complete, so a
game that watches its files shows it while it runs. **Undo** takes back one change
after another, also one that deleted a whole conversation.

What the game couldn't read isn't written: words that are missing, an answer that
leads nowhere. The window says *Not written yet* and why, and keeps the draft until
it is right or *Undo* drops it. An orange dot is only a hint, such as a part nothing
leads to yet. When another program or a text editor changes a file, the window
reads it again.

Comments in the files stay, and in the two `.json` files only what was changed is
replaced.

### Conditions, and things that happen

What can stand behind *only if*, *counts* and *do* is up to the game: Omni doesn't
know its rules and can't check them. The arrow beside each field lists all that is
used in the story already, to pick from and change.

## Quests

A quest is a row of steps. A step has goals, to be done in any order, and leads on
when all of them are. *Another way out* leaves it earlier, or somewhere else: a
choice, or something going wrong. *done* and *failed* are where a quest ends.

The name of a step stays what it was when it was made, because saved games know it
by that. What the player reads is *The journal says*, and can change at any time.

## The files

A conversation reads like a play:

```
// The miller. A comment.
start again if miller.met
start hello

== hello ==
do fact miller.met = 1
miller: Flour? Mind the sacks.
[if has(tool.axe)] miller: And mind that axe.
- [once] Who built this? -> old
- [if count(coin) >= 3] Three coins for a bag. -> sold
- Goodbye. -> end
```

`start` lines are tried from the top. A part without answers ends with `-> part` or
`-> end`.

```json
{
  "bread": {
    "start": "met.miller",
    "stages": [
      { "id": "find", "goals": [
          { "id": "flour", "have": "count(flour)", "need": 3 } ],
        "then": ["give bread 1"],
        "to": "done",
        "ways": [
          { "when": "mill.burnt", "to": "failed" } ] }
    ]
  }
}
```

Without `to`, a step leads to the one below it. Its words are
`quest.bread.name`, `quest.bread.find.now` for the journal, and
`quest.bread.find.flour` for the goal, in `text/en.json`. Members the window doesn't
know are kept as they are.

`tools/verify-story.cpp` tests reading and writing without the editor, and checks a
story folder given to it.

## Limits

- Words in other languages than English are not shown here.
- It can't play a conversation; the game does that.
- A comment inside a quest is lost when that quest is changed. Those between quests
  stay.
