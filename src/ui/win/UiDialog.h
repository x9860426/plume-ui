#pragma once
// ============================================================
// 「一问一答」对话框骨架（全项目唯一实现）
//
// 为什么单独抽出来：确认/改名这类小窗，几何（左右内边、标题高度、
// 分隔线位置、按钮行贴底距离）只该有一份。以前 file_confirm 与
// exit_confirm 各写一套 layout()，新增窗口就变第三套 —— 本模块是
// 后续所有问答窗的唯一几何来源，新窗只写正文与按钮文案。
//
// 几何基准（沿用 file_confirm 已验收的口径）：
//   左右内边 24×scale、标题 y+16 高 26、分隔线 y+44、
//   正文 y+66 起、按钮行贴底 56、按钮 108×36、间距 12。
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"

namespace ui {
namespace uidlg {

constexpr int kMaxBtn = 3;

struct Layout {
    Rect title;                        // 标题行
    Rect sep;                          // 分隔线
    Rect body;                         // 正文区（宽 = 窗宽 - 2×内边，高 = bodyH×scale）
    Rect btn[kMaxBtn];                 // 底部按钮（居中排布）
    int  btnCount = 0;
};

// bodyH = 正文高度（逻辑像素，内部乘 scale）；btnW = 按钮宽（逻辑像素）
Layout layout(const WindowInstance& win, int btnCount, float bodyH, float btnW = 108.0f);

// 标题文字（16px 左对齐，取主题 text 色）
void drawTitle(RenderDevice* dev, const WindowInstance& win, const Layout& L,
               const char* title, float alpha);

// 动作按钮（三种语义，全项目唯一画法）：
//   kind 0 = 主行动（wctl::drawBtnAccent）
//   kind 1 = 次行动（wctl::drawBtnSecondary）
//   kind 2 = 危险（danger 底 + 白字）
//   kind 3 = 危险·已武装（更亮 + 亮描边；用于「第一次点击只武装、第二次才执行」）
void drawAction(RenderDevice* dev, const Rect& r, const char* label,
                int kind, bool hover, float alpha);

}   // namespace uidlg
}   // namespace ui
