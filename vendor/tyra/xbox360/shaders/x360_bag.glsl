// TyraX Xbox 360 target: one static-pipeline bag, the GLSL twin of
// vendor/tyra/ps3/shaders/ps3_bag.cgh (docs/xbox360-target.md). CMakeLists.txt
// puts "#version 450" and one of these in front of it, a program for each kind:
//   LIT      directional lights + ambient on the normal
//   ENV      a matcap reflection: the normal picks the texel
//   LIGHTS   five dynamic (spot / point) lights are added to the colour
// xost, the open shader compiler, takes no early return, 64 registers and no
// bitwise work, so everything here is straight-line arithmetic.
layout(location = 0) in vec4 aPos;
layout(location = 1) in vec4 aColor;  // LIT: the normal
layout(location = 2) in vec4 aUV;
layout(location = 0) out vec4 vColor;
layout(location = 1) out vec4 vUV;
layout(location = 2) out vec4 vFog;

layout(push_constant) uniform Push {
  mat4 model;
  mat4 viewProj;
  vec4 scale;
  vec4 fog;       // scale, offset; offset < 0 = no fog
  vec4 fogColor;  // 0..1
  vec4 single;    // one colour for the bag; w < 0: aColor has one a corner
#if defined(LIT)
  vec4 dirs[3];
  vec4 cols[4];
#elif defined(ENV)
  vec4 envRight;
  vec4 envUp;
#elif defined(LIGHTS)
  vec4 spot[15];
#endif
} u;

#ifdef LIGHTS
vec3 oneLight(vec3 at, vec4 a, vec4 b, vec4 c) {
  vec3 d = at - a.xyz;
  float dist2 = dot(d, d);
  float t = max(dot(d, b.xyz), 0.0);
  float cone = clamp((t * t - b.w * dist2) * a.w, 0.0, 1.0);
  float axial = clamp(1.0 - dist2 * c.w, 0.0, 1.0);
  return c.xyz * (cone * axial);
}
#endif

void main() {
  vec4 world = u.model * vec4(aPos.xyz, 1.0);
  vec4 c = u.viewProj * world;
  // Tyra's projection: raster units, y down, depth falling away from the eye.
  // The 360 keeps depth 0..1 where OpenGL keeps -1..1.
  gl_Position = vec4(c.x * u.scale.x, c.y * u.scale.y, (c.w - c.z) * 0.5, c.w);
#ifdef LIT
  vec3 n = (u.model * vec4(aColor.xyz, 0.0)).xyz;
  vec3 i = u.dirs[0].xyz * n.x + u.dirs[1].xyz * n.y + u.dirs[2].xyz * n.z;
  i = min(max(i, u.cols[3].www), vec3(1.0));
  vec4 color = vec4(u.cols[3].xyz + u.cols[0].xyz * i.x + u.cols[1].xyz * i.y +
                    u.cols[2].xyz * i.z, 128.0);
#else
  float many = step(u.single.w, -0.5);
  vec4 color = mix(u.single, aColor, many);
#endif
#ifdef LIGHTS
  color.xyz += oneLight(world.xyz, u.spot[0], u.spot[1], u.spot[2]);
  color.xyz += oneLight(world.xyz, u.spot[3], u.spot[4], u.spot[5]);
  color.xyz += oneLight(world.xyz, u.spot[6], u.spot[7], u.spot[8]);
  color.xyz += oneLight(world.xyz, u.spot[9], u.spot[10], u.spot[11]);
  color.xyz += oneLight(world.xyz, u.spot[12], u.spot[13], u.spot[14]);
#endif
  vColor = min(max(color, vec4(0.0)), vec4(255.0)) / 128.0;
  float clear = clamp((c.w * u.fog.x + u.fog.y) / 255.0, 0.0, 1.0);
  vFog = vec4(u.fogColor.xyz, max(clear, step(u.fog.y, -0.0001)));
#ifdef ENV
  vUV = vec4(0.5 + 0.5 * dot(aUV.xyz, u.envRight.xyz),
             0.5 - 0.5 * dot(aUV.xyz, u.envUp.xyz), 1.0, 0.0);
#else
  float q = aUV.z + step(abs(aUV.z), 0.000001);
  vUV = vec4(aUV.xy, q, 0.0);
#endif
}
