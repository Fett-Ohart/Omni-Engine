/*
# TyraX - a project's own VU1 programs where there is no VU1 (docs/vu-authoring.md,
# "On other systems").
# Licensed under Apache License 2.0
*/

#pragma once

#if defined(TYRA_PC)

#include <vector>

#include "platform/vu0_elsewhere.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_bag.hpp"

namespace Tyra {

class RendererCore;
class StaPipQBufferRenderer;

/** While one of these is there its bag holds what the project's program for
 * that kind of mesh makes of the corners; then the bag is as it was. Does
 * nothing for a mesh without such a program. */
class StaPipLook {
 public:
  StaPipLook(RendererCore* core, StaPipQBufferRenderer& renderer, StaPipBag* bag);
  ~StaPipLook();
  StaPipLook(const StaPipLook&) = delete;
  StaPipLook& operator=(const StaPipLook&) = delete;

 private:
  void run(const Vu0::Look::Part& part);
  void move(bool perspective, const Vu0::Look::Part& part);

  RendererCore* core;
  StaPipQBufferRenderer& renderer;
  StaPipBag* bag;
  bool changed = false;
  StaPipColorBag* color;
  StaPipLightingBag* lighting;
  StaPipTextureBag* texture;
  Vec4 *vertices, *coordinates = nullptr;
};

}  // namespace Tyra

#endif
