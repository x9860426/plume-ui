// AI生成
#include "AppContent.h"
#include "AppWindow.h"
#include "../ui/MainUI.h"
#include "../ui/StartPage.h"
#include "../ui/screen/ScreenDemo.h"   // Screen 骨架 Demo 内容处理器 "screen_demo"
#include "../ui/screen/ScreenTestHost.h"   // P2.4 旧页迁移：AppContent "test" → Screen/Space "text.test"
#include "../ui/screen/ScreenImeTest.h"    // P3.2 IME 测试页：AppContent "ime_test" → Screen/Space "ime.test"
#include "../ui/Theme.h"
#include "../ui/win/WinControls.h"
#include "../ui/win/UiTime.h"      // kHintStaySec：提示标准停留时长（全工程单源）
#include <map>

namespace ui {

// 启动默认内容（单源，见 AppContent.h 说明）。
// 历史：默认曾是 "game"（游戏主页）→ "base" → "login"（已废弃）→ "start"
// → "game"（游戏主页）→ 现为 "main"（恢复正常启动页 = 主绘制 MainUI，
//   与上一份旧备份 Plume-UI- 开局页面一致；游戏主页 GameHome 已删除）。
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
// 内置 "main" 处理器：复用主绘制 MainUI（「调用主绘制偷懒」）
// 视图实例 = MainUI，存 app->contentData()；处理器零新增绘制代码
// ============================================================
static void mainInit(AppWindow* app) {
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    auto* ui = new MainUI();
    ui->init(app->font(), app->smallFont(), app->bigFont(), lw, lh);
    app->setContentData(ui);
}
static void mainShutdown(AppWindow* app) {
    delete static_cast<MainUI*>(app->contentData());
    app->setContentData(nullptr);
}
static void mainResize(AppWindow* app, int w, int h) {
    static_cast<MainUI*>(app->contentData())->resize(w, h);
}
static void mainUpdate(AppWindow* app, Input& in) {
    static_cast<MainUI*>(app->contentData())->update(in);
}
static void mainRender(AppWindow* app, RenderDevice* dev) {
    static_cast<MainUI*>(app->contentData())->render(dev);
}
static void mainCollectText(AppWindow* app, std::string& out) {
    static_cast<MainUI*>(app->contentData())->collectText(out);
}

// ============================================================
// 内置 "test" 处理器（P2.4 已迁成 Screen 骨架：AppContent "test" → Screen 单 Area → Space "text.test"）
// 旧 testInit/testRender 等直接绘制函数已同批删除（迁完不留半套），见 ui/screen/ScreenTestHost.cpp。
// ============================================================

// 内置 "game" 处理器（游戏主页面 GameHome）已删除（Plume-UI 移植：启动回 "main" 主绘制页）。

// ============================================================
// 内置 "start" 处理器：启动页（启动默认入口）
//
// 形态：极简 —— 背景 + 中央标志/标题 + 一枚「进入游戏」+ 一行账号状态。
//   登录 / 注册不走本页：由 account/AccountPanel 面板提供（启动页「账号」），
//   本页只负责打开它；登录态由该窗写入 UiContext，本页只读展示。
// 视图实例 = StartPage，存 app->contentData()，五回调转发。
// ============================================================
static void startInit(AppWindow* app) {
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    auto* ui = new StartPage();
    ui->init(app->font(), app->smallFont(), app->bigFont(), lw, lh);
    app->setContentData(ui);
}
static void startShutdown(AppWindow* app) {
    // 先释放文本焦点再析构视图：焦点可能持有视图内 EditText（订单化顺序）
    app->winMgr.textInput().blurAll();
    delete static_cast<StartPage*>(app->contentData());
    app->setContentData(nullptr);
}
static void startResize(AppWindow* app, int w, int h) {
    static_cast<StartPage*>(app->contentData())->resize(w, h);
}
static void startUpdate(AppWindow* app, Input& in) {
    static_cast<StartPage*>(app->contentData())->update(in);
}
static void startRender(AppWindow* app, RenderDevice* dev) {
    static_cast<StartPage*>(app->contentData())->render(dev);
}
static void startCollectText(AppWindow* app, std::string& out) {
    static_cast<StartPage*>(app->contentData())->collectText(out);
}

void registerBuiltinAppContents() {
    static bool done = false;
    if (done) return;
    done = true;
    registerAppContent({ "start", startInit, startShutdown, startResize,
                         startUpdate, startRender, startCollectText });
    registerAppContent({ "main", mainInit, mainShutdown, mainResize,
                         mainUpdate, mainRender, mainCollectText });
    registerAppContent({ "test", screen::screenTestInit, screen::screenTestShutdown, screen::screenTestResize,
                         screen::screenTestUpdate, screen::screenTestRender, screen::screenTestCollectText });
    // Screen 骨架 Demo（一页两渲染：左 3D 视口 + 右属性面板；--content screen_demo 进入）
    registerAppContent({ "screen_demo", screen::screenDemoInit, screen::screenDemoShutdown,
                         screen::screenDemoResize, screen::screenDemoUpdate,
                         screen::screenDemoRender, screen::screenDemoCollectText });
    // P3.2 IME 中文输入测试页（手工验收入口：--content ime_test；3 个输入框 + 实时 preedit/光标状态）
    registerAppContent({ "ime_test", screen::screenImeTestInit, screen::screenImeTestShutdown,
                         screen::screenImeTestResize, screen::screenImeTestUpdate,
                         screen::screenImeTestRender, screen::screenImeTestCollectText });
}

} // namespace ui