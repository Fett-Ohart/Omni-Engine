# Changelog

What changed in each Omni release, newest first. Every release is also on
[GitHub Releases](https://github.com/Fett-Ohart/Omni-Engine/releases) with its
installers; releases before 1.170.0 are described only there and in the git
history.

A heading names the version only: the release workflow publishes the section
under it as that release's notes, and the release's own page carries the date.

## 2.41.13

- **Sharp Enough remembers heavy places** (Modern on PC, in games that let it choose the size). Until now nothing gave it a heads-up unless the game's own code did. Now it keeps how heavy each place was on the last visit, and when you come back through a door or a jump it starts at a size that fits, instead of finding it again through slow pictures. So coming back to a heavy place gets smooth a little sooner. A first visit, light places and loading times are as before. Places that share the same coordinates need a name: `Scene::place`.

## 2.41.12

- **Stray bars and lines are gone on PC and the original Xbox.** Shapes sent as several triangle strips were drawn as one, which stretched a triangle from the end of each strip to the start of the next, across windows and walls. PS2 games never had it.
- **The original Xbox shows near surfaces correctly.** Depth was kept in whole units, so whatever lay within one unit could be drawn in the wrong order: stripes of ground in floors, dark patches on characters, missing edges on walls and doors. Seen in the xemu emulator, not on a console.
- **The original Xbox no longer stops in heavy scenes.** When the graphics chip was more than a tenth of a second behind, the game wrote over drawing commands it had not read yet. In xemu on a slow computer that ended the emulator.
- **Dirt and wounds stay on a moving character on the original Xbox.** They were drawn where the character stands without its animation, so a wound could float beside the neck.
- **PS2 games no longer freeze after a light goes out or moves away.** It happened when something the light had shone on reached the edge of the picture again: the drawing commands kept for it still counted on the light, so the PS2 read data as a command. In the PCSX2 emulator a small test game stopped within two seconds before the repair, and ran on after it. Not tried on a console.
- **Dirt, wounds and water on a character come back** when a script takes the overlay off and later puts the same one on again.

## 2.41.11

- **A save that fails no longer costs you work.** Every project file, animated splash and character model is written beside the old one first and takes its place only when it is whole, so a full disk leaves the last good version. When you close a project and saving fails, the editor keeps it open and asks again; before, it closed all the same.
- **Repaired in the editor:** a recorded performance in which somebody turned round lost its turning when opened; baking clips onto an `.fbx` wrote over it (now a `.glb` is made beside it); a recording that can't be saved goes to the computer's temporary folder instead of being lost; a second animated splash, or hair and clothes for characters, no longer take the place of an earlier file of the same name; renaming a conversation keeps the people and events that use it; `{{use}}` in a conversation stays a button; damaged animation files are turned away instead of crashing; the crowd's own colors also work with fewer than 16 of them.
- **Repaired in games:** a damaged texture or loading pack is turned away instead of stopping the game; a walking character's knee no longer turns toward the middle of the world when its leg is stretched and nothing told it where to point; `Math::asin` on PlayStation 2 gave the cosine.

## 2.41.10

- **Games for PC no longer keep a processor core busy for nothing.** A helper inside every PC game looked for work without a pause, thousands of times a second. It now looks a hundred times a second. Two Classic games ran at the same speed as before and used less than half of the processor time. Build your game again to get it; nothing changes on PS2, Xbox, PS3 and Xbox 360.

## 2.41.9

- **Fixed: a PS3 game could stop with a crash** (tried in an emulator only). The tool that turns C++ into a PS3 program left out some steps in rare cases. Every PS3 program is built with a setting now that stops this. Build your game again to get it; nothing changes on PC, PS2, Xbox and Xbox 360.

## 2.41.8

- **Fixed: far things could vanish in one step** (Modern on PC). Things that change to a simpler version with the distance fade from one to the next. If the next change came soon after, part of the first fade was cut off, and a tree far away jumped. Now each fade ends before the next one starts.

## 2.41.7

- **Fixed: glow, corner shade and Sharp Enough's memory of earlier pictures** (Modern on PC) were set up for a simpler kind of picture than they are kept in, which a graphics card may take any way it likes. The cards we tried drew them right all the same.

## 2.41.6

- **Fixed: a crash on NVIDIA cards.** With Sharp Enough choosing the size by itself, a Modern game on PC could stop with "the graphics card stopped working on a picture" on screens lower than about 1440 dots, 1080p among them. At some sizes the clouds were drawn one dot wider than their picture. AMD cards didn't mind.

## 2.41.4

- **PS3: shapes no longer stay away when memory is short for a moment.** After a jump to another place, what was let go of still waits for the graphics chip while the new shapes come. A shape that found no room then was missing for good. Now the engine frees what waits and tries again, and makes do with a smaller piece of main memory when that is all there is.

## 2.41.3

- **PS3 and Xbox 360: many people at once cost the processor less.** The joints of each body are taken over in one piece (`addSkin()`), not number by number.

## 2.41.2

- **PS3: finding room in graphics memory no longer reads graphics memory.** The console's kit keeps its list of free places inside the graphics chip's memory, where the main processor reads very slowly. The engine keeps that list in main memory now, and knows at once when nothing fits.
- **PS3: less waiting in a Modern picture.** What mirrors and water will show is known before the shadows are drawn, so an add-on can work it out meanwhile.
- **PS3: a render target that changes its size gives its old memory back.** It was lost until the program ended.

## 2.41.1

- **Xbox 360, PS3 and PC: less work for the processor in water and mirrors.** How much of the picture a river takes up is found without looking twice at what is known to be seen.
- **Xbox 360 and PS3: less work in every Modern picture with dark places in it, and under skies of another world.** Whether a thing stands in the dark is asked only of what is drawn.
- **Xbox 360: light, weather and each mirror's view are written only into the programs a picture uses,** as on PS3 since 2.41.0.

## 2.41.0

- **PS3: simpler shapes for far away hardly take memory.** In a Modern game they were copies of their own; now they are drawn with the corners of the full shape and only bring a short list. The picture is the same. Make the full shape first (`makeMesh()`), then the simpler ones.
- **PS3: main memory lent to the graphics chip comes in smaller blocks.** Shapes and pictures that find no room in the chip's own memory took 8 MB of the program's at a time, much of it empty. Now it is 2 MB, taken from the system in one piece, so it goes back whole and leaves no holes. Pictures move into the chip's memory once there is room, as shapes did already.
- **PS3: less work for the processor in every Modern picture.** Light, weather and each mirror's view were written into every drawing program; now only into those a picture uses, and only what changed.
- **PS3: quicker sines, powers and roundings,** the ones the Xbox 360 got in 2.40.1, as exact as a PC's. That helps every game.

## 2.40.1

- **Xbox 360: a rough sea costs a third less.** Its surface is worked out on several processors at once, and sines, powers and what is left over a division come from quicker functions of our own, as exact as the C library's. That helps every game that uses many of them.

## 2.40.0

- **A project's own VU programs work on every system.** What a project writes for the PS2's vector units (`src/vu/`, `src/vu0/`, *Tools > VU Programs*) now runs on PC, Xbox, Xbox 360 and PS3 too, from the same C++. Before, such a project could be built for the PS2 only. On a PS3 the SPUs do the work.
- **VU0 kernels: `runAll()`.** Takes any number of elements and goes through them batch by batch; `run()` is as it was.
- **Example vu-lab** builds for PC and PS3, with all four looks.

## 2.39.1

- **PS3 and Xbox 360: lanterns light the grass.** Blades of grass had no light from lamps and stood dark on lit ground by night. Now they shine as on PC. Grass that no lamp reaches costs what it did.
- **PS3 and Xbox 360: the lamps nearest to you light the ground.** Ground and houses that many lamps reach can have eight of them; it was the first eight in the list, so with many lamps about the ground at one's feet could stay dark.
- **Xbox 360: a Modern game's own mixer.** Sounds from places, with walls and echoes ([docs/modern-sound.md](docs/modern-sound.md)), play there too, beside the engine's own, and a Modern game can shake the controller.
- **Xbox 360: far shapes made on the PC.** The program reads the files of `TYRA_PC_SIMPLER` from `simpler/` beside it, as on PS3, instead of working every shape out again. In a large game that took most of the time after loading and much of every picture after it.
- **PS3 and Xbox 360: skies of another world cost the processor less.** Where whirls, pillars and rings stand is worked out once, not for every picture and mirror.

## 2.39.0

- **PS3: shapes take less room.** In a Modern game a corner of a shape takes 20 bytes instead of 28, so more fits into the graphics chip's memory. The picture is the same: no corner moves by more than half a millimetre, and very large shapes stay as they were.
- **PS3: memory lent to the graphics chip comes back.** What finds the chip's own memory full while a game loads is kept in main memory. It now moves over once there is room, a little with each picture, and the program gets its main memory back.
- **PC and PS3: making a simpler shape takes less memory.** Its corners are counted first and get their room at once.
- **PS3 and Xbox 360: large trees take up to half the room.** A shape that brings the same corner many times keeps it once.

## 2.38.2

- **PS3 and Xbox 360: fog in banks.** Fog drifts in banks with clear places between them there too (`Scene::banks`), in the same places as on PC, and lit windows and lanterns shine through it. Days without it cost what they did. `WANDER_LAMPS=0,0.35` with `WANDER_STORM=0,0,1,0` shows it.

## 2.38.1

- **PS3 and Xbox 360: water as clear as on PC.** Shallow water mirrored too much and looked blue-grey; now its own colour and the ground show through, as in the PC's picture. Mirrors, panes, the open sea and falling water use the same correction, and by night a river's edge is no longer a bright line.

## 2.38.0

- **PS3: storms.** The dark, torn ceiling of clouds with the gap that light falls through (`Scene::storm`, `gap`), lightning inside it (`flash`), and rings where rain falls on water, the sea and puddles (`rain`) show on PS3 too. Dry days cost what they did. `WANDER_STORM=1,1,0,0.5` shows it.
- **PS3: brushed round things show no seam.** A dull round mirror showed a hard line where two of the six pictures of its surroundings meet; now each reaches a little past its edge.
- **PS3 and Xbox 360: veils of mist as dense as on PC.** Their threads were made from too soft a pattern, so little of them was left.

## 2.37.1

- **Xbox 360: fire, lightning and mist too.** Moving pictures on cards (`Card::Sheet`), bolts of light (`Card::Beam`) and veils that drift with the wind (`Card::Wisp`) show there as on PS3. Flames and lightning in daylight keep their colour and fine tongues instead of melting into a bright glow.

## 2.37.0

- **Under water.** A Modern game on PC can say that the eye is under water (`Scene::under`, `surface`, `clearness`): the water swallows what is far, red first, light comes down in shafts and wanders over the ground in bright threads, and from below the surface is a round window to the sky with a mirror round it. Free of cost unless a game asks for it.
- **A wind one can see.** In a Modern game on PC thin veils of mist or loose snow can drift along with the wind (`Card::Wisp`), and in a storm the grass bends right over and stays down between the gusts, instead of being drawn out sideways. In a light wind the grass moves as before, and no veil shows unless a game puts one there.
- **Land costs less to draw.** In a Modern game on PC the ground looks up paths, sand and bare earth only where some of it shows, and a rock face only the sides one sees. What is fully cel shaded, or not at all, no longer works out the other way too. The picture is the same.
- **Many furry bodies at once.** In a Modern game on PC the layers of hair follow how large a body is on the screen, and all bodies in a picture share one limit; the one the camera follows is spared.
- **The shorter shaders stay in use.** Dust on the land no longer counts as wet weather, so an ordinary dry day has them too; weather that has all but faded counts as gone; and when the weather turns, only a few are built at a time (a quarter of the processor's threads, four at most).
- **Sun shadows beyond a doorway.** What one sees through a doorway to another place (`Draw::through`) in a Modern game on PC has shadows of its own there; before, everything stood in full sun until one walked through. That is for the doorway that fills most of the screen.
- **Weather with weight.** In a Modern game on PC heavy rain brings a dark, torn ceiling of clouds with light breaking through (`Scene::storm`, `Scene::gap`), rings on water and puddles (`Scene::rain`), fog in banks that things glow through (`Scene::banks`) and lightning that lights the clouds from inside (`Scene::flash`). In natural land stones get wet in patches and snow lies in caps. Off unless a game asks for it.
- **No more white patch over far water.** In a Modern game on PC with smoothed edges, a single dot at the far rim of a river could shine without limit and white out a part of the picture.
- **Snow melts to the last bit.** In a Modern game on PC the last patches of snow shrink away as `Scene::snow` goes to 0, and the first ones grow from nothing. Before, about a tenth of the ground stayed white until the very end and then changed at once.
- **PS3: fire, lightning and mist.** Moving pictures on cards (`Card::Sheet`), bolts of light (`Card::Beam`) and veils that drift with the wind (`Card::Wisp`) show on PS3 too; before, they were left out. The walking sample shows all three with `WANDER_CARDS=1`.

## 2.36.6

- **Xbox 360 and PS3: clean edges in lit fog.** A dark post in front of fog with lamplight in it had glowing steps along its edges. On Xbox 360 they are gone, on PS3 the glow is; its light and shade are still enlarged without looking for edges, which would cost it time.

## 2.36.5

- **PS3: games can save again and again.** The console refuses to rename a file onto one that is already there, so a game that keeps its last save as `.old` could save twice and then never again. `rename()` now replaces the old file, as on every other system.

## 2.36.4

- **Xbox 360: less work for the main processor.** Rings on water are worked out on another processor, one picture late, on a grid of 128 by 128 as on PS3. Square roots use the console's own instruction instead of a long way round.
- **Xbox 360 and PS3: copies too far away or too small to see are passed over sooner.** The picture stays the same.
- **Xbox 360: a game can hand work of its own to the other processors** (`TyraPs3::Spu::call`), and an add-on folder can take over drawing steps (`-DTYRA_360_ADDON=<folder>`), as on PS3. Nothing in the engine needs one.

## 2.36.3

- **PS3: far trees are all there again.** 2.36.2 read the places of far trees' flat stand-ins from the graphics chip's own memory instead of main memory: many were missing, and now and then coloured noise filled the sky. Speeds measured with 2.36.2 leave out what those trees cost. Only the Modern look on PS3 was affected.

## 2.36.2

- **PS3: far trees in one go.** All flat stand-ins of far trees that look alike are drawn with one order instead of one each; the mirrors of a village by day went from 6,000 orders to 900 with the same picture.
- **PS3: fixed a stop when much grass grew at once.** An extra processor writes its last piece rounded up to 16 bytes, which reached past the end of the memory for a patch.
- **PS3: a table top is no longer taken for a far tree's stand-in**, and corners without weight stay with the body.
- **PS3 needs less memory.** Letters are painted on a page just large enough for them (a megabyte less for each size of text), what is let go of after a jump goes at once, and memory blocks are given back sooner. On PC and Xbox 360 the letters look the same and take less memory too. `TYRA_PS3_MEMORY=1` prints what the graphics chip's memory holds.

## 2.36.1

- **Xbox 360: far fewer drawing orders.** The Modern look draws many copies of a thing with one order and sends only what changed since the last one. A village picture that took about 11,000 orders takes under 800, and the picture is the same. Grass and people's joints are worked out on the console's other processors. How fast a real console is, is still unknown.
- **Xbox 360: no more dark, blurry picture** in Modern games whose eyes get used to the dark (`Scene::adjust`), and rings on water are read right.
- **Xbox 360 and PS3: no more stops when grass burns.** A change to the land lets only the grass in that place grow anew, not all of it.

## 2.36.0

- **Open land as in nature.** A Modern game on PC can ask for photographed ground, rock, bark and leaves, rivers one sees the bed through, and grass that thins out blade by blade instead of along a line that runs ahead of the player (`Scene::natural`, `Surface::photographed`, `Surface::leaf`). Off unless a game asks for it.
- **Air one sees.** Ridges step back behind one another, mist lies on low ground while the sun is low, and it glows towards the sun (`Scene::airy`, 0 to 5; a lot of it fills the low and the far land first and leaves what is near clear). Off unless a game asks for it.
- **No more line where shadows get coarser** in Modern games on PC: the shadow maps blend into one another.
- **One wind for everything.** In a Modern game on PC fur lies over the way the wind blows, waves with the gusts one sees run over the grass, stays flat when it is wet, and streams when somebody runs (`Draw::air`; without it hair follows `Scene::wind`). Trees and plants bend with the same gusts, and a game can ask for them too (`pc_modern_gust.hpp`), for capes and flags of its own.
- **Snow on people.** In a Modern game on PC snow can lie on anybody with a skeleton, joint by joint like mud: first a few flakes on what faces up, then a ragged cover over head, shoulders, armour and cape (the fourth number of `addSkin`'s dirt, which was free until now). Nothing changes for a game that leaves it at 0.
- **No more coloured dots or dark bands at the edge** of a Modern game on PC that draws smaller and scales up. They came and went with whatever lay in the graphics memory beside the picture.
- **Use what stands at your feet.** A third-person Player has a new switch, "Use from the body": USE then reaches what the avatar stands at and faces, however far back the camera hangs. Off by default, and a project without it generates the same code as before.
- **Fur that gathers in tufts.** Fine hair (`Surface::fine`) in a Modern game on PC now clumps the longer it is, grey and brown hairs have a pale ring under a dark tip, and close by it is drawn in more layers, so its edge no longer looks dotted.

## 2.35.0

- **Xbox 360 (early).** Omni builds games for the Xbox 360: *Build > Build for Xbox 360* or `--build-xbox360`, on Linux, with the open-source kit xsdk and nothing of Microsoft's. Tested in the Xenia emulator, not yet on a real console. Editor-made examples run with animation, sound, saved games, split screen and the controller, and most of the Modern look is drawn. Missing for now: any word on speed, music and a second controller (not tried), lamp shadows and what shiny things show around them. The list is in [docs/xbox360-target.md](docs/xbox360-target.md#what-is-missing). Nothing changes for the other systems.

## 2.34.0

- **The Modern look on PS3 catches up (experiment).** New there: shadows of lamps, windows with rooms behind the glass, light that bounces back, eyes that get used to the dark, blur, lens and heat effects, mud and wet fur, fur and thin hair, rings on the water, skies of another world, shiny things that show what lies round them, and shapes far off that change softly. What stands behind hills and houses is left out. Still only run in an emulator, never on a real PS3; what differs from the PC is listed in [docs/ps3-target.md](docs/ps3-target.md#the-modern-look).
- **Install to hard drive on PS3.** A game on a disc can copy itself to the console's hard drive ([docs/hdd-install.md](docs/hdd-install.md)), and what it saves goes there too. `tools/ps3/make-disc.sh` lays a game out as a disc. Tried in an emulator only.
- **Smaller pictures for PS3.** `tools/ps3/pack-assets.sh` makes a second copy of a Modern game's files with its pictures packed for the PS3, an eighth of the size in memory; the originals stay as they are.
- **Memory on PS3 no longer falls to pieces.** Whatever takes half a megabyte or more gets memory of its own and gives it back whole, so a long game doesn't run out while plenty is free. Grass takes just the memory it needs.
- **Your own jobs on a PS3's extra processors.** A project with *IOP compute* on builds for PS3 too, and its jobs run on an SPU there, from the same file.
- **A speed counter on PS3.** `TYRA_PS3_FPS=1` in `environment.txt` shows the pictures a second in a corner, in both looks.
- **Small sounds, small memory.** The Modern sound mixer runs on PS3 and keeps sounds packed until they are heard. A sound longer than six seconds is unpacked while it plays, a moment ahead, so rain or the sea takes 0.3 MB instead of up to 14; if there is no memory for a short one, it waits instead of ending the game.

## 2.33.0

- **Fur as fine as an animal's.** A Modern game on PC can give somebody thin, soft hair in place of painted locks (`Surface::fine`): it ends in points, keeps the coat's markings readable in the shade and gets no ink outline. Off unless a game asks for it.
- **No stop after the start animation.** A Modern game can build its shaders while the animation plays (`warmUp`), so the first picture no longer stands still.
- **Smoother or faster edges, while playing.** A Modern game can choose 1, 2, 4 or 8 samples for its edges and change that at any time (`Scene::edges`), without a pause while the shaders are built.
- **No more lost sounds on PC.** A sound played from a script or a flow graph without a priority or a fixed channel was never heard on PC, because every voice looked busy. It plays now, as on PS2; a game may sound fuller than before.
- **Mud, dust and dirt.** In a Modern game long rain can turn paths to mud with puddles that stay, and a dry spell can leave pale dust (`Scene::mud`, `Scene::parched`). People can carry mud, soot and blood on each part of the body (`addSkin`, `Draw::dirty`). Off unless a game asks for it.
- **Skies of another world.** A Modern game on PC can ask for a sky in colours of its own, with whirls, stacked clouds or lit towers of cloud, a planet's ring, a small far planet, and light, water and leaves to match (`Scene::other`). Off unless a game asks for it.

## 2.32.1

- **Guns are heard again.** In games made from the first-person template, shots, reloads and hits made no sound and threw no sparks, on every system. Build the game again to get them.

## 2.32.0

- **The Modern look on PS3 (experiment).** Programs made for the Modern look can be built for PlayStation 3: sun with shadows, day and night, grass, water, a moving sea, mirrors, painted skies, weather, lamps, fog, glow and outlines. It has only been run in an emulator, never on a real PS3; what is still missing is listed in [docs/ps3-target.md](docs/ps3-target.md#the-modern-look).
- **The PS3's small processors help.** Grass and people's joints are worked out by the SPUs, and a program can hand them jobs of its own ([docs/ps3-target.md](docs/ps3-target.md#the-spus)).
- **Many people at once.** A Modern game can move a crowd of bodies through two mixed moves with one call (`Crowd::add`), on PC and PS3.
- Water without colours of its own shows again in a Modern game on PC: it was taken for the shade of a fish.
- PS3 programs can use C++ threads, locks, futures and folders.

## 2.31.0

- **Shiny things show the world.** Armour, shields, kettles, wet stone and window panes in a Modern game can show the houses, trees and lights round the player instead of only the sky (`Scene::around`). Off unless a game asks for it.
- **The last step of a picture costs less.** The glow round bright things, and the light that mist catches from the sun and from lamps, are worked out smaller in a Modern game. The picture is the same, and mist no longer speckles where it meets trees far away.
- **Skies, reflections and shadows cost less.** On large screens clouds are worked out on fewer dots, a reflection only touches the part of the picture where the water is, and shadows are looked at closely only along their edges. The picture looks the same.
- **Controllers shake on PC (Linux).** `Pc::shake` drives a controller's heavy and light motor, and `Pc::padKeys(false)` keeps the keyboard out of controller 1, for a game that reads its keys itself. Existing games play as before.
- **A game can ask which graphics card it has.** `Pc::card` tells its name, its driver, its memory and whether it is a card of its own, for a first guess at settings on PC (Vulkan).
- **Windows are glass by day.** In a Modern game, windows that glow at night can show a room with curtains and furniture by day, behind glass that mirrors the sky and the street (`Surface::room`). The room costs no triangles. Off unless a game asks for it.
- **No bush hides the player.** Leaves between the camera and the player thin out in a Modern game (`Scene::clearView`). Off unless a game asks for it.
- **Rings stop at the shore.** Rings and wakes on the water of a Modern game turn back at banks and walls (`Scene::shore`) instead of running through them.
- **Boats stay dry.** `Scene::hulls` takes the rim of a boat, and no water shows inside it, however deep it floats or leans.
- Rings on water, paw prints and other flat cards without a `seed` no longer flicker into one another.
- **Ground under grass isn't coloured.** With `Scene::depthFirst`, grass is drawn once it is known what stands in front, the nearest patches first, and the land and houses after it: about a fifth less to colour in a meadow, and the same picture.
- **Simpler shapes on every core.** A Modern game can work out the simpler shapes of its houses while the rest loads (`simplerShape`), and moving water shows simpler shapes sooner.
- **Bolder days.** A Modern game can ask for a deeper blue sky, stronger sun and darker shade by day (`Scene::vivid`), and for a lighter night where something has to be seen (`Scene::paleNight`). Both are off unless a game asks.
- **Painted skies.** A Modern game can ask for tall clouds over the horizon, thin ones drawn out by the wind, a rainbow opposite the sun and northern lights at night (`Scene::heaps`, `streaks`, `rainbow`, `aurora`). All are off unless a game asks.
- **Soft fur.** People and animals near the camera in a Modern game can have hair one sees one by one, combed back and stirred by the wind (`Material::Fur`, `Surface::fur`). Off unless a game asks for it.
- **Running water.** Brooks, rapids and waterfalls for Modern games (`Material::Stream`): the water is drawn out where it is faster, turns white where it is wild, and frays at its edges.
- **River banks look wet.** The earth just above a river in a Modern game is darker, and no pale band runs along the water at night any more.
- **Lakes at any height.** Mountain lakes, ponds and pools in a Modern game mirror the world round them, each at its own height, not only the river or sea.
- **Sound with a place.** A Modern game can play sounds in full quality from a spot in the world: left and right, duller far off and behind walls, ringing in a cave, with loops, volumes by group, and people whose recorded words go along with them (`Modern::Sound`, docs/modern-sound.md). Off unless a game makes a mixer; the engine's own sound is unchanged.
- **The painted look, checked.** `tools/pc-style-check.py` holds models and pictures against the measurable rules of docs/pc-style.md: no half metals, no black or white, nothing shiny that shouldn't be.
- **Story Map.** *Tools > Story Map* shows conversations and quests as boxes with lines between them, for a game that keeps its story in files of its own: pull a line to lead somewhere else, and a running game can show the change at once. *Tools > Conversations* has the same map for the conversations of a project.
- **Big letters on big screens.** Titles over 90 dots tall came out too small and off their line in a Modern game, as on a 4K screen. They are the right size now.
- **Flat far trees on every core.** The picture a far tree is swapped for can be painted while the rest loads (`standInPicture`, then `makeStandIn`).
- **In-between pictures.** A Modern game can show a made-up picture between every two drawn ones: twice as many on the screen for little work. Controls answer a moment later, so it is off unless a game asks for it (`Scene::between`).

## 2.30.2

- **PS3 games have smoother edges.** Everything is drawn with two samples a pixel (2x anti-aliasing). It takes 14.7 MB of the PS3's graphics memory; how much speed it costs on a real console is not known yet. `-DTYRA_PS3_SMOOTH_EDGES=OFF` leaves it out.
- **No pale line around leaves on PS3.** Where one tree stood in front of another, every leaf had a thin outline of sky. PS2, PC and Xbox still draw it as before.

## 2.30.1

- **Bloom, colour grading, film grain, motion blur, depth of field, god rays and heat haze are drawn on PC and PS3.** On PC this is a choice per project, off until you make it, so existing PC games keep their look: *Preferences > Picture > Screen effects on PC*. PS3 games always have them. PC games that draw with Vulkan do not have them yet, and Xbox still has only bloom, grading and heat haze. Seen on PC and in the PS3 emulator, not on a real PS3.
- **Build for PS3 also makes a `.pkg`** beside the game's folder, to install it like any other homebrew. It installs and runs in the RPCS3 emulator; it has never been installed on a real console.

## 2.30.0

- **Pictures on the screen.** A Modern game can lay a picture over its 3D, soft or with every dot a sharp square: maps, portraits, or a small old-console game inside the game.
- **The sea.** A Modern game can have a sea with rolling waves that break on the beach, higher when the game says so, and whatever floats or swims can ride them.
- **Water that moves.** Stones, fish, rain and swimmers make rings and wakes on the water of a Modern game, and gusts run over it in patches.
- **Towns without a green tint.** A game can say how much of the land's green, straw or white the light from below carries, so stone streets keep their own colours.
- **The world costs less again.** Patterns on land and walls are looked up instead of worked out, and what faces away from the sun no longer asks for its shadow; nothing looks different.
- **Lamps throw shadows.** In a Modern game the lamps that matter most in a picture cast real shadows, moving ones too. Off unless a game asks for it, and it chooses how many.
- **Real glass.** Windows, bottles and lamps in a Modern game can be seen through and catch the sky, the sun and lamplight. Stains and lace may have soft edges.
- **Doorways to another place.** In a Modern game a doorway can show a place far away, and one can walk right into it.
- **Ready-packed pictures.** A Modern game can hand over pictures as the blocks a `.dds` file holds (BC1, BC3, BC7), with their smaller sizes: a quarter of the graphics memory or less, and nothing to work out while loading.
- **Streets full of lamps cost less.** Where many lamps hang together, each spot now asks only the few that really reach it.
- **Nothing is coloured twice.** A Modern game can have the card find out first what is in front (`Scene::depthFirst`), so what stands behind is never coloured. The picture stays exactly the same.
- **Reflections cost less.** Water is mirrored only in the part of the screen where it can be seen, instead of wherever a river's sheet lies, and what stands behind something in it is no longer coloured. The picture is the same.
- Turning off the soft shade in corners now saves its time too; before, it was worked out and not shown.
- Everything here is for Modern games on PC. PS2, Xbox and Classic projects are
  built as before.

## 2.29.4

- **The raytraced mirror reflects on PC, Xbox and PS3.** It showed only the sky there; now it shows the same balls, boxes, textured models and player as on the PS2, and so do screens fed from it. Seen on PC and in the PS3 emulator; built for Xbox but not tried on one, where a large reflection may cost frame rate. Build the game again to get it.

## 2.29.3

- **A city with streamed roads no longer crashes while driving.** When a piece of road behind the car was put away, it stayed on the list of things to draw. Found with the big-city example in the PS3 emulator and seen on PC as well; the same code runs on PS2 and Xbox. Build the game again to get the fix.

## 2.29.2

- **Worlds a game makes while it runs can be seen on PC, Xbox and PS3.** The ground, blocks and props of a *Runtime* procedural volume were there to stand on but never drawn. Seen on PC and in the PS3 emulator; built for Xbox but not tried on one. Build the game again to get it.
- **Large worlds with streamed roads build for PC and PS3** (the big-city example): one line meant only for the PS2's processor stopped the build. Not tried for Xbox.
- PS3: the stand-in picture of a raytraced mirror has the right colours.

## 2.29.1

- **Split screen works on PC, Xbox and PS3.** A two-player game drew both players' views on top of each other there; each now has its own half, as on the PS2. Seen on PC and in the PS3 emulator; built for Xbox but not tried on one. Scenes in the Modern look are not split yet. Build the game again to get it.

## 2.29.0

- **An experiment: games made in Omni can be built for the PlayStation 3**, with the open-source PSL1GHT kit: *Build > Build for PS3*, or `--build-ps3`, on Linux ([guide](https://github.com/Fett-Ohart/Omni-Engine/blob/main/docs/ps3-target.md)). The showcase and other examples run in the RPCS3 emulator with animation, sound and the controller. It has not been tried on a real console yet. PS2, Xbox and PC games are not affected.
- **Cars have their wheels again.** Since 2.27.0 a car whose wheels were stored in the compact form was drawn without them, on every platform. Build the game again to get the fix.

## 2.28.0

- **Sharp Enough is part of the Modern engine.** A PC game draws its 3D a little smaller while the graphics card is short of time and sharp again when there is room; menus and text always stay sharp. It acts within a few pictures and learns how heavy each kind of moment is. A game can give a heads-up before something heavy starts, so the picture is ready before the first slow moment, and it learns how much each kind needs ([guide](https://github.com/Fett-Ohart/Omni-Engine/blob/main/docs/pc-target.md)).
- **Shadows cost less.** Far shadows are drawn by turns instead of with every picture; nothing looks different.
- **The world costs the graphics card less.** Land, houses and water are coloured with much less work and look the same.
- **More than 60 pictures a second.** A Modern game may follow the screen's own rate, with a setting for screens with adaptive sync.
- **Real reflections.** In a Modern game a mirror shows the world in front of it, your own character included, and so does water: clear when it is still, broken up and blurry when it is wavy. Bronze and polished stone show it softly. A game can turn it down or off.
- **Seasons.** A Modern game can turn the year with four dials: fresh spring green with more flowers, autumn leaves, bare trees, and snow that lies on the ground and roofs but not under them.
- **Nights full of stars**, with up to two moons that wax and wane. Any number of lamps, each in its own colour, and crowds of any size.
- **Weather and moods.** Low fog, wet ground with puddles, wind with a direction, colour moods, help for colour-blind players, a blurred background and lens flare. All are off until a game turns them on.
- Everything here is for Modern games on PC. PS2, Xbox and Classic projects are built as before.

## 2.27.0

- **Conversations are built in, for PS2, Xbox and PC.** *Tools > Conversations* writes what a character says and what the player can answer, with **Try it** beside it. Pick one for an object in *Properties > Gameplay*, walk up and press USE. No script and no plugin is needed ([guide](https://github.com/Fett-Ohart/Omni-Engine/blob/main/docs/conversations.md)).
- **People remember.** Lines and answers can depend on saved values and World Facts, and change them: somebody greets you differently the second time, or sells you an apple for a coin.
- **Voice recordings.** Any line can carry a recording, and the character's mouth moves with it. Lines without one stay text.
- **Three flow nodes** (*Start Conversation*, *End Conversation*, *On Conversation Ended*), and a text form for writing conversations in any text editor.
- **A new example, conversations**: a small village with a shop, a gate that opens for an apple, and a boy who does not talk to strangers.
- Projects without conversations are built exactly as before.

## 2.26.1

- **Grime, injuries and a shower wash no longer slow a character down when memory is nearly full (PS2).** Overlays now take only the memory they need, and when memory runs short the engine frees just what is missing instead of throwing away all its recorded drawing and starting over. In the shower test (PCSX2) a 10,500-triangle hero went from 39 to 17 ms a frame with grime and injuries, and from 58 to 19 ms with blood running.
- **Washing grime off is drawn the fast way too**: 72 to 22 ms a frame in the same test. The wash line now fades by thinning the grime out instead of by a soft edge.

## 2.26.0

- **Plugins bring their own models, pictures and sounds.** A plugin for a PC game can put `.glb` models into a scene, with bones and moving parts, make them usable, draw its own pictures on the screen and play its own WAV sounds and music, all from its folder ([guide](https://github.com/Fett-Ohart/Omni-Engine/blob/main/docs/plugins-for-games.md#its-own-models-pictures-and-sounds)). The game's light falls on the models; the player walks through them.
- **A fifth ready-made plugin, *Treasures***: coins to pick up and chests that open, placed with one line of text each. It is in the *plugin-lab* example.
- *Conversations* also works for characters that another plugin brought. PS2 and Xbox games are not affected.

## 2.25.0

- **PC games can load plugins.** Put a folder in the game's `plugins` folder, turn it on, start the game: nothing is built again. A plugin is a few text files and a short Lua script; one that makes a mistake is turned off with a message, and the game goes on ([guide](https://github.com/Fett-Ohart/Omni-Engine/blob/main/docs/plugins-for-games.md)).
- **Four plugins to start with**: *Conversations* (people talk, you answer, they remember), *Cameras* (shots, glides and a photo mode), *Minds* (characters that patrol, notice, chase and flee) and a *Command window* for trying things while you play. Each is set up in a plain text file.
- **A new example, plugin-lab**: a small village square that runs on all four.
- To use plugins from a source checkout, run `setup.sh` / `setup.ps1` again: it fetches Lua. PS2 and Xbox games are not affected.

## 2.24.2

- **The engine is now called Omni Engine**, and its GitHub page moved to [Fett-Ohart/Omni-Engine](https://github.com/Fett-Ohart/Omni-Engine). Old links, downloads and update checks keep working.

## 2.24.1

- **Xbox games start again.** Since 2.23.0 an Xbox build stayed on a black screen when its sound started. PS2 and PC builds are not affected. Build the game again to get the fix.
- A fresh Xbox setup (`tools/xbox/setup.sh`) now builds the shader compiler it needs. Before, the first Xbox build stopped with an error.

## 2.24.0

- **The editor has its own look, and its name is Omni.** It opens in *Rune Paw*, deep teal with purple highlights, in a new easy to read font. *Storybook* (cream paper with leaf green) and *Ember* are new too, and the earlier themes are still there under *View > Theme*. If you never picked a theme, you move to Rune Paw once.
- **An opening when the editor starts**: the Rune Paw is stamped and its ring becomes the O of OMNI. Any key skips it; *Edit > Preferences > Appearance* turns it or its sound off.
- **Simpler top bar.** The Scene, Logic, Cinema and UI & HUD tabs sit in the middle, search is one magnifier, and the buttons down the left side have names.
- **A Plugins tab** in the top bar lists the project's script extensions and a finished PC game's plugins, with a switch for each ([guide](https://github.com/Fett-Ohart/Omni-Engine/blob/main/docs/plugins.md)).
- Updates, release notes and *Report an issue* now go to Omni's own GitHub page. Before, the update check looked at the original TyraX.
- Choices in a narrow panel no longer write over each other.

## 2.23.0

- **Choose an engine for each project: Classic or Modern.** Classic is everything as it was, and every existing project stays Classic. Modern adds a second way of drawing for PC games, on Vulkan: sun shadows, grass, water, night lamps, light per pixel. Pick it in the *New Project* window or under *Project > Preferences > Picture > Engine*. PS2 and Xbox builds are the same either way.
- **See the modern look while you edit (Linux).** In a Modern project the viewport can show the scene with it, next to *Editor* and *As PS2*, and **Walk around here** lets you walk through it. It needs a small extra program that you build yourself for now, see `docs/modern-view.md`.
- **The PC build no longer freezes when sound starts** on Linux desktops with PulseAudio or PipeWire.
- The editor shows its own name, TyraX Omni, and has its own icon.

## 2.22.0

- **The TyraX logo at power-on is now animated, with sound.** The old still logo is replaced by the TyraX Omni logo: a ring draws, three dots orbit in and lock into the O with a deep cinematic hit, and the letters fly out, over 4.1 s with fades. START or X skips it. It plays on PS2, PC and Xbox, and *Tools > Loading Screens > TyraX logo* still switches it off. See `docs/loading-screens.md`, "The TyraX logo".
- An animated studio logo with its sound now ships in `resources/boot-logo/studio-example/` as a worked example of an animated splash card, with the scripts that made both logos.

## 2.21.0

- **Grime, damage and running water no longer slow a character down on the PS2.** The overlays now ride the same vector-unit skinning as the body, so a hero with grime and damage went from 25-29 to about 10 ms a frame in PCSX2, and from 36-39 to about 10 ms while wet. Only the few seconds of a shower wash still use the old way. Water streaks now stay on the skin as he moves. See `docs/vu1-skinning.md`.
- Large character parts (over 12 000 corners) are now drawn from their recorded form every frame instead of being rebuilt.

## 2.20.0

- **Animated characters cost far less on the PS2.** The PS2's main CPU used to re-blend every corner of a moving character by its bones each frame. Now it only works out the bone positions and the vector unit that draws the character (VU1) does the blending on the way to the screen. A detailed 52-bone hero went from 22.4 to 12.4 ms a frame in PCSX2, and from 19.3 to 11.1 ms in a furnished corridor, with the same picture, for about 1.6 MB of RAM. Mirrors, camera feeds and portals showing the character get it too. Characters wearing skin overlays (grime, damage, water) keep the old path for now. Nothing changes on PC or Xbox. See `docs/vu1-skinning.md`.

## 2.19.0

- **Animated boot logos.** *Tools > Loading Screens* has a new **+ Animated splash** card next to *+ Splash image*: pick any frame of a numbered PNG sequence (`logo_0001.png`, `logo_0002.png`, ...) and the whole run becomes a splash that plays like a studio or engine intro, at its own aspect, on a background that matches it. Give it a sound in the inspector and the sound starts with the first frame. A logo of about 3.5 seconds at 30 fps costs around 300 KB on the disc and two or three small textures while it plays. See `docs/loading-screens.md`, "Animated splashes".
- **Splashes fade instead of cutting.** Every splash can fade in from black and out to black (new splashes default to a soft fade); the sound fades out with the picture. After the last splash the loading screen, and then the first scene, fade back in the same way, so the whole power-on reads as one sequence.
- **Skip with START or X.** A splash jumps to its fade out when the player presses START or X; switch *Skippable* off for one that must always play.
- `--make-flipbook <frame.png> <out.tflip> [--fps N]` bakes an animated splash from the command line.
- PC and Xbox (TyraX Omni): a texture that is freed and replaced in the same frame no longer shows the old picture.

## 2.18.0

Ground cover and cheaper distant scatter, ported into TyraX Omni from upstream TyraX's unmerged branch `dynamic-vegetation` (upstream 2.16.0-2.17.1). Projects are saved as format 148 (upstream's v130).

- **Grass that grows by itself.** In the *Terrain painting* window, the new *Ground cover* section switches on grass for the base terrain or for any painted layer. Cards grow wherever that surface shows, as dense as you set them, and follow the paint: paint the layer and the grass appears. The game draws them in a ring around the camera, and the ring's edge thins out card by card instead of ending in a line. A built-in grass tuft texture comes with it, or pick any material. The cards sway in the wind. Density is highest at your feet (up to 32 cards per square metre); *Far density* sets how many are left at the draw distance, and the ones left grow so the field stays covered. On the PS2 the grass is drawn by a dedicated VU1 program that also computes the fade and the thinning per card, and each 8 m block of grass is prepared once and replayed with a single DMA tag, so the main CPU does almost nothing for it. *Ground tint* recolours the ground under the grass towards the grass's own colour, so past the draw distance the field does not turn into a bald ring; it is computed when you build and costs nothing in the game. *Far cards* add a sparser ring of larger cards out to a far distance (48 m by default). *Near model* adds real 3D clumps at your feet that do not turn with the view - two crossed cards of the grass texture, or a small `.obj` of your own. *Push-away* parts the grass around players and vehicles. On a real PS2 an open field with all of it at 16 cards per square metre runs at 60 fps, and Deep Forest at 50 fps. Cards close to the eye thin out by their size and by how far they reach above the eye, so tall grass or a low camera never shows single blades blown up across the screen. The viewport shows the same grass the game draws. See `docs/ground-cover.md`.
- **Distant instanced copies are cheaper for the PS2's main CPU.** A scatter drawn *Instanced* used to pay the main CPU for every copy in view, every frame, near or far. Now once a whole cell of copies is far enough that every one of them shows its distant version, the game builds that cell into a few ordinary meshes once and draws those instead. The picture is the same; copies close to you and rows without a distant version are drawn as before. Measured on a PS2 in Deep Forest: 1.2 ms less main-CPU time per frame (12.9 to 11.7 ms), for about 1 MB of RAM. A frame that is waiting on the graphics side (VU1/GS) - like that same forest view with tall grass - does not get faster from it. See `docs/procedural-generation.md`, "Far cells".
- `--dump-vuframe --camera` prints where a captured frame's camera stood and looked, so a slow spot on the console becomes a fixture you can measure again.
- **PC and Xbox (TyraX Omni) draw ground cover too**: the grass program's per-card math runs on the CPU there. Both targets now also run the PS2's alpha test, so the clear part of a cutout texture (grass, foliage, grates, decals) no longer hides what is drawn behind it. See `docs/ground-cover.md`, "PC and Xbox".
- Ground cover reuses unchanged blocks while walking and sends shorter card batches where the fade permits. Custom near models share their texture coordinates and retain their geometry while a player or car stands still.

## 2.17.0

The road network: roads that meet, grow kerbs, pavements and furniture, carry traffic and get wet. Ported into TyraX Omni from upstream TyraX pull request #285. Projects are saved as format 147 (the road features use formats 133-147); every new key is optional, so older projects open unchanged.

- **Road nodes.** Wherever roads meet - a crossing at any angle, a road ending on another (a T or a fork), two ends at one spot (a corner) - they form one junction with rounded corners, cut along the terrain's own grid where the ground is not flat. Two roads joined in line with different widths taper into each other. Junctions are painted: the edge line runs round the corners, stop lines mark where a road gives way, and zebras are optional (**Markings** in a road's Properties).
- **Draw road** (`8`, the tool palette, or *Scene > Add > Gameplay > Road*: a new road is always drawn): click the road out on the ground and it snaps to other roads' ends and centre lines and to 15-degree steps, so the T's, crossings and corners come out right. Presets set the whole look (City street, Avenue with tram, Boulevard, Country road, Dirt track, Railway, Highway, Alley, or your own). Dragging a road's end onto another road snaps it there too. `--draw-road` does the same from the command line.
- **Kerbs and pavements** along road edges and round the junction corners. Kerb tops are solid: players walk up onto them.
- **Railways and tram streets** (a road's **Kind**): ballast, sleepers and rails, one or two tracks, level crossings where they cross a road.
- **Bridges and overpasses**: a road marked **Bridge** runs through each point's height instead of hugging the ground, with parapets, piers and abutments that collide. Raise a point with its height handle in the viewport.
- **Road details**: manholes, gullies, repair patches, cracks and oil stains scattered along a road.
- **Street furniture** generated from the roads: lamps, trees, bollards, signs at the stop lines and traffic lights at three- and four-way junctions. A car going fast enough knocks a lamp, sign, bollard or signal pole over, Need for Speed style, and the **On Prop Broken** node hears it.
- **Road traffic** (*Project > Preferences > World > Roads and traffic*): AI cars drive the lanes by themselves, stop at the lines, give way, obey working traffic lights, change lanes and light up at night. A junction's **Control** picks traffic lights, stop signs or neither. **On Red Light Run** catches the player. *View > Lanes* draws the lane graph; `--road-lanes` checks it.
- **Weather and lit street lamps** (*Scene > Scene Preferences*): rain darkens the asphalt and brings puddles; at night the lamps light pools on the street, with halos and reflections streaking across the wet road, and every lit car leaves its own. **Set Weather** changes it at runtime, Live Logic included.
- **Road streaming** for big maps: only the roads near the camera are built (*Road stream radius*), and their baked data is read from `bin/roadfile/roads.bin` piece by piece instead of sitting in the ELF. The Big City example is a 1.4 km city of streamed districts.
- **Shared model geometry**: every placed copy of an imported model draws one shared mesh under its own matrix instead of a copy of its own (*Preferences > Graphics > Share model geometry between instances*, on by default), which keeps a big scene in EE RAM.
- **A road's Properties show the road.** Four tabs instead of one long column: *Road* (Kind as three tiles, a cross-section whose edges you drag to set the width, the lanes its generated texture paints, the surface and junction materials as thumbnails, Priority and Markings as one-click choices, the bridge's deck profile with a handle per point), *Edges* (an edge drawing with draggable pavement and kerb handles, Kerbs and Pavement cards, wear as four tiles plus Shuffle), *Furniture* (a plan of the first 60 m with every lamp and tree on it, one card per line, junction signs and lights, the Breakable chips) and *Junctions* (this road's junctions, a click selects one). A railway gets *Track* with gauge and track choices and *Crossings*. The preset card on top says how many fields differ from the preset the road is closest to, with **Revert** and **Save as preset...**. Every field and `.tyra` key is the same as before.
- **Faster on the PS2.** Buildings on a streaming layer now count as static colliders for the cars, so Big City's vehicle update dropped from 3.8-7 ms to 1.8 ms a frame and the city holds 60 FPS where it ran at 30. The Motor District now runs three traffic cars instead of six: six cost 1.4 ms of EE time a frame and 3.1 MB of the console's 32 MB.
- Big City opens in the editor about four times faster: its roads were planned twice on open, and the kerb planner checked every road for every point.
- Traffic cars far from the camera turn smoothly through bends instead of snapping a few degrees at a time.
- Big City no longer corrupts memory while you drive: the road-table read buffers ended mid cache line, so a read could overwrite its neighbour (the likely cause of the crash after a few minutes of driving) and come back with a bad checksum.
- "ROAD DATA READ ERROR" no longer shows for a road-table read that a retry fixes; it shows only when an item is given up, and only in a debug build (a release build logs it).
- *Scene > Add > Gameplay > Road* starts the Draw road tool instead of dropping a short straight road.
- Road paint is less cartoonish: lane lines and junction paint cover the asphalt at 78%, so its grain and tone show through. Regenerate a road texture (Tools > Road Texture Generator) to get it on an existing one; junction paint updates on the next build.
- **Road Texture Generator** (*Tools*): asphalt, setts, gravel, dirt, paving slabs, pavers, rail ballast and lane markings, with wear, grime and cracks, baked into `res/materials/roads`. A new road in a new project starts textured.
- The `run.sh` / `run.ps1` launchers of new projects close only the PCSX2 running that project, not every one on the machine.
- **PC and Xbox:** rain and other billboard sprites draw (they need VU1 on the PS2; the PC and Xbox build the quads themselves). The rainy vehicle playground on PC now matches PCSX2 instead of a white screen.
- **PC:** a game no longer crashes now and then as it closes (the sound device kept running while the program shut down).
- **Wet surfaces on any material** (TyraX Omni): mark a material `# tyra-wet [dark] [dryShine]` in its `.mtl`, or switch on *Material Editor > Wet surface > Gets wet*, and in the game it darkens with the weather's wetness and its reflection grows from its dry share to full strength - shower tiles, a bath, a courtyard. Not only roads any more. *Set Weather* gains **Wet**: surfaces soak with no rain falling, and dry slowly after the next Set Weather. Costs one extra draw of each wet part while wet, nothing while dry.

## 2.16.1

- **Exporting a disc image no longer collides with another export.** The export wrote two helper files under fixed names in your temp folder, so a second editor exporting at the same time - or the *Disc Layout* window refreshing during an export - could put the wrong file map on the disc, and the game then booted with no assets. Both are now built in memory.
- **A disc whose file map cannot be read says so.** The game prints a line on the console instead of silently starting without its assets, and tries the read again first.
- **The disc file map uses less memory on the console** and loads before the audio threads start.
- **Title ID:** *Suggest* only appears while the field is empty, so one click cannot move an existing save folder. The save folder follows the region of a Sony-style prefix (`BESLES-...` for `SLES`, `BISLPS-...` for Japanese codes), and the field no longer carries half-typed text from one project to another.
- **The `.iso` file name** keeps only the project name's own characters, so a project name with `/` or `..` cannot write the image outside the project folder.
- **Exporting no longer crashes** when the project's ELF is not a file inside `bin/` (a project name with `..` in it, or one starting with a dot); it stops with a message instead.

## 2.16.0

- **Exported PS2 ISOs work again.** A disc made with *Project > Export PS2 ISO* booted, but the game came up without most of its models, textures and materials. The PS2's own CD driver only looks at the first ~40 files of a folder, and a project's asset folders hold far more than that. The export now stores files under short names in small folders and writes a map the game reads at start-up, so nothing changes in your project or your code. The export also refuses to write an image the console could not read. Rebuild the game before exporting, so it knows how to read the map. See `docs/disc-image.md`.
- **Title ID.** *Project Preferences > Build & debug > Title ID* gives the game a product code shaped like a retail one (`TYRA_141.83`). The exported disc boots a file of that name, like a retail disc, PCSX2 and Open PS2 Loader use it for per-game settings, memory cards and covers, and the memory card save folder is named after it (`BATYRA-14183`), so renaming the project no longer moves the saves. New projects get one automatically. Existing projects keep their current boot name and save folder until you set one. Without a title ID, a long project name is shortened to fit the console's 8.3 file names.
- **Tidier Player panel.** The walk, run and sprint speed fields are the same width again (an explicit Run speed used to shrink its field next to an invisible Auto button); right-click an explicit tier and choose *Back to auto* to clear it. "Can jump" no longer wraps, the player-slot and controls notes are one line, and the long tooltips there are a sentence or two.
- **`--export-iso <projectDir>`** writes the disc image from the command line.
- **The first build after updating the editor is always a full rebuild.** A normal build could keep game code compiled by the previous editor, so a fix shipped in the update did not reach the game until you chose Rebuild. The editor now notices that it changed version since the project's last build and rebuilds everything once, saying so in the log. See `docs/native-toolchain.md`.
- **Noclip and first-person players use their configured speeds again.** The Player's walk, run and sprint speeds were only loaded in third person, so a noclip camera or a walking FPP player moved at the default speed until a Live Link edit changed it (#318). Rebuild the game to pick it up. A Player left at the default speeds moves exactly as before; every example with a walking first-person Player is set to the speeds it has actually been moving at (walk 0.1, sprint 0.18), so none of them suddenly runs or crawls. A project of your own that set custom speeds for a first-person or noclip Player will now move at those speeds - check it feels right.

## 2.15.0

- **Remote Pad on a real PS2 no longer costs the game frames.** A debug game deployed over ps2link used to read the Remote Pad state as a file from your PC every 4th frame, and the console waited for each of those network round trips. Now the console's I/O processor receives the state from the editor over the network and leaves it in memory, so the game reads it for free every frame, and the pad also answers sooner. PCSX2 is unchanged. See `docs/devlink.md` for details.
- **The Live Debugger on a real PS2 goes through the I/O processor too.** Breakpoints, pause/step, watches and the Stats page used to cost the console a network round trip every 25 frames, and the panel updated twice a second. Now commands and reports travel as network packets the I/O processor handles, so the game pays almost nothing and reports as often as it does in PCSX2. Nothing to set up: it happens whenever the run target is PS2.
- **Every other live tool on a real PS2 too:** Live Link, Live Logic, texture hot reload and the time machine now reach a console game the same way, so editing the scene, patching a graph or rewinding no longer costs the game network waits every 25 frames. The game's log lines arrive the same way, in the editor and in `--run-ps2`.
- **Capturing the screen of a real PS2 no longer freezes the game for seconds.** *Debugger > Screen > Capture frame* used to stop the console for about three seconds while the picture was written to your PC. Now the game only pauses to read the picture out of video memory, and the I/O processor sends it while the game keeps running. Measured on a PS2 at 512x512: a 34 ms pause, and the picture is in the panel about a second and a half later. If part of it gets lost on the network, the editor asks again by itself. The VU1 packet capture and the render-cost report travel the same way.
- **Live preview of the game's screen, real PS2 included.** *Debugger > Screen > Live preview* shows a small moving picture of what the game is drawing - about 20 pictures a second from a console, at about a millisecond of the game's time each. Useful when the console is not next to you, or its TV is not. It is a preview (a quarter of the resolution); *Capture frame* still takes the full picture.
- **The Live Debugger no longer slows a PS2 game down while attached.** An attached debugger used to cost the game about a millisecond every frame on a console (two short sleeps that guarded against a hang). With the debugger's traffic now going through the I/O processor the guard is no longer needed there, so attaching leaves the frame time alone.
- **Play the game on the console from the editor with an Xbox controller.** Plug a controller into the PC, open *Debugger > Screen*, click the live picture and the controller drives the running game - on a real PS2 or in PCSX2; Esc lets go. The picture can be popped out into its own window and made fullscreen (F11), so the console does not need a TV next to you. Dead zone, trigger threshold, which pad it drives, when its input is sent and what every button sends (a full mapping, on a drawing of the pad) are under *Preferences > Running games > Controller*.
- **See the geometry of a whole frame.** *Debugger > VU memory > Frame > Capture frame geometry* draws every triangle the game sent in one frame as a wireframe over a picture of the scene, one colour per draw batch, with the count of triangles that never reach the screen. Click a batch to isolate it. It works on a real PS2 as well. The single-packet view is still there (*Packet*), and now decodes geometry it used to miss.
- **`--capture-frame` and `--profile-frame` work against a real PS2 again.** Since the Live Debugger moved to the I/O processor, a command written from a shell never reached a console game. The process that deployed the game now forwards it, so both commands work as they do in PCSX2 - about two seconds per picture.
- **The editor now knows when a game on a PS2 has crashed or frozen.** The console's I/O processor keeps running when the main CPU dies and tells the editor: "the console's IOP reports the game silent for N s - it crashed or hung". Before, a frozen game and a console that dropped off the network looked the same.
- **A null or wild pointer on a real PS2 now gets a crash report.** With the EE crash handler on (debug builds), the most common crash there is - touching memory through a null or garbage pointer - used to skip the handler entirely: no `bin/crash.txt`, no TYRAX screen, only ps2link's register dump. It is now reported like every other crash, and the console log says `TYRAX EE CRASH` the moment it happens. Crash backtraces also stop listing stack addresses as code. See `docs/devkit.md`, "A null pointer is reported too".
## 2.18.1

- Small VU1-decoded procedural meshes can share a VIF1 submission. The
  renderer reuses their cull commands within the existing EE cache budget.

## 2.18.0

- Eligible quantized procedural meshes now unpack on VU1. The renderer keeps
  bounded EE decoding for unsupported draws and removes the experimental
  masked VIF route for 32-bit packed meshes.

## 2.17.0

- Added opt-in 16-bit positions and UVs with 8-bit RGB for generated
  procedural meshes. The runtime decodes one draw slice at a time. Packed
  32-bit meshes now use that bounded path by default as well.

## 2.16.0

- Procedural triangle-list chunks can store packed vertex streams in EE RAM.
  TyraX2 sends those streams directly through VIF, which restores constant
  vertex components on the way into VU1.

## 2.15.0

- Runtime spawns check live EE memory before taking a slot. Streamed layers wait when memory is tight and resume after memory is released. The TyraX2 renderer gives up optional baked draw streams under pressure, and procedural mesh chunks reserve less vertex storage.

## 2.14.0

- Faster drawing while driving on the PS2: terrain tiles next to a ground shadow, and other scenery that used to be worked out from scratch every frame, are now drawn the fast way. Measured on a PS2 in the crate-field crash drive: about 0.47 ms less work a frame, and 9 instead of 17 objects a frame taking the slow path. Rebuild games to use it.

## 2.13.1

- Fixed a rare case where a clamped texture on an object at the edge of the screen could be drawn as if it repeated (only right after another object with the same clamped texture). Introduced in 2.13.0.

## 2.13.0

- The crate-field drive now holds 60 fps on a PS2: objects cut by the edge of the screen are drawn faster. Each one remembers how its pieces are laid out and how it was sent last time, and all of a frame's such objects are sorted into seen, cut and hidden pieces by one short loop. Measured on a PS2: 0 dropped frames in 4 runs of the recorded crash drive through the crates (2.12 dropped one to four), and an object cut by the screen edge costs about a third less. Rebuild games to use it.

## 2.12.1

- Fewer dropped frames while driving fast over terrain on the PS2: a terrain tile whose detail changes is now rebuilt over a few frames, ahead of the camera, instead of in one go. A frame spends at most about 0.7 ms on it, and the old tile stays on screen until the new one is complete, so nothing appears half-built. A missing tile in view, or a stale one under the camera, is still finished at once. Rebuild games to use it.

## 2.12.0

- Faster drawing of static scenery on the PS2: an object the renderer has drawn before remembers what it worked out for it last time (where it is on screen, its texture, its light, its fog) and only works out again what really changed since, and all such objects of a frame are drawn by one short, tight loop. Measured in the Motor District on a PS2: 1.7-1.8 ms less work a frame with the car parked and about 0.4 ms less while driving. Rebuild games to use it.

## 2.11.3

- Physics bodies resting on the ground cost less on the PS2: a crate lying still keeps its contacts with the terrain from the last frame instead of colliding with the world again, as long as it has not moved closer to any decision that could change them, and an awake body keeps its collision box while it drifts by less than a few centimetres. 72 awake crates: physics 7.57 -> 5.44 ms a frame together with 2.11.2, with the same number of contacts. A body touching a static object, a collision mesh or a portal works exactly as before. Rebuild games to use it.

## 2.11.2

- Awake physics bodies cost less on the PS2: each body remembers which other bodies it could touch and keeps that list while it stays within a few centimetres of where the list was made, instead of rebuilding a body grid and searching the scene for every awake body every frame. 72 awake crates: the body-pair stage 1.21 -> 0.26 ms, physics 7.26 -> 6.31 ms a frame, with exactly the same contacts. Rebuild games to use it.

## 2.11.1

- Awake physics bodies cost less on the PS2: the solver now handles each group of touching bodies from start to finish while its contacts are still in the console's small data cache, instead of building every contact first and then reading the whole list four more times. 72 awake crates: physics 7.76 -> 7.24 ms a frame, with exactly the same results.
- The two-players and showcase examples build for NTSC (60 Hz) on every console, like vehicle-playground. On a PAL console they ran at 50 Hz.

## 2.11.0

- Faster draw submission on the PS2: the renderer now records a frame's draws and submits them in long runs instead of one by one between the game's own code, so neither evicts the other from the console's small caches. Measured on a PS2: 0.5-0.6 ms less work a frame and about a third fewer missed frames in the Vehicle Playground crate-field drive; 0.45 ms off the 95th-percentile frame in the Motor District. The plan behind it, and the next steps, are in `docs/dod-submission.md`.
- Physics avoids unnecessary collision tests with spatial body filtering, cached static-world queries and shared SAT/CCD projections. Mesh collision uses a baked 3D BVH, with runtime fallback for older resources. Dense contacts and vehicle pushes no longer silently stop at fixed global limits. Physical PS2 comparisons show gains in dense scenes; this does not guarantee 60 FPS for large piles. Rebuild games to use the updated runtime.
- Physics bodies placed at rest start asleep, so a scene no longer runs at 30 FPS for the first seconds after loading. Sleeping bodies join static batches until they first move.
- Stacked boxes stay standing: box-on-box contacts use the clipped face patch instead of corners. The solver warm-starts from the previous frame's impulses with 4 + 2 passes, friction runs along two fixed tangents, and passes run island by island.
- Moving bodies no longer recompute their rotation's sines and cosines for every use. New physics bodies sleep after 1 s of rest (was 3 s); existing ones keep their value.
- A hard car-on-car crash costs much less in the frame of the hit (16.7 ms of damage work on a PS2 is now 6.4 ms): the undamaged body is captured before the first hit, two cars dent in consecutive frames, and the dent pass is cheaper. The renderer then re-bakes only the parts of a body a dent touched (~2 ms instead of ~7-11 ms per dented car). A car the camera closes in on has its full detail and shine prepared ahead, so the hit no longer drops a 50 ms frame, and a baked mesh whose vertex data changed is refreshed by copying instead of rebuilt (a car's shine re-shade ~1 ms instead of ~2.3 ms).
- Physics bodies lying still no longer cost a solver step: a body resting alone on the ground is held until something touches or moves it, so 82 awake crates on a PS2 run at 60 FPS instead of 30 (physics 7.6 -> 0.3 ms). Physics bookkeeping no longer grows with the bodies in the scene (one body moving among 81 sleepers: 1.1 -> 0.5 ms), and a body that falls asleep again rejoins its static batch instead of drawing on its own for the rest of the scene.
- Driving through physics props no longer drops frames on a PS2: a body leaving or rejoining a static batch no longer stalls the frame on the GPU, and only that body's part of the batch is rewritten instead of re-baking every member. Physics bodies are prepared for moving ahead of time. A car ploughing through a crate field lost 15-16 frames in 1 000 and now loses none; knocking down a crate pyramid and tower went from 32-36 to 3-4. A batch that changed is rebuilt and baked before the frame records, so those frames do ~1.5 ms less work; the chase camera no longer stops at crates in flight, which pulled it into the car's body, so that test now loses 1 frame in 1 000. The first skid mark of a slide no longer bakes the whole skid pool (2.5 -> 0.25 ms in the frame of a hit). Physics bodies now batch apart from static props, at most 12 to a batch, so a crate knocked out of a batch re-bakes a dozen boxes instead of everything around it (2.2 -> 0.8 ms): a car driving through 129 crates lost 27-37 frames in 1 000 and now loses 8. Sleeping bodies cost a little more to draw (~0.4 ms for 129 crates in view). Terrain detail rebuilds now happen before the frame is recorded, baked there, and only when a tile's own mesh changes (a quarter fewer): the same drive lost 11-15 frames in 1 000 to them and now loses 8. A car closing in on a parked one prepares its full detail one piece a frame instead of all at once (6.9 -> 3.9 ms at most), and a game that baked ahead in its very first frame no longer crashes at boot on a PS2.
- **Draw instanced** (*Properties > Performance*, models): every object of a model that turns it on shares one copy of the model in console RAM and is drawn as a matrix, instead of keeping its own geometry. 187 more props and buildings that crashed a PS2 at load (out of memory) now leave 8.15 MB free. Lit by sun and ambient only; applies only to objects that could batch. Projects are saved as format 128.
- Physics bookkeeping per frame no longer walks every object of the scene, only the ones that can have moved (awake bodies, objects that are not provably static, recent movers, and a sixteenth of the rest as a safety net): in a 366-crate stress scene the walk went from 0.78 to 0.24 ms of a crash frame and lost frames from 153 to 117 in 1 000. A physics body that has nearly stopped and is out of sight now falls asleep after 0.2 s instead of its Sleep after: after a crate-field crash ~14 bodies stay awake instead of ~20 and lost frames went from 68-79 to 51-56 in 1 000. Nothing changes for bodies in view. A physics body waking or falling asleep no longer rebuilds the collision grid over every object of the scene: in a crate-field crash the rebuild ran in 6 frames of 270 instead of ~50 (~1.3 ms each).
- A hard car-on-car crash no longer drops frames on a PS2 (4-5 before, debug build): flying debris is drawn through its own matrix instead of a batch rewritten every frame and takes off two frames after the hit, the second car's loose pieces come off with its dent instead of a frame earlier, the renderer copies a short burst of changes instead of re-packing the bodies every frame, paint maps are built before the hit and a hit car's paint holds still for 0.2 s, and the crash's debug log is one line per car, half a second later.
- Fading skid marks no longer re-upload every frame: after a crash they cost ~0.3 ms a frame on a PS2 instead of ~1 ms.
- **Lite shine on other vehicles** (*Preferences > Graphics*, off by default): cars you are not driving reflect only on the panels that face the sky (roof, bonnet, boot, front and rear glass), with a steady sheen instead of the rim and highlight that follow the camera. On a PS2 a car-on-car crash then misses about 15% fewer frames. Re-import is not needed: the next build re-bakes the cars. Projects are saved as format 127.
- A vehicle turned around with the rotate gizmo no longer starts the game (or the editor's test drive) facing the other way: its heading now comes from where the body points, not from the Y angle alone.
## 2.16.0

- A cyberpunk set in the Character Generator: Neon tech top, Strap cargos, Tech boots, a **Clear PVC jacket** and a **Neon visor**. Clear items are see-through on the PS2: the game draws them blended over the clothes underneath.
- Character Creator: switching bodies uses much less memory (the file is parsed as it is read, hidden options release their buffers, and when memory is short the old body is freed first). A creator hero with many heavy options can still run out of memory while cycling bodies.

## 2.15.0

- All six Character Generator hairstyles (side crop, choppy pixie, rain bob, curtain shag, tide knot, low ponytail) are remodelled like the layered lob: layered hair cards with a real strand texture, a crown whorl, a bun coiled from the head and a ponytail that swings. Recipes keep their ids and get the new hair. The earlier versions stay in the Hair tab as "(old)".

## 2.14.0

- New hairstyle: **Layered lob**, a chin-to-collarbone cut with a deep side part and a fringe swept across the forehead. It is modelled from layered hair cards with a strand texture rendered from real hair, at all three detail levels, and takes any hair colour and both studio hats.

## 2.13.0

- Hair keeps its shape when fitting to the head, with opaque scalp coverage beneath loose strands and gentler secondary motion. Adds Choppy pixie, Curtain shag and Low ponytail at all three detail levels.

## 2.12.0

- Choose Classic, Freckled, Defined or Weathered face textures in the Character Generator. Bare Man and Woman presets provide a starting body. The wardrobe adds a ribbed top, button cardigan, A-line skirt and moss dress.

## 2.11.0

- The Character Generator builds custom torsos, arms and legs for both body presets at all three detail levels. Existing sliders, hairstyles, clothing and animations fit the new mesh.

## 2.10.0

- **Batch grouping cell** (Preferences > Static object batching). The width of the grid static batches are grouped in is now a project setting; *auto* keeps the cell every project used so far. A smaller cell merges fewer sparse props but leaves fewer batches crossing the edge of the screen, which cost the PS2 about 1.7 times a whole batch. Measured on a PS2: in a copy of the Vehicle Playground with a 129-crate field, 48 instead of 80 leaves 11 instead of 13.5 crossing batches a frame and takes 0.15-0.2 ms off draw submission; in the shipped Motor District it is neutral to slightly worse (p95 +0.2-0.5 ms), so the example keeps *auto*. See `docs/static-batching.md`, "The grouping cell".
- Objects, static batches and road chunks that cross the edge of the screen cost the PS2 about 7 µs less each a frame (about 0.1 ms a frame in the Vehicle Playground crate-field drive). `docs/stapip-bag-cost.md` also measures what one draw costs the console, and why.

## 2.9.0

- **`tyrax::raycastCamera`.** A script raycast that always starts at the active camera: a cutscene's or `setCamera`'s eye while one owns the view, the player's camera (first-person eye, third-person boom) otherwise. Aim it at a point or an object; by default it stops at the target, so `hit` tells you something solid stands between the camera and it, and `hit.object == target` that the camera sees the object first. `tyrax::cameraPosition(ctx)` returns that origin. See `docs/script-api.md`.

## 2.8.0

- **Script debugger.** Stop the game on a line of a C++ script, step through it, read and change its locals and fields, from VS Code (F5) or any GDB. Open the project in VS Code and press F5: an open editor switches the debugger on, builds and runs the game, and with no editor open F5 does it headless (it asks before turning the debugger on). Change a script and press F5 again: it saves, rebuilds and restarts the game before attaching. The run button at the top right of a script does the same, in place of the C/C++ extension's "build and debug active file". Saving changed code while debugging shows that the game runs older code, and Restart rebuilds and starts it again. The editor checks that the game it serves is the build it has: a different game on PCSX2's PINE slot, or an old build still running, is named instead of debugged. *Build > Debug Scripts in VS Code* does the same from the editor, and the switch sits with the other live tools in Preferences. A **GDB** chip in the toolbar shows when it is ready, attached or stopped. It works in a stock PCSX2: the game carries a small breakpoint handler and the editor talks to it through PCSX2's PINE socket. Debug builds only; your scripts compile unoptimised while it is on so lines and variables match the source, and a release build carries none of it. Stepping is fast: a step over a line (F10) takes about a tenth of a second. New CLI: `--debug-run` (build, run, serve) and `--debug-serve` (serve a game you launched). See `docs/script-debugger.md`.
- **The VS Code extension is now "TyraX"** (`doctorspider.tyrax`, version 0.5.0), published on the Visual Studio Marketplace by every release that bumps its version. It adds the `tyrax` debug type and a *TyraX: Debug Game in PCSX2* command. The editor replaces the old `tyrax.tyrax-flownode` install, no longer reinstalls an up-to-date or newer copy every session, and finds VS Code when `code` is not on PATH (a fresh macOS install). The previous package was missing the menu-stylesheet language; this one has every language.
- Fixed the editor's ELF reader looking up symbol names in the wrong section, so no symbol was ever found by name.
- Fixed a project that owns a `script.hpp` from before the script API no longer compiling once a graph used Play Sound, Raycast, Random, events or Call Script. The graphs fall back to their own implementations there.
- Fixed `double`, `short`, `long` and `unsigned` public fields failing to compile.
- Detaching a script now keeps its field values; attaching it back restores them. Values kept from a detached script no longer load sounds or create events.

## 2.7.0

- **Script cookbook.** `docs/script-cookbook.md` has a short working example for every script API helper, every kind of public field and every callback. The new **script-cookbook** example is the same material as a level you can walk through, one station per topic, each configured through public fields in Properties.
- Scripts that move objects every frame are fast now. Moving an object from a script puts it on the cheap per-object matrix path instead of rebuilding its mesh every frame: the cookbook level went from 12.5 to 50 FPS in PCSX2. Setting the colour or scale an object already has costs nothing.
- An event typed into a script's event field in Properties now exists like one a graph names, and a sound picked in a sound field loads with the object's scene.
- **Redesigned script panels.** *Properties > Scripts* shows each attached script as a card that folds, with the class's file and line, its description (the comment above the class), how many fields this object sets, and buttons to open the class in VS Code, show it on the *Scripts* page, reset all fields or detach it. A set field is marked with a dot and a reset arrow.
- **Add script** (`Ctrl+Shift+A`) replaces the attach combo with a searchable picker: filter by name, description or file, narrow to one extension or to the scripts this scene uses, see each class's fields before attaching, and attach with `Enter`.
- The **Scripts** page folds into Object scripts, Global scripts, Flow graphs, VU programs and Extensions, with filter chips and an *Unused* filter. Clicking an object under a class now selects it and frames it in the viewport instead of opening its (usually empty) flow graph, and a class name opens its file at the class.
- Fixed a debug-build assert when the Debugger's watch table hid its Kind column in a narrow dock.
- **Redesigned New Script.** It says what you are making: *Object script* (attached to objects, one copy each) or *Global script* (one for the whole game, every frame, every scene), as cards, with the file and class the name makes and the first lines of the stub. VU1 programs and VU0 kernels sit behind a *Vector unit programs* fold, since they are not game logic. The button names what it makes (*Create object script*, *Create and attach* from Properties), and *Open in VS Code* opens the new file. The *Scripts* page has *New global script...* under its Global scripts section.
- **One scripting example.** **script-framework** is merged into **script-cookbook** as row G, "Script extensions": the Essentials extension (spinner, bobbers, follower, coins, a door that a graph opens with *Call Script*) and **Checkpoints**, an extension written in the project as a how-to: a `Checkpoint` script configured through fields and a *Checkpoints Done* flow node whose C++ reads the script's state. The README walks through building it. The cookbook's ground is now 80 x 160, so rows F and G stand on it.
- The **script-demo** example is removed; the README and the start page point to **showcase** to start, and to **script-cookbook** for scripts.

## 2.6.0

- **Script extensions.** A folder under `src/extensions/` holding scripts, helpers and custom flow nodes, with an `extension.json`, moves between projects as a copy and builds with no setup. *Project > Scripts > Extensions* lists them and can create a new one, install one from a folder, or remove one; the CLI has `--new-extension`, `--install-extension` and `--list-extensions`. Portable code writes `TYRAX_NAMESPACE_BEGIN` / `TYRAX_NAMESPACE_END` instead of the project's namespace, and a custom node can name its own C++ header with `include =`. See `docs/script-extensions.md`.
- **Essentials**, the first extension, ships in `extensions/essentials`: Rotator, Bobber, Follower, LookAtPlayer, ProximityTrigger, AreaRelay, Collectible, SwingDoor and Spawner, each configured through public fields, plus a *Player Near* flow node.
- New example **script-framework**: Essentials on a small course, configured per object, with a door that a flow graph opens through *Call Script*.

## 2.5.0

- **More object-script callbacks.** `onEvent` (any script's `tyrax::sendEvent` or a graph's *Send Event*), `onPlayerEnter` and `onPlayerExit` on Area objects, `onAnimationFinished`, `onActivated` and `onDeactivated` when a streaming layer unloads or loads the object, `onLateUpdate` after every script's update, and `onSceneEnd` before the scene is left.
- **Scripts can find each other.** `tyrax::getScript<Door>(object)`, `tyrax::findScript<GameManager>()` and `tyrax::findScripts<Enemy>(...)`. `onStart` now runs once every script of the scene exists, so these work there too.
- **Flow graphs can call scripts.** Register a method with `TYRA_SCRIPT_METHOD(Door, open);` and the new **Call Script** node (under *Events*) lists `Door.open` and runs it on the target object's script.

## 2.4.0

- **Public script fields.** Mark a member of an object script with `[[tyra::prop]]` and it appears under the script in *Properties > Scripts*. Every object the script is attached to can set its own value: numbers with sliders, checkboxes, choices, vectors, colours, text, another object of the scene, or a sound, event, scene, input action, save value, prefab, HUD item, sequence or menu from your project. The values are written in before `onStart`, and a field you leave alone keeps the default from your code. Options: `min`, `max`, `tooltip`, `header`, `options = "A|B|C"` and `color`. See `docs/script-api.md`. Projects are saved as format 125.

## 2.3.0

- **Script API.** Scripts get a C++ library, `tyrax::`, that does everything the flow-graph nodes do, plus the helpers a programmer expects. An object script's own object is now `object`, so `object.moveBy(...)`, `object.lookAt(...)` and `object.playAnimation(...)` set the rebuild and wake-up flags for you. Also included: raycasts against the real, rotated collision boxes (`tyrax::raycast`) and the Raycast node's "what am I looking at" (`tyrax::raycastFromPlayer`), `findNearest`, `overlapSphere`, `lineOfSight`, sounds and music, camera shake and fades, the HUD, save values, World Facts, scene switching, layers, sequences and prefabs, input through the Input Map's actions, vectors, easing curves, random numbers, timers and cooldowns. See `docs/script-api.md`.
- **Your project's names as typed constants.** `tyrax::Sounds::Door`, `tyrax::Scenes::Level2`, `tyrax::Objects::Main::Gate`, `tyrax::Actions::Jump` and so on are generated from the project: a typo is a compile error and VS Code lists what exists.
- **Scripts and flow graphs share events, voices and randomness.** `tyrax::sendEvent(tyrax::Events::Alarm)` fires a graph's *On Event*, and a graph's *Send Event* reaches scripts. Naming an event in a script creates it. Scripts and graphs also share one sound priority table and one random sequence, so they no longer compete for voices. Sound effects a script plays stay loaded.
- New scripts start from a stub that shows the API.

## 2.2.0

- **Choose your game's C++ standard.** *Project > Preferences > Build & debug > Advanced > Compiler* switches between C++17, C++20 and C++23. C++20 is the default, also for existing projects, which used to compile as C++17. VS Code IntelliSense follows the same choice. C++23 needs the native toolchain or the from-source Docker image.
- **Extra compiler and linker flags.** The same page takes flags appended to your game's compile and link commands, after the engine's own, so `-O2` or `-Wextra` take effect. For anything more, such as per-profile flags, extra libraries or your own rules, add a `user.mk` to the project root: the editor never touches it and the build includes it. Changing either rebuilds the game. Projects are saved as format 124.

## 2.1.1

- The release notes on GitHub, and in the editor's update dialog, are now this changelog's entry for the version instead of a bare "Full Changelog" link.

## 2.1.0

- **Point-sampled textures.** *Preferences > Graphics > Texture filtering* chooses how the PS2 samples your textures: **Smooth** (the PS2 look), **Pixel** (crisp texels, the PS1 look) or **Pixel close-up** (crisp up close, smooth in the distance, so far walls do not shimmer). Any texture can override it in the Asset Browser, and every model and material using that texture follows. The viewport shows the same look; its view menu can also show everything smooth or everything pixel without touching the project. Texture atlas pages can mix pixel and smooth textures, so it costs no VRAM. Lightmaps, terrain, the sky and particles stay smooth. Projects are saved as format 123.
- The `texture-atlas` example is now **texture-atlas-filtering**: the same thirty crates on one shared page, now in three bands - Smooth, Pixel and Pixel close-up - and their numbers stand upright again.
- *Properties > Material* can open the Material Editor again: the *Edit...* button sat past the panel's right edge, out of reach. It now shares the Material row with a narrower picker.

## 2.0.1

- The Assets header and selected asset's **Open in Asset Browser** buttons no longer share an ImGui ID. UI scripts now fail on duplicate widget IDs without requiring a hover, and the Linux release job exercises the Assets actions before packaging.

## 2.0.0

- **Project > Audio** is laid out by what loads each sound. Sounds are grouped into Always loaded, the scene, each streaming layer, each sound bank, other scenes and never loaded. Selecting one opens an inspector with what loads it, what plays it, its banks and the Always loaded switch. A card on top shows the most sound RAM a scene can need at once, split by group, with a scene picker. Music has its own tab.
- Sound effects follow streaming layers, and you can make sound banks. The emitters and vehicles of a streaming layer bring their sounds with them, so an open-world scene keeps only the sounds of the districts you are in. Named banks (**Project > Audio > Banks**) group sounds a mission or cutscene needs, and the new **Set Sound Bank Loaded** node loads and unloads them. Sounds still playing when their layer or bank goes away are cut off cleanly, and anything else keeps playing, including through a scene switch. The *SPU2 sample RAM* meter now shows the worst moment it can find: zones close enough to be in together, layers your graphs load, and the banks they load.
- Sound effects now load per scene. A scene keeps only the sounds it uses in the PS2's 2 MB of sound RAM, and frees them when another scene starts. Sounds every scene uses, sounds in prefabs, and sounds you mark **Always loaded** in **Project > Audio** stay loaded for the whole game. Sounds nothing plays are no longer loaded at all. The *SPU2 sample RAM* meter shows the shared sounds plus the heaviest scene, which is the most that is ever loaded at once. *Play Sound* nodes no longer load a second copy of a sound that an emitter also uses.
- Walking through trees with distant impostors no longer drops frames. Every tree switching back to its full model used to be rebuilt in one go, about 13 ms on a PS2, so the impostor grove held 60 FPS standing still but fell to 50, or to 40 at a run. The full model is now baked over a few frames while the impostor is still shown, and models lit only by the sun bake several times faster (which also shortens scene loading). On the console the worst frame went from 27 ms of rebuilding to under 3 ms.
- Camera drags in the viewport no longer stop at the edge of the window. Orbiting, panning or pushing forward with the right and middle buttons together wraps the cursor to the other side of the viewport when it reaches an edge, so a drag lasts as long as your desk does.
- Shining the flashlight on a big block no longer switches off the lamps already lighting it. Large boxes skip only the torch's per-vertex cone (the beam lands on them as a per-pixel pool), and they used to lose every dynamic light with it.
- A flashlight held in the eye no longer takes a shadow away. It used to win the shadow slot of whatever it lit from the moon or a lamp, and a torch shadow cast from the eye falls exactly behind its caster, so the shadow simply vanished. A torch held off the eye (*Held right* / *Held below eye*) casts its shadows as before.
- A prop lit by a lamp keeps that lamp's light when the flashlight sweeps over it. Each mesh takes one dynamic light, and the torch used to take it whenever it scored brighter, so a ball next to the pulsing crystal turned torch-white and lost its blue. A lamp that properly reaches a mesh now keeps it, and the torch still lights what it is aimed at through its per-pixel pass.
- The flashlight lights physics objects per pixel like everything else, so a crate under a lamp shows the torch's hotspot on top of the lamp's light.
- The flashlight's pool on the floor no longer jumps when the beam's centre crosses the edge of a crate or another small object. It used to snap to the object's foot, or lie flat at the height of its lid, and back again, which looked like someone shaking the torch. Only walls and floors big enough to hold the pool move it now.
- A projected shadow no longer switches off when you walk past its caster. Only casters in view could hold a shadow slot, so once an obelisk left the frame the long shadow a lamp threw from it vanished from the screen. A caster whose shadow is in view now keeps its slot.
- The flashlight's ground pool no longer paints a bright band across the bottom of walls. It floated up to 1.2 units over the ground to clear bumps in the terrain, so on flat ground it lit the foot of every block it ran into. It now floats only as high as the ground under it needs.
- The lighting example is a night plaza now: a moon that throws the hero objects' shadows, thin fog, a street lamp carving shadow volumes over the crates, and a flashlight held in the right hand with torch shadows on. The dusk ambience is still in the project.
- *Drop to floor* moved from the Scene menu to the Edit menu.
- The start page's *Open folder...* button is now just *Open*.
- The Cutscene Director is easier to find your way around. The timeline takes the whole height of the window, and the shot preview (which can be folded away) sits above the inspector in a column on the right, so the inspector no longer scrolls in a small box. Object tracks open like a tree: a track into its channels (Position, Rotation, Scale, Color, Visibility), and Position, Rotation and Scale into X, Y and Z. Each row shows its value at the playhead and has a diamond that keys that row at the playhead or removes the key there. The time ruler stays at the top however far you scroll the rows, so you can always scrub. The Cinema workspace starts with the Project and Properties panels hidden, so the viewport and the Director get the full width (Ctrl+B and Ctrl+Alt+B bring them back; *Layout > Reset to built-in arrangement* applies this to an existing project). Keys are per channel now: dragging or deleting a key on the Position X row moves or removes position X only, and each axis interpolates between its own keys. Older projects open unchanged. Projects are saved as format 120.
- The procedural node inspector is a form instead of a long list of fields. Each node has a header with its icon, inputs and outputs, and buttons to preview the node, bypass it and show its help. Values that belong together share a row, min..max pairs are one range with draggable ends (with the falloff drawn on it), short choices are segments and on/off settings are chips. Safety caps sit in a collapsed *Advanced* row. Settings that do nothing in the current mode are hidden. Noise and Terrain masks show their result, Remap Mask shows its curve and Filter by Attribute shows a histogram of the incoming values. Pool rows are cards that show each model's share of the points. Output lists every property it can set on the generated objects as a tick list.
- The side panels slide away to give the viewport the room. Click the open page's icon on the left rail again (or press `Ctrl+B`) to hide the Project panel, and click any rail icon to bring it back. `Ctrl+Alt+B` hides the Properties panel. The two panel switches at the right end of the status bar and the View menu do the same. A hidden panel returns to the same place and size.
- Each window layout remembers which side panels it has hidden, so the Procedural layout can keep the Project panel out of the way while Default keeps both. New projects get Procedural with the Project panel hidden. In existing projects, *Layout > Reset to built-in arrangement* applies the new default. Projects are saved as format 119.
- The workspace switcher on the top bar ends in a **...** button that lists the other layouts (Material Designer, Procedural and your own) and *New layout...*.
- Text in the Output and Debug panels selects directly with the mouse, colours and all: drag, Shift+click, double-click for a line, Ctrl+A, then Ctrl+C or right-click *Copy*. The *Select text* switch is gone.
- The Debugger's **Build & Run** follows the PCSX2 | PS2 switch like the top bar's Run. With PS2 selected it used to launch PCSX2 anyway.
- **Copy image** in *Debugger > Screen* now pastes into Claude and other Electron apps on Windows; it used to fail there unless the PNG was copied from Explorer.
- The built-in layouts can no longer be deleted. They can still be renamed or reset. A project that lost one in an earlier version gets it back on open.
- Instanced scatter budgets count shared near/far geometry instead of flagging the sum of every placement as an over-budget mesh. The full placement sum remains informational, and the memory label identifies geometry-only estimates.
- Shared procedural object settings now live in the Output inspector instead of a disconnected graph card. Existing settings are preserved. Instance detail clearly shows that it is unused in Instanced mode, and its help explains the visual cost of simplification.
- Dense procedural previews keep their models above 4,000 instances instead of replacing the entire layout with green crosses. Pick Asset previews use the pool's distant models, Output draw distance and camera-frustum culling. Unassigned graph points retain their markers.
- The upscaler (BLSS) can draw **only the particle emitters** at the reduced resolution (*Draw reduced: Particles only*): smoke, haze, fire and rain lose three quarters of their fill while the rest of the scene, the HUD and every texture stay sharp, and depth of field, portals, split screen and frame extrapolation keep working beside it. On a physical PS2, upscaler-lab's haze yard went from 34.8 ms to 13.8 ms of frame work. See docs/upscaler.md.
- New **Set Upscaler (BLSS)** flow node (and `ctx.upscaler` for scripts) switches the upscaler while the game runs - Scene default, Off, On or Automatic - so a level can run native and drop to the reduced raster only in the zone where the smoke and sparks are. The switch moves no VRAM.
- BLSS's neural reconstruction is removed - the network, its trainer, the Neural Upscaler window and the `--blss-*` commands. It measured +0.3 dB over plain bilinear for ~5 ms of EE a frame. Projects keep the plain upscaler; the old settings are dropped on the next save (format 118).
- Tree Generator adds Forest oak and Hero oak presets with Blender-baked broadleaf sprays for fuller, muted foliage. Existing tree recipes keep their original appearance.
- deep-forest uses three fuller broadleaf oak variants and a textured Blender fieldstone (56 triangles near / 12 far). Includes editable assets and a reproducible physical-PS2 density/LOD benchmark; 7,000 trees and rocks hold 50 FPS on the sampled hardware route with oak LOD at 25 units and finer spatial culling.

### Real PS2

- PS2Link r8 fixes a startup hang observed on an SCPH-70004 booted through FreeDVDBoot/uLaunchELF by configuring the sound hardware's bus mapping and timing before muting leftover audio.
- `tools/ps2link/build.*` builds with the editor's native toolchain when it is installed (Docker stays the fallback, or `-Docker` / `--docker`), and the revision the boot banner shows is set in one place, `TYRAX_REV` in the patch. `build.sh` no longer ignores `--no-usb` and `--packed`.

### Examples

- Fixed distant holes in the cube example: procedural room shells and decorations no longer disappear independently at a short draw-distance cutoff.
- The cube map now has Blender-authored industrial room details: bevelled panels, hatch frames, vents, deck grips and safety markings. Editable Blender sources and a shared texture atlas are included; the PS2 detail mesh uses 1,048 triangles per room. All four doorways now have the same upright opening.
- deep-forest now scatters **8,692 instanced Blender spruces** (three variants, each with a 12-triangle distant version) instead of 2,800 merged pines, still at 50 fps on a PS2 and in 12.5 of 32 MB.
- The cube's rooms switch to a 240-triangle far-room model past 30 units (the Pick Prefab rows' new distant version), instead of drawing every distant room in full.

### TyraX2 and mainline integration

- The redesigned editor and the TyraX2 frame pipeline now ship together, including ordered frame submission, reflection and shadow improvements, and the accompanying qualification tools. **TyraX2 is the default renderer** for every project, 1.x projects included; the old synchronous renderer stays as *Preferences > Picture > Advanced > Renderer: Legacy*.
- Collision queries share mainline's grid or octree broad phase, including per-scene overrides and refreshed bounds for streamed models, scripts and spinners. Camera sweeps retain TyraX2's cached narrow phase while using the shared candidate query.
- Project format 114 combines the additive fields from all integration branches; explicit pipeline settings, Outliner visibility and collision choices survive saving and reopening.
- This is the 2.0 integration candidate. Cross-platform and release qualification still listed in the backlog remains outstanding.

### Fixes and speed-ups in games

- **Streamed music no longer turns into a buzz** a few seconds into a song: audsrv's EE callback thread ran below the game thread and starved. [Sound](https://github.com/doctorspider42/tyraX/blob/main/docs/sound.md)
- **Split screen runs at 50 fps instead of 25** on a PS2 (two-players): the per-half packets record into the frame instead of draining the queue. [Multiplayer](https://github.com/doctorspider42/tyraX/blob/main/docs/multiplayer.md)
- **The cube example on a PS2: 25 -> 50 fps** (scene 25.4 -> 8.8 ms) - a prefab a runtime procedural volume places now merges into chunks of its own cell, height included, instead of by each member's position, which built chunks spanning every floor that the EE had to clip. [Runtime procedural generation](https://github.com/doctorspider42/tyraX/blob/main/docs/procedural-runtime.md#how-it-draws)
- **Showcase on a PS2: 28.5 -> 50 fps** - each projected-shadow caster below its floor keeps its own clamped copy, a portal view culls against the opening's rectangle, and matcap passes are replayed from stamps.
- A static model picks its LOD level by the distance to its box, not its origin, so a big floor no longer swaps to its far level (and changes brightness) under the player's feet.
- A blob shadow lies on the top of a solid object (a model floor), not only on terrain and roads.
- Roads no longer swim on a console, and a headlight beam, blob shadow or lamp pool no longer shows holes at a road's edge.
- Roads and other 3D no longer smear into streaks for one frame when a texture uploads mid-frame.
- The bumper camera rides the car's body instead of swinging the bonnet through the lens.
- Projects without roads build again.

### The same project bakes the same files on every OS

- **Games have a built-in default font, Geist Mono SemiBold.** A font left on *Default* used to be the OS's own (Consolas Bold on Windows, Arial Bold on macOS, DejaVu Sans Bold on Linux), so every machine baked a different glyph atlas, HUD text sprites and save-busy sprite. Text in games that use the default font looks slightly different from 1.x.
- Model LODs, AO atlas layouts, physics hulls and the day/night sun no longer depend on the compiler or C library: no fused multiply-add on Apple Silicon, ties in sorts broken explicitly, and the trigonometry that ends up in committed files or bake signatures computed by the editor itself. A Mac no longer reads a Windows-made GI cache as stale (the Showcase lost its light probes that way).

### Editor fixes

- **Properties > Shadow** is one visible choice - *Auto · Off · Blob · Live · Baked* - with a line saying what it costs. The ambient-occlusion switch below it, which read "Cast shadow" and was taken for the same thing, is now **Contact shadow (AO)**.
- **Blob shape** is *Round* (vehicles: *Automatic*), *From mesh* or *Image*, with an image picker over `res/textures` and an import, instead of a list of every PNG in the project.
- Collision: the mode reads **Box** (it is not the mesh AABB once the model has its own box), a line says the collider is drawn red and the yellow outline is the selection, and *Fit to post* is **Fit to base**.
- **The Vehicle Editor says what is inherited.** *Editing: Defaults | <vehicle>* on top of the settings, a line saying how many values are the car's own, and on every row a fixed slot on the right: *Own* with a revert button (and a tick on the slider at the Defaults value), *Defaults* that turns into *Make own* on hover, *Model* for measured values, or why the row is faded ("needs a sample"). In Defaults the slot shows which vehicles follow, with a *Follow* per vehicle; a legacy vehicle gets *Adopt Defaults*. The dot and reset arrow that overlapped long captions are gone. Tabs are grouped by goal - Handling, Engine & sound (with a pitch-against-revs chart and the samples' length and size), Camera & HUD, Damage, Look, Model & cost - each counting the car's own values, and *Show: Own only* filters to them.
- **Loading Screens: animations, press START, no logo.** A new **animation** element plays sprite frames - as a **spinner** on its own speed, or as **progress**, where the load picks the frame and the last one (the crash) lands at 100% - from PNGs or a **sliced sprite sheet**. A screen can **wait for a button** after loading (Any / START / Cross) with a blinking or pulsing **continue prompt**. Clicking the **TyraX logo** card in the First power-on strip skips the engine's 2-second logo. **+** starts a screen from a template (Minimal bar, Dots, Corner spinner, Animated progress, Press START); *Play load* is now **Preview** and ends on the prompt like the game does. [Loading screens](https://github.com/doctorspider42/tyraX/blob/main/docs/loading-screens.md)
- **Loading Screens: Assignments.** One table says which load shows which screen - **Game start** (the first load at power-on: the start scene's screen, or a screen of its own such as a PRESS START title), the **Default**, then every scene (*Default*, a screen, *Built-in* or *None*) - and what each one resolves to. A screen now only reports who uses it (*Used by*, *Edit in Assignments*, *Make default*); the top strip is **First power-on** with a Game start pick, beside a **Between scenes** strip. A 115 screen that waited "only after the boot load" becomes the Game start screen on load, its scenes getting a copy that does not wait (format 116). [Loading screens](https://github.com/doctorspider42/tyraX/blob/main/docs/loading-screens.md#assignments)
- **The Project panel's Assets, Audio and Scripts pages are rebuilt.** Assets: thumbnails with use counts, type chips, folder, Unused, Grid | List, drag or double-click to place, a selection drawer. Audio: an SPU2 budget bar, a play button on every sound and track, lengths, sizes, who uses each, build settings on the selected track and one-click fixes (Convert, Edit in Drone Generator, Make music). Scripts: flow graphs with their triggers, C++ files with the classes they register and the objects using them, Attach for an unused class, Create for a missing one, and the last build's script error on top. [The editor's look](https://github.com/doctorspider42/tyraX/blob/main/docs/editor-theme.md)
- **Instanced procedural scatter.** The Output node's new *Draw as: Instanced* keeps one copy of each scattered model on the console and draws every visible copy as another matrix of that one mesh (one baked VIF body, an MVP and one DMA REF per copy) instead of merging world-space copies. A forest is no longer capped by EE RAM: 2,800 spruces on a PS2 use 11.4 instead of 24.2 MB. Copies are lit by the sun and ambient only. [Procedural generation](https://github.com/doctorspider42/tyraX/blob/main/docs/procedural-generation.md#instanced)
- **A distant version per pool row in procedural graphs.** Every Pick Asset and Pick Prefab row can name another model and a distance: past it, that model replaces every instance of the row - for a prefab, all of its merged members at once - while collision stays the near geometry's. Runtime volumes switch per chunk on the console; baked Pick Asset chunks get a merged `-far.obj` as their distant version (format 117). [Procedural generation](https://github.com/doctorspider42/tyraX/blob/main/docs/procedural-generation.md#distant-version-per-row)
- A vehicle's Properties have **Edit in Vehicle Editor**. The Vehicle Editor's *Drive it* is hidden for 2.0.
- **Opening an example you already have** asks first: *Open it*, *Copy with a new name* or *Overwrite*, instead of quietly making `<example>-2`, `-3`... [Start page](https://github.com/doctorspider42/tyraX/blob/main/docs/start-page.md#examples)
- **One mouse standard for every 3D preview**: right-drag orbits, middle-drag pans, the wheel zooms, a middle double-click re-centres - in the Vehicle Editor, the Asset Browser, the Material, Tree and Animation Editors, the model import preview and the Debugger's VU mesh view. The left button no longer turns the camera; it picks, paints and drags handles. [Preview navigation](https://github.com/doctorspider42/tyraX/blob/main/docs/editor-theme.md#preview-navigation)
- On Windows the Run button no longer sits under the window's caption buttons.
- Opening a bundled example shows the loading card at once and copies the example behind it (the vehicle playground used to freeze the window for seconds first).
- Opening the Asset Browser no longer stalls: thumbnails and model parses are spread over frames by time, and the 1.5-second rescan no longer re-reads every model.
- Every bundled example has a fresh `preview.png` - its first frame in PCSX2 on the 2.0 renderer, captured from the GS - at the top of its README and on its start-page card.
- The rail's tooltips no longer show "##rail"; the Menu Editor's *Install a copy...* no longer runs off the panel.

### Repository and installer

- The TyraX2 performance investigation is closed: its raw evidence (about 134,000 files, 10.6 GB under `docs/tyrax2-*`) and lab scripts are gone from the tree; the write-ups stay in `docs/`, the evidence in git history.
- Installers ship only the tools an installed editor runs (`ps2client`, `toolchain`, `ps2link`, `vscode-tyrax`), not the developer scripts in `tools/`.
- Updating on Windows lays the bundled examples down fresh, so files an example no longer has do not stay behind in the install and in the copies you open.


### A redesigned main window

- **The editor has its own typeface, Geist** (Geist Mono for numbers and logs), built in - the same letters on every platform, with the system fonts as a fallback for symbols Geist lacks.
- **A new look**: a deeper default palette, renamed *Graphite* (the *Face buttons* name and the PlayStation button symbols in the editor's own chrome are gone; the editor now carries a trademark notice in Help and on the welcome screen), every panel a rounded card on a darker background, inset value fields, and the interface font's heavier cut for titles. A panel docked on its own shows its own header (the Project panel reads "Outliner 81" with a + button) instead of a tab strip and a ▼ menu - drag the header to move it; panels sharing a dock node keep their tabs, drawn as quiet pills. [The editor's look](https://github.com/doctorspider42/tyraX/blob/main/docs/editor-theme.md)
- **The title bar is part of the editor** on macOS and Windows: the traffic lights (or the minimize / maximize / close buttons) sit in the top bar; drag its empty parts to move the window, double-click to zoom. *Edit > Preferences > Appearance > Use the native title bar* brings the system bar back after a restart; Linux keeps its own.
- **The menus moved behind the TyraX logo** at the top left (click it, press F10 or tap Alt); menu paths like *Tools > Remote Pad* are unchanged. The top bar now holds *project / scene* (the scene picker switches scenes; hovering the project shows its location, terrain and target), a "3 unsaved" marker that saves when clicked, four **workspaces** - Scene, Logic, Cinema, UI & HUD, one click each to a window layout - a wide **search** field, and on the right the build profile, a **PCSX2 | PS2** target switch, Build, a green **Run** and Stop.
- **Command palette** - Ctrl+K (Cmd+K on a Mac) or the search field: find and run commands, jump to an object, a scene, a window, a workspace or a documentation page by typing; Ctrl+Enter (Cmd+Return) hands what you typed to the AI Assistant as a draft.
- **A status bar** along the bottom with the BUILDING / BUILD FAILED, LIVE, DBG, LOGIC and SESSION chips, the last message, and the scene's object and selection counts.
- **An icon rail on the left** switches the Project panel between Outliner, Layers, Assets, Audio and Scripts - one page at a time, so the object list gets the full height - with the AI Assistant and Project Preferences at the bottom.
- **Outliner**: an icon per object type, filter chips (All, Models, Primitives, Lights, Areas, Audio, Cameras, Other), layers / prefabs / groups as folders with counts, an eye on every row to hide an object in the editor for the session, and a strip of layer chips that toggle a layer's visibility.
- **The viewport's controls float on frosted cards** that blur the scene behind them: a tool palette with icons and shortcut keys (Move, Rotate, Scale, Sculpt, Paint, Measure) at the top left; a view pill at the top centre with the projection, the look-through camera, the render mode, Surface snap and World | Camera; the selection at the bottom left - name, type, triangles and size in metres - with **Frame** (new hotkey **F**); and **Editor | As PS2** at the bottom right. *Center view* moved into the gear menu.
- **Properties** is headed by the object - its colour tile, its name in large type, its type - with a ... menu holding Duplicate and Delete object. Fields are rows with the caption on the left; every on/off option is a switch whose "(...)" text shows as a dim second line; help moved onto the caption (hover the underlined label). Solid objects get **Object / Material / Physics** tabs, kept while you select other objects. Position, rotation and scale name their axis inside each field (red X, green Y, blue Z, like the gizmo) in a fixed-width face; colour is a swatch with a picker and a #RRGGBB field.
- **The console drawer**: in the Default layout Output, Debug and the Debugger are tabs of one bottom panel, and a debug launch brings the Debugger forward (saved layouts keep their arrangement - *Layout > Reset to built-in arrangement* applies it). Logs use a fixed-width font with a time per entry, a gutter mark on error and warning lines, coloured level pills on one header row, and a count badge on the Output and Debug tabs.
- The Debugger layout (the Logic workspace) now docks the Project panel on the left instead of leaving it floating.
- `--ui-script`: menus are reached with `click 'TyraX menu'`, but a step naming a menu (`click Tools`) opens it by itself, so existing scripts keep working; `key ctrl+X` now reaches Ctrl shortcuts on macOS.
- Dear ImGui is now kept in the repository (`vendor/imgui-tyrax`) with small, documented patches, instead of being downloaded by the setup scripts.

### Every tool window, redesigned

Each tool now shows what it makes as the hero, puts its one main action in plain sight, says what an action will do before you click, and shows who uses what. Tools that change the scene open docked beside the viewport instead of floating over it.

- **Start page** (no project open): recent projects with when they were last saved, the 44 bundled examples (opened as a copy), and setup checks. **New Project** picks First person / Third person / Empty from cards and checks the name and folder before Create; the macOS path no longer shows a backslash. **Opening a project** shows real loading steps, Cancel, and keeps errors on screen with Back / Show in folder / Try again.
- **Edit > Preferences**: seven pages with search; every change applies at once and there is one Done button (Cancel used to undo only some changes); the PCSX2 field shows the auto-detected path. **Project Preferences**: a sidebar with search and a section index, label-left rows, segmented choices.
- **Flow Graph**: press Space (or right-click, or drop a wire on empty canvas) to search every node type; a dropped wire offers only nodes that take it and wires the new one. The graph follows the selected object (and the halted node while debugging), a node inspector holds every setting, and Frame all (F) / Tidy (L) lay it out.
- **Debugger**: a section rail instead of 13 tabs, a header with the game's state, real transport icons with F10/F11 (no more "? Pause"), a checklist with Build & Run when nothing runs, a "Stopped at" card, one time strip instead of Timeline/Rewind/Replay, Watch with a Changed column. **Remote Pad**: a drawn controller, "Game listening", shift-click to hold, the moment as a `--pad` line. **AI Assistant**: each edit turn ends in a change card with Undo; Ask only / Edit project / + Build & run.
- **UI Editor**: clicking a HUD bar opened the Motion blur panel - fixed. A list in true draw order, a 512x448 preview to drag and resize elements in, and a show/hide transition preview. **Loading Screens**: the boot sequence as a strip, "used by", assignment to scenes, Play load. **Input Map**: a binding matrix by mode, a DualShock 2 diagram, Press to set, clash check.
- **Menu Editor / Menu Preview**: the preview stays visible (Menu Preview shows every resolution with a fit verdict); a Flow event row says which graph handles it. **Credits**: the preview opens on the first block instead of black, with a timeline. **Save Editor**: the card's browser preview, who writes and reads each slot, card space.
- **Cutscene Director** previews the shot in its own window instead of taking over the viewport; shots are clips on the timeline. **Phone Camera** explains itself unlinked, shows the phone's view, and now holds Record.
- **Asset Browser**: folders | grid | inspector, Unused / Recently changed / Generated views, one main action, "Used by". **Import model**: the model fills the window, every option says what it writes, and a skinned .glb/.fbx no longer also writes a bind-pose .obj. **Material Editor**: the preview never shrinks, Look / Paint / Bake tabs. **Texture Atlas**: the VRAM verdict first, the page as a large view, settings for one texture (the clipped page combo is gone).
- **Animation Editor**: clips show who plays them, a trim timeline, "Set as Walk". **Map bones**: each rig in its own card, one "Apply N pairs". **Tree Generator**: a preset gallery, an impostor view, Save to project, and saved trees re-open from a `.tree` file. **Font Manager**: a specimen drawn from the real atlas with its VRAM cost.
- **Prefabs**: a thumbnail grid and one "Place in scene". **Particle Editor**: the preview in the middle, a layer stack, tabs. **Drone Generator**: opens on the project's own tracks, warns about chords the track never reaches (and *Fit length*), says when a patch changed since its render. **Vehicle Editor**: each value shows inherited vs custom with a per-value reset; Drive it in the header.
- **Terrain Editor**: tool tiles with what the next drag does, layers in paint order with coverage %, Paint creates the first layer. **Ambience Editor**: a new default **Simple** view - pick a look (Clear day, Sunrise, Golden hour, Overcast, Foggy, Night), drag the time of day, and set the sun, brightness, warmth, shadows, fog and "time passes" in plain words; the full editor (a drawn sky with a playable 24-hour track, keyframes, arcs, moon) is the **Detailed** view, one click away and remembered; **Global illumination** with Draft/Final presets and an always-visible Bake column. **Color Grading**: a before/after split preview and each look's GS cost. **Disc Layout**: Build first, then files by load stage.
- **Static Batches**: summary tiles, batch | detail, one-click fixes for objects drawn solo. **World Facts** opens in front with "used by and how". **VU Programs**: the micro-memory budget always on top. **Procedural**: per-node point counts, Auto-arrange, a bake-state card; canvas zoom now scales node text. **Neural Upscaler**: the verdict and its action first, the three checks as cards.
- **Live session**: one Host | Join dialog with a copyable invite that fills Join when pasted, the right firewall note per OS, and a panel showing who is where. **Update dialog**: rendered notes, what installing does, a real download bar.
- The showcase example's *Neon Dusk* drone now fits all its chords in its one minute.

### Finishing touches

- Cutscene Director's shot, Color Grading's before/after and the UI Editor's scene background show the scene as the game draws it - no grid, markers, gizmos or selection; Color Grading's preview also works with the viewport hidden.
- **Asset Browser**: .glb/.fbx thumbnails (vehicle bodies, for example) no longer stay empty; drag the inspector's preview to orbit a model or material, wheel to zoom, double-click to reset.
- **Vehicle Editor**: a Near | Far toggle shows the far body the console swaps to past the far distance. **Global illumination**: *Show probes in viewport* draws the baked probe grid, each probe coloured by its light.
- **Import model**: play, pause and scrub an animated file's clips before importing. **Animation Editor**: *Bones* draws the skeleton over the preview.
- **Material Editor**: the smart-mask controls are label-left with a two-handle Range, and each layer row shows a thumbnail of the layer. **Drone Generator**: every tab in the new look (dials, layer pills, voice chips, switches), and dial rows wrap in a narrow window.
- **Drone Generator**: a Simple view, now the default - start from a mood (Dark cave, Calm wind, Tense...), six plain sliders (Brightness, Pitch, Movement, Space, Wind, Chimes), Feeling, Over the track, Length in whole passes and Loudness, a waveform hero with Play/Stop, Another take with one-step Undo, *Save to project*, and *In the game*: which scenes play the track, Open in Flow, and *+ Play in another scene...* which wires On Start -> Play Music for you. The full editor is one click away as Detailed (remembered per machine); .drone files are unchanged.
- **UI Editor**: drop PNG files from Finder or Explorer onto it to add image elements where you drop them.
- **World Facts**: Queries, Rules, Scenarios and Blackboard follow the catalog's list | detail shape, with live true/false dots, a readable "Why?" tree and "Used by" for queries; drag rules to reorder them.
- A Viewport or Properties panel alone in its dock area shows a header strip; drag it to undock the panel.
- Hiding an object with the Outliner's eye is saved with the project and can be undone (editor only - the game still draws it).
- Menus and popups are fully opaque in the Graphite, Boot screen and Memory card themes.
- UI scripting: a `drop <target> <file> [dx,dy]` step simulates a file dropped from the OS.
- **Windows can leave the main window**: drag a panel's tab out of the editor and it becomes its own window (onto another monitor, for example); drag it back onto a panel to dock it. Turn it off in *Edit > Preferences > Appearance* (on by default; unavailable under Wayland). *Layout > Bring all windows back* docks every panel back where it was (windows that were never docked come back inside, floating), and a layout saved with a window on a monitor that is gone opens with that window inside the editor.
- UI scripting: `undock`, `dock` and `mainwindow` steps, and `shot` also writes every panel that is in a window of its own.
- **Run** in the top bar reads "Running 00:42" while your game is up in PCSX2 or on the PS2; hover it to Stop.
- The Debugger no longer says the game "stopped reporting" after you close it, relaunch it, or open a project whose game ran earlier.
- **Live session**: Host and Join keep separate port and join-code fields; the Session panel can **Follow** a participant's camera.
- **Edit > Preferences**: *Test connection* checks the ps2link IP without deploying.
- Opening a project can be cancelled while it loads (Cancel or Esc).
- **Input Map**: *Press to set* for the mouse button.
- The **command palette** (Ctrl/Cmd+K) finds every menu command, with its menu path and shortcut.
- **One controller drawing everywhere**: Remote Pad, the Input Map and every pad-button picker now show the same DualShock 2 - two round lobes, the four-key d-pad, the face buttons in their real colours, L2/L1 and R1/R2 as stacked tabs, Select/Start/Analog with its LED and big ridged sticks.
- **Remote Pad**: a pressed button fills and glows whatever pressed it (mouse, keys, a `--pad` script or the AI); the P1/P2 badge and the Pad 1/Pad 2 dots show the port; the stick gauges show the deadzone and the numbers sit under the pad; key caps sit beside the buttons they drive; the card lists what is held. With no game running the pad dims and its LED goes out.
- **Input Map**: the controller labels every bound button in tidy columns (leaders never cross), rings the selected action's button and marks two actions on one button in amber; click a button to select its action. *Press to set* makes the pad pulse - click the button on the drawing when no controller is connected. The Pad column shows each button's symbol.
- **Pad-button pickers** (Input Map, the Flow Graph's On Button, the flashlight's Toggle button) show the button's symbol and open over a small pad you can click.
- **AI Assistant**: a `press_pad` step shows small controllers with what the assistant pressed and for how long.

### Checked against the designs

Every tool and the main window were opened next to their approved designs; what differed is fixed.

- **Sliders** everywhere are a thin track with a round knob and the value at the row's end; click the value or double-click to type a number. Color Grading's Temperature track runs blue to orange.
- **Main window**: Properties keeps X/Y/Z values readable in the docked column and wraps long lines and button rows; the command palette no longer opens an empty "Debug" window; the examples open on the redesigned default layout.
- **Ambience Editor** and **Color Grading** open beside the viewport at a normal window size instead of on top of it. **Project Preferences > Frame delivery**: *Use the upscaler* is a switch with the reason a build would refuse it right under it. **World Facts** keeps fact names readable when docked. **Neural Upscaler**: the Compare card has an empty state instead of a temp-folder path.
- **Flow Graph**: the graph list keeps its width when docked, long names end in "..." and the footer switch is *Show all objects*. **Input Map**: *Press to set* sits beside its field. **Save Editor**: "Used by" wraps; the card-space meter lines up with its label. **Phone Camera**: no stray "P" past the window edge. **Cutscene Director** opens on the first visible frame instead of the black start of the fade-in.
- **Animation Editor**: *Borrow clips from a file > Import a file...* adds the file's clips (and opens Map bones, now in front) instead of stopping after the import. **Material Editor**: "used by" counts models that use their own .mtl; the preview readout no longer clips. **Particle Editor**: the "2D approximation" note shows at the default size. **Drone Generator**: the Root dial names the note (B1); the Simple view's Track swatch shows the track's sky.
- **Import model** opens framed on the model whatever its size; the VU1 cost line wraps. **Vehicle Editor**: *Drive it* is the green go button; opening a project with baked vehicles no longer marks it Unsaved.
- **Debugger**: the Hardware timeline is one card (what is loaded, a chip per frame, Load capture, *Arm next boot...*, an empty state, lanes coloured by meaning); the Watch Kind column shows chips; *Fire & continue* works on actions too (it fires the trigger that reaches them) and *Remove breakpoint* moved into the card's "..." menu; the armed-timer and VRAM lines no longer clip. **Remote Pad**: in a short window the pad shrinks so *Release all* stays visible.
- **Command palette**: typing "bake" lists every bake the editor can start - global illumination (this scene / all scenes), model AO, pending pre-lit models, shadow decals (this scene / all scenes), stale procedural volumes - new **Build** menu items that run the same code as the tab buttons.
- **Procedural**: pin and link colours follow the theme and the legend (points blue, masks pink, curves green); a *Procedural layout* button switches to the docked layout. **Neural Upscaler**: the *Project settings* tab is now a link to Project Preferences > Display > Frame delivery, which also holds the network's tuning. **Project Preferences**: sections are cards, every row shows a one-line meaning under its label, and Devkit channels are one table with each channel's polling interval in an *Every* column.
- **VU Programs** and the **Particle Editor**: nothing overlaps in a narrow window any more (legends wrap, long notes end in "...", rows rearrange).
- **Opening a project** shows which step is running and counts object files as they load. **Start page**: the Recent filter shows from two projects; New project / Open folder show their shortcuts. **New Project**: Claude Code starts selected; the start-type cards have new pictures - a crosshair view, the player from behind, an empty floor. **Sculpt / Paint**: the brush settings moved from a loose row at the top of the viewport to a card at the bottom centre, with a line saying what a drag does. **Drone Generator**: Detailed shows the Simple | Detailed switch at the top right too, not at the tab row. **Particle Editor**: with no effects yet it shows all six presets as cards (Fire, Smoke, Fog, Sparks, Rain, Custom) instead of an empty library and a "New fire effect" button. **Texture Atlas**: *Turn it on in Rendering prefs* (and *Rendering prefs*) opens Project Preferences on top of the Texture Atlas, scrolled to the *Texture atlasing* switch and ringed for a moment - before, the Preferences opened as a tab hidden behind it. **Project Preferences, reorganised**: five pages by what you are doing - *Game*, *Picture*, *World*, *Graphics*, *Build & debug* - each with its essentials up front and an **Advanced** fold for the rest; the line of explanation under every setting is gone (hover the caption), captions are plain words (*TV region*, *Picture mode*, *Colours*, *Torch shadows*), and a setting changed from what a new project starts with gets a blue dot - click it to reset - with a count per page and **Show what I changed**. Search also finds the old names. Walk, Run and Sprint speed (Preferences and a Player's Properties) and the animation frame rate are caption-left rows like the rest, with the metres in the field. **Trackpad navigation**: two-finger scroll pans the viewport (on by default on macOS; *View > Navigation controls > Two-finger scroll pans*), Cmd+scroll zooms, Option+scroll orbits, and Shift+right-drag pans in every scheme - no middle button needed. **GPU GI bake on a Mac**: *Bake on the GPU* (Ambience Editor > Global illumination) and `--bake-gi --gpu` now work on macOS through Metal - about 3x faster than all CPU cores on gi-showcase, and within 0.003% of the CPU bake. **One GPU switch**: *Edit > Preferences > Build > Use the GPU for bakes* (on by default) now decides for every bake that can use the GPU - global illumination and impostor captures; the Ambience Editor shows which engine it will use and links there. [Editor preferences](https://github.com/doctorspider42/tyraX/blob/main/docs/editor-preferences.md) **AI Assistant**: pad-script and build rows say how they ended. **Update dialog**: names the package in words with its size.

## 1.172.2

### Releases

- A brief network drop at Apple while the macOS image is finished (stapling the notarization ticket) no longer costs a release its `.dmg`: the step retries for a few minutes, an image whose ticket still cannot be attached ships anyway (it is notarized, and the app inside carries its ticket), and re-running a failed macOS job now adds its image to the release that already went out.

## 1.172.1

### macOS

- **The macOS download is here**: 1.172.0 went out without its `.dmg` (the packaging step missed a source file); this release carries both `tyrax-1.172.1-macos-arm64.dmg` and `-macos-x86_64.dmg`.
- From source on a Mac, the first Build & Run no longer stops at the toolchain setup with `machorelink.c: No such file or directory`.

## 1.172.0

### The macOS app

- **TyraX for macOS as a download**: `tyrax-<version>-macos-arm64.dmg` (Apple silicon) and `-macos-x86_64.dmg` (Intel), macOS 15 or newer. Open it, drag TyraX into Applications - signed with a Developer ID and notarized by Apple. [Installing and updating](https://github.com/doctorspider42/tyraX/blob/main/docs/updates.md#macos)
- **Builds PS2 games with nothing else installed** - no Homebrew, no Xcode. The app brings GNU make, the libraries the PS2 compilers need and ready-built OpenVCL/vclpp/bin2s; the first Build & Run downloads PS2DEV and is ready seconds later. Only a project with its own VU programs asks for the Xcode Command Line Tools.
- **It updates itself**: *Install* swaps the whole app for the new one and reopens it.
- Started from Finder, TyraX now also finds tools in `/usr/local/bin` and `/opt/homebrew/bin` (VS Code's `code`, Docker, a Homebrew PCSX2).
- From source, the PS2 toolchain no longer breaks when Homebrew upgrades `libmpc` and friends: it keeps its own copies.

## 1.171.0

### macOS

- **The editor runs natively on macOS** (Apple silicon and Intel, built from source): `xcode-select --install`, `./setup.sh --deps` (Homebrew, no root), `./build.sh --run`. Native file dialogs, Finder reveal, image copy to the clipboard and the system fonts (Helvetica Neue for the interface) all work; the interface is drawn at full Retina density.
- **Games build natively on a Mac with PS2DEV + OpenVCL**, no Docker: the first Build & Run installs the pinned PS2DEV v2.0.0 macOS archive, builds the in-tree OpenVCL (and runs its tests), vclpp, bin2s and audsrv, exactly as on Linux. A first game build took 43 seconds on an Apple silicon Mac; an unchanged one under a second. [docs/native-toolchain.md](https://github.com/doctorspider42/tyraX/blob/main/docs/native-toolchain.md#macos)
- PCSX2 is found as `PCSX2.app` in `/Applications` or `~/Applications`, and the generated `run.sh` launcher looks there too.
- No macOS release package yet - see [Installing and updating](https://github.com/doctorspider42/tyraX/blob/main/docs/updates.md).

## 1.170.2

### AI support in game projects

- The guides **Add AI support** installs into a game project (Claude Code, Codex, Copilot) are up to date again: which files the editor rewrites (now including `src/main.cpp`, `Makefile`, `.vscode/c_cpp_properties.json` and the split `src/gen/game_*.gen.cpp` sources) and which you can own (`inc/scripts/flow_nodes.hpp` added), object vs global scripts, the flow-graph JSON (`number` links, `pin`/`fpin`), the one model importer and the Model / Animated model entities, and the bakes a build reads vs. re-bakes.
- They now list the CLI verbs an assistant needs: `--migrate`, `--bake-status`, `--capture-frame`, the full `--import-model`, `--build --run-ps2` / `--rebuild` - and `--search-docs`, so an assistant can read the editor documentation the guides cite.
- `--help` shows `codex` for `--add-ai-support`, and lists `--bake-shadows`, `--bake-particles`, `--bake-object-light` and `--capture-frame --timeout`.
- `--list-nodes` (and so the AI flow-graph generator and assistant) names the three outputs of **On Fact Changed** (changed / became true / became false) - it used to show one - and describes the wired number of Clamp, Lerp and similar nodes as the value they operate on rather than as overriding the first parameter.
- `docs/vu-authoring.md`: project VU code is compiled by the build machine's own `g++` in the default native build, in the container only with `--docker`.

## 1.170.0

### One model importer

- **One importer for `.obj`, `.glb` and `.fbx`**, with a live preview before anything is written (right drag orbits, middle drag pans, wheel zooms; missing textures show as white surfaces). [docs/model-import.md](https://github.com/doctorspider42/tyraX/blob/main/docs/model-import.md)
- **Always the same result**: a static model is `.obj` + `.mtl` + PNG textures, an animated one keeps its `.glb`/`.fbx` + `.mtl` + PNGs. Every import writes a `.mtl`, even for a model without materials, and extracts every texture (embedded ones included) as PNG.
- **Split a pack** into one model per top-level object or per mesh, untick the ones you do not want, click a piece in the preview to find it in the list, and place them all at the file's own layout as one editor group.
- **Pivot, real-world size, clean-up** (degenerate and duplicate triangles), **triangle reduction** and **max texture size**, with the VU1 vertex count the build will actually ship.
- **Folder**: file imports into a catalogue (`res/models/terrain/rocks`); remembered between imports.
- **Search folder...** finds textures that are not where the file says (packs that point at the artist's own disk).
- Headless: `tyrax-editor --import-model <project> <model> [--split top|mesh] ...`.

### Model and Animated model

- **Add object > Object > Model... / Animated model...** replace the long list of files. Each opens a **model picker**: folder tree, thumbnails, search, *Import new model...*.
- The entity decides static or animated, not the file: a `.glb`/`.fbx` placed as a static Model gets an `.obj` twin.
- The picker lists models from **anywhere under `res/`**, so projects made before this release (models in `res/aster/`, hand-made folders) show all of their models. Nothing to migrate.

### Properties

- Models, primitives and save points have **collapsible sections**: Model, Transform, Material, Gameplay, Distance and LOD, Performance, Lighting and shadows, Scripts.
- The impostor controls became one **Distant version** choice (None / Billboard / Hull proxy) with one Bake button and *Switch at*. The checkbox labelled "Impostor" (really "capture on the GPU") is gone; GPU capture with CPU fallback is automatic.
- **Material > Edit...** is always there on a model and opens the model's own `.mtl` when no override is assigned. The per-material list moved to the Material Editor; Properties only warns about missing textures. The Material field lists every `.mtl` under `res/`.

### Fixes

- A `.fbx` with more than 256 meshes lost every object past the 256th (the skeletal parser's palette index is a byte). Static `.fbx` geometry is now read directly: 545 of 546 objects on a real pack.
- `--ui-script`'s `drag` takes an optional `left|right|middle` button.
