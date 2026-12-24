#include "flipbook.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <stb_image.h>

#include "pngquant.hpp"
#include "safefile.hpp"

namespace flipbook {

namespace fs = std::filesystem;

namespace {

int pow2Fit(int v) {
    // The nearest power of two (8..512): a 640-wide frame becomes 512, a
    // 300-high one 256 - the splash draws the texture back at its own size.
    int best = 8;
    for (int p = 8; p <= 512; p *= 2)
        if (std::abs(p - v) < std::abs(best - v)) best = p;
    return best;
}

void put16(std::vector<unsigned char>& o, unsigned v) {
    o.push_back((unsigned char)(v & 255));
    o.push_back((unsigned char)((v >> 8) & 255));
}
void put32(std::vector<unsigned char>& o, unsigned v) {
    put16(o, v & 0xFFFF);
    put16(o, v >> 16);
}
void set32(std::vector<unsigned char>& o, size_t at, unsigned v) {
    for (int i = 0; i < 4; ++i) o[at + i] = (unsigned char)((v >> (8 * i)) & 255);
}
unsigned rd16(const unsigned char* d) { return (unsigned)d[0] | ((unsigned)d[1] << 8); }
unsigned rd32(const unsigned char* d) { return rd16(d) | (rd16(d + 2) << 16); }

// One op header: kind (0 skip, 1 literal, 2 fill) and a count >= 1.
void putOp(std::vector<unsigned char>& o, int kind, unsigned count) {
    const unsigned n = count - 1;
    if (n < 63) {
        o.push_back((unsigned char)((kind << 6) | n));
    } else {
        o.push_back((unsigned char)((kind << 6) | 63));
        put16(o, n - 63);
    }
}
constexpr unsigned kMaxRun = 63 + 65535 + 1;

// Codes `cur` against `prev`: unchanged pixels become skips, runs of one
// index fills, the rest literals.
void encodeFrame(const std::vector<unsigned char>& prev, const std::vector<unsigned char>& cur,
                 std::vector<unsigned char>& out) {
    const size_t n = cur.size();
    size_t i = 0;
    std::vector<unsigned char> lit;
    auto flushLit = [&]() {
        size_t at = 0;
        while (at < lit.size()) {
            const unsigned c = (unsigned)std::min<size_t>(lit.size() - at, kMaxRun);
            putOp(out, 1, c);
            out.insert(out.end(), lit.begin() + (long)at, lit.begin() + (long)(at + c));
            at += c;
        }
        lit.clear();
    };
    while (i < n) {
        size_t same = i;
        while (same < n && cur[same] == prev[same] && same - i < kMaxRun) ++same;
        if (same - i >= 3 || (same == n && same > i)) {
            flushLit();
            putOp(out, 0, (unsigned)(same - i));
            i = same;
            continue;
        }
        size_t run = i + 1;
        while (run < n && cur[run] == cur[i] && run - i < kMaxRun) ++run;
        if (run - i >= 4) {
            flushLit();
            putOp(out, 2, (unsigned)(run - i));
            out.push_back(cur[i]);
            i = run;
            continue;
        }
        lit.push_back(cur[i]);
        ++i;
    }
    flushLit();
    out.push_back((unsigned char)(3 << 6));  // end
}

}  // namespace

std::vector<std::string> sequenceFrom(const std::string& anyFrame) {
    const fs::path p(anyFrame);
    const std::string stem = p.stem().string();
    size_t d = stem.size();
    while (d > 0 && std::isdigit((unsigned char)stem[d - 1])) --d;
    if (d == stem.size()) return {anyFrame};
    const std::string prefix = stem.substr(0, d);
    const size_t digits = stem.size() - d;
    std::vector<std::pair<std::string, std::string>> found;  // equally long numbers sort as text
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(p.parent_path().empty() ? fs::path(".") : p.parent_path(), ec)) {
        if (!e.is_regular_file(ec)) continue;
        if (e.path().extension() != p.extension()) continue;
        const std::string s = e.path().stem().string();
        if (s.size() != prefix.size() + digits || s.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string num = s.substr(prefix.size());
        if (!std::all_of(num.begin(), num.end(), [](char c) { return std::isdigit((unsigned char)c); }))
            continue;
        found.emplace_back(num, e.path().string());
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (auto& f : found) out.push_back(f.second);
    return out.empty() ? std::vector<std::string>{anyFrame} : out;
}

std::string bake(const std::vector<std::string>& frames, float fps, const std::string& outPath,
                 Info* info) {
    if (frames.empty()) return "no frames";
    if (frames.size() > 65535) return "too many frames (65535 at most)";
    if (!(fps >= 1.0f && fps <= 60.0f)) return "fps must be 1..60";

    // Load every frame, resized to the texture size.
    int sw = 0, sh = 0, tw = 0, th = 0;
    std::vector<std::vector<unsigned char>> rgba;
    rgba.reserve(frames.size());
    for (const std::string& f : frames) {
        int w = 0, h = 0, comp = 0;
        unsigned char* px = stbi_load(f.c_str(), &w, &h, &comp, 4);
        if (!px) return fs::path(f).filename().string() + ": not a readable PNG";
        if (rgba.empty()) {
            sw = w, sh = h;
            tw = pow2Fit(w), th = pow2Fit(h);
        } else if (w != sw || h != sh) {
            stbi_image_free(px);
            return fs::path(f).filename().string() + ": not the same size as the first frame";
        }
        if (w == tw && h == th)
            rgba.emplace_back(px, px + (size_t)w * h * 4);
        else
            rgba.push_back(pngquant::resizeRGBA(px, w, h, tw, th));
        stbi_image_free(px);
        for (size_t i = 3; i < rgba.back().size(); i += 4) rgba.back()[i] = 255;  // opaque
    }

    // One palette for the whole run: median cut over a sample of the frames
    // (up to 48 of them, evenly spread), so every frame indexes the same CLUT.
    std::vector<unsigned char> sample;
    const size_t stride = std::max<size_t>(1, rgba.size() / 48);
    int sampleRows = 0;
    for (size_t f = 0; f < rgba.size(); f += stride) {
        sample.insert(sample.end(), rgba[f].begin(), rgba[f].end());
        sampleRows += th;
    }
    std::vector<unsigned char> palette;
    pngquant::quantizePreviewRGBA(sample.data(), tw, sampleRows, 256, pngquant::Dither::None, &palette);
    sample.clear();
    sample.shrink_to_fit();
    const int colors = (int)palette.size() / 4;
    if (colors < 1) return "palette failed";
    palette.resize(256 * 4, 0);
    for (int c = colors; c < 256; ++c) palette[c * 4 + 3] = 255;

    // Nearest palette entry per 6-bit RGB cell (262144 cells), then each
    // pixel maps through it after a 4x4 ordered dither - stable frame to frame.
    std::vector<unsigned char> lut(1 << 18);
    for (int r = 0; r < 64; ++r)
        for (int g = 0; g < 64; ++g)
            for (int b = 0; b < 64; ++b) {
                const int R = r * 4 + 2, G = g * 4 + 2, B = b * 4 + 2;
                int best = 0, bestD = 1 << 30;
                for (int c = 0; c < colors; ++c) {
                    const int dr = R - palette[c * 4], dg = G - palette[c * 4 + 1], db = B - palette[c * 4 + 2];
                    const int d2 = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                    if (d2 < bestD) bestD = d2, best = c;
                }
                lut[(r << 12) | (g << 6) | b] = (unsigned char)best;
            }
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    auto index = [&](const std::vector<unsigned char>& px, std::vector<unsigned char>& out) {
        out.resize((size_t)tw * th);
        for (int y = 0; y < th; ++y)
            for (int x = 0; x < tw; ++x) {
                const size_t i = (size_t)y * tw + x;
                const int o = (bayer[y & 3][x & 3] - 8) / 2;  // -4..3: one 6-bit step
                auto q = [o](int v) {
                    v += o;
                    return (v < 0 ? 0 : v > 255 ? 255 : v) >> 2;
                };
                out[i] = lut[(q(px[i * 4]) << 12) | (q(px[i * 4 + 1]) << 6) | q(px[i * 4 + 2])];
            }
    };

    std::vector<unsigned char> file;
    file.insert(file.end(), {'T', 'F', 'L', 'B'});
    put16(file, 1);
    put16(file, (unsigned)tw);
    put16(file, (unsigned)th);
    put16(file, (unsigned)frames.size());
    put16(file, (unsigned)(fps * 100.0f + 0.5f));
    put16(file, 0);
    put32(file, 32);
    put32(file, 32 + 1024);
    put32(file, 32 + 1024 + 8 * (unsigned)frames.size());
    put32(file, 0);
    file.insert(file.end(), palette.begin(), palette.end());
    const size_t table = file.size();
    file.resize(file.size() + 8 * frames.size(), 0);

    std::vector<unsigned char> prev((size_t)tw * th, 0), cur;
    for (size_t f = 0; f < rgba.size(); ++f) {
        index(rgba[f], cur);
        const size_t at = file.size();
        encodeFrame(prev, cur, file);
        set32(file, table + 8 * f, (unsigned)at);
        set32(file, table + 8 * f + 4, (unsigned)(file.size() - at));
        prev.swap(cur);
        std::vector<unsigned char>().swap(rgba[f]);  // done with this frame
    }

    std::error_code ec;
    fs::create_directories(fs::path(outPath).parent_path(), ec);
    if (!safefile::write(outPath, file.data(), file.size()))
        return "could not write " + outPath;
    if (info) {
        info->width = tw;
        info->height = th;
        info->frames = (int)frames.size();
        info->fps = fps;
        info->srcWidth = sw;
        info->srcHeight = sh;
    }
    return {};
}

static bool readFile(const std::string& path, std::vector<unsigned char>& d) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return d.size() >= 32 + 1024 && std::memcmp(d.data(), "TFLB", 4) == 0 && rd16(d.data() + 4) == 1;
}

bool readInfo(const std::string& path, Info& out) {
    std::vector<unsigned char> d;
    if (!readFile(path, d)) return false;
    out.width = (int)rd16(d.data() + 6);
    out.height = (int)rd16(d.data() + 8);
    out.frames = (int)rd16(d.data() + 10);
    out.fps = rd16(d.data() + 12) / 100.0f;
    return out.width > 0 && out.height > 0 && out.frames > 0;
}

bool decodeRGBA(const std::string& path, int frame, std::vector<unsigned char>& rgba, Info& info) {
    std::vector<unsigned char> d;
    if (!readFile(path, d)) return false;
    info.width = (int)rd16(d.data() + 6);
    info.height = (int)rd16(d.data() + 8);
    info.frames = (int)rd16(d.data() + 10);
    info.fps = rd16(d.data() + 12) / 100.0f;
    const unsigned pal = rd32(d.data() + 16), table = rd32(d.data() + 20);
    if (info.frames < 1 || info.width < 1 || info.width > 512 || info.height < 1 || info.height > 512 ||
        pal + 1024ull > d.size() || table + 8ull * info.frames > d.size()) return false;
    if (frame < 0 || frame >= info.frames) frame = info.frames - 1;
    std::vector<unsigned char> cur((size_t)info.width * info.height, 0);
    for (int f = 0; f <= frame; ++f) {
        const unsigned at = rd32(d.data() + table + 8 * f), len = rd32(d.data() + table + 8 * f + 4);
        if ((size_t)at + len > d.size()) return false;
        const unsigned char* p = d.data() + at;
        const unsigned char* end = p + len;
        size_t o = 0;
        while (p < end) {
            const int op = *p >> 6;
            unsigned count = *p++ & 63u;
            if (op == 3) break;
            if (count == 63 && p + 2 <= end) count += rd16(p), p += 2;
            ++count;
            count = (unsigned)std::min<size_t>(count, cur.size() - o);
            if (op == 0) {
                o += count;
            } else if (op == 1) {
                count = (unsigned)std::min<size_t>(count, (size_t)(end - p));
                std::memcpy(cur.data() + o, p, count);
                o += count, p += count;
            } else {
                if (p >= end) break;
                std::memset(cur.data() + o, *p++, count);
                o += count;
            }
        }
    }
    rgba.resize(cur.size() * 4);
    for (size_t i = 0; i < cur.size(); ++i)
        std::memcpy(&rgba[i * 4], &d[pal + cur[i] * 4], 4);
    return true;
}

}  // namespace flipbook
