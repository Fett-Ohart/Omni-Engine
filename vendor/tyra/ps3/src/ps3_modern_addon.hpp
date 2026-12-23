/*
# TyraX PS3 target - the draws an add-on (TYRA_PS3_ADDON) takes over: none here.
# Only ps3_modern.cpp includes this.
# Licensed under Apache License 2.0
*/
#pragma once

void addonStart(const Eye* const (&)[4]) {}
constexpr bool addonHas(size_t, int) { return false; }
constexpr int addonMany(size_t, int, int) { return 0; }
constexpr void addonDraw(size_t, int, int) {}
