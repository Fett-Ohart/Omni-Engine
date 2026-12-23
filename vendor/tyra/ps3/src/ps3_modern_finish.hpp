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
    image.memory = sheetMemory(TyraPs3::tiledBytes(bigW, bigH, wide), &image.offset);
#else
    image.memory = sheetMemory(pitch * static_cast<u32>(bigH), &image.offset);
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
Sheet sceneCopy, lensSheet, cornerSheet, softSheet, glowSheet[4], bounceSheet, lampSheet, eyesSheet[2];

/** What the passes over the picture need to know: the lamps with shadows first,
 * then the nearest others. 8 numbers each: x, y, z, 1 / reach squared; colour, strength. */
struct LampsShown {
  float at[8][4], color[8][4];
  int shaded = 0, many = 0;
  const TyraPs3::TextureImage* map = nullptr;  // their shadows
};
struct Finish {
  V3 eye, forward, right, up, disc, sun;
  float tanX, tanY, nearAt, farAt, light[3];
  bool isDay;
  float ambient[3];  // how bright the other light is: from below, from above, from the sun
  LampsShown lamps;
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
  // Low sun colours the rays most.
  const float strong = 0.16F + 0.30F * part01(1 - f.disc.y * 1.6F);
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
  const auto tellLamps = [&](FragmentKind which, bool colors) {
    tell(which, "uLens", f.tanX, f.tanY, f.nearAt, f.nearAt / f.farAt), tell(which, "uFrom", f.eye.x, f.eye.y, f.eye.z, 0), tell(which, "uAhead", f.forward.x, f.forward.y, f.forward.z, 0);
    tell(which, "uRight", f.right.x * f.tanX, f.right.y * f.tanX, f.right.z * f.tanX, 0), tell(which, "uUp", f.up.x * f.tanY, f.up.y * f.tanY, f.up.z * f.tanY, 0);
    for (int k = 0; k < 8; k++) {
      char name[16];
      std::snprintf(name, sizeof(name), "uLamp%d", k), fragmentSide[which].set(name, f.lamps.at[k]);
      if (colors) std::snprintf(name, sizeof(name), "uColor%d", k), fragmentSide[which].set(name, f.lamps.color[k]);
    }
    fragmentNow = nullptr;
  };
  if (sc.beams > 0 && f.lamps.many && (thick > 0 || haze > 1e-5F)) {
    float caught[8] = {};
    for (int k = 0; k < 8; k++) {
      const float *c = f.lamps.color[k], over = std::max(f.lamps.at[k][1] - sc.water, 0.0F);
      caught[k] = (c[0] * 0.4F + c[1] * 0.5F + c[2] * 0.1F) * (thick * std::exp(-over / 36) + haze * std::exp(-over / 14)) * 0.125F * std::min(sc.beams, 4.0F);
      // The mist in between swallows some of it again.
      const V3 to{f.lamps.at[k][0] - f.eye.x, f.lamps.at[k][1] - f.eye.y, f.lamps.at[k][2] - f.eye.z};
      caught[k] *= std::exp(-(thick + haze) * std::min(std::sqrt(dot(to, to)), 80.0F));
    }
    tellLamps(kLampAir, false);
    fragmentSide[kLampAir].set("uMuchA", caught), fragmentSide[kLampAir].set("uMuchB", caught + 4);
    rsxSetColorMask(g, GCM_COLOR_MASK_A);
    TyraPs3::bindTexture(0, depth, true, true, true);
    fullScreen(kLampAir);
  }
  rsxSetColorMask(g, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  const bool shaded = f.lamps.shaded && lampSheet.size(w / 2, h / 2, false, bigW / 2, bigH / 2);
  if (shaded) {
    into(lampSheet.surface);
    tellLamps(kLampShade, true);
    tell(kLampShade, "uSize", halfW, halfH, 1 / halfW, 1 / halfH), tell(kLampShade, "uRest", f.ambient[0], f.ambient[1], f.ambient[2], 0);
    const float mapW = static_cast<float>(f.lamps.map->width), mapH = static_cast<float>(f.lamps.map->height);
    tell(kLampShade, "uDot", 0.25F, 1.0F / 6, 1 / mapW, 1 / mapH);
    TyraPs3::bindTexture(0, depth, true, true, true), TyraPs3::bindTexture(1, *f.lamps.map, true, true);
    fullScreen(kLampShade);
  }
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

  // Through a lens: the picture goes to and fro between two sheets. The second
  // is taken when a game first asks for any of this.
  const Sheet *picture = &sceneCopy, *other = &lensSheet;
  const auto bent = [&](FragmentKind which) {
    into(other->surface);
    TyraPs3::bindTexture(0, picture->image, true, true), TyraPs3::bindTexture(1, depth, true, true, true);
    fullScreen(which);
    std::swap(picture, other);
  };
  static M4 lastView;  // to a place on the last picture
  static V3 lastEye{1e9F, 0, 0};
  static float lastTime = 0;
  const float passed = sc.time - lastTime, went = std::hypot(f.eye.x - lastEye.x, f.eye.y - lastEye.y, f.eye.z - lastEye.z);
  const bool smears = sc.motion > 0 && passed > 0 && passed < 0.25F && went < 4;
  const float flare = part01(sc.flare) * clear * (at[3] > 0.05F && f.isDay && std::max({-u, u - 1, -up, up - 1}) < 0 ? 1.0F : 0.0F);
  // Light from things nearby, and eyes that get used to it.
  const float bounce = part01(sc.bounce), adjust = part01(sc.adjust);
  static u32 eyesTurn = 0, eyesAt = 0;
  const bool comesBack = bounce > 0 && bounceSheet.size(w / 4, h / 4, false, bigW / 4, bigH / 4);
  const bool used = adjust > 0 && eyesSheet[0].size(8, 8, true, 8, 8) && eyesSheet[1].size(8, 8, true, 8, 8);
  if (comesBack) {
    const float quarterW = static_cast<float>(w / 4), quarterH = static_cast<float>(h / 4);
    into(bounceSheet.surface);
    TyraPs3::bindTexture(0, depth, true, true, true), TyraPs3::bindTexture(1, glowSheet[1].image, true, true);
    tell(kBounce, "uSize", quarterW, quarterH, 1 / quarterW, 1 / quarterH), tell(kBounce, "uLens", f.tanX, f.tanY, f.nearAt, f.nearAt / f.farAt);
    fullScreen(kBounce);
  }
  if (used) {
    static u64 last = 0;
    const u64 now = sysGetSystemTime();
    const float dt = std::min(static_cast<float>(now - last) / 1e6F, 0.1F);
    last = now, eyesTurn ^= 1;
    into(eyesSheet[eyesTurn].surface);
    TyraPs3::bindTexture(0, glowSheet[3].image, true, true), TyraPs3::bindTexture(1, eyesSheet[eyesTurn ^ 1].image, true, true, true);
    // Quicker towards the light than into the dark, as real ones are.
    tell(kEyes, "uHow", 1 - std::exp(-dt * 1.3F), 1 - std::exp(-dt * 0.8F), eyesAt + 1 == pictureNumber ? 0.0F : 1.0F, adjust);
    fullScreen(kEyes);
    eyesAt = pictureNumber;
  }
  std::vector<std::pair<float, std::array<float, 4>>> fires;
  for (size_t k = 0; k + 3 < sc.hot.size(); k += 4) {
    float p[4];
    for (int r = 0; r < 4; r++) p[r] = f.viewProj->m[r] * sc.hot[k] + f.viewProj->m[4 + r] * sc.hot[k + 1] + f.viewProj->m[8 + r] * sc.hot[k + 2] + f.viewProj->m[12 + r];
    if (p[3] < 0.3F || p[3] > 40) continue;
    fires.push_back({p[3], {p[0] / p[3] * 0.5F + 0.5F, 0.5F - p[1] / p[3] * 0.5F, sc.hot[k + 3] / p[3] / f.tanY * 0.5F, f.nearAt / p[3]}});
  }
  std::sort(fires.begin(), fires.end());
  const float shape = f.tanX / f.tanY, heat = part01(sc.heat);
  const bool trembles = heat > 0 || !fires.empty(), lens = sc.blur > 0 || smears || flare > 0 || trembles;
  const bool smaller = w != bigW || h != bigH;
  const bool second = (lens || comesBack || used || shaded || smaller) && lensSheet.size(w, h, false, bigW, bigH);
  if (second && (comesBack || used || shaded)) {
    into(other->surface);
    TyraPs3::bindTexture(0, picture->image, true, true), TyraPs3::bindTexture(1, comesBack ? bounceSheet.image : glowSheet[3].image, true, true);
    TyraPs3::bindTexture(2, used ? eyesSheet[eyesTurn].image : glowSheet[3].image, true, true, true);
    TyraPs3::bindTexture(3, shaded ? lampSheet.image : glowSheet[3].image, true, true);
    tell(kLight, "uHow", comesBack ? bounce : 0.0F, used ? 1.0F : 0.0F, shaded ? 1.0F : 0.0F, 0);
    fullScreen(kLight);
    std::swap(picture, other);
  }
  if (second && sc.blur > 0) {
    tell(kBlur, "uLens", f.nearAt / std::max(sc.focus, 0.1F), part01(sc.blur), 0.014F / shape, 0.014F);
    bent(kBlur);
  } else if (second && smears) {
    // The shutter stays open as long at any number of pictures a second.
    const float open = std::min(sc.motion, 1.0F) * std::min(1.0F, 0.016F / passed), one = 1 / f.nearAt;
    const float far = std::hypot(sc.player[0] - f.eye.x, sc.player[1] + 1 - f.eye.y, sc.player[2] - f.eye.z) + 1.3F;
    const auto was = [&](const char* name, V3 q, float place, float times) {
      float o[4] = {0, 0, 0, 0};
      for (int r = 0; r < 4; r++) o[r] = (lastView.m[r] * q.x + lastView.m[4 + r] * q.y + lastView.m[8 + r] * q.z + lastView.m[12 + r] * place) * times;
      tell(kSmear, name, o[0], o[1], o[3], 0);
    };
    was("uFrom", f.eye, 1, one), was("uAhead", f.forward, 0, 1), was("uRight", f.right, 0, f.tanX), was("uUp", f.up, 0, f.tanY);
    tell(kSmear, "uHow", open, f.nearAt / far, shape, 0);
    bent(kSmear);
  }
  lastView = *f.viewProj, lastEye = f.eye, lastTime = sc.time;
  if (second && flare > 0) {
    tell(kFlare, "uFrom", u, up, 1 / shape, 0), tell(kFlare, "uLight", f.light[0] * strong * flare, f.light[1] * strong * flare, f.light[2] * strong * flare, 0);
    bent(kFlare);
  }

  // All of it together, back into the engine's picture; hot air bends that.
  // Drawn smaller, it is finished at that size and then spread out and sharpened.
  const bool after = second && trembles, spreads = second && smaller;
  into(after || spreads ? other->surface : whole);
  const FragmentKind last = sc.ink > 0 ? kFinishInk : kFinish;
  const float dot_ = std::max(static_cast<float>(h) / 720.0F, 1.0F);
  tell(last, "uHow", shade, 0.92F, part01(sc.ink), 1);
  tell(last, "uSun", f.light[0] * strong, f.light[1] * strong, f.light[2] * strong, 0);
  tell(last, "uDot", dot_ / static_cast<float>(w), dot_ / static_cast<float>(h), 0, 0);
  fragmentSide[last].set("uGrade0", sc.grade), fragmentSide[last].set("uGrade1", sc.grade + 4), fragmentSide[last].set("uGrade2", sc.grade + 8);
  TyraPs3::bindTexture(0, picture->image, true, true, w == bigW), TyraPs3::bindTexture(1, softSheet.image, true, true);
  for (int k = 0; k < 4; k++) TyraPs3::bindTexture(2 + k, glowSheet[k].image, true, true);
  TyraPs3::bindTexture(6, depth, true, true, true);
  fullScreen(last);
  if (after || spreads) std::swap(picture, other);
  if (after) {
    into(spreads ? other->surface : whole);
    tell(kHeat, "uHeat", std::fmod(sc.time, 628.3F), heat, shape, f.nearAt);
    const char* const names[] = {"uHot0", "uHot1", "uHot2", "uHot3"};
    for (size_t k = 0; k < 4; k++) fragmentSide[kHeat].set(names[k], k < fires.size() ? fires[k].second.data() : std::array<float, 4>{-9, -9, 0, 0}.data());
    fragmentNow = nullptr;
    TyraPs3::bindTexture(0, picture->image, true, true), TyraPs3::bindTexture(1, depth, true, true, true);
    fullScreen(kHeat);
    if (spreads) std::swap(picture, other);
  }
  if (spreads) {
    into(whole);
    const float across = static_cast<float>(w), down = static_cast<float>(h);
    tell(kSharp, "uSize", across, down, 1 / across, 1 / down), tell(kSharp, "uHow", 0.45F, 0, 0, 0);
    TyraPs3::bindTexture(0, picture->image, true, true);
    fullScreen(kSharp);
  }
  return true;
}
