// Screen 骨架 · IME 测试页宿主（AppContent "ime_test" → Screen 单 Area Space "ime.test"）
// P3.2 手工验收入口：`Plume-UI.exe --content ime_test`（默认 1.5s 后切页，可配 --contentafter）。
#pragma once
#include <string>

namespace ui {
struct AppWindow;
class RenderDevice;
class Input;
namespace screen {

void screenImeTestInit(AppWindow* app);
void screenImeTestShutdown(AppWindow* app);
void screenImeTestResize(AppWindow* app, int w, int h);
void screenImeTestUpdate(AppWindow* app, Input& in);
void screenImeTestRender(AppWindow* app, RenderDevice* dev);
void screenImeTestCollectText(AppWindow* app, std::string& out);

} // namespace screen
} // namespace ui