#include "boot_animation.hpp"

#include <GLFW/glfw3.h>
#include <audsrv.h>
#include <malloc.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "pc_internal.hpp"

// Linked in with .incbin, like the editor's src/boot_logo.cpp.
#ifdef _WIN32
#define LOGO_SECTION ".section .rdata,\"dr\"\n"
#elif defined(__APPLE__)
#define LOGO_SECTION ".section __TEXT,__const\n"
#else
#define LOGO_SECTION ".section .rodata\n"
#endif
#define LOGO_STR2(x) #x
#define LOGO_STR(x) LOGO_STR2(x)
#define LOGO_NAME(n) LOGO_STR(__USER_LABEL_PREFIX__) #n
#define LOGO_FILE(n, path)                                              \
  ".balign 16\n.global " LOGO_NAME(n) "_begin\n" LOGO_NAME(n) "_begin:\n" \
  ".incbin \"" path "\"\n.global " LOGO_NAME(n) "_end\n" LOGO_NAME(n) "_end:\n.byte 0\n"
__asm__(LOGO_SECTION LOGO_FILE(tyra_pc_logo_anim, BOOT_LOGO_ANIM_PATH)
            LOGO_FILE(tyra_pc_logo_sound, BOOT_LOGO_SOUND_PATH) ".text\n");
extern "C" const uint8_t tyra_pc_logo_anim_begin[], tyra_pc_logo_anim_end[];
extern "C" const uint8_t tyra_pc_logo_sound_begin[], tyra_pc_logo_sound_end[];

namespace BootAnimation {
namespace {

// The splash card's own numbers (src/boot_logo.hpp).
constexpr double kSeconds = 4.1, kFadeOut = 0.5;
constexpr float kShownAspect = 512.0F / 288.0F;

unsigned rd16(const uint8_t* d) { return d[0] | d[1] << 8; }
unsigned rd32(const uint8_t* d) { return rd16(d) | rd16(d + 2) << 16; }

// A .tflip (src/flipbook.hpp): frames of runs against the frame before.
struct Flipbook {
  const uint8_t* d = tyra_pc_logo_anim_begin;
  const uint8_t* end = tyra_pc_logo_anim_end;
  int w = rd16(d + 6), h = rd16(d + 8), frames = rd16(d + 10);
  double fps = rd16(d + 12) / 100.0;
  std::vector<uint8_t> now = std::vector<uint8_t>(static_cast<size_t>(w) * h);
  int at = -1;

  void next() {
    const uint8_t* entry = d + rd32(d + 20) + 8 * ++at;
    const uint8_t* p = d + rd32(entry);
    const uint8_t* stop = std::min(end, p + rd32(entry + 4));
    size_t o = 0;
    while (p < stop) {
      const int op = *p >> 6;
      size_t n = *p++ & 63;
      if (op == 3) break;
      if (n == 63 && p + 2 <= stop) n += rd16(p), p += 2;
      n = std::min(n + 1, now.size() - o);
      if (op == 1) {
        n = std::min(n, static_cast<size_t>(stop - p));
        std::memcpy(&now[o], p, n);
        p += n;
      } else if (op == 2 && p < stop) {
        std::memset(&now[o], *p++, n);
      }
      o += n;
    }
  }

  Tyra::Texture* picture() const {
    Tyra::TextureBuilderData b;
    b.name = "omni-logo";
    b.width = w, b.height = h;
    b.bpp = Tyra::bpp32;
    b.gsComponents = TEXTURE_COMPONENTS_RGBA;
    b.clut = nullptr;
    b.data = static_cast<unsigned char*>(memalign(128, now.size() * 4));
    const uint8_t* palette = d + rd32(d + 16);
    for (size_t i = 0; i < now.size(); ++i) {
      std::memcpy(b.data + i * 4, palette + now[i] * 4, 3);
      b.data[i * 4 + 3] = 128;
    }
    return new Tyra::Texture(&b);
  }
};

bool anyButton() {
  GLFWwindow* win = Tyra::Platform::Pc::window();
  for (int k = GLFW_KEY_SPACE; k <= GLFW_KEY_LAST; ++k)
    if (glfwGetKey(win, k) == GLFW_PRESS) return true;
  for (int b = 0; b <= GLFW_MOUSE_BUTTON_LAST; ++b)
    if (glfwGetMouseButton(win, b) == GLFW_PRESS) return true;
  GLFWgamepadstate pad;
  for (int j = 0; j <= GLFW_JOYSTICK_LAST; ++j)
    if (glfwGetGamepadState(j, &pad))
      for (unsigned char b : pad.buttons)
        if (b) return true;
  return false;
}

}  // namespace

void play(Tyra::Engine* engine) {
  if (std::getenv("TYRA_PC_NO_LOGO")) return;
  Tyra::Platform::Pc::doing("playing the start animation");
  Flipbook book;

  // 16 bit mono; its samples follow a 44 byte header.
  const uint8_t* sound = tyra_pc_logo_sound_begin + 44;
  audsrv_fmt_t format{};
  format.freq = static_cast<int>(rd32(tyra_pc_logo_sound_begin + 24));
  format.bits = rd16(tyra_pc_logo_sound_begin + 34);
  format.channels = rd16(tyra_pc_logo_sound_begin + 22);
  audsrv_set_format(&format);
  audsrv_set_volume(100);

  auto& repo = engine->renderer.getTextureRepository();
  Tyra::Sprite sprite;
  sprite.mode = Tyra::SpriteMode::MODE_STRETCH;
  Tyra::Texture* shown[3] = {};  // the older ones may still be drawing
  bool letGo = false;  // the key that started the program is not a skip
  double end = kSeconds;
  const double start = glfwGetTime();
  for (;;) {
    const double t = glfwGetTime() - start;
    if (t >= end) break;
    if (!anyButton()) letGo = true;
    else if (letGo) end = std::min(end, t + kFadeOut);

    const auto left = static_cast<int>(tyra_pc_logo_sound_end - sound);
    if (left > 0) sound += audsrv_play_audio(reinterpret_cast<const char*>(sound), left & ~1);

    const int want = std::min(book.frames - 1, static_cast<int>(t * book.fps));
    if (book.at < want) {
      while (book.at < want) book.next();
      if (shown[0]) shown[0]->removeLinkById(sprite.id);
      if (shown[2]) repo.free(shown[2]);
      shown[2] = shown[1];
      shown[1] = shown[0];
      shown[0] = repo.add(book.picture());
      shown[0]->addLink(sprite.id);
    }

    // Sprites cover the whole window whatever its shape, so the logo's own
    // shape has to be kept here.
    int ww = 16, wh = 9;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &ww, &wh);
    const float shape = static_cast<float>(ww) / static_cast<float>(std::max(1, wh));
    const auto& set = engine->renderer.core.getSettings();
    const float sw = set.getWidth(), sh = Tyra::RendererCore2D::SPRITE_SPACE_HEIGHT;
    const float fx = std::min(1.0F, kShownAspect / shape), fy = std::min(1.0F, shape / kShownAspect);
    sprite.size = Tyra::Vec2(sw * fx, sh * fy);
    sprite.position = Tyra::Vec2(sw * (1 - fx) / 2, sh * (1 - fy) / 2);
    const float light = 128.0F * static_cast<float>(std::clamp((end - t) / kFadeOut, 0.0, 1.0));
    sprite.color = Tyra::Color(light, light, light, 128.0F);
    const float b = light / 128.0F;
    engine->renderer.setClearScreenColor(Tyra::Color(11.0F * b, 11.0F * b, 18.0F * b));
    engine->renderer.beginFrame();
    engine->renderer.renderer2D.render(&sprite);
    engine->renderer.endFrame();
  }
  audsrv_stop_audio();
  if (shown[0]) shown[0]->removeLinkById(sprite.id);
  for (auto* t : shown)
    if (t) repo.free(t);
}

}  // namespace BootAnimation
