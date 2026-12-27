/*
# TyraX PC target - window, frame and static-pipeline drawing on Vulkan 1.3
# (docs/pc-target.md, "The Vulkan backend"). Built instead of pc_platform.cpp
# (OpenGL 3.3) with -DTYRA_PC_VULKAN=ON; both implement platform/pc.hpp.
# Licensed under Apache License 2.0
#
# Every frame is drawn into an off-screen image, then copied to the window.
# Almost all state is dynamic (Vulkan 1.3), so a pipeline differs only in its
# shaders, its blend mode and whether it writes colour.
*/

#include "platform/billboard_expand.hpp"
#include "platform/cycles.hpp"
#include "platform/pc.hpp"

#include <vulkan/vulkan.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>
#include <atomic>

#include <screenshot.h>
#include "pc_internal.hpp"
#include "pc_vk_internal.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_color_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_info_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_lighting_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_texture_bag.hpp"
#include "renderer/core/2d/sprite/sprite.hpp"
#include "renderer/core/paths/path1/vif1_queue.hpp"
#include "renderer/core/renderer_core.hpp"
#include "renderer/core/texture/models/texture.hpp"
#include "renderer/core/texture/texture_data.hpp"

#include "vk_bag_frag.h"
#include "vk_bag_vert.h"
#include "vk_full_frag.h"
#include "vk_full_vert.h"
#include "vk_sprite_frag.h"
#include "vk_sprite_vert.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

extern int tyraPcHardwareShadow;  // pc_hw_shadow.cpp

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

// Ends at once: tidying up can wait for ever on a card that stopped answering.
[[noreturn]] void stopNow(int code) {
  std::fflush(nullptr);
  std::_Exit(code);
}
[[noreturn]] void die(const char* what, int code = 0) {
  std::fprintf(stderr, "PC (Vulkan): %s (%d)\n", what, code);
  stopNow(1);
}
void check(VkResult r, const char* what) {
  if (r != VK_SUCCESS) die(what, r);
}

constexpr int kFrames = 2;  // frames the CPU may be ahead of the GPU
constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_UNORM;

GLFWwindow* gWindow = nullptr;
bool escapeKept = false;  // the game reads Escape itself
VkInstance instance = VK_NULL_HANDLE;
VkSurfaceKHR surface = VK_NULL_HANDLE;
VkPhysicalDevice gpu = VK_NULL_HANDLE;
VkPhysicalDeviceMemoryProperties memProps;
Pc::Card chosenCard;  // what card() tells
VkPhysicalDeviceLimits limits;
VkDevice device = VK_NULL_HANDLE;
VkQueue queue = VK_NULL_HANDLE;
uint32_t queueFamily = 0;
VkFormat depthFormat = VK_FORMAT_UNDEFINED;
VkDescriptorSetLayout uboLayout, texLayout;
VkPipelineLayout pipeLayout;
VkSampler samplers[4];
VkShaderModule mBagV, mBagF, mSpriteV, mSpriteF, mFullV, mFullF;

struct Image {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

// Something to draw into: the frame, or a render target (beginTarget).
struct Target {
  Image color, depth;
  int w = 0, h = 0;
  bool pendingClear = false;
  VkClearColorValue clear{};
  VkDescriptorSet sets[4] = {};  // one a sampler, made when first sampled
};

struct TextureCopy {
  Image image;
  VkDescriptorSet sets[4] = {};
};

struct Garbage {
  Image image;
  VkDescriptorSet sets[4] = {};
};

// Memory the CPU writes a frame's vertices and constants into.
struct Chunk {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  unsigned char* map = nullptr;
  VkDeviceSize size = 0;
  VkDescriptorSet uboSet = VK_NULL_HANDLE;
};
struct Slice {
  VkBuffer buffer;
  VkDeviceSize offset;
  unsigned char* map;
  VkDescriptorSet uboSet;
};

struct Frame {
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  VkSemaphore acquired[2] = {};  // the second for a picture shown before the frame's own
  std::vector<Chunk> chunks;
  size_t chunk = 0;
  VkDeviceSize used = 0;
  std::vector<Garbage> garbage;
};
Frame frames[kFrames];
int frameIndex = 0;
bool recording = false;
bool rendering = false;
int splitHalf = -1;  // splitView: 0 top, 1 bottom, -1 the whole frame

VkSwapchainKHR swapchain = VK_NULL_HANDLE;
std::vector<VkImage> swapImages;
std::vector<VkSemaphore> presentReady;  // one a swapchain image
VkExtent2D swapExtent{};

Target mainTarget;
Target* target = &mainTarget;  // where draws go now
// Drawing for another program (TYRA_PC_HIDDEN): the window never shows, the
// frame's size is set by hiddenSize() and grabFrame() hands the picture over.
bool hidden = false;
int hiddenW = 0, hiddenH = 0;
bool mainShown = false;        // mainTarget holds a finished frame
std::unordered_map<unsigned int, Target> renderTargets;
std::unordered_map<const Texture*, unsigned int> shownTargets;
std::unordered_map<const Texture*, TextureCopy> textures;
TextureCopy whiteTexture;
VkBuffer zeroBuffer = VK_NULL_HANDLE;
VkDeviceMemory zeroMemory = VK_NULL_HANDLE;
std::vector<VkDescriptorPool> descriptorPools;
std::unordered_map<int, VkPipeline> pipelines;

int rasterW = 640, rasterH = 448;  // the PS2 frame buffer (ps2_screenshot)
int frameNo = 0;
int screenshotFrame = -1;
std::string screenshotPath;
std::chrono::steady_clock::time_point nextFrame;
float rateAsked = 60;  // 0 = the screen's
Pc::Screen screenWay = Pc::Screen::Steady;
bool screenChanged = false;
// Modern path: makes a picture to show before the frame's own (Vk::showBefore).
std::function<VkImage(VkCommandBuffer, VkImageView)> makeBefore;
bool doubled = false;  // the frames of late asked for one
double waiting = 0, waitedLast = 0;  // milliseconds

// Counts the time until its end as waiting.
struct Waits {
  std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
  ~Waits() { waiting += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); }
};

int envInt(const char* name, int fallback) {
  const char* v = std::getenv(name);
  return v ? std::atoi(v) : fallback;
}

// ---------------------------------------------------------------- memory

uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want) {
  for (uint32_t i = 0; i < memProps.memoryTypeCount; i++)
    if ((bits & (1u << i)) &&
        (memProps.memoryTypes[i].propertyFlags & want) == want)
      return i;
  die("no suitable memory");
}

void makeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer* buffer,
                VkDeviceMemory* memory, void** map) {
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = size;
  bi.usage = usage;
  check(vkCreateBuffer(device, &bi, nullptr, buffer), "vkCreateBuffer");
  VkMemoryRequirements req;
  vkGetBufferMemoryRequirements(device, *buffer, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  ai.memoryTypeIndex =
      memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  check(vkAllocateMemory(device, &ai, nullptr, memory), "buffer memory");
  vkBindBufferMemory(device, *buffer, *memory, 0);
  check(vkMapMemory(device, *memory, 0, VK_WHOLE_SIZE, 0, map), "vkMapMemory");
}

Image makeImage(int w, int h, VkFormat format, VkImageUsageFlags usage,
                VkImageAspectFlags aspect) {
  Image im;
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = format;
  ii.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = usage;
  check(vkCreateImage(device, &ii, nullptr, &im.image), "vkCreateImage");
  VkMemoryRequirements req;
  vkGetImageMemoryRequirements(device, im.image, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  ai.memoryTypeIndex =
      memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  check(vkAllocateMemory(device, &ai, nullptr, &im.memory), "image memory");
  vkBindImageMemory(device, im.image, im.memory, 0);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = im.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = format;
  vi.subresourceRange = {aspect, 0, 1, 0, 1};
  check(vkCreateImageView(device, &vi, nullptr, &im.view), "vkCreateImageView");
  return im;
}

void destroyImage(Image& im) {
  if (im.view) vkDestroyImageView(device, im.view, nullptr);
  if (im.image) vkDestroyImage(device, im.image, nullptr);
  if (im.memory) vkFreeMemory(device, im.memory, nullptr);
  im = Image{};
}

// Moves an image to a new use; everything before it finishes first. One
// all-to-all barrier: there are a handful a frame.
void transition(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                VkImageLayout from, VkImageLayout to) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.dstAccessMask =
      VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.oldLayout = from;
  b.newLayout = to;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = {aspect, 0, 1, 0, 1};
  VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d.imageMemoryBarrierCount = 1;
  d.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &d);
}
void moveColor(VkCommandBuffer cmd, Image& im, VkImageLayout to) {
  if (im.layout == to) return;
  transition(cmd, im.image, VK_IMAGE_ASPECT_COLOR_BIT, im.layout, to);
  im.layout = to;
}

void waitFor(VkFence fence);
// Runs a few commands now and waits (texture uploads, read-backs).
template <class F>
void runNow(F&& record) {
  static VkCommandPool pool = VK_NULL_HANDLE;
  static VkCommandBuffer cmd = VK_NULL_HANDLE;
  static VkFence fence = VK_NULL_HANDLE;
  if (!pool) {
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex = queueFamily;
    check(vkCreateCommandPool(device, &pi, nullptr, &pool), "command pool");
    VkCommandBufferAllocateInfo ai{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    check(vkAllocateCommandBuffers(device, &ai, &cmd), "command buffer");
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    check(vkCreateFence(device, &fi, nullptr, &fence), "fence");
  }
  vkResetCommandPool(device, pool, 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  record(cmd);
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd;
  check(vkQueueSubmit(queue, 1, &si, fence), "submit");
  waitFor(fence);
  vkResetFences(device, 1, &fence);
}

VkDescriptorSet makeSet(VkDescriptorSetLayout layout) {
  VkDescriptorSet set = VK_NULL_HANDLE;
  VkDescriptorSetAllocateInfo ai{
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorSetCount = 1;
  ai.pSetLayouts = &layout;
  for (VkDescriptorPool p : descriptorPools) {
    ai.descriptorPool = p;
    if (vkAllocateDescriptorSets(device, &ai, &set) == VK_SUCCESS) return set;
  }
  const VkDescriptorPoolSize sizes[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 512},
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 32}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
  pi.maxSets = 512;
  pi.poolSizeCount = 2;
  pi.pPoolSizes = sizes;
  VkDescriptorPool pool;
  check(vkCreateDescriptorPool(device, &pi, nullptr, &pool), "descriptor pool");
  descriptorPools.insert(descriptorPools.begin(), pool);
  ai.descriptorPool = pool;
  check(vkAllocateDescriptorSets(device, &ai, &set), "descriptor set");
  return set;
}

// vkFreeDescriptorSets needs the pool a set came from, so freed texture sets
// are kept and handed out again instead.
std::vector<VkDescriptorSet> freeTexSets;
VkDescriptorSet textureSet(VkImageView view, int sampler) {
  VkDescriptorSet set;
  if (!freeTexSets.empty()) {
    set = freeTexSets.back();
    freeTexSets.pop_back();
  } else {
    set = makeSet(texLayout);
  }
  const VkDescriptorImageInfo ii{samplers[sampler], view,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = set;
  w.descriptorCount = 1;
  w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w.pImageInfo = &ii;
  vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
  return set;
}

// The std140 block of vk_bag.vert / .frag.
struct BagBlock {
  float model[16], viewProj[16], scale[4], singleColor[4], lightDirs[12],
      lightCols[16], envRight[4], envUp[4], spot[60], fog[4], fogColor[4];
  int flags[4], flags2[4];
};

Slice allocate(VkDeviceSize size, VkDeviceSize align) {
  Frame& f = frames[frameIndex];
  for (;;) {
    if (f.chunk < f.chunks.size()) {
      Chunk& c = f.chunks[f.chunk];
      const VkDeviceSize at = (f.used + align - 1) / align * align;
      if (at + size <= c.size) {
        f.used = at + size;
        return {c.buffer, at, c.map + at, c.uboSet};
      }
      f.chunk++;
      f.used = 0;
      continue;
    }
    Chunk c;
    c.size = std::max<VkDeviceSize>(8u << 20, size);
    void* map = nullptr;
    makeBuffer(c.size,
               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                   VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
               &c.buffer, &c.memory, &map);
    c.map = static_cast<unsigned char*>(map);
    c.uboSet = makeSet(uboLayout);
    const VkDescriptorBufferInfo bi{c.buffer, 0, sizeof(BagBlock)};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = c.uboSet;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    w.pBufferInfo = &bi;
    vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
    f.chunks.push_back(c);
  }
}

// ----------------------------------------------------------------- set-up

VKAPI_ATTR VkBool32 VKAPI_CALL
onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
          const VkDebugUtilsMessengerCallbackDataEXT* d, void*) {
  std::fprintf(stderr, "VULKAN CHECK: %s\n", d->pMessage);
  return VK_FALSE;
}

void openDevice() {
  if (!glfwVulkanSupported()) die("this computer has no Vulkan driver");
  uint32_t extCount = 0;
  const char** need = glfwGetRequiredInstanceExtensions(&extCount);
  std::vector<const char*> exts(need, need + extCount);
  // TYRA_PC_VK_VALIDATE=1: Khronos' validation layer checks every call.
  const bool validate = envInt("TYRA_PC_VK_VALIDATE", 0) != 0;
  const char* layer = "VK_LAYER_KHRONOS_validation";
  if (validate) exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "TyraX game";
  app.pEngineName = "TyraX Omni";
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ii.pApplicationInfo = &app;
  ii.enabledExtensionCount = static_cast<uint32_t>(exts.size());
  ii.ppEnabledExtensionNames = exts.data();
  ii.enabledLayerCount = validate ? 1 : 0;
  ii.ppEnabledLayerNames = &layer;
  check(vkCreateInstance(&ii, nullptr, &instance), "vkCreateInstance");
  if (validate) {
    VkDebugUtilsMessengerCreateInfoEXT mi{
        VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
    mi.pfnUserCallback = onMessage;
    static VkDebugUtilsMessengerEXT messenger;
    auto make = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
    if (make) make(instance, &mi, nullptr, &messenger);
  }
  check(glfwCreateWindowSurface(instance, gWindow, nullptr, &surface),
        "window surface");

  // The best graphics card that can draw to this window: a real one first.
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  vkEnumeratePhysicalDevices(instance, &n, all.data());
  int best = -1;
  VkPhysicalDeviceProperties bestProps{};
  for (VkPhysicalDevice d : all) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.apiVersion < VK_API_VERSION_1_3) continue;
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qs(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qs.data());
    for (uint32_t q = 0; q < qn; q++) {
      VkBool32 present = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(d, q, surface, &present);
      if (!present || !(qs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
      int score =
          p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
          : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                   : 1;
      // TYRA_PC_CARD=second: the one built into the processor, on a laptop
      // with two. Any other word: the card with that in its name.
      if (const char* want = std::getenv("TYRA_PC_CARD"); want && *want)
        if (std::strcmp(want, "second") ? std::strstr(p.deviceName, want) != nullptr
                                        : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
          score += 10;
      if (score > best) {
        best = score;
        gpu = d;
        queueFamily = q;
        bestProps = p;
      }
      break;
    }
  }
  if (!gpu) die("no graphics card with Vulkan 1.3");
  limits = bestProps.limits;
  std::printf("PC: Vulkan %u.%u on %s\n",
              VK_API_VERSION_MAJOR(bestProps.apiVersion),
              VK_API_VERSION_MINOR(bestProps.apiVersion),
              bestProps.deviceName);
  vkGetPhysicalDeviceMemoryProperties(gpu, &memProps);
  // Said once, for whoever has to work out how a computer behaves.
  const auto kind = [](VkPhysicalDeviceType t) {
    return t == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? "separate card"
           : t == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "built into the processor"
           : t == VK_PHYSICAL_DEVICE_TYPE_CPU            ? "no graphics card, the processor draws"
                                                         : "other";
  };
  for (VkPhysicalDevice d : all) {
    VkPhysicalDeviceDriverProperties about{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    vkGetPhysicalDeviceProperties(d, &p.properties);
    if (p.properties.apiVersion >= VK_API_VERSION_1_2) p.pNext = &about, vkGetPhysicalDeviceProperties2(d, &p);
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(d, &m);
    double own = 0;
    for (uint32_t k = 0; k < m.memoryHeapCount; k++)
      if (m.memoryHeaps[k].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) own += static_cast<double>(m.memoryHeaps[k].size);
    if (d == gpu)
      chosenCard = {p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? Pc::Card::Kind::Own
                    : p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? Pc::Card::Kind::BuiltIn
                    : p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU            ? Pc::Card::Kind::None
                                                                                        : Pc::Card::Kind::Other,
                    p.properties.deviceName, std::string(about.driverName) + " " + about.driverInfo, static_cast<float>(own / (1 << 30))};
    std::printf("Graphics: %s (%s), Vulkan %u.%u.%u, driver %s %s, %.1f GB%s\n", p.properties.deviceName, kind(p.properties.deviceType),
                VK_API_VERSION_MAJOR(p.properties.apiVersion), VK_API_VERSION_MINOR(p.properties.apiVersion),
                VK_API_VERSION_PATCH(p.properties.apiVersion), about.driverName, about.driverInfo, own / (1 << 30),
                d == gpu ? "  <- used" : "");
  }
  if (GLFWmonitor* screen = glfwGetPrimaryMonitor())
    if (const GLFWvidmode* v = glfwGetVideoMode(screen)) {
      float sx = 1, sy = 1;
      glfwGetMonitorContentScale(screen, &sx, &sy);
      int count = 0;
      glfwGetMonitors(&count);
      std::printf("Screen: %d x %d at %d Hz, scale %.0f%%, %d connected, shown through %s\n", v->width, v->height, v->refreshRate, sx * 100, count,
                  glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ? "Wayland" : "X11");
    }
  std::fflush(stdout);
  for (VkFormat f : {VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT}) {
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(gpu, f, &fp);
    if (fp.optimalTilingFeatures &
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
      depthFormat = f;
      break;
    }
  }
  if (!depthFormat) die("no depth + stencil format");

  const float one = 1.0F;
  VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qi.queueFamilyIndex = queueFamily;
  qi.queueCount = 1;
  qi.pQueuePriorities = &one;
  VkPhysicalDeviceVulkan13Features f13{
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  f13.dynamicRendering = VK_TRUE;
  f13.synchronization2 = VK_TRUE;
  VkPhysicalDeviceFeatures features{};
  VkPhysicalDeviceFeatures have;
  vkGetPhysicalDeviceFeatures(gpu, &have);
  features.samplerAnisotropy = have.samplerAnisotropy;
  features.depthClamp = have.depthClamp;  // a doorway right before the eye
  features.textureCompressionBC = have.textureCompressionBC;  // Modern::makePacked
  const char* swap = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
  VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  di.pNext = &f13;
  di.pEnabledFeatures = &features;
  di.queueCreateInfoCount = 1;
  di.pQueueCreateInfos = &qi;
  di.enabledExtensionCount = 1;
  di.ppEnabledExtensionNames = &swap;
  check(vkCreateDevice(gpu, &di, nullptr, &device), "vkCreateDevice");
  vkGetDeviceQueue(device, queueFamily, 0, &queue);
}

// --- never a frozen screen
const auto began = std::chrono::steady_clock::now();
double sinceStart() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(); }
std::atomic<double> lastSign{0};
std::atomic<const char*> nowDoing{"starting"};

void watch() {
  static bool on = false;
  const double patience = envInt("TYRA_PC_PATIENCE", 60);
  if (on || patience <= 0) return;
  on = true;
  lastSign = sinceStart();
  std::thread([patience] {
    for (;;) {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      if (sinceStart() - lastSign < patience) continue;
      std::fprintf(stderr, "STUCK: no picture for %.0f seconds. The last thing it did: %s\n", patience, nowDoing.load());
      stopNow(7);
    }
  }).detach();
}

// Waits for the card, but not for ever.
void waitFor(VkFence fence) {
  const Waits counts;
  const VkResult r = vkWaitForFences(device, 1, &fence, VK_TRUE, 30'000'000'000ULL);
  if (r == VK_TIMEOUT) die("the graphics card didn't finish a picture in 30 seconds", r);
  check(r, r == VK_ERROR_DEVICE_LOST ? "the graphics card stopped working on a picture" : "waiting for the graphics card");
}

}  // namespace

void doing(const char* what) {
  nowDoing = what;
  lastSign = sinceStart();
  std::printf("%6.2f s  %s\n", sinceStart(), what);
  std::fflush(stdout);
}

// Megabytes of graphics memory this program uses, and how many it may; -1 when
// the driver won't tell.
const Card& card() { return chosenCard; }
void graphicsMemory(float* used, float* most) {
  *used = *most = -1;
  uint32_t n = 0;
  vkEnumerateDeviceExtensionProperties(gpu, nullptr, &n, nullptr);
  std::vector<VkExtensionProperties> list(n);
  vkEnumerateDeviceExtensionProperties(gpu, nullptr, &n, list.data());
  bool can = false;
  for (const auto& e : list) can = can || !std::strcmp(e.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
  if (!can) return;
  VkPhysicalDeviceMemoryBudgetPropertiesEXT b{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
  VkPhysicalDeviceMemoryProperties2 m{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
  m.pNext = &b;
  vkGetPhysicalDeviceMemoryProperties2(gpu, &m);
  *used = *most = 0;
  for (uint32_t k = 0; k < m.memoryProperties.memoryHeapCount; k++)
    if (m.memoryProperties.memoryHeaps[k].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
      *used += static_cast<float>(b.heapUsage[k]) / (1 << 20), *most += static_cast<float>(b.heapBudget[k]) / (1 << 20);
}

namespace {

template <size_t N>
VkShaderModule shader(const uint32_t (&code)[N]) {
  VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  mi.codeSize = sizeof(code);
  mi.pCode = code;
  VkShaderModule m;
  check(vkCreateShaderModule(device, &mi, nullptr, &m), "shader");
  return m;
}

void uploadTexture(TextureCopy& t, int w, int h, const unsigned char* rgba) {
  t.image = makeImage(
      w, h, VK_FORMAT_R8G8B8A8_UNORM,
      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
      VK_IMAGE_ASPECT_COLOR_BIT);
  const VkDeviceSize size = static_cast<VkDeviceSize>(w) * h * 4;
  VkBuffer staging;
  VkDeviceMemory memory;
  void* map;
  makeBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &staging, &memory, &map);
  std::memcpy(map, rgba, size);
  runNow([&](VkCommandBuffer cmd) {
    moveColor(cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    vkCmdCopyBufferToImage(cmd, staging, t.image.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    moveColor(cmd, t.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  });
  vkDestroyBuffer(device, staging, nullptr);
  vkFreeMemory(device, memory, nullptr);
}

void makeFixedObjects() {
  VkDescriptorSetLayoutBinding b{};
  b.binding = 0;
  b.descriptorCount = 1;
  b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
  b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  VkDescriptorSetLayoutCreateInfo li{
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount = 1;
  li.pBindings = &b;
  check(vkCreateDescriptorSetLayout(device, &li, nullptr, &uboLayout), "layout");
  b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  check(vkCreateDescriptorSetLayout(device, &li, nullptr, &texLayout), "layout");
  const VkDescriptorSetLayout sets[2] = {uboLayout, texLayout};
  const VkPushConstantRange pc{
      VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
  VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pi.setLayoutCount = 2;
  pi.pSetLayouts = sets;
  pi.pushConstantRangeCount = 1;
  pi.pPushConstantRanges = &pc;
  check(vkCreatePipelineLayout(device, &pi, nullptr, &pipeLayout), "layout");

  // Bit 0: clamp S, bit 1: clamp T (the GS's CLAMP register, per texture).
  for (int i = 0; i < 4; i++) {
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = (i & 1) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE
                              : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.addressModeV = (i & 2) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE
                              : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device, &si, nullptr, &samplers[i]), "sampler");
  }
  mBagV = shader(vk_bag_vert);
  mBagF = shader(vk_bag_frag);
  mSpriteV = shader(vk_sprite_vert);
  mSpriteF = shader(vk_sprite_frag);
  mFullV = shader(vk_full_vert);
  mFullF = shader(vk_full_frag);

  void* map;
  makeBuffer(64, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &zeroBuffer, &zeroMemory,
             &map);
  const float zero[4] = {0, 0, 0, 1};
  std::memcpy(map, zero, 16);
  const unsigned char white[4] = {255, 255, 255, 255};
  uploadTexture(whiteTexture, 1, 1, white);

  for (Frame& f : frames) {
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    ci.queueFamilyIndex = queueFamily;
    check(vkCreateCommandPool(device, &ci, nullptr, &f.pool), "command pool");
    VkCommandBufferAllocateInfo ai{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = f.pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    check(vkAllocateCommandBuffers(device, &ai, &f.cmd), "command buffer");
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    check(vkCreateFence(device, &fi, nullptr, &f.fence), "fence");
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (auto& s : f.acquired) check(vkCreateSemaphore(device, &si, nullptr, &s), "semaphore");
  }
}

void makeTarget(Target& t, int w, int h) {
  t.w = w;
  t.h = h;
  t.color = makeImage(w, h, kColorFormat,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                          VK_IMAGE_USAGE_SAMPLED_BIT |
                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT);
  t.depth = makeImage(w, h, depthFormat,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
  t.pendingClear = true;  // new memory holds rubbish
  t.clear = {{0.0F, 0.0F, 0.0F, 1.0F}};
}

VkPresentModeKHR presentWay() {
  // Every driver has FIFO. An adaptive screen follows FIFO as long as the game
  // is slower than it.
  // Two pictures handed over at once only come out one by one if they queue.
  const std::vector<VkPresentModeKHR> want = doubled ? std::vector<VkPresentModeKHR>{}
                                             : screenWay == Pc::Screen::Late ? std::vector{VK_PRESENT_MODE_FIFO_RELAXED_KHR}
                                             : screenWay == Pc::Screen::Free ? std::vector{VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}
                                                                             : std::vector<VkPresentModeKHR>{};
  uint32_t n = 0;
  vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &n, nullptr);
  std::vector<VkPresentModeKHR> has(n);
  vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &n, has.data());
  for (VkPresentModeKHR w : want)
    if (std::find(has.begin(), has.end(), w) != has.end()) return w;
  return VK_PRESENT_MODE_FIFO_KHR;
}

void makeSwapchain() {
  VkSurfaceCapabilitiesKHR caps;
  check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps),
        "surface");
  int w = 0, h = 0;
  glfwGetFramebufferSize(gWindow, &w, &h);
  swapExtent = caps.currentExtent;
  if (swapExtent.width == UINT32_MAX) {  // Wayland: the program chooses
    swapExtent.width = std::clamp(static_cast<uint32_t>(w),
                                  caps.minImageExtent.width,
                                  caps.maxImageExtent.width);
    swapExtent.height = std::clamp(static_cast<uint32_t>(h),
                                   caps.minImageExtent.height,
                                   caps.maxImageExtent.height);
  }
  if (swapExtent.width == 0 || swapExtent.height == 0) return;  // minimised
  uint32_t n = 0;
  vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, nullptr);
  std::vector<VkSurfaceFormatKHR> formats(n);
  vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, formats.data());
  // Plain 8-bit, not sRGB: the engine's colours are already display values.
  VkSurfaceFormatKHR format = formats[0];
  for (const auto& f : formats)
    if (f.format == VK_FORMAT_B8G8R8A8_UNORM ||
        f.format == VK_FORMAT_R8G8B8A8_UNORM) {
      format = f;
      break;
    }
  VkSwapchainCreateInfoKHR si{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  si.surface = surface;
  si.minImageCount = caps.minImageCount + (doubled ? 2 : 1);
  if (caps.maxImageCount && si.minImageCount > caps.maxImageCount)
    si.minImageCount = caps.maxImageCount;
  si.imageFormat = format.format;
  si.imageColorSpace = format.colorSpace;
  si.imageExtent = swapExtent;
  si.imageArrayLayers = 1;
  si.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  si.preTransform = caps.currentTransform;
  si.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  if (!(caps.supportedCompositeAlpha & si.compositeAlpha))
    si.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
  si.presentMode = presentWay();
  si.clipped = VK_TRUE;
  si.oldSwapchain = swapchain;
  VkSwapchainKHR made;
  check(vkCreateSwapchainKHR(device, &si, nullptr, &made), "swapchain");
  if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
  swapchain = made;
  vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr);
  swapImages.resize(n);
  vkGetSwapchainImagesKHR(device, swapchain, &n, swapImages.data());
  for (VkSemaphore s : presentReady) vkDestroySemaphore(device, s, nullptr);
  presentReady.resize(n);
  VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (auto& s : presentReady)
    check(vkCreateSemaphore(device, &ci, nullptr, &s), "semaphore");
}

float windowAspect() {
  int w = 1, h = 1;
  glfwGetFramebufferSize(gWindow, &w, &h);
  return h > 0 ? static_cast<float>(w) / static_cast<float>(h) : 1.0F;
}

// ------------------------------------------------------------- recording

VkCommandBuffer commands() {
  Frame& f = frames[frameIndex];
  if (recording) return f.cmd;
  waitFor(f.fence);
  for (Garbage& g : f.garbage) {
    destroyImage(g.image);
    for (VkDescriptorSet s : g.sets)
      if (s) freeTexSets.push_back(s);
  }
  f.garbage.clear();
  f.chunk = 0;
  f.used = 0;
  vkResetCommandPool(device, f.pool, 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(f.cmd, &bi);
  recording = true;
  return f.cmd;
}

void stopRendering() {
  if (!rendering) return;
  vkCmdEndRendering(frames[frameIndex].cmd);
  rendering = false;
}

// The raster window of the current target: all of it, or splitView's half of
// the frame.
void setWindow(VkCommandBuffer cmd) {
  const Target& t = *target;
  // The shaders make OpenGL's y-up picture. The frame is flipped by a
  // viewport of negative height; a render target is not, because OpenGL
  // keeps its row 0 at y = -1 too and it is sampled that way.
  const float w = static_cast<float>(t.w), h = static_cast<float>(t.h);
  VkViewport vp{0, 0, w, h, 0.0F, 1.0F};
  VkRect2D clip{{0, 0},
                {static_cast<uint32_t>(t.w), static_cast<uint32_t>(t.h)}};
  if (&t == &mainTarget) {
    vp = {0, h, w, -h, 0.0F, 1.0F};
    if (splitHalf >= 0) {
      const int half = t.h / 2;
      vp.y += static_cast<float>(splitHalf == 0 ? -(t.h / 4) : t.h / 4);
      clip.offset.y = splitHalf == 0 ? 0 : half;
      clip.extent.height =
          static_cast<uint32_t>(splitHalf == 0 ? half : t.h - half);
    }
  }
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &clip);
}

// Opens the current target for drawing, clearing it if that is due.
VkCommandBuffer startRendering() {
  VkCommandBuffer cmd = commands();
  if (rendering) return cmd;
  Target& t = *target;
  moveColor(cmd, t.color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
  // Always a barrier: also orders this pass after the last one that used it.
  transition(cmd, t.depth.image,
             VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
             t.depth.layout, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
  t.depth.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  const VkAttachmentLoadOp load =
      t.pendingClear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
  VkRenderingAttachmentInfo c{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  c.imageView = t.color.view;
  c.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  c.loadOp = load;
  c.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  c.clearValue.color = t.clear;
  VkRenderingAttachmentInfo d = c;
  d.imageView = t.depth.view;
  d.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  d.clearValue.depthStencil = {1.0F, 0};
  t.pendingClear = false;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea.extent = {static_cast<uint32_t>(t.w),
                          static_cast<uint32_t>(t.h)};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &c;
  ri.pDepthAttachment = &d;
  ri.pStencilAttachment = &d;
  vkCmdBeginRendering(cmd, &ri);
  rendering = true;
  setWindow(cmd);
  return cmd;
}

enum class Kind { Bag, Sprite, Full };
enum class Blend { Off, Alpha, Add, Subtract, SpriteAdd };

VkPipeline pipelineFor(Kind kind, Blend blend, bool writeColor) {
  const int key = static_cast<int>(kind) * 100 + static_cast<int>(blend) * 10 +
                  (writeColor ? 1 : 0);
  auto it = pipelines.find(key);
  if (it != pipelines.end()) return it->second;

  VkPipelineShaderStageCreateInfo st[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
  st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  st[0].module = kind == Kind::Bag ? mBagV : kind == Kind::Sprite ? mSpriteV : mFullV;
  st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  st[1].module = kind == Kind::Bag ? mBagF : kind == Kind::Sprite ? mSpriteF : mFullF;
  st[0].pName = st[1].pName = "main";

  VkVertexInputBindingDescription vb[4];
  VkVertexInputAttributeDescription va[4];
  for (uint32_t i = 0; i < 4; i++) {
    vb[i] = {i, 16, VK_VERTEX_INPUT_RATE_VERTEX};
    va[i] = {i, i, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
  }
  VkPipelineVertexInputStateCreateInfo vi{
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vi.vertexBindingDescriptionCount = vi.vertexAttributeDescriptionCount =
      kind == Kind::Bag ? 4 : kind == Kind::Sprite ? 1 : 0;
  vi.pVertexBindingDescriptions = vb;
  vi.pVertexAttributeDescriptions = va;
  VkPipelineInputAssemblyStateCreateInfo ia{
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vs{
      VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vs.viewportCount = vs.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{
      VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0F;
  VkPipelineMultisampleStateCreateInfo ms{
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{
      VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

  // The GS blend each bag asks for (StoreTyraGifTags*Alpha):
  //  additive    Cs * FIX/128 + Cd, subtractive  Cd - Cs * FIX/128,
  //  otherwise   alpha over.
  VkPipelineColorBlendAttachmentState ba{};
  ba.colorWriteMask = writeColor ? 0xF : 0;
  ba.blendEnable = blend != Blend::Off;
  switch (blend) {
    case Blend::Add:
    case Blend::Subtract:
      ba.srcColorBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA;
      ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
      break;
    case Blend::SpriteAdd:
      ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
      break;
    default:
      ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      break;
  }
  ba.colorBlendOp = blend == Blend::Subtract ? VK_BLEND_OP_REVERSE_SUBTRACT
                                             : VK_BLEND_OP_ADD;
  ba.srcAlphaBlendFactor = ba.srcColorBlendFactor;
  ba.dstAlphaBlendFactor = ba.dstColorBlendFactor;
  ba.alphaBlendOp = ba.colorBlendOp;
  VkPipelineColorBlendStateCreateInfo cb{
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &ba;

  const VkDynamicState dyn[] = {
      VK_DYNAMIC_STATE_VIEWPORT,
      VK_DYNAMIC_STATE_SCISSOR,
      VK_DYNAMIC_STATE_BLEND_CONSTANTS,
      VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
      VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
      VK_DYNAMIC_STATE_STENCIL_REFERENCE,
      VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
      VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
      VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
      VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
      VK_DYNAMIC_STATE_STENCIL_OP,
      VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE};
  VkPipelineDynamicStateCreateInfo dy{
      VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  // The stride is dynamic only where there are vertices.
  dy.dynamicStateCount = kind == Kind::Full ? 11 : 12;
  dy.pDynamicStates = dyn;
  VkPipelineRenderingCreateInfo ri{
      VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  ri.colorAttachmentCount = 1;
  ri.pColorAttachmentFormats = &kColorFormat;
  ri.depthAttachmentFormat = ri.stencilAttachmentFormat = depthFormat;
  VkGraphicsPipelineCreateInfo gi{
      VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  gi.pNext = &ri;
  gi.stageCount = 2;
  gi.pStages = st;
  gi.pVertexInputState = &vi;
  gi.pInputAssemblyState = &ia;
  gi.pViewportState = &vs;
  gi.pRasterizationState = &rs;
  gi.pMultisampleState = &ms;
  gi.pDepthStencilState = &ds;
  gi.pColorBlendState = &cb;
  gi.pDynamicState = &dy;
  gi.layout = pipeLayout;
  VkPipeline p;
  check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gi, nullptr, &p),
        "pipeline");
  pipelines[key] = p;
  return p;
}

struct Stencil {
  bool on = false;
  uint32_t write = 0, compare = 0xFF, ref = 0;
  VkCompareOp func = VK_COMPARE_OP_ALWAYS;
  VkStencilOp pass = VK_STENCIL_OP_KEEP;
};

void setState(VkCommandBuffer cmd, bool strip, bool depthTest, bool depthWrite,
              const Stencil& s, float blendAlpha) {
  vkCmdSetPrimitiveTopology(cmd, strip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP
                                       : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
  vkCmdSetDepthTestEnable(cmd, depthTest);
  // As in OpenGL, no depth test also means no depth write.
  vkCmdSetDepthWriteEnable(cmd, depthTest && depthWrite);
  vkCmdSetStencilTestEnable(cmd, s.on);
  const VkStencilFaceFlags both = VK_STENCIL_FACE_FRONT_AND_BACK;
  vkCmdSetStencilOp(cmd, both, VK_STENCIL_OP_KEEP, s.pass, VK_STENCIL_OP_KEEP,
                    s.func);
  vkCmdSetStencilCompareMask(cmd, both, s.compare);
  vkCmdSetStencilWriteMask(cmd, both, s.write);
  vkCmdSetStencilReference(cmd, both, s.ref);
  const float bc[4] = {0.0F, 0.0F, 0.0F, blendAlpha};
  vkCmdSetBlendConstants(cmd, bc);
}

void stencilPass(const Stencil& s) {
  VkCommandBuffer cmd = startRendering();
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipelineFor(Kind::Full, Blend::Off, false));
  setState(cmd, false, false, false, s, 0.0F);
  vkCmdDraw(cmd, 3, 1, 0, 0);
}
// A masked stencil clear (vkCmdClearAttachments ignores the write mask).
void clearStencil(uint32_t mask) {
  Stencil s;
  s.on = true;
  s.write = mask;
  s.pass = VK_STENCIL_OP_ZERO;
  stencilPass(s);
}

// Copies the last finished frame to the CPU as RGBA, top row first; or an
// image like it that is ready to copy from.
std::vector<unsigned char> readMain(VkImage other = VK_NULL_HANDLE) {
  const VkDeviceSize size =
      static_cast<VkDeviceSize>(mainTarget.w) * mainTarget.h * 4;
  VkBuffer buffer;
  VkDeviceMemory memory;
  void* map;
  makeBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &buffer, &memory, &map);
  vkDeviceWaitIdle(device);
  runNow([&](VkCommandBuffer cmd) {
    moveColor(cmd, mainTarget.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {static_cast<uint32_t>(mainTarget.w),
                     static_cast<uint32_t>(mainTarget.h), 1};
    vkCmdCopyImageToBuffer(cmd, other ? other : mainTarget.color.image,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &c);
  });
  std::vector<unsigned char> px(size);
  std::memcpy(px.data(), map, size);
  vkDestroyBuffer(device, buffer, nullptr);
  vkFreeMemory(device, memory, nullptr);
  return px;
}

void writeScreenshot(VkImage before = VK_NULL_HANDLE) {
  const auto px = readMain(before);
  std::string name = screenshotPath;
  if (const auto at = name.find('%'); at != std::string::npos) {
    char number[24];
    std::snprintf(number, sizeof number, before ? "%05d-before" : "%05d", static_cast<int>(frameNo));
    name = name.substr(0, at) + number + name.substr(at + 1);
  }
  stbi_write_png(name.c_str(), mainTarget.w, mainTarget.h, 4,
                 px.data(), mainTarget.w * 4);
  std::printf("TyraX PC: screenshot %s (%dx%d, frame %d)\n",
              name.c_str(), mainTarget.w, mainTarget.h, frameNo);
}

void resizeIfNeeded() {
  int w = hiddenW, h = hiddenH;
  if (!hidden) glfwGetFramebufferSize(gWindow, &w, &h);
  if (w <= 0 || h <= 0 || (w == mainTarget.w && h == mainTarget.h)) return;
  vkDeviceWaitIdle(device);
  destroyImage(mainTarget.color);
  destroyImage(mainTarget.depth);
  makeTarget(mainTarget, w, h);
  if (!hidden) makeSwapchain();
}

// A covered or minimised window gets no new images from some desktops: that
// picture is then drawn without being shown, and the program goes on.
constexpr uint64_t kScreenWait = 2'000'000'000ULL;

void submitFrame() {
  Frame& f = frames[frameIndex];
  startRendering();  // a frame with nothing in it still gets its clear
  stopRendering();
  VkImage before = VK_NULL_HANDLE;
  const bool asked = makeBefore != nullptr;
  if (asked) {
    moveColor(f.cmd, mainTarget.color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    before = std::exchange(makeBefore, nullptr)(f.cmd, mainTarget.color.view);
  }
  moveColor(f.cmd, mainTarget.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  screenChanged |= std::exchange(doubled, asked) != asked;
  if (std::exchange(screenChanged, false) && swapchain) {
    vkDeviceWaitIdle(device);
    makeSwapchain();
  }
  // What goes to the screen, in this order: the made-up picture, the frame.
  const VkImage from[2] = {before ? before : mainTarget.color.image, mainTarget.color.image};
  const uint32_t want = before ? 2 : 1;
  uint32_t image[2] = {0, 0}, shown = 0;
  while (shown < want && swapchain && swapExtent.width && swapExtent.height) {
    const Waits counts;
    VkResult r = vkAcquireNextImageKHR(device, swapchain, kScreenWait,
                                       f.acquired[shown], VK_NULL_HANDLE, &image[shown]);
    if (r == VK_ERROR_OUT_OF_DATE_KHR && !shown) {
      vkDeviceWaitIdle(device);
      makeSwapchain();
      if (swapExtent.width && swapExtent.height)
        r = vkAcquireNextImageKHR(device, swapchain, kScreenWait, f.acquired[shown],
                                  VK_NULL_HANDLE, &image[shown]);
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) break;
    shown++;
  }
  for (uint32_t k = 0; k < shown; k++) {
    transition(f.cmd, swapImages[image[k]], VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageBlit b{};
    b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    b.srcOffsets[1] = {mainTarget.w, mainTarget.h, 1};
    b.dstOffsets[1] = {static_cast<int>(swapExtent.width),
                       static_cast<int>(swapExtent.height), 1};
    vkCmdBlitImage(f.cmd, from[want - shown + k],  // room for one only: the frame
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, swapImages[image[k]],
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b,
                   VK_FILTER_LINEAR);
    transition(f.cmd, swapImages[image[k]], VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  }
  check(vkEndCommandBuffer(f.cmd), "vkEndCommandBuffer");
  recording = false;
  vkResetFences(device, 1, &f.fence);
  const VkPipelineStageFlags stage[2] = {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
  const VkSemaphore ready[2] = {shown > 0 ? presentReady[image[0]] : VK_NULL_HANDLE,
                                shown > 1 ? presentReady[image[1]] : VK_NULL_HANDLE};
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &f.cmd;
  si.waitSemaphoreCount = si.signalSemaphoreCount = shown;
  si.pWaitSemaphores = f.acquired;
  si.pWaitDstStageMask = stage;
  si.pSignalSemaphores = ready;
  check(vkQueueSubmit(queue, 1, &si, f.fence), "vkQueueSubmit");
  bool renew = false;
  for (uint32_t k = 0; k < shown; k++) {
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &ready[k];
    pi.swapchainCount = 1;
    pi.pSwapchains = &swapchain;
    pi.pImageIndices = &image[k];
    const VkResult r = [&] {
      const Waits counts;
      return vkQueuePresentKHR(queue, &pi);
    }();
    // "Suboptimal" may stay so, on a rotated or scaled screen: only a new size
    // is worth a new set of images.
    int w = 0, h = 0;
    glfwGetFramebufferSize(gWindow, &w, &h);
    if (r == VK_ERROR_OUT_OF_DATE_KHR ||
        (r == VK_SUBOPTIMAL_KHR && (w != static_cast<int>(swapExtent.width) || h != static_cast<int>(swapExtent.height))))
      renew = true;
    else if (r != VK_SUBOPTIMAL_KHR)
      check(r, "vkQueuePresentKHR");
  }
  if (renew) {
    vkDeviceWaitIdle(device);
    makeSwapchain();
  }
  // The made-up pictures of a series of screenshots: p00012-before.png.
  if (before && screenshotFrame >= 0 && frameNo <= screenshotFrame && screenshotPath.find('%') != std::string::npos) writeScreenshot(before);
  frameIndex = (frameIndex + 1) % kFrames;
  mainShown = true;
}

[[noreturn]] void quit() {
  stopNow(0);
}

}  // namespace

GLFWwindow* window() { return gWindow; }
void keepEscape() { escapeKept = true; }

void frameRate(float most, Screen how) {
  screenChanged |= how != screenWay;
  rateAsked = std::max(0.0F, most), screenWay = how;
}
float frameRate() {
  float screen = 60;
  // The one the window's middle is on.
  int x = 0, y = 0, w = 0, h = 0, n = 0;
  glfwGetWindowPos(gWindow, &x, &y);
  glfwGetWindowSize(gWindow, &w, &h);
  GLFWmonitor** all = glfwGetMonitors(&n);
  for (int k = 0; k < n; k++) {
    int mx = 0, my = 0;
    glfwGetMonitorPos(all[k], &mx, &my);
    const GLFWvidmode* m = glfwGetVideoMode(all[k]);
    if (!m || m->refreshRate < 20) continue;
    if (k == 0) screen = static_cast<float>(m->refreshRate);
    if (x + w / 2 >= mx && x + w / 2 < mx + m->width && y + h / 2 >= my && y + h / 2 < my + m->height) {
      screen = static_cast<float>(m->refreshRate);
      break;
    }
  }
  if (screenWay == Screen::Adaptive) screen -= screen * screen / 3600;  // 120 -> 116, 60 -> 59
  if (doubled) screen /= 2;  // every second picture is made up
  return rateAsked <= 0 ? screen : screenWay == Screen::Adaptive || doubled ? std::min(rateAsked, screen) : rateAsked;
}
float waited() { return static_cast<float>(waitedLast); }

void hiddenSize(int w, int h) { hiddenW = w, hiddenH = h; }

void grabFrame(unsigned char* rgba) {
  // Memory the processor reads quickly, kept between frames; plain
  // host-visible memory can be very slow to read back.
  static VkBuffer buffer = VK_NULL_HANDLE;
  static VkDeviceMemory memory = VK_NULL_HANDLE;
  static void* map = nullptr;
  static VkDeviceSize room = 0;
  const VkDeviceSize size =
      static_cast<VkDeviceSize>(mainTarget.w) * mainTarget.h * 4;
  vkDeviceWaitIdle(device);
  if (size > room) {
    if (buffer) vkDestroyBuffer(device, buffer, nullptr);
    if (memory) vkFreeMemory(device, memory, nullptr);
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = room = size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    check(vkCreateBuffer(device, &bi, nullptr, &buffer), "vkCreateBuffer");
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buffer, &req);
    VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                 VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
      const auto best = want | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
      if ((req.memoryTypeBits & (1u << i)) &&
          (memProps.memoryTypes[i].propertyFlags & best) == best) {
        want = best;
        break;
      }
    }
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memoryType(req.memoryTypeBits, want);
    check(vkAllocateMemory(device, &ai, nullptr, &memory), "buffer memory");
    vkBindBufferMemory(device, buffer, memory, 0);
    check(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &map), "vkMapMemory");
  }
  runNow([&](VkCommandBuffer cmd) {
    moveColor(cmd, mainTarget.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {static_cast<uint32_t>(mainTarget.w),
                     static_cast<uint32_t>(mainTarget.h), 1};
    vkCmdCopyImageToBuffer(cmd, mainTarget.color.image,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &c);
  });
  std::memcpy(rgba, map, size);
}

float initWindow(RendererCore* core) {
  if (!tyraPcHardwareShadow) return 1.0F;
  rasterW = static_cast<int>(core->getSettings().getWidth());
  rasterH = static_cast<int>(core->getSettings().getHeight());
  if (gWindow) return windowAspect();
  soakMarkGlBegin();  // pc_soak.cpp: the window's memory is not the game's
  std::setvbuf(stdout, nullptr, _IOLBF, 1 << 12);  // a log is complete up to the end
  watch();
  if (envInt("TYRA_PC_X11", 0) != 0) glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
  doing("opening the window");
  if (!glfwInit()) die("glfwInit failed");
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  int w = envInt("TYRA_PC_WIDTH", 1280);
  int h = envInt("TYRA_PC_HEIGHT", 720);
  GLFWmonitor* monitor = nullptr;
  if (envInt("TYRA_PC_FULLSCREEN", 0) != 0) {
    monitor = glfwGetPrimaryMonitor();
    if (const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr) {
      w = mode->width;
      h = mode->height;
    }
  }
  hidden = envInt("TYRA_PC_HIDDEN", 0) != 0;
  if (hidden) {
    hiddenW = w, hiddenH = h;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  }
  const char* title = std::getenv("TYRA_PC_TITLE");
  gWindow = glfwCreateWindow(w, h, title && *title ? title : "TyraX Omni (PC)",
                             monitor, nullptr);
  if (!gWindow) die("could not open a window");
  doing("waking the graphics card");
  openDevice();
  doing("making the screen's pictures");
  makeFixedObjects();
  resizeIfNeeded();  // makes the frame's images and the swapchain
  soakMarkGlEnd();
  if (const char* s = std::getenv("TYRA_PC_SCREENSHOT")) {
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

void splitView(int half) {
  Vif1Queue::beforeForeignWork();  // recorded draws belong to the last half
  splitHalf = half;
  if (rendering) setWindow(frames[frameIndex].cmd);
}

void beginFrame(RendererCore*, const Color& clear) {
  splitHalf = -1;
  stopRendering();
  if (!recording) resizeIfNeeded();
  target = &mainTarget;
  mainTarget.pendingClear = true;
  mainTarget.clear = {
      {clear.r / 255.0F, clear.g / 255.0F, clear.b / 255.0F, 1.0F}};
}

void beginTarget(Texture* texture, unsigned int address,
                 unsigned int shownAddress, int size, const Color& clear,
                 bool doClear) {
  Vif1Queue::beforeForeignWork();  // pending draws belong to the frame
  stopRendering();
  Target& t = renderTargets[address];
  if (!t.color.image || t.w != size) {
    if (t.color.image) {
      Garbage g;
      g.image = t.color;
      std::copy(std::begin(t.sets), std::end(t.sets), g.sets);
      commands();
      frames[frameIndex].garbage.push_back(g);
      frames[frameIndex].garbage.push_back({t.depth, {}});
      t = Target{};
    }
    makeTarget(t, size, size);
  }
  if (texture) shownTargets[texture] = shownAddress;
  target = &t;
  if (doClear) {
    // Alpha as the GS stores it, 128 = opaque.
    const float alpha = clear.a >= 128.0F ? 1.0F : clear.a / 128.0F;
    t.pendingClear = true;
    t.clear = {{clear.r / 255.0F, clear.g / 255.0F, clear.b / 255.0F, alpha}};
    startRendering();  // even if nothing is drawn, it must come out cleared
  }
}

void endTarget() {
  Vif1Queue::beforeForeignWork();  // the target's draws land in the target
  stopRendering();
  target = &mainTarget;
}

void showTarget(Texture* texture, unsigned int shownAddress) {
  if (texture) shownTargets[texture] = shownAddress;
}

void endFrame(RendererCore* core) {
  Vif1Queue::beforeForeignWork();  // nothing recorded is lost
  overlay().drawScene(core);
  if (overlay().draw) overlay().draw(core);
  overlay().next();
  frameNo++;
  lastSign = sinceStart();
  soakFrame();  // pc_soak.cpp: watchdog tick, per-minute summary
  submitFrame();
  // A name with a % in it, p%.png, is every picture up to that one.
  if (screenshotFrame >= 0 && frameNo < screenshotFrame && screenshotPath.find('%') != std::string::npos) writeScreenshot();
  if (frameNo == screenshotFrame) {
    writeScreenshot();
    quit();
  }
  glfwPollEvents();
  // Esc quits: a full-screen PC window has no close button.
  if (glfwWindowShouldClose(gWindow) ||
      (!escapeKept && !overlay().typing && glfwGetKey(gWindow, GLFW_KEY_ESCAPE) == GLFW_PRESS))
    quit();
  // 60 Hz like an NTSC PS2, unless the game asked otherwise; a game's own timing
  // assumes this rate. At the screen's own rate the screen itself keeps time.
  static float rate = 60;
  if (rateAsked == 60 && screenWay != Pc::Screen::Adaptive && !doubled) rate = 60;
  else if (frameNo % 60 == 1) rate = Pc::frameRate();  // the window may change screens
  const bool screenKeeps = (rateAsked <= 0 || (doubled && rate < rateAsked)) && swapchain && (doubled ? screenWay != Pc::Screen::Adaptive : screenWay == Pc::Screen::Steady || screenWay == Pc::Screen::Late);
  nextFrame += std::chrono::nanoseconds(screenKeeps ? 0 : static_cast<int64_t>(1e9 / rate));
  const auto now = std::chrono::steady_clock::now();
  if (nextFrame > now) {
    const Waits counts;
    std::this_thread::sleep_until(nextFrame);
  } else {
    nextFrame = now;
  }
  waitedLast = std::exchange(waiting, 0);
}

namespace {

// The PS2 pixel formats as plain RGBA8 (GS alpha 128 = opaque becomes 255);
// the same conversion as pc_platform.cpp.
std::vector<unsigned char> toRgba(const Texture* tex) {
  const TextureData* d = tex->core;
  const int count = d->width * d->height;
  std::vector<unsigned char> out(static_cast<size_t>(count) * 4, 255);
  auto alpha = [](unsigned char a) -> unsigned char {
    return a >= 128 ? 255 : static_cast<unsigned char>(a * 2);
  };
  const unsigned char* src = d->data;
  const unsigned char* clut = tex->clut ? tex->clut->data : nullptr;
  for (int i = 0; i < count; i++) {
    unsigned char* o = &out[static_cast<size_t>(i) * 4];
    if (d->bpp == bpp32) {
      std::memcpy(o, src + i * 4, 3);
      o[3] = alpha(src[i * 4 + 3]);
    } else if (d->bpp == bpp24) {
      std::memcpy(o, src + i * 3, 3);
    } else if (d->bpp == bpp8 || d->bpp == bpp4) {
      int index = d->bpp == bpp8 ? src[i]
                                 : ((i & 1) ? src[i / 2] >> 4 : src[i / 2] & 15);
      // 8-bit CLUTs are in the GS's CSM1 order: within every 32 entries the
      // second and third groups of 8 are swapped.
      if (d->bpp == bpp8 && (index & 0x18) == 0x08)
        index += 8;
      else if (d->bpp == bpp8 && (index & 0x18) == 0x10)
        index -= 8;
      if (clut) {
        std::memcpy(o, clut + index * 4, 3);
        o[3] = alpha(clut[index * 4 + 3]);
      }
    }
  }
  return out;
}

// The descriptor to sample `tex` with. May pause rendering (a render target
// has to be finished before it is read), so call it before startRendering.
VkDescriptorSet bindable(Texture* tex) {
  const texwrap_t* w = tex->getWrapSettings();
  auto clamps = [](unsigned char m) { return m == Clamp || m == RegionClamp; };
  const int s = (clamps(w->horizontal) ? 1 : 0) | (clamps(w->vertical) ? 2 : 0);
  auto shown = shownTargets.find(tex);
  if (shown != shownTargets.end()) {
    auto t = renderTargets.find(shown->second);
    // A target cannot be read while it is drawn into.
    if (t != renderTargets.end() && t->second.color.image &&
        &t->second != target) {
      Image& im = t->second.color;
      if (im.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        stopRendering();
        moveColor(commands(), im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      }
      if (!t->second.sets[s]) t->second.sets[s] = textureSet(im.view, s);
      return t->second.sets[s];
    }
  }
  if (!tex->core || !tex->core->data) {
    if (!whiteTexture.sets[s])
      whiteTexture.sets[s] = textureSet(whiteTexture.image.view, s);
    return whiteTexture.sets[s];
  }
  auto it = textures.find(tex);
  if (it == textures.end()) {
    it = textures.emplace(tex, TextureCopy{}).first;
    const auto rgba = toRgba(tex);
    uploadTexture(it->second, tex->core->width, tex->core->height, rgba.data());
  }
  if (!it->second.sets[s])
    it->second.sets[s] = textureSet(it->second.image.view, s);
  return it->second.sets[s];
}

// The shadow mask on the stencil buffer (RendererCoreAlphaMask on the GS):
// bit 7 = the framebuffer alpha's mask bit (1 = shadow), bits 0-6 = the
// count target.
enum class MaskMode { Colour, Convex, Count };
MaskMode maskMode = MaskMode::Colour;

Stencil maskState(const StaPipBag* bag) {
  const PipelineInfoBag* info = bag->info;
  Stencil s;
  if (maskMode == MaskMode::Convex) {
    // Camera-front faces carry alpha 0x80 (set the bit), back faces 0.
    float a = 128.0F;
    if (bag->color && bag->color->single) a = bag->color->single->a;
    else if (bag->color && bag->color->many) a = bag->color->many[0].a;
    s.on = true;
    s.write = 0x80;
    s.ref = a >= 64.0F ? 0x80 : 0;
    s.pass = VK_STENCIL_OP_REPLACE;
  } else if (maskMode == MaskMode::Count) {
    // Front faces add (additiveBlendFix), back faces subtract.
    s.on = true;
    s.write = 0x7F;
    s.pass = info && info->subtractiveBlendFix != 0
                 ? VK_STENCIL_OP_DECREMENT_AND_WRAP
                 : VK_STENCIL_OP_INCREMENT_AND_WRAP;
  } else if (info && info->dateLit) {
    // TEST.DATE: draw only where the mask bit is 0 (no shadow).
    s.on = true;
    s.compare = 0x80;
    s.func = VK_COMPARE_OP_EQUAL;
  }
  return s;
}

}  // namespace

void alphaMask(AlphaMaskStep step) {
  // The scene recorded so far is drawn before the mask brackets.
  Vif1Queue::beforeForeignWork();
  switch (step) {
    case AlphaMaskStep::Begin:
      clearStencil(0x80);
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::MaskClear:
      clearStencil(0x80);
      break;
    case AlphaMaskStep::BeginKeep:
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::CountBegin:
      clearStencil(0x7F);
      maskMode = MaskMode::Count;
      break;
    case AlphaMaskStep::CountResolve: {
      // count != 0 -> set the mask bit (an OR, like the GS resolve sprite).
      Stencil s;
      s.on = true;
      s.write = 0x80;
      s.compare = 0x7F;
      s.ref = 0x80;
      s.func = VK_COMPARE_OP_NOT_EQUAL;
      s.pass = VK_STENCIL_OP_REPLACE;
      stencilPass(s);
      maskMode = MaskMode::Colour;
      break;
    }
    case AlphaMaskStep::End:
    case AlphaMaskStep::CountAbort:
      maskMode = MaskMode::Colour;
      break;
  }
}

void drawStaticBag(RendererCore* core, const StaPipBag* bag,
                   const RendererCoreSpotLight* const* lights,
                   unsigned int lightCount) {
  static Platform::BillboardExpander billboards;
  bag = billboards.expand(bag);
  if (!bag || bag->count == 0 || !bag->vertices) return;
  if (target == &mainTarget) overlay().drew();

  const bool textured =
      bag->texture && bag->texture->coordinates && bag->texture->texture;
  VkDescriptorSet texSet;
  if (textured) {
    texSet = bindable(bag->texture->texture);
  } else {
    if (!whiteTexture.sets[0])
      whiteTexture.sets[0] = textureSet(whiteTexture.image.view, 0);
    texSet = whiteTexture.sets[0];
  }
  VkCommandBuffer cmd = startRendering();

  BagBlock b;
  std::memset(&b, 0, sizeof(b));
  const auto& settings = core->getSettings();
  // As pc_platform.cpp: a wider window shows more at the sides, unstretched.
  b.scale[0] = settings.getProjectionScale() / settings.getRasterWidthF() *
               settings.getWindowAspect() / windowAspect();
  b.scale[1] = -settings.getProjectionScale() / settings.getRasterHeightF();
  if (target != &mainTarget)
    b.scale[0] = b.scale[1] =
        settings.getProjectionScale() / static_cast<float>(target->w);
  std::memcpy(b.viewProj, core->renderer3D.getViewProj().data, 64);
  static const M4x4 identity = M4x4::Identity;
  const M4x4* model =
      bag->info && bag->info->model ? bag->info->model : &identity;
  std::memcpy(b.model, model->data, 64);

  VkBuffer buffers[4] = {zeroBuffer, zeroBuffer, zeroBuffer, zeroBuffer};
  VkDeviceSize offsets[4] = {0, 0, 0, 0}, strides[4] = {0, 0, 0, 0};
  auto stream = [&](int i, const void* data) {
    const VkDeviceSize size = static_cast<VkDeviceSize>(bag->count) * 16;
    const Slice s = allocate(size, 16);
    std::memcpy(s.map, data, size);
    buffers[i] = s.buffer;
    offsets[i] = s.offset;
    strides[i] = 16;
  };
  stream(0, bag->vertices);

  if (bag->color && bag->color->many) {
    stream(1, bag->color->many);
  } else {
    const Color c = bag->color && bag->color->single
                        ? *bag->color->single
                        : Color(128.0F, 128.0F, 128.0F, 128.0F);
    b.singleColor[0] = c.r;
    b.singleColor[1] = c.g;
    b.singleColor[2] = c.b;
    b.singleColor[3] = c.a;
    b.flags[1] = 1;
  }
  if (textured) {
    stream(2, bag->texture->coordinates);
    b.flags2[0] = 1;
    if (bag->texture->coordinatesAreNormals) {
      b.flags[2] = 1;
      std::memcpy(b.envRight, bag->texture->envRight.xyzw, 16);
      std::memcpy(b.envUp, bag->texture->envUp.xyzw, 16);
    }
  }
  if (bag->lighting && bag->lighting->normals && bag->lighting->dirLights) {
    stream(3, bag->lighting->normals);
    Vec4* dirs = bag->lighting->dirLights->getLightDirections();
    Vec4* cols = bag->lighting->dirLights->getLightColors();
    for (int i = 0; i < 3; i++) std::memcpy(b.lightDirs + i * 4, dirs[i].xyzw, 16);
    for (int i = 0; i < 4; i++) std::memcpy(b.lightCols + i * 4, cols[i].xyzw, 16);
    b.lightCols[15] = bag->lighting->dirLights->signedSH ? -1.0F : 0.0F;
    b.flags[0] = 1;
  }

  // Dynamic lights, in world space; the constants of pc_platform.cpp.
  int n = 0;
  for (unsigned int i = 0; i < lightCount && n < 5; i++) {
    const RendererCoreSpotLight& l = *lights[i];
    if (!l.enabled || l.range <= 0.0F) continue;
    const float range2 = l.range * l.range;
    float* o = b.spot + n * 12;
    o[0] = l.position.x;
    o[1] = l.position.y;
    o[2] = l.position.z;
    if (l.point) {
      o[3] = 1.0e4F / range2;
      o[7] = -1.0F;
    } else {
      const float cos2 = l.cosCutoff * l.cosCutoff;
      constexpr float kFullBrightAt = 0.18F;
      const float coneBase =
          range2 * kFullBrightAt * kFullBrightAt * (1.0F - cos2);
      o[3] = coneBase > 1e-10F ? l.softness / coneBase : 0.0F;
      o[4] = l.direction.x;
      o[5] = l.direction.y;
      o[6] = l.direction.z;
      o[7] = cos2;
    }
    o[8] = l.color.r;
    o[9] = l.color.g;
    o[10] = l.color.b;
    o[11] = 1.0F / range2;
    n++;
  }
  b.flags[3] = n;

  const auto& fog = core->fog;
  const bool fogged = fog.enabled && !(bag->info && bag->info->fogDisabled);
  b.fog[0] = fogged ? fog.scale : 0.0F;
  b.fog[1] = fogged ? fog.offset : -1.0F;
  b.fogColor[0] = fog.color.r / 255.0F;
  b.fogColor[1] = fog.color.g / 255.0F;
  b.fogColor[2] = fog.color.b / 255.0F;

  const auto zType = bag->info ? bag->info->zTestType : PipelineZTest_Standard;
  b.flags2[1] = zType == PipelineZTest_Standard ? 1 : 0;

  const u8 addFix = bag->info ? bag->info->additiveBlendFix : 0;
  const u8 subFix = bag->info ? bag->info->subtractiveBlendFix : 0;
  Blend blend = Blend::Off;
  if (addFix || subFix)
    blend = addFix ? Blend::Add : Blend::Subtract;
  else if (!bag->info || bag->info->blendingEnabled)
    blend = Blend::Alpha;

  const Slice ubo =
      allocate(sizeof(b), limits.minUniformBufferOffsetAlignment);
  std::memcpy(ubo.map, &b, sizeof(b));
  const uint32_t dynamicOffset = static_cast<uint32_t>(ubo.offset);
  const VkDescriptorSet sets[2] = {ubo.uboSet, texSet};
  vkCmdBindPipeline(
      cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
      pipelineFor(Kind::Bag, blend, maskMode == MaskMode::Colour));
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout, 0,
                          2, sets, 1, &dynamicOffset);
  vkCmdBindVertexBuffers2(cmd, 0, 4, buffers, offsets, nullptr, strides);
  setState(cmd, bag->stripped, zType != PipelineZTest_AllPass,
           zType != PipelineZTest_TestOnly, maskState(bag),
           (addFix ? addFix : subFix) / 128.0F);
  // Each run of packageSize is a strip of its own, as in pc_platform.cpp.
  const u32 run = bag->stripped && bag->packageSize ? bag->packageSize : bag->count;
  for (u32 at = 0; at < bag->count; at += run)
    vkCmdDraw(cmd, std::min<u32>(run, bag->count - at), 1, at, 0);
}

void forgetTexture(const Texture* texture) {
  auto it = textures.find(texture);
  if (it != textures.end()) {
    // Draws already recorded, or still on the GPU, may use it: it goes when
    // this frame's slot comes round again.
    commands();
    Garbage g;
    g.image = it->second.image;
    std::copy(std::begin(it->second.sets), std::end(it->second.sets), g.sets);
    frames[frameIndex].garbage.push_back(g);
    textures.erase(it);
  }
  shownTargets.erase(texture);
}

namespace Vk {
VkDevice device() { return Pc::device; }
VkPhysicalDevice physicalDevice() { return gpu; }
uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want) {
  return Pc::memoryType(bits, want);
}
void makeHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                    VkBuffer* buffer, VkDeviceMemory* memory, void** map) {
  makeBuffer(size, usage, buffer, memory, map);
}
void runNow(const std::function<void(VkCommandBuffer)>& record) {
  Pc::runNow(record);
}
VkCommandBuffer outsidePass() {
  VkCommandBuffer cmd = commands();
  stopRendering();
  return cmd;
}
VkCommandBuffer framePass() {
  if (target != &mainTarget) {
    stopRendering();
    target = &mainTarget;
  }
  return startRendering();
}
VkFormat frameColorFormat() { return kColorFormat; }
VkFormat frameDepthFormat() { return depthFormat; }
void frameSize(int* w, int* h) {
  *w = mainTarget.w;
  *h = mainTarget.h;
}
void copyFrame(VkImage to) {
  VkCommandBuffer cmd = outsidePass();
  moveColor(cmd, mainTarget.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  transition(cmd, to, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkImageCopy c{};
  c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.extent = {static_cast<uint32_t>(mainTarget.w), static_cast<uint32_t>(mainTarget.h), 1};
  vkCmdCopyImage(cmd, mainTarget.color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
  transition(cmd, to, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
void showBefore(std::function<VkImage(VkCommandBuffer, VkImageView)> make) { makeBefore = std::move(make); }
int frameSlot() {
  commands();  // waits until the GPU is done with this slot
  return frameIndex;
}
static_assert(kFrameSlots == kFrames);
}  // namespace Vk

// Post effects: not drawn on PC yet, as in pc_platform.cpp.
void postFx(RendererCore*, const RendererCorePostFx&, int) {}

void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture) {
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  if (target == &mainTarget && maskMode == MaskMode::Colour) overlay().drawScene(core);
  const VkDescriptorSet texSet = bindable(texture);
  VkCommandBuffer cmd = startRendering();
  const auto& settings = core->getSettings();
  const float texW = static_cast<float>(texture->getWidth());
  const float texH = static_cast<float>(texture->getHeight());
  // The same rectangle RendererCore2D::render builds for the GS.
  const float sizeX = sprite.mode == MODE_REPEAT ? sprite.size.x : texW;
  const float sizeY = sprite.mode == MODE_REPEAT ? sprite.size.y : texH;
  float s0 = sprite.offset.x, s1 = sizeX + sprite.offset.x;
  float t0 = sprite.offset.y, t1 = sizeY + sprite.offset.y;
  if (sprite.flipHorizontal) std::swap(s0, s1);
  if (sprite.flipVertical) std::swap(t0, t1);
  s0 /= texW; s1 /= texW; t0 /= texH; t1 /= texH;
  const float x0 = sprite.position.x, y0 = sprite.position.y;
  const float x1 = x0 + (sprite.drawSize.x > 0.0F
                             ? sprite.drawSize.x
                             : sprite.size.x * sprite.scale);
  const float y1 = y0 + (sprite.drawSize.y > 0.0F
                             ? sprite.drawSize.y
                             : sprite.size.y * sprite.scale);
  const float quad[6][4] = {{x0, y0, s0, t0}, {x1, y0, s1, t0},
                            {x0, y1, s0, t1}, {x1, y0, s1, t0},
                            {x1, y1, s1, t1}, {x0, y1, s0, t1}};
  const Slice v = allocate(sizeof(quad), 16);
  std::memcpy(v.map, quad, sizeof(quad));
  const float push[8] = {settings.getWidth(),     settings.getHeight(), 0, 0,
                         sprite.color.r / 255.0F, sprite.color.g / 255.0F,
                         sprite.color.b / 255.0F, sprite.color.a / 255.0F};
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipelineFor(Kind::Sprite,
                                sprite.additive ? Blend::SpriteAdd : Blend::Alpha,
                                true));
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout, 1,
                          1, &texSet, 0, nullptr);
  vkCmdPushConstants(cmd, pipeLayout,
                     VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                     0, sizeof(push), push);
  const VkDeviceSize stride = 16;
  vkCmdBindVertexBuffers2(cmd, 0, 1, &v.buffer, &v.offset, nullptr, &stride);
  setState(cmd, false, false, false, Stencil{}, 0.0F);
  vkCmdDraw(cmd, 6, 1, 0, 0);
}

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

// The devkit's VRAM readback (libdebug ps2_screenshot): the last frame shown,
// sampled down to the PS2 frame buffer's size (docs/pc-target.md, "PC and PS2
// side by side"). It is read from the frame's own image, so ask between
// endFrame and the next frame's drawing.
int ps2_screenshot(void* pTemp, unsigned int, unsigned int x, unsigned int y,
                   unsigned int width, unsigned int height, unsigned int psm) {
  using namespace Tyra::Platform::Pc;
  static std::vector<unsigned char> shown;
  static int shownFrame = -1;
  if (!gWindow || !pTemp || !mainShown) return 0;
  if (shownFrame != frameNo) {
    if (recording && rendering) return 0;
    shown = readMain();
    shownFrame = frameNo;
  }
  const int shownW = mainTarget.w, shownH = mainTarget.h;
  if (shown.size() != static_cast<size_t>(shownW) * shownH * 4) return 0;
  unsigned char* out = static_cast<unsigned char*>(pTemp);
  for (unsigned int r = 0; r < height; ++r) {
    const int wy = std::min(static_cast<int>(y + r) * shownH /
                                (rasterH > 0 ? rasterH : 1),
                            shownH - 1);
    for (unsigned int c = 0; c < width; ++c) {
      const int wx = std::min(static_cast<int>(x + c) * shownW /
                                  (rasterW > 0 ? rasterW : 1),
                              shownW - 1);
      const unsigned char* p = &shown[(static_cast<size_t>(wy) * shownW + wx) * 4];
      if (psm == 2) {  // PSMCT16
        const unsigned short v = static_cast<unsigned short>(
            (p[0] >> 3) | ((p[1] >> 3) << 5) | ((p[2] >> 3) << 10) | 0x8000);
        std::memcpy(out, &v, 2);
        out += 2;
      } else if (psm == 1) {  // PSMCT24
        std::memcpy(out, p, 3);
        out += 3;
      } else {  // PSMCT32, alpha 0x80 = the scene's neutral alpha
        std::memcpy(out, p, 3);
        out[3] = 0x80;
        out += 4;
      }
    }
  }
  return 1;
}
