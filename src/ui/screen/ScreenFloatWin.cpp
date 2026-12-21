// Screen 骨架 · 共享窗口悬浮窗实现（P2.3）
//
// 悬浮窗内容区 = Screen（同 Screen/Area/Strip/Space + 分割线，可再 splitArea 分分支），
// 不再为悬浮窗另写整页 content handler：
//   · 配置：动态登记 WindowConfig "screen_float"（拖拽/缩放/悬浮样式/关闭钮）
//   · 处理器：handler_screen_float 直接把窗口内容区几何当 Screen.bounds：
//       render → screenRender（逐 Area setScissorRect(area.rect) → Space::render）
//       click / hover / drag / release / wheel → screenPointerEvent（PointerEvent.host = 窗口实例 id）
//   · 共享模式：标题条带点击 = setSharedMode(!sharedMode()) 开关；
//       开 → registerSharedHost 使本窗 view.3d Area 与主 Screen 同类型 Area 共用 SpaceInstance（refs=2，一份状态）
//       关 → unshareArea 拆回独立实例
//   · 引用计数：窗口销毁（~FloatHost）→ screenShutdown → 释放本宿主引用；最后一个宿主关闭才 shutdown 状态
#include "ScreenFloatWin.h"
#include "Screen.h"
#include "BuiltinSpaces.h"
#include "../win/HandlerRegistry.h"
#include "../win/WindowConfig.h"
#include "../win/WindowInstance.h"
#include "../win/WindowButtons.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../win/WindowManager.h"
#include "../focus/FocusManager.h"   // P3.1 统一焦点管理器：悬浮窗宿主 Tab 焦点链 provider
#include "../win/LayerStack.h"
#include "../../core/Log.h"
#include "../../render/RenderDevice.h"
#include <algorithm>
#include <string>

namespace ui {
namespace screen {
namespace {

constexpr const char* kFloatConfigId = "screen_float";
constexpr const char* kFloatHandler = "handler_screen_float";
constexpr Dp kFloatTitleStripDp{ 26.0f };   // 标题条带厚度（dp）

struct FloatHost {
    Screen scr;
    bool inited = false;

    ~FloatHost() {
        UI_LOG_INFO("[screen] float window host destroyed: releasing screen refs (sharedMode=%d)", sharedMode() ? 1 : 0);
        if (scr.myHostId > 0) focus::forgetHost(scr.myHostId);   // P3.1：摘焦点 provider + 若焦点在本宿主则清焦点（myHostId=0 是主 Screen，ensureInit 未跑时不误清）
        screenShutdown(scr);        // 引用计数 -1：共享实例只剩一个宿主时保持，归零才 shutdown
    }
};

FloatHost& hostOf(WindowInstance& win) { return win.getState<FloatHost>(); }

Rect floatBounds(const WindowInstance& win) {
    const float th = wbtn::titleBarHeight(win);
    const float pad = toPx(kFloatPadDp, g_uiCtx.scale).v;
    return Rect(win.x + pad, win.y + th + pad,
                std::max(1.0f, win.w - pad * 2.0f), std::max(1.0f, win.h - th - pad * 2.0f));
}

// P3.1 统一焦点管理器 provider：悬浮窗 Screen 内 Area 控件收集 / 激活（Tab 焦点链跨宿主）
void floatCollectFocus(int hostId, std::vector<focus::FocusItem>& out) {
    WindowInstance* w = g_layerStack.findWindow(hostId);
    if (!w) return;
    FloatHost& h = hostOf(*w);
    if (!h.inited) return;
    focus::collectScreenItems(h.scr, hostId, out);
}

bool floatActivateFocus(int hostId, const char* key, int area) {
    WindowInstance* w = g_layerStack.findWindow(hostId);
    if (!w) return false;
    FloatHost& h = hostOf(*w);
    if (!h.inited) return false;
    return focus::activateScreenItem(h.scr, area, key);
}

void ensureInit(WindowInstance& win, FloatHost& h) {
    if (h.inited) return;
    h.inited = true;
    registerBuiltinSpaces();
    h.scr.myHostId = win.id;                 // 输入归属：PointerEvent.host = 悬浮窗实例 id
    h.scr.def.id = "float";
    h.scr.bounds = floatBounds(win);
    h.scr.scale = g_uiCtx.scale;
    const Rect b = h.scr.bounds;
    const AreaId a = addArea(h.scr, b.pos.x, b.pos.y, b.size.x, b.size.y, "view.3d");
    StripDef head;
    head.kind = "header";
    head.align = 0;
    head.size = kFloatTitleStripDp.v;
    head.title = u8"共享窗口（点此切换共享模式）";
    addStrip(h.scr, a, head);
    layoutScreen(h.scr, b, h.scr.scale);
    focus::registerHostFocus(win.id, floatCollectFocus, floatActivateFocus);   // P3.1：悬浮窗宿主 Tab 焦点链（provider）
    registerSharedHost(h.scr, a);            // 共享模式开 → 与主 Screen 同类型 Area 共用实例；关 → 独立实例
    UI_LOG_INFO("[screen] float window init: win=%d area=%d type=view.3d sharedMode=%d",
                win.id, a, sharedMode() ? 1 : 0);
    screenShareLog(h.scr, "float init");
}

void refreshHeaderTitle(FloatHost& h) {
    Area* a = findArea(h.scr, 0);
    if (!a || a->strips.empty()) return;
    a->strips[0].title = sharedMode() ? u8"共享窗口 · 共享模式：开（点此改独立）"
                                      : u8"共享窗口 · 共享模式：关（点此改共享）";
}

void floatRender(RenderDevice* dev, WindowInstance& win, float alpha) {
    (void)alpha;
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    h.scr.bounds = floatBounds(win);
    layoutScreen(h.scr, h.scr.bounds, g_uiCtx.scale);
    refreshHeaderTitle(h);
    screenRender(h.scr, dev, g_uiCtx.scale);
}

bool floatClick(WindowInstance& win, const Vec2& m) {
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    Area* a = findArea(h.scr, 0);
    if (a && !a->strips.empty()) {
        const Rect sr = screenStripRect(*a, a->strips[0], h.scr.scale);
        if (sr.contains(m)) {
            setSharedMode(!sharedMode());
            refreshHeaderTitle(h);
            screenShareLog(h.scr, "float toggle sharedMode");
            return true;
        }
    }
    PointerEvent ev;
    ev.id = 0;
    ev.pos = m;
    ev.phase = PointerDown;
    ev.button = 0;
    ev.pointerType = g_winMgr.isPointerTouch() ? 1 : 0;
    ev.host = h.scr.myHostId;
    screenPointerEvent(h.scr, ev, g_uiCtx.scale);
    return true;   // 消费：后续 drag / release 由 WindowManager 转回本处理器（成对）
}

void floatHover(WindowInstance& win, const Vec2& m) {
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    PointerEvent ev;
    ev.id = 0;
    ev.pos = m;
    ev.phase = PointerMove;
    ev.host = h.scr.myHostId;
    screenPointerEvent(h.scr, ev, g_uiCtx.scale);
}

void floatDrag(WindowInstance& win, const Vec2& m) {
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    PointerEvent ev;
    ev.id = 0;
    ev.pos = m;
    ev.phase = PointerMove;
    ev.host = h.scr.myHostId;
    screenPointerEvent(h.scr, ev, g_uiCtx.scale);
}

void floatRelease(WindowInstance& win, const Vec2& m) {
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    PointerEvent ev;
    ev.id = 0;
    ev.pos = m;
    ev.phase = PointerUp;
    ev.host = h.scr.myHostId;
    screenPointerEvent(h.scr, ev, g_uiCtx.scale);
}

bool floatWheel(WindowInstance& win, const Vec2& m, float delta) {
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    PointerEvent ev;
    ev.id = 0;
    ev.pos = m;
    ev.phase = PointerMove;
    ev.scroll = delta;
    ev.host = h.scr.myHostId;
    screenPointerEvent(h.scr, ev, g_uiCtx.scale);
    return true;   // 窗内滚轮已消费，不穿透到底层内容
}

void floatUpdate(WindowInstance& win, float dt) {
    FloatHost& h = hostOf(win);
    ensureInit(win, h);
    screenTick(h.scr, dt);   // 手势时钟（触屏长按拖线）
}

} // namespace

void screenRegisterFloatingWindow() {
    if (FindWindowConfig(kFloatConfigId)) return;    // 幂等（直接问配置表，不另存 static 布尔）
    RegisterWindowConfig({ kFloatConfigId, "共享窗口",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE,
      460, 360, 280, 220, CLOSE_BUTTON_ONLY, 0, kFloatHandler, 0,
      {12,12,12,12}, LAYER_DEV, false, 32.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_TL, u8"共享窗口：内容区=Screen（view.3d）；点标题条切换共享/独立" });
    WinHandler h;
    h.render = floatRender;
    h.click = floatClick;
    h.hover = floatHover;
    h.drag = floatDrag;
    h.release = floatRelease;
    h.wheel = floatWheel;
    h.update = floatUpdate;
    g_handlers.registerHandler(kFloatHandler, h);
    UI_LOG_INFO("[screen] floating window registered: %s (%s)", kFloatConfigId, kFloatHandler);
}

void screenFloatSplitForCheck() {
    WindowInstance* w = g_layerStack.findWindowByConfig(kFloatConfigId);
    if (!w) { UI_LOG_INFO("[screen] floatsplit: no screen_float window"); return; }
    FloatHost& h = hostOf(*w);
    ensureInit(*w, h);
    if (h.scr.areas.empty()) return;
    const std::string ty = h.scr.areas[0].spaceType;
    const AreaId nid = splitArea(h.scr, h.scr.areas[0].id, DIR_HORIZONTAL, 0.5f, ty.c_str());
    UI_LOG_INFO("[screen] floatsplit: float win=%d area0 split -> %d (%s)", w->id, nid, ty.c_str());
    screenShareLog(h.scr, "float after split");
}

} // namespace screen
} // namespace ui