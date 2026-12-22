/*
# TyraX PC target - the modern path: made-up pictures between the drawn ones
# (Scene::between). Part of pc_modern_vk.cpp.
# Licensed under Apache License 2.0
*/
#pragma once

// The 3D of this picture and of the last one, before anything is drawn over
// them; how deep the last one was; and what is made of it all.
Img plain[2], deepWas, halfWay;
VkDescriptorSetLayout betweenLayout;
VkPipelineLayout betweenPipe;
VkPipeline pBetween;
VkDescriptorSet betweenSet[kFrameSlots];
int plainNow = 0;
VkQueryPool betweenClock;  // two marks a slot
bool betweenTimed[kFrameSlots] = {};
bool plainThere = false;  // there is a last picture to start from
struct Between {          // modern_between.frag
  M4 before;
  float used[4];
};

void dropBetween() {
  for (Img* im : {&plain[0], &plain[1], &deepWas, &halfWay}) drop(*im);
  plainThere = false;
}
void makeBetween() {  // the layouts; the pipeline is made with all others
  VkDescriptorSetLayoutBinding six[6] = {};
  for (uint32_t i = 0; i < 6; i++) six[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount = 6, li.pBindings = six;
  check(vkCreateDescriptorSetLayout(device(), &li, nullptr, &betweenLayout), "layout");
  VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Between)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount = 1, pl.pSetLayouts = &betweenLayout;
  pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &push;
  check(vkCreatePipelineLayout(device(), &pl, nullptr, &betweenPipe), "layout");
  for (VkDescriptorSet& s : betweenSet) s = newSet(betweenLayout);
  VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
  qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 2 * kFrameSlots;
  if (clockStep > 0) check(vkCreateQueryPool(device(), &qi, nullptr, &betweenClock), "clock");
}

// TYRA_PC_BETWEEN_CHECK=1 leaves out every second drawn picture here. The
// made-up one is then for the very moment of the one left out, and a series of
// screenshots (p%.png) shows both, to compare: p00012-before.png, p00011.png.
bool setAside() {
  static const bool checks = std::getenv("TYRA_PC_BETWEEN_CHECK") != nullptr;
  static bool turn = false;
  return checks && (turn = !turn);
}

// How long the card took for the last one in this slot, which it is done with.
float betweenTook(int slot) {
  uint64_t t[2];
  if (!std::exchange(betweenTimed[slot], false)) return 0;
  if (vkGetQueryPoolResults(device(), betweenClock, static_cast<uint32_t>(slot) * 2, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return 0;
  return static_cast<float>(static_cast<double>(t[1] - t[0]) * clockStep / 1e6);
}

// Called when the 3D is in the frame and nothing lies over it yet. `follows`:
// this picture goes on from the last one.
void keepPlain(int slot, int drawW, int drawH, const M4& seen, bool follows) {
  const auto kRead = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  const auto kReadDeep = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  const auto w = static_cast<uint32_t>(width), h = static_cast<uint32_t>(height);
  if (!halfWay.image) {
    for (Img& im : plain) im = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, frameColorFormat(), VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    halfWay = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, kPicture, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    deepWas = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, kDepth, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
  }
  plainNow ^= 1;
  copyFrame(plain[plainNow].image);
  static float wasUsed[2] = {0, 0};
  static M4 lastSeen;
  Between q;
  q.before = mul(lastSeen, inverse(seen));
  lastSeen = seen;
  const float used[4] = {static_cast<float>(drawW), static_cast<float>(drawH), wasUsed[0], wasUsed[1]};
  std::copy(used, used + 4, q.used);
  wasUsed[0] = used[0], wasUsed[1] = used[1];
  const bool can = plainThere && follows;
  plainThere = true;
  showBefore([=](VkCommandBuffer cmd, VkImageView frame) -> VkImage {
    const auto clock = static_cast<uint32_t>(slot) * 2;
    if (betweenClock) {
      vkCmdResetQueryPool(cmd, betweenClock, clock, 2);
      vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, betweenClock, clock);
    }
    if (can) {
      const VkDescriptorSet set = betweenSet[slot];
      bindImage(set, 0, groundSampler, plain[plainNow].view, kRead), bindImage(set, 1, groundSampler, plain[plainNow ^ 1].view, kRead);
      bindImage(set, 2, pointSampler, frame, kRead), bindImage(set, 5, pointSampler, ways.view, kRead);
      bindImage(set, 3, pointSampler, flatDepth.view, kReadDeep), bindImage(set, 4, pointSampler, deepWas.view, kReadDeep);
      barrier(cmd, halfWay.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      VkRenderingAttachmentInfo to{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      to.imageView = halfWay.view, to.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      to.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, to.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      VkRenderingInfo pass{VK_STRUCTURE_TYPE_RENDERING_INFO};
      pass.renderArea.extent = {w, h}, pass.layerCount = 1;
      pass.colorAttachmentCount = 1, pass.pColorAttachments = &to;
      vkCmdBeginRendering(cmd, &pass);
      view(cmd, static_cast<int>(w), static_cast<int>(h), true);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pBetween);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, betweenPipe, 0, 1, &set, 0, nullptr);
      vkCmdPushConstants(cmd, betweenPipe, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof q, &q);
      vkCmdDraw(cmd, 3, 1, 0, 0);
      vkCmdEndRendering(cmd);
      barrier(cmd, halfWay.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    }
    // For the next one: how deep this one was.
    barrier(cmd, flatDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT, kReadDeep, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    barrier(cmd, deepWas.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy c{};
    c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
    c.extent = {static_cast<uint32_t>(drawW), static_cast<uint32_t>(drawH), 1};
    vkCmdCopyImage(cmd, flatDepth.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, deepWas.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    barrier(cmd, flatDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kReadDeep);
    barrier(cmd, deepWas.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kReadDeep);
    if (betweenClock) vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, betweenClock, clock + 1), betweenTimed[slot] = true;
    return can ? halfWay.image : VK_NULL_HANDLE;
  });
}
