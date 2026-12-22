#version 450
// The VU1 static-pipeline programs as a Vulkan vertex shader: the same maths
// as kVertex in src/pc_platform.cpp (the OpenGL backend) - keep them in step.
layout(location = 0) in vec4 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec4 aUV;
layout(location = 3) in vec4 aNormal;
layout(set = 0, binding = 0, std140) uniform Bag {
  mat4 model;
  mat4 viewProj;
  vec4 scale;
  vec4 singleColor;
  vec4 lightDirs[3];
  vec4 lightCols[4];
  vec4 envRight;
  vec4 envUp;
  vec4 spot[15];  // per light: position + invSoft, direction + cosCut2, colour + invRange2
  vec4 fog;       // scale, offset; offset < 0 = no fog for this bag
  vec4 fogColor;
  ivec4 flags;    // lit, use the single colour, env map, light count
  ivec4 flags2;   // textured, alpha test
} u;
layout(location = 0) out vec4 vColor;
layout(location = 1) out vec3 vUV;  // S, T, Q
layout(location = 2) out float vFog;
void main() {
  vec4 world = u.model * vec4(aPos.xyz, 1.0);
  vec4 c = u.viewProj * world;
  // Raster units with y down and depth falling away from the eye. Vulkan's
  // depth is 0..1, so OpenGL's -c.z in -w..w becomes (w - c.z) / 2.
  gl_Position = vec4(c.x * u.scale.x, c.y * u.scale.y, (c.w - c.z) * 0.5, c.w);
  vec4 color = u.flags.y == 1 ? u.singleColor : aColor;
  if (u.flags.x == 1) {
    vec3 n = mat3(u.model) * aNormal.xyz;
    vec3 i = u.lightDirs[0].xyz * n.x + u.lightDirs[1].xyz * n.y +
             u.lightDirs[2].xyz * n.z;
    i = clamp(i, vec3(u.lightCols[3].w), vec3(1.0));
    vec3 lit = u.lightCols[3].rgb + u.lightCols[0].rgb * i.x +
               u.lightCols[1].rgb * i.y + u.lightCols[2].rgb * i.z;
    color = vec4(clamp(lit, 0.0, 255.0), 128.0);
  } else if (u.flags.z == 0) {
    for (int k = 0; k < u.flags.w; k++) {
      vec3 d = world.xyz - u.spot[k * 3].xyz;
      float dist2 = dot(d, d);
      float t = max(dot(d, u.spot[k * 3 + 1].xyz), 0.0);
      float cone = clamp((t * t - u.spot[k * 3 + 1].w * dist2) * u.spot[k * 3].w,
                         0.0, 1.0);
      float axial = clamp(1.0 - dist2 * u.spot[k * 3 + 2].w, 0.0, 1.0);
      color.rgb += u.spot[k * 3 + 2].rgb * (cone * axial);
    }
    color.rgb = min(color.rgb, vec3(255.0));
  }
  vColor = color;
  vFog = u.fog.y < 0.0 ? 1.0
                       : clamp(c.w * u.fog.x + u.fog.y, 0.0, 255.0) / 255.0;
  vUV = u.flags.z == 1
            ? vec3(0.5 + 0.5 * dot(aUV.xyz, u.envRight.xyz),
                   0.5 - 0.5 * dot(aUV.xyz, u.envUp.xyz), 1.0)
            : vec3(aUV.xy, abs(aUV.z) < 1e-6 ? 1.0 : aUV.z);
}
