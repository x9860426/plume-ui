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

void VKDevice::requestScreenshot(const char* tag) {
    if (!tag || !tag[0]) tag = "default";
    std::strncpy(shotTag_, tag, sizeof(shotTag_) - 1);
    shotTag_[sizeof(shotTag_) - 1] = 0;
    shotReq_.store(true, std::memory_order_release);
}

void VKDevice::ensureShotStaging() {
    if (!device_ || extent_.width == 0 || extent_.height == 0) return;
    // 尺寸未变且已创建：复用
    if (shotImg_ != VK_NULL_HANDLE &&
        shotExtent_.width == extent_.width && shotExtent_.height == extent_.height)
        return;
    if (shotImg_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, shotImg_, nullptr);
        vkFreeMemory(device_, shotMem_, nullptr);
        shotImg_ = VK_NULL_HANDLE; shotMem_ = VK_NULL_HANDLE;
    }
    // 线性平铺 + host-visible：map 直接读（无需 staging buffer 中转）
    VkImageCreateInfo ii{}; ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format_;
    ii.extent = { extent_.width, extent_.height, 1 };
    ii.mipLevels = 1; ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_LINEAR;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(device_, &ii, nullptr, &shotImg_) != VK_SUCCESS) {
        shotImg_ = VK_NULL_HANDLE;
        UI_LOG_ERROR("screenshot: staging image create failed");
        return;
    }
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(device_, shotImg_, &req);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(physical_, &mp);
    // HOST_VISIBLE | HOST_CACHED 优先（读回性能），回落任何 HOST_VISIBLE
    uint32_t typeIdx = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if (!(req.memoryTypeBits & (1u << i))) continue;
        if ((mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
            (mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) {
            typeIdx = i; break;
        }
    }
    if (typeIdx == UINT32_MAX) {
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((req.memoryTypeBits & (1u << i)) &&
                (mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
                typeIdx = i; break;
            }
        }
    }
    if (typeIdx == UINT32_MAX) {
        vkDestroyImage(device_, shotImg_, nullptr);
        shotImg_ = VK_NULL_HANDLE;
        UI_LOG_ERROR("screenshot: no host-visible memory type");
        return;
    }
    VkMemoryAllocateInfo mai{}; mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = typeIdx;
    if (vkAllocateMemory(device_, &mai, nullptr, &shotMem_) != VK_SUCCESS ||
        vkBindImageMemory(device_, shotImg_, shotMem_, 0) != VK_SUCCESS) {
        if (shotMem_ != VK_NULL_HANDLE) vkFreeMemory(device_, shotMem_, nullptr);
        vkDestroyImage(device_, shotImg_, nullptr);
        shotImg_ = VK_NULL_HANDLE; shotMem_ = VK_NULL_HANDLE;
        UI_LOG_ERROR("screenshot: staging alloc/bind failed");
        return;
    }
    shotExtent_ = extent_;
}

#endif // UI_VK_ON
} // namespace ui
