// Screen 骨架 · screen_demo 底页宿主（AppContent "screen_demo"）
//
// 页面 = 一套 Screen：3 个空 Area + 2 条竖分割线（1/3 等宽）。
//   · 布局只用系统 API 声明：addArea(空 spaceType) + splitArea(DIR_VERTICAL, 1/3) + splitArea(DIR_VERTICAL, 0.5)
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

// 默认布局：3 个空 Area + 2 条竖分割线（1/3 等宽）。只调系统布局 API，不自算矩形。
void buildDefaultLayout(Screen& scr) {
    scr.def.id = "screen_demo";
    const Rect b = scr.bounds;
    const AreaId a = addArea(scr, b.pos.x, b.pos.y, b.size.x, b.size.y, "");
    const AreaId r = splitArea(scr, a, DIR_VERTICAL, 1.0f / 3.0f, "");   // 左 1/3 | 右 2/3
    splitArea(scr, r, DIR_VERTICAL, 0.5f, "");                           // 右 2/3 再对半 → 1/3 | 1/3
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
    UI_LOG_INFO("[screen] demo ready: areas=%d splits=%d (2 system splitters, blank areas)",
                (int)host->scr.areas.size(), (int)host->scr.def.splits.size());
    app->setContentData(host);
    setPrimaryScreen(&host->scr);   // 底内容层主 Screen（共享模式/诊断入口的目标）
}

void screenDemoShutdown(AppWindow* app) {
    DemoHost* host = hostOf(app);
    if (!host) return;
    if (primaryScreen() == &host->scr) setPrimaryScreen(nullptr);
    clearUndo();                // 宿主销毁前清空 undo 栈（防悬垂 Screen/Area 指针）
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