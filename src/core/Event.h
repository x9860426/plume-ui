#pragma once
#include "Math.h"
#include <functional>
#include <string>

namespace ui {

enum class EventKind : int {
    None = 0,
    MouseMove,
    MouseDown,
    MouseUp,
    MouseWheel,
    KeyDown,
    KeyUp,
    Char,
    Resize,
    Close,
    // 双指平移手势（触摸屏 ≥2 指）：pan = 两指质心本帧位移（像素），
    // mouse = 质心位置；不参与鼠标模拟（手势期间单指事件已被平台层掐断）。
    // 语义：平台层在「进手势」「手势中移动」「退手势」三种时刻各发一条；
    // fingers=0 表示手势结束（系统据此解锁移窗目标）。
    TouchPan,
    // P3.2 IME 中文输入（自绘输入框）：组合串更新（preedit，未上屏）/ 上屏提交（commit）。
    // 平台窗口过程把 Win32 WM_IME_COMPOSITION / ENDCOMPOSITION 翻成这两条事件；
    // 无 IME 平台不发这两条，普通 Char 流照旧逐字符（退化路径）。
    ImePreedit,
    ImeCommit,
    // P3.6 高 DPI：系统 DPI 变化（Win32 WM_DPICHANGED / 自测 setDpiScaleForTest）；dpiScale = 新倍率（96dpi=1.0）
    DpiChange,
    // P3.7 生命周期：Android Activity 生命周期对齐（Pause/Resume/LowMemory/ConfigChanged/Back）；life = LifecycleKind
    Lifecycle,
};

// P3.7 生命周期事件种类（Event.life 取值；PC 端 --lifetest / Window::postLifecycleForTest 模拟）
struct LifecycleKind {
    enum : int {
        None = 0,
        Pause = 1,          // 切后台：提交焦点 + 暂存布局 + 暂停渲染
        Resume = 2,         // 回前台：恢复渲染 + 重烘焙字体
        LowMemory = 3,      // 低内存：释放图片纹理缓存
        ConfigChanged = 4,  // 配置变化（旋转/分屏）：字体/布局重排
        Back = 5,           // 返回键：先失焦文本 → 关顶层窗 → 回主界面
    };
};

struct Event {
    EventKind kind = EventKind::None;
    Vec2  mouse;       // window coords (y down)
    int   button = 0;  // 0=left 1=right 2=middle
    int   key    = 0;  // GLFW key code
    int   scancode = 0;
    int   mods   = 0;
    unsigned int codepoint = 0;
    float wheel = 0.f;
    int   width = 0, height = 0;
    // ---- 触摸/手势（见 EventKind::TouchPan）----
    Vec2  pan;         // 质心位移（像素，平台层口径；宿主转逻辑坐标）
    float pinch = 1.0f;// 两指间距缩放比（<1 捏合缩小 / >1 张开放大；1 = 无缩放）
    int   fingers = 0; // 当前按着的手指数（0 = 手势结束）
    bool  touch   = false;  // 本条事件由触摸折算而来（鼠标为 false）
    // ---- P3.2 IME（见 EventKind::ImePreedit / ImeCommit）----
    std::string text;       // ImePreedit = 组合串 UTF-8（空 = 无组合/组合结束）；ImeCommit = 上屏文本 UTF-8
    int   imeCaret = 0;     // ImePreedit = 组合串内光标（UTF-8 字节偏移，0..text.size()）
    // ---- P3.6 / P3.7 末尾追加 ----
    float dpiScale = 1.0f;  // DpiChange = 新 DPI 倍率（96dpi = 1.0）
    int   life = 0;         // Lifecycle = LifecycleKind 值（1 Pause / 2 Resume / 3 LowMemory / 4 ConfigChanged / 5 Back）

    bool isMouseButton() const {
        return kind == EventKind::MouseDown || kind == EventKind::MouseUp;
    }
};

using EventCallback = std::function<void(const Event&)>;

} // namespace ui