/*
# TyraX PC target - the full-screen effects (docs/pc-target.md, "Post
# effects"): heat haze, depth of field, god rays, motion blur, bloom, colour
# grading and film grain, step for step as RendererCorePostFx::apply draws them
# on the PS2 (src/renderer/core/postfx). Everything is a list of blended
# rectangles, so a target only brings a Device that draws one; the OpenGL PC
# (pc_platform.cpp) and the PS3 (vendor/tyra/ps3) share this list.
# Licensed under Apache License 2.0
*/

#pragma once

#include <cmath>

#include "renderer/core/renderer_core.hpp"
#include "renderer/core/postfx/renderer_core_postfx.hpp"

namespace Tyra {
namespace Platform {
namespace Pc {
namespace PostFx {

/** The pictures a rectangle reads from or lands in. */
enum class Image {
  Frame,     // the frame being drawn
  Half,      // half the engine's framebuffer each way
  Low0,      // an eighth each way, the PS2's two work buffers
  Low1,
  Copy,      // as large as Frame
  Previous,  // the last frame shown (read only)
  Noise,     // 64 x 64, repeats (read only)
  White,     // one colour (read only)
};

/** How it lands there: the GS's blends. `amount` is its FIX / 128. */
enum class Mix {
  Put,   // from * colour
  Lerp,  // from * colour * amount + to * (1 - amount), amount 0..1
  Add,   // to + from * colour
  Sub,   // to - from * colour
  Gain,  // to * colour * 2
};

struct Quad {
  Image from, to;
  Mix mix = Mix::Put;
  float amount = 1.0F;
  float color[3] = {1.0F, 1.0F, 1.0F};
  // Parts of the picture, 0..1 from the top left corner.
  float u0 = 0.0F, v0 = 0.0F, u1 = 1.0F, v1 = 1.0F;
  float x0 = 0.0F, y0 = 0.0F, x1 = 1.0F, y1 = 1.0F;
  bool linear = true;
  // 0..1: only where the frame's depth is this far or farther; < 0: all of it.
  float depth = -1.0F;

  Quad& tint(float r, float g, float b) {
    color[0] = r;
    color[1] = g;
    color[2] = b;
    return *this;
  }
  Quad& tint(float all) { return tint(all, all, all); }
  Quad& shift(float u, float v) {
    u0 += u;
    u1 += u;
    v0 += v;
    v1 += v;
    return *this;
  }
};

/** The film grain's picture, 64 x 64 RGBA: uploadNoise's numbers. */
inline void noise(unsigned char* rgba) {
  u32 s = 0x1234ABCDU;
  for (int i = 0; i < 64 * 64; i++) {
    s = s * 1664525U + 1013904223U;
    const u32 r = (s >> 24) & 0xFF;
    rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] =
        static_cast<unsigned char>((r * r) >> 8);
    rgba[i * 4 + 3] = 255;
  }
}

/** Four reads round each pixel, their mean. */
template <typename Device>
void four(Device& d, Image from, Image to, float u, float v) {
  const float at[4][2] = {{-u, -v}, {u, v}, {u, -v}, {-u, v}};
  for (int i = 0; i < 4; i++) {
    Quad q{from, to};
    if (i) q.mix = Mix::Lerp, q.amount = 1.0F / static_cast<float>(i + 1);
    d.draw(q.shift(at[i][0], at[i][1]));
  }
}

/** The world point's place and the sphere's size on the screen, 0..1; false
 * when it is behind or round the camera. */
inline bool onScreen(RendererCore* core,
                     const RendererCorePostFx::HeatHazeSource& h, float wide,
                     float* c, float* r) {
  const float* m = core->renderer3D.getViewProj().data;
  const auto& settings = core->getSettings();
  float p[4];
  for (int i = 0; i < 4; i++)
    p[i] = m[i] * h.x + m[4 + i] * h.y + m[8 + i] * h.z + m[12 + i];
  if (p[3] <= h.radius * 0.5F) return false;
  // The GS places x at 2048 + x / w * 2048 of its raster.
  const float to[2] = {2048.0F / settings.getRasterWidthF() * wide,
                       2048.0F / settings.getRasterHeightF()};
  for (int i = 0; i < 2; i++) {
    const float k =
        sqrtf(m[i] * m[i] + m[4 + i] * m[4 + i] + m[8 + i] * m[8 + i]);
    c[i] = 0.5F + p[i] / p[3] * to[i];
    r[i] = h.radius * k / p[3] * to[i];
  }
  return true;
}

template <typename Device>
void heatHaze(Device& d, RendererCore* core, const RendererCorePostFx& fx,
              float width, float height, float wide) {
  static unsigned int clock = 0;
  clock++;
  if (!core->renderer3D.has3D() || core->renderer3D.isForeignViewActive())
    return;
  const float t = static_cast<float>(clock) / 50.0F;
  constexpr float kStrip = 4.0F;  // rows
  const auto* sources = fx.getHeatHazeSources();
  for (int i = 0; i < RendererCorePostFx::maxHeatHazeSources; i++) {
    const auto& h = sources[i];
    float c[2], r[2];
    if (h.strength == 0 || h.radius <= 0.0F || !onScreen(core, h, wide, c, r))
      continue;
    if (r[0] * width < 2.0F || r[1] * height < 2.0F) continue;
    d.draw(Quad{Image::Frame, Image::Copy, Mix::Put});
    const float amp = 2.5F / 640.0F * (fx.getHeatHaze() / 128.0F) *
                      (h.strength / 128.0F);
    float y = (c[1] - r[1]) * height;
    y = y < 0.0F ? 0.0F : floorf(y);
    const float end = (c[1] + r[1]) * height;
    for (; y < end && y < height; y += kStrip) {
      const float dy = ((y + kStrip * 0.5F) / height - c[1]) / r[1];
      if (dy <= -1.0F || dy >= 1.0F) continue;
      const float chord = sqrtf(1.0F - dy * dy);
      const float ph = y * 0.11F - t * 7.0F + static_cast<float>(i) * 2.1F;
      const float wobble = sinf(ph) + 0.5F * sinf(ph * 2.3F + 1.7F);
      Quad q{Image::Copy, Image::Frame, Mix::Lerp, 112.0F / 128.0F};
      q.x0 = c[0] - r[0] * chord;
      q.x1 = c[0] + r[0] * chord;
      if (q.x0 < 0.0F) q.x0 = 0.0F;
      if (q.x1 > 1.0F) q.x1 = 1.0F;
      if (q.x1 <= q.x0) continue;
      q.y0 = y / height;
      q.y1 = (y + kStrip) / height;
      if (q.y1 > 1.0F) q.y1 = 1.0F;
      q.u0 = q.x0;
      q.u1 = q.x1;
      q.v0 = q.y0;
      q.v1 = q.y1;
      d.draw(q.shift(amp * chord * wobble / 1.5F, 0.0F));
    }
  }
}

template <typename Device>
void grading(Device& d, const RendererCorePostFx& fx) {
  const u8* gain = fx.gradingGain();
  const s16* lift = fx.gradingLift();
  if (gain[0] != 128 || gain[1] != 128 || gain[2] != 128)
    d.draw(Quad{Image::White, Image::Frame, Mix::Gain}.tint(
        gain[0] / 256.0F, gain[1] / 256.0F, gain[2] / 256.0F));
  float up[3], down[3];
  bool anyUp = false, anyDown = false;
  for (int c = 0; c < 3; c++) {
    const float l = static_cast<float>(lift[c]) / 255.0F;
    up[c] = l > 0.0F ? l : 0.0F;
    down[c] = l < 0.0F ? -l : 0.0F;
    anyUp |= l > 0.0F;
    anyDown |= l < 0.0F;
  }
  if (anyUp)
    d.draw(Quad{Image::White, Image::Frame, Mix::Add}.tint(up[0], up[1], up[2]));
  if (anyDown)
    d.draw(Quad{Image::White, Image::Frame, Mix::Sub}.tint(down[0], down[1],
                                                           down[2]));
  if (fx.gradingMixAmount() > 0) {
    const u8* mix = fx.gradingMixColor();
    d.draw(Quad{Image::White, Image::Frame, Mix::Lerp,
                fx.gradingMixAmount() / 128.0F}
               .tint(mix[0] / 255.0F, mix[1] / 255.0F, mix[2] / 255.0F));
  }
}

/** Draws the chosen passes (RendererCorePostFx::Pass) that are switched on.
 * `wide` is the scale the target draws x with (a window wider than the TV
 * shows more at the sides). Device: `void draw(const Quad&)` and
 * `bool hasPrevious()`. */
template <typename Device>
void run(Device& d, RendererCore* core, const RendererCorePostFx& fx,
         int passes, float wide) {
  using Fx = RendererCorePostFx;
  const auto& settings = core->getSettings();
  const float width = settings.getWidth(), height = settings.getHeight();
  const float texelU = 8.0F / width, texelV = 8.0F / height;  // of Low0/1

  // The frame in an eighth of the size. The PS2 reads 2 x 2 of every 8 x 8
  // pixels; a larger screen would drop most of the picture that way.
  auto shrink = [&]() {
    four(d, Image::Frame, Image::Half, 0.5F / width, 0.5F / height);
    four(d, Image::Half, Image::Low0, 0.25F * texelU, 0.25F * texelV);
  };

  if ((passes & Fx::PassHeatHaze) && fx.heatHazeOn())
    heatHaze(d, core, fx, width, height, wide);

  if ((passes & Fx::PassDof) && fx.getDepthOfField() > 0 &&
      fx.getFocusDistance() > 0.0F) {
    shrink();
    four(d, Image::Low0, Image::Low1, 0.5F * texelU, 0.5F * texelV);
    const float zn = settings.getNear(), zf = settings.getFar();
    auto depthAt = [&](float dist) {
      if (dist <= zn) return 0.0F;
      if (dist >= zf) return 1.0F;
      return 1.0F - zn * (zf - dist) / (dist * (zf - zn));
    };
    // Three layers, each a share of the picture that is still sharp.
    int sum = 0;
    for (int i = 1; i <= 3; i++) {
      const int target = fx.getDepthOfField() * i / 3;
      const int share = sum < 128 ? 128 * (target - sum) / (128 - sum) : 0;
      sum = target;
      if (share <= 0) continue;
      Quad q{Image::Low1, Image::Frame, Mix::Lerp, share / 128.0F};
      q.depth = depthAt(fx.getFocusDistance() +
                        fx.getFocusRange() * static_cast<float>(i - 1) / 3.0F);
      d.draw(q);
    }
  }

  // God rays are pulled out of the picture away from the sun. The PS2 cannot
  // read left of or above it, so there a sun that leaves by those edges takes
  // its rays along; here they fade over the first tenth. Without that, lamps
  // come out as loose copies of themselves (the lighting example).
  const float sunU = 0.5F + (fx.getSunX() / width - 0.5F) * wide;
  const float sunV = fx.getSunY() / height;
  float rays = fx.getSunVisibility();
  const float outside = sunU < sunV ? sunU : sunV;
  if (outside < 0.0F) rays *= outside > -0.1F ? 1.0F + outside * 10.0F : 0.0F;
  if ((passes & Fx::PassGodRays) && fx.getGodRays() > 0 && rays > 0.01F) {
    shrink();
    d.draw(Quad{Image::White, Image::Low0, Mix::Sub}.tint(150.0F / 255.0F));
    d.draw(Quad{Image::Low0, Image::Low1, Mix::Put}.tint(2.0F));
    // Far off the other edges the zoom keeps a sane centre.
    const float u = sunU > 3.0F ? 3.0F : sunU, v = sunV > 3.0F ? 3.0F : sunV;
    constexpr float kZoom = 0.72F;
    Image from = Image::Low1, to = Image::Low0;
    for (int i = 0; i < 2; i++) {
      Quad zoom{from, to, Mix::Put};
      zoom.u0 = u * (1.0F - kZoom);
      zoom.v0 = v * (1.0F - kZoom);
      zoom.u1 = zoom.u0 + kZoom;
      zoom.v1 = zoom.v0 + kZoom;
      d.draw(zoom);
      d.draw(Quad{from, to, Mix::Add}.tint(0.5F));
      const Image t = from;
      from = to;
      to = t;
    }
    float f = fx.getGodRays() * rays * 0.5F / 128.0F;
    if (f > 1.0F) f = 1.0F;
    d.draw(Quad{from, Image::Frame, Mix::Add}.tint(f));
  }

  if ((passes & Fx::PassMotionBlur) && fx.getMotionBlur() > 0 &&
      d.hasPrevious()) {
    const int f = fx.getMotionBlur() > 128 ? 128 : fx.getMotionBlur();
    Quad q{Image::Previous, Image::Frame, Mix::Lerp, f / 128.0F};
    q.linear = false;
    d.draw(q);
  }

  if ((passes & Fx::PassBloom) && fx.getBloomStrength() > 0) {
    shrink();
    if (fx.getBloomThreshold() > 0)
      d.draw(Quad{Image::White, Image::Low0, Mix::Sub}.tint(
          fx.getBloomThreshold() / 255.0F));
    Image from = Image::Low0, to = Image::Low1;
    for (int i = 0; i < fx.getBloomSpread(); i++) {
      const float o = 0.5F * static_cast<float>(1 << i);
      four(d, from, to, o * texelU, o * texelV);
      const Image t = from;
      from = to;
      to = t;
    }
    d.draw(Quad{from, Image::Frame, Mix::Add}.tint(fx.getBloomStrength() /
                                                   128.0F));
  }

  if ((passes & Fx::PassGrading) && fx.gradingOn()) grading(d, fx);

  if ((passes & Fx::PassGrain) && fx.getGrain() > 0) {
    static u32 rng = 0x2545F491U;
    const float f = (fx.getGrain() > 1 ? fx.getGrain() >> 1 : 1) / 128.0F;
    for (Mix mix : {Mix::Sub, Mix::Add}) {
      rng = rng * 1664525U + 1013904223U;
      Quad q{Image::Noise, Image::Frame, mix};
      q.u1 = width / 64.0F;
      q.v1 = height / 64.0F;
      q.linear = false;
      d.draw(q.shift(((rng >> 8) & 63) / 64.0F, ((rng >> 16) & 63) / 64.0F)
                 .tint(f));
    }
  }
}

}  // namespace PostFx
}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra
