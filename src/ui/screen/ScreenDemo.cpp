// Screen 骨架 · screen_demo 底页宿主（AppContent "screen_demo"）
//
// 页面 = 一套 Screen：3 个 Area（左「底 · main」= 底页 Space "app.main" / 中「底 · ime_test」= "app.ime_test" /
//   右「共享窗 · debug_settings」= F2「调试」设置窗内容 "win.debug_settings"）+ 2 条竖分割线（1/3 等宽）。
//   · 布局只用系统 API 声明：addArea(spaceId) + splitArea(DIR_VERTICAL, 1/3) + splitArea(DIR_VERTICAL, 0.5)
//     （菜单拆分继承目标区域的 spaceType，新拆出的区域同样显示同一种内容）
//   · 每帧 screenUpdate（统一指针路由：拖分割线改比例 / 双击收拢 / 拖到边合并）→ screenRender
//   · 分割线视觉唯一实现 = SplitterSystem::drawSplitterVisual（screenRender 内部调用，页面零自画线）
// 入口：主界面「其他底页 · 点按进入」点 screen_demo 卡（MainPreview openCell → requestContentSwitch）；
//       或命令行 `--content screen_demo`。
#include "ScreenDemo.h"
#include "Screen.h"
#include "ScreenUndo.h"     // 宿主销毁前清 undo 栈
#include "BuiltinSpaces.h"
#include "../../app/AppWindow.h"
#include "../../core/Input.h"
#include "../../core/Log.h"
#include "../win/TouchSystem.h"
#include <algorithm>
#include <string>

namespace ui {
namespace screen {
namespace {

struct DemoHost {
    Screen scr;
};

DemoHost* hostOf(AppWindow* app) {
    return static_cast<DemoHost*>(app->contentData());
}

// 内容层矩形 = 顶栏下方整块（扣安全区 inset；Win 全 0 时与原值一致）
Rect contentBounds(AppWindow* app) {
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    const float barH = app->ctx.appTitleBarH;
    const float l = app->ctx.safeL, t = app->ctx.safeT, r = app->ctx.safeR, b = app->ctx.safeB;
    return Rect(l, barH + t, std::max(1.0f, (float)lw - l - r),
                std::max(1.0f, (float)lh - barH - t - b));
}

bool sameRect(const Rect& a, const Rect& b) {
    return a.pos.x == b.pos.x && a.pos.y == b.pos.y && a.size.x == b.size.x && a.size.y == b.size.y;
}

// 默认布局：3 个 Area + 2 条竖分割线（1/3 等宽）：左「底 · main」/ 中「底 · ime_test」/ 右「共享窗 · debug_settings」。
//   · 底页 Space（"app.<底页名>"）：registerAppContentSpaces() 按 AppContent 注册表自动登记 ——
//     该区 = 一个缩小版窗口：里面一份独立 AppContent（按区矩形画 + 本区坐标交互）；底页里开的悬浮窗
//     直接开宿主窗口那层（真悬浮窗，不嵌套）。
//   · 共享窗 Space（"win.debug_settings"）：F2「调试」窗配置标了 WIN_SHARED，同样配置表驱动。
// 只调系统布局 API，不自算矩形。
void buildDefaultLayout(Screen& scr) {
    scr.def.id = "screen_demo";
    const Rect b = scr.bounds;
    const std::string spMain = appContentSpaceId("main");
    const std::string spIme = appContentSpaceId("ime_test");
    const std::string spWin = sharedWindowSpaceId("debug_settings");
    const AreaId a = addArea(scr, b.pos.x, b.pos.y, b.size.x, b.size.y, spMain.c_str());
    const AreaId r = splitArea(scr, a, DIR_VERTICAL, 1.0f / 3.0f, spIme.c_str());   // 左 1/3 | 右 2/3
    splitArea(scr, r, DIR_VERTICAL, 0.5f, spWin.c_str());                           // 右 2/3 再对半 → 1/3 | 1/3
}

} // namespace

void screenDemoInit(AppWindow* app) {
    registerBuiltinSpaces();
    auto* host = new DemoHost();
    host->scr.myHostId = 0;
    // 分割线新模式（工作/开发用；Screen.splitEditMode 默认关 = 需申请开启，只有演示页这里置 true）：
    // 白底 + Area 留白圆角面板 + 外缘留白右键「新建分割」/ 分割线右键合并·互换
    host->scr.splitEditMode = true;
    host->scr.bounds = contentBounds(app);
    host->scr.scale = app->ctx.scale;
    buildDefaultLayout(host->scr);
    layoutScreen(host->scr, host->scr.bounds, host->scr.scale);
    UI_LOG_INFO("[screen] demo ready: areas=%d splits=%d (2 system splitters, app content spaces 'app.main'/'app.ime_test' + shared-window space '%s')",
                (int)host->scr.areas.size(), (int)host->scr.def.splits.size(),
                sharedWindowSpaceId("debug_settings").c_str());
    app->setContentData(host);
    setPrimaryScreen(&host->scr);   // 底内容层主 Screen（共享模式/诊断入口的目标；嵌入子窗由系统护栏忽略）
}

void screenDemoShutdown(AppWindow* app) {
    DemoHost* host = hostOf(app);
    if (!host) return;
    if (primaryScreen() == &host->scr) setPrimaryScreen(nullptr);
    clearUndo();                // 宿主销毁前清空 undo 栈（防悬垂 Screen/Area 指针；嵌入子窗由系统护栏忽略）
    screenShutdown(host->scr);
    delete host;
    app->setContentData(nullptr);
}

void screenDemoResize(AppWindow* app, int w, int h) {
    (void)w; (void)h;
    DemoHost* host = hostOf(app);
    if (!host) return;
    layoutScreen(host->scr, contentBounds(app), app->ctx.scale);
}

void screenDemoUpdate(AppWindow* app, Input& in) {
    DemoHost* host = hostOf(app);
    if (!host) return;
    const Rect b = contentBounds(app);
    if (!sameRect(b, host->scr.bounds)) layoutScreen(host->scr, b, app->ctx.scale);
    Vec2 tp[kTouchMaxContacts];
    unsigned long long ti[kTouchMaxContacts];
    const int tn = app->touchContacts(tp, ti, kTouchMaxContacts);
    screenUpdate(host->scr, in, app->ctx.scale, app->frameDt(), tp, ti, tn);
}

void screenDemoRender(AppWindow* app, RenderDevice* dev) {
    DemoHost* host = hostOf(app);
    if (!host || !dev) return;
    const Rect b = contentBounds(app);
    if (!sameRect(b, host->scr.bounds)) layoutScreen(host->scr, b, app->ctx.scale);
    screenRender(host->scr, dev, app->ctx.scale);
}

void screenDemoCollectText(AppWindow* app, std::string& out) {
    DemoHost* host = hostOf(app);
    if (!host) return;
    screenCollectText(host->scr, out);
}

} // namespace screen
} // namespace ui