// Screen 骨架 · IME 测试页宿主（AppContent "ime_test" → Screen 单 Area Space "ime.test"）
// 与 ScreenTestHost 同一套 Screen 驱动：screenUpdate 接统一输入路由（点输入框获焦），
// screenRender 逐 Area 裁剪后调 Space::render（ime.test 画标题/说明/三个输入框/状态区）。
#include "ScreenImeTest.h"
#include "Screen.h"
#include "ScreenUndo.h"     // P3.4 宿主销毁前清 undo 栈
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

struct ImeTestHost {
    Screen scr;
};

ImeTestHost* hostOf(AppWindow* app) {
    return static_cast<ImeTestHost*>(app->contentData());
}

Rect fullBounds(AppWindow* app) {
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    const float barH = app->ctx.appTitleBarH;
    // P3.6：扣安全区 inset（Win 全 0 时与原值一致）
    const float l = app->ctx.safeL, t = app->ctx.safeT, r = app->ctx.safeR, b = app->ctx.safeB;
    return Rect(l, barH + t, (float)std::max(1.0f, (float)lw - l - r),
                std::max(1.0f, (float)lh - barH - t - b));
}

} // namespace

void screenImeTestInit(AppWindow* app) {
    registerBuiltinSpaces();
    auto* host = new ImeTestHost();
    host->scr.def.id = "ime_test";
    host->scr.bounds = fullBounds(app);
    host->scr.scale = app->ctx.scale;
    const Rect b = host->scr.bounds;
    addArea(host->scr, b.pos.x, b.pos.y, b.size.x, b.size.y, "ime.test");
    layoutScreen(host->scr, b, host->scr.scale);
    UI_LOG_INFO("[screen] content 'ime_test': Screen area0=ime.test (%dx%d) —— 点输入框后用中文输入法测试",
                (int)b.size.x, (int)b.size.y);
    app->setContentData(host);
}

void screenImeTestShutdown(AppWindow* app) {
    ImeTestHost* host = hostOf(app);
    if (!host) return;
    clearUndo();                 // P3.4：宿主销毁前清 undo 栈（嵌入子窗由系统护栏忽略）
    screenShutdown(host->scr);   // 内部 Space shutdown 会 blurAll 摘文本焦点（防焦点悬垂）
    delete host;
    app->setContentData(nullptr);
}

void screenImeTestResize(AppWindow* app, int w, int h) {
    (void)w; (void)h;
    ImeTestHost* host = hostOf(app);
    if (!host) return;
    layoutScreen(host->scr, fullBounds(app), app->ctx.scale);
}

void screenImeTestUpdate(AppWindow* app, Input& in) {
    ImeTestHost* host = hostOf(app);
    if (!host) return;
    const Rect b = fullBounds(app);
    // P3.6 复检：bounds 变化四字段全比较（含 pos.x，左右 inset 同增同减宽度不变时也要重排）
    if (b.size.x != host->scr.bounds.size.x || b.size.y != host->scr.bounds.size.y ||
        b.pos.y != host->scr.bounds.pos.y || b.pos.x != host->scr.bounds.pos.x) {
        layoutScreen(host->scr, b, app->ctx.scale);
    }
    Vec2 tp[kTouchMaxContacts];
    unsigned long long ti[kTouchMaxContacts];
    const int tn = app->touchContacts(tp, ti, kTouchMaxContacts);
    screenUpdate(host->scr, in, app->ctx.scale, app->frameDt(), tp, ti, tn);
}

void screenImeTestRender(AppWindow* app, RenderDevice* dev) {
    ImeTestHost* host = hostOf(app);
    if (!host || !dev) return;
    screenRender(host->scr, dev, app->ctx.scale);
}

void screenImeTestCollectText(AppWindow* app, std::string& out) {
    ImeTestHost* host = hostOf(app);
    if (!host) return;
    screenCollectText(host->scr, out);
}

} // namespace screen
} // namespace ui