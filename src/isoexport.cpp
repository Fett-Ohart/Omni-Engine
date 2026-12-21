#include "isoexport.hpp"
#include "boot_logo.hpp"
#include "esrudf.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <utility>

#include "iso9660.hpp"
#include "stb_image.h"  // stbi_zlib_decode_malloc (the implementation lives in app.cpp)
#include "menubake.hpp"
#include "templates.hpp"  // bakedModelPath - bin/ holds artifacts, not sources
#include "udf.hpp"

namespace fs = std::filesystem;

namespace isoexport {

// "res/hud/x.png" (project path) -> "hud/x.png" (bin/ path, next to the ELF)
static std::string binPathOf(std::string p) {
    if (p.rfind("res/", 0) == 0) p = p.substr(4);
    return p;
}

// "res/sfx/shot.wav" -> "sfx/shot.adpcm" (the build pipeline converts these)
static std::string adpcmPathOf(const std::string& p) {
    std::string b = binPathOf(p);
    size_t dot = b.find_last_of('.');
    if (dot != std::string::npos) b = b.substr(0, dot);
    return b + ".adpcm";
}

static std::string upper(std::string s) {
    for (char& c : s)
        if (c != '/') c = (char)std::toupper((unsigned char)c);
    return s;
}

struct OrderedFile {
    std::string rel, group;
    bool pinned = false;
    // On-disc name when it must differ from upper(rel): the ELF lands under the
    // project's title id ("SLUS_213.45"), the way a retail disc names its boot
    // file, while bin/ keeps the ELF's own name for every host: path.
    std::string isoName;
};

// Scans bin/ and orders everything by load group; iso-layout.txt pins move
// to the front (behind the ELF) but keep their group label for display.
static std::string orderFiles(const Project& p, std::vector<OrderedFile>& out,
                              bool* manualOrder, const LogFn& log) {
    const fs::path bin = fs::path(p.dir) / "bin";
    std::error_code ec;
    if (!fs::exists(fs::path(p.elfPath()), ec))
        return "ELF not found: " + p.elfPath() + " - build the project first.";

    std::set<std::string> remaining;  // bin-relative, '/'-separated
    for (const auto& e : fs::recursive_directory_iterator(bin, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::string rel = fs::relative(e.path(), bin, ec).generic_string();
        if (rel.empty() || fs::path(rel).filename().string().front() == '.') continue;
        if (fs::path(rel).extension() == ".iso") continue;
        // runtime artifacts of previous host runs - never ship them
        if (rel == "log.txt" || rel == "ps2link.run" || rel == "launch.scene") continue;
        // Devkit runtime files + the unstripped symbol copy: work artifacts of
        // a debug session, never disc content (docs/devkit.md).
        if (rel == "livedbg.bin" || rel == "livedbg.cmd" ||
            rel == "livelink.bin" || rel == "livelink.sig" ||
            rel == "livelogic.bin" || rel == "crash.txt")
            continue;
        // Host bake caches that a build no longer copies into bin/ (the
        // Makefile skips them), but an older bin/ still carries: the GI solve
        // and the baked shadow decals. Nothing on the console reads either -
        // what ships is the PIXELS they produce, in aomap/, aoatlas/ and
        // shadowatlas/ - and a GI cache is megabytes of disc for nothing.
        if (rel.rfind("gi/", 0) == 0 || rel.rfind("shadow/", 0) == 0) continue;
        if (rel.size() > 4 && rel.compare(rel.size() - 4, 4, ".sym") == 0)
            continue;
        remaining.insert(rel);
    }
    if (remaining.empty()) return "bin/ is empty - build the project first.";

    // Automatic order: group rules over the full file set.
    std::vector<OrderedFile> autoOrder;
    auto take = [&](const std::string& rel, const std::string& group) {
        auto it = remaining.find(rel);
        if (it == remaining.end()) return;
        autoOrder.push_back({rel, group, false});
        remaining.erase(it);
    };

    take(p.elfName(), "boot");
    // The ELF exists (checked above) but the bin/ scan did not yield it - a
    // name that leaves bin/ ("../x") or starts with a dot. Everything below
    // indexes autoOrder.front() as the boot file, so stop here.
    if (autoOrder.empty())
        return "the ELF '" + p.elfName() + "' is not a file inside bin/ - "
               "check the project name.";
    autoOrder.front().isoName = project::discBootFileName(p);
    for (const HudImage& h : p.hud) take(binPathOf(h.imagePath), "startup");
    for (const HudBar& b : p.hudBars) {
        if (!b.fillImage.imagePath.empty())
            take(binPathOf(b.fillImage.imagePath), "startup");
        if (!b.frameImage.imagePath.empty())
            take(binPathOf(b.frameImage.imagePath), "startup");
    }
    take("hud/use.png", "startup");
    take("hud/loading.png", "startup");
    take("hud/loading-white.png", "startup");
    // Loading screens draw during every scene load (including boot), so their
    // assets sit with the startup group. Text sprites use the same
    // screen-index mangle as the save-time bake ("ls-<i>-<name>").
    for (size_t si = 0; si < p.loadingScreens.size(); ++si) {
        const LoadingScreenDef& ls = p.loadingScreens[si];
        for (const HudImage& h : ls.images) take(binPathOf(h.imagePath), "startup");
        for (const LoadingBar& b : ls.bars)
            if (!b.segImage.imagePath.empty())
                take(binPathOf(b.segImage.imagePath), "startup");
        for (const HudText& t : ls.texts)
            take("hud/" + menubake::textFileName("ls-" + std::to_string(si) + "-" + t.name),
                 "startup");
        for (const LoadingAnim& a : ls.anims)
            for (const HudImage& f : a.frames) take(binPathOf(f.imagePath), "startup");
        if (ls.waitForButton)
            take("hud/" + menubake::textFileName("ls-" + std::to_string(si) + "-continue"),
                 "startup");
    }
    // Boot splash images (shown before the first scene) belong to startup too.
    if (p.settings.showEngineLogo) {  // the animated TyraX logo (src/boot_logo.cpp)
        take(bootlogo::kAnimBin, "startup");
        take(bootlogo::kSoundBin, "startup");
    }
    for (const SplashScreen& s : p.splashScreens) {
        if (!s.image.imagePath.empty()) take(binPathOf(s.image.imagePath), "startup");
        if (!s.animPath.empty()) take(binPathOf(s.animPath), "startup");
        if (!s.soundPath.empty()) take(adpcmPathOf(s.soundPath), "startup");
    }
    for (const std::string& s : p.sounds) take(adpcmPathOf(s), "startup");
    for (const SceneData& s : p.scenes) {
        const std::string group = "scene:" + s.name;
        // The terrain material is compiled away (its Kd + texture index are
        // baked); only its map_Kd texture reaches the disc - group that.
        const std::string terrainTex =
            project::resolveTerrainMaterial(p, project::resolvedSettings(p, s).terrainMaterial)
                .texture;
        if (!terrainTex.empty()) take(binPathOf(terrainTex), group);
        for (const SceneObject& o : s.objects) {
            if (!o.materialPath.empty()) take(binPathOf(o.materialPath), group);
            // Models ship as build artifacts - a static .obj as its baked
            // .tmdl, an animated .glb as its .tskl - so the scene group has to
            // claim the artifact name. The source name is still tried: a
            // project whose bake was skipped keeps working (and it costs
            // nothing when the file is not in bin/).
            if (!o.modelPath.empty()) {
                take(binPathOf(templates::bakedModelPath(o.modelPath,
                                                         o.materialPath)),
                     group);
                take(binPathOf(o.modelPath), group);
            }
        }
    }
    // Road tables on disk (docs/roads.md "Tables on disk"): read piece by piece
    // while the roads stream, so it sits with the scenes, before the music.
    take("roadfile/roads.bin", "roads");
    for (const std::string& m : p.music) take(binPathOf(m), "music");
    for (const auto& rel : std::set<std::string>(remaining)) take(rel, "other");

    // Manual pins: <project>/iso-layout.txt, one bin-relative path per line.
    std::set<std::string> pinned;
    std::vector<std::string> pinOrder;
    {
        std::ifstream layout(fs::path(p.dir) / "iso-layout.txt");
        std::string line;
        while (std::getline(layout, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t b = line.find_first_not_of(" \t");
            if (b == std::string::npos || line[b] == '#') continue;
            line = line.substr(b, line.find_last_not_of(" \t") - b + 1);
            std::replace(line.begin(), line.end(), '\\', '/');
            if (line == p.elfName()) continue;  // always first anyway
            bool inBin = false;
            for (const auto& f : autoOrder) inBin |= (f.rel == line);
            if (!inBin) {
                if (log) log("[editor] iso-layout.txt: '" + line + "' is not in bin/ - skipped.");
                continue;
            }
            if (pinned.insert(line).second) pinOrder.push_back(line);
        }
    }
    if (manualOrder) *manualOrder = !pinOrder.empty();

    out.clear();
    out.push_back(autoOrder.front());  // the ELF
    for (const auto& rel : pinOrder)
        for (const auto& f : autoOrder)
            if (f.rel == rel) out.push_back({f.rel, f.group, true, f.isoName});
    for (size_t i = 1; i < autoOrder.size(); ++i)
        if (!pinned.count(autoOrder[i].rel)) out.push_back(autoOrder[i]);
    return "";
}


// ---------------------------------------------------------------------------
// Room packs (docs/disc-image.md "Room packs"): one PACKS/S<scene>_L<layer>.PAK
// per streaming layer, holding every bin/ file the layer's objects open -
// material, baked model, and the textures their .mtl files name. Opened one
// by one, a layer's files cost a directory read plus a seek EACH (PCSX2 with
// real disc timing: ~450 ms per texture, 27 s for a 45-model room); the
// engine instead reads the pack in one background sweep and serves the files
// from RAM (vendor/tyra/engine/src/file/disc_map.cpp). The loose copies stay
// on the disc, so a pack that cannot be read only costs speed.
static constexpr uint32_t kMaxPackBytes = 8u * 1024u * 1024u;  // RAM ceiling

static void packMtlTextures(const fs::path& bin, const std::string& mtlRel,
                            std::vector<std::string>& out) {
    std::ifstream in(bin / mtlRel);
    if (!in) return;
    const std::string dir = mtlRel.find('/') == std::string::npos
                                ? std::string()
                                : mtlRel.substr(0, mtlRel.find_last_of('/') + 1);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t b = line.find_first_not_of(" \t");
        if (b == std::string::npos) continue;
        line = line.substr(b);
        if (line.rfind("map_", 0) != 0 && line.rfind("refl", 0) != 0) continue;
        // the file name is the last token (options such as -s come first)
        size_t e = line.find_last_not_of(" \t");
        size_t st = line.find_last_of(" \t", e);
        if (st == std::string::npos) continue;
        const std::string name = line.substr(st + 1, e - st);
        if (name.empty() || name[0] == '@') continue;  // "@sky" = env map
        out.push_back(dir + name);
    }
}


// A PNG with its image data re-stored at zlib level 0: the same IHDR, PLTE,
// tRNS and pixels byte for byte, but the console's libpng no longer inflates
// (measured in PCSX2: worst load frames 48 -> 40 ms in the library, 78 -> 58
// in the safe room, for +4% pack size - palettized textures barely compress
// anyway). Anything unexpected returns the file unchanged.
static uint32_t pngCrc(const unsigned char* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            table[i] = v;
        }
        init = true;
    }
    for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}

static std::string storedPng(const std::string& png) {
    static const char sig[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
    if (png.size() < 8 || png.compare(0, 8, std::string(sig, 8)) != 0) return png;
    auto rd = [&](size_t o) {
        return ((uint32_t)(unsigned char)png[o] << 24) | ((uint32_t)(unsigned char)png[o + 1] << 16) |
               ((uint32_t)(unsigned char)png[o + 2] << 8) | (uint32_t)(unsigned char)png[o + 3];
    };
    std::string idat;
    std::vector<std::pair<size_t, size_t>> others;  // (start, total length) of non-IDAT chunks
    size_t firstIdat = 0;
    for (size_t o = 8; o + 12 <= png.size();) {
        const uint32_t n = rd(o);
        if (o + 12 + (size_t)n > png.size()) return png;
        const std::string type = png.substr(o + 4, 4);
        if (type == "IDAT") {
            if (!firstIdat) firstIdat = others.size() + 1;
            idat.append(png, o + 8, n);
        } else {
            others.push_back({o, 12 + (size_t)n});
        }
        o += 12 + n;
    }
    if (idat.empty() || !firstIdat) return png;
    int rawLen = 0;
    char* raw = stbi_zlib_decode_malloc(idat.data(), (int)idat.size(), &rawLen);
    if (!raw) return png;
    // zlib: header, stored blocks of <= 65535 bytes, adler32
    std::string z = std::string("\x78\x01", 2);
    uint32_t a = 1, b = 0;
    for (int i = 0; i < rawLen; ++i) {
        a = (a + (unsigned char)raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    for (int off = 0; off < rawLen || (rawLen == 0 && off == 0);) {
        const int n = std::min(65535, rawLen - off);
        const bool last = off + n >= rawLen;
        z.push_back(last ? 1 : 0);
        z.push_back((char)(n & 0xFF));
        z.push_back((char)(n >> 8));
        z.push_back((char)(~n & 0xFF));
        z.push_back((char)((~n >> 8) & 0xFF));
        z.append(raw + off, (size_t)n);
        off += n;
        if (last) break;
    }
    std::free(raw);
    const uint32_t adler = (b << 16) | a;
    for (int k = 3; k >= 0; --k) z.push_back((char)((adler >> (8 * k)) & 0xFF));
    auto chunk = [](const std::string& type, const std::string& data) {
        std::string c;
        const uint32_t n = (uint32_t)data.size();
        for (int k = 3; k >= 0; --k) c.push_back((char)((n >> (8 * k)) & 0xFF));
        c += type;
        c += data;
        const std::string td = type + data;
        const uint32_t crc =
            pngCrc(reinterpret_cast<const unsigned char*>(td.data()), td.size()) ^ 0xFFFFFFFFu;
        for (int k = 3; k >= 0; --k) c.push_back((char)((crc >> (8 * k)) & 0xFF));
        return c;
    };
    std::string out(sig, 8);
    for (size_t i = 0; i < others.size(); ++i) {
        if (i + 1 == firstIdat) out += chunk("IDAT", z);
        out.append(png, others[i].first, others[i].second);
    }
    if (firstIdat > others.size()) out += chunk("IDAT", z);
    return out;
}


// The engine's own texture, baked: "TTEX" v1 + exactly the TextureBuilderData
// PngLoader would build on the console (vendor/tyra/engine/src/loaders/
// texture/png_loader.cpp) - 8-bit indices with the CSM1-rotated 16x16 CLUT,
// or RGB / RGBA with alpha scaled to the GS's 0-128. The console then copies
// instead of running libpng (16 ms per 256 px texture in PCSX2, even with the
// image data stored). Header (32 bytes, little-endian): magic, u8 version,
// u8 bpp, u8 gsComponents, u8 clutBpp, u16 w, u16 h, u16 clutW, u16 clutH,
// u32 dataSize, u32 clutSize, 8 bytes zero; then data, then clut. Returns ""
// for anything PngLoader would not take this way (4-bit, 16-bit, grey,
// interlaced, sizes the engine rejects) - the caller keeps the PNG.
static std::string bakeTtex(const std::string& png) {
    static const char sig[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
    if (png.size() < 8 || png.compare(0, 8, std::string(sig, 8)) != 0) return "";
    auto rd = [&](size_t o) {
        return ((uint32_t)(unsigned char)png[o] << 24) | ((uint32_t)(unsigned char)png[o + 1] << 16) |
               ((uint32_t)(unsigned char)png[o + 2] << 8) | (uint32_t)(unsigned char)png[o + 3];
    };
    uint32_t w = 0, h = 0;
    int depth = 0, ctype = -1, interlace = 0;
    std::string idat, plte, trns;
    for (size_t o = 8; o + 12 <= png.size();) {
        const uint32_t n = rd(o);
        if (o + 12 + (size_t)n > png.size()) return "";
        const std::string type = png.substr(o + 4, 4);
        if (type == "IHDR" && n >= 13) {
            w = rd(o + 8);
            h = rd(o + 12);
            depth = (unsigned char)png[o + 16];
            ctype = (unsigned char)png[o + 17];
            interlace = (unsigned char)png[o + 20];
        } else if (type == "IDAT") {
            idat.append(png, o + 8, n);
        } else if (type == "PLTE") {
            plte.assign(png, o + 8, n);
        } else if (type == "tRNS") {
            trns.assign(png, o + 8, n);
        }
        o += 12 + n;
    }
    auto pow2 = [](uint32_t v) { return v >= 8 && v <= 512 && (v & (v - 1)) == 0; };
    if (!pow2(w) || !pow2(h) || interlace != 0) return "";
    if (depth != 8 && !(depth == 4 && ctype == 3)) return "";
    int channels = 0;  // bytes per pixel for the filters (1 for 4-bit too)
    if (ctype == 3) channels = 1;
    else if (ctype == 2) channels = 3;
    else if (ctype == 6) channels = 4;
    else return "";
    // tRNS on RGB (a colour key) or a palette without PLTE: leave to libpng
    if ((ctype == 2 && !trns.empty()) || (ctype == 3 && plte.empty())) return "";
    int rawLen = 0;
    char* raw = stbi_zlib_decode_malloc(idat.data(), (int)idat.size(), &rawLen);
    if (!raw) return "";
    const size_t stride = depth == 4 ? (size_t)w / 2 : (size_t)w * channels;
    if ((size_t)rawLen < (stride + 1) * h) {
        std::free(raw);
        return "";
    }
    // undo the per-row filters
    std::vector<unsigned char> px((size_t)stride * h);
    const unsigned char* in = reinterpret_cast<const unsigned char*>(raw);
    for (uint32_t y = 0; y < h; ++y) {
        const int f = in[y * (stride + 1)];
        const unsigned char* src = in + y * (stride + 1) + 1;
        unsigned char* dst = px.data() + y * stride;
        const unsigned char* up = y ? dst - stride : nullptr;
        for (size_t x = 0; x < stride; ++x) {
            const int a = x >= (size_t)channels ? dst[x - channels] : 0;
            const int b = up ? up[x] : 0;
            const int c = (up && x >= (size_t)channels) ? up[x - channels] : 0;
            int v = src[x];
            switch (f) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: {
                    const int p = a + b - c;
                    const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                    v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    break;
                }
                default: std::free(raw); return "";
            }
            dst[x] = (unsigned char)v;
        }
    }
    std::free(raw);
    std::string data, clut;
    int bpp = 32, comps = 1, clutW = 0, clutH = 0;
    if (ctype == 3 && depth == 4) {
        // handle4bppPalletized: the rows' bytes with their nibbles swapped
        // (GS PSMT4 keeps the left pixel in the low nibble), an 8x2 CLUT,
        // no rotation
        bpp = 4;
        clutW = 8;
        clutH = 2;
        data.resize(px.size());
        for (size_t i = 0; i < px.size(); ++i)
            data[i] = (char)((unsigned char)((px[i] << 4) | (px[i] >> 4)));
        unsigned char c[16 * 4] = {};
        const int entries = (int)std::min<size_t>(16, plte.size() / 3);
        for (int i = 0; i < entries; ++i) {
            c[i * 4 + 0] = (unsigned char)plte[i * 3 + 0];
            c[i * 4 + 1] = (unsigned char)plte[i * 3 + 1];
            c[i * 4 + 2] = (unsigned char)plte[i * 3 + 2];
            c[i * 4 + 3] = 0x80;
        }
        for (int i = 0; i < (int)trns.size() && i < 16; ++i)
            c[i * 4 + 3] = (unsigned char)((unsigned char)trns[i] >> 1);
        clut.assign(reinterpret_cast<const char*>(c), sizeof(c));
    } else if (ctype == 3) {
        bpp = 8;
        clutW = clutH = 16;
        data.assign(reinterpret_cast<const char*>(px.data()), px.size());
        unsigned char c[256 * 4] = {};
        const int entries = (int)std::min<size_t>(256, plte.size() / 3);
        for (int i = 0; i < entries; ++i) {
            c[i * 4 + 0] = (unsigned char)plte[i * 3 + 0];
            c[i * 4 + 1] = (unsigned char)plte[i * 3 + 1];
            c[i * 4 + 2] = (unsigned char)plte[i * 3 + 2];
            c[i * 4 + 3] = 0x80;
        }
        for (int i = 0; i < (int)trns.size() && i < 256; ++i)
            c[i * 4 + 3] = (unsigned char)((unsigned char)trns[i] >> 1);
        for (int i = 0; i < entries; ++i)  // "rotate clut", as PngLoader does
            if ((i & 0x18) == 8)
                for (int k = 0; k < 4; ++k) std::swap(c[i * 4 + k], c[(i + 8) * 4 + k]);
        clut.assign(reinterpret_cast<const char*>(c), sizeof(c));
    } else if (ctype == 2) {
        bpp = 24;
        comps = 0;  // TEXTURE_COMPONENTS_RGB
        data.assign(reinterpret_cast<const char*>(px.data()), px.size());
    } else {
        bpp = 32;
        data.resize(px.size());
        for (size_t i = 0; i < px.size(); i += 4) {
            data[i] = (char)px[i];
            data[i + 1] = (char)px[i + 1];
            data[i + 2] = (char)px[i + 2];
            data[i + 3] = (char)((px[i + 3] * 128 + 127) / 255);
        }
    }
    std::string out = "TTEX";
    out.push_back(1);
    out.push_back((char)bpp);
    out.push_back((char)comps);
    out.push_back((char)32);  // clutBpp: bpp32 (PngLoader's for every texture)
    auto put16 = [&](uint32_t v) {
        out.push_back((char)(v & 0xFF));
        out.push_back((char)((v >> 8) & 0xFF));
    };
    auto put32 = [&](uint32_t v) {
        for (int k = 0; k < 4; ++k) out.push_back((char)((v >> (8 * k)) & 0xFF));
    };
    put16(w);
    put16(h);
    put16((uint32_t)clutW);
    put16((uint32_t)clutH);
    put32((uint32_t)data.size());
    put32((uint32_t)clut.size());
    out.append(8, '\0');
    out += data;
    out += clut;
    return out;
}

struct RoomPack {
    std::string rel;   // "packs/s0_l2.pak"
    std::string data;  // the whole file
    size_t files = 0;
};

static std::vector<RoomPack> buildRoomPacks(const Project& p, const LogFn& log) {
    std::vector<RoomPack> packs;
    const fs::path bin = fs::path(p.dir) / "bin";
    std::error_code ec;
    for (size_t si = 0; si < p.scenes.size(); ++si) {
        const SceneData& sc = p.scenes[si];
        for (size_t li = 0; li < sc.layers.size(); ++li) {
            std::vector<std::string> want;
            for (const SceneObject& o : sc.objects) {
                if (o.layer != sc.layers[li].name) continue;
                std::vector<std::string> mtls;
                if (!o.materialPath.empty()) {
                    want.push_back(binPathOf(o.materialPath));
                    mtls.push_back(binPathOf(o.materialPath));
                }
                if (!o.modelPath.empty()) {
                    const std::string baked =
                        binPathOf(templates::bakedModelPath(o.modelPath, o.materialPath));
                    want.push_back(baked);
                    want.push_back(binPathOf(o.modelPath));
                    for (const std::string& m : {baked, binPathOf(o.modelPath)}) {
                        const size_t dot = m.find_last_of('.');
                        if (dot == std::string::npos) continue;
                        want.push_back(m.substr(0, dot) + ".mtl");
                        mtls.push_back(m.substr(0, dot) + ".mtl");
                    }
                }
                for (const std::string& m : mtls) packMtlTextures(bin, m, want);
            }
            // unique, existing, in a stable order
            std::vector<std::string> files;
            std::set<std::string> seen;
            for (const std::string& r : want) {
                if (r.empty() || !seen.insert(r).second) continue;
                if (fs::is_regular_file(bin / r, ec)) files.push_back(r);
            }
            if (files.empty()) continue;
            // header + index, then the data 16-byte aligned
            std::string index;
            std::vector<std::string> blobs;
            uint32_t headerSize = 12;
            for (const std::string& r : files) headerSize += 10 + (uint32_t)r.size();
            uint32_t off = (headerSize + 15u) & ~15u;
            std::string body;
            bool tooBig = false;
            auto put32 = [](std::string& d, uint32_t v) {
                for (int k = 0; k < 4; ++k) d.push_back((char)((v >> (8 * k)) & 0xFF));
            };
            for (const std::string& r : files) {
                std::ifstream in(bin / r, std::ios::binary);
                std::string data((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
                if (r.size() > 4 && r.compare(r.size() - 4, 4, ".png") == 0) {
                    std::string baked = bakeTtex(data);
                    data = baked.empty() ? storedPng(data) : std::move(baked);
                }
                std::string key = upper(r);
                std::replace(key.begin(), key.end(), '/', '\\');
                put32(index, off);
                put32(index, (uint32_t)data.size());
                index.push_back((char)(key.size() & 0xFF));
                index.push_back((char)((key.size() >> 8) & 0xFF));
                index += key;
                off += (uint32_t)data.size();
                const uint32_t pad = (16u - (off & 15u)) & 15u;
                off += pad;
                body += data;
                body.append(pad, '\0');
                if (off > kMaxPackBytes) { tooBig = true; break; }
            }
            const std::string rel =
                "packs/s" + std::to_string(si) + "_l" + std::to_string(li) + ".pak";
            if (tooBig) {
                if (log)
                    log("[editor] Room pack skipped for layer '" + sc.layers[li].name +
                        "': over " + std::to_string(kMaxPackBytes >> 20) +
                        " MB - it loads file by file (slower from disc).");
                continue;
            }
            RoomPack pk;
            pk.rel = rel;
            pk.files = files.size();
            pk.data = "TXPK";
            put32(pk.data, 1);
            put32(pk.data, (uint32_t)files.size());
            pk.data += index;
            pk.data.append(((headerSize + 15u) & ~15u) - headerSize, '\0');
            pk.data += body;
            packs.push_back(std::move(pk));
        }
    }
    return packs;
}

// SYSTEM.CNF, generated in memory; \r\n like retail discs. bootName is the
// ELF's name ON THE DISC - the project's title id ("SLUS_213.45"), or the ELF
// name squeezed into 8.3 for a project without one.
static std::string systemCnfText(const std::string& bootName) {
    return "BOOT2 = cdrom0:\\" + bootName + ";1\r\nVER = 1.00\r\n";
}

// The .iso's file name from the project name, which comes from a project file
// and may hold anything: only the name's own characters survive, so a
// "../../x" project cannot write outside its folder.
static std::string isoFileName(const std::string& name) {
    std::string out;
    for (char c : name)
        out += (c == '/' || c == '\\' || c == ':' || (unsigned char)c < 0x20) ? '_' : c;
    if (out.find_first_not_of(". ") == std::string::npos) out = "game";
    return out + ".iso";
}

// THE PS2'S CD DRIVER IS NOT A GENERAL ISO9660 READER, and a disc that a PC
// mounts happily can still be unreadable on the console. cdvdman - the IOP
// module in every BIOS, the one retail games and our game both open files
// through (ps2sdk's iop/cdvd/cdvdman is a faithful reimplementation) - looks a
// file up by reading exactly ONE 2048-byte sector of its directory into a
// 64-entry table (CD_cachefile), reads exactly one sector of the path table
// into a 128-entry table (CD_newmedia), and copies names into a 16-byte
// field. A directory whose records spill past its first sector simply does
// not contain the rest as far as the console is concerned: bin/'s asset
// folders hold well over a hundred files each, so every file sorting after
// the first ~35 failed to open ("open fail" in PCSX2's IOP log) and the game
// came up without most of its models, textures and materials.
//
// So the disc does not carry bin/'s tree. Every file lands in a bucket
// directory under a short generated 8.3 name ("_03/F0123.BIN"), at most
// kBucketFiles per bucket so each directory fits in one sector, and
// TYRAFS.MAP (beside the boot ELF) records "logical path -> disc path". The
// engine reads the map on its first cdrom0: open and translates every path
// at libcglue's open/stat (vendor/tyra/engine/src/file/disc_map.cpp), so game
// code - and tinyobj's mtl lookups next to an .obj - keep using bin/ names.
// Buckets are filled in LAYOUT order, so files loaded together also share a
// directory sector, which is the one sector cdvdman caches.
static constexpr int kBucketFiles = 40;  // 68 + 40 * 44 B = 1828 B < 2048
static constexpr int kMaxBuckets = 48;   // root: ~3 files + 48 dir records < 2048
static constexpr const char* kMapName = "TYRAFS.MAP";

// The map's key for a bin-relative path: how the engine normalises a cdrom0:
// path before looking it up (upper case, '\' separators, no ";1").
static std::string mapKey(const std::string& rel) {
    std::string k = upper(rel);
    std::replace(k.begin(), k.end(), '/', '\\');
    return k;
}

// Shared by plan() and build(): ordered files -> iso9660 entries + the map.
// owners[i] is the OrderedFile behind entries[i] (nullptr for SYSTEM.CNF and
// the map, which the editor generates - in memory, never as a temp file).
static std::string makeEntries(const Project& p, const std::vector<OrderedFile>& ordered,
                               std::vector<iso9660::FileEntry>* entries,
                               std::vector<const OrderedFile*>* owners,
                               std::vector<RoomPack>* packs = nullptr) {
    const fs::path bin = fs::path(p.dir) / "bin";
    const int dataFiles = (int)ordered.size() - 1;  // everything but the ELF
    if (dataFiles + (packs ? (int)packs->size() : 0) > kBucketFiles * kMaxBuckets)
        return "too many files for a PS2 disc: " + std::to_string(dataFiles) +
               " (the console's CD driver can address at most " +
               std::to_string(kBucketFiles * kMaxBuckets) + ")";
    std::set<std::string> keys;
    std::string map =
        "# TyraX disc map: one <bin/ path> TAB <disc path> line per file, read at\n"
        "# engine boot (docs/disc-image.md). Lines without a tab are comments.\n";
    iso9660::FileEntry cnf;
    cnf.isoPath = "SYSTEM.CNF";
    cnf.inMemory = true;
    cnf.data = systemCnfText(project::discBootFileName(p));
    entries->push_back(std::move(cnf));
    owners->push_back(nullptr);
    size_t mapEntry = 0;
    for (size_t i = 0; i < ordered.size(); ++i) {
        const OrderedFile& f = ordered[i];
        std::string isoPath;
        if (i == 0) {
            isoPath = f.isoName.empty() ? upper(f.rel) : f.isoName;  // the boot ELF
        } else {
            const int n = (int)i - 1;
            char buf[32];
            std::snprintf(buf, sizeof(buf), "_%02d/F%04d.BIN", n / kBucketFiles, n);
            isoPath = buf;
            // The map is one "key<TAB>value" line per file: a tab or a line
            // break in a name would split its line and silently drop it.
            if (f.rel.find_first_of("\t\r\n") != std::string::npos)
                return "file name with a tab or line break cannot go on a disc: " + f.rel;
            const std::string key = mapKey(f.rel);
            if (!keys.insert(key).second)
                return "name collision after upper-casing: " + f.rel;
            std::string disc = isoPath;
            std::replace(disc.begin(), disc.end(), '/', '\\');
            map += key + "\t" + disc + "\n";
        }
        entries->push_back({bin / f.rel, isoPath});
        owners->push_back(&f);
        if (i == 0) {  // the map sits right behind the ELF: it is read first
            iso9660::FileEntry m;
            m.isoPath = kMapName;
            m.inMemory = true;
            mapEntry = entries->size();
            entries->push_back(std::move(m));
            owners->push_back(nullptr);
        }
    }
    // Room packs ride behind everything else, each one contiguous.
    if (packs) {
        int n = (int)ordered.size() - 1;
        for (RoomPack& pk : *packs) {
            if (n >= kBucketFiles * kMaxBuckets)
                return "too many files for a PS2 disc once room packs are added";
            char buf[32];
            std::snprintf(buf, sizeof(buf), "_%02d/F%04d.BIN", n / kBucketFiles, n);
            ++n;
            std::string disc = buf;
            std::replace(disc.begin(), disc.end(), '/', '\\');
            map += mapKey(pk.rel) + "\t" + disc + "\n";
            iso9660::FileEntry e;
            e.isoPath = buf;
            e.inMemory = true;
            e.data = pk.data;
            entries->push_back(std::move(e));
            owners->push_back(nullptr);
        }
    }
    if (mapEntry) (*entries)[mapEntry].data = std::move(map);
    return "";
}

std::string plan(const Project& p, Plan* out, const LogFn& log) {
    std::vector<OrderedFile> ordered;
    std::string err = orderFiles(p, ordered, &out->manualOrder, log);
    if (!err.empty()) return err;

    std::vector<iso9660::FileEntry> entries;
    std::vector<const OrderedFile*> owners;
    std::vector<RoomPack> packs = buildRoomPacks(p, log);
    err = makeEntries(p, ordered, &entries, &owners, &packs);
    if (err.empty()) {
        iso9660::PlannedImage img;
        err = iso9660::plan(entries, &img);
        if (err.empty()) {
            out->items.clear();
            out->dataStartLba = img.dataStartLba;
            out->totalSectors = img.totalSectors;
            for (size_t i = 0; i < img.files.size(); ++i) {
                const auto& f = img.files[i];
                PlanItem item;
                item.isoPath = f.isoPath;
                item.lba = f.lba;
                item.size = f.size;
                item.sectors = (f.size + 2047) / 2048;
                if (!owners[i]) {
                    item.group = "boot";
                } else {
                    item.relPath = owners[i]->rel;
                    item.group = owners[i]->group;
                    item.pinned = owners[i]->pinned;
                }
                out->items.push_back(item);
            }
        }
    }
    return err;
}

// Shared core for build() and buildEsr() (ESR port from TyraX PR #133). With
// esr = true the data sits above the UDF reserved area, the image gets a -esr
// suffix, and the ESR UDF bridge + patch are layered on after writing.
static std::string writeImage(const Project& p, bool esr, const LogFn& log) {
    std::vector<OrderedFile> ordered;
    bool manual = false;
    std::string err = orderFiles(p, ordered, &manual, log);
    if (!err.empty()) return err;
    if (manual) log("[editor] Applied pinned order from iso-layout.txt.");

    std::vector<iso9660::FileEntry> entries;
    std::vector<const OrderedFile*> owners;
    std::map<std::string, const OrderedFile*> byIso;
    std::vector<RoomPack> packs = buildRoomPacks(p, log);
    err = makeEntries(p, ordered, &entries, &owners, &packs);

    fs::path iso;
    std::vector<iso9660::PlacedFile> placed;
    uint32_t totalSectors = 0;
    if (err.empty()) {
        std::string volume = upper(p.name).substr(0, 32);
        for (char& c : volume)
            if (std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_").find(c) ==
                std::string::npos)
                c = '_';
        for (size_t i = 0; i < entries.size(); ++i) byIso[entries[i].isoPath] = owners[i];
        iso = fs::path(p.dir) / isoFileName(p.name);
        iso9660::Options opt;
        if (esr) {
            iso.replace_filename(iso.stem().string() + "-esr.iso");
            opt.firstDataLba = esrudf::kFirstDataLba;
            opt.tailReserveSectors = esrudf::kTailReserveSectors;
            iso9660::PlannedImage img;
            err = iso9660::plan(entries, &img, opt);
            totalSectors = img.totalSectors;
        }
        if (err.empty()) err = iso9660::write(iso, volume, entries, &placed, opt);
    }
    std::error_code ec;
    if (!err.empty()) return err;

    for (const RoomPack& pk : packs) {
        char line[256];
        snprintf(line, sizeof(line), "[editor] Room pack %s: %zu files, %.2f MB",
                 pk.rel.c_str(), pk.files, pk.data.size() / (1024.0 * 1024.0));
        log(line);
    }
    log("[editor] Disc layout (LBA order = physical order):");
    for (const auto& f : placed) {
        const OrderedFile* of = byIso.count(f.isoPath) ? byIso[f.isoPath] : nullptr;
        std::string group = of ? of->group : "boot";
        if (of && of->pinned) group += "*";
        // The disc name, then the bin/ file it carries (the map's two columns).
        std::string name = f.isoPath;
        if (of && upper(of->rel) != f.isoPath) name += "  <- " + of->rel;
        char line[512];
        snprintf(line, sizeof(line), "[editor]   LBA %6u  %9u B  %-12s %s", f.lba, f.size,
                 group.c_str(), name.c_str());
        log(line);
    }
    log("[editor] Boot file: " + project::discBootFileName(p) +
        " (SYSTEM.CNF BOOT2)" +
        (p.settings.titleId.empty()
             ? " - no title id set, so the ELF's own name; Project "
               "Preferences > Build & debug assigns one."
             : ", saves in mc0:" + project::saveGameDirName(p)));
    if (esr) {
        if (err = esrudf::makeEsrCompatible(iso, totalSectors, log); !err.empty()) return err;
    }
    char sum[256];
    snprintf(sum, sizeof(sum), "[editor] ISO written: %s (%.1f MB, %zu files)",
             iso.string().c_str(), (double)fs::file_size(iso, ec) / (1024.0 * 1024.0),
             placed.size());
    log(sum);
    if (esr)
        log("[editor] ESR-compatible image: burn to DVD-R and boot via ESR on a "
            "modded PS2. (PCSX2 still runs it as a plain disc - ESR itself is not "
            "emulated.)");
    else
        log("[editor] Boot it in PCSX2 (System > Start File) or burn to DVD-R. Tip: "
            "Project > Disc Layout... reorders files on the disc.");
    return "";
}

std::string build(const Project& p, const LogFn& log) { return writeImage(p, false, log); }
std::string buildEsr(const Project& p, const LogFn& log) { return writeImage(p, true, log); }

// --- FreeDVDBoot -----------------------------------------------------------
//
// The exploit lives entirely in two files the user supplies; the third name in
// VIDEO_TS/ is the ELF to launch. We only place them - see docs/freedvdboot.md
// for what actually happens on the console.
static constexpr const char* kFdvdbTrigger = "VIDEO_TS.IFO";
static constexpr const char* kFdvdbSetup = "VTS_01_0.IFO";
static constexpr const char* kFdvdbProgram = "VTS_02_0.IFO";  // = our ELF

// Partition logical block 0. It has to clear the anchor at sector 256, and
// sitting immediately after it keeps every file addressable by a short_ad.
static constexpr uint32_t kFdvdbPartitionStart = 257;

// The user may point at the version directory or at the VIDEO_TS inside it;
// both are the obvious thing to pick in a file dialog, so accept either.
static fs::path resolveVideoTs(const std::string& exploitDir) {
    std::error_code ec;
    const fs::path root(exploitDir);
    if (fs::is_regular_file(root / "VIDEO_TS" / kFdvdbTrigger, ec))
        return root / "VIDEO_TS";
    if (fs::is_regular_file(root / kFdvdbTrigger, ec)) return root;
    return {};
}

bool isFreeDvdBootDir(const std::string& exploitDir, std::string* why) {
    auto fail = [&](const std::string& msg) {
        if (why) *why = msg;
        return false;
    };
    if (exploitDir.empty()) return fail("no FreeDVDBoot folder set");
    std::error_code ec;
    if (!fs::is_directory(fs::path(exploitDir), ec))
        return fail("not a folder: " + exploitDir);
    const fs::path vts = resolveVideoTs(exploitDir);
    if (vts.empty())
        return fail(std::string("no VIDEO_TS/") + kFdvdbTrigger + " under " + exploitDir);
    if (!fs::is_regular_file(vts / kFdvdbSetup, ec))
        return fail(std::string("missing ") + kFdvdbSetup + " in " + vts.string());
    if (why) why->clear();
    return true;
}

// FreeDVDBoot's loader is still resident when the ELF it launches takes over,
// so an ELF whose segments cover the loader's own code hangs the console. The
// two ranges are documented in CTurt's README (github.com/CTurt/FreeDVDBoot).
struct MemRange {
    uint32_t lo, hi;  // inclusive
};
static constexpr MemRange kFdvdbLoaderRanges[] = {{0x84000, 0x85fff}, {0x250000, 0x29ffff}};

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

// Reports every PT_LOAD segment that overlaps the loader. Returns an error only
// when the ELF cannot be parsed at all; a clash is reported through out.
static std::string checkElfAgainstLoader(const fs::path& elf, std::vector<std::string>* clashes) {
    std::ifstream f(elf, std::ios::binary);
    if (!f) return "cannot read " + elf.string();
    uint8_t hdr[52];
    if (!f.read((char*)hdr, sizeof(hdr))) return "not an ELF (too short): " + elf.string();
    if (memcmp(hdr, "\x7f" "ELF", 4) != 0 || hdr[4] != 1 || hdr[5] != 1)
        return "not a 32-bit little-endian ELF: " + elf.string();

    const uint32_t phoff = rd32(&hdr[0x1c]);
    const uint16_t phentsize = rd16(&hdr[0x2a]);
    const uint16_t phnum = rd16(&hdr[0x2c]);
    if (phentsize < 32 || phnum == 0) return "ELF has no program headers: " + elf.string();

    for (uint16_t i = 0; i < phnum; ++i) {
        f.seekg((std::streamoff)phoff + (std::streamoff)i * phentsize);
        uint8_t ph[32];
        if (!f.read((char*)ph, sizeof(ph))) return "truncated program header: " + elf.string();
        if (rd32(&ph[0]) != 1) continue;  // PT_LOAD only
        const uint32_t vaddr = rd32(&ph[0x08]), memsz = rd32(&ph[0x14]);
        if (memsz == 0) continue;
        const uint32_t end = vaddr + memsz - 1;
        for (const MemRange& r : kFdvdbLoaderRanges) {
            if (vaddr > r.hi || end < r.lo) continue;
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "segment 0x%08X-0x%08X overlaps the loader's 0x%X-0x%X", vaddr, end,
                     r.lo, r.hi);
            clashes->push_back(msg);
        }
    }
    return "";
}

std::string buildFreeDvdBoot(const Project& p, const std::string& exploitDir, const LogFn& log) {
    std::string why;
    if (!isFreeDvdBootDir(exploitDir, &why))
        return "FreeDVDBoot folder: " + why +
               " - download Filesystems/<your DVD Player version>/ from "
               "github.com/CTurt/FreeDVDBoot and set it in Edit > Preferences.";
    const fs::path vts = resolveVideoTs(exploitDir);

    std::vector<OrderedFile> ordered;
    bool manual = false;
    std::string err = orderFiles(p, ordered, &manual, log);
    if (!err.empty()) return err;
    if (manual) log("[editor] Applied pinned order from iso-layout.txt.");

    // Which program the exploit launches. Booting the game ELF *directly* is
    // the nicer disc - insert it and the game runs - but FreeDVDBoot's loader
    // is still resident when that ELF takes over, so it only works for an ELF
    // that stays clear of the loader's code. A Tyra game does NOT: even an
    // empty project links at 0x100000 and its BSS runs past 0x38F000, straight
    // through 0x250000-0x29FFFF. So the normal disc chainloads through
    // uLaunchELF instead - the initial program CTurt ships in the same folder,
    // which has no such restriction - and the game is picked from its browser.
    std::vector<std::string> clashes;
    if (err = checkElfAgainstLoader(fs::path(p.elfPath()), &clashes); !err.empty()) return err;
    const bool directBoot = clashes.empty();
    std::error_code uec;
    const bool haveULaunchElf = fs::is_regular_file(vts / kFdvdbProgram, uec);
    if (!directBoot && !haveULaunchElf) {
        std::string msg =
            "this ELF cannot be launched directly by FreeDVDBoot, and the folder has no "
            + std::string(kFdvdbProgram) + " (uLaunchELF) to chainload through:";
        for (const std::string& c : clashes) msg += "\n  - " + c;
        msg += "\n  Download the complete Filesystems/<version>/ folder - "
               "VTS_02_0.IFO is uLaunchELF and this export needs it.";
        return msg;
    }
    if (directBoot)
        log("[editor] ELF clears FreeDVDBoot's reserved ranges (0x84000-0x85FFF, "
            "0x250000-0x29FFFF) - the disc boots straight into the game.");
    else
        log("[editor] ELF covers FreeDVDBoot's loader (" + clashes.front() +
            "), so the disc boots uLaunchELF - pick " + project::discBootFileName(p) +
            " from its browser to start the game.");

    // SYSTEM.CNF and the disc map are generated in memory (makeEntries).
    std::vector<iso9660::FileEntry> entries;
    std::vector<const OrderedFile*> owners;
    std::vector<RoomPack> packs = buildRoomPacks(p, log);
    err = makeEntries(p, ordered, &entries, &owners, &packs);

    fs::path iso;
    std::vector<iso9660::PlacedFile> placed;
    uint32_t tailStart = 0;
    // The three VIDEO_TS files go in right behind SYSTEM.CNF and the ELF, so
    // the DVD Player's reads stay near the front of the disc.
    const std::array<std::pair<const char*, fs::path>, 3> videoTs{{
        {kFdvdbTrigger, vts / kFdvdbTrigger},
        {kFdvdbSetup, vts / kFdvdbSetup},
        // Either the game itself or uLaunchELF - see the mode choice above.
        // The game ELF is on the disc under its own name regardless, so the
        // chainloaded case has something to find (and SYSTEM.CNF something to
        // name on a modded console).
        {kFdvdbProgram, directBoot ? fs::path(p.elfPath()) : vts / kFdvdbProgram},
    }};
    if (err.empty()) {
        std::vector<iso9660::FileEntry> withVts;
        withVts.push_back(entries[0]);  // SYSTEM.CNF
        if (entries.size() > 1) withVts.push_back(entries[1]);  // the ELF
        for (const auto& [name, src] : videoTs)
            withVts.push_back({src, std::string("VIDEO_TS/") + name});
        for (size_t i = 2; i < entries.size(); ++i) withVts.push_back(entries[i]);
        entries.swap(withVts);

        std::string volume = upper(p.name).substr(0, 32);
        for (char& c : volume)
            if (std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_").find(c) ==
                std::string::npos)
                c = '_';

        iso9660::Options opt;
        // Sectors 0..256 belong to the UDF volume structures and the anchor;
        // the File Set Descriptor and its terminator take the two after that.
        opt.firstDataLba = udf::firstFreeLba(kFdvdbPartitionStart);
        opt.tailReserveSectors = udf::tailSectors(videoTs.size());

        iso9660::PlannedImage img;
        err = iso9660::plan(entries, &img, opt);
        if (err.empty()) {
            tailStart = img.totalSectors - opt.tailReserveSectors;
            iso = fs::path(p.dir) / (p.name + "-fdvdb.iso");
            err = iso9660::write(iso, volume, entries, &placed, opt);
        }
    }
    std::error_code ec;
    if (!err.empty()) return err;

    // Second filesystem over the same data: what the DVD Player actually reads.
    udf::Options uopt;
    uopt.volumeId = "TYRAX";
    uopt.partitionStartLba = kFdvdbPartitionStart;
    uopt.tailStartLba = tailStart;
    for (const auto& [name, src] : videoTs) {
        (void)src;
        const std::string iso9660Path = std::string("VIDEO_TS/") + name;
        const auto it = std::find_if(placed.begin(), placed.end(), [&](const auto& f) {
            return f.isoPath == iso9660Path;
        });
        if (it == placed.end()) return std::string("internal: ") + name + " was not placed";
        uopt.videoTs.push_back({name, it->lba, it->size});
    }
    if (err = udf::overlay(iso, uopt); !err.empty()) return err;

    for (const udf::FileRef& f : uopt.videoTs) {
        char line[256];
        snprintf(line, sizeof(line), "[editor]   UDF /VIDEO_TS/%-14s LBA %6u  %9u B",
                 f.name.c_str(), f.lba, f.size);
        log(line);
    }
    char sum[512];
    snprintf(sum, sizeof(sum),
             "[editor] FreeDVDBoot ISO written: %s (%.1f MB, %zu files)", iso.string().c_str(),
             (double)fs::file_size(iso, ec) / (1024.0 * 1024.0), placed.size());
    log(sum);
    log(std::string("[editor] Burn to DVD-R at the lowest speed, finalised. Set the "
                    "console's system language to English, then insert the disc - "
                    "nothing has to be installed on the PS2. ") +
        (directBoot ? "The game starts on its own."
                    : "uLaunchELF comes up; open the DVD and run " + project::discBootFileName(p) +
                          ".") +
        " PCSX2 cannot boot this path (it does not emulate the DVD Player); it still "
        "boots the disc as a plain PS2 image.");
    return "";
}

std::string saveManualOrder(const Project& p, const std::vector<std::string>& relPaths) {
    const fs::path file = fs::path(p.dir) / "iso-layout.txt";
    std::error_code ec;
    if (relPaths.empty()) {
        fs::remove(file, ec);
        return "";
    }
    std::ofstream f(file, std::ios::trunc);
    if (!f) return "cannot write " + file.string();
    f << "# Disc order for Export PS2 ISO (bin-relative paths, top = lowest LBA).\n"
         "# Managed by the editor's Disc Layout window; delete this file to\n"
         "# return to the automatic group order.\n";
    for (const auto& rel : relPaths) f << rel << "\n";
    if (!f) return "cannot write " + file.string();
    return "";
}

}  // namespace isoexport
