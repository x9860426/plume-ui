// Plume-UI · 统一焦点管理器实现（P3.1；《UI骨架规范》§7.4 全条）
//
// 收集顺序（Tab 正向）：① 主 Screen 各可见 Area 内 Space 的可聚焦控件（按 Area 顺序、Space 内声明顺序）
//                      → ② 各悬浮窗（allWindows 顺序）：Screen 型宿主走 provider 收集其 Area 控件；
//                        旧悬浮窗（无 provider）整窗一个焦点节点（label = 窗口标题）
// 焦点身份：FocusRef{host, area, key}；项消失（Area 合并 / 窗口关闭 / 内容切换）→ 自动清焦点
// 不写裸 new/delete；没有额外 static（服务单例 svc() 已进白名单）。
#include "FocusManager.h"
#include "../screen/Screen.h"
#include "../win/LayerStack.h"
#include "../win/WindowInstance.h"
#include "../Theme.h"
#include "../Element.h"
#include "../../core/Log.h"
#include "../../render/RenderDevice.h"
#include <algorithm>
#include <cstdio>

namespace ui {
namespace focus {
namespace {

// 焦点环视觉（dp）
constexpr Dp kRingDp{ 2.0f };
constexpr Dp kRingGapDp{ 3.0f };
constexpr Dp kRingRadiusDp{ 6.0f };

struct HostProvider {
    int hostId = 0;
    CollectFn collect = nullptr;
    ActivateFn activate = nullptr;
};

struct FocusService {
    std::vector<HostProvider> providers;   // 宿主 provider 表（Screen 型悬浮窗）
    std::vector<FocusItem> items;          // 最近一次 refresh 快照
    FocusRef cur;
    bool hasCur = false;
};

// 显式 service 单例：统一焦点管理器（宿主 provider 表 / 焦点 / 快照；进程唯一；见《UI骨架规范》§2）
FocusService& svc() {
    static FocusService s;
    return s;
}

void* stateOf(screen::Area& a) { return a.inst ? a.inst->state : a.state; }

bool sameRef(const FocusItem& it, const FocusRef& r) {
    return it.host == r.host && it.area == r.area && it.key == r.key;
}

CollectFn findCollect(const FocusService& s, int hostId) {
    for (const HostProvider& p : s.providers) {
        if (p.hostId == hostId) return p.collect;
    }
    return nullptr;
}

ActivateFn findActivate(const FocusService& s, int hostId) {
    for (const HostProvider& p : s.providers) {
        if (p.hostId == hostId) return p.activate;
    }
    return nullptr;
}

void rebuild(FocusService& s) {
    s.items.clear();
    if (screen::Screen* p = screen::primaryScreen()) collectScreenItems(*p, 0, s.items);
    const std::vector<WindowInstance*> wins = g_layerStack.allWindows();
    for (WindowInstance* w : wins) {
        if (!w || w->disposed || !w->visible) continue;
        CollectFn cf = findCollect(s, w->id);
        if (cf) {
            cf(w->id, s.items);            // Screen 型宿主（如 screen_float）：按 Area 控件收集
            continue;
        }
        FocusItem it;                      // 旧悬浮窗：整窗一个焦点节点
        it.host = w->id;
        it.area = -1;
        it.key = "window";
        it.isWindow = true;
        const char* tt = w->titleText();
        it.label = (tt && tt[0]) ? tt : "window";
        it.rect = Rect(w->x, w->y, w->w, w->h);
        s.items.push_back(it);
    }
    if (s.hasCur) {                        // 焦点项消失（Area 合并 / 窗口关闭 / 内容切换）→ 清焦点
        bool found = false;
        for (const FocusItem& it : s.items) {
            if (sameRef(it, s.cur)) { found = true; break; }
        }
        if (!found) {
            s.hasCur = false;
            s.cur = FocusRef();
            UI_LOG_INFO("[focus] cleared (focused item gone)");
        }
    }
}

} // namespace

void registerHostFocus(int hostId, CollectFn collectFn, ActivateFn activateFn) {
    FocusService& s = svc();
    for (HostProvider& p : s.providers) {
        if (p.hostId == hostId) { p.collect = collectFn; p.activate = activateFn; return; }
    }
    HostProvider p;
    p.hostId = hostId;
    p.collect = collectFn;
    p.activate = activateFn;
    s.providers.push_back(p);
}

void unregisterHostFocus(int hostId) { forgetHost(hostId); }

void forgetHost(int hostId) {
    FocusService& s = svc();
    for (int i = (int)s.providers.size() - 1; i >= 0; --i) {
        if (s.providers[(size_t)i].hostId == hostId) s.providers.erase(s.providers.begin() + i);
    }
    for (int i = (int)s.items.size() - 1; i >= 0; --i) {
        if (s.items[(size_t)i].host == hostId) s.items.erase(s.items.begin() + i);
    }
    if (s.hasCur && s.cur.host == hostId) {
        s.hasCur = false;
        s.cur = FocusRef();
        UI_LOG_INFO("[focus] forgot host %d (focused item released)", hostId);
    }
}

void collectScreenItems(screen::Screen& scr, int hostId, std::vector<FocusItem>& out) {
    for (screen::Area& a : scr.areas) {
        if (!a.visible) continue;
        if (!a.space || !a.space->collectFocus) continue;
        std::vector<screen::FocusEntry> ents;
        a.space->collectFocus(a, stateOf(a), ents);
        for (const screen::FocusEntry& e : ents) {
            if (!e.enabled) continue;
            FocusItem it;
            it.host = hostId;
            it.area = a.id;
            it.key = e.id;
            it.label = e.label;
            it.rect = e.rect;              // 约定：FocusEntry.rect = 屏幕绝对（窗口客户区逻辑像素）
            out.push_back(it);
        }
    }
}

bool activateScreenItem(screen::Screen& scr, int areaId, const char* key) {
    if (!key) return false;
    for (screen::Area& a : scr.areas) {
        if (a.id != areaId) continue;
        if (a.space && a.space->focusActivate) return a.space->focusActivate(a, stateOf(a), key);
        return false;
    }
    return false;
}

bool step(int delta) {
    FocusService& s = svc();
    rebuild(s);
    if (s.items.empty()) return false;
    const int n = (int)s.items.size();
    int idx = -1;
    if (s.hasCur) {
        for (int i = 0; i < n; ++i) {
            if (sameRef(s.items[(size_t)i], s.cur)) { idx = i; break; }
        }
    }
    const int ni = (idx < 0) ? ((delta >= 0) ? 0 : n - 1) : ((idx + delta) % n + n) % n;
    const FocusItem& it = s.items[(size_t)ni];
    s.cur.host = it.host;
    s.cur.area = it.area;
    s.cur.key = it.key;
    s.hasCur = true;
    UI_LOG_INFO("[focus] step -> host=%d area=%d key=%s label=%s", it.host, it.area, it.key.c_str(), it.label.c_str());
    return true;
}

bool activate() {
    FocusService& s = svc();
    rebuild(s);
    if (!s.hasCur) return false;
    for (const FocusItem& it : s.items) {
        if (!sameRef(it, s.cur)) continue;
        bool ok = false;
        if (it.isWindow) {
            g_layerStack.bringToFront(it.host);   // 旧悬浮窗：置顶
            ok = true;
        } else if (it.host == 0) {
            if (screen::Screen* p = screen::primaryScreen()) ok = activateScreenItem(*p, it.area, it.key.c_str());
        } else {
            ActivateFn af = findActivate(s, it.host);
            if (af) ok = af(it.host, it.key.c_str(), it.area);
        }
        UI_LOG_INFO("[focus] activate -> host=%d area=%d key=%s %s", it.host, it.area, it.key.c_str(), ok ? "ok" : "unhandled");
        return ok;
    }
    s.hasCur = false;
    s.cur = FocusRef();
    return false;
}

void clear() {
    FocusService& s = svc();
    if (s.hasCur) UI_LOG_INFO("[focus] clear");
    s.hasCur = false;
    s.cur = FocusRef();
    s.items.clear();
}

void refresh() {
    FocusService& s = svc();
    rebuild(s);
}

std::string describe() {
    FocusService& s = svc();
    if (!s.hasCur) return "(none)";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%d:%d:", s.cur.host, s.cur.area);
    return std::string(buf) + s.cur.key;
}

const FocusRef& current() { return svc().cur; }

void logState(const char* tag) {
    FocusService& s = svc();
    rebuild(s);
    UI_LOG_INFO("[focus] %s: items=%d current=%s", tag ? tag : "state", (int)s.items.size(), describe().c_str());
    for (const FocusItem& it : s.items) {
        UI_LOG_INFO("[focus]   item host=%d area=%d key=%s label=%s rect=(%.0f,%.0f,%.0f,%.0f)%s",
                    it.host, it.area, it.key.c_str(), it.label.c_str(),
                    it.rect.pos.x, it.rect.pos.y, it.rect.size.x, it.rect.size.y,
                    it.isWindow ? " [window]" : "");
    }
}

bool stepActive(int delta) { return step(delta); }
bool activateActive() { return activate(); }

void focusAtPointer(int hostId, screen::Area& a, const Vec2& pos) {
    if (!a.space || !a.space->collectFocus) return;
    std::vector<screen::FocusEntry> ents;
    a.space->collectFocus(a, stateOf(a), ents);
    for (const screen::FocusEntry& e : ents) {
        if (!e.enabled || !e.rect.contains(pos)) continue;
        FocusService& s = svc();
        if (s.hasCur && s.cur.host == hostId && s.cur.area == a.id && s.cur.key == e.id) return;
        s.cur.host = hostId;
        s.cur.area = a.id;
        s.cur.key = e.id;
        s.hasCur = true;
        UI_LOG_INFO("[focus] pointer -> host=%d area=%d key=%s label=%s", hostId, a.id, e.id.c_str(), e.label.c_str());
        return;
    }
}

void render(RenderDevice* dev, float scale) {
    FocusService& s = svc();
    if (!dev) return;
    rebuild(s);
    if (!s.hasCur) return;
    const float sc = (scale > 0.0001f) ? scale : 1.0f;
    for (const FocusItem& it : s.items) {
        if (!sameRef(it, s.cur)) continue;
        const ThemeColors& tc = currentColors();
        const float gap = toPx(kRingGapDp, sc).v;
        const float ring = std::max(1.0f, toPx(kRingDp, sc).v);
        const Rect r(it.rect.pos.x - gap, it.rect.pos.y - gap,
                     it.rect.size.x + gap * 2.0f, it.rect.size.y + gap * 2.0f);
        drawRoundedBorder(dev, r, Color(tc.accent.r, tc.accent.g, tc.accent.b, 0.95f), ring, toPx(kRingRadiusDp, sc).v);
        return;
    }
}

} // namespace focus
} // namespace ui