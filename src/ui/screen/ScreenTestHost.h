#pragma once
// ============================================================
// Screen 骨架 · 旧页迁移宿主（AppContent "test" → Screen 单 Area 挂 Space "text.test"）
// 旧 testInit/testRender 等处理函数已同批删除（P2.4「迁完不留半套」）；
// AppContent 仍以名字 "test" 注册，行为不变（居中一行「测试win窗口」）。
// ============================================================
#include <string>

namespace ui {

class RenderDevice;
class Input;
struct AppWindow;

namespace screen {

void screenTestInit(AppWindow* app);
void screenTestShutdown(AppWindow* app);
void screenTestResize(AppWindow* app, int w, int h);
void screenTestUpdate(AppWindow* app, Input& in);
void screenTestRender(AppWindow* app, RenderDevice* dev);
void screenTestCollectText(AppWindow* app, std::string& out);

} // namespace screen
} // namespace ui