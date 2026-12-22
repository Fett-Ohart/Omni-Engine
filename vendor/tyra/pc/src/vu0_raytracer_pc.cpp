/*
# TyraX PC target - stands in for src/renderer/rt/vu0_raytracer.cpp
# (docs/pc-target.md, docs/raytraced-reflections.md). The PS2 traces the
# mirror with a VU0 microprogram; every other platform traces the same proxies
# with the same rules here, in plain C++. The setters and the texture sampler
# are the engine file's own (which cannot be built off the PS2), and trace()
# follows vu0_rt_kernel.vclpp: change them together.
# Licensed under Apache License 2.0
*/

#include <math.h>

#include <cstring>

#include "debug/debug.hpp"
#include "renderer/rt/vu0_raytracer.hpp"

namespace Tyra {

namespace {

// The kernel's constants (its qwords 7 and 8).
constexpr float kAmbient = 0.30F;
constexpr float kDiffuse = 0.70F;
constexpr float kEps = 0.01F;
constexpr float kEpsDet = 1e-8F;

inline float dot3(const float* a, const float* b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** 0.30 + 0.70 * max(N.L, 0). */
inline float lambert(const float* n, const float* light) {
  const float d = dot3(n, light);
  return kAmbient + kDiffuse * (d > 0.0F ? d : 0.0F);
}

/**
 * Nearest-neighbor sample of a loaded texture's pixels, as 0..255 floats. The
 * storage is the PNG loader's (see the engine file's own sampler).
 */
void sampleTextureNearest(const Texture* t, float u, float v, float* rgb) {
  rgb[0] = rgb[1] = rgb[2] = 128.0F;
  const TextureData* c = t->core;
  if (c == nullptr || c->data == nullptr) return;
  u -= floorf(u);
  v -= floorf(v);
  int x = static_cast<int>(u * c->width);
  int y = static_cast<int>(v * c->height);
  if (x >= c->width) x = c->width - 1;
  if (y >= c->height) y = c->height - 1;
  const unsigned char* d = c->data;
  const int i = y * c->width + x;
  const unsigned char* px = nullptr;
  switch (c->bpp) {
    case bpp32:
      px = d + i * 4;
      break;
    case bpp24:
      px = d + i * 3;
      break;
    case bpp8: {
      if (t->clut == nullptr || t->clut->data == nullptr) break;
      int p = d[i];
      if ((p & 0x18) == 0x08)
        p += 8;
      else if ((p & 0x18) == 0x10)
        p -= 8;
      px = t->clut->data + p * 4;
      break;
    }
    case bpp4: {
      if (t->clut == nullptr || t->clut->data == nullptr) break;
      const unsigned char b = d[i >> 1];
      const int p = (x & 1) ? (b >> 4) & 0xF : b & 0xF;
      px = t->clut->data + p * 4;
      break;
    }
    default:
      break;
  }
  if (px == nullptr) return;
  for (int k = 0; k < 3; k++) rgb[k] = px[k];
}

}  // namespace

void Vu0Raytracer::init() { uploaded = true; }

void Vu0Raytracer::setEye(const Vec4& eyeMirrored) {
  eye[0] = eyeMirrored.x;
  eye[1] = eyeMirrored.y;
  eye[2] = eyeMirrored.z;
}

void Vu0Raytracer::setLight(const Vec4& dirTowardLight) {
  light[0] = dirTowardLight.x;
  light[1] = dirTowardLight.y;
  light[2] = dirTowardLight.z;
}

void Vu0Raytracer::setSky(const Color& top, const Color& bottom) {
  skyTop[0] = top.r;
  skyTop[1] = top.g;
  skyTop[2] = top.b;
  skyBot[0] = bottom.r;
  skyBot[1] = bottom.g;
  skyBot[2] = bottom.b;
}

void Vu0Raytracer::setSpheres(const Vu0RtSphere* spheres, int count) {
  sphereCount = count > MaxSpheres ? MaxSpheres : (count < 0 ? 0 : count);
  for (int i = 0; i < sphereCount; i++) {
    sph[i][0] = spheres[i].center.x;
    sph[i][1] = spheres[i].center.y;
    sph[i][2] = spheres[i].center.z;
    sph[i][3] = spheres[i].radius * spheres[i].radius;
    sphCol[i][0] = spheres[i].color.r;
    sphCol[i][1] = spheres[i].color.g;
    sphCol[i][2] = spheres[i].color.b;
    sphCol[i][3] = 0.0F;
  }
}

void Vu0Raytracer::setBoxes(const Vu0RtBox* boxes, int count) {
  boxCount = count > MaxBoxes ? MaxBoxes : (count < 0 ? 0 : count);
  for (int i = 0; i < boxCount; i++) {
    boxMin[i][0] = boxes[i].min.x;
    boxMin[i][1] = boxes[i].min.y;
    boxMin[i][2] = boxes[i].min.z;
    boxMin[i][3] = 0.0F;
    boxMax[i][0] = boxes[i].max.x;
    boxMax[i][1] = boxes[i].max.y;
    boxMax[i][2] = boxes[i].max.z;
    boxMax[i][3] = 0.0F;
    boxCol[i][0] = boxes[i].color.r;
    boxCol[i][1] = boxes[i].color.g;
    boxCol[i][2] = boxes[i].color.b;
    boxCol[i][3] = 0.0F;
  }
}

// Records pack group 0 first, then group 1 - set group 0 BEFORE group 1
// each frame (the generated game does; a group-0 resize silently shifts
// group 1's records otherwise).
void Vu0Raytracer::setTriangles(int group, const Vu0RtTriangle* tris,
                                int count, const Texture* texture,
                                const Color& fallback) {
  if (group < 0 || group >= MaxGroups) return;
  const int avail = MaxTriangles - (group == 1 ? grpCount[0] : 0);
  if (count > avail) count = avail;
  if (count < 0) count = 0;
  grpCount[group] = count;
  grpTex[group] = texture;
  grpFallback[group] = static_cast<u32>(fallback.r) |
                       (static_cast<u32>(fallback.g) << 8) |
                       (static_cast<u32>(fallback.b) << 16) | 0x80000000U;

  const int base = group == 1 ? grpCount[0] : 0;
  float cx = 0.0F, cy = 0.0F, cz = 0.0F;
  int kept = 0;
  for (int i = 0; i < count; i++) {
    const Vu0RtTriangle& s = tris[i];
    const float e1[3] = {s.b.x - s.a.x, s.b.y - s.a.y, s.b.z - s.a.z};
    const float e2[3] = {s.c.x - s.a.x, s.c.y - s.a.y, s.c.z - s.a.z};
    // N = e1 x e2 (t + the shade normal); A/B = the dual basis so the
    // kernel gets barycentrics from two dot products: u = (H - v0).A
    const float n[3] = {e1[1] * e2[2] - e1[2] * e2[1],
                        e1[2] * e2[0] - e1[0] * e2[2],
                        e1[0] * e2[1] - e1[1] * e2[0]};
    const float nn = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
    if (nn < 1e-12F) continue;  // degenerate triangle
    const float inv = 1.0F / nn;
    const float a[3] = {(e2[1] * n[2] - e2[2] * n[1]) * inv,
                        (e2[2] * n[0] - e2[0] * n[2]) * inv,
                        (e2[0] * n[1] - e2[1] * n[0]) * inv};
    const float b[3] = {(n[1] * e1[2] - n[2] * e1[1]) * inv,
                        (n[2] * e1[0] - n[0] * e1[2]) * inv,
                        (n[0] * e1[1] - n[1] * e1[0]) * inv};
    float* r0 = tri[(base + kept) * 4];
    r0[0] = s.a.x, r0[1] = s.a.y, r0[2] = s.a.z, r0[3] = 0.0F;
    float* r1 = tri[(base + kept) * 4 + 1];
    r1[0] = n[0], r1[1] = n[1], r1[2] = n[2], r1[3] = 0.0F;
    float* r2 = tri[(base + kept) * 4 + 2];
    r2[0] = a[0], r2[1] = a[1], r2[2] = a[2], r2[3] = 0.0F;
    float* r3 = tri[(base + kept) * 4 + 3];
    r3[0] = b[0], r3[1] = b[1], r3[2] = b[2], r3[3] = 0.0F;
    float* uv = triUV[base + kept];
    uv[0] = s.ua, uv[1] = s.ub - s.ua, uv[2] = s.uc - s.ua;
    uv[3] = s.va, uv[4] = s.vb - s.va, uv[5] = s.vc - s.va;
    cx += s.a.x + s.b.x + s.c.x;
    cy += s.a.y + s.b.y + s.c.y;
    cz += s.a.z + s.b.z + s.c.z;
    ++kept;
  }
  const int srcCount = count;
  grpCount[group] = kept;
  count = kept;
  // Bounding sphere: vertex-average center, max-distance radius over the
  // ORIGINAL input (a superset of the kept set - degenerates were skipped
  // above but their vertices are real model positions). Cheap and never
  // too small - the kernel only uses it as an early-out.
  if (kept > 0) {
    const float inv = 1.0F / (kept * 3);
    cx *= inv, cy *= inv, cz *= inv;
    float r2 = 0.0F;
    for (int i = 0; i < srcCount; i++) {
      const Vec4* vs[3] = {&tris[i].a, &tris[i].b, &tris[i].c};
      for (int k = 0; k < 3; k++) {
        const float dx = vs[k]->x - cx, dy = vs[k]->y - cy,
                    dz = vs[k]->z - cz;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > r2) r2 = d2;
      }
    }
    grpBound[group][0] = cx;
    grpBound[group][1] = cy;
    grpBound[group][2] = cz;
    grpBound[group][3] = r2 * 1.02F + 0.01F;
  } else {
    grpBound[group][0] = grpBound[group][1] = grpBound[group][2] = 0.0F;
    grpBound[group][3] = 0.0F;  // r^2 = 0: the bound test always misses
  }
}

void Vu0Raytracer::kickRowAndWait() {}
u32 Vu0Raytracer::resolveTexel(s32, s32, s32, s32) { return 0x80808080U; }

void Vu0Raytracer::trace(const Vec4& origin, const Vec4& du, const Vec4& dv,
                         u32* out, int size) {
  TYRA_ASSERT(size > 0 && size <= MaxSize,
              "Vu0Raytracer::trace size must be 1..512");
  for (int row = 0; row < size; row++) {
    for (int col = 0; col < size; col++) {
      const float pos[3] = {origin.x + dv.x * row + du.x * col,
                            origin.y + dv.y * row + du.y * col,
                            origin.z + dv.z * row + du.z * col};
      float rd[3] = {pos[0] - eye[0], pos[1] - eye[1], pos[2] - eye[2]};
      const float len = sqrtf(dot3(rd, rd));
      const float inv = len > 0.0F ? 1.0F / len : 0.0F;
      for (float& r : rd) r *= inv;

      // Sky: by the ray's upward component.
      const float up = rd[1] < 0.0F ? 0.0F : (rd[1] > 1.0F ? 1.0F : rd[1]);
      float rgb[3];
      for (int k = 0; k < 3; k++)
        rgb[k] = skyBot[k] + (skyTop[k] - skyBot[k]) * up;
      float best = 1e30F;

      int hitSphere = -1;
      for (int i = 0; i < sphereCount; i++) {
        const float oc[3] = {sph[i][0] - pos[0], sph[i][1] - pos[1],
                             sph[i][2] - pos[2]};
        const float b = dot3(oc, rd);
        const float disc = b * b - dot3(oc, oc) + sph[i][3];
        if (disc <= 0.0F) continue;
        const float t = b - sqrtf(disc);
        if (t <= kEps || t >= best) continue;
        best = t;
        hitSphere = i;
      }
      if (hitSphere >= 0) {
        const float* c = sph[hitSphere];
        float n[3];
        for (int k = 0; k < 3; k++) n[k] = pos[k] + rd[k] * best - c[k];
        const float nn = dot3(n, n);
        const float ni = 1.0F / sqrtf(nn > kEps ? nn : kEps);
        for (float& v : n) v *= ni;
        const float shade = lambert(n, light);
        for (int k = 0; k < 3; k++) rgb[k] = sphCol[hitSphere][k] * shade;
      }

      for (int i = 0; i < boxCount; i++) {
        float tn = -1e30F, tf = 1e30F;
        int axis = 0;
        bool miss = false;
        for (int k = 0; k < 3; k++) {
          if (fabsf(rd[k]) < 1e-12F) {  // parallel to this pair of faces
            if (pos[k] < boxMin[i][k] || pos[k] > boxMax[i][k]) miss = true;
            continue;
          }
          const float ta = (boxMin[i][k] - pos[k]) / rd[k];
          const float tb = (boxMax[i][k] - pos[k]) / rd[k];
          const float lo = ta < tb ? ta : tb;
          const float hi = ta < tb ? tb : ta;
          if (lo > tn) {
            tn = lo;
            axis = k;
          }
          if (hi < tf) tf = hi;
        }
        if (miss || tn <= kEps || tf <= tn || tn >= best) continue;
        best = tn;
        float n[3] = {0.0F, 0.0F, 0.0F};
        n[axis] = rd[axis] > 0.0F ? -1.0F : 1.0F;
        const float shade = lambert(n, light);
        for (int k = 0; k < 3; k++) rgb[k] = boxCol[i][k] * shade;
      }

      int hitTri = -1, hitGroup = 0;
      float hitU = 0.0F, hitV = 0.0F;
      for (int g = 0, first = 0; g < MaxGroups; first += grpCount[g++]) {
        if (grpCount[g] == 0) continue;
        // The group's bounding sphere: the way out must lie ahead, so a ray
        // that starts inside counts too.
        const float oc[3] = {grpBound[g][0] - pos[0], grpBound[g][1] - pos[1],
                             grpBound[g][2] - pos[2]};
        const float b = dot3(oc, rd);
        const float disc = b * b - dot3(oc, oc) + grpBound[g][3];
        if (disc <= 0.0F || b + sqrtf(disc) <= 0.0F) continue;
        for (int i = first; i < first + grpCount[g]; i++) {
          const float* v0 = tri[i * 4];
          const float* n = tri[i * 4 + 1];
          const float det = dot3(rd, n);
          if (fabsf(det) <= kEpsDet) continue;
          const float toV0[3] = {v0[0] - pos[0], v0[1] - pos[1],
                                 v0[2] - pos[2]};
          const float t = dot3(toV0, n) / det;
          if (t <= kEps || t >= best) continue;
          float h[3];  // the hit, from v0
          for (int k = 0; k < 3; k++) h[k] = rd[k] * t - toV0[k];
          const float u = dot3(h, tri[i * 4 + 2]);
          const float v = dot3(h, tri[i * 4 + 3]);
          if (u < 0.0F || v < 0.0F || u + v > 1.0F) continue;
          best = t;
          hitTri = i;
          hitGroup = g;
          hitU = u;
          hitV = v;
        }
      }
      if (hitTri >= 0) {
        float n[3];
        std::memcpy(n, tri[hitTri * 4 + 1], sizeof(n));
        const float ni =
            (dot3(n, rd) > 0.0F ? -1.0F : 1.0F) / sqrtf(dot3(n, n));
        for (float& v : n) v *= ni;
        const float shade = lambert(n, light) * (255.0F / 256.0F);
        if (grpTex[hitGroup] != nullptr) {
          const float* uv = triUV[hitTri];
          sampleTextureNearest(grpTex[hitGroup],
                               uv[0] + hitU * uv[1] + hitV * uv[2],
                               uv[3] + hitU * uv[4] + hitV * uv[5], rgb);
        } else {
          for (int k = 0; k < 3; k++)
            rgb[k] = (float)((grpFallback[hitGroup] >> (8 * k)) & 0xFF);
        }
        for (float& v : rgb) v *= shade;
      }

      // Bytes in the texture's order (R, G, B, A), whichever end the console
      // keeps first in a number.
      u8 c[4] = {0, 0, 0, 0x80};
      for (int k = 0; k < 3; k++)
        c[k] = (u8)(rgb[k] < 0.0F ? 0.0F : (rgb[k] > 255.0F ? 255.0F : rgb[k]));
      std::memcpy(&out[row * size + col], c, 4);
    }
  }
}

}  // namespace Tyra
