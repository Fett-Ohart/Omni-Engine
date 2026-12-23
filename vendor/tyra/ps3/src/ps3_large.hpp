/*
# TyraX PS3 target - what lies outside the C library's heap (ps3_large.cpp).
# Licensed under Apache License 2.0
*/
#pragma once

#include <stddef.h>

namespace TyraPs3 {
/** Bytes held in large pieces with pages of their own; mallinfo() doesn't know. */
size_t largeBytes();
}  // namespace TyraPs3
