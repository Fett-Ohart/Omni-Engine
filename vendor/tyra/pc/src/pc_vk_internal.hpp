/*
# TyraX PC target - what the Vulkan backend (pc_platform_vk.cpp) lends to the
# modern draw path (pc_modern_vk.cpp).
# Licensed under Apache License 2.0
*/
#pragma once

#include <vulkan/vulkan.h>

#include <functional>

namespace Tyra {
namespace Platform {
namespace Pc {
namespace Vk {

VkDevice device();
VkPhysicalDevice physicalDevice();
uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want);
void makeHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                    VkBuffer* buffer, VkDeviceMemory* memory, void** map);
/** Runs commands at once and waits for them (uploads). */
void runNow(const std::function<void(VkCommandBuffer)>& record);
/** This frame's command buffer, with no render pass open. */
VkCommandBuffer outsidePass();
/** Opens the frame's own image (R8G8B8A8, single-sampled) for drawing. */
VkCommandBuffer framePass();
VkFormat frameColorFormat();
VkFormat frameDepthFormat();
void frameSize(int* w, int* h);
/** 0 .. frameSlots() - 1: which copy of per-frame memory is free to write. */
int frameSlot();
constexpr int kFrameSlots = 2;

}  // namespace Vk
}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra
