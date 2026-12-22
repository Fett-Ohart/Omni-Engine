# Boot logos

## `tyrax-omni.tflip` + `tyrax-omni.wav`: the TyraX logo

The engine's own boot logo, played first in every generated game unless
*Tools > Loading Screens > First power-on > TyraX logo* is switched off
(`docs/loading-screens.md`, "The TyraX logo"). The editor links both files in
(`src/boot_logo.cpp`, wired in `CMakeLists.txt`), so a rebuilt editor picks up
any change to them.

- Animation: a ring draws, three dots (PlayStation blue, Xbox green, PC
  orange) orbit in and lock into the O, the letters fly out, then
  "ONE GAME · EVERY MACHINE" and "built on TyraX by doctorspider42 · Tyra
  engine by h4570". 108 frames at 30 fps, 512×288 shown (512×256 texture),
  about 300 KB.
- Sound: the *Cinematic* take: a dark riser under the orbit, a deep brassy hit
  as the ring locks, muted thuds for the letters. 4.1 s, 44.1 kHz mono,
  loudest 300 ms at -25 dBFS, no chimes.

## `studio-example/`: an animated studio logo

`runepaw-games.tflip` + `runepaw-games.wav` are the boot logo of Rune Paw
Games, the studio of this fork's maintainer. They are here as a finished
example of an animated splash card, not as a logo for your game: the Rune Paw
Games name and logo stay the studio's own.

- Animation: small glowing paw prints patter in, a big paw smacks into the
  screen and settles, its toe pads light up as runes, a rune ring wakes around
  it, then "Rune Paw" and "GAMES". 141 frames at 30 fps, 512×288, about 590 KB.
  Font: Eagle Lake (SIL OFL, `source/fonts/`).
- Sound: the *Spirit* take: soft paw pats, a padded smack, a low breathy
  "hoo" per rune and a dark swell into the ring. 5.1 s.

The splash card it was made for (*Tools > Loading Screens > + Animated
splash*, or in the project file's `"splashScreens"`):

```json
{ "name": "studio", "duration": 5.1, "bgColor": [0.102, 0.0667, 0.1216], "image": { "image": "", "pos": [0.5, 0.5], "size": [512, 288], "texW": 0, "texH": 0, "texQuant": "" }, "anim": "res/hud/runepaw-games.tflip", "sound": "res/sfx/runepaw-games.wav", "fadeIn": 0.3, "fadeOut": 0.5 }
```

## Remaking them

Needs Python 3 with Pillow, numpy, scipy and soundfile, and the editor.

```sh
cd resources/boot-logo/source
# Frames at 960x540 (NOCUT=1: no hard cut at the end, the engine fades instead)
NOCUT=1 CREDIT_PX=24 LOGO_T=3.6 python3 engine_logo_concepts.py orbit om
INTRO=patter NOCUT=1 W=960 H=540 T=4.7 FONT=fonts/EagleLake-Regular.ttf python3 runepaw_logo.py rp
# Downscale every frame to 512x288 (Lanczos), then bake:
tyrax-editor --make-flipbook om512/om_000.png ../tyrax-omni.tflip --fps 30
tyrax-editor --make-flipbook rp512/rp_000.png ../studio-example/runepaw-games.tflip --fps 30
# Sounds: writes six takes; om-cinematic.wav -> ../tyrax-omni.wav, rp-spirit.wav -> ../studio-example/runepaw-games.wav
SND_T=5.1 OMNI_T=4.1 python3 make_takes.py takes
```

`engine_logo_concepts.py` reads the Geist fonts from `resources/fonts/`.
The credit line is drawn at 24 px so it stays readable at the PS2's 512-pixel
width.

## The editor's opening

`omni-opening.wav` is the sound of the opening the *editor* plays when it starts
([docs/editor-theme.md](../../docs/editor-theme.md#the-opening)); no game uses
it. The picture is drawn live by `src/intro.cpp`, and the times in
`source/make_opening.py` match the ones at the top of that file.

```sh
cd resources/boot-logo/source   # needs numpy, scipy, soundfile
python3 make_opening.py ../omni-opening.wav
```
