/*
 * The passes over the finished 3D: soft shade in corners, sun rays, light
 * caught by the air, glow, outlines, tone mapping and the mood. After the end
 * of render() in vendor/tyra/pc/src/pc_modern_vk.cpp; the numbers are the PC's.
 *
 * The 3D is drawn into the engine's own picture with its colours squeezed
 * (kept() in shaders/ps3_modern.cgh). finish() takes a copy, works on that, and
 * draws the result back over it. Included by ps3_modern.cpp only.
 */
#pragma once

// A picture the chip draws into and then reads.
struct Sheet {
  TyraPs3::Surface surface;
  TyraPs3::TextureImage image;
  int mostW = 0, mostH = 0;
  /** w and h of it are used, of room for bigW and bigH. */
  bool size(int w, int h, bool wide, int bigW, int bigH) {
    if (image.memory && mostW == bigW && mostH == bigH) {
      image.width = surface.width = w, image.height = surface.height = h;
      return true;
    }
    mostW = bigW, mostH = bigH;
    letGo(image.memory);
    const u32 pitch = (static_cast<u32>(bigW) * (wide ? 8 : 4) + 63) & ~63U;
    image = {}, surface = {};
#ifdef TYRA_XBOX360  // in tiles of 32 x 32 dots
    image.memory = cardMemory(TyraPs3::tiledBytes(bigW, bigH, wide), &image.offset);
#else
    image.memory = cardMemory(pitch * static_cast<u32>(bigH), &image.offset);
#endif
    if (!image.memory) return false;
    image.linear = true, image.pitch = pitch, image.width = w, image.height = h;
    if (wide) image.format = GCM_TEXTURE_FORMAT_W16_Z16_Y16_X16_FLOAT;
    surface.colorOffset = image.offset, surface.colorPitch = pitch, surface.width = w, surface.height = h, surface.wide = wide;
    // Nothing here tests depth, but the chip wants to be told of some.
    surface.depthOffset = TyraPs3::nextShown().depthOffset, surface.depthPitch = TyraPs3::nextShown().depthPitch;
    if (wide) surface.depthPitch = std::max(surface.depthPitch, pitch);
    return true;
  }
};
Sheet sceneCopy, cornerSheet, softSheet, glowSheet[4];

struct Finish {
  V3 eye, forward, right, up, disc, sun;
  float tanX, tanY, nearAt, farAt, light[3];
  bool isDay;
  const M4* viewProj;
  const float *nearRows, *tiles, *second, *third, *deep;
};

// One triangle over the whole of what is drawn into, u and v from 0 to 1.
void fullScreen(FragmentKind which) {
  useFragment(which);
  rsxDrawVertexArray(gpu(), GCM_TYPE_TRIANGLES, 0, 3);
}

bool sheetsFor(int w, int h) {
  const TyraPs3::Surface& whole = TyraPs3::backBuffer();
  const int bigW = whole.width, bigH = whole.height;
  bool room = sceneCopy.size(w, h, false, bigW, bigH) && cornerSheet.size(w / 2, h / 2, false, bigW / 2, bigH / 2) && softSheet.size(w / 2, h / 2, false, bigW / 2, bigH / 2);
  for (int k = 0; k < 4; k++) room = room && glowSheet[k].size(std::max(w >> (k + 2), 1), std::max(h >> (k + 2), 1), true, std::max(bigW >> (k + 2), 1), std::max(bigH >> (k + 2), 1));
  return room;
}

bool finish(const Scene& sc, const Finish& f, const TyraPs3::Surface& to) {
  const TyraPs3::Surface& whole = TyraPs3::backBuffer();
  const int w = to.width, h = to.height, bigW = whole.width, bigH = whole.height;
  const bool room = sheetsFor(w, h);
  u32 offset = 0;
  auto* v = room ? static_cast<float*>(TyraPs3::stream(3 * 16, &offset)) : nullptr;
  if (!v) return false;
  const float corners[12] = {-1, -1, 0, 1, 3, -1, 2, 1, -1, 3, 0, -1};
  std::memcpy(v, corners, sizeof corners);

  gcmContextData* g = gpu();
  for (int at : kAll) TyraPs3::unbind(at);
  meshNow = nullptr;
  rsxSetDepthTestEnable(g, GCM_FALSE);
  rsxSetDepthWriteEnable(g, GCM_FALSE);
  rsxSetBlendEnable(g, GCM_FALSE);
  useVertex(kScreenV);
  TyraPs3::bindVec4(GCM_VERTEX_ATTRIB_POS, offset);
  rsxInvalidateVertexCache(g);
  const auto into = [&](const TyraPs3::Surface& s) {
    TyraPs3::setSurface(s);
    rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
  };
  const auto tell = [](FragmentKind which, const char* name, float x, float y, float z, float q) {
    const float four[4] = {x, y, z, q};
    fragmentSide[which].set(name, four);
    fragmentNow = nullptr;
  };

  // The scene and its depth as pictures. With two samples a dot both are
  // twice as wide, and a soft look at the first averages each pair.
  TyraPs3::TextureImage scene, depth;
  scene.linear = depth.linear = true, scene.width = depth.width = w * to.samples, scene.height = depth.height = h;
  scene.offset = to.colorOffset, scene.pitch = to.colorPitch;
  depth.offset = to.depthOffset, depth.pitch = to.depthPitch;
  into(sceneCopy.surface);
  TyraPs3::bindTexture(0, scene, true, true, to.samples == 1);
  fullScreen(kCopy);

  // Shade in corners, rays and beams, at half the size.
  const auto part01 = [](float q) { return std::clamp(q, 0.0F, 1.0F); };
  const float shade = part01(sc.corners), clear = 1 - part01(sc.clouds);
  const float halfW = static_cast<float>(cornerSheet.surface.width), halfH = static_cast<float>(cornerSheet.surface.height);
  float at[4] = {0, 0, 0, 0}, rays = 0, u = 0, up = 0;
  for (int k = 0; k < 4; k++) at[k] = f.viewProj->m[k] * f.disc.x + f.viewProj->m[4 + k] * f.disc.y + f.viewProj->m[8 + k] * f.disc.z;
  if (at[3] > 0.05F && f.isDay && clear > 0) {
    u = at[0] / at[3] * 0.5F + 0.5F, up = 0.5F - at[1] / at[3] * 0.5F;
    rays = sc.rays * clear * part01(1 - std::max({-u, u - 1, -up, up - 1, 0.0F}) / 0.45F);
  }
  // Even clear air holds a little mist, close to the ground and at a low sun.
  const float mist = part01(sc.mist), thick = mist * mist * 0.12F, haze = 0.007F * step01(0.75F, 0.15F, f.sun.y);
  const bool beams = sc.beams > 0 && shadowSheet.memory && (thick > 0 || haze > 1e-5F) && f.isDay;
  into(cornerSheet.surface);
  TyraPs3::bindTexture(0, depth, true, true, true);
  tell(kCorner, "uSize", halfW, halfH, 1 / halfW, 1 / halfH), tell(kCorner, "uLens", f.tanX, f.tanY, f.nearAt, f.nearAt / f.farAt);
  fullScreen(kCorner);
  if (rays > 0) {
    tell(kRays, "uSize", halfW, halfH, 1 / halfW, 1 / halfH), tell(kRays, "uRays", u, up, rays, 0);
    rsxSetColorMask(g, GCM_COLOR_MASK_G);
    fullScreen(kRays);
  }
  if (beams) {
    tell(kBeams, "uSize", halfW, halfH, 1 / halfW, 1 / halfH), tell(kBeams, "uLens", f.tanX, f.tanY, f.nearAt, f.nearAt / f.farAt);
    tell(kBeams, "uAhead", f.forward.x, f.forward.y, f.forward.z, 0);
    tell(kBeams, "uRight", f.right.x * f.tanX, f.right.y * f.tanX, f.right.z * f.tanX, 0);
    tell(kBeams, "uUp", f.up.x * f.tanY, f.up.y * f.tanY, f.up.z * f.tanY, 0);
    tell(kBeams, "uAir", thick, haze, std::min(sc.beams, 4.0F), 0);
    const FragmentSide& b = fragmentSide[kBeams];
    b.set("uNear0", f.nearRows), b.set("uNear1", f.nearRows + 4), b.set("uNear2", f.nearRows + 8);
    b.set("uTiles", f.tiles), b.set("uSecond", f.second), b.set("uThird", f.third), b.set("uDeep", f.deep);
    b.set("uEye", told.eye), b.set("uSun", told.sun);
    rsxSetColorMask(g, GCM_COLOR_MASK_B);
    TyraPs3::bindTexture(1, shadowSheet, true, true);
    fullScreen(kBeams);
  }
  rsxSetColorMask(g, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  into(softSheet.surface);
  TyraPs3::bindTexture(0, cornerSheet.image, true, true, true), TyraPs3::bindTexture(1, depth, true, true, true);
  tell(kSoften, "uSize", halfW, halfH, 1 / halfW, 1 / halfH);
  fullScreen(kSoften);

  // Glow: the picture smaller and smaller, kept in 16-bit floats.
  for (int k = 0; k < 4; k++) {
    into(glowSheet[k].surface);
    const TyraPs3::TextureImage& from = k ? glowSheet[k - 1].image : sceneCopy.image;
    TyraPs3::bindTexture(0, from, true, true);
    const float dots = k ? 0.5F : 1.0F;
    tell(kSmall, "uHow", dots / static_cast<float>(from.width), dots / static_cast<float>(from.height), k ? 0.0F : 1.0F, 0);
    fullScreen(kSmall);
  }

  // All of it together, back into the engine's picture.
  into(whole);
  const FragmentKind last = sc.ink > 0 ? kFinishInk : kFinish;
  const float strong = 0.16F + 0.30F * part01(1 - f.disc.y * 1.6F), dot_ = std::max(static_cast<float>(h) / 720.0F, 1.0F);
  tell(last, "uHow", shade, 0.92F, part01(sc.ink), 1);
  tell(last, "uSun", f.light[0] * strong, f.light[1] * strong, f.light[2] * strong, 0);
  tell(last, "uDot", dot_ / static_cast<float>(w), dot_ / static_cast<float>(h), 0, 0);
  fragmentSide[last].set("uGrade0", sc.grade), fragmentSide[last].set("uGrade1", sc.grade + 4), fragmentSide[last].set("uGrade2", sc.grade + 8);
  TyraPs3::bindTexture(0, sceneCopy.image, true, true, w == bigW), TyraPs3::bindTexture(1, softSheet.image, true, true);
  for (int k = 0; k < 4; k++) TyraPs3::bindTexture(2 + k, glowSheet[k].image, true, true);
  TyraPs3::bindTexture(6, depth, true, true, true);
  fullScreen(last);
  return true;
}
