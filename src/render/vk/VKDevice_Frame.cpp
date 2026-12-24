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

void VKDevice::beginFrame() {
    if (rec_) {
        // 录制模式：清帧包 VK 载荷（RenderThread acquire 已整包 reset，
        // 此处与直通路径对称清几何）。texCmdsRec_ 不清——帧外（两帧
        // 之间）烘焙产生的纹理命令必须随下一包移交，否则纹理丢失
        rec_->vkCmds.clear();
        rec_->verts.clear();
        rec_->indices.clear();
    } else {
        verts_.clear(); indices_.clear(); cmds_.clear();
    }
    scStack_.clear(); scOn_ = false;   // 帧级防御：裁剪栈失衡不跨帧累积
}
void VKDevice::endFrame()   {}

void VKDevice::setRecording(FramePacket* pkt) {
    // 切换录制目标。texCmdsRec_ 刻意不清空：模式切换（pause 同步点）
    // 时若有未移交的纹理命令，保留到下一次录制随包移交——这些命令
    // 对应的逻辑 id 已返回给调用方（字体图集等），丢弃创建命令会让
    // 后续绘制永久回退白纹理（文字消失）
    rec_ = pkt;
}

void VKDevice::present() {
    if (!ready_) return;
    if (rec_) {
        // 录制模式：VK 载荷打包移交（清屏色快照 + 帧内外累积的纹理
        // 命令），GPU 提交由渲染线程 replay 执行——本函数零 VK 调用。
        // move 后显式 clear 保证源容器回到确定的空状态
        rec_->vkCr = clearColor_.r; rec_->vkCg = clearColor_.g;
        rec_->vkCb = clearColor_.b; rec_->vkCa = clearColor_.a;
        rec_->vkTexCmds = std::move(texCmdsRec_);
        texCmdsRec_.clear();
        return;
    }
    presentImpl(verts_, indices_, cmds_, clearColor_);
}

// ============================================================
// 帧提交实现（渲染线程执行；数据源参数化）
//
// 直通路径：数据来自成员（verts_/indices_/cmds_，主线程 present 调用）；
// 回放路径：数据来自帧包（replay 转发，渲染线程调用）。
// 两路径执行完全相同的 VK 调用序列 → 渲染效果逐位一致。
// dset 解析统一在此处按逻辑 texId 查 textures_（0=白纹理；查不到
// 回退白纹理——与旧直通路径的回退语义一致）。
// ============================================================
void VKDevice::presentImpl(const std::vector<Vertex>& verts,
                           const std::vector<uint32_t>& indices,
                           const std::vector<FramePacket::VKCmd>& cmds,
                           const Color& clearColor) {
    // 多线程 resize 请求消费（渲染线程串行执行——与回放/提交天然互斥；
    // 单线程路径 resize() 已立即重建，此处恒 false 零开销）
    if (resizePending_.exchange(false)) {
        vkDeviceWaitIdle(device_);
        destroySwapchainDeps();
        recreate();
    }
    // 帧同步顺序（必须）：先等上一帧提交完成，再 acquire 下一张图。
    // 反例：先 acquire 再 wait fence → imageAvailable_ 可能仍有未完成的
    // wait 操作，触发 VUID-vkAcquireNextImageKHR-semaphore-01779（校验层
    // 报「Semaphore must not have any pending operations」）。
    vkWaitForFences(device_, 1, &fence_, VK_TRUE, UINT64_MAX);

    uint32_t idx = 0;
    VkResult r = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX,
        imageAvailable_, VK_NULL_HANDLE, &idx);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
        // fence 保持「已信号」：本帧没有 submit，也没有 Reset，下一帧 wait
        // 立即返回，不会死等；swapchain 重建后继续。
        resize(extent_.width, extent_.height); return;
    }
    if (r != VK_SUCCESS) return;

    vkResetFences(device_, 1, &fence_);

    // 渲染目标尺寸变更消费（setTargetSize 跨线程置位；此处 GPU 空闲——
    // fence 已等，ensureOffscreen 内部重建 msaa/offscreen + fb）
    if (targetDirty_.exchange(false, std::memory_order_acquire))
        ensureOffscreen();
    if (fb_ == VK_NULL_HANDLE) return;   // 离屏目标缺失：跳过本帧（异常防御）

    if (!verts.empty() && !indices.empty()) {
        VkDeviceSize vbytes = verts.size() * sizeof(Vertex);
        VkDeviceSize ibytes = indices.size() * sizeof(uint32_t);
        ensureBuffers(vbytes, ibytes);
        if (!vboMapped_ || !iboMapped_) return;   // 缓冲分配失败：跳过本帧
        std::memcpy(vboMapped_, verts.data(), (size_t)vbytes);
        std::memcpy(iboMapped_, indices.data(), (size_t)ibytes);
    }

    vkResetCommandBuffer(cmd_, 0);
    VkCommandBufferBeginInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd_, &bi);
    VkClearValue cv{}; cv.color.float32[0] = clearColor.r;
    cv.color.float32[1] = clearColor.g; cv.color.float32[2] = clearColor.b;
    cv.color.float32[3] = clearColor.a;
    VkRenderPassBeginInfo rpbi{}; rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = renderPass_; rpbi.framebuffer = fb_;   // 离屏 fb（光栅尺寸）
    rpbi.renderArea.extent = { (uint32_t)pixelW(), (uint32_t)pixelH() };
    rpbi.clearValueCount = 1; rpbi.pClearValues = &cv;
    vkCmdBeginRenderPass(cmd_, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);

    VkViewport vp{};
    vp.width = (float)pixelW(); vp.height = (float)pixelH();   // 渲染目标=真实光栅像素尺寸
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd_, 0, 1, &vp);
    VkRect2D sc{}; sc.extent = { (uint32_t)pixelW(), (uint32_t)pixelH() };
    vkCmdSetScissor(cmd_, 0, 1, &sc);

    if (!verts.empty() && !indices.empty()) {
        VkDeviceSize offsets[1] = { 0 };
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vbo_, offsets);
        vkCmdBindIndexBuffer(cmd_, ibo_, 0, VK_INDEX_TYPE_UINT32);

        // 布局与 UI.vert / UI.frag 的 PC 块逐字段一致（128 字节 = Vulkan 保底上限，偏移全部对齐）
        struct PushData {
            float resX, resY;                 // 0,4    uResolution
            int   sdfMode;                    // 8      uSDFMode
            int   flags;                      // 12     uFlags（bit0 pageOn / bits1-2 sdfKind / bit3 texAA / bit4 fontAA）
            float rectX, rectY, rectW, rectH; // 16..28 uRectPos / uRectSize
            float radiusTL, radiusTR, radiusBR, radiusBL;  // 32..44
            float borderThickness;            // 48
            float aaOn;                       // 52     uAAOn（强度倍数，0 = 硬边）
            float sdfRot;                     // 56     uSDFRot
            float pageInv[9];                 // 60..92 uPageInv[9]
            float texAAStr;                   // 96     uTexAAStr
            float fontAAStr;                  // 100    uFontAAStr
            float clipRadius;                 // 104    圆角裁剪半径（<=0 = 不裁）
            float pad0;                       // 108
            float clipX, clipY, clipW, clipH; // 112..124 uClipRect（vec4，16 字节对齐）
        } pd;
        static_assert(sizeof(PushData) == 128, "push constant 布局必须与 UI.vert/UI.frag 的 PC 块一致（128 字节上限）");
        pd.resX = (float)tw_;               // NDC 基准=离屏逻辑尺寸
        pd.resY = (float)th_;
        pd.texAAStr = aaTexStr_;
        pd.fontAAStr = aaFontStr_;
        pd.pad0 = 0.0f;
        for (auto& c : cmds) {
            // 逻辑纹理 id → dset（渲染线程侧映射；0=白纹理；
            // 查不到回退白纹理，连白纹理都没有则丢弃该批——异常态防御）
            // worldTexId_ 专用分支：世界背景目标不在 textures_ 里（不被纹理
            // 回收路径误删），直接用 ensureWorldTarget 建的 dset。
            VkDescriptorSet dset = VK_NULL_HANDLE;
            if (c.texId && c.texId == worldTexId_ && worldDset_ != VK_NULL_HANDLE) {
                dset = worldDset_;
            } else {
                uint32_t tid = c.texId ? c.texId : whiteTexId_;
                auto it = textures_.find(tid);
                if (it == textures_.end()) {
                    it = textures_.find(whiteTexId_);
                    if (it == textures_.end()) continue;
                }
                dset = it->second.dset;
            }
            pd.sdfMode = c.sdfMode;
            pd.rectX = c.sdfX; pd.rectY = c.sdfY;
            pd.rectW = c.sdfW; pd.rectH = c.sdfH;
            pd.radiusTL = c.sdfRadiusTL; pd.radiusTR = c.sdfRadiusTR;
            pd.radiusBR = c.sdfRadiusBR; pd.radiusBL = c.sdfRadiusBL;
            pd.borderThickness = c.sdfThickness;
            pd.aaOn = c.aaOn;                 // 录制侧已合成为「强度倍数」，0 = 硬边
            pd.sdfRot = c.rot;
            // 位打包：bit0 pageOn / bits1-2 sdfKind / bit3 texAA / bit4 fontAA（设备级 AA 开关整帧同一份）
            pd.flags = (c.pageOn ? 1 : 0) | ((int)(c.sdfKind & 3) << 1) |
                       (aaTex_ ? 8 : 0) | (aaFont_ ? 16 : 0);
            for (int mi = 0; mi < 9; ++mi) pd.pageInv[mi] = c.pInv[mi];
            // 圆角裁剪（逐命令快照）：clipRadius<=0 = 不裁
            pd.clipRadius = (c.clipRadius > 0.0f) ? c.clipRadius : -1.0f;
            pd.clipX = c.clipX; pd.clipY = c.clipY; pd.clipW = c.clipW; pd.clipH = c.clipH;
            vkCmdPushConstants(cmd_, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(PushData), &pd);
            // 裁剪：按 Cmd 快照设置（VK 帧缓冲原点左上，无需 Y 翻转；
            // 手动 clamp 到离屏目标范围，完全在外 → 0 尺寸丢弃）
            // 逻辑裁剪坐标 → 离屏光栅像素坐标（画质档比例换算，1:1 逐位不变）
            const int pW = pixelW(), pH = pixelH();
            const float kx = tw_ > 0 ? (float)pW / tw_ : 1.0f;
            const float ky = th_ > 0 ? (float)pH / th_ : 1.0f;
            VkRect2D rs{};
            if (c.scissorOn) {
                int x0 = (int)(c.scX * kx + 0.5f); if (x0 < 0) x0 = 0;
                int y0 = (int)(c.scY * ky + 0.5f); if (y0 < 0) y0 = 0;
                int x1 = (int)((c.scX + c.scW) * kx + 0.5f); if (x1 > pW) x1 = pW;
                int y1 = (int)((c.scY + c.scH) * ky + 0.5f); if (y1 > pH) y1 = pH;
                if (x1 > x0 && y1 > y0) {
                    rs.offset = {x0, y0};
                    rs.extent = {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
                }
            } else {
                rs.extent = { (uint32_t)pW, (uint32_t)pH };
            }
            vkCmdSetScissor(cmd_, 0, 1, &rs);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                    0, 1, &dset, 0, nullptr);
            vkCmdDrawIndexed(cmd_, c.indexCount, 1, c.indexOffset, 0, 0);
        }
    }

    vkCmdEndRenderPass(cmd_);

    // ---- 全屏 FSAA（FXAA）后处理：offscreen → fsaaImage_ ----
    // 与 GL 的 blitToScreen(fsaa, strength) 同一语义：开关关或强度 0 时整条
    // 通道不跑，present 直接 blit offscreen（逐位不变）。
    VkImage       blitSrcImage  = offscreenImage_;
    VkImageLayout blitSrcLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    if (fsaaOn_ && fsaaStr_ > 0.0f && ensureFsaa()) {
        // offscreen：TRANSFER_SRC（rp finalLayout）→ SHADER_READ_ONLY 供采样
        transitionImageLayout(cmd_, offscreenImage_,
                              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        VkRenderPassBeginInfo fbi{};
        fbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        fbi.renderPass = fsaaPass_; fbi.framebuffer = fsaaFb_;
        fbi.renderArea.extent = { (uint32_t)pixelW(), (uint32_t)pixelH() };
        vkCmdBeginRenderPass(cmd_, &fbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fsaaPipe_);
        VkViewport fvp{};
        fvp.width = (float)pixelW(); fvp.height = (float)pixelH();
        fvp.minDepth = 0.0f; fvp.maxDepth = 1.0f;
        vkCmdSetViewport(cmd_, 0, 1, &fvp);
        VkRect2D fsc{}; fsc.extent = { (uint32_t)pixelW(), (uint32_t)pixelH() };
        vkCmdSetScissor(cmd_, 0, 1, &fsc);
        struct FsaaPush { float tx, ty; float str; } fp;
        fp.tx = 1.0f / (float)pixelW();
        fp.ty = 1.0f / (float)pixelH();
        fp.str = fsaaStr_ < 0.0f ? 0.0f : (fsaaStr_ > 1.0f ? 1.0f : fsaaStr_);
        vkCmdPushConstants(cmd_, fsaaPL_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(FsaaPush), &fp);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fsaaPL_,
                                0, 1, &fsaaDset_, 0, nullptr);
        vkCmdDraw(cmd_, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd_);
        blitSrcImage  = fsaaImage_;
        blitSrcLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }

    // ---- 离屏画面 → 交换链 image（真·分辨率降档的呈现通路）----
    // offscreen 已由 renderPass finalLayout 转 TRANSFER_SRC（零屏障）；
    // 交换链 image acquire 后布局未定（UNDEFINED/PRESENT_SRC 均可能），
    // 用 UNDEFINED→TRANSFER_DST 转换（内容不保——本帧整体覆盖 blit）。
    // 1:1（跟随窗口）= NEAREST 逐位一致；非 1:1（强制档）= LINEAR 缩放。
    {
        const bool same = ((uint32_t)pixelW() == extent_.width && (uint32_t)pixelH() == extent_.height);
        VkImageMemoryBarrier toDst{};
        toDst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toDst.srcAccessMask = 0;
        toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.image = images_[idx];
        toDst.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &toDst);
        VkImageBlit blit{};
        blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        blit.srcOffsets[0] = { 0, 0, 0 };
        blit.srcOffsets[1] = { pixelW(), pixelH(), 1 };
        blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        blit.dstOffsets[0] = { 0, 0, 0 };
        blit.dstOffsets[1] = { (int32_t)extent_.width, (int32_t)extent_.height, 1 };
        vkCmdBlitImage(cmd_, blitSrcImage, blitSrcLayout,
                       images_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       1, &blit, same ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
        VkImageMemoryBarrier toPresent{};
        toPresent.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toPresent.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toPresent.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = images_[idx];
        toPresent.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &toPresent);
    }

    // ---- 截图消费（请求标记原子取走）：renderPass 完成后 blit 交换链
    //      image → 线性 staging；present 提交后等 fence 读回落盘。
    //      放 renderPass 后保证读的是本帧完成内容；blit 前后布局屏障
    //      转换（PRESENT_SRC ↔ TRANSFER_SRC）。----
    const bool wantShot = shotReq_.exchange(false, std::memory_order_acquire);
    if (wantShot) {
        ensureShotStaging();
        if (shotImg_ != VK_NULL_HANDLE) {
            VkImageMemoryBarrier b[2]{};
            b[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b[0].srcAccessMask = VK_ACCESS_MEMORY_READ_BIT;
            b[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            b[0].oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            b[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            b[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[0].image = images_[idx];
            b[0].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            b[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b[1].srcAccessMask = 0;
            b[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[1].image = shotImg_;
            b[1].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                                 0, nullptr, 0, nullptr, 2, b);
            // blit 正序（VK image 坐标原点在左上——线性 staging 行序即
            // 屏幕顶部序，读回无需翻转；与 GL 路径的翻 Y 语义对齐）
            VkImageBlit blit{};
            blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            blit.srcOffsets[0] = { 0, 0, 0 };
            blit.srcOffsets[1] = { (int32_t)extent_.width, (int32_t)extent_.height, 1 };
            blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            blit.dstOffsets[0] = { 0, 0, 0 };
            blit.dstOffsets[1] = { (int32_t)extent_.width, (int32_t)extent_.height, 1 };
            vkCmdBlitImage(cmd_, images_[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           shotImg_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &blit, VK_FILTER_NEAREST);
            // 布局回转：交换链回 PRESENT_SRC（present 需要）；staging
            // 转 GENERAL（host map 读）
            b[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            b[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
            b[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            b[0].newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            b[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b[1].dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            b[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
                                 0, nullptr, 0, nullptr, 2, b);
        }
    }

    vkEndCommandBuffer(cmd_);

    VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si{}; si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1; si.pWaitSemaphores = &imageAvailable_;
    si.pWaitDstStageMask = &wait;
    si.commandBufferCount = 1; si.pCommandBuffers = &cmd_;
    si.signalSemaphoreCount = 1; si.pSignalSemaphores = &renderFinished_;
    VkResult shotSubmit = vkQueueSubmit(queue_, 1, &si, fence_);
    if (wantShot && shotSubmit != VK_SUCCESS)
        UI_LOG_ERROR("[vk][shot] vkQueueSubmit failed: %d", (int)shotSubmit);

    VkPresentInfoKHR pi{}; pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &renderFinished_;
    pi.swapchainCount = 1; pi.pSwapchains = &swapchain_; pi.pImageIndices = &idx;
    VkResult shotPresent = vkQueuePresentKHR(queue_, &pi);
    if (wantShot && shotPresent != VK_SUCCESS)
        UI_LOG_ERROR("[vk][shot] vkQueuePresentKHR failed: %d", (int)shotPresent);

    // 截图读回：blit 已随本帧提交，等 fence（GPU 完成）后 map staging
    // → 按格式重排（B8G8R8A8 交换 R/B）+ 去 alpha → 公共 PNG 落盘
    if (wantShot && shotImg_ != VK_NULL_HANDLE) {
        VkResult wr = vkWaitForFences(device_, 1, &fence_, VK_TRUE, 3000000000ULL);
        if (wr != VK_SUCCESS) {
            UI_LOG_ERROR("[vk][shot] wait fence failed/timeout: %d", (int)wr);   // 防卡死：超时放弃本张
        } else {
            void* mapped = nullptr;
            if (vkMapMemory(device_, shotMem_, 0, VK_WHOLE_SIZE, 0, &mapped) == VK_SUCCESS) {
                const uint32_t w = extent_.width, h = extent_.height;
                const bool bgra = (format_ == VK_FORMAT_B8G8R8A8_UNORM);
                std::vector<uint8_t> rgb((size_t)w * h * 3);
                const uint8_t* src = (const uint8_t*)mapped;
                for (uint32_t y = 0; y < h; ++y) {
                    const uint8_t* row = src + (size_t)y * w * 4;
                    uint8_t* dst = rgb.data() + (size_t)y * w * 3;
                    for (uint32_t x = 0; x < w; ++x) {
                        dst[x * 3 + 0] = row[bgra ? x * 4 + 2 : x * 4 + 0];
                        dst[x * 3 + 1] = row[x * 4 + 1];
                        dst[x * 3 + 2] = row[bgra ? x * 4 + 0 : x * 4 + 2];
                    }
                }
                vkUnmapMemory(device_, shotMem_);
                writeScreenshotPNG(shotTag_, rgb.data(), (int)w, (int)h);
            } else {
                UI_LOG_ERROR("screenshot: staging map failed");
            }
        }
    }

    // 本帧已提交：安全释放帧内销毁的纹理（cmds 已消费完毕）
    flushRetired();
}

// ============================================================
// 帧包回放（渲染线程执行）
//
// 1) 纹理命令按录制序执行：创建=上传像素并以包内 id 注册（不重分 id，
//    两线程 id 空间一致）；销毁=摘除映射挂 retired_ 延迟到提交后释放
//    （帧内重建图集时已记录命令仍安全——与直通同策略）；
// 2) 帧提交：几何/命令/清屏色全部来自帧包（presentImpl 参数化）。
// 与直通路径产生完全相同的 VK 调用序列 → 渲染效果逐位一致。
// ============================================================
void VKDevice::replay(const FramePacket& pkt) {
    if (!ready_) return;
    for (const auto& tc : pkt.vkTexCmds) {
        if (tc.destroy) {
            auto it = textures_.find(tc.id);
            if (it != textures_.end()) {
                retired_.push_back(it->second);
                textures_.erase(it);
            }
        } else {
            // 回放侧创建：forceId 用录制侧分配的 id 注册（失败不注册，
            // 后续绘制该 id 回退白纹理——安全降级）
            createTextureInternal(tc.w, tc.h, tc.rgba.data(), tc.id);
        }
    }
    presentImpl(pkt.verts, pkt.indices, pkt.vkCmds,
                Color(pkt.vkCr, pkt.vkCg, pkt.vkCb, pkt.vkCa));
}

void VKDevice::clear(const Color& c) { clearColor_ = c; }
void VKDevice::setViewport(int, int, int, int) {}

#endif // UI_VK_ON
} // namespace ui
