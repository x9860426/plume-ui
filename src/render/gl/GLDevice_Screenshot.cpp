// AI生成
// GLDevice 窗口截图（请求标记 + glReadPixels + 公共 PNG 落盘 writeScreenshotPNG）
#include "GLDevice.h"
#include "GLDevice_util.h"
#include "core/Log.h"
#include <cstring>
#include <string>
#include <vector>

// PNG 编码（截图落盘用；实现宏只在此编译单元定义，全工程唯一）
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

namespace ui {

// ============================================================
// 窗口截图（引擎内拍照，迁移自 999 引擎 AutoScreenshotModule）
// 直读帧缓冲：无任务栏/光标/遮挡/DPI 噪声，最小化也能拍。
// 请求-消费模式：requestScreenshot 任意线程置标记（tag 先写后
// store-release），present（直通=主线程 / 回放=渲染线程 Present
// 命令）swap 前 load-acquire 消费——同一帧数据同一时序，直通/
// 回放两路径截图语义完全一致。
// ============================================================
void GLDevice::requestScreenshot(const char* tag) {
    if (!tag || !tag[0]) tag = "default";
    std::strncpy(shotTag_, tag, sizeof(shotTag_) - 1);   // 先写 tag
    shotTag_[sizeof(shotTag_) - 1] = 0;
    shotReq_.store(true, std::memory_order_release);     // 后置请求（release 保 tag 可见）
}

void GLDevice::captureSnapshotGL() {
    // exchange 原子取走请求（无请求时零开销一次 atomic load）
    if (!shotReq_.exchange(false, std::memory_order_acquire)) return;
    if (!ready_ || w_ <= 0 || h_ <= 0) return;
    // GL_RGB 3 字节/像素 + PACK_ALIGNMENT 1（行宽任意时也不补位）
    std::vector<uint8_t> px((size_t)w_ * h_ * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w_, h_, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    // GL 原点在左下 → 逐行上下翻转成 PNG 顶部左上序
    {
        std::vector<uint8_t> row((size_t)w_ * 3);
        for (int y = 0; y < h_ / 2; ++y) {
            uint8_t* a = px.data() + (size_t)y * w_ * 3;
            uint8_t* b = px.data() + (size_t)(h_ - 1 - y) * w_ * 3;
            std::memcpy(row.data(), a, row.size());
            std::memcpy(a, b, row.size());
            std::memcpy(b, row.data(), row.size());
        }
    }
    writeScreenshotPNG(shotTag_, px.data(), w_, h_);
}

// 截图落盘公共函数（GL/VK 共用；PNG 编码实现唯一在本编译单元）
bool RenderDevice::writeScreenshotPNG(const char* tag, const uint8_t* rgb, int w, int h) {
    std::string fn = std::string("shot-") + tag + ".png";
    if (stbi_write_png(fn.c_str(), w, h, 3, rgb, w * 3)) {
        UI_LOG_INFO("screenshot saved: %s (%dx%d)", fn.c_str(), w, h);
        return true;
    }
    UI_LOG_ERROR("screenshot failed: %s", fn.c_str());
    return false;
}

} // namespace ui
