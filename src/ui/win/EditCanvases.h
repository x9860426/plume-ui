// 两类「单独编辑画布」的独立模块边界。
//
// 设计约束（2026-11-29）：
//   · ScrollContainerCanvas：滚轮容器编辑器。关心可视区、内容扩展方向、滚动内容边界。
//   · SoloSandboxCanvas：沙盘式编辑器。关心中心原点、无限/有限画布、等距网格。
//   两者只共享底层 RenderDevice / SandboxSystem 和元素基础类型，不互相调用、不共用画布规则。
#pragma once

#include "WinHandlers_ModPage.h"

namespace ui::modpage {

struct CanvasFrame {
    bool valid = false;
    Vec2 center;                 // 用于 SandboxSystem fit 的世界中心
    Vec2 size;                   // 用于 fit 的世界尺寸
    Rect visibleWorld;           // 滚轮容器：真实可视区；沙盘式：有限画布边界
    float extensionW = 0.0f;     // 仅滚轮容器使用
    float extensionH = 0.0f;
    bool finiteW = false;        // 沙盘式：宽轴是否封边（元素专属参数 P_SB_W > 1）
    bool finiteH = false;        // 沙盘式：高轴是否封边（元素专属参数 P_SB_H > 1）
};

enum class CanvasKind { None, ScrollContainer, SoloSandbox, Divider, Fold };
CanvasKind canvasKindOf(const State::WILayer* root);

// ---- 滚轮容器编辑器（独立实现，见 ScrollContainerCanvas.cpp）----
CanvasFrame makeScrollContainerFrame(const State& st, const State::WILayer& root);
void drawScrollContainerCanvas(RenderDevice* dev, const SandboxHandle& h,
                               const CanvasFrame& f, float alpha, float uiScale);
bool resolveScrollContainerChild(const State::WILayer& parent, State::WILayer& child,
                                 float anchorX, float anchorY);

// ---- 分割线（二分容器）编辑器：取景框 = 分割线自身矩形，无网格/轴线/沙盘世界 ----
CanvasFrame makeDividerFrame(const State& st, const State::WILayer& root);

// ---- 折叠卡片编辑器：取景框 = 内容区（卡片去掉标题条），无网格/轴线/沙盘世界 ----
CanvasFrame makeFoldFrame(const State& st, const State::WILayer& root);

// ---- 沙盘式编辑器（独立实现，见 SoloSandboxCanvas.cpp）----
CanvasFrame makeSoloSandboxFrame(const State& st, const State::WILayer& root);
// editRoot=true：正在【进入】的沙盘子元素直接用设计像素落在世界原点；
// false：主画板上的内嵌沙盘，仍按容器在画板上的矩形整体缩放。
bool resolveSoloSandboxChild(const State::WILayer& parent, State::WILayer& child,
                             float anchorX, float anchorY, bool editRoot);

} // namespace ui::modpage
