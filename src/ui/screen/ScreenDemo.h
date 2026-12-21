#pragma once
// ============================================================
// Screen 骨架 · Demo 内容处理器（AppContent 名 "screen_demo"）
//
// 一页两渲染（E1）：左 Area = view.3d（3D 视口）+ 右 Area = props（属性面板），
// 中间一条可拖分割线（BSP）。布局存 userdata/screens/demo.layout，重启读回。
// 启动：命令行 --content screen_demo（或将来从某页按钮切入）。
// ============================================================
#include <string>

namespace ui {

class RenderDevice;
class Input;
struct AppWindow;

namespace screen {

void screenDemoInit(AppWindow* app);
void screenDemoShutdown(AppWindow* app);
void screenDemoResize(AppWindow* app, int w, int h);
void screenDemoUpdate(AppWindow* app, Input& in);
void screenDemoRender(AppWindow* app, RenderDevice* dev);
void screenDemoCollectText(AppWindow* app, std::string& out);

} // namespace screen
} // namespace ui