#pragma once
#include "BusinessCtx.h"
// ============================================================
// UI 引擎上下文接口（UI 引擎层 → 应用层注入）
//
// 设计目的：打破 ui/win/ → app/ 的层级倒置。
// 原先 AppFwd.h 在 app/ 目录，被 ui/win/ 的 WinCommon.h 包含，
// 导致 UI 引擎依赖应用层。现在接口声明移到 UI 引擎层，
// app/AppWindow.cpp 实现这些函数，依赖方向正确。
//
// 语义保证（单线程逐应用驱动，见 AppWindow::frame）：
//   主循环每帧 currentApp = 待驱动应用 → 该应用栈帧内所有
//   update/render/click/hover 调用中，宏取到的都是本应用数据。
//   应用 A 的悬浮窗栈/区域系统/输入路由与应用 B 完全隔离。
// ============================================================

namespace ui {

class AppWindow;
struct UiContext;
struct BusinessCtx;
class LayerStack;
class WindowManager;
class RegionSystem;
class DropdownSystem;
class SplitterSystem;
class SandboxSystem;

AppWindow* currentApp();

const char* currentContentName();

UiContext&      appCtx();
BusinessCtx&    appBusinessCtx();
LayerStack&     appLayerStack();
WindowManager&  appWinMgr();
RegionSystem&   appRegions();
DropdownSystem& appDropdowns();
SplitterSystem& appSplitters();
SandboxSystem&  appSandboxes();

bool appSuspendWindows();
bool appEmbedded();   // 当前 AppWindow 是否嵌入子窗口（分割区「模拟底」；见 AppWindow::createEmbedded）
// 嵌入子窗里开悬浮窗 → 直接转宿主那层（真悬浮窗，不嵌套）；返回 -1 = 非嵌入/无宿主（回落自己的 layerStack）
int appEmbeddedOpenWindow(const char* configId);
int appEmbeddedOpenWarning(const char* title, const char* msg);
bool appBackendIsVulkan();
bool appVulkanAvailable();

} // namespace ui

#define g_uiCtx       (::ui::appCtx())
#define g_businessCtx (::ui::appBusinessCtx())
#define g_layerStack  (::ui::appLayerStack())
#define g_winMgr      (::ui::appWinMgr())
#define g_regions     (::ui::appRegions())
#define g_dropdowns   (::ui::appDropdowns())
#define g_splitters   (::ui::appSplitters())
#define g_sandboxes   (::ui::appSandboxes())