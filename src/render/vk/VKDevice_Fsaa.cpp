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

bool VKDevice::buildFsaaStatics() {
    VkAttachmentDescription att{};
    att.format = format_;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;   // 整屏覆盖，无需保留旧内容
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;   // 直接给 blit 用
    VkAttachmentReference ref{};
    ref.attachment = 0; ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkSubpassDescription sp{};
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1; sp.pColorAttachments = &ref;
    VkRenderPassCreateInfo rpi{};
    rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpi.attachmentCount = 1; rpi.pAttachments = &att;
    rpi.subpassCount = 1; rpi.pSubpasses = &sp;
    if (vkCreateRenderPass(device_, &rpi, nullptr, &fsaaPass_) != VK_SUCCESS) {
        UI_LOG_ERROR("FSAA: render pass 创建失败（回退到无 FSAA 上屏）");
        fsaaPass_ = VK_NULL_HANDLE;
        return false;
    }

    VkDescriptorSetLayoutBinding b{};
    b.binding = 0; b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1; b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dli{};
    dli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dli.bindingCount = 1; dli.pBindings = &b;
    vkCreateDescriptorSetLayout(device_, &dli, nullptr, &fsaaDsl_);

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.offset = 0; pcr.size = 12;   // vec2 uTexel + float uStrength
    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1; pli.pSetLayouts = &fsaaDsl_;
    pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pcr;
    vkCreatePipelineLayout(device_, &pli, nullptr, &fsaaPL_);

    auto loadShader = [&](const uint32_t* code, size_t bytes) {
        VkShaderModuleCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        ci.codeSize = bytes; ci.pCode = code;
        VkShaderModule m;
        vkCreateShaderModule(device_, &ci, nullptr, &m);
        return m;
    };
    VkShaderModule vs = loadShader(kUI_Fsaa_Vert_SPV, sizeof(kUI_Fsaa_Vert_SPV));
    VkShaderModule fs = loadShader(kUI_Fsaa_Frag_SPV, sizeof(kUI_Fsaa_Frag_SPV));

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = vs; stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fs; stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vis{};   // 顶点全由 gl_VertexIndex 生成
    vis.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo ias{};
    ias.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ias.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyns{};
    dyns.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyns.dynamicStateCount = 2; dyns.pDynamicStates = dyn;

    VkPipelineViewportStateCreateInfo vps{};
    vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1; vps.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo dss{};
    dss.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    dss.depthTestEnable = VK_FALSE;

    VkPipelineColorBlendAttachmentState cb{};   // 整层替换：不混合
    cb.blendEnable = VK_FALSE;
    cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cbs{};
    cbs.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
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
    gpi.layout = fsaaPL_;
    gpi.renderPass = fsaaPass_;
    gpi.subpass = 0;
    const bool ok = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpi,
                                              nullptr, &fsaaPipe_) == VK_SUCCESS;
    vkDestroyShaderModule(device_, vs, nullptr);
    vkDestroyShaderModule(device_, fs, nullptr);
    if (!ok) {
        UI_LOG_ERROR("FSAA: pipeline 创建失败（回退到无 FSAA 上屏）");
        destroyFsaa();
        return false;
    }
    return true;
}

// 目标图 / fb：尺寸变化重建（先等 GPU 空闲，再统一拆旧的）
bool VKDevice::buildFsaaTarget(uint32_t w, uint32_t h) {
    vkDeviceWaitIdle(device_);
    if (fsaaDset_) { vkFreeDescriptorSets(device_, descPool_, 1, &fsaaDset_); fsaaDset_ = VK_NULL_HANDLE; }
    if (fsaaFb_) { vkDestroyFramebuffer(device_, fsaaFb_, nullptr); fsaaFb_ = VK_NULL_HANDLE; }
    if (fsaaView_) { vkDestroyImageView(device_, fsaaView_, nullptr); fsaaView_ = VK_NULL_HANDLE; }
    if (fsaaImage_) { vkDestroyImage(device_, fsaaImage_, nullptr); fsaaImage_ = VK_NULL_HANDLE; }
    if (fsaaMem_) { vkFreeMemory(device_, fsaaMem_, nullptr); fsaaMem_ = VK_NULL_HANDLE; }
    fsaaW_ = 0; fsaaH_ = 0;

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format_;
    ii.extent = { w, h, 1 };
    ii.mipLevels = 1; ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(device_, &ii, nullptr, &fsaaImage_) != VK_SUCCESS) {
        fsaaImage_ = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements req; vkGetImageMemoryRequirements(device_, fsaaImage_, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = findMemoryType(physical_, req.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkAllocateMemory(device_, &mai, nullptr, &fsaaMem_);
    vkBindImageMemory(device_, fsaaImage_, fsaaMem_, 0);

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = fsaaImage_; vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format_; vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCreateImageView(device_, &vi, nullptr, &fsaaView_);

    VkFramebufferCreateInfo fbi{};
    fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbi.renderPass = fsaaPass_;
    fbi.attachmentCount = 1; fbi.pAttachments = &fsaaView_;
    fbi.width = w; fbi.height = h; fbi.layers = 1;
    vkCreateFramebuffer(device_, &fbi, nullptr, &fsaaFb_);
    fsaaW_ = w; fsaaH_ = h;
    return true;
}

// 描述符集：指向 offscreen（offscreen 重建后 view 会变，一并重写）
bool VKDevice::buildFsaaSet() {
    VkDescriptorSetAllocateInfo dai{};
    dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dai.descriptorPool = descPool_; dai.descriptorSetCount = 1;
    dai.pSetLayouts = &fsaaDsl_;
    if (vkAllocateDescriptorSets(device_, &dai, &fsaaDset_) != VK_SUCCESS) {
        fsaaDset_ = VK_NULL_HANDLE;
        return false;
    }
    VkDescriptorImageInfo dimg{};
    dimg.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    dimg.imageView = offscreenView_;
    dimg.sampler = sampler_;
    VkWriteDescriptorSet wd{};
    wd.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    wd.dstSet = fsaaDset_; wd.dstBinding = 0; wd.descriptorCount = 1;
    wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wd.pImageInfo = &dimg;
    vkUpdateDescriptorSets(device_, 1, &wd, 0, nullptr);
    return true;
}

bool VKDevice::ensureFsaa() {
    if (!device_) return false;
    const uint32_t w = (uint32_t)pixelW(), h = (uint32_t)pixelH();
    if (w == 0 || h == 0) return false;
    // 三段各自「缺就建」，顺序不能反：管线要 render pass/set layout，
    // fb 要 render pass，描述符集要 set layout
    if (fsaaPass_ == VK_NULL_HANDLE && !buildFsaaStatics()) return false;
    if ((fsaaImage_ == VK_NULL_HANDLE || fsaaW_ != w || fsaaH_ != h) &&
        !buildFsaaTarget(w, h)) return false;
    if (fsaaDset_ == VK_NULL_HANDLE && !buildFsaaSet()) return false;
    return true;
}


void VKDevice::destroyFsaa() {
    if (!device_) return;
    if (fsaaDset_) { vkFreeDescriptorSets(device_, descPool_, 1, &fsaaDset_); fsaaDset_ = VK_NULL_HANDLE; }
    if (fsaaFb_) { vkDestroyFramebuffer(device_, fsaaFb_, nullptr); fsaaFb_ = VK_NULL_HANDLE; }
    if (fsaaView_) { vkDestroyImageView(device_, fsaaView_, nullptr); fsaaView_ = VK_NULL_HANDLE; }
    if (fsaaImage_) { vkDestroyImage(device_, fsaaImage_, nullptr); fsaaImage_ = VK_NULL_HANDLE; }
    if (fsaaMem_) { vkFreeMemory(device_, fsaaMem_, nullptr); fsaaMem_ = VK_NULL_HANDLE; }
    if (fsaaPipe_) { vkDestroyPipeline(device_, fsaaPipe_, nullptr); fsaaPipe_ = VK_NULL_HANDLE; }
    if (fsaaPL_) { vkDestroyPipelineLayout(device_, fsaaPL_, nullptr); fsaaPL_ = VK_NULL_HANDLE; }
    if (fsaaDsl_) { vkDestroyDescriptorSetLayout(device_, fsaaDsl_, nullptr); fsaaDsl_ = VK_NULL_HANDLE; }
    if (fsaaPass_) { vkDestroyRenderPass(device_, fsaaPass_, nullptr); fsaaPass_ = VK_NULL_HANDLE; }
    fsaaW_ = 0; fsaaH_ = 0;
}

void VKDevice::destroySwapchainDeps() {
    // fb 依赖 renderPass：先 fb 后 rp（离屏 fb 不绑交换链 image，但随
    // renderPass 生命周期重建；msaa/offscreen image 归 ensureOffscreen
    // 管理，不随交换链销毁——尺寸与交换链解耦）
    if (fb_) vkDestroyFramebuffer(device_, fb_, nullptr);
    fb_ = VK_NULL_HANDLE;

    images_.clear();
    if (renderPass_) vkDestroyRenderPass(device_, renderPass_, nullptr);
    renderPass_ = VK_NULL_HANDLE;
    if (swapchain_) vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

#endif // UI_VK_ON
} // namespace ui
