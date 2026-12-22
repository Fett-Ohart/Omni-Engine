#include "intro.hpp"

#include "audiopreview.hpp"
#include "eagle_lake_gen.hpp"      // uifonts::kEagleLake - resources/boot-logo/source/fonts (SIL OFL 1.1)
#include "opening_sound_gen.hpp"   // openingsound::kWav - resources/boot-logo/omni-opening.wav

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace intro {
namespace {

// --- the clock --------------------------------------------------------------
// Seconds from the start. The paw's own times are those of
// resources/boot-logo/source/runepaw_logo.py ("patter"), the studio logo this
// is built on.
constexpr float kStamp = 1.30f;    // the big paw starts to fall
constexpr float kHit = 1.46f;      // ...and lands
constexpr float kRunes = 1.60f;    // first toe lights, one every 0.15 s
constexpr float kRing = 2.20f;     // the rune ring wakes
constexpr float kStudio = 2.40f;   // "Rune Paw", then GAMES
constexpr float kMorph = 3.55f;    // paw and ring travel into the O
constexpr float kLock = 4.15f;     // the ring locks, letters fly out of it
constexpr float kLine = 4.75f;     // "A Rune Paw Games Engine"
constexpr float kCredit = 5.10f;   // the engines Omni is built on
constexpr float kFade = 6.45f;     // out
constexpr float kFadeLen = kSeconds - kFade;

ImFont* gLetters = nullptr;
bool gActive = false;
float gTime = 0.0f;
bool gFirst = false;

// --- sound ------------------------------------------------------------------
struct Sound {
    std::vector<float> pcm;  // mono
    int rate = 44100;
    std::atomic<size_t> pos{0};
    std::atomic<bool> quit{false};
    float gain = 1.0f;  // audio thread only
};
std::shared_ptr<Sound> gSound;

// The embedded file is ours: 16-bit mono PCM. Walk its chunks for "data".
bool readWav(const unsigned char* p, size_t n, Sound& s) {
    auto u32 = [&](size_t at) { return (uint32_t)p[at] | p[at + 1] << 8 | p[at + 2] << 16 | (uint32_t)p[at + 3] << 24; };
    if (n < 44 || std::memcmp(p, "RIFF", 4) != 0) return false;
    for (size_t at = 12; at + 8 <= n;) {
        const size_t len = u32(at + 4);
        if (len > n - at - 8) return false;
        if (std::memcmp(p + at, "fmt ", 4) == 0 && len >= 16) s.rate = (int)u32(at + 12);
        if (std::memcmp(p + at, "data", 4) == 0) {
            s.pcm.resize(len / 2);
            for (size_t i = 0; i < s.pcm.size(); ++i)
                s.pcm[i] = (float)(int16_t)(p[at + 8 + i * 2] | p[at + 9 + i * 2] << 8) / 32768.0f;
            return !s.pcm.empty();
        }
        at += 8 + len + (len & 1);
    }
    return false;
}

void quiet() {
    if (gSound) gSound->quit = true;
    gSound.reset();
}

void playSound() {
    quiet();
    auto s = std::make_shared<Sound>();
    if (!readWav(openingsound::kWav, openingsound::kWavSize, *s)) return;
    gSound = s;
    // Detached on purpose: opening and closing a sound device can block for as
    // long as the desktop's sound server likes. The thread owns all it touches.
    std::thread([s] {
        audiopreview::Device dev;
        const float fall = 1.0f / (0.25f * (float)s->rate);
        const bool ok = dev.start(s->rate, [p = s.get(), fall](float* out, int frames) {
            size_t at = p->pos.load();
            for (int i = 0; i < frames; ++i) {
                if (p->quit) p->gain = std::max(0.0f, p->gain - fall);
                const float v = at < p->pcm.size() ? p->pcm[at++] * p->gain : 0.0f;
                out[i * 2] = out[i * 2 + 1] = v;
            }
            p->pos = at;
        });
        if (!ok) return;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        while (s->pos < s->pcm.size() && !s->quit && std::chrono::steady_clock::now() < until)
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        std::this_thread::sleep_for(std::chrono::milliseconds(400));  // the fall, and what is still buffered
        dev.stop();
    }).detach();
}

// --- drawing ----------------------------------------------------------------
struct Rgb {
    float r, g, b;
};
constexpr Rgb rgb(int r, int g, int b) { return {r / 255.0f, g / 255.0f, b / 255.0f}; }
constexpr Rgb kGround = rgb(20, 14, 24), kLime = rgb(200, 216, 142), kLimeDim = rgb(120, 128, 77),
              kTeal = rgb(64, 224, 168), kTealDim = rgb(40, 92, 84), kPink = rgb(224, 64, 122),
              kWhite = rgb(244, 238, 246), kGrey = rgb(168, 154, 180);
// The Omni ring's three dots, as in resources/icon.png.
constexpr Rgb kBlue = rgb(88, 140, 255), kGreen = rgb(96, 240, 112), kOrange = rgb(255, 172, 64);

float clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }
float ease(float t) { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }
float overshoot(float t, float c = 1.6f) {
    t = clamp01(t) - 1.0f;
    return 1.0f + (c + 1.0f) * t * t * t + c * t * t;
}
float lerp(float a, float b, float t) { return a + (b - a) * t; }
Rgb mix(Rgb a, Rgb b, float t) { return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)}; }

struct Pen {
    ImDrawList* dl;
    float show;  // 1 = drawn, 0 = gone into the ground

    // Shapes overlap, so they fade by MIXING into the ground, never by alpha.
    ImU32 col(Rgb c, float k = 1.0f) const {
        const Rgb m = mix(kGround, c, clamp01(k) * show);
        return ImGui::ColorConvertFloat4ToU32(ImVec4(m.r, m.g, m.b, 1.0f));
    }
    // A soft light behind something: alpha, drawn first.
    void glow(ImVec2 c, float radius, Rgb tint, float k) const {
        constexpr int kSteps = 24;
        for (int i = 0; i < kSteps; ++i) {
            const float f = 1.0f - (float)i / kSteps;
            dl->AddCircleFilled(c, radius * f,
                                ImGui::ColorConvertFloat4ToU32(ImVec4(tint.r, tint.g, tint.b, k * show * 0.012f)), 96);
        }
    }
};

// The four runes, one per toe: strokes in a -1..1 box.
struct Stroke {
    float x0, y0, x1, y1;
};
constexpr Stroke kRuneStrokes[4][3] = {
    {{0, -.55f, 0, .55f}, {0, -.55f, .35f, -.2f}, {0, -.2f, .35f, .15f}},
    {{0, -.55f, 0, .55f}, {0, -.2f, .38f, -.5f}, {0, .1f, -.38f, .4f}},
    {{-.35f, -.5f, .35f, .5f}, {.35f, -.5f, -.35f, .5f}, {0, -.55f, 0, .55f}},
    {{-.3f, -.5f, -.3f, .5f}, {-.3f, -.5f, .35f, -.1f}, {.35f, -.1f, -.3f, .25f}}};

void rune(const Pen& pen, int i, ImVec2 c, float sx, float sy, ImU32 col, float width) {
    for (const Stroke& s : kRuneStrokes[i])
        pen.dl->AddLine(ImVec2(c.x + s.x0 * sx, c.y + s.y0 * sy), ImVec2(c.x + s.x1 * sx, c.y + s.y1 * sy), col, width);
}

// The little prints that patter in before the big one.
void smallPrint(const Pen& pen, ImVec2 at, float u, float tilt, float k) {
    const float c = std::cos(tilt), s = std::sin(tilt), z = u * 0.28f;
    const ImU32 col = pen.col(kLimeDim, k);
    auto blob = [&](float x, float y, float rx, float ry) {
        pen.dl->AddEllipseFilled(ImVec2(at.x + (x * c - y * s) * z, at.y + (x * s + y * c) * z), ImVec2(rx * z, ry * z),
                                 col, tilt, 24);
    };
    blob(0, 12, 24, 19);
    blob(-26, -14, 9, 11);
    blob(-10, -28, 9, 11);
    blob(10, -28, 9, 11);
    blob(26, -14, 9, 11);
}

// The big paw, `u` px per paw unit (it is about 80 units across).
void bigPaw(const Pen& pen, ImVec2 c, float u, float sx, float sy, float in, float t) {
    auto blob = [&](float x, float y, float rx, float ry, ImU32 col) {
        pen.dl->AddEllipseFilled(ImVec2(c.x + x * u * sx, c.y + y * u * sy), ImVec2(rx * u * sx, ry * u * sy), col, 0.0f, 64);
    };
    struct Toe {
        float x, y, rx, ry;
    };
    static constexpr Toe kToes[4] = {{-30, -16, 10, 13}, {-11, -30, 10, 13.5f}, {11, -30, 10, 13.5f}, {30, -16, 10, 13}};
    const ImU32 fur = pen.col(kLime, in);
    blob(0, 14, 30, 25, fur);
    blob(-20, 8, 16, 16, fur);
    blob(20, 8, 16, 16, fur);
    for (const Toe& e : kToes) blob(e.x, e.y, e.rx + 4, e.ry + 4, fur);
    const ImU32 palm = pen.col(mix(kTealDim, kTeal, ease((t - kRing) / 0.15f)), in);
    blob(0, 16, 22, 17, palm);
    blob(-13, 11, 11, 11, palm);
    blob(13, 11, 11, 11, palm);
    for (int i = 0; i < 4; ++i) {
        const Toe& e = kToes[i];
        const float lit = ease((t - (kRunes + i * 0.15f)) / 0.08f);
        blob(e.x, e.y, e.rx, e.ry, pen.col(mix(kTealDim, kTeal, lit), in));
        if (lit > 0.0f)
            rune(pen, i, ImVec2(c.x + e.x * u * sx, c.y + e.y * u * sy), e.rx * 1.2f * u, e.ry * 1.1f * u, pen.col(kGround),
                 std::max(1.0f, 2.2f * u));
    }
}

float width(ImFont* f, float size, const char* s, const char* end = nullptr) {
    return f->CalcTextSizeA(size, FLT_MAX, 0.0f, s, end).x;
}

void centred(const Pen& pen, ImFont* f, float size, float cx, float y, Rgb c, float k, const char* s) {
    if (k > 0.0f) pen.dl->AddText(f, size, ImVec2(cx - width(f, size, s) * 0.5f, y), pen.col(c, k), s);
}

void paint(ImDrawList* dl, ImVec2 o, ImVec2 size, float t, ImFont* word, float show, float ground) {
    dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y),
                      ImGui::ColorConvertFloat4ToU32(ImVec4(kGround.r, kGround.g, kGround.b, ground)));
    if (show <= 0.0f) return;
    const Pen pen{dl, show};
    ImFont* letters = gLetters ? gLetters : word;
    const float S = std::min(size.y, size.x * 9.0f / 16.0f);
    const float midX = o.x + size.x * 0.5f, midY = o.y + size.y * 0.5f;

    // Where the paw is while it is the studio's logo...
    const ImVec2 home(midX, midY - S * 0.14f);
    const float homeU = S * 0.0037f;
    // ...and where it ends up: inside the O of OMNI.
    const float ts = S * 0.27f;
    const float cap = ts * 0.70f, oR = cap * 0.5f, gapO = ts * 0.10f;
    const float restW = width(word, ts, "MNI");
    const float left = midX - (oR * 2.0f + gapO + restW) * 0.5f;
    const ImVec2 oC(left + oR, midY - S * 0.07f);

    const float m = ease((t - kMorph) / (kLock - kMorph));
    ImVec2 c(lerp(home.x, oC.x, m), lerp(home.y, oC.y, m) - std::sin(m * 3.14159f) * S * 0.03f);
    float u = lerp(homeU, oR * 0.0142f, m);

    // The landing: a shake, a squash.
    if (t > kHit && t < kHit + 0.3f) {
        const float a = S * 0.008f * std::exp(-(t - kHit) / 0.07f);
        c.x += a * std::sin((t - kHit) * 95.0f);
        c.y += a * 0.6f * std::cos((t - kHit) * 120.0f);
    }

    static constexpr float kSteps[6][3] = {{-150, 95, -.35f}, {-118, 80, -.3f}, {-92, 92, -.25f},
                                           {-62, 76, -.2f},   {-38, 88, -.12f}, {-12, 72, -.05f}};
    for (int i = 0; i < 6; ++i) {
        const float a = t - (0.10f + i * 0.12f);
        if (a < 0.0f) continue;
        const float k = std::min(1.0f, a / 0.05f) * clamp01(1.0f - (a - 0.35f) / 0.55f) * clamp01(1.0f - (t - 1.35f) / 0.15f);
        if (k > 0.0f)
            smallPrint(pen, ImVec2(home.x + kSteps[i][0] * homeU, home.y + kSteps[i][1] * homeU), homeU, kSteps[i][2], k);
    }

    // The rune ring; on the way to the O its runes go out and it turns white
    // and thick.
    const float rk = ease((t - kRing) / 0.35f);
    if (rk > 0.0f) {
        pen.glow(c, 95.0f * u * rk, kTeal, 1.0f - m * 0.5f);
        const float thick = lerp(2.2f * homeU, oR * 0.24f, m);
        const float R = lerp(56.0f * homeU * (0.6f + 0.4f * rk), oR - thick * 0.5f, m);
        const Rgb tint = mix(kTeal, kWhite, m);
        const float old = rk * (1.0f - ease((t - kMorph) / 0.25f));
        dl->AddCircle(c, R, pen.col(tint, rk * lerp(0.9f, 1.0f, m)), 128, thick);
        if (old > 0.0f) {
            dl->AddCircle(c, R * 1.12f, pen.col(kTeal, old * 0.45f), 128, 1.2f * u);
            const ImU32 col = pen.col(kTeal, old * 0.9f);
            for (int i = 0; i < 16; ++i) {
                const float a = (t - kRing) * 0.6f + i * 3.14159265f / 8.0f, len = (i % 4 == 0 ? 5.0f : 2.5f) * u;
                const ImVec2 d(std::cos(a), std::sin(a));
                dl->AddLine(ImVec2(c.x + d.x * R, c.y + d.y * R), ImVec2(c.x + d.x * (R + len), c.y + d.y * (R + len)), col,
                            1.6f * u);
                if (i % 4 == 2)
                    rune(pen, i / 4, ImVec2(c.x + d.x * R * 1.06f, c.y + d.y * R * 1.06f), 3.0f * u, 3.0f * u, col,
                         std::max(1.0f, 1.2f * u));
            }
        }
    }

    if (t > kStamp) {
        float z = 1.0f, sx = 1.0f, sy = 1.0f;
        if (t < kHit) {
            z = 1.0f + 2.2f * std::pow(1.0f - ease((t - kStamp) / (kHit - kStamp)), 1.6f);
        } else {
            const float b = t - kHit;
            z = 1.0f - 0.06f * std::exp(-b / 0.09f) * std::cos(b * 28.0f);
            const float q = 0.10f * std::exp(-b / 0.12f) * std::cos(b * 30.0f);
            sx = 1.0f + q;
            sy = 1.0f - q;
        }
        bigPaw(pen, c, u * z, sx, sy, clamp01((t - kStamp) / 0.12f), t);
    }

    // The studio's name under its paw.
    const float gone = 1.0f - ease((t - kMorph) / 0.25f);
    if (t > kStudio && gone > 0.0f) {
        const float fs = S * 0.13f, y = midY + S * 0.10f;
        const char* name = "Rune Paw";
        float x = midX - width(letters, fs, name) * 0.5f;
        for (int i = 0; name[i]; ++i) {
            const float a = (t - kStudio - i * 0.04f) / 0.3f;
            if (a > 0.0f && name[i] != ' ')
                dl->AddText(letters, fs, ImVec2(x, y + (1.0f - overshoot(a)) * S * 0.05f),
                            pen.col(i < 4 ? kPink : kWhite, ease(a * 2.2f) * gone), name + i, name + i + 1);
            x += width(letters, fs, name + i, name + i + 1);
        }
        centred(pen, letters, S * 0.052f, midX, y + fs * 1.20f, kLime, ease((t - kStudio - 0.35f) / 0.3f) * gone,
                "G  A  M  E  S");
    }

    // Three dots spiral in and lock onto the ring - it is the Omni ring now.
    if (t > kMorph - 0.1f) {
        const float k = clamp01((t - kMorph + 0.1f) / (kLock - kMorph + 0.1f));
        const float ringR = oR * 0.88f;
        const struct {
            float angle;
            Rgb c;
        } dots[3] = {{3.25f, kGreen}, {-0.94f, kOrange}, {1.17f, kBlue}};
        for (const auto& d : dots) {
            const float a = d.angle - (1.0f - k) * (1.0f - k) * 5.0f;
            const float r = ringR * (1.0f + 6.0f * (1.0f - k) * (1.0f - k));
            const float pulse = 1.0f + 0.25f * std::exp(-std::max(0.0f, t - kLock) / 0.12f) * (t > kLock ? 1.0f : 0.0f);
            const ImVec2 p(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
            const float in = ease(k * 3.0f), dotR = oR * 0.21f * pulse;
            if (k > 0.75f) dl->AddCircleFilled(p, dotR * 1.28f, pen.col(kGround), 48);
            dl->AddCircleFilled(p, dotR, pen.col(d.c, in), 48);
        }
    }

    // M, N, I out of the ring.
    if (t > kLock) {
        const char* rest = "MNI";
        // The line box puts the capitals' middle here (Ascent is the baseline).
        ImFontBaked* baked = word->GetFontBaked(ts);
        const float y = oC.y + cap * 0.5f - (baked ? baked->Ascent * (ts / baked->Size) : ts * 0.9f);
        float x = left + oR * 2.0f + gapO;
        for (int i = 0; rest[i]; ++i) {
            const float a = (t - kLock - i * 0.07f) / 0.38f;
            const float w = width(word, ts, rest + i, rest + i + 1);
            if (a > 0.0f) {
                dl->PushClipRect(ImVec2(oC.x + oR + gapO * 0.4f, o.y), ImVec2(o.x + size.x, o.y + size.y), true);
                dl->AddText(word, ts, ImVec2(lerp(oC.x - w * 0.5f, x, overshoot(a, 1.2f)), y), pen.col(kWhite, ease(a * 2.5f)),
                            rest + i, rest + i + 1);
                dl->PopClipRect();
            }
            x += w;
        }
    }
    {
        const float a = ease((t - kLine) / 0.35f);
        centred(pen, letters, S * 0.066f, midX, midY + S * 0.10f + (1.0f - a) * S * 0.02f, kLime, a, "A Rune Paw Games Engine");
    }
    centred(pen, ImGui::GetFont(), std::max(13.0f, S * 0.030f), midX, o.y + size.y - S * 0.12f, kGrey,
            ease((t - kCredit) / 0.35f), "Based on TyraX by doctorspider42 and Tyra by h4570");
}

}  // namespace

void loadFont(ImFontAtlas* atlas) {
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    gLetters = atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(uifonts::kEagleLake), (int)uifonts::kEagleLakeSize,
                                           15.0f, &cfg);
}

void start(bool sound) {
    gActive = gFirst = true;
    gTime = 0.0f;
    if (sound) playSound();
    else quiet();
}

bool active() { return gActive; }
bool leaving() { return gActive && gTime >= kFade; }

void skip() {
    if (!gActive || gTime >= kFade) return;
    gTime = kFade;
    quiet();
}

void takeInput() {
    if (!gActive || gTime >= kFade) return;
    ImGuiIO& io = ImGui::GetIO();
    bool pressed = false;
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END && !pressed; ++k)
        // The wheel and the mouse's own movement are "keys" too; only presses count.
        pressed = k != ImGuiKey_MouseWheelX && k != ImGuiKey_MouseWheelY && ImGui::IsKeyPressed((ImGuiKey)k, false);
    // The first frames can still carry the click or the Enter that launched us.
    if (pressed && gTime > 0.15f) skip();
    io.ClearInputKeys();
    io.ClearInputMouse();
    io.InputQueueCharacters.resize(0);
    for (bool& b : io.MouseClicked) b = false;
    for (bool& b : io.MouseReleased) b = false;
}

void draw(float dt, ImFont* word, bool reveal) {
    if (!gActive) return;
    // A slow frame (the first one, a project being read) holds the picture for
    // a moment instead of jumping over part of it.
    if (!gFirst) gTime += std::min(dt, 0.1f);
    gFirst = false;
    if (gTime >= kSeconds) {
        gActive = false;
        gSound.reset();  // the tail rings out by itself
        return;
    }
    const float out = clamp01((gTime - kFade) / kFadeLen);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    paint(ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp)), vp->Pos, vp->Size, gTime,
          word ? word : ImGui::GetFont(), 1.0f - ease(out * 2.0f), reveal ? 1.0f - ease(out * 2.0f - 1.0f) : 1.0f);
}

}  // namespace intro
