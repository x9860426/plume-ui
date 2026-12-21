// AI生成
// GL 调用序列追踪（UI_TRACE=1 时输出；直通/回放同格式，两条路径日志逐行 diff 即可定位差异根因）
//   D=直通（主线程立即执行）/ R=录制（主线程写包）/ P=回放（渲染线程执行包）
//   仅 render/gl/GLDevice*.cpp 使用；唯一一份实现，各拆分文件共用。
#pragma once
#include "GLDevice.h"
#include "core/Diag.h"
#include "core/Log.h"
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

namespace ui {

inline bool glTraceEnabled() { return ui::diag().trace; }
inline void glTraceSrc(char src, const char* fmt, ...) {
    const ui::Diag& dg = ui::diag();
    if (!dg.trace) return;
    const int fromFrame = dg.traceFrom;
    const int maxLines = dg.traceMax;
    // 帧号计数：以 BEGIN 命令为帧边界（三种来源均经过此处；
    // 同一帧录制(R)先于回放(P)计数，从帧数差异可分离两流）
    // 注：检测格式化后的 buf（包装转发后 fmt 前缀不可靠）
    static std::atomic<int> s_frame{ 0 };
    // 行数配额按来源分桶（D/R/P 各自 maxLines）：R 与 P 并发输出时
    // 共享配额会互相挤占截断（P 流缺帧 → 对比误报）
    static std::atomic<int> s_lines[3]{ {0}, {0}, {0} };
    char buf[256];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (buf[0] == 'B' && buf[1] == 'E' && buf[2] == 'G') {
        s_frame.fetch_add(1, std::memory_order_relaxed);
    }
    if (s_frame.load(std::memory_order_relaxed) < fromFrame) return;
    if (s_lines[src == 'D' ? 0 : (src == 'R' ? 1 : 2)]
            .fetch_add(1, std::memory_order_relaxed) > maxLines) return;
    UI_LOG_INFO("T %c %s", src, buf);
}
inline void glTrace(const char* fmt, ...) {
    if (!glTraceEnabled()) return;   // 热路径零开销（不格式化）
    va_list ap; va_start(ap, fmt);
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    glTraceSrc('D', "%s", buf);
}
inline void glTraceR(const char* fmt, ...) {
    if (!glTraceEnabled()) return;
    va_list ap; va_start(ap, fmt);
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    glTraceSrc('R', "%s", buf);
}
inline void glTraceP(const char* fmt, ...) {
    if (!glTraceEnabled()) return;
    va_list ap; va_start(ap, fmt);
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    glTraceSrc('P', "%s", buf);
}

// 像素校验和（trace 专用）：逐 4 字节按 uint32 累加——用于对比直通/
// 回放两侧上传的纹理内容是否逐位一致（TEX+ 命令行带 crc=）
inline unsigned glTraceCrc(const uint8_t* p, size_t n) {
    unsigned s = 0;
    for (size_t i = 0; i + 4 <= n; i += 4)
        s += (unsigned)p[i] | ((unsigned)p[i + 1] << 8) |
             ((unsigned)p[i + 2] << 16) | ((unsigned)p[i + 3] << 24);
    return s;
}

// 着色器编译小工具（GLDevice.cpp / GLDevice_Fsaa.cpp 共用；唯一一份）
inline unsigned compile(unsigned type, const char* src) {
    unsigned s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024]; glGetShaderInfoLog(s, 1024, nullptr, log);
        UI_LOG_ERROR("shader compile failed: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

} // namespace ui
