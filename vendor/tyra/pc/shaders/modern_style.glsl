// The painterly look, in one place (docs/pc-style.md). Every shader that lights
// something uses these, so changing one changes the whole world alike.

// How drawn the light is: 0 = like a photograph, 1 = flat light and shade.
const float kPainted = 0.55;
// Where light turns to shade, as the cosine of the angle to the sun. Narrower
// is more like a comic, wider is softer.
const vec2 kEdge = vec2(-0.05, 0.35);
// The same for full cel shading (Scene::cel = 1).
const vec2 kCelEdge = vec2(0.04, 0.12);
// The one colour of all shade by day, in full cel shading.
const vec3 kCelShade = vec3(0.52, 0.60, 0.86);
// A thin bright edge that lifts shapes off the background.
const float kRim = 0.22;
// Light that comes from no side in particular to thin hair (Surface::fine):
// how much of the sky's. Without it a grey coat turns black in the shade.
const float kCoat = 1.05;
// Shade is never grey or black: warm from the ground, blue from the sky.
const vec3 kDayGround = vec3(0.36, 0.33, 0.27), kNightGround = vec3(0.018, 0.022, 0.034);
const vec3 kDaySky = vec3(0.40, 0.42, 0.42), kNightSky = vec3(0.030, 0.045, 0.085);

// Grass, on the land and as blades: one colour for both, so the blades melt
// into the ground they stand on.
const vec3 kGrassDeep = vec3(0.225, 0.345, 0.150), kGrassBright = vec3(0.410, 0.480, 0.225);

// The time of year (Scene::spring, autumn, bare, snow): what the green is
// multiplied by in spring, dry grass, and leaves from first turned to last.
const vec3 kSpringGrass = vec3(0.95, 1.05, 0.90), kStraw = vec3(0.560, 0.450, 0.230);
const vec3 kLeafFirst = vec3(0.78, 0.60, 0.16), kLeafThen = vec3(0.80, 0.40, 0.12), kLeafLast = vec3(0.62, 0.20, 0.12);
const vec3 kSnow = vec3(0.74, 0.80, 0.90);
