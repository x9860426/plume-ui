#ifndef VULKAN_STUB_H
#define VULKAN_STUB_H
#include <cstdint>
#include <cstddef>

#define VK_NULL_HANDLE 0ULL
#define VK_FRAMES_IN_FLIGHT 2
#define VK_API_VERSION_1_3 0u
#define VK_MAKE_API_VERSION(variant, major, minor, patch) (((variant) << 29) | ((major) << 22) | ((minor) << 12) | (patch))

typedef uint64_t VkDevice;
typedef uint64_t VkInstance;
typedef uint64_t VkPhysicalDevice;
typedef uint64_t VkQueue;
typedef uint64_t VkCommandBuffer;
typedef uint64_t VkCommandPool;
typedef uint64_t VkBuffer;
typedef uint64_t VkImage;
typedef uint64_t VkImageView;
typedef uint64_t VkDeviceMemory;
typedef uint64_t VkSemaphore;
typedef uint64_t VkFence;
typedef uint64_t VkFramebuffer;
typedef uint64_t VkRenderPass;
typedef uint64_t VkDescriptorSet;
typedef uint64_t VkDescriptorSetLayout;
typedef uint64_t VkDescriptorPool;
typedef uint64_t VkSampler;
typedef uint64_t VkSurfaceKHR;
typedef uint64_t VkSwapchainKHR;
typedef uint64_t VkPipelineLayout;
typedef uint64_t VkShaderModule;
typedef uint64_t VkPipelineCache;
typedef uint64_t VkPipeline;
typedef uint64_t VkRenderPassBeginInfo;
typedef uint64_t VkBufferView;
typedef uint64_t VkEvent;
typedef uint64_t VkQueryPool;
typedef uint64_t VkDescriptorUpdateTemplate;
typedef uint64_t VkAccelerationStructureKHR;
typedef uint64_t VkCommandBufferBeginInfo;

typedef uint32_t VkFlags;
typedef uint32_t VkBool32;
typedef uint64_t VkDeviceSize;
typedef uint32_t VkSampleCountFlags;
typedef uint32_t VkImageUsageFlags;
typedef uint32_t VkMemoryPropertyFlags;
typedef uint32_t VkQueueFlags;
typedef uint32_t VkFormatFeatureFlags;
typedef uint32_t VkDescriptorPoolCreateFlags;

enum VkFormat {
    VK_FORMAT_UNDEFINED = 0,
    VK_FORMAT_R8G8B8A8_UNORM = 1,
    VK_FORMAT_R8G8B8A8_SRGB = 2,
    VK_FORMAT_B8G8R8A8_UNORM = 3,
    VK_FORMAT_B8G8R8A8_SRGB = 4,
    VK_FORMAT_D32_SFLOAT = 5,
    VK_FORMAT_D24_UNORM_S8_UINT = 6,
    VK_FORMAT_R32G32B32A32_SFLOAT = 7,
    VK_FORMAT_R16G16B16A16_SFLOAT = 8,
    VK_FORMAT_R32_SFLOAT = 9,
    VK_FORMAT_R8_UNORM = 10,
};

enum VkPresentModeKHR { VK_PRESENT_MODE_FIFO_KHR = 0, VK_PRESENT_MODE_MAILBOX_KHR = 1, VK_PRESENT_MODE_IMMEDIATE_KHR = 2 };
enum VkSharingMode { VK_SHARING_MODE_EXCLUSIVE = 0, VK_SHARING_MODE_CONCURRENT = 1 };
enum VkImageLayout { VK_IMAGE_LAYOUT_UNDEFINED = 0, VK_IMAGE_LAYOUT_GENERAL = 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL = 2, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL = 3, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL = 4, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL = 5, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL = 6, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR = 7 };
enum VkAccessFlags { VK_ACCESS_NONE = 0 };
enum VkPipelineStageFlags { VK_PIPELINE_STAGE_NONE = 0 };
enum VkStructureType { VK_STRUCTURE_TYPE_NONE = 0 };
enum VkResult { VK_SUCCESS = 0, VK_NOT_READY = 1, VK_TIMEOUT = 2, VK_EVENT_SET = 3, VK_EVENT_RESET = 4, VK_INCOMPLETE = 5, VK_ERROR_OUT_OF_HOST_MEMORY = -1, VK_ERROR_OUT_OF_DEVICE_MEMORY = -2, VK_ERROR_INITIALIZATION_FAILED = -3, VK_SUBOPTIMAL_KHR = 100 };
enum VkDebugUtilsMessageSeverityFlagBitsEXT { VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT = 1, VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT = 2, VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT = 4, VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT = 8 };
typedef uint32_t VkDebugUtilsMessageTypeFlagsEXT;
struct VkDebugUtilsMessengerCallbackDataEXT { int sType; const char* pMessage; };
typedef uint64_t VkDebugUtilsMessengerEXT;
typedef uint64_t VkDebugUtilsMessengerCreateInfoEXT;

struct VkExtent2D { uint32_t width; uint32_t height; };
struct VkExtent3D { uint32_t width; uint32_t height; uint32_t depth; };
struct VkOffset2D { int32_t x; int32_t y; };
struct VkRect2D { VkOffset2D offset; VkExtent2D extent; };
struct VkViewport { float x; float y; float width; float height; float minDepth; float maxDepth; };
struct VkClearValue { float color[4]; float depth; uint32_t stencil; };
struct VkClearRect { VkRect2D rect; uint32_t baseArrayLayer; uint32_t layerCount; };
struct VkImageSubresourceRange { uint32_t aspectMask; uint32_t baseMipLevel; uint32_t levelCount; uint32_t baseArrayLayer; uint32_t layerCount; };
struct VkBufferImageCopy { uint64_t bufferOffset; uint32_t bufferRowLength; uint32_t bufferImageHeight; VkImageSubresourceRange imageSubresource; VkOffset2D imageOffset; VkExtent3D imageExtent; };
struct VkMemoryAllocateInfo { int sType; const void* pNext; VkDeviceSize allocationSize; uint32_t memoryTypeIndex; };
struct VkSubmitInfo { int sType; const void* pNext; uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores; const uint32_t* pWaitDstStageMask; uint32_t commandBufferCount; const VkCommandBuffer* pCommandBuffers; uint32_t signalSemaphoreCount; const VkSemaphore* pSignalSemaphores; };
struct VkPresentInfoKHR { int sType; const void* pNext; uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores; uint32_t swapchainCount; const VkSwapchainKHR* pSwapchains; const uint32_t* pImageIndices; VkResult* pResults; };
struct VkCommandBufferBeginInfo_stub { int sType; const void* pNext; int flags; const void* pInheritanceInfo; };
struct VkRenderPassBeginInfo_stub { int sType; const void* pNext; VkRenderPass renderPass; VkFramebuffer framebuffer; VkRect2D renderArea; uint32_t clearValueCount; const VkClearValue* pClearValues; };
struct VkImageMemoryBarrier { int sType; const void* pNext; uint32_t srcAccessMask; uint32_t dstAccessMask; VkImageLayout oldLayout; VkImageLayout newLayout; uint32_t srcQueueFamilyIndex; uint32_t dstQueueFamilyIndex; VkImage image; VkImageSubresourceRange subresourceRange; };
struct VkBufferMemoryBarrier { int sType; const void* pNext; uint32_t srcAccessMask; uint32_t dstAccessMask; uint32_t srcQueueFamilyIndex; uint32_t dstQueueFamilyIndex; VkBuffer buffer; VkDeviceSize offset; VkDeviceSize size; };
struct VkMemoryBarrier { int sType; const void* pNext; uint32_t srcAccessMask; uint32_t dstAccessMask; };

typedef void (*PFN_vkVoidFunction)(void);

#endif