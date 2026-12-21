// AI生成
#include "VKDevice.h"
#include "ui_shaders.h"
#include "core/Log.h"

#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <vector>

namespace ui {
#if UI_VK_ON

uint32_t VKDevice::createTexture(int w, int h, const uint8_t* rgba) {
    if (rec_) {
        // 录制模式：只分配逻辑 id + 记命令（像素拷入命令载荷），GPU
        // 上传与对象创建由渲染线程 replay 执行——计算线程零 VK 调用。
        // texCmdsRec_ 跨帧累积（两帧之间的图集烘焙同样覆盖），
        // present 时整批移交帧包，帧外命令不丢失
        FramePacket::VKTexCmd tc;
        tc.destroy = false;
        tc.id = nextTexId_++;   // 逻辑 id：录制模式下仅计算线程写 nextTexId_
        tc.w = w; tc.h = h;
        tc.rgba.assign(rgba, rgba + (size_t)w * h * 4);
        texCmdsRec_.push_back(std::move(tc));
        return tc.id;
    }
    return createTextureInternal(w, h, rgba);
}

uint32_t VKDevice::createTextureInternal(int w, int h, const uint8_t* rgba,
                                         uint32_t forceId) {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = { (uint32_t)w, (uint32_t)h, 1 };
    ii.mipLevels = 1; ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(device_, &ii, nullptr, &image) != VK_SUCCESS) {
        UI_LOG_ERROR("vk tex: vkCreateImage failed (%dx%d)", w, h);
        return 0;
    }

    VkMemoryRequirements req; vkGetImageMemoryRequirements(device_, image, &req);
    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = findMemoryType(physical_, req.memoryTypeBits,
                                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(device_, &ai, nullptr, &mem) != VK_SUCCESS) {
        UI_LOG_ERROR("vk tex: vkAllocateMemory failed (%dx%d, %llu B)", w, h,
                     (unsigned long long)req.size);
        vkDestroyImage(device_, image, nullptr);
        return 0;
    }
    vkBindImageMemory(device_, image, mem, 0);

    VkDeviceSize size = (VkDeviceSize)w * h * 4;
    VkBuffer sbuf = VK_NULL_HANDLE; VkDeviceMemory smem = VK_NULL_HANDLE;
    if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      sbuf, smem)) {
        UI_LOG_ERROR("vk tex: staging buffer failed (%dx%d)", w, h);
        vkDestroyImage(device_, image, nullptr);
        vkFreeMemory(device_, mem, nullptr);
        return 0;
    }
    void* p = nullptr;
    vkMapMemory(device_, smem, 0, size, 0, &p);
    std::memcpy(p, rgba, (size_t)size);
    vkUnmapMemory(device_, smem);

    VkCommandBuffer cb = beginOneShot();
    transitionImageLayout(cb, image, VK_IMAGE_LAYOUT_UNDEFINED,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = { (uint32_t)w, (uint32_t)h, 1 };
    vkCmdCopyBufferToImage(cb, sbuf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    transitionImageLayout(cb, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    endOneShot(cb);

    vkDestroyBuffer(device_, sbuf, nullptr);
    vkFreeMemory(device_, smem, nullptr);

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    if (vkCreateImageView(device_, &vi, nullptr, &view) != VK_SUCCESS) {
        UI_LOG_ERROR("vk tex: vkCreateImageView failed (%dx%d)", w, h);
        vkDestroyImage(device_, image, nullptr);
        vkFreeMemory(device_, mem, nullptr);
        return 0;
    }

    VkDescriptorSet dset = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo dai{};
    dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dai.descriptorPool = descPool_; dai.descriptorSetCount = 1;
    dai.pSetLayouts = &descLayout_;
    if (vkAllocateDescriptorSets(device_, &dai, &dset) != VK_SUCCESS) {
        // 池满 = 后面这张纹理永远拿不到 dset，绘制会一直回退白纹理。
        // 打日志（一眼能看出是容量问题），并把刚建的资源全部回收，别继续漏。
        UI_LOG_ERROR("vk tex: descriptor pool exhausted (%dx%d)", w, h);
        vkDestroyImageView(device_, view, nullptr);
        vkDestroyImage(device_, image, nullptr);
        vkFreeMemory(device_, mem, nullptr);
        return 0;
    }
    VkDescriptorImageInfo dimg{};
    dimg.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    dimg.imageView = view; dimg.sampler = sampler_;
    VkWriteDescriptorSet wd{};
    wd.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    wd.dstSet = dset; wd.dstBinding = 0; wd.descriptorCount = 1;
    wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wd.pImageInfo = &dimg;
    vkUpdateDescriptorSets(device_, 1, &wd, 0, nullptr);

    // id 分配：回放路径用包内 id（录制侧已分配，保持两线程 id 空间
    // 一致）；直通路径自增
    uint32_t id = forceId ? forceId : nextTexId_++;
    Texture t;
    t.image = image; t.mem = mem; t.view = view; t.dset = dset;
    textures_[id] = t;
    return id;
}

uint32_t VKDevice::createSdfTexture(int w, int h, const uint8_t* rgba, int kind) {
    // 像素预处理（覆盖率场）在 CPU 侧完成，后端与 GL 完全同一条路径：
    // 原样上传，只额外记住类型，供录制的每条 VKCmd 带上 sdfKind。
    uint32_t id = createTexture(w, h, rgba);
    if (id) sdfTexKind_[id] = (kind == 2) ? 2 : 1;
    return id;
}

void VKDevice::destroyTexture(uint32_t id) {
    sdfTexKind_.erase(id);   // 覆盖率场标记同步清除（id 复用时不残留旧类型）
    if (rec_) {
        // 录制模式：销毁命令随帧包走（present 移交），回放时摘除映射
        // 挂 retired_ 延迟释放——与直通 destroyTexture 同一安全策略
        FramePacket::VKTexCmd tc;
        tc.destroy = true;
        tc.id = id;
        texCmdsRec_.push_back(std::move(tc));
        return;
    }
    auto it = textures_.find(id);
    if (it == textures_.end()) return;
    // 延迟释放：drawTriangles 是延迟批量（present 才消费 cmds_），
    // 帧内 rebuild atlas 会先销毁旧纹理再建新纹理，立即释放会使
    // cmds_ 中已记录的 dset 悬垂 → vkCmdBindDescriptorSets 驱动崩溃。
    // 因此帧内只摘除映射，资源挂入 retired_，present 提交后统一释放。
    retired_.push_back(it->second);
    textures_.erase(it);
}

void VKDevice::freeTexture(const Texture& t) {
    if (t.dset) vkFreeDescriptorSets(device_, descPool_, 1, &t.dset);
    if (t.view) vkDestroyImageView(device_, t.view, nullptr);
    if (t.image) vkDestroyImage(device_, t.image, nullptr);
    if (t.mem) vkFreeMemory(device_, t.mem, nullptr);
}

void VKDevice::flushRetired() {
    if (retired_.empty()) return;
    vkDeviceWaitIdle(device_);
    for (auto& t : retired_) freeTexture(t);
    retired_.clear();
}

#endif // UI_VK_ON
} // namespace ui
