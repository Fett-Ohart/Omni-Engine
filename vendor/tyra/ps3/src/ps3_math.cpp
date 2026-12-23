/*
# TyraX PS3 target - a few functions of the C library again, for this processor
# (docs/ps3-target.md, "What is different on this console").
# The Xbox 360's is much the same one, and so was its library: sines, powers and
# roundings that take numbers apart bit by bit, with a trip through memory each
# time. The linker looks here before it looks there.
# Licensed under Apache License 2.0
*/
#include "../../xbox360/src/x360_math.cpp"
