#pragma once
// ============================================================
// 「调试」页页面本体共享声明（实现：Basic_Debug.cpp）
// 「调试」悬浮窗（RegionSystem 区域）与 Screen 的“调试” Space（SpaceDebug.cpp）
// 共用同一份页面绘制 —— 禁止另写第二套。
// ============================================================
#include "WinCommon.h"

namespace ui {
namespace dbg {

// 页面本体绘制：page = 0 性能 / 1 状态 / 2 输入 / 3 日志 / 4 违规（同「调试」窗页签序）。
// 只画内容：从 (clipX, clipY) 起排，纵向上移 scrollY，宽 contentW；裁剪由调用方准备好。
// winCount = 输入页「调试窗口 N个」的数（窗口传 sameTypeWindowCount；Space 传调试窗实例数）。
void drawPageBody(RenderDevice* dev, int page, float clipX, float clipY, float contentW,
                  float scrollY, float alpha, int winCount);

} // namespace dbg
} // namespace ui