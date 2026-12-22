/*
 * tyra-pc-makepieces <folder> - writes the village pieces (../common/pieces.hpp)
 * as models the editor can place: <name>.obj + .mtl for the editor's own view
 * and any console, and <name>.modern (modern_link.hpp) for the modern look.
 */
#include <map>
#include <string>

#include "../common/pieces.hpp"
#include "modern_link.hpp"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace L = modernlink;

namespace {

static_assert(sizeof(L::Vertex) == sizeof(M::Vertex));

std::string folder;
std::vector<unsigned char> colours;  // rgb, shared by every piece

int colour(const uint8_t* c) {
  uint8_t q[3];
  for (int k = 0; k < 3; k++) q[k] = static_cast<uint8_t>(c[k] / 20 * 20 + 10);
  int best = 0, off = 1 << 30;
  for (size_t k = 0; k * 3 < colours.size(); k++) {
    int e = 0;
    for (int a = 0; a < 3; a++) e += (colours[k * 3 + a] - q[a]) * (colours[k * 3 + a] - q[a]);
    if (e < off) off = e, best = static_cast<int>(k);
  }
  if (off == 0 || colours.size() == 256 * 3) return best;
  colours.insert(colours.end(), q, q + 3);
  return static_cast<int>(colours.size() / 3) - 1;
}

L::Level level(const Shape& s, float from) {
  L::Level l;
  l.from = from;
  l.v.resize(s.v.size());
  std::memcpy(l.v.data(), s.v.data(), s.v.size() * sizeof(M::Vertex));
  l.i = s.i;
  return l;
}
void add(L::Piece& p, const Shape& s, M::Material m, float wind = 0, float gone = 0) {
  if (s.i.empty()) return;
  L::Part q;
  q.material = static_cast<int>(m);
  q.shadow = m != M::Material::Glow;
  q.wind = wind, q.gone = gone;
  q.levels.push_back(level(s, 0));
  p.parts.push_back(q);
}
void addLeaves(L::Piece& p, const Shape& s, float wind, float a, float b) {
  add(p, s, M::Material::Leaves, wind);
  p.parts.back().levels.push_back(level(fewerCards(s, 3, 1.6F), a));
  p.parts.back().levels.push_back(level(fewerCards(s, 8, 2.4F), b));
}
void solid(L::Piece& p, float x0, float y0, float z0, float x1, float y1, float z1) {
  p.solids.push_back({{x0, y0, z0}, {x1, y1, z1}});
}

void write(const std::string& name, L::Piece& p) {
  L::measure(p);
  if (!L::save(folder + "/" + name + ".modern", p)) std::printf("could not write %s\n", name.c_str()), std::exit(1);
  // The plain model: every part's simplest shape, its colours in one picture.
  std::FILE* f = std::fopen((folder + "/" + name + ".obj").c_str(), "w");
  std::fprintf(f, "# made by tyra-pc-makepieces\nmtllib %s.mtl\no %s\nusemtl village\n", name.c_str(), name.c_str());
  std::map<int, bool> used;
  size_t at = 1, tris = 0;
  for (int k = 0; k < 256; k++) std::fprintf(f, "vt %.5f %.5f\n", (k % 16 + 0.5) / 16, 1 - (k / 16 + 0.5) / 16);
  for (const L::Part& q : p.parts) {
    const L::Level& l = q.levels.back();
    for (const L::Vertex& v : l.v) std::fprintf(f, "v %.3f %.3f %.3f\n", v.pos[0], v.pos[1], v.pos[2]);
    for (size_t k = 0; k < l.i.size(); k += 3) {
      const int c = colour(l.v[l.i[k]].color) + 1;
      std::fprintf(f, "f %zu/%d %zu/%d %zu/%d\n", at + l.i[k], c, at + l.i[k + 1], c, at + l.i[k + 2], c);
    }
    at += l.v.size(), tris += l.i.size() / 3;
  }
  std::fclose(f);
  f = std::fopen((folder + "/" + name + ".mtl").c_str(), "w");
  std::fprintf(f, "newmtl village\nKd 1 1 1\nmap_Kd village.png\n");
  std::fclose(f);
  std::printf("%-14s %6zu triangles\n", name.c_str(), tris);
}

void house(const char* name, uint32_t seed, float w, float l, float wall) {
  Shape s, glow, leaves;
  Dice d{seed};
  s.ox = 0;
  cottage(s, glow, leaves, d, w, l, wall);
  L::Piece p;
  add(p, s, M::Material::Plain);
  addLeaves(p, leaves, 0.12F, 25, 60);
  add(p, glow, M::Material::Glow);
  solid(p, -w / 2 - 0.1F, -1, -l / 2 - 0.1F, w / 2 + 0.1F, wall + 3, l / 2 + 0.1F);
  p.lamps.push_back({{-0.86F, 1.78F, l / 2 + 0.75F}, 9});
  p.lamps.push_back({{w / 2 + 0.7F, 1.7F, 0}, 7});
  write(name, p);
}
void treePiece(const char* name, uint32_t seed, const float (&tint)[3]) {
  Shape wood, leaves;
  Dice d{seed};
  tree(wood, leaves, d, tint);
  L::Piece p;
  add(p, wood, M::Material::Plain, 0.35F);
  Shape trunk;  // far away: no branches
  trunk.v = wood.v;
  trunk.i.assign(wood.i.begin(), wood.i.begin() + 3 * 9 * 6);
  p.parts.back().levels.push_back(level(trunk, 55));
  add(p, leaves, M::Material::Leaves, 1.0F);
  p.parts.back().levels.push_back(level(fewerCards(leaves, 3, 1.55F), 45));
  p.parts.back().levels.push_back(level(fewerCards(leaves, 8, 2.35F), 95));
  p.parts.back().levels.push_back(level(fewerCards(leaves, 20, 3.4F), 190));
  solid(p, -0.35F, -1, -0.35F, 0.35F, 4, 0.35F);
  write(name, p);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::printf("usage: tyra-pc-makepieces <folder>\n");
    return 2;
  }
  folder = argv[1];
  house("house-small", 77, 4.8F, 5.8F, 2.6F);
  house("house-medium", 912, 5.2F, 6.6F, 2.8F);
  house("house-large", 5150, 6.2F, 8.0F, 3.0F);
  treePiece("tree-green", 4242, {0.36F, 0.50F, 0.16F});
  treePiece("tree-dark", 99, {0.27F, 0.43F, 0.17F});
  treePiece("tree-autumn", 1234, {0.72F, 0.46F, 0.15F});
  Dice d{31};
  {
    Shape s;
    bridge(s, d);
    L::Piece p;
    add(p, s, M::Material::Plain);
    for (float x = -14.5F; x < 14.4F; x += 0.5F) {
      const float top = archTop(x + 0.25F);
      solid(p, x, top - 0.6F, -1.8F, x + 0.5F, top, 1.8F);
      for (float z : {-2.25F, 1.8F}) solid(p, x, top - 0.6F, z, x + 0.5F, top + 0.75F, z + 0.45F);
    }
    write("bridge", p);
  }
  {
    Shape s;
    dock(s, d);
    L::Piece p;
    add(p, s, M::Material::Plain);
    solid(p, 0, 1.3F, -1.35F, 14.5F, 1.55F, 1.35F);
    write("dock", p);
  }
  {
    Shape s;
    float c[3];
    for (float x = -2; x < 2.1F; x += 2) s.box({x, 0.35F, 0}, {0.07F, 0.65F, 0.07F}, kBeam);
    for (float x : {-1.0F, 1.0F})
      for (float y : {0.45F, 0.8F}) {
        shadeOf(kPlank, d(0.85F, 1.1F), c);
        s.box({x, y, 0}, {1.02F, 0.05F, 0.035F}, c, 0, d(-0.03F, 0.03F));
      }
    L::Piece p;
    add(p, s, M::Material::Plain, 0, 160);
    solid(p, -2.05F, -0.3F, -0.1F, 2.05F, 1, 0.1F);
    write("fence", p);
  }
  {
    Shape s;
    barrel(s, {0, 0, 0}, 0.36F);
    L::Piece p;
    add(p, s, M::Material::Plain, 0, 120);
    solid(p, -0.33F, 0, -0.33F, 0.33F, 0.87F, 0.33F);
    write("barrel", p);
  }
  {
    Shape s, glow;
    s.tube({0, -0.4F, 0}, {0, 2.5F, 0}, 0.09F, 0.06F, kBeam);
    s.box({0.28F, 2.4F, 0}, {0.32F, 0.035F, 0.035F}, kBeam);
    s.box({0.52F, 2.30F, 0}, {0.13F, 0.03F, 0.13F}, kBeam);
    glow.box({0.52F, 2.14F, 0}, {0.08F, 0.12F, 0.08F}, kGlow);
    s.box({0.52F, 1.99F, 0}, {0.11F, 0.025F, 0.11F}, kBeam);
    L::Piece p;
    add(p, s, M::Material::Plain);
    add(p, glow, M::Material::Glow);
    p.lamps.push_back({{0.52F, 2.1F, 0}, 9});
    solid(p, -0.12F, -0.3F, -0.12F, 0.12F, 2.5F, 0.12F);
    write("lamp-post", p);
  }
  {
    Shape s;
    boulder(s);
    L::Piece p;
    add(p, s, M::Material::Plain, 0, 220);
    solid(p, -0.65F, -0.6F, -0.65F, 0.65F, 0.55F, 0.65F);
    write("rock", p);
  }
  {
    Shape s;
    const float leafy[3] = {0.33F, 0.47F, 0.18F};
    const float bloom[3][3] = {{0.86F, 0.42F, 0.40F}, {0.93F, 0.78F, 0.38F}, {0.62F, 0.50F, 0.82F}};
    for (int b = 0; b < 3; b++) {
      const V3 mid{d(-0.45F, 0.45F), 0.1F, d(-0.45F, 0.45F)};
      const float size = d(0.4F, 0.6F);
      for (int k = 0; k < 90; k++) {
        const float cy = d(-0.2F, 1), g = d(0, 2 * kPi), r = std::sqrt(1 - cy * cy);
        const V3 n{r * std::cos(g), cy, r * std::sin(g)};
        ivy(s, d, {mid.x + n.x * size, mid.y + n.y * size, mid.z + n.z * size}, n, k % 5 ? d(0.14F, 0.24F) : 0.09F,
            k % 5 ? leafy : bloom[k / 5 % 3]);
      }
    }
    L::Piece p;
    addLeaves(p, s, 0.12F, 25, 60);
    p.parts.back().gone = 200;
    write("bush", p);
  }
  std::vector<unsigned char> px(64 * 64 * 3, 128);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      const size_t k = static_cast<size_t>(y / 4) * 16 + x / 4;
      if (k * 3 < colours.size()) std::memcpy(&px[(y * 64 + x) * 3], &colours[k * 3], 3);
    }
  stbi_write_png((folder + "/village.png").c_str(), 64, 64, 3, px.data(), 64 * 3);
  std::printf("%zu colours\n", colours.size() / 3);
}
