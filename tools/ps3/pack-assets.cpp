// Makes the PS3's own version of a Modern game's files. The originals stay as
// they are; everything goes into another folder.
//
//   pack-assets <the game's files> <output folder> [--most 1024] [--jobs 4]
//
// - A picture (.png .jpg .jpeg .tga .bmp) becomes a .dds of the same name: four
//   bits a dot, or eight where it is see-through (DXT1, DXT5), with its smaller
//   versions, as the console's graphics chip reads it.
// - The pictures inside a .glb are written beside it: <name>-color.dds,
//   -rough.dds and -bumps.dds for the first material, <name>-2-color.dds ... for
//   the next ones. One that several share is written for the first of them only.
//   The .glb itself is copied.
// - Everything else is copied.
//
// Pictures keep their full size unless --most says how many dots a side may
// have at most. What is there and newer than its original is left alone. At the
// end it says how much graphics memory was saved. tools/ps3/pack-assets.sh
// compiles and runs it; docs/ps3-target.md, "Smaller files for the PS3".
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"
#define STB_DXT_IMPLEMENTATION
#include "stb_dxt.h"
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

namespace fs = std::filesystem;
namespace {

int mostSide = 0;
std::atomic<uint64_t> before{0}, after{0};  // bytes of graphics memory
std::atomic<int> pictures{0}, copied{0}, kept{0}, failed{0};
std::mutex talking;

void put32(std::vector<uint8_t>& to, uint32_t v) {
  for (int k = 0; k < 4; k++) to.push_back(static_cast<uint8_t>(v >> 8 * k));
}

// Straight averages would darken fine light patterns, so colours are averaged
// as light; what isn't a colour (bumps, roughness) as it is.
std::vector<uint8_t> resized(const std::vector<uint8_t>& from, int w, int h, int toW, int toH, bool colour) {
  std::vector<uint8_t> to(static_cast<size_t>(toW) * static_cast<size_t>(toH) * 4);
  if (colour) stbir_resize_uint8_srgb(from.data(), w, h, 0, to.data(), toW, toH, 0, STBIR_RGBA);
  else stbir_resize_uint8_linear(from.data(), w, h, 0, to.data(), toW, toH, 0, STBIR_4CHANNEL);
  return to;
}

bool writeDds(const fs::path& to, std::vector<uint8_t> px, int w, int h, bool colour) {
  uint64_t was = 0;
  for (int a = w, b = h;; a = std::max(a / 2, 1), b = std::max(b / 2, 1)) {
    was += static_cast<uint64_t>(a) * static_cast<uint64_t>(b) * 4;
    if (a == 1 && b == 1) break;
  }
  if (mostSide > 0 && std::max(w, h) > mostSide) {
    const int more = std::max(w, h), nw = std::max(w * mostSide / more, 1), nh = std::max(h * mostSide / more, 1);
    px = resized(px, w, h, nw, nh, colour), w = nw, h = nh;
  }
  bool solid = true;
  for (size_t k = 3; k < px.size() && solid; k += 4) solid = px[k] == 255;
  const uint32_t block = solid ? 8 : 16;
  std::vector<uint8_t> blocks;
  uint32_t mips = 0;
  const int fullW = w, fullH = h;
  for (;;) {
    for (int y = 0; y < h; y += 4)
      for (int x = 0; x < w; x += 4) {
        uint8_t dots[64], out[16];
        for (int k = 0; k < 16; k++) std::memcpy(dots + k * 4, &px[(static_cast<size_t>(std::min(y + k / 4, h - 1)) * static_cast<size_t>(w) + static_cast<size_t>(std::min(x + k % 4, w - 1))) * 4], 4);
        stb_compress_dxt_block(out, dots, !solid, STB_DXT_HIGHQUAL);
        blocks.insert(blocks.end(), out, out + block);
      }
    mips++;
    if (w == 1 && h == 1) break;
    const int nw = std::max(w / 2, 1), nh = std::max(h / 2, 1);
    px = resized(px, w, h, nw, nh, colour), w = nw, h = nh;
  }
  std::vector<uint8_t> file = {'D', 'D', 'S', ' '};
  const uint32_t first = static_cast<uint32_t>((fullW + 3) / 4 * ((fullH + 3) / 4)) * block;
  for (uint32_t v : {124U, 0xA1007U, static_cast<uint32_t>(fullH), static_cast<uint32_t>(fullW), first, 0U, mips}) put32(file, v);
  for (int k = 0; k < 11; k++) put32(file, 0);
  put32(file, 32), put32(file, 4);
  for (char c : std::string(solid ? "DXT1" : "DXT5")) file.push_back(static_cast<uint8_t>(c));
  for (int k = 0; k < 5; k++) put32(file, 0);
  put32(file, 0x401008);
  for (int k = 0; k < 4; k++) put32(file, 0);
  file.insert(file.end(), blocks.begin(), blocks.end());
  // Written beside and then renamed: a half-made file is never taken for whole.
  const fs::path half = to.string() + ".tmp";
  std::FILE* f = std::fopen(half.string().c_str(), "wb");
  if (!f) return false;
  const bool fine = std::fwrite(file.data(), 1, file.size(), f) == file.size();
  std::error_code no;
  if (std::fclose(f) != 0 || !fine) return fs::remove(half, no), false;
  fs::rename(half, to, no);
  before += was, after += blocks.size(), pictures++;
  return !no;
}

bool fresh(const fs::path& from, const fs::path& to) {
  std::error_code no;
  return fs::exists(to, no) && fs::last_write_time(to, no) >= fs::last_write_time(from, no);
}
std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
bool isPicture(const fs::path& p) {
  const std::string e = lower(p.extension().string());
  return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp";
}
// By its name: colours are light, these are not.
bool isColour(const std::string& name) {
  const std::string n = lower(name);
  for (const char* not_ : {"normal", "bump", "rough", "metal", "height", "mask"})
    if (n.find(not_) != std::string::npos) return false;
  return true;
}

bool unpack(const void* from, size_t size, std::vector<uint8_t>& px, int& w, int& h) {
  int n = 0;
  uint8_t* got = stbi_load_from_memory(static_cast<const uint8_t*>(from), static_cast<int>(size), &w, &h, &n, 4);
  if (!got) return false;
  px.assign(got, got + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
  stbi_image_free(got);
  return true;
}

bool pack(const fs::path& from, const fs::path& to) {
  int w = 0, h = 0, n = 0;
  uint8_t* got = stbi_load(from.string().c_str(), &w, &h, &n, 4);
  if (!got) return false;
  std::vector<uint8_t> px(got, got + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
  stbi_image_free(got);
  return writeDds(to, std::move(px), w, h, isColour(from.filename().string()));
}

bool packModel(const fs::path& from, const fs::path& to) {
  cgltf_options how = {};
  cgltf_data* d = nullptr;
  if (cgltf_parse_file(&how, from.string().c_str(), &d) != cgltf_result_success) return false;
  bool fine = cgltf_load_buffers(&how, d, from.string().c_str()) == cgltf_result_success;
  std::vector<const cgltf_buffer_view*> done;
  for (size_t k = 0; fine && k < d->materials_count; k++) {
    const cgltf_material& m = d->materials[k];
    const std::string start = (to.parent_path() / to.stem()).string() + (k ? "-" + std::to_string(k + 1) : "");
    const auto one = [&](const cgltf_texture* t, const char* what, bool colour) {
      const cgltf_buffer_view* v = t && t->image ? t->image->buffer_view : nullptr;
      if (!v || !v->buffer->data || std::find(done.begin(), done.end(), v) != done.end()) return;
      done.push_back(v);
      std::vector<uint8_t> px;
      int w = 0, h = 0;
      if (fine = unpack(static_cast<const uint8_t*>(v->buffer->data) + v->offset, v->size, px, w, h); fine) fine = writeDds(start + what, std::move(px), w, h, colour);
    };
    one(m.pbr_metallic_roughness.base_color_texture.texture, "-color.dds", true);
    one(m.pbr_metallic_roughness.metallic_roughness_texture.texture, "-rough.dds", false);
    one(m.normal_texture.texture, "-bumps.dds", false);
  }
  cgltf_free(d);
  return fine;
}

void convert(const fs::path& from, const fs::path& to) {
  fs::path out = to;
  const bool picture = isPicture(from), model = lower(from.extension().string()) == ".glb";
  if (picture) out.replace_extension(".dds");
  if (fresh(from, out)) return void(kept++);
  bool fine = true;
  if (picture) fine = pack(from, out);
  if (model) fine = packModel(from, to);
  if (!picture || !fine) {
    std::error_code no;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, no);
    if (no) fine = false;
    else copied++;
  }
  if (!fine) {
    failed++;
    const std::lock_guard<std::mutex> one(talking);
    std::printf("Couldn't pack %s; copied as it is\n", from.string().c_str());
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> names;
  int jobs = static_cast<int>(std::max(std::thread::hardware_concurrency(), 1U));
  for (int k = 1; k < argc; k++) {
    const std::string a = argv[k];
    if (a == "--most" && k + 1 < argc) mostSide = std::max(std::atoi(argv[++k]), 0);
    else if (a == "--jobs" && k + 1 < argc) jobs = std::clamp(std::atoi(argv[++k]), 1, 64);
    else names.push_back(a);
  }
  if (names.size() != 2 || !fs::is_directory(names[0])) return std::fprintf(stderr, "pack-assets <the game's files> <output folder> [--most 1024] [--jobs 4]\n"), 2;
  const fs::path from = fs::canonical(names[0]), to = fs::weakly_canonical(names[1]);
  if (to == from || std::mismatch(from.begin(), from.end(), to.begin(), to.end()).first == from.end()) return std::fprintf(stderr, "The output folder can't be inside the game's own files\n"), 2;
  std::vector<fs::path> all;
  for (const auto& e : fs::recursive_directory_iterator(from))
    if (e.is_regular_file()) all.push_back(fs::relative(e.path(), from));
  std::sort(all.begin(), all.end());
  for (const fs::path& p : all) fs::create_directories((to / p).parent_path());
  std::atomic<size_t> next{0};
  std::vector<std::thread> hands;
  for (int k = 0; k < jobs; k++)
    hands.emplace_back([&] {
      for (size_t n; (n = next++) < all.size();) convert(from / all[n], to / all[n]);
    });
  for (std::thread& t : hands) t.join();
  std::printf("%d pictures packed, %d files copied, %d were up to date, %d couldn't be packed\n", pictures.load(), copied.load(), kept.load(), failed.load());
  if (pictures) std::printf("Graphics memory for those pictures: %.1f MB before, %.1f MB now\n", static_cast<double>(before) / 1048576, static_cast<double>(after) / 1048576);
  return failed ? 1 : 0;
}
