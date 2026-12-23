// Packs a game's pictures for the Xbox 360 (docs/xbox360-target.md).
//
//   pack_textures FOLDER
//
// Beside every .png under FOLDER it writes a .dds in the graphics chip's own
// DXT format, smaller copies (mip levels) included: DXT1 for a picture without
// see-through parts, else DXT5. That is an eighth or a quarter of the memory,
// and the console has nothing left to work out. A picture DXT would visibly
// spoil gets none, and the game uses the .png.
//
// Runs on the PC; tools/xbox360/build.sh compiles and calls it.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_DXT_IMPLEMENTATION
#include "stb_dxt.h"

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {

// Mean error a channel may have, in steps of 255.
constexpr double kWorst = 9.0;

void put32(Bytes& to, size_t at, uint32_t v) {
  for (int i = 0; i < 4; i++) to[at + i] = static_cast<uint8_t>(v >> (8 * i));
}

/** The colours of a DXT colour block, for measuring what packing changed. */
void unpackColour(const uint8_t* b, uint8_t out[16][3]) {
  int c[4][3];
  const int packed[2] = {b[0] | b[1] << 8, b[2] | b[3] << 8};
  for (int i = 0; i < 2; i++) {
    const int r = packed[i] >> 11, g = packed[i] >> 5 & 63, l = packed[i] & 31;
    c[i][0] = r << 3 | r >> 2;
    c[i][1] = g << 2 | g >> 4;
    c[i][2] = l << 3 | l >> 2;
  }
  for (int k = 0; k < 3; k++) {
    c[2][k] = (2 * c[0][k] + c[1][k]) / 3;
    c[3][k] = (c[0][k] + 2 * c[1][k]) / 3;
  }
  for (int i = 0; i < 16; i++) {
    const int n = b[4 + i / 4] >> (2 * (i % 4)) & 3;
    for (int k = 0; k < 3; k++) out[i][k] = static_cast<uint8_t>(c[n][k]);
  }
}

/** One level's blocks at the end of `out`; adds to the squared error. */
void pack(const Bytes& rgba, int w, int h, bool alpha, Bytes& out,
          double& error, double& weight) {
  for (int y = 0; y < h; y += 4)
    for (int x = 0; x < w; x += 4) {
      uint8_t block[64], packed[16];
      for (int i = 0; i < 16; i++) {
        const int px = std::min(x + i % 4, w - 1), py = std::min(y + i / 4, h - 1);
        std::memcpy(block + i * 4, &rgba[(static_cast<size_t>(py) * w + px) * 4], 4);
      }
      stb_compress_dxt_block(packed, block, alpha ? 1 : 0, STB_DXT_HIGHQUAL);
      out.insert(out.end(), packed, packed + (alpha ? 16 : 8));
      uint8_t back[16][3];
      unpackColour(packed + (alpha ? 8 : 0), back);
      for (int i = 0; i < 16; i++) {
        const double seen = block[i * 4 + 3] / 255.0;  // clear pixels don't count
        for (int k = 0; k < 3; k++) {
          const double d = back[i][k] - block[i * 4 + k];
          error += d * d * seen;
        }
        weight += 3 * seen;
      }
    }
}

/** The next smaller level, each pixel the mean of four (makeTexture's way). */
Bytes half(const Bytes& from, int w, int h) {
  const int nw = std::max(w / 2, 1), nh = std::max(h / 2, 1);
  Bytes to(static_cast<size_t>(nw) * nh * 4);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++)
      for (int c = 0; c < 4; c++) {
        const int x0 = w > 1 ? x * 2 : 0, x1 = w > 1 ? x0 + 1 : 0;
        const int y0 = h > 1 ? y * 2 : 0, y1 = h > 1 ? y0 + 1 : 0;
        auto at = [&](int px, int py) {
          return from[(static_cast<size_t>(py) * w + px) * 4 + c];
        };
        to[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<uint8_t>(
            (at(x0, y0) + at(x1, y0) + at(x0, y1) + at(x1, y1) + 2) / 4);
      }
  return to;
}

bool powerOfTwo(int v) { return v >= 4 && (v & (v - 1)) == 0; }

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: pack_textures FOLDER\n");
    return 2;
  }
  size_t packed = 0, kept = 0, before = 0, after = 0;
  std::vector<fs::path> pictures;
  for (const auto& f : fs::recursive_directory_iterator(argv[1]))
    if (f.is_regular_file() && f.path().extension() == ".png")
      pictures.push_back(f.path());
  for (const fs::path& png : pictures) {
    fs::path dds = png;
    dds += ".dds";
    fs::remove(dds);
    int w = 0, h = 0, n = 0;
    uint8_t* px = stbi_load(png.string().c_str(), &w, &h, &n, 4);
    if (!px || !powerOfTwo(w) || !powerOfTwo(h)) {
      stbi_image_free(px);
      kept++;
      continue;
    }
    Bytes level(px, px + static_cast<size_t>(w) * h * 4);
    stbi_image_free(px);
    // The same test as isCutout in x360_platform.cpp.
    size_t clear = 0, solid = 0;
    const size_t count = level.size() / 4;
    bool alpha = false;
    for (size_t i = 3; i < level.size(); i += 4) {
      alpha |= level[i] != 255;
      clear += level[i] <= 8;
      solid += level[i] >= 247;
    }
    const bool cutout = clear * 20 > count && solid * 20 > count &&
                        (clear + solid) * 20 > count * 17;

    Bytes out(128, 0);
    double error = 0, weight = 0;
    uint32_t levels = 0;
    size_t plain = 0, top = 0;
    for (int lw = w, lh = h;; lw = std::max(lw / 2, 1), lh = std::max(lh / 2, 1)) {
      double e = 0, c = 0;
      pack(level, lw, lh, alpha, out, e, c);
      if (levels++ == 0) error = e, weight = c, top = out.size() - 128;
      plain += level.size();
      if (lw == 1 && lh == 1) break;
      level = half(level, lw, lh);
    }
    if (weight > 0 && std::sqrt(error / weight) > kWorst) {
      kept++;
      continue;
    }
    std::memcpy(out.data(), "DDS ", 4);
    put32(out, 4, 124);
    put32(out, 8, 0xA1007);  // size, format, levels
    put32(out, 12, h);
    put32(out, 16, w);
    put32(out, 20, static_cast<uint32_t>(top));
    put32(out, 28, levels);
    std::memcpy(&out[32], "OMNI", 4);  // unused by the format: a note to
    put32(out, 36, cutout ? 1 : 0);    // loadPacked in x360_gpu.cpp
    put32(out, 76, 32);
    put32(out, 80, 4);  // a four-letter format
    std::memcpy(&out[84], alpha ? "DXT5" : "DXT1", 4);
    put32(out, 108, 0x401008);
    std::FILE* f = std::fopen(dds.string().c_str(), "wb");
    if (!f || std::fwrite(out.data(), 1, out.size(), f) != out.size()) {
      std::fprintf(stderr, "[xbox360] cannot write %s\n", dds.string().c_str());
      if (f) std::fclose(f);
      return 1;
    }
    std::fclose(f);
    packed++;
    before += plain;
    after += out.size() - 128;
  }
  std::printf("[xbox360] pictures: %zu packed (%.1f MB instead of %.1f), %zu left as they are\n",
              packed, after / 1048576.0, before / 1048576.0, kept);
  return 0;
}
