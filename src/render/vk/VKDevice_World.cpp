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

bool VKDevice::ensureWorldTarget(int w, int h) {
    if (!device_) return false;
    if (w <= 0 || h <= 0) return false;

    const VkFormat colorFmt = VK_FORMAT_R8G8B8A8_UNORM;
    const VkFormat depthFmt = VK_FORMAT_D32_SFLOAT;

    // 已建且尺寸一致 → 幂等返回
    if (worldColor_ != VK_NULL_HANDLE && worldW_ == w && worldH_ == h)
        return true;

    vkDeviceWaitIdle(device_);

    // 旧资源回收（先 view 后 image/memory）
    if (worldDset_) { vkFreeDescriptorSets(device_, descPool_, 1, &worldDset_); worldDset_ = VK_NULL_HANDLE; }
    if (worldColorView_) { vkDestroyImageView(device_, worldColorView_, nullptr); worldColorView_ = VK_NULL_HANDLE; }
    if (worldColor_) { vkDestroyImage(device_, worldColor_, nullptr); worldColor_ = VK_NULL_HANDLE; }
    if (worldColorMem_) { vkFreeMemory(device_, worldColorMem_, nullptr); worldColorMem_ = VK_NULL_HANDLE; }
    if (worldDepthView_) { vkDestroyImageView(device_, worldDepthView_, nullptr); worldDepthView_ = VK_NULL_HANDLE; }
    if (worldDepth_) { vkDestroyImage(device_, worldDepth_, nullptr); worldDepth_ = VK_NULL_HANDLE; }
    if (worldDepthMem_) { vkFreeMemory(device_, worldDepthMem_, nullptr); worldDepthMem_ = VK_NULL_HANDLE; }

    // ---- 颜色附件（COLOR_ATTACHMENT 写 + SAMPLED 读）----
    {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = colorFmt;
        ii.extent = { (uint32_t)w, (uint32_t)h, 1 };
        ii.mipLevels = 1; ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(device_, &ii, nullptr, &worldColor_) != VK_SUCCESS) return false;
        VkMemoryRequirements req; vkGetImageMemoryRequirements(device_, worldColor_, &req);
        VkMemoryAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = findMemoryType(physical_, req.memoryTypeBits,
                                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(device_, &ai, nullptr, &worldColorMem_) != VK_SUCCESS) return false;
        vkBindImageMemory(device_, worldColor_, worldColorMem_, 0);
        VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = worldColor_; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = colorFmt;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(device_, &vi, nullptr, &worldColorView_) != VK_SUCCESS) return false;
    }

    // ---- 深度附件 ----
    {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = depthFmt;
        ii.extent = { (uint32_t)w, (uint32_t)h, 1 };
        ii.mipLevels = 1; ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(device_, &ii, nullptr, &worldDepth_) != VK_SUCCESS) return false;
        VkMemoryRequirements req; vkGetImageMemoryRequirements(device_, worldDepth_, &req);
        VkMemoryAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = findMemoryType(physical_, req.memoryTypeBits,
                                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(device_, &ai, nullptr, &worldDepthMem_) != VK_SUCCESS) return false;
        vkBindImageMemory(device_, worldDepth_, worldDepthMem_, 0);
        VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = worldDepth_; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = depthFmt;
        vi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(device_, &vi, nullptr, &worldDepthView_) != VK_SUCCESS) return false;
    }

    // ---- 描述符集（UI 采样 worldColor_；随目标重建重新分配）----
    {
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = descPool_; dai.descriptorSetCount = 1;
        dai.pSetLayouts = &descLayout_;
        if (vkAllocateDescriptorSets(device_, &dai, &worldDset_) != VK_SUCCESS) {
            worldDset_ = VK_NULL_HANDLE;
            return false;
        }
        VkDescriptorImageInfo dimg{};
        dimg.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        dimg.imageView = worldColorView_; dimg.sampler = sampler_;
        VkWriteDescriptorSet wd{};
        wd.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wd.dstSet = worldDset_; wd.dstBinding = 0; wd.descriptorCount = 1;
        wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        wd.pImageInfo = &dimg;
        vkUpdateDescriptorSets(device_, 1, &wd, 0, nullptr);
    }

    worldW_ = w; worldH_ = h;
    // 保留一个高位 id（不与 nextTexId_ 自增空间冲突）
    if (worldTexId_ == 0) worldTexId_ = 0xFFFFFFF0u;
    UI_LOG_INFO("vk world target %dx%d", w, h);
    return true;
}

void VKDevice::ensureOffscreen() {
    if (!device_) return;
    if (tw_ <= 0 || th_ <= 0) { tw_ = (int)extent_.width; th_ = (int)extent_.height; }
    const uint32_t w = (uint32_t)pixelW(), h = (uint32_t)pixelH();

    // ---- image/view：尺寸未变且句柄有效 → 跳过（recreate 重入幂等）----
    if (msaaImage_ == VK_NULL_HANDLE || offscreenImage_ == VK_NULL_HANDLE ||
        offscreenW_ != w || offscreenH_ != h) {
        // GPU 空闲点重建（presentImpl fence 已等 / recreate 单线程独占）
        vkDeviceWaitIdle(device_);
        if (msaaView_) vkDestroyImageView(device_, msaaView_, nullptr);
        if (msaaImage_) vkDestroyImage(device_, msaaImage_, nullptr);
        if (msaaMem_) vkFreeMemory(device_, msaaMem_, nullptr);
        if (offscreenView_) vkDestroyImageView(device_, offscreenView_, nullptr);
        if (offscreenImage_) vkDestroyImage(device_, offscreenImage_, nullptr);
        if (offscreenMem_) vkFreeMemory(device_, offscreenMem_, nullptr);
        msaaView_ = VK_NULL_HANDLE; msaaImage_ = VK_NULL_HANDLE; msaaMem_ = VK_NULL_HANDLE;
        offscreenView_ = VK_NULL_HANDLE; offscreenImage_ = VK_NULL_HANDLE;
        offscreenMem_ = VK_NULL_HANDLE;

        // MSAA 渲染附件（样本数与旧交换链直通路径一致，视觉不变）
        if (msaaSamples_ != VK_SAMPLE_COUNT_1_BIT) {
            VkImageCreateInfo mii{}; mii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
            mii.imageType = VK_IMAGE_TYPE_2D;
            mii.format = format_;
            mii.extent = { w, h, 1 };
            mii.mipLevels = 1; mii.arrayLayers = 1;
            mii.samples = msaaSamples_;
            mii.tiling = VK_IMAGE_TILING_OPTIMAL;
            mii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            mii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            mii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            vkCreateImage(device_, &mii, nullptr, &msaaImage_);
            VkMemoryRequirements req; vkGetImageMemoryRequirements(device_, msaaImage_, &req);
            VkMemoryAllocateInfo mai{}; mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            mai.allocationSize = req.size;
            mai.memoryTypeIndex = findMemoryType(physical_, req.memoryTypeBits,
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            vkAllocateMemory(device_, &mai, nullptr, &msaaMem_);
            vkBindImageMemory(device_, msaaImage_, msaaMem_, 0);
            VkImageViewCreateInfo mvi{}; mvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            mvi.image = msaaImage_; mvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            mvi.format = format_; mvi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            mvi.subresourceRange.levelCount = 1; mvi.subresourceRange.layerCount = 1;
            vkCreateImageView(device_, &mvi, nullptr, &msaaView_);
        }

        // 离屏 resolve 目标（blit 源需要 TRANSFER_SRC usage）
        VkImageCreateInfo oii{}; oii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        oii.imageType = VK_IMAGE_TYPE_2D;
        oii.format = format_;
        oii.extent = { w, h, 1 };
        oii.mipLevels = 1; oii.arrayLayers = 1;
        oii.samples = VK_SAMPLE_COUNT_1_BIT;
        oii.tiling = VK_IMAGE_TILING_OPTIMAL;
        oii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        oii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        oii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        vkCreateImage(device_, &oii, nullptr, &offscreenImage_);
        VkMemoryRequirements oreq; vkGetImageMemoryRequirements(device_, offscreenImage_, &oreq);
        VkMemoryAllocateInfo omai{}; omai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        omai.allocationSize = oreq.size;
        omai.memoryTypeIndex = findMemoryType(physical_, oreq.memoryTypeBits,
                                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkAllocateMemory(device_, &omai, nullptr, &offscreenMem_);
        vkBindImageMemory(device_, offscreenImage_, offscreenMem_, 0);
        VkImageViewCreateInfo ovi{}; ovi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ovi.image = offscreenImage_; ovi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ovi.format = format_; ovi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ovi.subresourceRange.levelCount = 1; ovi.subresourceRange.layerCount = 1;
        vkCreateImageView(device_, &ovi, nullptr, &offscreenView_);
        offscreenW_ = w; offscreenH_ = h;
        UI_LOG_INFO("vk offscreen target %ux%u (msaa=%d)", w, h, (int)msaaSamples_);
    }

    // ---- fb：renderPass 就绪即重建（rp 重建后必须跟着重建）----
    if (renderPass_ != VK_NULL_HANDLE) {
        if (fb_) vkDestroyFramebuffer(device_, fb_, nullptr);
        VkImageView fbAtts[2] = { msaaView_, offscreenView_ };
        VkFramebufferCreateInfo fbi{}; fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbi.renderPass = renderPass_; fbi.attachmentCount = 2; fbi.pAttachments = fbAtts;
        fbi.width = w; fbi.height = h; fbi.layers = 1;
        vkCreateFramebuffer(device_, &fbi, nullptr, &fb_);
    }

    // offscreenView_ 已换新句柄：FSAA 的 dset 还指着旧 view，必须重建
    //（ensureFsaa 见 dset 为空会重新分配并绑定当前 offscreenView_）
    if (fsaaDset_) { vkFreeDescriptorSets(device_, descPool_, 1, &fsaaDset_); fsaaDset_ = VK_NULL_HANDLE; }
}

// ============================================================
// 全屏 FSAA（FXAA）后处理通道
//
// 为什么需要独立通道：VK 的 UI 最终是「offscreen → blit 交换链」，blit 无法做
// 邻域采样，所以 FXAA 必须自己渲一趟。资源与 offscreen 同尺寸、同格式：
//   offscreen（SHADER_READ_ONLY）→ fsaaImage_（COLOR_ATTACHMENT）→ blit → 交换链
//
// 只在 fsaaOn_ && 强度 > 0 时才建/跑（关闭时零开销、画面与无 FSAA 逐位一致）。
// 尺寸变化（画质档/窗口）按 fsaaW_/fsaaH_ 判据重建；GPU 空闲点调用。
// ============================================================

#endif // UI_VK_ON
} // namespace ui
