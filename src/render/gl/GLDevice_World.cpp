// AI生成
// GLDevice 世界离屏目标（3D 引擎渲进 worldFbo_，UI 当底图采样）
#include "GLDevice.h"
#include "GLDevice_util.h"
#include "core/Log.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

namespace ui {

// ============================================================
// 世界离屏目标（3D 引擎渲进这里，UI 当底图采样）
// 从 GameContent.cpp 收编：FBO 创建、状态保存恢复、纹理注册
// ============================================================
bool GLDevice::ensureWorldTarget(int w, int h) {
    if (w <= 0 || h <= 0) return false;
    if (worldFbo_ != 0 && worldW_ == w && worldH_ == h) return true;
    if (worldDepthRb_) glDeleteRenderbuffers(1, &worldDepthRb_);
    if (worldColorTex_) glDeleteTextures(1, &worldColorTex_);
    if (worldFbo_) glDeleteFramebuffers(1, &worldFbo_);
    if (worldTexId_) { destroyTexture(worldTexId_); worldTexId_ = 0; }

    glGenTextures(1, &worldColorTex_);
    glBindTexture(GL_TEXTURE_2D, worldColorTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenRenderbuffers(1, &worldDepthRb_);
    glBindRenderbuffer(GL_RENDERBUFFER, worldDepthRb_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &worldFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, worldFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, worldColorTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, worldDepthRb_);
    const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (st != GL_FRAMEBUFFER_COMPLETE) {
        glDeleteRenderbuffers(1, &worldDepthRb_);
        glDeleteTextures(1, &worldColorTex_);
        glDeleteFramebuffers(1, &worldFbo_);
        worldFbo_ = worldColorTex_ = worldDepthRb_ = 0;
        return false;
    }
    worldW_ = w; worldH_ = h;
    worldTexId_ = registerExternalTexture(worldColorTex_, w, h);
    UI_LOG_INFO("[sandbox] world target -> %dx%d px", w, h);
    return true;
}

bool GLDevice::beginWorldRender(int w, int h) {
    if (!worldFbo_) return false;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &worldPrevFbo_);
    glGetIntegerv(GL_VIEWPORT, worldPrevViewport_);
    worldPrevScissorOn_ = glIsEnabled(GL_SCISSOR_TEST);
    if (worldPrevScissorOn_) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, worldFbo_);
    glViewport(0, 0, worldW_, worldH_);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glClearColor(0.392f, 0.584f, 0.929f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    return true;
}

void GLDevice::endWorldRender() {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)worldPrevFbo_);
    glViewport(worldPrevViewport_[0], worldPrevViewport_[1], worldPrevViewport_[2], worldPrevViewport_[3]);
    if (worldPrevScissorOn_) glEnable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}


} // namespace ui
