// Screen 骨架 · Demo 内容处理器（"screen_demo"，底内容层主 Screen）
//
// 流程：内容层（AppWindow::frame → content_->render）→ screenDemoRender → screenRender：
//   逐 Area dev->setScissorRect(area.rect) → 画 Strip → Space::render → 按钮/焦点环/分割线。
// 布局：首次启动建默认（左 72% 3D 视口 / 右 28% 属性面板）并写 .layout；
//       之后启动读回；拖完分割线 / 合并 / 拆分（layoutDirty）松手即存盘。
// 共享：本 Screen 登记为「主 Screen」（setPrimaryScreen），悬浮窗 "screen_float" 在共享模式开时与其同类型 Area 共用实例。
#include "ScreenDemo.h"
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

constexpr const char* kDemoLayoutRel = "userdata/screens/demo.layout";
constexpr Dp kDemoHeaderStripDp{ 30.0f };   // 默认布局 props 区 header 条带厚度（dp）

struct DemoHost {
    Screen scr;
    bool loadedFromFile = false;
    bool savedOnce = false;
};

DemoHost* hostOf(AppWindow* app) {
    return static_cast<DemoHost*>(app->contentData());
}

// 内容层矩形 = 顶栏下方整块（顶栏「占空间」，内容只画在它下面）；P3.6 再扣安全区 inset
Rect contentBounds(AppWindow* app) {
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    const float barH = app->ctx.appTitleBarH;
    const float l = app->ctx.safeL, t = app->ctx.safeT, r = app->ctx.safeR, b = app->ctx.safeB;
    const float w = std::max(1.0f, (float)lw - l - r);
    const float h = std::max(1.0f, (float)lh - barH - t - b);
    return Rect(l, barH + t, w, h);
}
// P3.6 安全区参与布局的日志（值变化/宿主重排时打）
void logSafeInset(AppWindow* app, const Rect& b, const char* tag) {
    UI_LOG_INFO("[screen] %s safe inset l=%.0f t=%.0f r=%.0f b=%.0f -> bounds (%.0fx%.0f at %.0f,%.0f)",
                tag, app->ctx.safeL, app->ctx.safeT, app->ctx.safeR, app->ctx.safeB,
                b.size.x, b.size.y, b.pos.x, b.pos.y);
}

bool sameRect(const Rect& a, const Rect& b) {
    return a.pos.x == b.pos.x && a.pos.y == b.pos.y &&
           a.size.x == b.size.x && a.size.y == b.size.y;
}

// 默认布局（设计文档 §8.3 例子同款）：整页给 3D 视口 → 竖切 72% / 28% 给属性面板
void buildDefaultLayout(Screen& scr) {
    scr.def.id = "demo";
    const Rect b = scr.bounds;
    const AreaId a = addArea(scr, b.pos.x, b.pos.y, b.size.x, b.size.y, "view.3d");
    const AreaId p = splitArea(scr, a, DIR_VERTICAL, 0.72f, "props");
    StripDef head;
    head.kind = "header";
    head.align = 0;
    head.size = kDemoHeaderStripDp.v;
    head.title = u8"属性";
    addStrip(scr, p, head);
}

void logSummary(const Screen& scr, const char* tag) {
    const SplitNode* sp = nullptr;
    for (const SplitNode& n : scr.nodes) {
        if (n.area < 0) { sp = &n; break; }
    }
    UI_LOG_INFO("[screen] %s: id=%s areas=%d splits=%d ratio=%.3f max=%d edges=%d verts=%d",
                tag, scr.def.id.c_str(), (int)scr.areas.size(), (int)scr.def.splits.size(),
                sp ? sp->ratio : 0.0f, scr.maximized, (int)scr.edges.size(), (int)scr.verts.size());
    for (const Area& a : scr.areas) {
        UI_LOG_INFO("[screen]   area %d '%s' type=%s rect=(%.0f,%.0f,%.0f,%.0f) content=(%.0f,%.0f,%.0f,%.0f) inst=%d refs=%d state=%s",
                    a.id, a.name.c_str(), a.spaceType.c_str(),
                    a.rect.pos.x, a.rect.pos.y, a.rect.size.x, a.rect.size.y,
                    a.content.pos.x, a.content.pos.y, a.content.size.x, a.content.size.y,
                    a.inst ? a.inst->id : -1, a.inst ? a.inst->refs : 0,
                    (a.inst && a.inst->state) ? "ok" : "null");
    }
    for (const SharedEdge& e : scr.edges) {
        UI_LOG_INFO("[screen]   shared edge %d: area %d | area %d dir=%c ratio=%.3f v0=(%.0f,%.0f) v1=(%.0f,%.0f)",
                    e.id, e.areaA, e.areaB, e.dir == DIR_HORIZONTAL ? 'H' : 'V', e.ratio,
                    (e.v0 >= 0 && e.v0 < (int)scr.verts.size()) ? scr.verts[(size_t)e.v0].x : -1.0f,
                    (e.v0 >= 0 && e.v0 < (int)scr.verts.size()) ? scr.verts[(size_t)e.v0].y : -1.0f,
                    (e.v1 >= 0 && e.v1 < (int)scr.verts.size()) ? scr.verts[(size_t)e.v1].x : -1.0f,
                    (e.v1 >= 0 && e.v1 < (int)scr.verts.size()) ? scr.verts[(size_t)e.v1].y : -1.0f);
    }
}

void saveIfDirty(DemoHost& h, const char* tag) {
    if (!h.scr.layoutDirty) return;
    h.scr.layoutDirty = false;
    saveScreenLayout(h.scr, kDemoLayoutRel);
    logSummary(h.scr, tag);
}

} // namespace

void screenDemoInit(AppWindow* app) {
    registerBuiltinSpaces();
    auto* host = new DemoHost();
    host->scr.myHostId = 0;
    host->scr.bounds = contentBounds(app);
    host->scr.scale = app->ctx.scale;
    if (loadScreenLayout(host->scr, kDemoLayoutRel)) {
        host->loadedFromFile = true;
        logSummary(host->scr, "demo layout loaded");
    } else {
        buildDefaultLayout(host->scr);
        layoutScreen(host->scr, host->scr.bounds, host->scr.scale);
        host->savedOnce = saveScreenLayout(host->scr, kDemoLayoutRel);
        logSummary(host->scr, "demo default saved");
    }
    app->setContentData(host);
    setPrimaryScreen(&host->scr);   // 主 Screen：共享模式的目标（悬浮窗宿主据此绑定）
    screenShareLog(host->scr, "demo primary ready");
    logSafeInset(app, host->scr.bounds, "init");   // P3.6 安全区 inset 参与初始布局日志
}

void screenDemoShutdown(AppWindow* app) {
    DemoHost* host = hostOf(app);
    if (!host) return;
    saveIfDirty(*host, "demo layout saved on shutdown");
    if (primaryScreen() == &host->scr) setPrimaryScreen(nullptr);
    clearUndo();                // P3.4：Screen 销毁前清空命令栈（防悬垂 Screen/Area 指针）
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
    if (!sameRect(b, host->scr.bounds)) {
        logSafeInset(app, b, "bounds change");
        layoutScreen(host->scr, b, app->ctx.scale);
    }
    // 触摸触点表（多指）：每根触点独立 PointerEvent（id 偏移），与鼠标主指针并存
    Vec2 tp[kTouchMaxContacts];
    unsigned long long ti[kTouchMaxContacts];
    int tn = app->touchContacts(tp, ti, kTouchMaxContacts);
    screenUpdate(host->scr, in, app->ctx.scale, app->frameDt(), tp, ti, tn);
    if (in.mouseReleased(0)) saveIfDirty(*host, "demo layout saved after drag");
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