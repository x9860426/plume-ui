// Screen 骨架 · 内置 Space：子应用测试页（"text.test"）
// 由原 AppContent "test" 旧处理器迁来（P2.4）：旧 handler 已删除，这里只保留「居中一行『测试win窗口』」。
// 纯静态内容：无私有状态（init 返回空），全部交互回调空实现 —— 「新增 Space = 新建 1 个文件 + 注册一行」示范。
#include "BuiltinSpaces.h"
#include "Screen.h"
#include "../Element.h"
#include "../Theme.h"
#include "../win/WinControls.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../../render/RenderDevice.h"
#include <algorithm>
#include <string>

namespace ui {
namespace screen {
namespace {

constexpr float kTestTextPx = 32.0f;     // 基准字号（逻辑像素；按 content 高 / 720 缩放）

void* testInit(Area& a) { (void)a; return nullptr; }
void testShutdown(Area& a, void* s) { (void)a; (void)s; }

void testRender(Area& a, void* s, RenderDevice* dev) {
    (void)s;
    if (!dev) return;
    const Rect r = a.content;
    if (r.size.x <= 1.0f || r.size.y <= 1.0f) return;
    // 逻辑尺寸全覆盖 + align=1 水平居中（drawTextScaled 内部垂直居中）；
    // 字号 = 基准 32 × (高 / 720)（与三档字体同一 720 缩放基准，非硬编码魔数）
    float px = kTestTextPx * (r.size.y / 720.0f);
    if (px < 12.0f) px = 12.0f;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"测试win窗口", r, currentColors().text, px, 1);
}

bool testClick(Area& a, void* s, const PointerEvent& ev) { (void)a; (void)s; (void)ev; return false; }
void testHover(Area& a, void* s, const PointerEvent& ev) { (void)a; (void)s; (void)ev; }
bool testWheel(Area& a, void* s, const PointerEvent& ev) { (void)a; (void)s; (void)ev; return false; }
void testDrag(Area& a, void* s, const PointerEvent& ev) { (void)a; (void)s; (void)ev; }
void testRelease(Area& a, void* s, const PointerEvent& ev) { (void)a; (void)s; (void)ev; }
void testCollect(Area& a, void* s, std::string& out) {
    (void)a; (void)s;
    out += u8"测试win窗口 ";
}

} // namespace

const SpaceType kSpaceTestText = {
    "text.test", u8"测试页",
    testInit, testShutdown, testRender,
    testClick, testHover, testWheel, testDrag, testRelease, testCollect
};

} // namespace screen
} // namespace ui