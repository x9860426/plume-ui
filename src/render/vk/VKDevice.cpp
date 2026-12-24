// AI生成
#include "VKDevice.h"
#include "ui_shaders.h"
#include "../ThreadScheduler.h"
#include "core/Log.h"
#include "config/FpsQualityApi.hpp"   // 帧率单源（垂直同步）

#include <cstring>
#include <cstdlib>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
namespace ui {
#if UI_VK_ON
uint32_t VKDevice::findMemoryType(VkPhysicalDevice pd, uint32_t typeFilter,
                               VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (mp.memoryTypes[i].propertyFlags & props) == props)
            return i;
    }
    return UINT32_MAX;
}
#endif // UI_VK_ON
#if UI_VK_ON
VKDevice::VKDevice() = default;
VKDevice::~VKDevice() { shutdown(); }

static VKAPI_ATTR VkBool32 VKAPI_CALL dbg(
    VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    UI_LOG_WARN("vk: %s", data->pMessage);
    return VK_FALSE;
}

bool VKDevice::init(void* nativeHandle, int w, int h) {
    native_ = nativeHandle;
    extent_.width = w; extent_.height = h;

    VkApplicationInfo app{}; app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "uiengine"; app.apiVersion = VK_API_VERSION_1_0;

    uint32_t gc = 0; const char** exts = glfwGetRequiredInstanceExtensions(&gc);
    std::vector<const char*> layers;
#ifndef NDEBUG
    layers.push_back("VK_LAYER_KHRONOS_validation");
#endif
    std::vector<const char*> iexts(exts, exts + gc);
#ifndef NDEBUG
    iexts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
#endif

    VkInstanceCreateInfo ici{}; ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledLayerCount = (uint32_t)layers.size();
    ici.ppEnabledLayerNames = layers.data();
    ici.enabledExtensionCount = (uint32_t)iexts.size();
    ici.ppEnabledExtensionNames = iexts.data();

    if (vkCreateInstance(&ici, nullptr, &instance_) != VK_SUCCESS) {
        UI_LOG_ERROR("vkCreateInstance failed");
        return false;
    }

    if (glfwCreateWindowSurface(instance_, (GLFWwindow*)native_, nullptr, &surface_) != VK_SUCCESS) {
        UI_LOG_ERROR("glfwCreateWindowSurface failed");
        return false;
    }

    uint32_t n = 0; vkEnumeratePhysicalDevices(instance_, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(instance_, &n, devs.data());
    if (devs.empty()) { UI_LOG_ERROR("no vulkan device"); return false; }
    physical_ = devs[0];

    uint32_t qfc = 0; vkGetPhysicalDeviceQueueFamilyProperties(physical_, &qfc, nullptr);
    std::vector<VkQueueFamilyProperties> qfp(qfc);
    vkGetPhysicalDeviceQueueFamilyProperties(physical_, &qfc, qfp.data());
    queueFamily_ = 0;
    bool found = false;
    for (uint32_t i = 0; i < qfc; ++i) {
        VkBool32 sup = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(physical_, i, surface_, &sup);
        if (sup && (qfp[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { queueFamily_ = i; found = true; break; }
    }
    if (!found) { UI_LOG_ERROR("no graphics queue with surface support"); return false; }

    float prio = 1.f;
    VkDeviceQueueCreateInfo qci{}; qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = queueFamily_; qci.queueCount = 1; qci.pQueuePriorities = &prio;
    const char* dexts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo dci{}; dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1; dci.ppEnabledExtensionNames = dexts;
    if (vkCreateDevice(physical_, &dci, nullptr, &device_) != VK_SUCCESS) {
        UI_LOG_ERROR("vkCreateDevice failed"); return false;
    }
    vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);

    if (!recreate()) return false;

    VkCommandPoolCreateInfo pci{}; pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.queueFamilyIndex = queueFamily_;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    vkCreateCommandPool(device_, &pci, nullptr, &cmdPool_);
    VkCommandBufferAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = cmdPool_; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
    vkAllocateCommandBuffers(device_, &ai, &cmd_);

    VkSemaphoreCreateInfo sci{}; sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    vkCreateSemaphore(device_, &sci, nullptr, &imageAvailable_);
    vkCreateSemaphore(device_, &sci, nullptr, &renderFinished_);
    VkFenceCreateInfo fci{}; fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vkCreateFence(device_, &fci, nullptr, &fence_);

    if (!createPipeline()) { UI_LOG_ERROR("pipeline creation failed"); return false; }

    // 描述符池容量：每张纹理占 1 个 COMBINED_IMAGE_SAMPLER set。
    // 原来 256，界面贴图（图标/字体图集/方块六面/缩略图）一多就会分配失败，
    // 失败的那张纹理永久回退白纹理（面变白、字消失），所以留足余量。
    VkDescriptorPoolSize ps{}; ps.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    ps.descriptorCount = 1024;
    VkDescriptorPoolCreateInfo dpci{}; dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = 1024; dpci.poolSizeCount = 1; dpci.pPoolSizes = &ps;
    dpci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    if (vkCreateDescriptorPool(device_, &dpci, nullptr, &descPool_) != VK_SUCCESS)
        return false;

    const uint8_t white[4] = {255, 255, 255, 255};
    whiteTexId_ = createTextureInternal(1, 1, white);

    ready_ = true;
    UI_LOG_INFO("Vulkan device ready (%dx%d)", w, h);
    return true;
}

bool VKDevice::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                            VkMemoryPropertyFlags props, VkBuffer& buf, VkDeviceMemory& mem) {
    VkBufferCreateInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device_, &bi, nullptr, &buf) != VK_SUCCESS) return false;
    VkMemoryRequirements req; vkGetBufferMemoryRequirements(device_, buf, &req);
    VkMemoryAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = findMemoryType(physical_, req.memoryTypeBits, props);
    if (ai.memoryTypeIndex == UINT32_MAX) return false;
    if (vkAllocateMemory(device_, &ai, nullptr, &mem) != VK_SUCCESS) return false;
    vkBindBufferMemory(device_, buf, mem, 0);
    return true;
}

VkCommandBuffer VKDevice::beginOneShot() {
    VkCommandBufferAllocateInfo ai{}; ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = cmdPool_; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
    VkCommandBuffer cb;
    vkAllocateCommandBuffers(device_, &ai, &cb);
    VkCommandBufferBeginInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
    return cb;
}

void VKDevice::endOneShot(VkCommandBuffer cb) {
    vkEndCommandBuffer(cb);
    VkSubmitInfo si{}; si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue_);
    vkFreeCommandBuffers(device_, cmdPool_, 1, &cb);
}

void VKDevice::transitionImageLayout(VkCommandBuffer cmd, VkImage image,
                                     VkImageLayout oldLayout, VkImageLayout newLayout) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = oldLayout; b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;

    VkPipelineStageFlags srcStage, dstStage;
    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        b.srcAccessMask = 0; b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
               newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    } else {
        srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    }
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0,
                         0, nullptr, 0, nullptr, 1, &b);
}

bool VKDevice::createPipeline() {
    auto loadShader = [&](const uint32_t* code, size_t bytes) {
        VkShaderModuleCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        ci.codeSize = bytes; ci.pCode = code;
        VkShaderModule m;
        vkCreateShaderModule(device_, &ci, nullptr, &m);
        return m;
    };
    VkShaderModule vs = loadShader(kUI_Vert_SPV, sizeof(kUI_Vert_SPV));
    VkShaderModule fs = loadShader(kUI_Frag_SPV, sizeof(kUI_Frag_SPV));

    VkSamplerCreateInfo sci{}; sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR; sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.anisotropyEnable = VK_FALSE; sci.maxAnisotropy = 1.0f;
    sci.maxLod = 1.0f;
    vkCreateSampler(device_, &sci, nullptr, &sampler_);

    VkDescriptorSetLayoutBinding b{};
    b.binding = 0; b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1; b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dli{};
    dli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dli.bindingCount = 1; dli.pBindings = &b;
    vkCreateDescriptorSetLayout(device_, &dli, nullptr, &descLayout_);

    VkPushConstantRange pc{};
    pc.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    // push constant 布局必须与 UI.vert / UI.frag 的 PC 块逐字段一致：
    // 偏移见 src/render/vk/ui_shaders.h 顶部注释（脚本生成、经 spirv-cross --reflect 核对）。
    pc.offset = 0; pc.size = 116;

    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1; pli.pSetLayouts = &descLayout_;
    pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pc;
    vkCreatePipelineLayout(device_, &pli, nullptr, &pipelineLayout_);

    VkVertexInputBindingDescription vb{};
    vb.binding = 0; vb.stride = sizeof(Vertex);
    vb.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attrs[3] = {};
    attrs[0].location = 0; attrs[0].binding = 0; attrs[0].format = VK_FORMAT_R32G32_SFLOAT; attrs[0].offset = 0;
    attrs[1].location = 1; attrs[1].binding = 0; attrs[1].format = VK_FORMAT_R32G32_SFLOAT; attrs[1].offset = 8;
    attrs[2].location = 2; attrs[2].binding = 0; attrs[2].format = VK_FORMAT_R32G32B32A32_SFLOAT; attrs[2].offset = 16;

    VkPipelineVertexInputStateCreateInfo vis{};
    vis.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vis.vertexBindingDescriptionCount = 1; vis.pVertexBindingDescriptions = &vb;
    vis.vertexAttributeDescriptionCount = 3; vis.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo ias{};
    ias.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ias.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    ias.primitiveRestartEnable = VK_FALSE;

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = vs; stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fs; stages[1].pName = "main";

    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyns{};
    dyns.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyns.dynamicStateCount = 2; dyns.pDynamicStates = dyn;

    VkPipelineViewportStateCreateInfo vps{};
    vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1; vps.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.depthClampEnable = VK_FALSE; rs.rasterizerDiscardEnable = VK_FALSE;
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = msaaSamples_;
    ms.minSampleShading = 1.0f;

    VkPipelineDepthStencilStateCreateInfo dss{};
    dss.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    dss.depthTestEnable = VK_FALSE; dss.depthWriteEnable = VK_FALSE;
    dss.depthCompareOp = VK_COMPARE_OP_ALWAYS;

    VkPipelineColorBlendAttachmentState cb{};
    cb.blendEnable = VK_TRUE;
    cb.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cb.colorBlendOp = VK_BLEND_OP_ADD;
    cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    cb.alphaBlendOp = VK_BLEND_OP_ADD;
    cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cbs{};
    cbs.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cbs.logicOpEnable = VK_FALSE;
    cbs.attachmentCount = 1; cbs.pAttachments = &cb;

    VkGraphicsPipelineCreateInfo gpi{};
    gpi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpi.stageCount = 2; gpi.pStages = stages;
    gpi.pVertexInputState = &vis;
    gpi.pInputAssemblyState = &ias;
    gpi.pViewportState = &vps;
    gpi.pRasterizationState = &rs;
    gpi.pMultisampleState = &ms;
    gpi.pDepthStencilState = &dss;
    gpi.pColorBlendState = &cbs;
    gpi.pDynamicState = &dyns;
    gpi.layout = pipelineLayout_;
    gpi.renderPass = renderPass_;
    gpi.subpass = 0;

    bool ok = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipeline_) == VK_SUCCESS;
    vkDestroyShaderModule(device_, vs, nullptr);
    vkDestroyShaderModule(device_, fs, nullptr);
    if (!ok) {
        UI_LOG_ERROR("vkCreateGraphicsPipelines failed");
        return false;
    }
    return true;
}

void VKDevice::setSDFParams(int mode, float x, float y, float w, float h,
                            float rTL, float rTR, float rBR, float rBL, float thickness) {
    sdfMode_ = mode;
    sdfX_ = x; sdfY_ = y; sdfW_ = w; sdfH_ = h;
    sdfRadiusTL_ = rTL; sdfRadiusTR_ = rTR; sdfRadiusBR_ = rBR; sdfRadiusBL_ = rBL;
    sdfThickness_ = thickness;
}

void VKDevice::setAAEnabled(bool on) { aaOn_ = on ? 1.0f : 0.0f; }

// 圆角裁剪（逻辑坐标 + 像素半径；<=0 = 不裁）。状态随每条 VKCmd 快照 → present 时进 push 常量。
void VKDevice::setRoundClip(float x, float y, float w, float h, float radius) {
    if (!(radius > 0.0f && w > 0.0f && h > 0.0f)) { rClipR_ = 0.0f; return; }
    rClipX_ = x; rClipY_ = y; rClipW_ = w; rClipH_ = h; rClipR_ = radius;
}
void VKDevice::clearRoundClip() { rClipR_ = 0.0f; }

// 布局逻辑尺寸（纯数据写入：跨线程安全，离屏重建延迟到 presentImpl）
void VKDevice::setTargetSize(int w, int h) {
    if (w <= 0 || h <= 0 || (w == tw_ && h == th_)) return;
    tw_ = w; th_ = h;
    targetDirty_.store(true, std::memory_order_release);   // 渲染线程消费
}

// 离屏光栅像素尺寸（画质档唯一入口）：GPU 真实处理 pw_ x ph_ 个像素，
// 布局/字号零感知；运行期改档只需重建离屏 image，不动交换链与窗口。
void VKDevice::setPixelSize(int w, int h) {
    if (w <= 0 || h <= 0 || (w == pw_ && h == ph_)) return;
    pw_ = w; ph_ = h;
    targetDirty_.store(true, std::memory_order_release);   // 渲染线程消费
}

void VKDevice::setScissorRect(int x, int y, int w, int h) {
    // 批量延迟：仅记录当前状态，present 录制时按 Cmd 快照生效
    // 嵌入子窗口：裁剪矩形按 scissorOffset 平移到区域内的屏幕坐标（默认 0 零影响）
    scCur_ = {(int)((float)x + scissorOffX_), (int)((float)y + scissorOffY_), w, h};
    scOn_ = true;
}

void VKDevice::resetScissorRect() {
    scOn_ = false;
}

void VKDevice::pushScissorRect(int x, int y, int w, int h) {
    // 嵌套裁剪求交（与 GLDevice 单源语义一致）：见 GLDevice::pushScissorRect 注释
    if (!scStack_.empty()) {
        const int px = scStack_.back().x, py = scStack_.back().y;
        const int pw = scStack_.back().w, ph = scStack_.back().h;
        int x1 = x > px ? x : px;
        int y1 = y > py ? y : py;
        int x2 = (x + w) < (px + pw) ? (x + w) : (px + pw);
        int y2 = (y + h) < (py + ph) ? (y + h) : (py + ph);
        if (x2 < x1) x2 = x1;
        if (y2 < y1) y2 = y1;
        x = x1; y = y1; w = x2 - x1; h = y2 - y1;
    }
    scStack_.push_back({x, y, w, h});
    setScissorRect(x, y, w, h);
}

void VKDevice::popScissorRect() {
    if (!scStack_.empty()) scStack_.pop_back();
    if (scStack_.empty()) {
        resetScissorRect();
    } else {
        const ScRect& t = scStack_.back();
        setScissorRect(t.x, t.y, t.w, t.h);
    }
}

void VKDevice::drawTrianglesRaw(const Vertex* verts, int vcount,
                             const uint32_t* indices, int icount,
                             uint32_t textureId, bool textured) {
    if (!ready_ || vcount <= 0 || icount <= 0) return;
    // 目标选择：录制模式写帧包（渲染线程回放），直通写成员（present 消费）。
    // 两路径命令生成逻辑完全一致（含合批判断），仅数据落点不同 → 逐位一致。
    // 录制模式下本函数零 VK 调用、不读 textures_ 映射（渲染线程所有）
    std::vector<Vertex>&              dv = rec_ ? rec_->verts   : verts_;
    std::vector<uint32_t>&            di = rec_ ? rec_->indices : indices_;
    std::vector<FramePacket::VKCmd>&  dc = rec_ ? rec_->vkCmds  : cmds_;

    FramePacket::VKCmd c;
    c.indexOffset = (uint32_t)di.size();
    c.indexCount = (uint32_t)icount;
    c.scissorOn = scOn_ ? 1 : 0;
    // 裁剪快照（离屏 1:1：逻辑坐标原值；VK 原点左上无需翻转）
    c.scX = scCur_.x; c.scY = scCur_.y;
    c.scW = scCur_.w; c.scH = scCur_.h;

    // 逻辑纹理 id：0 = 白纹理（textured=false 或 id 无效回退，回退判定
    // 挪到呈现时 presentImpl 按 textures_ 查找——录制侧不碰映射）
    c.texId = (textured && textureId) ? textureId : 0;
    c.textured = c.texId ? 1 : 0;   // 必须同步：覆盖率场类型查询与回放都按它判断
    c.sdfMode = sdfMode_;
    // SDF 快照原值（离屏 1:1 光栅化，present 时直接 push 常量）
    c.sdfX = sdfX_; c.sdfY = sdfY_;
    c.sdfW = sdfW_; c.sdfH = sdfH_;
    c.sdfRadiusTL = sdfRadiusTL_; c.sdfRadiusTR = sdfRadiusTR_;
    c.sdfRadiusBR = sdfRadiusBR_; c.sdfRadiusBL = sdfRadiusBL_;
    c.sdfThickness = sdfThickness_;
    // 软边强度：录制侧就把「开关 × 强度倍数」合成一个数（0 = 硬边），
    // 回放侧直接 push，不依赖渲染线程读到的开关状态。
    c.aaOn = aaOn_ ? aaStr_ : 0.0f;
    c.rot = sdfRot_;
    // 圆角裁剪快照（<=0 = 不裁）
    c.clipRadius = (rClipR_ > 0.0f) ? rClipR_ : 0.0f;
    if (c.clipRadius > 0.0f) {
        c.clipX = rClipX_; c.clipY = rClipY_; c.clipW = rClipW_; c.clipH = rClipH_;
    }
    c.pageOn = pageTransformOn() ? 1 : 0;
    if (c.pageOn) {
        const float* m = pageInvRows();
        for (int mi = 0; mi < 9; ++mi) c.pInv[mi] = m[mi];
    }
    // 覆盖率场类型（1 图片 / 2 字体）：决定片元着色器让不让自己走软边分支。
    // 只查录制侧维护的 sdfTexKind_（不碰 textures_，不跨线程）。
    if (c.texId) {
        auto kit = sdfTexKind_.find(c.texId);
        if (kit != sdfTexKind_.end()) c.sdfKind = kit->second;
    }

    uint32_t base = (uint32_t)dv.size();
    dv.reserve(dv.size() + vcount);
    for (int i = 0; i < vcount; ++i) dv.push_back(verts[i]);   // 离屏 1:1 零缩放
    di.reserve(di.size() + icount);
    for (int i = 0; i < icount; ++i) di.push_back(base + indices[i]);

    // 【性能优化·帧内合批】非 SDF 绘制且尾 Cmd 同纹理/同裁剪/非 SDF →
    // 并入尾 Cmd（indexCount 累加即可：尾 Cmd 索引段必然连续延伸到
    // 索引池尾部——本函数只追加、Cmd 按序生成，中无空洞）。
    // 与 GL 侧合批同策略：文字（同图集）与纯色（同白纹理）各成一批，
    // SDF 因 per-draw push 常量不可合并。合批比较逻辑纹理 id（非 dset）
    // ——录制/直通两路径统一按 texId 判重，呈现时才解析 dset，
    // 保证回放与直通产生完全相同的提交序列。
    if (c.sdfMode == 0 && !dc.empty()) {
        FramePacket::VKCmd& b = dc.back();
        if (b.sdfMode == 0 && b.texId == c.texId &&
            b.scissorOn == c.scissorOn &&
            (!c.scissorOn || (b.scX == c.scX && b.scY == c.scY &&
                              b.scW == c.scW && b.scH == c.scH)) &&
            b.clipRadius == c.clipRadius &&
            (c.clipRadius <= 0.0f || (b.clipX == c.clipX && b.clipY == c.clipY &&
                                      b.clipW == c.clipW && b.clipH == c.clipH))) {
            b.indexCount += c.indexCount;
            return;
        }
    }
    dc.push_back(c);
}

void VKDevice::ensureBuffers(VkDeviceSize vbytes, VkDeviceSize ibytes) {
    if (vbytes > vboCapacity_) {
        if (vbo_) { vkDestroyBuffer(device_, vbo_, nullptr); vkFreeMemory(device_, vboMem_, nullptr); }
        VkDeviceSize cap = 65536;
        while (cap < vbytes) cap <<= 1;
        createBuffer(cap, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     vbo_, vboMem_);
        vkMapMemory(device_, vboMem_, 0, cap, 0, &vboMapped_);
        vboCapacity_ = cap;
    }
    if (ibytes > iboCapacity_) {
        if (ibo_) { vkDestroyBuffer(device_, ibo_, nullptr); vkFreeMemory(device_, iboMem_, nullptr); }
        VkDeviceSize cap = 65536;
        while (cap < ibytes) cap <<= 1;
        createBuffer(cap, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     ibo_, iboMem_);
        vkMapMemory(device_, iboMem_, 0, cap, 0, &iboMapped_);
        iboCapacity_ = cap;
    }
}

bool VKDevice::recreate() {
    VkSurfaceCapabilitiesKHR cap;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_, surface_, &cap);
    extent_ = cap.currentExtent;
    if (extent_.width == 0xFFFFFFFF) { extent_.width = 1280; extent_.height = 720; }

    uint32_t fc = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(physical_, surface_, &fc, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fc);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_, surface_, &fc, fmts.data());
    format_ = fmts[0].format;

    VkPhysicalDeviceProperties pdp;
    vkGetPhysicalDeviceProperties(physical_, &pdp);
    msaaSamples_ = VK_SAMPLE_COUNT_4_BIT;
    if (!(pdp.limits.framebufferColorSampleCounts & msaaSamples_))
        msaaSamples_ = VK_SAMPLE_COUNT_2_BIT;
    if (!(pdp.limits.framebufferColorSampleCounts & msaaSamples_))
        msaaSamples_ = VK_SAMPLE_COUNT_1_BIT;

    VkSwapchainCreateInfoKHR sci{}; sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surface_;
    // ---- Image 数量（不锁帧关键之一） ----
    // MAILBOX 语义需要 ≥3：2 个 image 时合成器持有 1 个、渲染只剩 1 个，
    // present 后再 acquire 必须等合成器释放（= 锁刷新率；实测前台 60fps/
    // 最小化 3000fps 的根因）。取 max(3, surface 最小值)，受 maxImageCount
    // 上限约束（0 = 无上限）；FIFO 模式多余 image 只增加延迟不锁帧。
    {
        uint32_t want = std::max(3u, cap.minImageCount);
        if (cap.maxImageCount > 0 && want > cap.maxImageCount) want = cap.maxImageCount;
        sci.minImageCount = want;
    }
    sci.imageFormat = format_; sci.imageColorSpace = fmts[0].colorSpace;
    sci.imageExtent = extent_; sci.imageArrayLayers = 1;
    // TRANSFER_SRC：引擎内截图（requestScreenshot）blit 源需求；
    // TRANSFER_DST：离屏渲染结果放大 blit 的目标需求（真·分辨率降档）
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = cap.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    // ---- Present mode 选择（读帧率单源：垂直同步档走 FIFO，其余不锁帧）----
    // FIFO = 队列等待刷新率（锁 60/120fps 的元凶）。默认走不锁帧链：
    // MAILBOX（三重缓冲，无撕裂不锁上限）→ IMMEDIATE（立即呈现，可能
    // 撕裂）→ FIFO（规范保证可用的最终回落）。选择基于设备实际支持
    // 列表查询，非硬编码假设——扩展性：改优先级只动此数组。
    sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    {
        // 单源读取：swapchain 创建时按档位选 present mode；运行中改档后
        // 由 F2 切后端（重建设备/swapchain）或下次启动生效，不再有环境变量开关。
        const bool wantVsync = wx::shared::fps::isVSync(wx::shared::fps::state().uiCap);
        if (!wantVsync) {
            uint32_t pmc = 0;
            vkGetPhysicalDeviceSurfacePresentModesKHR(physical_, surface_, &pmc, nullptr);
            std::vector<VkPresentModeKHR> modes(pmc);
            if (pmc > 0 &&
                vkGetPhysicalDeviceSurfacePresentModesKHR(physical_, surface_, &pmc, modes.data()) == VK_SUCCESS) {
                const VkPresentModeKHR pref[] = { VK_PRESENT_MODE_MAILBOX_KHR,
                                                 VK_PRESENT_MODE_IMMEDIATE_KHR };
                for (VkPresentModeKHR want : pref) {
                    bool found = false;
                    for (VkPresentModeKHR m : modes)
                        if (m == want) { sci.presentMode = m; found = true; break; }
                    if (found) break;
                }
            }
        }
    }
    sci.clipped = VK_TRUE;
    if (vkCreateSwapchainKHR(device_, &sci, nullptr, &swapchain_) != VK_SUCCESS) return false;

    uint32_t ic = 0; vkGetSwapchainImagesKHR(device_, swapchain_, &ic, nullptr);
    images_.resize(ic); vkGetSwapchainImagesKHR(device_, swapchain_, &ic, images_.data());
    // 交换链 image 仅作 blit 目标 + present：不再需要 per-image view/fb
    //（离屏渲染唯一 fb 由 renderPass 就绪后 ensureOffscreen 创建）

    // ---- renderPass：att0=MSAA 渲染、att1=resolve 到离屏 offscreen ----
    // offscreen 的 finalLayout=TRANSFER_SRC（presentImpl 直接 blit 到交换链）
    VkAttachmentDescription atts[2] = {};
    atts[0].format = format_;
    atts[0].samples = msaaSamples_;
    atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    atts[0].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    atts[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    atts[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    atts[1].format = format_;
    atts[1].samples = VK_SAMPLE_COUNT_1_BIT;
    atts[1].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    atts[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    atts[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    atts[1].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference colorRef{}; colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference resolveRef{}; resolveRef.attachment = 1;
    resolveRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkSubpassDescription sp{}; sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1; sp.pColorAttachments = &colorRef;
    sp.pResolveAttachments = &resolveRef;
    VkRenderPassCreateInfo rpi{}; rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpi.attachmentCount = 2; rpi.pAttachments = atts;
    rpi.subpassCount = 1; rpi.pSubpasses = &sp;
    vkCreateRenderPass(device_, &rpi, nullptr, &renderPass_);

    // 离屏目标（image 幂等：尺寸未变跳过重建）+ 唯一 fb（renderPass 就绪）
    ensureOffscreen();
    return true;
}

// ============================================================
// 离屏渲染目标（真·分辨率降档核心）
//
// 资源：msaaImage_（MSAA 渲染附件）+ offscreenImage_（resolve 目标，
// 亦即 presentImpl blit 到交换链的源）+ fb_（唯一离屏 framebuffer）。
// 尺寸 = 光栅像素尺寸 pixelW() x pixelH()（画质档；跟随窗口=物理），
// NDC/裁剪仍按逻辑尺寸 tw_/th_ 映射到这块离屏目标，布局零感知。
// 与交换链尺寸解耦——交换链重建/窗口 resize 不触发本函数重建（幂等），
// 两个 set*Size 尺寸变化才重建（presentImpl 渲染线程 GPU 空闲点消费）。
// fb_ 依赖 renderPass_：recreate() 重建 rp 后必调本函数重建 fb。
// ============================================================
// ============================================================
// 3D 世界背景目标（VU）：世界渲进 worldColor_，UI 当底图采样
//
// 与 textures_ 分离管理（不进纹理回收路径），presentImpl 对 worldTexId_
// 走专用 dset 分支。颜色格式固定 RGBA8（UI 采样管线唯一格式），深度
// D32_SFLOAT（世界需要深度测试）。尺寸变化整组重建（GPU 空闲点）。
// 调用方：宿主在进世界 / 窗口尺寸变化时调；必须在地设备空闲（单线程
// 直通或渲染线程竞态外）——VU 世界强制单线程，故主线程调用安全。
// ============================================================
void VKDevice::shutdown() {
    if (!instance_) return;
    if (device_) vkDeviceWaitIdle(device_);

    for (auto& kv : textures_) freeTexture(kv.second);
    textures_.clear();
    for (auto& t : retired_) freeTexture(t);
    retired_.clear();

    if (vbo_) vkDestroyBuffer(device_, vbo_, nullptr);
    if (vboMem_) vkFreeMemory(device_, vboMem_, nullptr);
    if (ibo_) vkDestroyBuffer(device_, ibo_, nullptr);
    if (iboMem_) vkFreeMemory(device_, iboMem_, nullptr);
    vbo_ = ibo_ = VK_NULL_HANDLE; vboMapped_ = iboMapped_ = nullptr;

    if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
    destroyFsaa();   // 必须在 descPool_ 之前（fsaaDset_ 从这里分配）
    if (pipelineLayout_) vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
    if (descLayout_) vkDestroyDescriptorSetLayout(device_, descLayout_, nullptr);
    if (descPool_) vkDestroyDescriptorPool(device_, descPool_, nullptr);
    if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
    pipeline_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    descLayout_ = VK_NULL_HANDLE;
    descPool_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;

    if (fence_) vkDestroyFence(device_, fence_, nullptr);
    if (renderFinished_) vkDestroySemaphore(device_, renderFinished_, nullptr);
    if (imageAvailable_) vkDestroySemaphore(device_, imageAvailable_, nullptr);
    if (cmdPool_) vkDestroyCommandPool(device_, cmdPool_, nullptr);
    // 离屏渲染目标（独立于交换链生命周期，最终统一回收）
    if (fb_) vkDestroyFramebuffer(device_, fb_, nullptr);
    fb_ = VK_NULL_HANDLE;
    if (msaaView_) vkDestroyImageView(device_, msaaView_, nullptr);
    if (msaaImage_) vkDestroyImage(device_, msaaImage_, nullptr);
    if (msaaMem_) vkFreeMemory(device_, msaaMem_, nullptr);
    msaaView_ = VK_NULL_HANDLE; msaaImage_ = VK_NULL_HANDLE; msaaMem_ = VK_NULL_HANDLE;
    if (offscreenView_) vkDestroyImageView(device_, offscreenView_, nullptr);
    if (offscreenImage_) vkDestroyImage(device_, offscreenImage_, nullptr);
    if (offscreenMem_) vkFreeMemory(device_, offscreenMem_, nullptr);
    offscreenView_ = VK_NULL_HANDLE; offscreenImage_ = VK_NULL_HANDLE;
    offscreenMem_ = VK_NULL_HANDLE;
    // 截图 staging（懒创建资源，随设备销毁）
    if (shotImg_ != VK_NULL_HANDLE) vkDestroyImage(device_, shotImg_, nullptr);
    if (shotMem_ != VK_NULL_HANDLE) vkFreeMemory(device_, shotMem_, nullptr);
    shotImg_ = VK_NULL_HANDLE; shotMem_ = VK_NULL_HANDLE;
    // 3D 世界背景目标（独立于纹理表，单独回收；dset 随 descPool_ 一起销毁，
    // 这里只回收 image/view/memory，pool 在下方统一销毁）
    if (worldColorView_) vkDestroyImageView(device_, worldColorView_, nullptr);
    if (worldColor_) vkDestroyImage(device_, worldColor_, nullptr);
    if (worldColorMem_) vkFreeMemory(device_, worldColorMem_, nullptr);
    if (worldDepthView_) vkDestroyImageView(device_, worldDepthView_, nullptr);
    if (worldDepth_) vkDestroyImage(device_, worldDepth_, nullptr);
    if (worldDepthMem_) vkFreeMemory(device_, worldDepthMem_, nullptr);
    worldColorView_ = VK_NULL_HANDLE;
    worldColor_ = VK_NULL_HANDLE;
    worldColorMem_ = VK_NULL_HANDLE;
    worldDepthView_ = VK_NULL_HANDLE;
    worldDepth_ = VK_NULL_HANDLE;
    worldDepthMem_ = VK_NULL_HANDLE;
    worldDset_ = VK_NULL_HANDLE; worldTexId_ = 0; worldW_ = worldH_ = 0;
    destroySwapchainDeps();
    if (device_) vkDestroyDevice(device_, nullptr);
    if (surface_) vkDestroySurfaceKHR(instance_, surface_, nullptr);
    if (instance_) vkDestroyInstance(instance_, nullptr);
    instance_ = VK_NULL_HANDLE; ready_ = false;
}

void VKDevice::resize(int w, int h) {
    if (!ready_) return;
    if (ThreadScheduler::get().multithread()) {
        // 多线程：渲染线程可能正在回放本设备（presentImpl 提交中），
        // 立即 vkDeviceWaitIdle + 销毁交换链会与回放竞争。只挂请求，
        // presentImpl 开头由渲染线程串行消费（回放本身就在渲染线程，
        // 与提交天然互斥；recreate 内部从 surface capabilities 取新尺寸）
        (void)w; (void)h;
        resizePending_ = true;
        return;
    }
    vkDeviceWaitIdle(device_);
    destroySwapchainDeps();
    recreate();
}

#else // no Vulkan SDK

bool VKDevice::init(void*, int, int) {
    UI_LOG_ERROR("Vulkan backend not built (no Vulkan SDK). Reconfigure with -DUIENGINE_BUILD_VULKAN=ON and install the SDK.");
    return false;
}
void VKDevice::shutdown() {}
void VKDevice::resize(int, int) {}
void VKDevice::beginFrame() {}
void VKDevice::endFrame()   {}
void VKDevice::present()    {}
void VKDevice::clear(const Color& c) { clearColor_ = c; }
void VKDevice::setViewport(int, int, int, int) {}
void VKDevice::setScissorRect(int, int, int, int) {}
void VKDevice::resetScissorRect() {}
void VKDevice::pushScissorRect(int, int, int, int) {}
void VKDevice::popScissorRect() {}
void VKDevice::setRoundClip(float, float, float, float, float) {}
void VKDevice::clearRoundClip() {}
void VKDevice::setAAEnabled(bool) {}
void VKDevice::setSDFParams(int, float, float, float, float, float, float, float, float, float) {}
void VKDevice::setTargetSize(int, int) {}   // 渲染目标尺寸（stub：无 VK 资源）
void VKDevice::setPixelSize(int, int)  {}   // 光栅像素尺寸（stub：无 VK 资源）
void VKDevice::setRecording(FramePacket* pkt) { (void)pkt; }
void VKDevice::replay(const FramePacket& pkt) { (void)pkt; }
void VKDevice::requestScreenshot(const char* tag) { (void)tag; }
uint32_t VKDevice::createTexture(int, int, const uint8_t*) { return 0; }
uint32_t VKDevice::createSdfTexture(int, int, const uint8_t*, int) { return 0; }   // stub：无 VK 资源
void VKDevice::destroyTexture(uint32_t) {}
void VKDevice::drawTrianglesRaw(const Vertex*, int, const uint32_t*, int, uint32_t, bool) {
    if (!drawWarned_) { UI_LOG_WARN("Vulkan stub drawTriangles"); drawWarned_ = true; }
}

#endif

} // namespace ui
