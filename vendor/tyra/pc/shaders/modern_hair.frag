#version 450
#extension GL_GOOGLE_include_directive : require
// Material::Fur, on its own since it says itself which samples of a dot it covers.
#define HAIR
#include "modern_mesh.glsl"
