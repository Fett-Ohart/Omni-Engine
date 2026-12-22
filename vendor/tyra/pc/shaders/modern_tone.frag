#version 450
layout(set = 0, binding = 0) uniform sampler2D uScene;  // HDR, with mips
layout(set = 1, binding = 0) uniform sampler2D uCorner;  // shade in corners, sun rays
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(push_constant) uniform P {
  vec4 size;  // drawn w h, image w h
  vec4 how;   // corners, rays, ink, 0
  vec4 sun;   // its colour
} p;
float depth(vec2 uv) { return textureLod(uDepth, uv, 0.0).r; }
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
  // The scene may fill only the top left part of its image.
  vec2 part = p.size.xy / p.size.zw, uv = vUV * part;
  vec4 seen = textureLod(uScene, uv, 0.0);
  vec3 c = seen.rgb;
  vec2 corner = textureLod(uCorner, uv, 0.0).rg;
  // Shade in corners is blue, like the sky that still reaches them.
  c *= mix(vec3(1.0), mix(vec3(0.26, 0.31, 0.44), vec3(1.0), corner.r), p.how.x * (1.0 - 0.5 * min(p.how.z, 1.0)));
  if (p.how.z > 0.0 && seen.a > 0.5) {
    // Depth here is 1 / distance, which runs straight over any flat thing: a
    // bend in it is an edge.
    float d = depth(uv);
    vec2 px = max(p.size.y / 720.0, 1.0) / p.size.zw;
    float bend = abs(depth(uv - vec2(px.x, 0)) + depth(uv + vec2(px.x, 0)) - 2.0 * d) +
                 abs(depth(uv - vec2(0, px.y)) + depth(uv + vec2(0, px.y)) - 2.0 * d);
    float line = smoothstep(0.025, 0.09, bend / max(d, 1e-6));
    line *= smoothstep(0.0011, 0.0035, d) * p.how.z;  // gone by 90 m
    line *= clamp(seen.a * 2.0 - 1.0, 0.0, 1.0);  // and in fog
    c *= mix(vec3(1.0), vec3(0.12, 0.09, 0.10), line);
  }
  vec3 glow = vec3(0.0);
  for (int i = 2; i < 6; i++) {
    vec2 px = 0.5 / vec2(textureSize(uScene, i));
    for (int k = 0; k < 4; k++) {
      vec2 at = uv + px * vec2(k % 2 == 0 ? -1 : 1, k < 2 ? -1 : 1);
      glow += textureLod(uScene, min(at, max(part - px * 2.0, px)), float(i)).rgb;
    }
  }
  c = mix(c, glow / 16.0, 0.10);
  c += p.sun.rgb * corner.g * p.how.y;
  c *= 0.92;
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  c = clamp(c, 0.0, 1.0);
  c = pow(c, vec3(1.0 / 2.2));
  // The darkest places keep a little blue: never black.
  c += vec3(0.030, 0.036, 0.055) * pow(1.0 - c, vec3(3.0));
  c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.06);
  vec2 q = vUV - 0.5;
  c *= 1.0 - dot(q, q) * 0.28;
  outColor = vec4(c, 1.0);
}
