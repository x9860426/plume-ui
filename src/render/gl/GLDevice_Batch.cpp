// AI生成
// GLDevice 帧内合批 / 原始三角形绘制 / 帧包回放（渲染线程零状态解释器 + 粘性上下文）
#include "GLDevice.h"
#include "GLDevice_util.h"
#include "core/Log.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

namespace ui {

// ============================================================
// 帧内合批（性能优化，渲染效果逐位一致）
//
// 旧路径：每个 UI 元素一次 drawTriangles = 2×glBufferData（驱动重分配）
// + 全套 uniform + draw call；数百元素/帧 → 数千次 GL 调用/帧。
// 新路径：SDFMode=0（纯色/纹理，无 per-draw uniform）的连续同纹理
// 绘制追加进批缓冲，状态变化（纹理切换/SDF 绘制/裁剪/视口/清屏）
// 时 flush 一次上传 + 一次 draw call。文字（字体图集）是最大受益者。
// 批缓冲 clear 保容量 → 跨帧复用零再分配。
// ============================================================
void GLDevice::flushBatch() {
    if (batchI_.empty()) { batchValid_ = false; return; }
    if (rec_) {
        // 录制模式：批数据追加进帧包 + Draw 命令（合批语义完整保留——
        // 一批=回放一次上传+一次 draw call，与直通路径调用序列一致）
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::Draw;
        c.vOff = (uint32_t)rec_->verts.size();
        c.vCnt = (uint32_t)batchV_.size();
        rec_->verts.insert(rec_->verts.end(), batchV_.begin(), batchV_.end());
        c.iOff = (uint32_t)rec_->indices.size();
        c.iCnt = (uint32_t)batchI_.size();
        rec_->indices.insert(rec_->indices.end(), batchI_.begin(), batchI_.end());
        c.tex = batchTex_; c.textured = (batchTex_ != 0) ? 1 : 0;
        c.sdfMode = 0;
        c.rw = (float)tw_; c.rh = (float)th_;   // NDC 基准=渲染目标逻辑尺寸
        c.clipOn = rClipOn_ ? 1 : 0;            // 圆角裁剪状态快照（批级 uniform，回放侧原样下发）
        if (c.clipOn) {
            c.clx = rClipX_; c.cly = rClipY_; c.clw = rClipW_; c.clh = rClipH_; c.clr = rClipR_;
        }
        rec_->cmds.push_back(c);
        glTraceR("DRAW tex=%u icnt=%zu vcrc=%08x icrc=%08x sdf=0",
                 batchTex_, batchI_.size(),
                 glTraceCrc((const uint8_t*)batchV_.data(),
                            batchV_.size() * sizeof(Vertex)),
                 glTraceCrc((const uint8_t*)batchI_.data(),
                            batchI_.size() * sizeof(uint32_t)));
        batchV_.clear();
        batchI_.clear();
        batchValid_ = false;
        return;
    }
    glUseProgram(program_);
    glUniform2f(locResolution_, float(tw_), float(th_));   // NDC 基准=离屏逻辑尺寸
    glUniform1i(locSDFMode_, 0);      // 批内恒为非 SDF 模式
    glUniform1i(locSdfTex_, batchSdfKind_ != 0 ? 1 : 0);   // 覆盖率场采样开关
    glUniform1i(locSdfKind_, batchSdfKind_);               // 1 图片 / 2 字体 / 0 普通
    glUniform1i(locTexAA_, aaTex_ ? 1 : 0);                // 图片抗锯齿开关
    glUniform1i(locFontAA_, aaFont_ ? 1 : 0);              // 字体抗锯齿开关
    glUniform1f(locTexAAStr_, aaTexStr_);                  // 图片软边强度
    glUniform1f(locFontAAStr_, aaFontStr_);                // 字体软边强度
    glUniform1f(locAAOn_, aaOn_ ? aaStr_ : 0.0f);          // 矢量图软边强度（关=0 → 硬边）
    glUniform1i(locClipOn_, rClipOn_ ? 1 : 0);             // 圆角裁剪（批级状态）
    if (rClipOn_) {
        glUniform4f(locClipRect_, rClipX_, rClipY_, rClipW_, rClipH_);
        glUniform1f(locClipRadius_, rClipR_);
    }
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, batchV_.size() * sizeof(Vertex),
                 batchV_.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, batchI_.size() * sizeof(uint32_t),
                 batchI_.data(), GL_STREAM_DRAW);

    unsigned tex = whiteTex_;
    if (batchTex_) {
        auto it = textures_.find(batchTex_);
        if (it != textures_.end()) tex = it->second;
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(locTex_, 0);

    glDrawElements(GL_TRIANGLES, (GLsizei)batchI_.size(), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glTrace("DRAW tex=%u icnt=%zu vcrc=%08x icrc=%08x sdf=0",
            batchTex_, batchI_.size(),
            glTraceCrc((const uint8_t*)batchV_.data(),
                       batchV_.size() * sizeof(Vertex)),
            glTraceCrc((const uint8_t*)batchI_.data(),
                       batchI_.size() * sizeof(uint32_t)));
    batchV_.clear();
    batchI_.clear();
    batchValid_ = false;
}

void GLDevice::drawTrianglesRaw(const Vertex* verts, int vcount,
                             const uint32_t* indices, int icount,
                             uint32_t textureId, bool textured) {
    if (!ready_ || icount <= 0) return;

    // ---- 快路径：非 SDF 绘制进批（文字/纯色/图片，占绝对 majority）----
    if (sdfMode_ == 0) {

        uint32_t tex = (textured && textureId) ? textureId : 0;
        int kind = 0;
        if (tex) {
            auto it = sdfTexKind_.find(tex);
            if (it != sdfTexKind_.end()) kind = (int)it->second;
        }
        // 纹理切换 或 覆盖率场类型切换 都拆批（uSdfKind 是 per-batch uniform）
        if (batchValid_ && (batchTex_ != tex || batchSdfKind_ != kind)) flushBatch();
        uint32_t base = (uint32_t)batchV_.size();
        // 离屏 1:1 光栅化：顶点=逻辑坐标，零缩放直拷
        batchV_.insert(batchV_.end(), verts, verts + vcount);
        batchI_.reserve(batchI_.size() + (size_t)icount);
        for (int i = 0; i < icount; ++i) batchI_.push_back(indices[i] + base);
        batchTex_ = tex;
        batchSdf_ = (kind != 0);
        batchSdfKind_ = kind;
        batchValid_ = true;
        // 批容量上限：防单批无限膨胀（驱动单次上传压力），超限先画
        if (batchV_.size() >= 65536) flushBatch();
        return;
    }

    // ---- SDF 慢路径：rect/radius 等为 per-draw uniform，无法合批 ----
    flushBatch();                     // 保序：SDF 绘制前画完已累积批
    // 离屏 1:1：SDF quad 顶点=逻辑坐标，零缩放直用
    if (rec_) {
        // 录制模式：SDF 参数随 Draw 命令走，回放线程发 uniform——
        // 与直通路径相同的 uniform 序列与值（1:1 无缩放，原值快照）
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::Draw;
        c.vOff = (uint32_t)rec_->verts.size();
        c.vCnt = (uint32_t)vcount;
        rec_->verts.insert(rec_->verts.end(), verts, verts + vcount);
        c.iOff = (uint32_t)rec_->indices.size();
        c.iCnt = (uint32_t)icount;
        rec_->indices.insert(rec_->indices.end(), indices, indices + icount);
        uint32_t tid = (textured && textureId) ? textureId : 0;
        c.tex = tid; c.textured = tid ? 1 : 0;
        c.sdfMode = sdfMode_;
        c.aa = aaOn_;
        c.rw = (float)tw_; c.rh = (float)th_;
        c.sx0 = sdfX_; c.sy0 = sdfY_;
        c.sw0 = sdfW_; c.sh0 = sdfH_;
        c.rtl = sdfRadiusTL_; c.rtr = sdfRadiusTR_;
        c.rbr = sdfRadiusBR_; c.rbl = sdfRadiusBL_;
        c.thk = sdfThickness_;
        c.rot = sdfRot_;
        c.clipOn = rClipOn_ ? 1 : 0;            // 圆角裁剪状态快照（SDF 绘制同样吃裁剪）
        if (c.clipOn) {
            c.clx = rClipX_; c.cly = rClipY_; c.clw = rClipW_; c.clh = rClipH_; c.clr = rClipR_;
        }

        // 倾斜页面：页面坐标 SDF 状态随 Draw 命令快照（回放线程原样下发）
        c.pageOn = pageTransformOn() ? 1 : 0;
        if (c.pageOn) {
            const float* m = pageInvRows();
            for (int mi = 0; mi < 9; ++mi) c.pInv[mi] = m[mi];
        }
        rec_->cmds.push_back(c);
        glTraceR("DRAW tex=%u icnt=%d vcrc=%08x icrc=%08x sdf=%d rect=%.1f,%.1f %.1fx%.1f r=%.1f",
                 (textured && textureId) ? textureId : 0u, icount,
                 glTraceCrc((const uint8_t*)verts, (size_t)vcount * sizeof(Vertex)),
                 glTraceCrc((const uint8_t*)indices, (size_t)icount * sizeof(uint32_t)),
                 sdfMode_, c.sx0, c.sy0, c.sw0, c.sh0, c.rtl);
        return;
    }
    glUseProgram(program_);
    glUniform2f(locResolution_, float(tw_), float(th_));
    glUniform1i(locSDFMode_, sdfMode_);
    if (locAAOn_ >= 0) glUniform1f(locAAOn_, aaOn_ ? aaStr_ : 0.0f);
    if (sdfMode_ != 0 && locRectPos_ >= 0) {
        // SDF 参数原值下发（gl_FragCoord 是离屏目标像素，1:1 对齐逻辑坐标）
        glUniform2f(locRectPos_, sdfX_, sdfY_);
        glUniform2f(locRectSize_, sdfW_, sdfH_);
        glUniform1f(locRadiusTL_, sdfRadiusTL_);
        glUniform1f(locRadiusTR_, sdfRadiusTR_);
        glUniform1f(locRadiusBR_, sdfRadiusBR_);
        glUniform1f(locRadiusBL_, sdfRadiusBL_);
        glUniform1f(locBorderThk_, sdfThickness_);
        if (locSDFRot_ >= 0) glUniform1f(locSDFRot_, sdfRot_);

    }
    // 倾斜页面：页面坐标 SDF（未开启时 uPageOn=0，其他窗口零影响）
    if (locPageOn_ >= 0) glUniform1i(locPageOn_, pageTransformOn() ? 1 : 0);
    if (pageTransformOn() && locPageInv0_ >= 0) {
        const float* m = pageInvRows();
        glUniform3f(locPageInv0_, m[0], m[1], m[2]);
        glUniform3f(locPageInv1_, m[3], m[4], m[5]);
        glUniform3f(locPageInv2_, m[6], m[7], m[8]);
    }
    if (locClipOn_ >= 0) glUniform1i(locClipOn_, rClipOn_ ? 1 : 0);
    if (rClipOn_) {
        glUniform4f(locClipRect_, rClipX_, rClipY_, rClipW_, rClipH_);
        glUniform1f(locClipRadius_, rClipR_);
    }

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, vcount * sizeof(Vertex), verts, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, icount * sizeof(uint32_t), indices, GL_STREAM_DRAW);

    unsigned tex = whiteTex_;
    if (textured && textureId) {
        auto it = textures_.find(textureId);
        if (it != textures_.end()) tex = it->second;
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(locTex_, 0);

    glDrawElements(GL_TRIANGLES, icount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glTrace("DRAW tex=%u icnt=%d vcrc=%08x icrc=%08x sdf=%d rect=%.1f,%.1f %.1fx%.1f r=%.1f",
            (textured && textureId) ? textureId : 0u, icount,
            glTraceCrc((const uint8_t*)verts, (size_t)vcount * sizeof(Vertex)),
            glTraceCrc((const uint8_t*)indices, (size_t)icount * sizeof(uint32_t)),
            sdfMode_, sdfX_, sdfY_, sdfW_, sdfH_, sdfRadiusTL_);
}

// ============================================================
// 帧包回放（渲染线程执行）
//
// 零状态纯解释器：命令流里所有参数在录制侧已变换完成（顶点缩放/
// SDF 乘法/裁剪翻转），回放只做 GL 调用——与单线程直通路径产生
// 完全相同的调用序列 → 渲染效果逐位一致。
// 上下文归属：回放线程独占 GL 上下文（粘性绑定，见下方
// g_glBound 注释），计算线程在录制模式下不触碰任何 GL 调用。
// ============================================================
namespace {
// 渲染线程粘性上下文绑定（性能修复：多线程模式零收益的根因）
// 旧实现：replay 每包 makeCurrent(win) → 回放 → makeCurrent(null)。
// Windows/WGL 跨线程上下文迁移有可观测驱动开销（全局锁+状态同步），
// 逐包迁移两次/帧恰好吃掉双线程并行的全部收益（稳态 acquire 反压
// → 流水线退化为端到端串行）。
// 新策略：thread_local 记录本线程已绑定窗口，同窗连续包零迁移；
// 解绑只发生在 RenderThread 挂起/退出前的 releaseThreadContext()
// （pause 协议握手保证主线程接管时无「上下文 current 在挂起线程」
// 死角）。thread_local 与主线程隔离：直通路径每帧 makeCurrent 不受
// 影响；多设备（多应用）连续包切换窗口时自动迁移（跨上下文本就无法省略）。
thread_local GLFWwindow* g_glBound = nullptr;   // 本线程当前绑定窗口（粘性）
}

void GLDevice::releaseThreadContext() {
    if (g_glBound) {
        glfwMakeContextCurrent(nullptr);
        g_glBound = nullptr;
    }
}

void GLDevice::replay(const FramePacket& p) {
    if (!ready_ || !native_) return;
    GLFWwindow* win = (GLFWwindow*)native_;
    if (g_glBound != win) {              // 粘性绑定：同窗连续包零迁移
        glfwMakeContextCurrent(win);
        g_glBound = win;
    }
    for (const auto& c : p.cmds) {
        switch (c.kind) {
        case FramePacket::Cmd::BeginFrame:
            ensureOffscreenMSAA();          // 离屏目标按需重建（渲染线程持上下文）
            if (msaaFbo_) glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);
            glViewport(0, 0, c.w, c.h);     // c.w/c.h=录制侧逻辑尺寸快照
            glDisable(GL_SCISSOR_TEST);
            glEnable(GL_BLEND);             // 同直通分支：回放线程帧首也收回混合状态
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glTraceP("BEGIN %d %d", c.w, c.h);
            break;
        case FramePacket::Cmd::EndFrame:
            break;   // 合批在录制侧完成，无尾批残留
        case FramePacket::Cmd::Present:
            blitToScreen(c.fsaa != 0, c.fstr, c.cmR, c.cmW, c.cmH);  // 离屏 → 默认帧缓冲（开关/强度/圆角遮罩来自录制侧快照）
            captureSnapshotGL();            // 渲染线程消费截图请求（blit 后=最终画面）
            glfwSwapBuffers(win);
            glTraceP("SWAP");
            break;
        case FramePacket::Cmd::Clear:
            glClearColor(c.cr, c.cg, c.cb, c.ca);
            glClear(GL_COLOR_BUFFER_BIT);
            glTraceP("CLEAR %.3f %.3f %.3f %.3f", c.cr, c.cg, c.cb, c.ca);
            break;
        case FramePacket::Cmd::Viewport:
            glViewport(c.x, c.y, c.w, c.h);
            glTraceP("VIEW %d %d %d %d", c.x, c.y, c.w, c.h);
            break;
        case FramePacket::Cmd::SetScissor:
            glEnable(GL_SCISSOR_TEST);
            glScissor(c.x, c.y, c.w, c.h);
            glTraceP("SCIS %d %d %d %d", c.x, c.y, c.w, c.h);
            break;
        case FramePacket::Cmd::ResetScissor:
            glDisable(GL_SCISSOR_TEST);
            glTraceP("SCIS OFF");
            break;
        case FramePacket::Cmd::CreateTex: {
            unsigned t = 0;
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, c.texW, c.texH, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, p.pixels.data() + c.pixOff);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            textures_[c.texId] = t;      // 逻辑 id → GL 对象映射（回放侧维护）
            if (c.sdfTex) sdfTexKind_[c.texId] = c.sdfTex;   // 1 图片 / 2 字体
            if (glTraceEnabled()) {
                const uint8_t* px = p.pixels.data() + c.pixOff;
                glTraceP("TEX+ %u %d %d crc=%08x %02x%02x%02x%02x", c.texId, c.texW, c.texH,
                         glTraceCrc(px, c.pixLen), px[0], px[1], px[2], px[3]);
            }
            break;
        }
        case FramePacket::Cmd::UpdateTex: {
            auto it = textures_.find(c.texId);
            if (it != textures_.end()) {
                glBindTexture(GL_TEXTURE_2D, it->second);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, c.texW, c.texH, GL_RGBA, GL_UNSIGNED_BYTE,
                                p.pixels.data() + c.pixOff);
            }
            break;
        }
        case FramePacket::Cmd::DestroyTex: {
            sdfTexKind_.erase(c.texId);   // 覆盖率场标记同步清除
            auto it = textures_.find(c.texId);
            if (it != textures_.end()) {
                glTraceP("TEX- %u", c.texId);
                glDeleteTextures(1, &it->second);
                textures_.erase(it);
            } else {
                glTraceP("TEX-! %u", c.texId);
                // 诊断探针：销毁不存在的映射（trace 关闭时也可见）——
                // 直通侧同场景打 TEX-! 时为对称噪声，仅 MT 侧出现则
                // 说明包序错乱（与 draw unmapped 同源）
                UI_LOG_WARN("replay: destroy unmapped tex %u", c.texId);
            }
            break;
        }
        case FramePacket::Cmd::SetTexFilter: {
            auto it = textures_.find(c.tex);
            if (it == textures_.end()) break;
            const GLint f = c.textured ? GL_LINEAR : GL_NEAREST;
            glBindTexture(GL_TEXTURE_2D, it->second);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
            glTraceP("TEXF %u %d", c.tex, (int)c.textured);
            break;
        }
        case FramePacket::Cmd::Draw: {
            glUseProgram(program_);
            glUniform2f(locResolution_, c.rw, c.rh);
            glUniform1i(locSDFMode_, c.sdfMode);
            // 覆盖率场采样开关（合批路径）：纹理在 sdfTexKind_ 里 = 抗锯齿纹理
            if (c.sdfMode == 0 && locSdfTex_ >= 0) {
                int kind = 0;
                if (c.textured) {
                    auto kit = sdfTexKind_.find(c.tex);
                    if (kit != sdfTexKind_.end()) kind = (int)kit->second;
                }
                glUniform1i(locSdfTex_, kind ? 1 : 0);
                glUniform1i(locSdfKind_, kind);
                glUniform1i(locTexAA_, aaTex_ ? 1 : 0);
                glUniform1i(locFontAA_, aaFont_ ? 1 : 0);
                glUniform1f(locTexAAStr_, aaTexStr_);
                glUniform1f(locFontAAStr_, aaFontStr_);
                if (locAAOn_ >= 0) glUniform1f(locAAOn_, c.aa);
            }
            if (c.sdfMode != 0) {
                // SDF per-draw uniform（录制侧已乘缩放，按模式语义原样下发）
                if (locAAOn_ >= 0) glUniform1f(locAAOn_, c.aa);
                if (locRectPos_ >= 0) {
                    glUniform2f(locRectPos_, c.sx0, c.sy0);
                    glUniform2f(locRectSize_, c.sw0, c.sh0);
                    glUniform1f(locRadiusTL_, c.rtl);
                    glUniform1f(locRadiusTR_, c.rtr);
                    glUniform1f(locRadiusBR_, c.rbr);
                    glUniform1f(locRadiusBL_, c.rbl);
                    glUniform1f(locBorderThk_, c.thk);
                    if (locSDFRot_ >= 0) glUniform1f(locSDFRot_, c.rot);
                }

            }
            // 倾斜页面的页面坐标 SDF（逐命令快照，与录制侧同值）
            if (locPageOn_ >= 0) glUniform1i(locPageOn_, c.pageOn ? 1 : 0);
            if (c.pageOn && locPageInv0_ >= 0) {
                glUniform3f(locPageInv0_, c.pInv[0], c.pInv[1], c.pInv[2]);
                glUniform3f(locPageInv1_, c.pInv[3], c.pInv[4], c.pInv[5]);
                glUniform3f(locPageInv2_, c.pInv[6], c.pInv[7], c.pInv[8]);
            }
            // 圆角裁剪（逐命令快照，与录制侧同值）
            if (locClipOn_ >= 0) glUniform1i(locClipOn_, c.clipOn ? 1 : 0);
            if (c.clipOn) {
                glUniform4f(locClipRect_, c.clx, c.cly, c.clw, c.clh);
                glUniform1f(locClipRadius_, c.clr);
            }
            glBindVertexArray(vao_);
            glBindBuffer(GL_ARRAY_BUFFER, vbo_);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(c.vCnt * sizeof(Vertex)),
                         p.verts.data() + c.vOff, GL_STREAM_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(c.iCnt * sizeof(uint32_t)),
                         p.indices.data() + c.iOff, GL_STREAM_DRAW);
            unsigned tex = whiteTex_;
            if (c.textured) {
                auto it = textures_.find(c.tex);
                if (it != textures_.end()) {
                    tex = it->second;
                } else {
                    // 诊断探针（字体偏差 bug 定位）：Draw 引用了映射中不存在
                    // 的纹理 id → 静默回退白纹理（症状=文字消失/图案变白）。
                    // 正常帧包顺序保证 CreateTex 先于引用它的 Draw 入包，命中
                    // 此分支说明纹理命令与绘制命令跨包错序或包被丢弃
                    UI_LOG_WARN("replay: draw unmapped tex %u (sdf=%d icnt=%u)",
                                c.tex, c.sdfMode, c.iCnt);
                }
            }
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex);
            glUniform1i(locTex_, 0);
            glDrawElements(GL_TRIANGLES, (GLsizei)c.iCnt, GL_UNSIGNED_INT, nullptr);
            glBindVertexArray(0);
            // 格式与录制/直通对称：sdf=0（批绘制）无 rect 段——逐行
            // diff 才不被格式伪差异干扰（vcrc/icrc 才是比较主体）
            if (c.sdfMode != 0)
                glTraceP("DRAW tex=%u icnt=%u vcrc=%08x icrc=%08x sdf=%d rect=%.1f,%.1f %.1fx%.1f r=%.1f",
                         c.tex, c.iCnt,
                         glTraceCrc((const uint8_t*)(p.verts.data() + c.vOff),
                                    (size_t)c.vCnt * sizeof(Vertex)),
                         glTraceCrc((const uint8_t*)(p.indices.data() + c.iOff),
                                    (size_t)c.iCnt * sizeof(uint32_t)),
                         c.sdfMode, c.sx0, c.sy0, c.sw0, c.sh0, c.rtl);
            else
                glTraceP("DRAW tex=%u icnt=%u vcrc=%08x icrc=%08x sdf=0",
                         c.tex, c.iCnt,
                         glTraceCrc((const uint8_t*)(p.verts.data() + c.vOff),
                                    (size_t)c.vCnt * sizeof(Vertex)),
                         glTraceCrc((const uint8_t*)(p.indices.data() + c.iOff),
                                    (size_t)c.iCnt * sizeof(uint32_t)));
            break;
        }
        }
    }
    // 上下文不在此归还：粘性绑定持续到 RenderThread 挂起/退出前的
    // releaseThreadContext()（pause 协议负责）——逐包解绑的跨线程
    // 迁移开销会使多线程模式零收益（见文件头粘性绑定注释）
}

} // namespace ui
