#pragma once
// 进程内 GLFW 生命周期与事件泵的单一真源（阶段 E · 终局归一）。
//
// 两侧源码都会创建自己的窗口：UI 的产品态主窗口、游戏独立壳 wanxiang 的
// 独立窗口 —— 那是两个不同进程各自必需的窗口，不是重复逻辑。真正需要
// 单源的是「谁初始化 / 谁终止 / 谁泵事件」这三件事：此前 UI 与游戏各写
// 一遍 glfwInit / glfwTerminate / glfwPollEvents / glfwWaitEventsTimeout。
//
// 现在全项目这四个调用只在本头出现一次；两侧都通过下面的薄封装调用。
// 产品态（单进程）里只有 UI 的 Window::pollAll() 泵事件，游戏嵌入式会话
// 的 GlfwInputSource::pollEvents() 会跳过泵、只消费共享队列注入的输入。
#include <GLFW/glfw3.h>

namespace wx::shared::platform {

// GLFW 自带幂等语义：多窗口构造时重复调用是安全的，保持原行为。
inline bool initGlfw() {
    return glfwInit() != GLFW_FALSE;
}

inline void terminateGlfw() {
    glfwTerminate();
}

// 全局事件泵：一个进程每帧只应由一个所有者调用一次。
inline void pollEvents() {
    glfwPollEvents();
}

inline void waitEvents(double timeoutSeconds) {
    glfwWaitEventsTimeout(timeoutSeconds);
}

// ---- 宿主窗口光标捕获：嵌入式 3D 会话的光标所有权唯一入口 ----
// 游戏侧 toggleCursor / 调试控制台切换、UI 侧退出内容页归还，全部走这里。
// 嵌入式模式下窗口归 UI 所有；退出内容页必须归还 NORMAL，否则
// GLFW_CURSOR_DISABLED 会让光标隐藏并被锁在窗口中心，回到 UI 后点不到
// 任何控件（鼠标事件也无法脱离），只能强关进程。
inline void setCursorCaptured(void* nativeWindow, bool captured) {
    auto* w = static_cast<GLFWwindow*>(nativeWindow);
    if (!w) return;
    glfwSetInputMode(w, GLFW_CURSOR,
                     captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (captured) glfwSetCursor(w, nullptr);
}

} // namespace wx::shared::platform
