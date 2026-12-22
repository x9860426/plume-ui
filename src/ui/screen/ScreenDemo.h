// Screen 骨架 · screen_demo 底页宿主（AppContent "screen_demo"）
// 入口：主界面「其他底页 · 点按进入」点 screen_demo 卡（MainPreview openCell → requestContentSwitch）；
//       或命令行 `--content screen_demo`。
#pragma once
#include <string>

namespace ui {
struct AppWindow;
class RenderDevice;
class Input;
namespace screen {

void screenDemoInit(AppWindow* app);
void screenDemoShutdown(AppWindow* app);
void screenDemoResize(AppWindow* app, int w, int h);
void screenDemoUpdate(AppWindow* app, Input& in);
void screenDemoRender(AppWindow* app, RenderDevice* dev);
void screenDemoCollectText(AppWindow* app, std::string& out);

} // namespace screen
} // namespace ui