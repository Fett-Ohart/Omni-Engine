#version 450
#extension GL_GOOGLE_include_directive : require
// Material::Fur, once modern_hair_first.frag has left its depth: only the
// samples with just that depth are coloured, so most layers cost nothing here.
#define HAIR
#define HAIR_SEEN
layout(early_fragment_tests) in;
#include "modern_mesh.glsl"
