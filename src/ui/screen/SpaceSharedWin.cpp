// Screen 骨架 · 共享窗 Space（配置表驱动；WindowConfig 标了 WIN_SHARED 的悬浮窗可用）
//
// 机制（不是演示）：
//   · 悬浮窗注册表（WINDOW_CONFIGS / RegisterWindowConfig）里给窗配置 flags 加 WIN_SHARED
//     → 屏幕系统 registerSharedWindowSpaces() 自动登记一个 Space：id = sharedWindowSpaceId(cfg.id)
//       （="win." + 配置 id，例：debug_settings → "win.debug_settings"）。
//   · 任何 Area 的 spaceType 填这个 id（或右键菜单新建分割 / 编辑拆分继承目标区 spaceType），
//     该区就显示这个悬浮窗 handler 的内容——不重写悬浮窗：内嵌一份不进 LayerStack 的 WindowInstance，
//     每次调用前把几何对齐当前 Area.content（屏幕绝对坐标），再直接转调 handler 的同一套回调
//     （render / click / hover / drag / release / wheel）。
//   · 同源不同实例：每个宿主 Area 各建自己的内嵌实例（窗口号 screenAllocEmbedWinId()，避开 LayerStack 实例 id），
//     各自页签/折叠/滚动/沙盘缩放平移全覆盖不串（SpaceType.shared=false；共享同一 SpaceInstance 会让
//     g_regions / g_sandboxes 按 win.id 存的状态被最后一个渲染的区覆盖）。
//   · 滚轮顺序同 WindowManager::onWheel：handler.wheel → g_regions.handleWheel → g_sandboxes.handleWheel。
//   · 未做（内嵌窗不跑）：LayerStack 的窗框/标题栏/拖动改尺寸、handler.update（每帧 dt）、键盘焦点链——
//     共享窗 Space 面向「无标题栏/内容自绘」的诊断/面板窗；需要这几样的窗先别标 WIN_SHARED。
#include "BuiltinSpaces.h"
#include "Screen.h"
#include "../win/WindowConfig.h"
#include "../win/WindowInstance.h"
#include "../win/HandlerRegistry.h"
#include "../win/RegionSystem.h"
#include "../win/SandboxSystem.h"
#include "../win/UiEngineContext.h"
#include "../../render/RenderDevice.h"
#include "../../core/Log.h"
#include <cstring>
#include <string>

namespace ui {
namespace screen {
namespace {

constexpr const char* kSharedWinPrefix = "win.";

struct SharedWinSpaceState {
    WindowInstance win;   // 内嵌的悬浮窗实例（不进 LayerStack；几何每次调用对齐 Area）
};

// 几何对齐：内嵌窗口矩形 = 当前 Area.content（屏幕绝对坐标）——之后整套 handler 按它排布 / 命中
void syncGeom(SharedWinSpaceState& st, const Area& a) {
    st.win.x = a.content.pos.x;
    st.win.y = a.content.pos.y;
    st.win.w = a.content.size.x;
    st.win.h = a.content.size.y;
    st.win.visible = true;
    st.win.disposed = false;
    st.win.collapsed = false;
    st.win.alpha = 1.0f;
    st.win.targetAlpha = 1.0f;
    st.win.animScale = 1.0f;
    st.win.animTarget = 1.0f;
}

// 由 Space id（"win.<配置id>"）反查窗配置索引；不合前缀返回 -1
int cfgIndexFromSpaceId(const std::string& spaceId) {
    const size_t n = std::strlen(kSharedWinPrefix);
    if (std::strncmp(spaceId.c_str(), kSharedWinPrefix, n) != 0) return -1;
    return FindWindowConfigIndex(spaceId.c_str() + n);
}

// 内嵌窗当前 handler（按 cfg->handlerName 查 HandlerRegistry；与真窗同一份实现）
const WinHandler* handlerOf(const WindowInstance& win) {
    const WindowConfig* cfg = win.config();
    if (!cfg || !cfg->handlerName || !cfg->handlerName[0]) return nullptr;
    return g_handlers.find(cfg->handlerName);
}

void* sharedWinInit(Area& a) {
    auto* st = new SharedWinSpaceState();                       // Space 私有状态（§6 允许：screen 系统实现内部）
    st->win.id = screenAllocEmbedWinId();                        // 内部窗口号（避开 LayerStack 实例 id）
    st->win.configIndex = cfgIndexFromSpaceId(a.spaceType);     // 该 Space 对应的悬浮窗配置
    UI_LOG_INFO("[screen] shared window space init: '%s' embed win=%d config=%d",
                a.spaceType.c_str(), st->win.id, st->win.configIndex);
    return st;
}

void sharedWinShutdown(Area& a, void* s) {
    (void)a;
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st) return;
    // 清掉按内部窗口号挂的系统状态（区域滚动 / 沙盘视图）；无应用上下文时（headless 单测）跳过
    if (currentApp()) {
        g_regions.removeWindow(st->win.id);
        g_sandboxes.removeWindow(st->win.id);
    }
    delete st;
}

void sharedWinRender(Area& a, void* s, RenderDevice* dev) {
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st || !dev) return;
    syncGeom(*st, a);
    const WinHandler* h = handlerOf(st->win);
    if (h && h->render) h->render(dev, st->win, 1.0f);
}

bool sharedWinClick(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st) return false;
    syncGeom(*st, a);
    const WinHandler* h = handlerOf(st->win);
    return (h && h->click) ? h->click(st->win, ev.pos) : false;
}

void sharedWinHover(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st) return;
    syncGeom(*st, a);
    const WinHandler* h = handlerOf(st->win);
    if (h && h->hover) h->hover(st->win, ev.pos);
}

void sharedWinDrag(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st) return;
    syncGeom(*st, a);
    const WinHandler* h = handlerOf(st->win);
    if (h && h->drag) h->drag(st->win, ev.pos);
}

void sharedWinRelease(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st) return;
    syncGeom(*st, a);
    const WinHandler* h = handlerOf(st->win);
    if (h && h->release) h->release(st->win, ev.pos);
}

bool sharedWinWheel(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<SharedWinSpaceState*>(s);
    if (!st) return false;
    syncGeom(*st, a);
    // 同 WindowManager::onWheel 顺序：handler 滚轮 → 区域滚动容器 → 沙盘（内嵌窗不在 LayerStack，
    // 不会有 WindowManager 兜底，所以这一份系统派发必须在 Space 里补全）
    const WinHandler* h = handlerOf(st->win);
    if (h && h->wheel && h->wheel(st->win, ev.pos, ev.scroll)) return true;
    if (g_regions.handleWheel(st->win, ev.pos, ev.scroll, false)) return true;
    return g_sandboxes.handleWheel(st->win, ev.pos, ev.scroll, false, false);
}

void sharedWinCollect(Area& a, void* s, std::string& out) {
    (void)a;
    auto* st = static_cast<SharedWinSpaceState*>(s);
    const WindowConfig* cfg = (st ? st->win.config() : nullptr);
    if (cfg && cfg->title && cfg->title[0]) out += cfg->title;
    else out += u8"共享窗";
    out += " ";
}

} // namespace

std::string sharedWindowSpaceId(const char* cfgId) {
    return std::string(kSharedWinPrefix) + (cfgId ? cfgId : "");
}

void registerSharedWindowSpaces() {
    auto add = [](const WindowConfig& cfg) {
        if (!cfg.id || !cfg.id[0] || !cfg.handlerName || !cfg.handlerName[0]) return;
        if (!hasFlag(cfg.flags, WIN_SHARED)) return;
        const std::string id = sharedWindowSpaceId(cfg.id);
        if (findSpace(id.c_str())) return;   // 幂等：已登记过跳过
        SpaceType t{};
        t.id = internSpaceId(id);            // 长存：SpaceType.id 存指针
        t.name = (cfg.title && cfg.title[0]) ? cfg.title : cfg.id;
        t.init = sharedWinInit;
        t.shutdown = sharedWinShutdown;
        t.render = sharedWinRender;
        t.click = sharedWinClick;
        t.hover = sharedWinHover;
        t.wheel = sharedWinWheel;
        t.drag = sharedWinDrag;
        t.release = sharedWinRelease;
        t.collectText = sharedWinCollect;
        t.shared = false;                    // 同源不同实例：不共享 SpaceInstance（几何/沙盘状态按 win.id 存）
        registerSpace(t);
        UI_LOG_INFO("[screen] shared window space registered: '%s' (window config '%s', handler '%s')",
                    id.c_str(), cfg.id, cfg.handlerName);
    };
    for (int i = 0; i < WINDOW_CONFIG_COUNT; ++i) add(WINDOW_CONFIGS[i]);
    for (const WindowConfig& d : g_dynamicConfigs) add(d);
}

} // namespace screen
} // namespace ui