/*
 * What the driver made of the shaders, kept in a file (keepShaders): the next
 * start needn't make it again. Another card or driver begins anew, and so does
 * whoever finds the file broken. Part of pc_modern_vk.cpp.
 * Licensed under Apache License 2.0
 */
#pragma once

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <string>
#include <vector>

#include "pc_vk_internal.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {
using Tyra::Platform::Pc::Vk::device;

struct ShaderCache {
  std::string file;
  VkPipelineCache cache = VK_NULL_HANDLE;
  size_t was = 0;

  // Not every driver looks closely at what it is given.
  static uint64_t sum(const std::vector<char>& data) {
    uint64_t h = 14695981039346656037ULL;
    for (const char c : data) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    return h;
  }
  void open(const VkPhysicalDeviceProperties& card) {
    std::vector<char> data;
    if (std::ifstream in(file, std::ios::binary); !file.empty() && in) {
      uint64_t want = 0;
      in.read(reinterpret_cast<char*>(&want), sizeof want);
      data.assign(std::istreambuf_iterator<char>(in), {});
      // Its head: length, version, maker, card, 16 bytes of the driver's own.
      uint32_t head[4] = {};
      if (data.size() >= 32) std::memcpy(head, data.data(), sizeof head);
      if (sum(data) != want || head[1] != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || head[2] != card.vendorID || head[3] != card.deviceID ||
          std::memcmp(data.data() + 16, card.pipelineCacheUUID, VK_UUID_SIZE) != 0)
        data.clear();
    }
    was = data.size();
    VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    ci.initialDataSize = data.size(), ci.pInitialData = data.data();
    if (vkCreatePipelineCache(device(), &ci, nullptr, &cache) != VK_SUCCESS) cache = VK_NULL_HANDLE;
  }
  // Written aside first: two games starting at once, or a power cut, leave a whole one.
  void keep() {
    size_t size = 0;
    if (file.empty() || !cache || vkGetPipelineCacheData(device(), cache, &size, nullptr) != VK_SUCCESS || size == was || size < 32) return;
    std::vector<char> data(size);
    if (vkGetPipelineCacheData(device(), cache, &size, data.data()) != VK_SUCCESS) return;
    data.resize(size), was = size;
    const uint64_t check_ = sum(data);
    const std::string aside = file + "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    {
      std::ofstream out(aside, std::ios::binary);
      out.write(reinterpret_cast<const char*>(&check_), sizeof check_).write(data.data(), static_cast<std::streamsize>(data.size()));
      if (!out) size = 0;
    }
    std::error_code no;
    if (size) std::filesystem::rename(aside, file, no);
    if (!size || no) std::filesystem::remove(aside, no);
  }
};
ShaderCache shaderCache;

}  // namespace
void keepShaders(const std::string& file) { shaderCache.file = file; }
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
