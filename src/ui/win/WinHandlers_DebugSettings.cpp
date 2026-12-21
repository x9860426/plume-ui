// AI生成
// 调试设置窗（handler_debug_settings，F2）
//
// 为什么要这个文件：F2 原来开的是「调试」小日志面板（4 标签、300×280），
// 用户口径是「F2 应该跟设置差不多」——同款侧边导航大窗、只读诊断行。
// 第四代该窗是 WinHandlers_Graphics.cpp 的 kDebugVariant（工程向 3 页），
// 删游戏内核时整块带走了；这里按同一外观重写，数据改成运行时真实状态，
// 不再保留依赖游戏内核的「世界/危险」操作页。
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "WinHandlers_Graphics_Internal.h"   // gset 设置窗系统：SettingsVariant / Row / render / click / hover / layout
#include "LayerGraphSystem.h"
#include "RegionSystem.h"   // g_regions：双模式页右侧滚轮容器（三段式 begin/end + 滚轮/拖动）
#include "WindowButtons.h"  // wbtn::titleBarHeight：内容避让窗口标题栏（与设置窗同一口径）
#include "../Element.h"
#include "../Theme.h"
#include "UiEngineContext.h"
#include "app/AppWindow.h"
#include "config/FpsQualityApi.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ui {

// 本文件分两块：
//   ① dbset：只保留「UI引擎层级」页的数据收集（LayerGraphPage，交给 LayerGraphSystem 画）；
//   ② gset ：调试设置窗的行表（主程序页表/导航/版式/滚动容器/控件/命中全部走设置窗系统派发，
//            与 F4 设置窗同一份 gset::render/click/hover/drag/release/wheel + layout()）。
namespace dbset {

// ---- 层级页数据（维护视角）：横排序五段 ----
// 口径（2026-11-20 用户定版）：
//   警告隐藏 | 软件隐藏 | 正在使用层级 | 当前使用底（固定第一位）| 底1 底2 …（横排）
//   · 警告隐藏 = GLOBAL 层打开却没显示；软件隐藏 = DEV+PLAYER 层打开却没显示；
//   · 正在使用层级 = 正在显示的窗，栏内四组一一对应渲染层（2026-11-20 第四版）：
//       警告层级(LAYER_GLOBAL) / 软件层级(LAYER_DEV) /
//       底层级悬浮窗(LAYER_PLAYER，绑定底的窗) / 底层级(LAYER_SCENE，底页本身)；
//     栈序号 1 = 该层最底；
//   · 底 = 一底一牌（底ID + 绑定到该底的悬浮窗）；数据每帧重建，换底下一帧即刷新。
//   · 每行只给：层级 / 悬浮窗ID（注册id #实例号）/ 是否隐藏（显示·隐藏·未打开），
//     第三行「介绍」（WindowConfig::intro，一句话：怎么开 / 怎么关），
//     第四行「参数」（可拖·可缩·默认尺寸·关闭方式，全由配置推导，不手写）。
static std::string cfgParamsOf(const WindowConfig& cfg) {
    std::string p = hasFlag(cfg.flags, WIN_DRAGGABLE) ? u8"可拖" : u8"固定";
    p += hasFlag(cfg.flags, WIN_RESIZABLE) ? u8" · 可缩" : u8" · 固定尺寸";
    char sz[48];
    snprintf(sz, sizeof(sz), u8" · %.0f×%.0f", cfg.defaultW, cfg.defaultH);
    p += sz;
    if (cfg.closePolicy == CLOSE_OUTSIDE_CLICK)      p += u8" · 点外关";
    else if (cfg.closePolicy == CLOSE_MODAL)          p += u8" · 模态(按钮关)";
    else                                              p += u8" · ESC 关";
    return p;
}

LayerGraphPage buildLayerPageData() {
    LayerGraphPage page;

    auto layerName = [](int L) -> const char* {
        switch (L) {
        case LAYER_GLOBAL: return "警告";
        case LAYER_DEV:    return "工具";
        case LAYER_PLAYER: return "玩家";
        default:           return "底";
        }
    };

    std::vector<WindowInstance*> wins = g_layerStack.allWindows();    std::vector<LayerGraphRow> all;      // 全部实例（栈顶在前）
    std::vector<std::string> liveReg;    // 已实例化的注册 id（注册表去重依据）

    for (int i = (int)wins.size() - 1; i >= 0; --i) {
        WindowInstance* w = wins[i];
        if (!w || w->disposed || !w->config()) continue;
        const WindowConfig* cfg = w->config();

        LayerGraphRow row;
        row.active = true;
        row.id = w->id;
        row.regId = (cfg->id && cfg->id[0]) ? cfg->id : "-";
        row.nickname = w->titleText();
        row.layer = cfg->layer;
        row.layerName = layerName(cfg->layer);
        // 绑定底：只有声明 WIN_PAGE_BOUND 的窗才记了 openedIn（其余留空 = 常驻工具窗）。
        // 这里**不做回落**——回落会把设置/跳转这类工具窗全算成"挂在沙盒底上"
        row.base = w->openedIn.empty() ? u8"—" : w->openedIn;

        // 折叠/收起也算「在屏上」：开发工具条常驻收起态，别再判成隐藏
        const bool reallyShown = w->visible && !w->ball.active;
        row.shown = reallyShown;
        row.state = reallyShown ? (w->collapsed ? u8"显示(收起)" : u8"显示") : u8"隐藏";
        row.intro = (cfg->intro && cfg->intro[0]) ? cfg->intro : "";
        row.params = cfgParamsOf(*cfg);
        liveReg.push_back(row.regId);
        all.push_back(std::move(row));
    }

    // 注册表未打开条目：注册表里大半窗口是关闭态（按钮/按键才打开），
    // 不列出来整组看着像「这层没人用」。压暗挂进对应隐藏栏，状态「未打开」。
    auto regLive = [&](const std::string& id) {
        for (const auto& s : liveReg) if (s == id) return true;
        return false;
    };
    auto pushClosed = [&](const WindowConfig& cfg) {
        if (!cfg.id || !cfg.id[0] || regLive(cfg.id)) return;
        LayerGraphRow r;
        r.active = false;
        r.id = 0;
        r.regId = cfg.id;
        r.nickname = (cfg.title && cfg.title[0]) ? cfg.title : cfg.id;
        r.layer = cfg.layer;
        r.layerName = layerName(cfg.layer);
        r.base = u8"—";
        r.state = u8"未打开";
        r.shown = false;
        r.intro = (cfg.intro && cfg.intro[0]) ? cfg.intro : "";
        r.params = cfgParamsOf(cfg);
        all.push_back(std::move(r));
    };
    for (int i = 0; i < WINDOW_CONFIG_COUNT; ++i) pushClosed(WINDOW_CONFIGS[i]);
    for (const auto& d : g_dynamicConfigs) pushClosed(d);

    // 栈序：每层按「栈顶在前」的收集顺序，从底往上编号（1 = 最底）；
    // 仅实例参与编号，注册表未打开条目不占栈序。
    for (int L = 0; L < 4; ++L) {
        int total = 0;
        for (const LayerGraphRow& r : all) if (r.layer == L && r.id > 0) ++total;
        int seq = 0;
        for (LayerGraphRow& r : all) if (r.layer == L && r.id > 0) r.order = total - seq++;
    }

    auto byStack = [](const LayerGraphRow& a, const LayerGraphRow& b) {
        if (a.layer != b.layer) return a.layer > b.layer;   // 警告在上、底在下
        return a.order > b.order;
    };

    // 正在使用层级：显示中的（警告/软件/底层级悬浮窗/底层级四组由绘制侧按层分组）
    for (const LayerGraphRow& r : all)
        if (r.shown) page.shown.push_back(r);
    std::sort(page.shown.begin(), page.shown.end(), byStack);

    // 底层级：底页本身不是窗口实例（进不了 allWindows，也就没有 openedIn / 实例号），
    // 这里补一行合成行「底级 · content:<当前底>」——否则「底层级」组永远无行可画。
    // 只补当前底一行：非当前底不显示，底页清单在右侧底牌栏里另有全套。
    {
        const char* curBase = currentContentName();
        if (curBase && curBase[0]) {
            LayerGraphRow r;
            r.active   = true;
            r.id       = 0;                 // 底页无实例号（drawRow 只在 id>0 时画 #id）
            r.order     = 1;                 // 底页就一张，占 1 号（编号=该层从底往上数）
            r.nickname = u8"底级";
            r.regId    = std::string("content:") + curBase;
            r.layer    = LAYER_SCENE;
            r.layerName = layerName(LAYER_SCENE);
            r.base     = curBase;
            r.state    = u8"显示";
            r.shown    = true;
            r.intro    = u8"底页本身（不是窗口）：切底换内容";
            r.params   = u8"固定 · 不缩放 · 不参与悬浮窗命中";
            page.shown.push_back(r);        // 已排序后追加：层 0 本来就在最后
        }
    }

    std::sort(page.shown.begin(), page.shown.end(), byStack);
    // 警告隐藏 / 软件隐藏：没显示的按层拆两栏（底层窗归右栏底牌）
    for (const LayerGraphRow& r : all) {
        if (r.shown || r.layer == LAYER_SCENE) continue;
        (r.layer >= LAYER_GLOBAL ? page.hiddenWarn : page.hiddenSoft).push_back(r);
    }
    std::sort(page.hiddenWarn.begin(), page.hiddenWarn.end(), byStack);
    std::sort(page.hiddenSoft.begin(), page.hiddenSoft.end(), byStack);

    // 底页：一底一牌 —— 底ID + 绑定到该底的全部悬浮窗（显示/隐藏都列）
    const char* cur = currentContentName();
    const std::vector<std::string> names = listAppContents();
    for (const std::string& nm : names) {
        LayerGraphBase b;
        b.name = nm;
        b.baseId = std::string("content:") + nm;
        b.current = (nm == cur);
        for (const LayerGraphRow& r : all)
            if (r.base == nm) b.windows.push_back(r);
        std::sort(b.windows.begin(), b.windows.end(), byStack);
        page.bases.push_back(std::move(b));
    }
    return page;
}

} // namespace dbset

// ============================================================
// 调试设置窗行表（gset 系统派发）：页签/导航/版式/滚动容器/控件/命中全由设置窗系统驱动
//   页 0「UI引擎层级」：无行，内容由 LayerGraph 画在系统 layout().scrollR 里
//   页 1「双模式」  ：第一项「标记模式」下拉（游戏模式 / 3d模式） → g_uiCtx.dualModeMark
// ============================================================
namespace gset {

static const char* const DUAL_OPT_LABELS[2] = { u8"游戏模式", u8"3d模式" };
static float dualModeGet(void*) { return (float)g_uiCtx.dualModeMark; }
static void  dualModeSet(void*, float v) { g_uiCtx.dualModeMark = (v > 0.5f) ? 1 : 0; }

int buildDebugRows(Row* r, State& st, int page) {
    (void)st;
    if (page != 1) return 0;
    int n = 0;
    r[n++] = {RK_GROUP, u8"双模式"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"标记模式";
        d.items = DUAL_OPT_LABELS; d.itemCount = 2;
        d.get = dualModeGet; d.set = dualModeSet; d.self = nullptr;
        r[n++] = d; }
    return n;
}

} // namespace gset

void renderDebugSettings(RenderDevice* dev, WindowInstance& win, float alpha) {
    // 页签/导航/布局/滚动容器/控件：整套走设置窗系统 render（gset::kDebugVariant）
    gset::render(dev, win, alpha, gset::kDebugVariant);
    if (win.tabSel != 0) return;
    // 页 0「UI引擎层级」：内容画在系统版式的滚动容器矩形（gset::layout().scrollR 单源）里
    const gset::Layout L = gset::layout(win, gset::kDebugVariant);
    LayerGraphPage page = dbset::buildLayerPageData();
    LayerGraphRequest req;
    req.viewRect = L.scrollR;
    req.id = "dbg_layergraph";
    req.initZoom = 0.80f;
    req.minZoom = 0.5f;
    req.maxZoom = 2.0f;
    appLayerGraph().render(dev, win, page, req, alpha);
}

bool clickDebugSettings(WindowInstance& win, const Vec2& m) {
    // 导航切页 / 下拉 / 行控件：系统派发
    if (gset::click(win, m, gset::kDebugVariant)) return true;
    // 页 0「UI引擎层级」：内容区点按交 LayerGraph（平移 / 刷·归·滑条）
    if (win.tabSel == 0) {
        const gset::Layout L = gset::layout(win, gset::kDebugVariant);
        if (L.scrollR.contains(m)) return appLayerGraph().handlePress(win, m);
    }
    return false;
}

void hoverDebugSettings(WindowInstance& win, const Vec2& m) {
    gset::hover(win, m, gset::kDebugVariant);
    if (win.tabSel == 0) {
        const gset::Layout L = gset::layout(win, gset::kDebugVariant);
        if (L.scrollR.contains(m)) appLayerGraph().updateHover(win, m);
    }
}

void dragDebugSettings(WindowInstance& win, const Vec2& m) {
    if (win.tabSel == 0) { appLayerGraph().handleDrag(win, m); return; }
    gset::drag(win, m, gset::kDebugVariant);
}

void releaseDebugSettings(WindowInstance& win, const Vec2& m) {
    if (win.tabSel == 0) { appLayerGraph().endDrag(); return; }
    gset::release(win, m, gset::kDebugVariant);
}

bool wheelDebugSettings(WindowInstance& win, const Vec2& m, float delta) {
    if (win.tabSel == 0) {
        const gset::Layout L = gset::layout(win, gset::kDebugVariant);
        if (L.scrollR.contains(m)) return appLayerGraph().handleWheel(win, m, delta);
        return false;
    }
    return gset::wheel(win, m, delta);   // 双模式页：滚轮容器滚动（系统派发）
}

} // namespace ui
