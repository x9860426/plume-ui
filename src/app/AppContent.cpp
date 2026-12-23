// AI生成
#include "AppContent.h"
#include "AppWindow.h"
#include "../ui/MainPreview.h"   // 启动主页面："main" = 标签页预览（悬浮窗列表 / 快捷模板 / 其他底页）
#include "../ui/screen/ScreenImeTest.h"    // P3.2 IME 测试页：AppContent "ime_test" → Screen/Space "ime.test"
#include "../ui/screen/ScreenDemo.h"       // screen_demo 底页：AppContent "screen_demo" → Screen（3 空 Area + 2 条系统分割线）
#include "../ui/Element.h"
#include "../render/RenderDevice.h"
#include "../ui/Theme.h"
#include "../ui/win/WinControls.h"
#include "../ui/win/UiTime.h"      // kHintStaySec：提示标准停留时长（全工程单源）
#include <map>

namespace ui {

// 启动默认内容（单源，见 AppContent.h 说明）。
// 历史：默认曾是 "game"（游戏主页）→ "base" → "login"（已废弃）→ "start"
// → "game"（游戏主页）→ "main"（原 MainUI 演示页已删；现 = 标签页预览页）。
const char* const kDefaultAppContent = "main";

// ---- 全局浮层提示（toast，任意模块可触发） ----
// anchor 只决定「画在屏幕哪」，状态/计时/绘制仍只有一份（见 AppContent.h）。
// 「浮层提示-下」= showToast（贴底 64）；「浮层提示-中」= showToastCentered（屏幕正中）。
static struct {
    std::string msg;
    float t = 0.0f;
    ToastAnchor anchor = ToastAnchorBottom;
} g_toast;
void showToast(const char* msg) {           // 浮层提示-下
    g_toast.msg = msg ? msg : "";
    g_toast.t = kHintStaySec;   // 停留时长单源（ui/win/UiTime.h），页面不许自己再定秒数
    g_toast.anchor = ToastAnchorBottom;
}
void showToastCentered(const char* msg) {   // 浮层提示-中：同一条提示，画在屏幕正中
    g_toast.msg = msg ? msg : "";
    g_toast.t = kHintStaySec;
    g_toast.anchor = ToastAnchorCenter;
}
const char* toastMsg() { return g_toast.msg.c_str(); }
float toastT() { return g_toast.t; }
ToastAnchor toastAnchor() { return g_toast.anchor; }
void tickToast(float dt) {
    if (g_toast.t > 0.0f) g_toast.t -= dt;
    if (g_toast.t < 0.0f) g_toast.t = 0.0f;
}

// ============================================================
// 注册表（进程全局：处理器纯函数，私有态在 app->contentData()）
// ============================================================
static std::map<std::string, AppContentHandler>& registry() {
    static std::map<std::string, AppContentHandler> m;
    return m;
}

void registerAppContent(const AppContentHandler& h) { registry()[h.name] = h; }

const AppContentHandler* findAppContent(const char* name) {
    auto it = registry().find(name ? name : "main");
    return it == registry().end() ? nullptr : &it->second;
}

std::vector<std::string> listAppContents() {
    std::vector<std::string> out;
    out.reserve(registry().size());
    for (const auto& kv : registry()) out.push_back(kv.first);   // map 本身按名字升序
    return out;
}

// ============================================================
// 内置 "main" 处理器：标签页预览（ui/MainPreview.*）
// 顶部分段选项切换：全部悬浮窗 / 快捷模板 / 其他底页；内容滚动走 RegionSystem。
// ============================================================
static void mainInit(AppWindow* app)     { mainpreview::init(app); }
static void mainShutdown(AppWindow* app) { mainpreview::shutdown(app); }
static void mainResize(AppWindow* app, int w, int h) { mainpreview::resize(app, w, h); }
static void mainUpdate(AppWindow* app, Input& in)    { mainpreview::update(app, in); }
static void mainRender(AppWindow* app, RenderDevice* dev) { mainpreview::render(app, dev); }
static void mainCollectText(AppWindow* app, std::string& out) { mainpreview::collectText(app, out); }

// 内置 "game" 处理器（游戏主页面 GameHome）已删除（Plume-UI 移植：启动回 "main" 主绘制页）。

// 内置 "screen_demo" 处理器：Screen 底页（3 个「共享窗」Area，spaceType = 共享窗 Space "win.debug_settings" + 2 条竖分割线，Screen 系统派发绘制）→ screen/ScreenDemo.*
// 内置 "start"（启动页 StartPage + account/AccountPanel + LocalAccount + 文字卡片 base_*）
// 与内置 "test"（ScreenTestHost + Space "text.test"）已彻底删除。

void registerBuiltinAppContents() {
    static bool done = false;
    if (done) return;
    done = true;
    registerAppContent({ "main", mainInit, mainShutdown, mainResize,
                         mainUpdate, mainRender, mainCollectText });
    // screen_demo：Screen 底页（3 个「共享窗」Area（共享窗 Space "win.debug_settings"）+ 2 条竖分割线）
    registerAppContent({ "screen_demo", screen::screenDemoInit, screen::screenDemoShutdown, screen::screenDemoResize,
                         screen::screenDemoUpdate, screen::screenDemoRender, screen::screenDemoCollectText });
    // P3.2 IME 中文输入测试页（手工验收入口：--content ime_test；3 个输入框 + 实时 preedit/光标状态）
    registerAppContent({ "ime_test", screen::screenImeTestInit, screen::screenImeTestShutdown,
                         screen::screenImeTestResize, screen::screenImeTestUpdate,
                         screen::screenImeTestRender, screen::screenImeTestCollectText });
}

} // namespace ui