# Sound in a Modern game

A Modern game has a mixer of its own for sounds in full quality that come from
somewhere in the world, for music made of them, and for people who speak.

The engine's own audio ([sound.md](sound.md)) works as the PS2 does: 48 voices,
four bits a sample, a hundred steps of loudness, and no distance unless the game
works it out. It stays as it is, on every system. The mixer plays beside it, only
in the Vulkan build of the PC target, on PS3 ([ps3-target.md](ps3-target.md)) and on Xbox 360 ([xbox360-target.md](xbox360-target.md)),
and only in a game that makes one: Classic projects, PS2 and Xbox have nothing of it.

What it does:

- **Places.** A sound at a spot is left or right, quieter and duller the farther
  off it is, never in one ear alone. `near` and `far` say, in metres, how far it
  carries.
- **Walls.** Tell it how much of a wall is between the player and a spot
  (`between`), and what is behind it gets quieter and loses its high part.
- **Rooms.** `ring(how, across)` makes a cave or a hall ring by its size.
- **Water.** `under(1)` while the ears are under water; menus and music stay clear.
- **Loops.** `keep()` plays for as long as it is asked for, then fades: rain, a
  fire, a river.
- **Takes.** A sound can have several recordings, never the same one twice in a row.
- **People.** `speak()` plays a recording that goes along with whoever says it.
  Music and nature step back meanwhile, a hundred noises at once cannot cut it
  short, and `mouth()` says how loud they are right now, for a moving jaw.
- **Volumes** for effects, nature, menus, music and voices, and one for all.

At most 64 sounds play at once; the quietest makes room for a louder one.

## Using it

Everything is in `vendor/tyra/pc/src/pc_modern_sound.hpp`.

```cpp
namespace S = Tyra::Platform::Modern::Sound;

S::Mixer mix;          // before the speaker, so that it outlives it
S::Speaker speaker;

S::Kind bell;
bell.takes = {S::takeOf(bytesOfTheFile)};
bell.far = 60;
mix.add("bell", std::move(bell));
speaker.start(mix);

// Once a picture: where the player hears from, and the way to their right.
mix.ear(head, rightX, rightZ);
mix.keep("the brook", "water", 0.6F, brook);

// When it happens.
mix.play("bell", tower);
mix.speak("the baker", std::make_shared<const std::vector<float>>(S::decodeOgg(line)), baker);
```

Sounds are one channel of floats at 48,000 a second; `decodeOgg` makes them of an
Ogg Vorbis file of any rate. All calls may come from any thread. Decode long
files in a thread of your own, or the picture waits.

`takeOf` is `decodeOgg` on a PC. On PS3, which has little memory, it keeps the
file as it is; the mixer unpacks it the first time it is to be heard, in a thread
of its own, and holds on to the 4 MB heard last (`mostOpen`). The first time a
sound may therefore start a few hundredths of a second late. A take made of
floats stays unpacked, and so do the words given to `speak()`.
A sound of more than six seconds is never unpacked whole: `OggReader` reads it a
piece at a time while it plays, less than a second ahead (`Mixer::pour`). `unpackOgg`
uses the same reader for the short ones, so that nothing needs more room than
what comes out.

`TYRA_PC_SILENT=1` opens no sound card. To hear a game without one, call
`render()` yourself and write what comes out into a file.

## Tests

`vendor/tyra/pc/tests/sound.cpp` listens in numbers, without a sound card
(`ninja tyra-pc-test-sound`, or the line at its top). The same checks on
PS3 are the program `omni-ps3-test-sound`, on Xbox 360 `omni-360-test-sound`.
