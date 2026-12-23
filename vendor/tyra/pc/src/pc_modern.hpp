/*
# TyraX PC target - the modern draw path (Vulkan build only): indexed meshes
# kept on the graphics card, light worked out per pixel, sun shadows, HDR with
# tone mapping, 4x anti-aliasing. It stands beside the PS2-look path
# (platform/pc.hpp), which still draws the HUD over it.
# Licensed under Apache License 2.0
#
# Metres, Y up. Matrices are column-major.
*/
#pragma once

#include <algorithm>
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

struct Vertex {
  float pos[3];
  float normal[3];
  float uv[2];
  uint8_t color[4];   // multiplies the texture, display (sRGB) values; the 4th, on
                      // somebody with a skin: 255 = solid, 0 = thin, light shines through (ears)
  uint8_t joints[4];
  uint8_t weights[4];  // sum 255
};

struct Instance {
  float rows[12];  // the top three rows of the model matrix
  float tint[4];
};

/** The rim of a boat, for Scene::hulls: water seen through the opening isn't
 * drawn, so it may float as deep as a real one. `at` is the boat's own place,
 * of size 1, its bow along +z. Eight ribs at even steps from `stern` to `bow`
 * (z, metres) say how far the rim is from the middle and how high it is. */
struct Hull {
  Instance at;
  float stern = -2, bow = 2;
  float wide[8] = {}, rim[8] = {};
};

enum class Material : int {
  Plain,
  Terrain,  // land that reads path and rock from the ground picture
  Leaves,
  /** Vertex red = depth / 8 m, used beyond the ground picture. Red 0 and green 1
   * is something dark just under the surface, such as a fish: blue 1 in its
   * middle to 0 at its soft rim. */
  Water,
  /** Gives light, in its corners' colours. With Surface::room it is a window:
   * see there. */
  Glow,
  Land,  // land that carries them itself: vertex red = path, green = rock
  Haze,  // soft particles, from makeCard() and card(): never solid, no shadow
  /** A flat mesh that shows what is in front of it, whoever looks included. The
   * surface decides how: metal 1 is a mirror, metal 0 a polished floor or a
   * pane; roughness blurs it, a normal picture bends it, the tint colours it.
   * See Scene::mirrors for how many get this in one picture. */
  Mirror,
  /** Seen through. Panes and bottles: Surface::through says how clear they are,
   * 0..1; what isn't is the tint's, and all of it catches the sky and lamps.
   * With `through` 0 the picture's alpha says what is there: stains on a wall,
   * lace, a torn poster. Never solid, no shadow. */
  Clear,
  /** Water that runs: brooks, rapids, waterfalls. The picture's place says how
   * it goes: u = metres across, v = seconds since it set out, so where it is
   * faster it is drawn out by itself. Vertex red = 0 in the middle to 1 at the
   * rim, where it frays; green = how wild, 0 a calm brook to 1 white water;
   * blue = how deep, metres / 2. Never solid, no shadow, seen from both sides. */
  Stream,
  /** Hair on a body, drawn over it: the furry parts of the same mesh once more,
   * with the same skin, which the shader sets out in thin layers with holes in
   * them. Surface::fur says how long it is. The corners' colour: alpha = how
   * much of that length grows there (0 on a nose, falling to 0 towards bare
   * parts), red = how many metres one whole width of the picture covers there,
   * / 4, so that every hair is as thick. It lies backwards and down, for a body
   * that looks along +z. Give the Draw a `gone` of a few metres: it is for
   * what is near. No shadow, and not in mirrors. */
  Fur,
};
/** Seen through, and drawn from the furthest to the nearest. */
constexpr bool sheer(Material m) { return m == Material::Clear || m == Material::Stream; }

/** What something is made of. Start from surfaceType() ("wood", "iron",
 * "fur"...), so everything called wood looks like the same wood, then set the
 * pictures. See docs/pc-style.md. */
struct Surface {
  int color = -1, normal = -1;  // from makeTexture
  int rough = -1;  // glTF's: green = roughness, blue = metal, red = soft shade
  int glow = -1;
  float tint[3] = {1, 1, 1};
  float roughness = 0.85F;  // 0 mirror, 1 chalk
  float metal = 0.0F;
  float sheen = 0.0F;    // light caught by fuzz at the edges: fur, wool
  float through = 0.0F;  // light coming through thin parts: ears, petals
  float glowing = 0.0F;  // gives light of its own
  float bumps = 1.0F;    // strength of the normal picture
  float brush = 0.0F;    // painted unevenness, for plain-coloured things
  float moss = 0.0F;     // moss and damp creeping up from the ground
  /** Material::Glow only: windows that glow by night, and by day (0..1, how
   * much) are glass with a room behind that isn't really there. The picture's
   * place says where on the window a corner is: u = metres from its middle
   * plus 16 x the window's number (1, 2, ...: no two rooms alike), v = metres
   * up from its middle. A number below 0 is coloured glass, which nothing is
   * seen through; one with u 0 just glows, like a lantern in the same mesh. */
  float room = 0.0F;
  /** Material::Water only: water in a tub, a basin or a pool, in the colour of
   * `tint` and lit by the lamps round it. It knows nothing of the land's rivers
   * and works anywhere. The picture's place goes in metres, v the way it runs. */
  enum class Basin { None, Still, River, Bubbling, Glowing } basin = Basin::None;
  float flow = 1.0F, waves = 1.0F;  // 1 = as is usual for that kind, 0..3
  float clear = 0.35F;              // how much one sees through it, 0..1
  float fur = 0.0F;  // Material::Fur only: metres from the skin to the tips
  /** Material::Leaves only: a photograph of twigs with clear dots round them,
   * in place of the painted leaves. A card's uv lies within one whole step, and
   * the rest behind the point says which part of the picture it shows. The
   * other pictures stay those of the far stand-in. */
  int leaf = -1;
  /** Material::Land only: `color`, `normal`, `rough` and `glow` are photographs
   * of grass, rock, earth and gravel that repeat, their alpha how high each dot
   * stands. Vertex red = earth, green = rock, blue = fallen leaves and needles
   * instead of grass; gravel lies along the water. */
  bool photographed = false;
  float snowLine = 0.0F;  // with it: metres up where snow begins to lie, 0 = none
  /** With `photographed`, for land with many climates and with water at many
   * heights: each corner says for itself, in place of snowLine and Scene::water,
   * u = metres over the water near it (much, if there is none) and v = how much
   * snow lies there, 0..1. Its first three weights, 128 = 1, multiply the green
   * of grass and moss there; Scene::grassTone is then for the blades alone. */
  bool zoned = false;
  /** Material::Fur, and the skin below it: thin hairs, 2.3 mm apart, as an animal seen close up
   * has them, instead of broad painted locks. The corners' red must then be the
   * same all over each patch of the picture, or the hairs are pulled out of
   * shape; green and blue say which way they lie on the standing body: to the
   * left and ahead, 0.5 = neither, and down is what is left of a length of 1. */
  bool fine = false;
};

/** A flat card for one particle: smoke, a spark, a drop. Put it in instances
 * of the mesh from makeCard(), drawn with Material::Haze, the furthest first.
 * right, up: half its width and half its height, as the camera sees it. */
struct Card {
  /** Print is a paw pressed into snow, sand or mud: lay it flat on the ground,
   * up = the way the toes point. Ripple is a ring on water, flat too. Leaf and
   * Wing may be turned any way: a leaf from stem to tip along up, a wing from
   * the body outwards along right. Sheet is a moving picture out of the
   * Draw's texture, which holds its frames in rows, the first at the top left:
   * see `frame`. Shining, its colours are light on black; else they are lit
   * like a puff and its alpha says what is there. Beam is a line of light along
   * up with a white-hot middle; many end to end make a bolt of lightning. Wisp
   * is a veil of mist or loose snow, drawn out along right, the way it goes. */
  enum Look { Drop, Puff, Flame, Spark, Bubble, Print, Ripple, Leaf, Wing, Sheet, Beam, Wisp = 20 } look = Puff;
  float at[3], right[3], up[3];
  float color[3] = {1, 1, 1}, opacity = 1;
  float seed = 0;        // 0..1: no two puffs alike
  bool shining = false;  // adds its light instead of covering what is behind
  // For a Sheet: how many frames across and down (up to 63 each); which one is
  // to be seen, where 2.5 is half of 2 and half of 3; and how much a shining
  // one hides of what is behind its brightest parts, 0..1.
  int across = 1, down = 1;
  float frame = 0, hides = 0.6F;
  bool recoloured = false;  // shining in shades of `color` alone: blue fire out of orange
};
int makeCard();
inline Instance card(const Card& c) {
  Instance i;
  for (int k = 0; k < 3; k++) {
    i.rows[k * 4] = c.right[k], i.rows[k * 4 + 1] = c.up[k], i.rows[k * 4 + 3] = c.at[k];
    i.tint[k] = c.color[k];
  }
  // The card is flat, so its third direction is free to carry the rest.
  i.rows[2] = c.opacity;
  i.rows[6] = static_cast<float>(c.look) + (c.seed < 0 ? 0 : c.seed > 0.99F ? 0.99F : c.seed);
  i.rows[10] = c.shining ? 1.0F : 0.0F;
  if (c.look == Card::Sheet) {
    // No seed here, so there is room: the shader takes these apart again.
    i.rows[2] = static_cast<float>(c.across + 64 * c.down) + 0.05F + 0.9F * std::clamp(c.opacity, 0.0F, 1.0F);
    i.rows[6] = static_cast<float>(c.look) + 0.05F + 0.9F * std::clamp(c.hides, 0.0F, 1.0F);
    i.rows[10] = (c.shining ? 1.0F : -1.0F) * (1 + std::max(0.0F, c.frame));
    if (c.recoloured)
      for (int k = 0; k < 3; k++) i.tint[k] = -0.01F - c.color[k];
  }
  i.tint[3] = 1;
  return i;
}

struct Draw {
  int mesh = -1;
  int texture = -1;  // -1 = plain white
  int instances = -1;  // from makeInstances
  int surface = -1;    // from makeSurface; replaces `texture`
  Material material = Material::Plain;
  int skin = -1;  // from addSkin, this frame
  /** Somebody with a skin: mud from the feet up (1 = as high as one metre of
   * the standing body), and how wet the fur or cloth is, 0..1 each. */
  float mud = 0.0F, wet = 0.0F;
  /** Or, in place of `mud`, dirt part by part: how many joints the skin has,
   * when addSkin() was told what is on each of them. */
  int dirty = 0;
  bool shadow = true;
  float wind = 0.0F;
  /** Material::Fur: the air going past this body as hair feels it, x, y, z, in
   * the units of Scene::wind (1 = a fresh breeze, 7 metres a second): the wind
   * there less how fast they go themselves. Long hair gives more, wet hair
   * hardly. airWaves = how far the waves in it have run, 0 to 2 pi. Without
   * `aired` it is the scene's wind. */
  bool aired = false;
  float air[3] = {0, 0, 0}, airWaves = 0.0F;
  // Simpler stand-ins from these distances on (metres, 0 = none), and the
  // distance past which nothing is drawn, for a thing of size 1: twice the
  // size counts from twice as far. Both come in gradually, over the last fifth
  // of the way there. Shadows use the next one early.
  struct Lod {
    int mesh = -1;
    float from = 0.0F;
  } lod[3];
  bool aside = false;  // thins out before the player as leaves do (Scene::clearView): ferns, flowers
  float gone = 0.0F;  // 0 = where it is smaller than a dot of the picture
  /** With Material::Mirror: a doorway. Instead of a mirror's picture it shows
   * what one would see from where this takes the eye: 3 rows of 4, turning and
   * moving only, which take a spot at this doorway to the same spot at the one
   * it leads to. Walking through is up to the game. The one that fills most of
   * the screen shows that place with sun shadows, which cost about as much as
   * the player's own once more. */
  bool through = false;
  float leads[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  bool dear = false;   // Material::Fur: the one looked at, whose hair Scene::hairs never thins
  bool around = true;  // part of what Scene::around shows; false for the player, who would hide the rest
};

/** A moon: where it goes, how it looks and how much light it gives. */
struct Moon {
  float size = 1.0F;    // 1 = as wide as the one moon of old, about 4 degrees
  float behind = 0.0F;  // hours it rises after sunset; below 0 = before it
  float lean = 0.45F;   // how far its road leans from straight overhead, 0..1
  float full = 1.0F;    // 0 = new, 0.5 = half, 1 = full
  float color[3] = {1.0F, 1.03F, 1.07F};
  float light = 1.0F;   // 1 = as the one moon; it shrinks with `full` by itself
};

/** The sky of another world, over the hours and the weather of this one: it is
 * as bright as the sky of old would be, so night falls and rain comes as ever.
 * Colours are light, 1 = as bright as white paper in the sun. */
struct OtherSky {
  float part = 0.0F;   // 0 = the sky of old, and then none of this costs anything
  float nights = 0.6F; // how much of it is left at night
  float top[3] = {0.045F, 0.18F, 0.58F}, low[3] = {0.39F, 0.62F, 0.85F}, cloud[3] = {1.25F, 1.18F, 1.06F};  // of a fine afternoon
  /** Half way up. Top and horizon of far apart colours meet in a grey unless
   * something else stands between them. Below 0 = what lies between the two. */
  float mid[3] = {-1, -1, -1};
  float sun[3] = {1, 1, 1}, shade[3] = {1, 1, 1};  // what sunlight and shade are multiplied by: stay near 1, or colours can't be told
  float veins = 0.0F, vein[3] = {0.1F, 0.3F, 0.9F};  // bands of a second colour through the sky, 0..1
  /** Clouds, 0..1 each: whirls that turn slowly, flat ones like stacked
   * plates, and pillars with a spreading head, both over the horizon. */
  float spirals = 0.0F, plates = 0.0F, towers = 0.0F;
  float charged = 0.0F, charge[3] = {0.8F, 0.55F, 1.0F};  // light flickering inside the pillars, as before a storm
  float ring = 0.0F, ringColor[3] = {1.0F, 0.85F, 0.6F};  // a planet's ring from one end of the sky to the other
  float ringWide = 1.0F;  // 1 = a great band, 0.1 = a thin line
  float planet = 0.0F;    // a small far world with a ring of its own, how plain, 0..1; in ringColor
  float water = 0.0F, deep[3] = {0.01F, 0.05F, 0.25F};    // how much water has this colour of its own
  float glow = 0.0F, glowing[3] = {0.1F, 0.6F, 1.0F};     // light that lives in the water, brighter where it is stirred
  float sandy = 0.0F, sand[3] = {0.80F, 0.50F, 0.50F};  // sand of another colour, 0..1 of the way
  /** Leaves of three colours, by groves; leafy = how many trees have them, the rest stay green. */
  float leafy = 0.0F, leaves[3][3] = {{0.1F, 0.5F, 0.5F}, {0.4F, 0.15F, 0.4F}, {0.8F, 0.6F, 0.15F}};
};

struct Scene {
  float eye[3], look[3];
  float fovY = 0.9F;
  float time = 0.0F;
  float player[3] = {0, 0, 0};
  float grassRadius = 45.0F;
  int grassBlades = 120000;  // 0 = no grass
  /** Hour of the day, 0..24: places the sun or moon and colours the light. */
  float hour = 15.0F;
  /** The first throws the shadows, the second only light. More are not drawn.
   * Empty = one full moon that rises at sunset. */
  std::vector<Moon> moons;
  /** 0 = a dark night, 1 = a sky so full of stars that one can walk by it. */
  float starlight = 0.0F;
  float clouds = 0.0F;  // 0 = fair weather, 1 = a low grey sky and no sun
  /** A painted sky, 0..1 each; 0 = none of it, and then it costs nothing.
   * heaps = tall clouds standing over the horizon, lit from the sun's side;
   * streaks = thin ones high up, drawn out by the wind; rainbow = opposite the
   * sun, so only while that is low enough; aurora = curtains of light over the
   * north (-z) of a night. */
  float heaps = 0.0F, streaks = 0.0F, rainbow = 0.0F, aurora = 0.0F;
  OtherSky other;
  /** Fog lying on the land: 0 = none, 1 = one sees some 25 metres. It thins out
   * going up, so from a mountain one looks over it. */
  float mist = 0.0F;
  float wet = 0.0F;     // 1 = rained on: darker, shining, puddles on level ground
  /** What weather leaves behind on the land, 0..1 each: earth soaked by hours of
   * rain (dark paths, puddles that stay when the sun is out again, trampled
   * patches in the grass), and parched by weeks without any (pale dust, straw in
   * the green). Both 0 cost nothing. */
  float mud = 0.0F, parched = 0.0F;
  /** Which way the wind blows, x and z, 1 long for a fresh breeze and up to 2
   * for a storm. `blown` = metres it has gone since the start, x and z: add
   * wind * 7 * seconds to it with every picture. Both 0 = the wind of old. */
  float wind[2] = {0, 0}, blown[2] = {0, 0};
  float water = 0.35F;  // height of the main water: the ground turns to sand there. Lakes at other heights mirror too
  /** x, y, z, reach: lit at night. As many as you like; those within 250 m
   * shine, and what costs is how many overlap in one spot. */
  std::vector<float> lamps;
  std::vector<float> lampColors;  // red, green, blue a lamp; those without: candlelight, 2.6 1.45 0.6
  /** So many lamps throw shadows, those that matter most in the picture, 0..8;
   * 0 = none, and then they cost nothing. While all stands still near a lamp its
   * shadows are kept, else up to `lampSides` sixths of a lamp are drawn a picture. */
  int lampShadows = 0, lampSides = 8;
  /** Finds out what is in front before anything is coloured: 1 = for things
   * without holes, 2 = for leaves and cut-out pictures too, 0 = not. The picture
   * stays the same. Worth it where much stands behind much, or where colouring
   * is dear (many lamps): it costs every triangle in view a second time. */
  int depthFirst = 0;
  /** How many samples smooth the edges of each dot: 1 = none, 2, 4 or 8, as far
   * as the card can; 0 = leave it (4 at the start). It can change at any time:
   * the shaders for it are built on the side, and the picture goes on with the
   * old number until they are there. Stats::edges says what is used. */
  int edges = 0;
  /** Caves and rooms: balls daylight doesn't get into, softly at the edge, and
   * where lamps shine by day too. x, y, z, reach, how dark 0..1; the nearest 16
   * within 150 m count. Empty costs nothing. */
  std::vector<float> dark;
  /** Boats the water stays out of, up to 4: the nearest count. */
  std::vector<Hull> hulls;
  /** Size the 3D is drawn at, as a part of the window: 0 = automatic, holding
   * the frame rate (Sharp Enough, below). Under 1 it is scaled up with FSR 1;
   * the 2D over it always stays sharp. */
  float renderScale = 1.0F;
  float targetMs = 0.0F;  // time a picture may take; 0 = by Pc::frameRate()
  float leastScale = 0.75F, leastBraced = 0.65F;  // every day, in a heads-up
  float detail = 1.0F;  // multiplies every lod and gone distance
  /** The two far sun shadow maps are drawn anew every so many pictures, by
   * turns: 0 = every second one, seldomer while the card is short of time. */
  int shadowEvery = 0;
  bool cull = true;     // off: draw everything, everywhere (to compare)
  /** Cel shading: 0 = soft light, 1 = light and shade with a drawn edge. */
  float cel = 0.6F;
  // Others that may differ from the built things; -1 = the same.
  float celPeople = -1.0F;  // whoever moves with a skeleton
  float celLand = -1.0F;    // grass, ground, trees, water
  float celSky = -1.0F;     // clouds
  float ink = 0.0F;      // thin drawn outlines, 0..1; not on grass and leaves
  float corners = 1.0F;  // soft shade where things meet, 0..1
  float rays = 1.0F;     // sunlight streaming past trees and roofs, 0..1
  float beams = 1.0F;    // sun and lamps lighting up the mist, with shadows in it
  float fade = 0.22F;   // the part of a distance spent changing; 0 = at once
  /** Leaves between the eye and the player thin out, this many metres round the
   * player's middle (a metre above Scene::player), and so do those right before
   * the eye. 0 = they hide whoever stands behind them. Shadows and mirrors keep
   * all leaves. */
  float clearView = 0.0F;
  bool hide = true;     // leave out what is behind the shapes given to hide()
  /** The time of year, each 0..1 and all 0 by default: fresh green and more
   * flowers, turning leaves and straw, leaves fallen from the trees, and snow
   * lying on whatever faces up (nobody with a skeleton is snowed in). */
  float spring = 0.0F, autumn = 0.0F, bare = 0.0F, snow = 0.0F;
  /** How much the light from below has the land's colour (green, straw, snow):
   * 1 = out in the grass, 0 = a town of stone, where it would tint every wall. */
  float meadow = 1.0F;
  /** How bold a day is, 0..1: a deeper blue sky, darker shade beside the same
   * sun. Nights stay as they are. */
  float vivid = 0.0F;
  /** Lightens the shade of a night, 0..1: under thick clouds, or where somebody
   * has to be seen in time, such as in a fight. */
  float paleNight = 0.0F;
  /** Under a roof no snow lies and nothing gets wet. Boxes: x, z, half width, half depth, turn, and
   * the height of the roof's underside; the nearest 8 are used. */
  std::vector<float> roofs;
  /** What mirrors and water show. Each one is the world drawn once more, so
   * only so many get a picture of their own (0..3, the largest on the screen
   * first); the rest show the sky's colours. */
  int mirrors = 3;
  /** Size of the water's picture beside the 3D's, 0 = off. Mirrors, which are
   * seen sharply and fill less of the screen, get twice as much, up to 1. */
  float reflections = 0.5F;
  bool mirrorGrass = false;  // grass in them too
  /** Curved shiny things within some 15 m of the player (armour, a kettle, wet
   * stone, window panes) show what lies round the player: six sides of so many
   * dots each, one of them drawn anew with every picture. 0 = off, they show
   * the sky's colours; 128 is plenty. */
  int around = 0;
  float waves = 1.0F;        // 0 = water like a mirror, 1 = a breeze, 2 = a storm
  /** A mood: the finished picture's colours, 0..1, go through it. Three rows of
   * red, green, blue and what is added; mood() below makes one. */
  float grade[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  /** Blurs what is nearer and further than `focus` metres, 0..1: photos, talks. */
  float focus = 5.0F, blur = 0.0F;
  float flare = 0.0F;  // the sun's light playing in the lens, 0..1
  /** Eyes that get used to the light: coming out of a dark place dazzles for a
   * moment, going in it is darker at first. 0..1. */
  float adjust = 0.0F;
  /** Light coming back from lit things onto those beside them, 0..1. */
  float bounce = 0.0F;
  /** Fast turns and runs smear what is further off than `player`, 0..1. */
  float motion = 0.0F;
  /** When the 3D is drawn smaller than the window: put the big picture together
   * from the last few small ones, each seen from a slightly other spot and
   * carried along with the camera and `player`, instead of from this one alone.
   * Much closer to a full-size picture, for about the same work. */
  bool steady = false;
  /** Shows a made-up picture between every two drawn ones, half way along
   * everything's movement: twice the pictures for little work, but each drawn
   * one comes half a picture later, so what the hand does is seen later too.
   * Best where the game already draws some 50 a second or more. The game then
   * draws at half the screen's rate at most (Pc::frameRate() says so), and the
   * window waits for the screen, whatever Pc::Screen it asked for. */
  bool between = false;
  /** Hot air: x, y, z, size in metres of fires it trembles over, the nearest 8;
   * and how much it trembles far off over hot ground, 0..1. */
  std::vector<float> hot;
  float heat = 0.0F;
  /** What touches the water in this picture: rings run out from there, for some
   * 18 metres round the player. A stone `falls`: name it once, with a push of
   * 0.05 to 0.2 metres, and ring after ring follows. Whoever swims pushes with
   * every picture, some 0.5 times the seconds it took, and gets a wake.
   * `size` = how wide, metres from the middle. */
  struct Stir {
    float x = 0, z = 0, size = 0.3F, push = 0.05F;
    bool falls = true;
  };
  std::vector<Stir> stirs;
  /** For measuring what each costs: 1 = no land, 2 = nothing solid but the land
   * and whoever has a skin, 4 = no sun shadows beyond a doorway,
   * 8 = shade in corners read from the whole picture of depths, as before 2.39.0
   * (same as TYRA_PC_CORNERS_FULL=1): not less, but dearer. */
  int without = 0;
  /** How much hair (Material::Fur) a picture may have, in millions of its dots
   * times layers, the `dear` ones not counted; when more are near, they get
   * fewer layers, and then the furthest lose their hair. 0 = any amount. */
  float hairs = 0.0F;
  /** Water and grass as in nature, 0..1: lakes and rivers one sees the ground
   * through, with finer waves and much of OtherSky::deep in it, blades without bright tips, and air so
   * clear that mountains some kilometres off still stand out.
   * `grassTone` multiplies the green of all grass. */
  float natural = 0.0F, grassTone[3] = {1, 1, 1};
  /** How much one sees of the air itself in natural land, 0..5, 2 = as on a
   * fine day: every ridge steps back a little behind the one before it, mist
   * lies on low ground and water while the sun is low, and it glows towards
   * the sun. What is near stays clear. */
  float airy = 0.0F;
  /** Heavy weather, 0..1 each, all 0 by default and then free of cost. storm =
   * dark torn clouds in place of the even grey one of `clouds`, with a gap over
   * the horizon that light falls through; rain = it falls right now: rings on
   * water and puddles, and it runs down steep wet stone (`wet` says how far
   * things are soaked, first in patches and at 1 all over); banks = the fog of
   * `mist` drifts in banks, with clouds to be seen over it. */
  float storm = 0.0F, rain = 0.0F, banks = 0.0F;
  /** Which way the gap lies, x and z; both 0 = under the sun. */
  float gap[2] = {0, 0};
  /** Lightning lights the clouds from inside there (a direction from the eye,
   * and how bright, 0..1), and the land a little. */
  float flash[4] = {0, 0.3F, -1, 0};
  /** The eye is under water, 0..1 (0 = not, and then free of cost), and how
   * high that water stands there. It swallows what is far, red first, light
   * comes down in shafts and wanders in threads over the ground, and the
   * surface is seen from below. clearness = metres until hardly anything is
   * left to be seen. */
  float under = 0.0F, surface = 0.0F, clearness = 26.0F;
  /** Says whether land or a wall stands in the water at x, z: rings turn back
   * there instead of running through. Asked once for every spot that comes
   * near the player while the water moves, so what moves by itself doesn't
   * belong in it. Empty = open water everywhere. */
  std::function<bool(float x, float z)> shore;
  /** Open sea at the height of `water`, from a line on to the horizon: its waves
   * rise and fall, turn to the shore where it gets shallow, break there and run
   * up the beach. It goes by the ground picture (setGround), so the land may dip
   * under it as it likes. Lay no water of your own beyond the line, and let the
   * line lie on land, or where a river flows in; there the sea starts calm.
   * seaHeight() says how high it stands anywhere. */
  struct Sea {
    float high = 0.0F;       // of the largest waves, metres: 0 = no sea, 0.4 = a calm day, 2 = a storm
    float x = 0, z = 0;      // a spot on the line
    float out[2] = {0, 1};   // straight out to sea from there, x and z, 1 long
    float run[2] = {0, 0};   // which way the waves run far out; both 0 = to the shore
  } sea;
};
/** Colours for Scene::grade. Apply one after another with then(). */
struct Mood {
  float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  Mood then(const Mood& next) const;
  Mood part(float how) const;  // 0 = none of it, 1 = all
};
/** Tint (1, 1, 1 = none), saturation (0 = grey, 1 = as it is), contrast (the same). */
Mood mood(float red, float green, float blue, float saturation = 1.0F, float contrast = 1.0F);
/** Moves colours that somebody can't tell apart to ones they can: 1 = red looks
 * dark, 2 = red and green look alike, 3 = blue and yellow. `strong` 0..1. */
Mood tellApart(int kind, float strong = 1.0F);
/** Everything flat drawn from here on goes through this too. Stays until changed. */
void screenMood(const Mood& m);

/** What the last measured frame cost. */
struct Stats {
  float cardMs = 0.0F;  // 0 when the card cannot tell
  float frameMs = 0.0F, processorMs = 0.0F;  // from one picture to the next, and its work
  // Where that time went: shadows, things and land, grass, sky and water,
  // then glow, colours and scaling up,
  // and what mirrors and water show, which is drawn after the shadows.
  // The last: smoothing the edges, and which way moving bodies went.
  static constexpr int kSteps = 7;
  float steps[kSteps] = {};
  float betweenMs = 0.0F;  // the made-up picture (Scene::between), in cardMs too
  float scale = 1.0F;
  int width = 0, height = 0;    // size the 3D was drawn at
  int edges = 0;                // samples a dot, Scene::edges
  size_t triangles = 0, blades = 0;  // sent to the card, shadows included
  int drawn = 0, skipped = 0;   // things in the main view
  float hairs = 0;      // millions of dots times layers of Material::Fur, a rough count
  int lamps = 0;        // shining in this picture
  int lampShadows = 0, lampSides = 0;  // of those with shadows, and sixths drawn anew
  int hidden = 0;       // of the skipped, those behind a hill or a wall
  int mirrors = 0;      // pictures drawn for mirrors and water
  float hideMs = 0.0F;  // the processor's time for finding that out
  float sortMs = 0.0F;  // and for choosing what to draw, for shadows and mirrors too
};

/** Metres the sea stands over or under Scene::water at this spot and at the
 * scene's time, for whatever floats or swims. `deep` = how deep the still water
 * is there, `steep` = metres it gets deeper in one metre. Needs `sea`, `water` and `time` of the scene, nothing else. */
float seaHeight(const Scene& scene, float x, float z, float deep, float steep = 0);

/** Meshes go to the graphics card with the next picture, without a pause, so
 * they may be made and freed while playing. */
int makeMesh(const std::vector<Vertex>& v, const std::vector<uint32_t>& i);
void freeMesh(int mesh);
/** The same shape with about `part` of its triangles, for Draw::lod: seams of
 * the pictures, plain colours and joints stay right. It stops early where the
 * surface would move by more than `most` of the mesh's size. A second of work
 * for a million triangles: do it while loading. -1 when little would be saved,
 * or in a build without vendor/meshoptimizer. */
int makeSimpler(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most = 0.05F);
/** The work of makeSimpler() without its mesh, which may be done on any thread;
 * give what comes out to makeMesh(). False when little would be saved. With
 * `across` seams and hard edges may be crossed, as they always may with less
 * than 0.15 of the triangles: things put together from boxes and boards are
 * nothing but such edges, and hardly get simpler without it. */
bool simplerShape(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most, std::vector<Vertex>& outV, std::vector<uint32_t>& outI, bool across = false);
/** Nothing waits for the card: the picture travels with the next render(). */
int makeTexture(int w, int h, const unsigned char* rgba);
/** A picture already packed into blocks of 4 x 4 dots, as .dds files hold it:
 * a quarter of the memory on the card, or an eighth, and nothing to work out.
 * `blocks` holds the mips one after another, the largest first, `bytes` in all;
 * fewer than there could be is fine. BC1 has no soft alpha, BC7 looks best.
 * Colours are read as display values, like makeTexture's, so sRGB files too.
 * -1 = this card can't, or too few bytes (then nothing is made). */
enum class Packed { BC1, BC3, BC7 };
/** Does this card take packed pictures at all? */
bool packs();
int makePacked(int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes);
/** Another picture in its place, for everything that shows it: a small one first,
 * then the sharp one when somebody comes near. */
void setTexture(int texture, int w, int h, const unsigned char* rgba);
bool setPacked(int texture, int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes);
/** For what is far behind. First let go of the surfaces that use it. */
void freeTexture(int texture);
void freeSurface(int surface);
/** The house materials by name; an unknown name gives plain paint. */
Surface surfaceType(const std::string& name);
const std::vector<std::string>& surfaceTypes();
int makeSurface(const Surface& s);
int makeInstances(const std::vector<Instance>& list);
void freeInstances(int instances);
/** Changing the world while it runs (the editor's modern view): new content
 * for an id made above. */
void setMesh(int mesh, const std::vector<Vertex>& v,
             const std::vector<uint32_t>& i);
void setInstances(int instances, const std::vector<Instance>& list);
/** Overwrites instance `index` for the frame being built. */
void moveInstance(int instances, int index, const Instance& value);
/** size x size texels over worldSize metres centred on the origin: height,
 * grass density 0..1, path 0..1, bare rock 0..1. Terrain, water and grass read
 * it. May be called again. */
void setGround(int size, float worldSize, const std::vector<float>& rgba);
/** The same for a world with no end: a picture of size x size texels, one a
 * metre apart times `spacing`, that repeats. Fill in squares as they load with
 * updateGround; texel (x, z) stands at x * spacing, z * spacing metres, and
 * takes the place of whatever is `size` texels away. */
void setGroundRolling(int size, float spacing);
void updateGround(int x, int z, int w, int h, const std::vector<float>& rgba);

/** Joint matrices (column-major 4x4) for one character this frame. dirt: what is
 * on each joint, 4 numbers of 0..1: mud, soot, blood, and snow, which lies on
 * what faces up, first in flakes and then as a cover, whatever the pose. It
 * shows on every Draw with this skin that has `dirty` set to the same number of
 * joints, and flows from one joint to the next as the skin does. */
int addSkin(const float* matrices, int joints, const float* dirt = nullptr);
void add(const Draw& draw);
/** A simple shape that hides what is behind it: a hill as a few large
 * triangles, a house as a box. It is never seen itself and must stay inside
 * the thing it stands for, or that thing's surroundings vanish too early.
 * points: x, y, z... Nothing is hidden by a house one can see into. */
int makeHider(const std::vector<float>& points, const std::vector<uint32_t>& triangles);
void freeHider(int hider);
/** Hides with it this frame, wherever `instances` stand. */
void hide(int hider, int instances);
const Stats& stats();
/** Flat things over the picture for this frame, in pixels from the top left, the
 * later ones on top. Colours are red, green, blue and how solid, 0..1. */
void text(const std::string& words, float x, float y, float px, const float rgba[4], bool bold = false);
float textWidth(const std::string& words, float px, bool bold = false);
/** A box with round corners. */
void panel(float x, float y, float w, float h, float round, const float rgba[4]);
/** A picture from makeTexture, times `rgba`. `sharp`: every dot of it stays a
 * square, however large, as on an old console. setTexture() with every frame is
 * fine for a small one. Scene moods and the help for colours leave it alone. */
void picture(int texture, float x, float y, float w, float h, const float rgba[4], bool sharp = false);
/** Part of a ring: 0 is straight up, 1 once round, clockwise. */
void ring(float cx, float cy, float inner, float outer, float from, float to, const float rgba[4]);
/** Any shape whose whole rim can be seen from cx, cy: x, y, x, y... */
void blob(const std::vector<float>& rim, float cx, float cy, const float rgba[4]);
/** Lines of plain text on a dark plate. */
void label(const std::string& text, float x, float y, float size);
/** Sharp Enough: with Scene::renderScale 0 the 3D is drawn a little smaller
 * while the graphics card is short of time, and larger again when there is
 * room. A heads-up tells it that something heavy is about to start (a storm, a
 * great spell, an AI at work), so that it goes down before the first slow
 * picture instead of after it, and stays down until `release`:
 *
 *   const int token = M::brace("storm");
 *   ...
 *   M::release(token);
 *
 * It learns how low each reason needs to go. `most` caps the size by hand,
 * `seconds` ends it by itself. Keep what it learned with the game's settings:
 * bracesLearned gives lines of text, learnBraces takes them back. */
int brace(const std::string& reason, float most = -1.0F, float seconds = -1.0F);
void release(int token);
void releaseBraces();
std::string bracesLearned();
void learnBraces(const std::string& lines);
/** A file for what the driver makes of the shaders, so that only the first
 * start has to wait for it. Before the first render(). */
void keepShaders(const std::string& file);
/** What it is doing, in a line for a readout. */
std::string paceWords();
/** Starts Sharp Enough afresh with other settings, by the names in
 * pc_modern_pace.hpp: "raiseAt=0.9 settle=6". The environment's TYRA_PC_PACE
 * takes the same words. What it learned is forgotten: learnBraces after it. */
void tunePace(const std::string& settings);

/** Starts building the shaders and painting the land's textures now, on the
 * other cores and out of the way of whatever is on the screen; the first picture waits for what is left of it.
 * Call it once there is a window (and after keepShaders), before a logo or a
 * start animation. Without it the first picture does all of it. */
void warmUp();

/** Draws everything added since the last call, under the engine's 2D. */
void render(const Scene& scene);

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
