// AI生成
#pragma once
// ============================================================
// 启动主页面（AppContent "main"）· 标签页预览
//
// 顶部三标签（顶部切换选项，可切换）：
//   0 全部悬浮窗：WINDOW_CONFIGS + g_dynamicConfigs 全部注册的悬浮窗行卡
//   1 快捷模板  ：全部 wctl::drawCtl 交互控件模板（卡片网格，与编辑器模板面板同口径）
//   2 其他底页  ：AppContent 注册表中除 "main" 外的底页（点卡 requestContentSwitch 进入）
// 列表/网格滚动、裁剪、滚动条统一走系统 RegionSystem；本模块只管几何与派发。
// ============================================================
#include <string>

namespace ui {

struct AppWindow;
class RenderDevice;
class Input;

namespace mainpreview {

void init(AppWindow* app);
void shutdown(AppWindow* app);
void resize(AppWindow* app, int w, int h);
void update(AppWindow* app, Input& in);
void render(AppWindow* app, RenderDevice* dev);
void collectText(AppWindow* app, std::string& out);

} // namespace mainpreview

} // namespace ui