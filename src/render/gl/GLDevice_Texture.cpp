// AI生成
// GLDevice 纹理资源（创建/更新/SDF/外部纹理/过滤/销毁）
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

uint32_t GLDevice::createTexture(int w, int h, const uint8_t* rgba) {
    if (rec_) {
        // 录制模式：像素拷入包池 + CreateTex 命令；逻辑 id 由计算线程
        // 分配（nextId_ 仅计算线程写），GL 纹理对象回放时建立映射
        uint32_t id = nextId_++;
        size_t n = (size_t)w * h * 4;
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::CreateTex;
        c.texId = id; c.texW = w; c.texH = h;
        c.pixOff = (uint32_t)rec_->pixels.size();
        c.pixLen = (uint32_t)n;
        rec_->pixels.insert(rec_->pixels.end(), rgba, rgba + n);
        rec_->cmds.push_back(c);
        if (glTraceEnabled())
            glTraceR("TEX+ %u %d %d crc=%08x %02x%02x%02x%02x", id, w, h,
                     glTraceCrc(rgba, n), rgba[0], rgba[1], rgba[2], rgba[3]);
        return id;
    }
    unsigned t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    uint32_t id = nextId_++;
    textures_[id] = t;
    if (glTraceEnabled()) {
        size_t n = (size_t)w * h * 4;
        glTrace("TEX+ %u %d %d crc=%08x %02x%02x%02x%02x", id, w, h,
                glTraceCrc(rgba, n), rgba[0], rgba[1], rgba[2], rgba[3]);
    }
    return id;
}

uint32_t GLDevice::createSdfTexture(int w, int h, const uint8_t* rgba, int kind) {
    uint32_t id = createTexture(w, h, rgba);
    const uint8_t k = (kind == 2) ? 2 : 1;
    if (id) sdfTexKind_[id] = k;
    // 录制模式：在 CreateTex 命令上补纹理类型（回放侧据此还原 sdfTexKind_）
    if (rec_ && id && !rec_->cmds.empty()) {
        for (int i = (int)rec_->cmds.size() - 1; i >= 0; i--) {
            if (rec_->cmds[(size_t)i].kind == FramePacket::Cmd::CreateTex &&
                rec_->cmds[(size_t)i].texId == id) {
                rec_->cmds[(size_t)i].sdfTex = k;
                break;
            }
        }
    }
    return id;
}

void GLDevice::setTextureFilter(uint32_t id, bool linear) {
    if (rec_) {
        // 录制模式：只记命令，过滤状态在回放侧（渲染线程）真正下发
        FramePacket::Cmd c{};
        c.kind = FramePacket::Cmd::SetTexFilter;
        c.tex = id;
        c.textured = linear ? 1 : 0;
        rec_->cmds.push_back(c);
        return;
    }
    auto it = textures_.find(id);
    if (it == textures_.end()) return;
    const GLint f = linear ? GL_LINEAR : GL_NEAREST;
    glBindTexture(GL_TEXTURE_2D, it->second);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
}

uint32_t GLDevice::registerExternalTexture(uint32_t glTexId, int w, int h) {
    uint32_t id = nextId_++;
    textures_[id] = glTexId;
    externalTexIds_.insert(id);
    glTrace("TEXext %u -> gl%u %dx%d", id, glTexId, w, h);
    return id;
}

void GLDevice::destroyTexture(uint32_t id) {
    flushBatch();                     // 批内可能仍引用该纹理（帧内重建图集），先画完再销毁
    sdfTexKind_.erase(id);            // 覆盖率场标记同步清除
    if (rec_) {
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::DestroyTex;
        c.texId = id;
        rec_->cmds.push_back(c);
        glTraceR("TEX- %u", id);
        return;
    }
    auto it = textures_.find(id);
    if (it == textures_.end()) {
        glTrace("TEX-! %u", id);     // 映射缺失：销毁不存在的纹理（异常信号）
        return;
    }
    glTrace("TEX- %u", id);
    if (externalTexIds_.count(id) == 0) {
        glDeleteTextures(1, &it->second);
    }
    textures_.erase(it);
}

void GLDevice::setSDFParams(int mode, float x, float y, float w, float h,
                            float rTL, float rTR, float rBR, float rBL, float thickness) {
    sdfMode_ = mode;
    sdfX_ = x; sdfY_ = y; sdfW_ = w; sdfH_ = h;
    sdfRadiusTL_ = rTL; sdfRadiusTR_ = rTR; sdfRadiusBR_ = rBR; sdfRadiusBL_ = rBL;
    sdfThickness_ = thickness;
}


void GLDevice::setAAEnabled(bool on) { aaOn_ = on ? 1.0f : 0.0f; }

// 布局逻辑尺寸（NDC / 裁剪 / 字体基准；纯数据写入，FBO 重建延迟到帧路径）
void GLDevice::setTargetSize(int w, int h) {
    if (w <= 0 || h <= 0 || (w == tw_ && h == th_)) return;
    tw_ = w; th_ = h;
    targetDirty_ = true;              // 持上下文线程消费（beginFrame/replay）
}

// 离屏光栅像素尺寸（画质档唯一入口）：改的是 FBO 真实像素数，不是布局、
// 不是窗口尺寸、更不是把已渲染画面压缩。运行期改档只需重建离屏资源。
void GLDevice::setPixelSize(int w, int h) {
    if (w <= 0 || h <= 0 || (w == pw_ && h == ph_)) return;
    pw_ = w; ph_ = h;
    targetDirty_ = true;              // 持上下文线程消费（beginFrame/replay）
}

bool GLDevice::updateTexture(uint32_t id, int w, int h, const uint8_t* rgba) {
    if (!id || !rgba || w <= 0 || h <= 0) return false;
    if (rec_) {
        FramePacket::Cmd c{};
        c.kind = FramePacket::Cmd::UpdateTex;
        c.texId = id;
        c.texW = w;
        c.texH = h;
        c.pixOff = (uint32_t)rec_->pixels.size();
        c.pixLen = (uint32_t)((size_t)w * h * 4u);
        rec_->pixels.insert(rec_->pixels.end(), rgba, rgba + c.pixLen);
        rec_->cmds.push_back(c);
        return true;
    }
    auto it = textures_.find(id);
    if (it == textures_.end()) return false;
    glBindTexture(GL_TEXTURE_2D, it->second);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return true;
}

} // namespace ui
