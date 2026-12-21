// AI生成
#pragma once
// ============================================================
// 统一 Tooltip + 光标形状系统（P3.3 · 系统层，进程唯一）
//
// 用法（控件声明意图，系统接管计时/边界翻转/绘制/光标）：
//   渲染或悬停回调里：  ui::tip::declare("props.grid", 行矩形, u8"切换网格显示", tip::ShapeHand);
//   每帧帧末：          AppWindow::frame 调 tip::frame(dev, scale) → 到点显示/隐藏 tooltip
//                       并更新 cursorShape()；AppWindow 把形状写给平台 Window::setCursorShape。
//
// 规则：
//   · 悬停延时 kTipDelaySec 后显示；离开/切换目标立即隐藏；不显示空 text 的提示（只切光标）。
//   · 显示框在目标矩形下方、贴底自动翻转上方、左右夹在窗口内（边界翻转）。
//   · 光标形状唯一枚举 Shape（箭头/文本工字/手型/拖拽），按命中控件切换（唯一入口）。
//   · 自测入口 --tiptest S：testInject/testClear 走同一条内部判定（不依赖真实鼠标）。
// ============================================================
#include "../../core/Math.h"
#include <string>

namespace ui {
class RenderDevice;

namespace tip {

// 光标形状（唯一枚举；平台 Window::setCursorShape 消费）
enum Shape : int {
    ShapeArrow = 0,   // 默认箭头
    ShapeText  = 1,   // 文本工字（输入框）
    ShapeHand  = 2,   // 手型（按钮 / 可点行）
    ShapeDrag  = 3,   // 拖拽（视口 / 拖动区）
};

// 悬停延时（秒）：统一手感常量，单源
constexpr float kTipDelaySec = 0.45f;

// 本帧声明一个可提示/可切换光标的区域（每帧 frame() 开头清空上帧声明）
// text 可空串（= 只切光标不显示提示）；后声明的盖住先声明的（顶层优先）。
void declare(const char* id, const Rect& rect, const char* text, int shape = ShapeArrow);

// 帧末：按鼠标位置判定 hover、走延时显示、画 tooltip（边界翻转）；返回是否显示中
bool frame(RenderDevice* dev, float scale);

// 当前光标形状（AppWindow 写到平台窗口；帧末 frame() 之后读）
int cursorShape();
// 当前显示中的提示 id / 已悬停秒数（诊断）
const char* activeId();
float hoverSec();

// 自测入口（--tiptest S）：注入固定声明 + 指针覆盖（与真实悬停走同一套判定）
void testInject(const char* id, const Rect& rect, const char* text, int shape,
                float pointerX, float pointerY);
void testClear();
void logState(const char* tag);

} // namespace tip
} // namespace ui