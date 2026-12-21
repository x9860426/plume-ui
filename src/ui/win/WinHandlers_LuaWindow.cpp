// Lua 注册窗口处理器（handler_lua_window）
//
// Lua 脚本通过 ui.window.register(id, config) 注册自定义窗口，
// 布局从 pages/<pageId>.lua 加载，渲染/点击与 ui_page 同源：
//   · 布局：wiLayoutResolve（编辑器/运行时同一个解算入口）
//   · 绘制：wiDrawLayerContent（编辑器/运行时同一个「画什么」）
//   · 命中：凸四边形内测；onClick 元素派发事件名，winbtns 控件走内部按钮命中。
//
// 与 ui_page 的区别：ui_page 是单例窗口（一个 g_openPageId），Lua 注册的窗口
// 可以有多个不同 ID，每个从 LuaWindowRegistry 查自己的 pageId。
#include "WinHandlers.h"
#include "WindowConfig.h"
#include "WindowButtons.h"
#include "SandboxSystem.h"
#include "WinHandlers_ModPage.h"
#include "LuaWindowRegistry.h"
#include "UiContext.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace ui {
namespace luawin {

struct State {
    std::string pageId;
    bool loaded = false;
    bool ok = false;
    std::string err;
    std::vector<modpage::State::WILayer> layers;
    modpage::State layout;
    int pw = 1920, ph = 1080;
    int fit = 0;                             // 页级布局适配（与编辑器同一档）
    SandboxHandle view;
    bool viewValid = false;
};

static std::function<void(const char*, int)> g_sink;

Rect contentRect(const WindowInstance& win) {
    return Rect(Vec2(win.x, win.y), Vec2(win.w, win.h));
}

void ensureLoaded(State& p, const std::string& winId) {
    if (p.loaded) return;
    p.loaded = true;
    const LuaWindowEntry* entry = g_luaWindows.find(winId);
    if (!entry) { p.err = "Lua 窗口未注册: " + winId; return; }
    p.pageId = entry->pageId;
    if (p.pageId.empty()) { p.err = "page id 为空"; return; }
    int w = 0, h = 0, fit = 0;
    if (!modpage::loadPageWithFallback(p.pageId, p.layers, w, h, p.err, &fit)) {
        UI_LOG_WARN("[luawin] load fail id=%s err=%s", p.pageId.c_str(), p.err.c_str());
        return;
    }
    p.pw = (w > 0) ? w : 1920;
    p.ph = (h > 0) ? h : 1080;
    p.fit = fit;
    p.layout.wiLayers = p.layers;
    p.layout.wiGiz = 0;
    p.ok = true;
    UI_LOG_INFO("[luawin] load ok id=%s layers=%d size=%dx%d",
                p.pageId.c_str(), (int)p.layout.wiLayers.size(), p.pw, p.ph);
}

// 运行时视图：画布 = 页面设计画幅；窗口内容区只决定等比缩放（取小、居中、不拉扁）。
// 与编辑器同一条公式 ⇒ 编辑里摆的 = 悬浮窗里画出来的。
SandboxHandle boardHandle(const Rect& body, const Vec2& artSz) {
    return g_sandboxes.makeFitView(body, artSz);
}

bool pointInQuad(const Vec2& m, const Vec2 q[4]) {
    const float s0 = (q[1].x - q[0].x) * (m.y - q[0].y) -
                     (q[1].y - q[0].y) * (m.x - q[0].x);
    bool inside = true;
    for (int i = 0; i < 4 && inside; i++) {
        const Vec2& A = q[i];
        const Vec2& B = q[(i + 1) & 3];
        const float cr = (B.x - A.x) * (m.y - A.y) - (B.y - A.y) * (m.x - A.x);
        if ((cr > 0.0f) != (s0 > 0.0f)) inside = false;
    }
    return inside;
}

const modpage::State::WILayer* hitLayer(const State& p, const SandboxHandle& h, const Vec2& m) {
    for (int i = (int)p.layout.wiLayers.size() - 1; i >= 0; i--) {
        const modpage::State::WILayer& L = p.layout.wiLayers[(size_t)i];
        if (!L.visible) continue;
        const bool interactive = !L.onClick.empty() || L.tpl == wctl::CTL_WINBTNS;
        if (!interactive) continue;
        Vec2 qw[4]; modpage::wiLayerCornersW(L, qw);
        Vec2 q[4];
        for (int c = 0; c < 4; c++) q[c] = g_sandboxes.worldToScreen(h, qw[c]);
        if (pointInQuad(m, q)) return &L;
    }
    return nullptr;
}

std::string hitWinBtnKey(const modpage::State::WILayer& L, const SandboxHandle& h, const Vec2& m) {
    Vec2 qw[4]; modpage::wiLayerCornersW(L, qw);
    Vec2 q[4];
    for (int c = 0; c < 4; c++) q[c] = g_sandboxes.worldToScreen(h, qw[c]);
    const Vec2 e1(q[1].x - q[0].x, q[1].y - q[0].y);
    const Vec2 e2(q[3].x - q[0].x, q[3].y - q[0].y);
    const Vec2 d(m.x - q[0].x, m.y - q[0].y);
    const float l1 = std::max(1e-6f, e1.x * e1.x + e1.y * e1.y);
    const float l2 = std::max(1e-6f, e2.x * e2.x + e2.y * e2.y);
    const float tu = (d.x * e1.x + d.y * e1.y) / l1;
    const float tv = (d.x * e2.x + d.y * e2.y) / l2;
    std::vector<std::string> wbItems;
    std::vector<const char*> wbPtrs;
    if (const std::string* bs = L.ctlParams.str(wctl::P_WB_BTNS))
        wctl::splitList(*bs, wbItems, false);
    for (auto& s2 : wbItems) wbPtrs.push_back(s2.c_str());
    wctl::CtlSpec spec;
    spec.btnItems = wbPtrs.empty() ? nullptr : wbPtrs.data();
    spec.btnN     = (int)wbPtrs.size();
    std::vector<wctl::WinBtnDef> btns;
    const int nb = wctl::winBtnsParse(spec, btns);
    if (nb <= 0) return std::string();
    const float ew = std::max(1.0f, L.res.w);
    const float eh = std::max(1.0f, L.res.h);
    const Rect box(Vec2(-ew * 0.5f, -eh * 0.5f), Vec2(ew, eh));
    std::vector<Rect> rts((size_t)nb);
    wctl::winBtnsRects(box, nb, rts.data());
    const float lx = (tu - 0.5f) * ew;
    const float ly = (tv - 0.5f) * eh;
    for (int i = 0; i < nb; i++) {
        const Rect& r = rts[(size_t)i];
        if (lx >= r.pos.x && lx <= r.pos.x + r.size.x &&
            ly >= r.pos.y && ly <= r.pos.y + r.size.y)
            return btns[(size_t)i].key;
    }
    return std::string();
}

}  // namespace luawin

// ============================================================
// 对外入口
// ============================================================

void setLuaWindowEventSink(std::function<void(const char*, int)> sink) {
    luawin::g_sink = std::move(sink);
}

void renderLuaWindow(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    luawin::State& p = win.getState<luawin::State>();
    const WindowConfig* cfg = win.config();
    if (!cfg) return;
    luawin::ensureLoaded(p, cfg->id);
    if (!p.ok) return;
    const Rect body = luawin::contentRect(win);
    if (body.size.x < 40.0f || body.size.y < 30.0f) return;

    const Vec2 savedArt = modpage::wiArtSizeNow();
    const Vec2 artSz((float)(p.pw > 0 ? p.pw : 1920), (float)(p.ph > 0 ? p.ph : 1080));
    modpage::wiSetArtSize(artSz);                     // 画布 = 页面设计画幅（与编辑器同源）
    modpage::wiSetPageFit(p.fit);
    modpage::wiLayoutResolve(p.layout);
    SandboxHandle h = luawin::boardHandle(body, artSz);
    if (!h.valid) { modpage::wiSetArtSize(savedArt); return; }
    p.view = h;
    p.viewValid = true;

    for (const modpage::State::WILayer& L : p.layout.wiLayers) {
        if (!L.visible) continue;
        modpage::wiDrawLayerContent(dev, L, h, alpha, false);
    }
    modpage::wiSetArtSize(savedArt);
}

bool clickLuaWindow(WindowInstance& win, const Vec2& m) {
    luawin::State& p = win.getState<luawin::State>();
    const WindowConfig* cfg = win.config();
    if (!cfg) return true;
    luawin::ensureLoaded(p, cfg->id);
    if (!p.ok) return true;
    const Rect body = luawin::contentRect(win);
    if (!body.contains(m)) return false;
    if (!p.viewValid) return true;
    const modpage::State::WILayer* hit = luawin::hitLayer(p, p.view, m);
    if (hit) {
        if (hit->tpl == wctl::CTL_WINBTNS) {
            const std::string key = luawin::hitWinBtnKey(*hit, p.view, m);
            if (key == "close") {
                UI_LOG_INFO("[luawin] winbtn close -> close window");
                g_layerStack.closeWindow(win.id);
            }
        } else if (!hit->onClick.empty()) {
            UI_LOG_INFO("[luawin] click %s", hit->onClick.c_str());
            const LuaWindowEntry* entry = g_luaWindows.find(cfg->id);
            const int tier = entry ? entry->tier : 3;
            if (luawin::g_sink) luawin::g_sink(hit->onClick.c_str(), tier);
        }
    }
    return true;
}

void hoverLuaWindow(WindowInstance& win, const Vec2& m) {
    (void)win; (void)m;
}

}  // namespace ui