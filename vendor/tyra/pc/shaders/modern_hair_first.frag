#version 450
#extension GL_GOOGLE_include_directive : require
// Material::Fur, its depth alone: which samples each layer covers. Then
// modern_hair_seen.frag colours what is still to be seen of it.
#define HAIR
#define HAIR_FIRST
#include "modern_mesh.glsl"
