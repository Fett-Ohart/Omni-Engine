/*
# TyraX PC target - window, frame and static-pipeline drawing on OpenGL 3.3
# (docs/pc-target.md).
# Licensed under Apache License 2.0
#
# What runs here is the PC's version of the work the PS2 hands to its chips:
# the GS clear/flip (beginFrame/endFrame) and the VU1 static-pipeline
# programs (drawStaticBag). The lighting below is the VU1 macro
# CalculateTyraDirectionalLights (src/renderer/3d/pipeline/shared/
# tyra_macros.i) written as GLSL, so a lit mesh comes out in the same colours.
*/

#include "platform/billboard_expand.hpp"
#include "platform/pc.hpp"
#include "platform/cycles.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <screenshot.h>
#include "pc_gl.hpp"
#include "pc_internal.hpp"
#include "pc_postfx.hpp"
#include "renderer/core/renderer_core.hpp"
#include "renderer/core/paths/path1/vif1_queue.hpp"
#include "renderer/core/2d/sprite/sprite.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_info_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_color_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_lighting_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_texture_bag.hpp"
#include "renderer/core/texture/models/texture.hpp"
#include "renderer/core/texture/texture_data.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace TyraPcGl;

extern int tyraPcHardwareShadow;  // pc_hw_shadow.cpp

namespace TyraPcGl {
#define TYRA_PC_GL_DEFINE(ret, name, args) ret(*gl##name) args = nullptr;
TYRA_PC_GL_FUNCS(TYRA_PC_GL_DEFINE)
#undef TYRA_PC_GL_DEFINE

bool load(void* (*getProc)(const char*)) {
  bool ok = true;
#define TYRA_PC_GL_LOAD(ret, name, args)                                   \
  gl##name = reinterpret_cast<ret(*) args>(getProc("gl" #name));           \
  if (!gl##name) {                                                         \
    std::fprintf(stderr, "TyraX PC: missing GL entry point gl%s\n", #name); \
    ok = false;                                                            \
  }
  TYRA_PC_GL_FUNCS(TYRA_PC_GL_LOAD)
#undef TYRA_PC_GL_LOAD
  return ok;
}
}  // namespace TyraPcGl

namespace Tyra {
namespace Platform {

u32 cycles() {
  using namespace std::chrono;
  static const auto start = steady_clock::now();
  const auto ns =
      duration_cast<nanoseconds>(steady_clock::now() - start).count();
  // The EE's COP0 Count runs at 294.912 MHz: 0.294912 ticks a nanosecond.
  return static_cast<u32>(static_cast<unsigned long long>(ns) * 294912ULL /
                          1000000ULL);
}

namespace Pc {
namespace {

GLFWwindow* gWindow = nullptr;
GLuint program = 0, vao = 0, vbo[4] = {0, 0, 0, 0};
GLuint resolveProgram = 0;  // alphaMask's count resolve
int rasterW = 640, rasterH = 448;  // the PS2 frame buffer (ps2_screenshot)
// A copy of the last finished frame, for ps2_screenshot (the back buffer is
// gone after the swap). A GPU-side copy, a frame.
GLuint shownTex = 0;
// Render targets (beginTarget): one FBO per PS2 VRAM address, and which
// address each target texture samples now. targetSize != 0 while a target
// is bound.
struct RenderTarget {
  GLuint fbo = 0, color = 0, depthStencil = 0;
  int size = 0;
};
std::unordered_map<unsigned int, RenderTarget> renderTargets;
std::unordered_map<const Texture*, unsigned int> shownTargets;
int targetSize = 0;
int splitHalf = -1;  // splitView: 0 top, 1 bottom, -1 the whole frame
int shownTexW = 0, shownTexH = 0;
GLint uModel = -1, uViewProj = -1, uScale = -1, uLit = -1, uTextured = -1,
      uLightDirs = -1, uLightCols = -1, uSingleColor = -1, uUseSingle = -1,
      uTex = -1, uEnv = -1, uEnvRight = -1, uEnvUp = -1, uLightCount = -1,
      uSpot = -1, uFog = -1, uFogColor = -1, uAlphaTest = -1;
int frameNo = 0;
int screenshotFrame = -1;
std::string screenshotPath;
std::chrono::steady_clock::time_point nextFrame;
std::unordered_map<const Texture*, GLuint> textures;

const char* kVertex = R"(#version 330 core
layout(location = 0) in vec4 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec4 aUV;
layout(location = 3) in vec4 aNormal;
uniform mat4 uModel;
uniform mat4 uViewProj;
uniform vec4 uScale;
uniform int uLit;
uniform int uUseSingle;
uniform vec4 uSingleColor;
uniform vec4 uLightDirs[3];
uniform vec4 uLightCols[4];
uniform int uEnv;
uniform vec4 uEnvRight;
uniform vec4 uEnvUp;
// Dynamic lights (CalculateTyraSpotLight, world space): per light
// [0] position + invSoft, [1] direction + cosCut2, [2] colour + invRange2.
uniform int uLightCount;
uniform vec4 uSpot[15];
uniform vec2 uFog;  // scale, offset; offset < 0 = no fog for this bag
out vec4 vColor;
out vec3 vUV;  // S, T, Q: the GS divides S/Q and T/Q per pixel
out float vFog;
void main() {
  vec4 c = uViewProj * (uModel * vec4(aPos.xyz, 1.0));
  // Tyra's projection is in raster units with y down and depth falling
  // away from the eye; GL wants -1..1, y up, depth rising.
  gl_Position = vec4(c.x * uScale.x, c.y * uScale.y, -c.z, c.w);
  vec4 color = uUseSingle == 1 ? uSingleColor : aColor;
  if (uLit == 1) {
    // CalculateTyraDirectionalLights: n_w = M * n, i = D^T n clamped to
    // [ambient.w, 1], c = ambient + sum(colour_j * i_j), clamped to 0..255.
    vec3 n = mat3(uModel) * aNormal.xyz;
    vec3 i = uLightDirs[0].xyz * n.x + uLightDirs[1].xyz * n.y +
             uLightDirs[2].xyz * n.z;
    i = clamp(i, vec3(uLightCols[3].w), vec3(1.0));
    vec3 lit = uLightCols[3].rgb + uLightCols[0].rgb * i.x +
               uLightCols[1].rgb * i.y + uLightCols[2].rgb * i.z;
    color = vec4(clamp(lit, 0.0, 255.0), 128.0);
  } else if (uEnv == 0) {
    // The colour programs' one light slot plus the extra additive passes:
    // cone and distance falloff, no N.L, added to the vertex colour.
    vec3 w = (uModel * vec4(aPos.xyz, 1.0)).xyz;
    for (int k = 0; k < uLightCount; k++) {
      vec3 d = w - uSpot[k * 3].xyz;
      float dist2 = dot(d, d);
      float t = max(dot(d, uSpot[k * 3 + 1].xyz), 0.0);
      float cone = clamp((t * t - uSpot[k * 3 + 1].w * dist2) * uSpot[k * 3].w,
                         0.0, 1.0);
      float axial = clamp(1.0 - dist2 * uSpot[k * 3 + 2].w, 0.0, 1.0);
      color.rgb += uSpot[k * 3 + 2].rgb * (cone * axial);
    }
    color.rgb = min(color.rgb, vec3(255.0));
  }
  vColor = color;
  // GS fog: F = clamp(w * scale + offset, 0, 255), 255 = no fog.
  vFog = uFog.y < 0.0 ? 1.0 : clamp(c.w * uFog.x + uFog.y, 0.0, 255.0) / 255.0;
  // Env (matcap) bags carry object-space normals where the UVs would be; the
  // VU1 env program maps them through the camera basis the game supplies.
  // Other bags carry S, T, Q: Q is 1 for a plain texture and the light's
  // depth for a projected one (the flashlight pool, projected shadows).
  vUV = uEnv == 1 ? vec3(0.5 + 0.5 * dot(aUV.xyz, uEnvRight.xyz),
                         0.5 - 0.5 * dot(aUV.xyz, uEnvUp.xyz), 1.0)
                  : vec3(aUV.xy, abs(aUV.z) < 1e-6 ? 1.0 : aUV.z);
}
)";

const char* kFragment = R"(#version 330 core
in vec4 vColor;
in vec3 vUV;
in float vFog;
uniform int uTextured;
uniform sampler2D uTex;
uniform vec3 uFogColor;
uniform int uAlphaTest;
out vec4 outColor;
void main() {
  // The GS: untextured writes the colour as it is (0..255); textured
  // modulates, with 128 meaning "the texel unchanged". Alpha 128 = opaque.
  if (uTextured == 1) {
    vec4 t = texture(uTex, vUV.xy / vUV.z);
    outColor = vec4(clamp(t.rgb * vColor.rgb / 128.0, 0.0, 1.0),
                    clamp(t.a * vColor.a / 128.0, 0.0, 1.0));
  } else {
    outColor = vec4(vColor.rgb / 255.0, clamp(vColor.a / 128.0, 0.0, 1.0));
  }
  // The GS alpha test depth-tested bags run (TEST ATST NOTEQUAL 0, AFAIL
  // KEEP_ALL): a fragment whose 0..128 alpha rounds down to 0 writes neither
  // colour nor depth, so the clear part of a cutout card (grass, foliage,
  // decals) never hides what is drawn behind it later.
  if (uAlphaTest == 1 && outColor.a < 1.0 / 128.0) discard;
  outColor.rgb = mix(uFogColor, outColor.rgb, vFog);
}
)";

// A whole-screen triangle with no inputs (alphaMask's count resolve).
const char* kResolveVertex = R"(#version 330 core
void main() {
  vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
  gl_Position = vec4(p, 0.0, 1.0);
}
)";
const char* kResolveFragment = R"(#version 330 core
out vec4 outColor;
void main() { outColor = vec4(0.0); }
)";

GLuint compile(GLenum type, const char* src) {
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &src, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetShaderInfoLog(s, sizeof(log), nullptr, log);
    std::fprintf(stderr, "TyraX PC: shader error:\n%s\n", log);
    std::exit(1);
  }
  return s;
}

void buildProgram() {
  program = glCreateProgram();
  glAttachShader(program, compile(GL_VERTEX_SHADER, kVertex));
  glAttachShader(program, compile(GL_FRAGMENT_SHADER, kFragment));
  glLinkProgram(program);
  GLint ok = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    std::fprintf(stderr, "TyraX PC: link error:\n%s\n", log);
    std::exit(1);
  }
  resolveProgram = glCreateProgram();
  glAttachShader(resolveProgram, compile(GL_VERTEX_SHADER, kResolveVertex));
  glAttachShader(resolveProgram, compile(GL_FRAGMENT_SHADER, kResolveFragment));
  glLinkProgram(resolveProgram);
  uModel = glGetUniformLocation(program, "uModel");
  uViewProj = glGetUniformLocation(program, "uViewProj");
  uScale = glGetUniformLocation(program, "uScale");
  uLit = glGetUniformLocation(program, "uLit");
  uTextured = glGetUniformLocation(program, "uTextured");
  uLightDirs = glGetUniformLocation(program, "uLightDirs");
  uLightCols = glGetUniformLocation(program, "uLightCols");
  uSingleColor = glGetUniformLocation(program, "uSingleColor");
  uUseSingle = glGetUniformLocation(program, "uUseSingle");
  uTex = glGetUniformLocation(program, "uTex");
  uEnv = glGetUniformLocation(program, "uEnv");
  uEnvRight = glGetUniformLocation(program, "uEnvRight");
  uEnvUp = glGetUniformLocation(program, "uEnvUp");
  uLightCount = glGetUniformLocation(program, "uLightCount");
  uSpot = glGetUniformLocation(program, "uSpot");
  uFog = glGetUniformLocation(program, "uFog");
  uFogColor = glGetUniformLocation(program, "uFogColor");
  uAlphaTest = glGetUniformLocation(program, "uAlphaTest");
  glGenVertexArrays(1, &vao);
  glGenBuffers(4, vbo);
}

void keepShownFrame() {
  int w = 0, h = 0;
  glfwGetFramebufferSize(gWindow, &w, &h);
  if (w <= 0 || h <= 0) return;
  glActiveTexture(GL_TEXTURE0);
  if (!shownTex) glGenTextures(1, &shownTex);
  glBindTexture(GL_TEXTURE_2D, shownTex);
  if (w != shownTexW || h != shownTexH) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    shownTexW = w;
    shownTexH = h;
  }
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
}

void writeScreenshot() {
  int w = 0, h = 0;
  glfwGetFramebufferSize(gWindow, &w, &h);
  std::vector<unsigned char> px(static_cast<size_t>(w) * h * 4);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  stbi_flip_vertically_on_write(1);
  stbi_write_png(screenshotPath.c_str(), w, h, 4, px.data(), w * 4);
  std::printf("TyraX PC: screenshot %s (%dx%d, frame %d)\n",
              screenshotPath.c_str(), w, h, frameNo);
}

float windowAspect() {
  int w = 1, h = 1;
  glfwGetFramebufferSize(gWindow, &w, &h);
  return h > 0 ? static_cast<float>(w) / static_cast<float>(h) : 1.0F;
}

int envInt(const char* name, int fallback) {
  const char* v = std::getenv(name);
  return v ? std::atoi(v) : fallback;
}

}  // namespace

GLFWwindow* window() { return gWindow; }

float initWindow(RendererCore* core) {
  if (!tyraPcHardwareShadow) return 1.0F;
  rasterW = static_cast<int>(core->getSettings().getWidth());
  rasterH = static_cast<int>(core->getSettings().getHeight());
  if (gWindow) return windowAspect();
  soakMarkGlBegin();  // pc_soak.cpp: the window's memory is not the game's
  if (!glfwInit()) {
    std::fprintf(stderr, "TyraX PC: glfwInit failed\n");
    std::exit(1);
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  glfwWindowHint(GLFW_DEPTH_BITS, 24);
  glfwWindowHint(GLFW_STENCIL_BITS, 8);  // the shadow mask (alphaMask)
  int w = envInt("TYRA_PC_WIDTH", 1280);
  int h = envInt("TYRA_PC_HEIGHT", 720);
  // TYRA_PC_FULLSCREEN=1: the whole primary screen at its own resolution
  // (the picture keeps the game's shape; see drawStaticBag's projection).
  GLFWmonitor* monitor = nullptr;
  if (envInt("TYRA_PC_FULLSCREEN", 0) != 0) {
    monitor = glfwGetPrimaryMonitor();
    if (const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr) {
      w = mode->width;
      h = mode->height;
    }
  }
  const char* title = std::getenv("TYRA_PC_TITLE");
  gWindow = glfwCreateWindow(w, h, title && *title ? title : "TyraX (PC)",
                             monitor, nullptr);
  if (!gWindow) {
    std::fprintf(stderr, "TyraX PC: could not open a GL 3.3 window\n");
    std::exit(1);
  }
  glfwMakeContextCurrent(gWindow);
  glfwSwapInterval(1);
  if (!TyraPcGl::load(reinterpret_cast<void* (*)(const char*)>(
          glfwGetProcAddress))) {
    std::exit(1);
  }
  buildProgram();
  soakMarkGlEnd();
  if (const char* s = std::getenv("TYRA_PC_SCREENSHOT")) {
    // "path.png" or "path.png@frame"
    screenshotPath = s;
    screenshotFrame = 120;
    const auto at = screenshotPath.rfind('@');
    if (at != std::string::npos) {
      screenshotFrame = std::atoi(screenshotPath.c_str() + at + 1);
      screenshotPath.resize(at);
    }
  }
  nextFrame = std::chrono::steady_clock::now();
  return windowAspect();
}

/** The frame's raster window: all of it, or splitView's half. OpenGL counts
 * rows from the bottom. */
static void frameWindow() {
  int w = 0, h = 0;
  glfwGetFramebufferSize(gWindow, &w, &h);
  if (splitHalf < 0) {
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, w, h);
    return;
  }
  const int half = h / 2;
  glViewport(0, splitHalf == 0 ? h / 4 : -(h / 4), w, h);
  glScissor(0, splitHalf == 0 ? h - half : 0, w, splitHalf == 0 ? half : h - half);
  glEnable(GL_SCISSOR_TEST);
}

void splitView(int half) {
  Vif1Queue::beforeForeignWork();  // recorded draws belong to the last half
  splitHalf = half;
  if (targetSize == 0) frameWindow();
}

void beginFrame(RendererCore*, const Color& clear) {
  splitHalf = -1;
  frameWindow();
  glClearColor(clear.r / 255.0F, clear.g / 255.0F, clear.b / 255.0F, 1.0F);
  glDepthMask(1);
  glStencilMask(0xFF);
  glClearStencil(0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

void beginTarget(Texture* target, unsigned int address,
                 unsigned int shownAddress, int size, const Color& clear,
                 bool doClear) {
  Vif1Queue::beforeForeignWork();  // pending draws belong to the frame
  RenderTarget& t = renderTargets[address];
  if (t.fbo == 0 || t.size != size) {
    t.size = size;
    glGenTextures(1, &t.color);
    glBindTexture(GL_TEXTURE_2D, t.color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Depth plus 8-bit stencil: a view that draws shadow volumes needs it.
    glGenRenderbuffers(1, &t.depthStencil);
    glBindRenderbuffer(GL_RENDERBUFFER, t.depthStencil);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size, size);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           t.color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                              GL_RENDERBUFFER, t.depthStencil);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      std::fprintf(stderr, "TyraX PC: render target %u incomplete\n", address);
  }
  if (target) shownTargets[target] = shownAddress;
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  glDisable(GL_SCISSOR_TEST);  // splitView's
  glViewport(0, 0, size, size);
  targetSize = size;
  if (doClear) {
    // Alpha as the GS stores it, 128 = opaque: the env and feed targets
    // clear opaque, the shadow-map slots transparent (no silhouette).
    const float alpha = clear.a >= 128.0F ? 1.0F : clear.a / 128.0F;
    glClearColor(clear.r / 255.0F, clear.g / 255.0F, clear.b / 255.0F, alpha);
    glDepthMask(1);
    glStencilMask(0xFF);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  }
}

void endTarget() {
  Vif1Queue::beforeForeignWork();  // the target's draws land in the target
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  frameWindow();
  targetSize = 0;
}

void showTarget(Texture* target, unsigned int shownAddress) {
  if (target) shownTargets[target] = shownAddress;
}

void endFrame(RendererCore* core) {
  Vif1Queue::beforeForeignWork();  // as alphaMask: nothing recorded is lost
  overlay().drawScene(core);
  if (overlay().draw) overlay().draw(core);
  overlay().next();
  keepShownFrame();
  if (const char* dump = std::getenv("TYRA_PC_BAGDUMP"))
    if (frameNo == std::atoi(dump)) std::printf("ENDFRAME %d\n", frameNo);
  frameNo++;
  soakFrame();  // pc_soak.cpp: watchdog tick, per-minute summary
  if (frameNo == screenshotFrame) {
    writeScreenshot();
    std::exit(0);
  }
  glfwSwapBuffers(gWindow);
  glfwPollEvents();
  // Esc quits: a full-screen PC window has no close button.
  if (glfwWindowShouldClose(gWindow) ||
      (!overlay().typing && glfwGetKey(gWindow, GLFW_KEY_ESCAPE) == GLFW_PRESS))
    std::exit(0);
  // 60 Hz like an NTSC PS2, even where the driver ignores the swap interval
  // (headless Mesa, some laptops). A game's own timing assumes this rate.
  nextFrame += std::chrono::microseconds(16667);
  const auto now = std::chrono::steady_clock::now();
  if (nextFrame > now)
    std::this_thread::sleep_until(nextFrame);
  else
    nextFrame = now;
}

namespace {

// The PS2 pixel formats the engine's loaders produce, as plain RGBA8 (the
// GS's alpha 128 = opaque becomes 255).
std::vector<unsigned char> toRgba(const Texture* tex) {
  const TextureData* d = tex->core;
  const int w = d->width, h = d->height;
  std::vector<unsigned char> out(static_cast<size_t>(w) * h * 4, 255);
  auto alpha = [](unsigned char a) -> unsigned char {
    return a >= 128 ? 255 : static_cast<unsigned char>(a * 2);
  };
  const unsigned char* src = d->data;
  const unsigned char* clut = tex->clut ? tex->clut->data : nullptr;
  for (int i = 0; i < w * h; i++) {
    unsigned char* o = &out[static_cast<size_t>(i) * 4];
    switch (d->bpp) {
      case bpp32:
        o[0] = src[i * 4];
        o[1] = src[i * 4 + 1];
        o[2] = src[i * 4 + 2];
        o[3] = alpha(src[i * 4 + 3]);
        break;
      case bpp24:
        o[0] = src[i * 3];
        o[1] = src[i * 3 + 1];
        o[2] = src[i * 3 + 2];
        break;
      case bpp8:
      case bpp4: {
        int index = d->bpp == bpp8 ? src[i]
                                   : ((i & 1) ? src[i / 2] >> 4 : src[i / 2] & 15);
        // 8-bit CLUTs are stored in the GS's CSM1 order: within every 32
        // entries, the second and third groups of 8 are swapped.
        if (d->bpp == bpp8 && (index & 0x18) == 0x08)
          index += 8;
        else if (d->bpp == bpp8 && (index & 0x18) == 0x10)
          index -= 8;
        if (clut) {
          o[0] = clut[index * 4];
          o[1] = clut[index * 4 + 1];
          o[2] = clut[index * 4 + 2];
          o[3] = alpha(clut[index * 4 + 3]);
        }
        break;
      }
      default:
        break;
    }
  }
  return out;
}

// The shadow mask on the stencil buffer (RendererCoreAlphaMask on the GS):
// bit 7 = the framebuffer alpha's mask bit (1 = shadow), bits 0-6 = the
// count target. See alphaMask() below.
enum class MaskMode { Colour, Convex, Count };
MaskMode maskMode = MaskMode::Colour;

void applyMaskState(const StaPipBag* bag) {
  const PipelineInfoBag* info = bag->info;
  if (maskMode == MaskMode::Convex) {
    // Camera-front faces carry alpha 0x80 (set the bit), back faces 0
    // (clear it), where they pass the depth test.
    float a = 128.0F;
    if (bag->color && bag->color->single) a = bag->color->single->a;
    else if (bag->color && bag->color->many) a = bag->color->many[0].a;
    glColorMask(0, 0, 0, 0);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0x80);
    glStencilFunc(GL_ALWAYS, a >= 64.0F ? 0x80 : 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    return;
  }
  if (maskMode == MaskMode::Count) {
    // Front faces add (additiveBlendFix), back faces subtract.
    const bool down = info && info->subtractiveBlendFix != 0;
    glColorMask(0, 0, 0, 0);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0x7F);
    glStencilFunc(GL_ALWAYS, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, down ? GL_DECR_WRAP : GL_INCR_WRAP);
    return;
  }
  glColorMask(1, 1, 1, 1);
  if (info && info->dateLit) {
    // TEST.DATE: draw only where the mask bit is 0 (no shadow).
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0);
    glStencilFunc(GL_EQUAL, 0, 0x80);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
  } else {
    glDisable(GL_STENCIL_TEST);
  }
}

GLuint textureFor(Texture* tex) {
  // A render target (env map, camera feed): the image last rendered there.
  auto shown = shownTargets.find(tex);
  if (shown != shownTargets.end()) {
    auto t = renderTargets.find(shown->second);
    if (t != renderTargets.end()) return t->second.color;
  }
  auto it = textures.find(tex);
  if (it != textures.end()) return it->second;
  GLuint id = 0;
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (tex->core && tex->core->data) {
    const auto rgba = toRgba(tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, tex->core->width,
                 tex->core->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
  } else {
    const unsigned char white[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, white);
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  textures[tex] = id;
  return id;
}

// The GS's CLAMP register, per texture: repeat or clamp to the edge. Region
// modes (a texel window) are rare; they map to the nearest GL mode.
void applyWrap(const Texture* tex) {
  const texwrap_t* w = tex->getWrapSettings();
  auto mode = [](unsigned char m) {
    return (m == Clamp || m == RegionClamp) ? GL_CLAMP_TO_EDGE : GL_REPEAT;
  };
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, mode(w->horizontal));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, mode(w->vertical));
}

void upload(GLuint index, const void* data, u32 count) {
  glBindBuffer(GL_ARRAY_BUFFER, vbo[index]);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count) * 16, data,
               GL_STREAM_DRAW);
  glVertexAttribPointer(index, 4, GL_FLOAT, 0, 16, nullptr);
  glEnableVertexAttribArray(index);
}

}  // namespace

void alphaMask(AlphaMaskStep step) {
  // Foreign GS work on the PS2 submits StaPip's recorded draws first
  // (Vif1Queue::beforeForeignWork, called by frameSendPacket): the same here,
  // so the scene is drawn before the mask brackets, not inside them.
  Vif1Queue::beforeForeignWork();
  switch (step) {
    case AlphaMaskStep::Begin:
    case AlphaMaskStep::MaskClear:
      glStencilMask(0x80);
      glClearStencil(0);
      glClear(GL_STENCIL_BUFFER_BIT);
      maskMode = step == AlphaMaskStep::Begin ? MaskMode::Convex : maskMode;
      break;
    case AlphaMaskStep::BeginKeep:
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::CountBegin:
      glStencilMask(0x7F);
      glClearStencil(0);
      glClear(GL_STENCIL_BUFFER_BIT);
      maskMode = MaskMode::Count;
      break;
    case AlphaMaskStep::CountResolve: {
      // count != 0 -> set the mask bit (an OR, like the GS resolve sprite).
      glUseProgram(resolveProgram);
      glBindVertexArray(vao);
      glColorMask(0, 0, 0, 0);
      glDisable(GL_DEPTH_TEST);
      glEnable(GL_STENCIL_TEST);
      glStencilMask(0x80);
      glStencilFunc(GL_NOTEQUAL, 0x80, 0x7F);
      glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
      glDrawArrays(GL_TRIANGLES, 0, 3);
      maskMode = MaskMode::Colour;
      break;
    }
    case AlphaMaskStep::End:
    case AlphaMaskStep::CountAbort:
      maskMode = MaskMode::Colour;
      break;
  }
  glColorMask(1, 1, 1, 1);
  glDisable(GL_STENCIL_TEST);
}

void drawStaticBag(RendererCore* core, const StaPipBag* bag,
                   const RendererCoreSpotLight* const* lights,
                   unsigned int lightCount) {
  // Billboard bags (rain, particles) carry centres; VU1 expands them into
  // quads, so expand them here (platform/billboard_expand.hpp).
  static Platform::BillboardExpander billboards;
  bag = billboards.expand(bag);
  if (!bag || bag->count == 0 || !bag->vertices) return;
  if (targetSize == 0) overlay().drew();
  if (std::getenv("TYRA_PC_DEBUG")) {
    static int shown = 0;
    if (shown++ < 3) {
      const M4x4& vp = core->renderer3D.getViewProj();
      const M4x4* m = bag->info ? bag->info->model : nullptr;
      Vec4 p = bag->vertices[0];
      p.w = 1.0F;
      Vec4 c = m ? (vp * (*m * p)) : (vp * p);
      std::printf("TyraX PC debug: bag %u verts, v0 (%g %g %g) -> clip (%g %g %g %g), raster %gx%g scale %g\n",
                  bag->count, p.x, p.y, p.z, c.x, c.y, c.z, c.w,
                  core->getSettings().getRasterWidthF(),
                  core->getSettings().getRasterHeightF(),
                  core->getSettings().getProjectionScale());
    }
  }
  // TYRA_PC_BAGDUMP=N: one line per static bag drawn in frame N - what it
  // asks of the GS. The first thing to read when a PC picture differs.
  if (const char* dump = std::getenv("TYRA_PC_BAGDUMP")) {
    if (frameNo == std::atoi(dump)) {
      const Color* sc = bag->color ? bag->color->single : nullptr;
      std::printf("BAG n=%u tex=%d many=%d single=%s(%g %g %g %g) lit=%d env=%d tfx=%d add=%u sub=%u bb=%d packed=%d blend=%d z=%d\n",
        bag->count, bag->texture && bag->texture->texture ? 1 : 0,
        bag->color && bag->color->many ? 1 : 0, sc ? "y" : "n",
        sc ? sc->r : 0.f, sc ? sc->g : 0.f, sc ? sc->b : 0.f, sc ? sc->a : 0.f,
        bag->lighting ? 1 : 0, bag->texture ? (int)bag->texture->coordinatesAreNormals : -1,
        bag->texture ? (int)bag->texture->textureFunction : -1,
        bag->info ? bag->info->additiveBlendFix : 0, bag->info ? bag->info->subtractiveBlendFix : 0,
        bag->billboard ? 1 : 0, bag->packedMesh ? 1 : 0,
        bag->info ? (int)bag->info->blendingEnabled : -1, bag->info ? (int)bag->info->zTestType : -1);
      if (bag->vertices && bag->count) {
        float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
        float cmax = 0.f;
        for (u32 v = 0; v < bag->count; v++) {
          const float p[3] = {bag->vertices[v].x, bag->vertices[v].y, bag->vertices[v].z};
          for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], p[k]); mx[k] = std::max(mx[k], p[k]); }
          if (bag->color && bag->color->many)
            cmax = std::max(cmax, std::max(bag->color->many[v].r, std::max(bag->color->many[v].g, bag->color->many[v].b)));
        }
        std::printf("    box (%g %g %g)-(%g %g %g) colourMax %g\n", mn[0], mn[1], mn[2], mx[0], mx[1], mx[2], cmax);
      }
      if (bag->info && bag->info->model)
        std::printf("    at (%g %g %g)\n", bag->info->model->data[12],
                    bag->info->model->data[13], bag->info->model->data[14]);
      if (bag->info)
        std::printf("    date=%d skip=%d pick=%d spotLit=%d recv=%d\n",
                    (int)bag->info->dateLit, bag->info->dynLightSkipSlot,
                    (int)bag->info->dynLightPick, (int)bag->info->spotLit,
                    (int)bag->info->dynamicLightReceive);
      for (unsigned int i = 0; i < lightCount; i++)
        std::printf("    light %u: %s at (%g %g %g) dir (%g %g %g) cos %g range %g colour (%g %g %g)%s\n", i,
                    lights[i]->point ? "point" : "spot", lights[i]->position.x,
                    lights[i]->position.y, lights[i]->position.z,
                    lights[i]->direction.x, lights[i]->direction.y,
                    lights[i]->direction.z, lights[i]->cosCutoff, lights[i]->range,
                    lights[i]->color.r, lights[i]->color.g, lights[i]->color.b,
                    lights[i]->enabled ? "" : " (off)");
    }
  }
  glUseProgram(program);
  glBindVertexArray(vao);

  const auto& settings = core->getSettings();
  // The raster fills the TV's width, and the TV is getWindowAspect() wide
  // (4:3, or 16:9 in widescreen). A PC window of the same shape shows the
  // raster exactly; a wider one shows more scene at the sides, unstretched
  // (tools/pc-parity.sh measured the PS2 picture this way).
  float sx = settings.getProjectionScale() / settings.getRasterWidthF() *
             settings.getWindowAspect() / windowAspect();
  float sy = -settings.getProjectionScale() / settings.getRasterHeightF();
  if (targetSize > 0) {
    // Inside a render target the raster is targetSize square. Its image is
    // sampled with the PS2's v = 0 at the top row, and GL keeps row 0 at
    // the bottom: render it upside down (y not negated) so the two agree.
    sx = settings.getProjectionScale() / static_cast<float>(targetSize);
    sy = settings.getProjectionScale() / static_cast<float>(targetSize);
  }
  const float scale[4] = {sx, sy, 1.0F, 1.0F};
  glUniform4fv(uScale, 1, scale);
  glUniformMatrix4fv(uViewProj, 1, 0, core->renderer3D.getViewProj().data);
  static const M4x4 identity = M4x4::Identity;
  const M4x4* model = bag->info && bag->info->model ? bag->info->model
                                                    : &identity;
  glUniformMatrix4fv(uModel, 1, 0, model->data);

  upload(0, bag->vertices, bag->count);

  // Colour: one for the whole bag, or one a vertex.
  if (bag->color && bag->color->many) {
    upload(1, bag->color->many, bag->count);
    glUniform1i(uUseSingle, 0);
  } else {
    glDisableVertexAttribArray(1);
    const Color c = bag->color && bag->color->single
                        ? *bag->color->single
                        : Color(128.0F, 128.0F, 128.0F, 128.0F);
    const float v[4] = {c.r, c.g, c.b, c.a};
    glUniform4fv(uSingleColor, 1, v);
    glUniform1i(uUseSingle, 1);
  }

  if (bag->texture && bag->texture->coordinates && bag->texture->texture) {
    upload(2, bag->texture->coordinates, bag->count);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textureFor(bag->texture->texture));
    applyWrap(bag->texture->texture);
    glUniform1i(uTex, 0);
    glUniform1i(uTextured, 1);
    const bool env = bag->texture->coordinatesAreNormals;
    glUniform1i(uEnv, env ? 1 : 0);
    if (env) {
      glUniform4fv(uEnvRight, 1, bag->texture->envRight.xyzw);
      glUniform4fv(uEnvUp, 1, bag->texture->envUp.xyzw);
    }
  } else {
    glUniform1i(uEnv, 0);
    glDisableVertexAttribArray(2);
    glUniform1i(uTextured, 0);
  }

  if (bag->lighting && bag->lighting->normals && bag->lighting->dirLights) {
    upload(3, bag->lighting->normals, bag->count);
    Vec4* dirs = bag->lighting->dirLights->getLightDirections();
    Vec4* cols = bag->lighting->dirLights->getLightColors();
    float d[12], c[16];
    for (int i = 0; i < 3; i++) std::memcpy(d + i * 4, dirs[i].xyzw, 16);
    for (int i = 0; i < 4; i++) std::memcpy(c + i * 4, cols[i].xyzw, 16);
    c[15] = bag->lighting->dirLights->signedSH ? -1.0F : 0.0F;
    glUniform4fv(uLightDirs, 3, d);
    glUniform4fv(uLightCols, 4, c);
    glUniform1i(uLit, 1);
  } else {
    glDisableVertexAttribArray(3);
    glUniform1i(uLit, 0);
  }

  // Dynamic lights, in world space: the constants buildSpotForBag makes in
  // object space (stapip_qbuffer_renderer.cpp), before the object transform
  // - with uniform scale the cone and falloff come out the same.
  float spotData[15 * 4];
  unsigned int n = 0;
  for (unsigned int i = 0; i < lightCount && n < 5; i++) {
    const RendererCoreSpotLight& l = *lights[i];
    if (!l.enabled || l.range <= 0.0F) continue;
    const float range2 = l.range * l.range;
    float* o = spotData + n * 12;
    o[0] = l.position.x; o[1] = l.position.y; o[2] = l.position.z;
    if (l.point) {
      o[3] = 1.0e4F / range2;
      o[4] = o[5] = o[6] = 0.0F;
      o[7] = -1.0F;
    } else {
      const float cos2 = l.cosCutoff * l.cosCutoff;
      constexpr float kFullBrightAt = 0.18F;
      const float coneBase = range2 * kFullBrightAt * kFullBrightAt * (1.0F - cos2);
      o[3] = coneBase > 1e-10F ? l.softness / coneBase : 0.0F;
      o[4] = l.direction.x; o[5] = l.direction.y; o[6] = l.direction.z;
      o[7] = cos2;
    }
    o[8] = l.color.r; o[9] = l.color.g; o[10] = l.color.b;
    o[11] = 1.0F / range2;
    n++;
  }
  glUniform1i(uLightCount, static_cast<GLint>(n));
  if (n) glUniform4fv(uSpot, static_cast<GLsizei>(n * 3), spotData);

  const auto& fog = core->fog;
  const bool fogged = fog.enabled && !(bag->info && bag->info->fogDisabled);
  const float fogv[2] = {fogged ? fog.scale : 0.0F, fogged ? fog.offset : -1.0F};
  glUniform2fv(uFog, 1, fogv);
  const float fogc[3] = {fog.color.r / 255.0F, fog.color.g / 255.0F,
                         fog.color.b / 255.0F};
  glUniform3fv(uFogColor, 1, fogc);

  applyMaskState(bag);

  const auto zType = bag->info ? bag->info->zTestType : PipelineZTest_Standard;
  if (zType == PipelineZTest_AllPass) {
    glDisable(GL_DEPTH_TEST);
  } else {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
  }
  glDepthMask(zType == PipelineZTest_TestOnly ? 0 : 1);
  glUniform1i(uAlphaTest, zType == PipelineZTest_Standard ? 1 : 0);
  // The GS blend each bag asks for (StoreTyraGifTags*Alpha):
  //  additive    Cs * FIX/128 + Cd   (glows, the env reflection pass)
  //  subtractive Cd - Cs * FIX/128
  //  otherwise   alpha over, when blending is on.
  const u8 addFix = bag->info ? bag->info->additiveBlendFix : 0;
  const u8 subFix = bag->info ? bag->info->subtractiveBlendFix : 0;
  if (addFix || subFix) {
    glEnable(GL_BLEND);
    glBlendColor(0.0F, 0.0F, 0.0F, (addFix ? addFix : subFix) / 128.0F);
    glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE);
    glBlendEquation(addFix ? GL_FUNC_ADD : GL_FUNC_REVERSE_SUBTRACT);
  } else if (!bag->info || bag->info->blendingEnabled) {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  } else {
    glDisable(GL_BLEND);
  }
  // A strip bag is chopped into runs of packageSize, each a strip of its own
  // (stapip_bag.hpp): drawn as one, a triangle appears across every seam.
  const u32 run = bag->stripped && bag->packageSize ? bag->packageSize : bag->count;
  for (u32 at = 0; at < bag->count; at += run)
    glDrawArrays(bag->stripped ? GL_TRIANGLE_STRIP : GL_TRIANGLES, static_cast<GLint>(at),
                 static_cast<GLsizei>(std::min<u32>(run, bag->count - at)));
}

namespace {

// 2D: a sprite is a rectangle in the PS2 framebuffer's pixels (the engine's
// width x height), drawn over everything like the GS draws it with z = max.
const char* kSpriteVertex = R"(#version 330 core
layout(location = 0) in vec4 aPosUV;
uniform vec4 uScreen;
out vec2 vUV;
void main() {
  gl_Position = vec4(aPosUV.x / uScreen.x * 2.0 - 1.0,
                     1.0 - aPosUV.y / uScreen.y * 2.0, 0.0, 1.0);
  vUV = aPosUV.zw;
}
)";

const char* kSpriteFragment = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec4 uColor;
out vec4 outColor;
void main() {
  // GS modulate: texel * vertex colour / 128 (alpha too).
  vec4 t = texture(uTex, vUV);
  outColor = vec4(t.rgb * uColor.rgb * 2.0, t.a * uColor.a * 2.0);
}
)";

GLuint spriteProgram = 0, spriteVao = 0, spriteVbo = 0;
GLint uSpriteScreen = -1, uSpriteColor = -1, uSpriteTex = -1;

void buildSpriteProgram() {
  spriteProgram = glCreateProgram();
  glAttachShader(spriteProgram, compile(GL_VERTEX_SHADER, kSpriteVertex));
  glAttachShader(spriteProgram, compile(GL_FRAGMENT_SHADER, kSpriteFragment));
  glLinkProgram(spriteProgram);
  uSpriteScreen = glGetUniformLocation(spriteProgram, "uScreen");
  uSpriteColor = glGetUniformLocation(spriteProgram, "uColor");
  uSpriteTex = glGetUniformLocation(spriteProgram, "uTex");
  glGenVertexArrays(1, &spriteVao);
  glGenBuffers(1, &spriteVbo);
}

}  // namespace

void forgetTexture(const Texture* texture) {
  auto it = textures.find(texture);
  if (it != textures.end()) {
    glDeleteTextures(1, &it->second);
    textures.erase(it);
  }
  shownTargets.erase(texture);
}

// --- the full-screen effects (pc_postfx.hpp has the list of rectangles) ---
namespace {

const char* kPostVertex = R"(#version 330 core
layout(location = 0) in vec4 aPosUV;
uniform float uDepth;
out vec2 vUV;
void main() {
  gl_Position = vec4(aPosUV.xy, uDepth, 1.0);
  vUV = aPosUV.zw;
}
)";

const char* kPostFragment = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec4 uColor;
out vec4 outColor;
void main() { outColor = vec4(texture(uTex, vUV).rgb * uColor.rgb, 1.0); }
)";

class PostDevice {
 public:
  bool hasPrevious() const { return shownTex != 0; }

  /** Before the first rectangle of a pass: sizes, program, state. */
  void begin(const RendererSettings& settings) {
    if (!program) build();
    glfwGetFramebufferSize(gWindow, &frameW, &frameH);
    const int w = static_cast<int>(settings.getWidth());
    const int h = static_cast<int>(settings.getHeight());
    size(PostFx::Image::Half, w / 2, h / 2);
    size(PostFx::Image::Low0, w / 8, h / 8);
    size(PostFx::Image::Low1, w / 8, h / 8);
    size(PostFx::Image::Copy, frameW, frameH);
    grabbed = false;
    glUseProgram(program);
    glUniform1i(uTex, 0);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(0);
    glDepthFunc(GL_LEQUAL);
    glColorMask(1, 1, 1, 0);
  }

  void end() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glColorMask(1, 1, 1, 1);
    glDepthMask(1);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    frameWindow();
  }

  void draw(const PostFx::Quad& q) {
    using PostFx::Image;
    using PostFx::Mix;
    // The window's own picture cannot be read, only copied.
    if (q.from == Image::Frame && !grabbed) {
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glBindTexture(GL_TEXTURE_2D, of(Image::Copy).texture);
      glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, frameW, frameH);
    }
    if (q.from == Image::Frame) grabbed = true;
    if (q.to == Image::Copy) return;  // that was the copy
    if (q.to == Image::Frame) {
      grabbed = false;
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glViewport(0, 0, frameW, frameH);
    } else {
      glBindFramebuffer(GL_FRAMEBUFFER, of(q.to).fbo);
      glViewport(0, 0, of(q.to).w, of(q.to).h);
    }

    glBindTexture(GL_TEXTURE_2D,
                  q.from == Image::Previous ? shownTex
                  : q.from == Image::Frame  ? of(Image::Copy).texture
                                            : of(q.from).texture);
    const GLint filter = q.linear ? GL_LINEAR : GL_NEAREST;
    const GLint wrap = q.from == Image::Noise ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);

    const float color[4] = {q.color[0], q.color[1], q.color[2], 1.0F};
    glUniform4fv(uColor, 1, color);
    if (q.mix == Mix::Put) {
      glDisable(GL_BLEND);
    } else {
      glEnable(GL_BLEND);
      glBlendEquation(q.mix == Mix::Sub ? GL_FUNC_REVERSE_SUBTRACT
                                        : GL_FUNC_ADD);
      if (q.mix == Mix::Lerp) {
        glBlendColor(0.0F, 0.0F, 0.0F, q.amount);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
      } else if (q.mix == Mix::Gain) {
        glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
      } else {
        glBlendFunc(GL_ONE, GL_ONE);
      }
    }
    if (q.depth >= 0.0F) {
      glEnable(GL_DEPTH_TEST);
      glUniform1f(uDepth, q.depth * 2.0F - 1.0F);
    } else {
      glDisable(GL_DEPTH_TEST);
      glUniform1f(uDepth, 0.0F);
    }

    // Everything counts from the top left; GL's pictures from the bottom.
    const float x0 = q.x0 * 2.0F - 1.0F, x1 = q.x1 * 2.0F - 1.0F;
    const float y0 = 1.0F - q.y0 * 2.0F, y1 = 1.0F - q.y1 * 2.0F;
    const float v0 = 1.0F - q.v0, v1 = 1.0F - q.v1;
    const float quad[6][4] = {{x0, y0, q.u0, v0}, {x1, y0, q.u1, v0},
                              {x0, y1, q.u0, v1}, {x1, y0, q.u1, v0},
                              {x1, y1, q.u1, v1}, {x0, y1, q.u0, v1}};
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, 0, 16, nullptr);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLES, 0, 6);
  }

 private:
  struct Picture {
    GLuint texture = 0, fbo = 0;
    int w = 0, h = 0;
  };
  Picture pictures[8];
  GLuint program = 0, vao = 0, vbo = 0;
  GLint uTex = -1, uColor = -1, uDepth = -1;
  int frameW = 0, frameH = 0;
  bool grabbed = false;  // Copy holds the frame as it is now

  Picture& of(PostFx::Image i) { return pictures[static_cast<int>(i)]; }

  static GLuint texture(int w, int h, const void* pixels) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, pixels);
    return t;
  }

  void size(PostFx::Image image, int w, int h) {
    Picture& p = of(image);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (p.w == w && p.h == h) return;
    p.w = w;
    p.h = h;
    glActiveTexture(GL_TEXTURE0);
    if (p.texture) glDeleteTextures(1, &p.texture);
    p.texture = texture(w, h, nullptr);
    if (!p.fbo) glGenFramebuffers(1, &p.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, p.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           p.texture, 0);
  }

  void build() {
    program = glCreateProgram();
    glAttachShader(program, compile(GL_VERTEX_SHADER, kPostVertex));
    glAttachShader(program, compile(GL_FRAGMENT_SHADER, kPostFragment));
    glLinkProgram(program);
    uTex = glGetUniformLocation(program, "uTex");
    uColor = glGetUniformLocation(program, "uColor");
    uDepth = glGetUniformLocation(program, "uDepth");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    static unsigned char pixels[64 * 64 * 4];
    PostFx::noise(pixels);
    of(PostFx::Image::Noise).texture = texture(64, 64, pixels);
    const unsigned char white[4] = {255, 255, 255, 255};
    of(PostFx::Image::White).texture = texture(1, 1, white);
  }
};

PostDevice postDevice;

}  // namespace

// Only for a project that chose them (TYRA_PC_EFFECTS, from CMakeLists.txt);
// TYRA_PC_POSTFX=1 or 0 in the environment says otherwise, to compare.
void postFx(RendererCore* core, const RendererCorePostFx& fx, int passes) {
  static const bool off = [] {
    const char* said = std::getenv("TYRA_PC_POSTFX");
    return said ? said[0] == '0' : TYRA_PC_EFFECTS == 0;
  }();
  if (off || targetSize > 0) return;
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  overlay().drawScene(core);
  const auto& settings = core->getSettings();
  postDevice.begin(settings);
  PostFx::run(postDevice, core, fx, passes,
              settings.getWindowAspect() / windowAspect());
  postDevice.end();
}

void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture) {
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  if (targetSize == 0 && maskMode == MaskMode::Colour) overlay().drawScene(core);
  if (!spriteProgram) buildSpriteProgram();
  const auto& settings = core->getSettings();
  const float texW = static_cast<float>(texture->getWidth());
  const float texH = static_cast<float>(texture->getHeight());
  // The same rectangle RendererCore2D::render builds for the GS: texel
  // coordinates (repeat mode samples past the texture's edge), destination in
  // framebuffer pixels.
  const float sizeX = sprite.mode == MODE_REPEAT ? sprite.size.x : texW;
  const float sizeY = sprite.mode == MODE_REPEAT ? sprite.size.y : texH;
  float s0 = sprite.offset.x, s1 = sizeX + sprite.offset.x;
  float t0 = sprite.offset.y, t1 = sizeY + sprite.offset.y;
  if (sprite.flipHorizontal) std::swap(s0, s1);
  if (sprite.flipVertical) std::swap(t0, t1);
  s0 /= texW; s1 /= texW; t0 /= texH; t1 /= texH;
  const float x0 = sprite.position.x, y0 = sprite.position.y;
  const float x1 = x0 + (sprite.drawSize.x > 0.0F ? sprite.drawSize.x
                                                  : sprite.size.x * sprite.scale);
  const float y1 = y0 + (sprite.drawSize.y > 0.0F ? sprite.drawSize.y
                                                  : sprite.size.y * sprite.scale);
  const float quad[6][4] = {{x0, y0, s0, t0}, {x1, y0, s1, t0},
                            {x0, y1, s0, t1}, {x1, y0, s1, t0},
                            {x1, y1, s1, t1}, {x0, y1, s0, t1}};

  glUseProgram(spriteProgram);
  glBindVertexArray(spriteVao);
  glBindBuffer(GL_ARRAY_BUFFER, spriteVbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
  glVertexAttribPointer(0, 4, GL_FLOAT, 0, 16, nullptr);
  glEnableVertexAttribArray(0);
  const float screen[4] = {settings.getWidth(), settings.getHeight(), 0, 0};
  glUniform4fv(uSpriteScreen, 1, screen);
  const float color[4] = {sprite.color.r / 255.0F, sprite.color.g / 255.0F,
                          sprite.color.b / 255.0F, sprite.color.a / 255.0F};
  glUniform4fv(uSpriteColor, 1, color);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, textureFor(texture));
  applyWrap(texture);
  glDisable(GL_STENCIL_TEST);
  glColorMask(1, 1, 1, 1);
  glUniform1i(uSpriteTex, 0);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  if (sprite.additive)
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  else
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDrawArrays(GL_TRIANGLES, 0, 6);
}

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

// The devkit's VRAM readback (libdebug ps2_screenshot), which the game's own
// screenshot (live debugger "Capture frame", --capture-frame) reads its frame
// with, band by band. On PC the "frame buffer" is the last frame shown: the
// copy endFrame keeps of it, sampled down to the PS2 frame buffer's size and
// written in the asked-for PSM, so the same capture code makes the same file
// on both targets (docs/pc-target.md, "PC and PS2 side by side").
int ps2_screenshot(void* pTemp, unsigned int, unsigned int x, unsigned int y,
                   unsigned int width, unsigned int height, unsigned int psm) {
  using namespace Tyra::Platform::Pc;
  static std::vector<unsigned char> shown;
  static int shownFrame = -1, shownW = 0, shownH = 0;
  if (!gWindow || !pTemp) return 0;
  if (!shownTex) return 0;
  if (shownFrame != frameNo) {
    shownW = shownTexW;
    shownH = shownTexH;
    shown.resize(static_cast<size_t>(shownW) * shownH * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glBindTexture(GL_TEXTURE_2D, shownTex);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, shown.data());
    shownFrame = frameNo;
  }
  unsigned char* out = static_cast<unsigned char*>(pTemp);
  for (unsigned int r = 0; r < height; ++r) {
    const int ry = static_cast<int>(y + r);
    int wy = shownH - 1 - (ry * shownH) / (rasterH > 0 ? rasterH : 1);
    if (wy < 0) wy = 0;
    for (unsigned int c = 0; c < width; ++c) {
      const int rx = static_cast<int>(x + c);
      int wx = (rx * shownW) / (rasterW > 0 ? rasterW : 1);
      if (wx >= shownW) wx = shownW - 1;
      const unsigned char* p = &shown[(static_cast<size_t>(wy) * shownW + wx) * 4];
      if (psm == 2) {  // PSMCT16
        const unsigned short v = static_cast<unsigned short>(
            (p[0] >> 3) | ((p[1] >> 3) << 5) | ((p[2] >> 3) << 10) | 0x8000);
        std::memcpy(out, &v, 2);
        out += 2;
      } else if (psm == 1) {  // PSMCT24
        out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
        out += 3;
      } else {  // PSMCT32, alpha 0x80 = the scene's neutral alpha
        out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = 0x80;
        out += 4;
      }
    }
  }
  return 1;
}
