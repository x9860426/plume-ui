#pragma once
#include "../core/Math.h"
#include <cstdint>

namespace ui {

struct Vertex {
    Vec2  pos;     // pixel coords, origin top-left, y down
    Vec2  uv;      // texture coords (0..1)
    Color color;   // vertex tint (premultiplied by element color)
};

// 引擎对外后端选择（命令行/快捷键指定）与设备侧实际后端，是同一件事：
// 只保留一个枚举 Backend，BackendType 作为设备接口侧的名字（Device::type()）。
// 历史上这两个枚举各写一份，加后端时必须两处同步，漏一处就是「命令行选 VK、
// 设备却报 GL」这类错位 —— 别名让它们结构上不可能分叉。
enum class Backend : int { OpenGL = 0, Vulkan = 1 };

using BackendType = Backend;

// Draw a textured (or solid-color) triangle list. UI layer produces these
// commands; backends only need to upload + draw them.
struct DrawCmd {
    uint32_t      textureId = 0;   // 0 == solid color (white texture)
    bool          textured  = false;
    int           indexOffset = 0;
    int           indexCount  = 0;
};

} // namespace ui