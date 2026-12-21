// ============================================================
// 基础窗口处理器 — 框架文件（各模块已拆分到独立 .cpp）
//   WinHandlers_Basic.cpp     : form::drawLabel（共享原语）
//   Basic_Warning.cpp         : 警告窗口
//   Basic_Settings.cpp        : 设置/关于窗口
//   Basic_SideSet.cpp         : 侧边设置窗口
//   Basic_Dock.cpp            : 停靠窗口
//   Basic_Debug.cpp           : 调试窗口
//   Basic_Card.cpp            : 文字卡片窗口
//   Basic_Engine.cpp          : UI引擎设置窗口
// 内部共享声明：WinHandlers_Basic_Internal.h
// ============================================================
#include "WinHandlers.h"
#include "UiContext.h"
#include "WinControls.h"
#include "../Element.h"
#include "WinHandlers_Basic_Internal.h"

namespace ui {

// ============================================================
// 共享表单原语（对照参考各窗通用画法）
// ============================================================
namespace form {

// 表单标签：画法已收编到 wctl::drawFormLabel（全引擎唯一实现）
// 此处保留参数形态（x/y/w 三段）以兼容既有调用点，内部直接转发
void drawLabel(RenderDevice* dev, float x, float y, float w,
               const char* text, float alpha) {
    wctl::drawFormLabel(dev, Rect(Vec2(x, y), Vec2(w, 18.0f * g_uiCtx.scale)),
                        text, alpha);
}

// 表单输入框已提升为共享原语 wctl::drawInput（WinControls）：
// 支持占位提示/焦点边框/光标闪烁/UTF-8 偏移定位，模板窗调用见渲染处
} // namespace form

} // namespace ui
