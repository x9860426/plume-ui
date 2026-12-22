// AI生成
// 启动主页面「标签页预览」实现（AppContent "main"）
//
// 结构（单源）：
//   computeLayout()     → 标题 / 切换选项 / 内容视口 一次算齐（update 与 render 共用）
//   renderWindowSections()→ 悬浮窗按类型归档的卡片网格（一行多个；数据 = 窗口配置表，不写死窗名）
//   renderTemplateGrid()→ 快捷绘制模板卡片网格（wctl::drawCtl，与编辑器同一套绘制）
//   renderBasesGrid()   → 其他底页卡片网格（数据 = AppContent 注册表 listAppContents()）
// 顶部三标签：全部悬浮窗 / 快捷模板 / 其他底页（点卡切到该底页）。
// 交互：顶部分段选项点击切换 tab；列表区滚轮/滚动条/触摸单指滑动交 RegionSystem；
//       点卡片打开对应悬浮窗或切换到其他底页；悬浮窗/悬浮球在屏上或本帧输入已被消费时页面整体屏蔽（防穿层点击）。
#include "MainPreview.h"
#include "../app/AppContent.h"
#include "../app/AppWindow.h"
#include "Element.h"
#include "Theme.h"
#include "page/PageControls.h"
#include "win/UiContext.h"
#include "win/UiEngineContext.h"
#include "win/WinControls.h"
#include "win/WindowConfig.h"
#include "win/WindowInstance.h"
#include "win/WindowManager.h"
#include "win/LayerStack.h"
#include "win/RegionSystem.h"
#include "../core/Input.h"
#include "../core/Log.h"
#include "../render/RenderDevice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ui {
namespace {

// ---- 设计值（逻辑像素，×缩放用）----
constexpr int    kVirtualWinId = -90000;   // 页面虚拟窗 id（负值永不与真实悬浮窗冲突）
constexpr int    kTabCount     = 3;
constexpr float  kPadDp        = 10.0f;    // 页面四周留白
constexpr float  kTitleHDp     = 20.0f;    // 标题行高
constexpr float  kSegHDp       = 22.0f;    // 切换选项高
constexpr float  kSegWDp       = 88.0f;    // 单个选项宽
constexpr float  kSegGapDp     = 6.0f;     // 选项间距
constexpr float  kSegGapYDp    = 5.0f;     // 标题 / 选项 / 内容 行间距
constexpr float  kWinMinWDp    = 220.0f;   // 悬浮窗卡片最小宽（一行多个，列数按宽自适应）
constexpr float  kWinHDp       = 46.0f;    // 悬浮窗卡片高
constexpr float  kWinGapDp     = 6.0f;     // 悬浮窗卡片间距
constexpr float  kWinPadDp     = 6.0f;     // 悬浮窗卡片内边距
constexpr float  kGroupHDp     = 20.0f;    // 类型归档标题行高
constexpr float  kGroupPadDp   = 4.0f;     // 标题行 → 卡片网格 间距
constexpr float  kGroupGapDp   = 8.0f;     // 归档组间距
constexpr float  kTapSlopDp    = 6.0f;     // 触摸轻点/滑动分界（累计位移超过 = 滑动不点开）
constexpr float  kTplMinWDp    = 150.0f;   // 模板卡最小宽
constexpr float  kTplHDp       = 104.0f;   // 模板卡高
constexpr float  kTplGapDp     = 8.0f;     // 模板卡间距
constexpr float  kTplPadDp     = 6.0f;     // 模板卡内边距
constexpr float  kTplNameHDp   = 16.0f;    // 模板卡底部名字行高
constexpr float  kCardRadDp    = 7.0f;     // 卡片圆角
constexpr float  kTitlePx      = 12.0f;    // 标题字号（逻辑像素）
constexpr float  kWinTitlePx   = 10.5f;    // 悬浮窗卡片标题字号
constexpr float  kWinSubPx     = 8.5f;     // 悬浮窗卡片副文字字号
constexpr float  kWinGroupPx   = 10.5f;    // 归档组标题字号

constexpr int kTabWinsAll = 0;
constexpr int kTabTemplates = 1;
constexpr int kTabBases = 2;

const char* const kTabLabels[kTabCount] = {
    u8"全部悬浮窗", u8"快捷模板", u8"其他底页"
};
const char* const kRegionIds[kTabCount] = {
    "mainprev_wins_all", "mainprev_tpl", "mainprev_bases"
};
const char* const kTabTitles[kTabCount] = {
    u8"悬浮窗列表 · 全部", u8"快捷绘制模板预览", u8"其他底页 · 点按进入"
};

// 悬浮窗类型（从配置表 flags / closePolicy / layer 派生，不写死窗名）
enum WinCat {
    WC_TOOL = 0, WC_WARN, WC_PLAYER, WC_MODAL, WC_MENU, WC_DOCK, WC_TRANSP, WC_FULL, WC_COUNT
};
const char* const kWinCatLabels[WC_COUNT] = {
    u8"工具", u8"警告", u8"玩家", u8"模态", u8"菜单", u8"停靠", u8"透明", u8"全屏"
};
// 归档顺序（空类不出现；组内卡片按配置表顺序）
const int kWinCatOrder[] = {
    WC_TOOL, WC_MODAL, WC_MENU, WC_DOCK, WC_TRANSP, WC_FULL, WC_WARN, WC_PLAYER
};

// 选项切换器模板卡片的占位选项（与编辑器「交互模板」面板同一份文案）。
// 放文件级常量表：不放局部数组（实测局部指针数组在 -O2 下被漏初始化）。
const char* const kOptionDemo[3] = { u8"选项一", u8"选项二", u8"选项三" };

struct State {
    WindowInstance vwin;
    int tab = kTabWinsAll;
    int hoverSeg = -1;
    int hoverCell = -1;
    // 触摸单指滑动滚动（与悬浮窗 WindowManager 触摸滚动同口径：g_regions.scrollBy）
    bool  touchArmed = false;      // 本次按下是触摸且落在列表区：等移动判定滑动 / 轻点
    bool  touchMoved = false;      // 已超过轻点容差 → 本次是滑动，不触发点卡打开
    Vec2  touchPressPos{};         // 按下点（轻点容差基准）
    Vec2  touchLast{};             // 上一帧指针（算位移增量）
    int   touchCell = -1;          // 按下时命中的卡片下标（未滑动松手时打开它）
    int winW = 1280, winH = 720;
};

struct Layout {
    float s = 1.0f;
    Rect area;                    // 内容区（标题栏 + 安全区 + 留白内）
    Rect title;                   // 标题行
    Rect segs[kTabCount];         // 切换选项
    Rect view;                    // 列表/网格视口（滚动区域）
};

// 悬浮窗卡片网格几何（render / update 命中共用同一份）
struct WinGrid {
    int cols = 1;
    float cellW = 1.0f, cellH = 1.0f, gap = 0.0f;
};
WinGrid winGridOf(float contentW, float s) {
    WinGrid g;
    g.gap = kWinGapDp * s;
    g.cellH = kWinHDp * s;
    const float minW = kWinMinWDp * s;
    g.cols = std::max(1, (int)std::floor((contentW + g.gap) / (minW + g.gap)));
    g.cellW = std::max(1.0f, (contentW - g.gap * (float)(g.cols - 1)) / (float)g.cols);
    return g;
}

float contentWOf(const RegionHandle& rh, float fallback) {
    return rh.contentW > 1.0f ? rh.contentW : fallback;
}

int winCatOf(const WindowConfig& cfg) {
    if (hasFlag(cfg.flags, WIN_CONTEXT_MENU)) return WC_MENU;
    if (hasFlag(cfg.flags, WIN_FULLSCREEN)) return WC_FULL;
    if (cfg.closePolicy == CLOSE_MODAL || hasFlag(cfg.flags, WIN_MODAL)) return WC_MODAL;
    if (hasFlag(cfg.flags, WIN_DOCK_HORIZONTAL) || hasFlag(cfg.flags, WIN_DOCK_VERTICAL)) return WC_DOCK;
    if (hasFlag(cfg.flags, WIN_TRANSPARENT)) return WC_TRANSP;
    if (cfg.layer == LAYER_GLOBAL) return WC_WARN;
    if (cfg.layer == LAYER_PLAYER) return WC_PLAYER;
    return WC_TOOL;
}

Color winCatColor(int cat, const ThemeColors& c) {
    switch (cat) {
    case WC_WARN:   return c.danger;
    case WC_PLAYER: return c.success;
    case WC_MODAL:  return c.accent;
    case WC_MENU:   return c.btnBg1;
    case WC_DOCK:   return c.toggleOnBg;
    case WC_TRANSP: return c.sliderGroove;
    case WC_FULL:   return c.accent;
    default:        return c.toggleOnBg;
    }
}

// 卡片副行：id · 尺寸 · 关闭方式（简洁，保证一格放得下）
std::string cellSubLineOf(const WindowConfig& cfg) {
    const char* close = (cfg.closePolicy == CLOSE_OUTSIDE_CLICK) ? u8"点外关"
                      : (cfg.closePolicy == CLOSE_MODAL ? u8"模态关" : u8"ESC关");
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s · %.0f×%.0f · %s",
                  cfg.id ? cfg.id : "-", cfg.defaultW, cfg.defaultH, close);
    return std::string(buf);
}

// 悬浮窗列表数据（单源）：静态配置表 + 运行时动态注册表。
std::vector<const WindowConfig*> collectWindowConfigs() {
    std::vector<const WindowConfig*> out;
    for (int i = 0; i < WINDOW_CONFIG_COUNT; ++i)
        out.push_back(&WINDOW_CONFIGS[i]);
    for (const WindowConfig& cfg : g_dynamicConfigs)
        out.push_back(&cfg);
    return out;
}

// 其他底页列表（单源）：注册表里的全部 AppContent，排除当前页 "main"。
// 名字来自 listAppContents()（已按名字升序），不写死底页清单。
std::vector<std::string> collectBases() {
    std::vector<std::string> out;
    for (const std::string& name : listAppContents()) {
        if (name == "main") continue;
        out.push_back(name);
    }
    return out;
}

State* stateOf(AppWindow* app) {
    return app ? static_cast<State*>(app->contentData()) : nullptr;
}

// 布局单源：update（命中/转发）与 render（绘制）共用，禁止第二套坐标。
Layout computeLayout(AppWindow* app) {
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    const UiContext& ctx = app->ctx;
    Layout L;
    L.s = ctx.pageScale(lh);
    const float pad = kPadDp * L.s;
    const float x = ctx.safeL + pad;
    const float y = ctx.appTitleBarH + ctx.safeT + pad;
    const float w = std::max(1.0f, (float)lw - x - ctx.safeR - pad);
    const float h = std::max(1.0f, (float)lh - y - ctx.safeB - pad);
    L.area = Rect(x, y, w, h);
    L.title = Rect(x, y, w, kTitleHDp * L.s);
    const float segY = y + (kTitleHDp + kSegGapYDp) * L.s;
    const float segW = kSegWDp * L.s;
    const float segGap = kSegGapDp * L.s;
    for (int i = 0; i < kTabCount; ++i)
        L.segs[i] = Rect(x + (float)i * (segW + segGap), segY, segW, kSegHDp * L.s);
    const float viewY = segY + (kSegHDp + kSegGapYDp) * L.s;
    L.view = Rect(x, viewY, w, std::max(1.0f, y + h - viewY));
    return L;
}

void syncViewWin(State& st, const Layout& L) {
    st.vwin.id = kVirtualWinId;
    st.vwin.tabSel = 0;
    st.vwin.visible = true;
    st.vwin.x = L.view.pos.x;
    st.vwin.y = L.view.pos.y;
    st.vwin.w = L.view.size.x;
    st.vwin.h = L.view.size.y;
}

// ---- 悬浮窗归档：按类型分组（只列非空组；组内按配置表顺序）----
struct WinSection {
    int cat = WC_TOOL;
    std::vector<const WindowConfig*> items;
};
std::vector<WinSection> collectWinSections() {
    const std::vector<const WindowConfig*> all = collectWindowConfigs();
    std::vector<WinSection> out;
    for (int c : kWinCatOrder) {
        WinSection sec;
        sec.cat = c;
        for (const WindowConfig* cfg : all)
            if (winCatOf(*cfg) == c) sec.items.push_back(cfg);
        if (!sec.items.empty()) out.push_back(std::move(sec));
    }
    return out;
}
// 归档扁平序（与 hoverCell / cellIndexAt 的卡片下标同一顺序）
std::vector<const WindowConfig*> flatWinConfigs() {
    std::vector<const WindowConfig*> out;
    for (const WinSection& sec : collectWinSections())
        out.insert(out.end(), sec.items.begin(), sec.items.end());
    return out;
}

// 归档卡片命中（update 用）：沿与 renderWindowSections 同一套分组几何反算卡片下标；
// 落在组标题/间隙/网格外返回 -1。
int cellIndexAt(const Layout& L, const State& st, const Vec2& m) {
    if (st.tab == kTabTemplates) return -1;
    const char* rid = kRegionIds[st.tab];
    const float scrollY = g_regions.getScroll(st.vwin.id, rid);
    float cw = g_regions.getContentW(st.vwin.id, rid);
    if (cw <= 1.0f) cw = L.view.size.x;
    const float s = L.s;
    const WinGrid G = winGridOf(cw, s);
    const float x0 = m.x - L.view.pos.x;
    const float y0 = m.y - (L.view.pos.y - scrollY);
    if (x0 < 0.0f || y0 < 0.0f) return -1;
    if (st.tab == kTabBases) {
        // 底页平铺网格（与 renderBasesGrid 同一套几何）
        const int row = (int)std::floor(y0 / (G.cellH + G.gap));
        if (y0 - (float)row * (G.cellH + G.gap) > G.cellH) return -1;
        const int col = (int)std::floor(x0 / (G.cellW + G.gap));
        if (col < 0 || col >= G.cols) return -1;
        if (x0 - (float)col * (G.cellW + G.gap) > G.cellW) return -1;
        const int idx = row * G.cols + col;
        if (idx < 0 || idx >= (int)collectBases().size()) return -1;
        return idx;
    }
    const float headH = kGroupHDp * s;
    const float headGap = kGroupPadDp * s;
    const float secGap = kGroupGapDp * s;
    const std::vector<WinSection> secs = collectWinSections();
    float y = 0.0f;
    int base = 0;
    for (const WinSection& sec : secs) {
        y += headH;
        const float gridY = y + headGap;
        const int n = (int)sec.items.size();
        const int rows = (n + G.cols - 1) / G.cols;
        const float gridH = (float)rows * G.cellH + (float)(rows - 1) * G.gap;
        if (y0 >= gridY && y0 < gridY + gridH) {
            const float gy = y0 - gridY;
            const int row = (int)std::floor(gy / (G.cellH + G.gap));
            if (gy - (float)row * (G.cellH + G.gap) > G.cellH) return -1;
            const int col = (int)std::floor(x0 / (G.cellW + G.gap));
            if (col < 0 || col >= G.cols) return -1;
            if (x0 - (float)col * (G.cellW + G.gap) > G.cellW) return -1;
            const int idx = row * G.cols + col;
            if (idx < 0 || idx >= n) return -1;
            return base + idx;
        }
        y = gridY + gridH + secGap;
        base += n;
    }
    return -1;
}

// ---- 悬浮窗列表：按类型归档的卡片网格（一行多个；点卡 = 打开对应悬浮窗）----
float renderWindowSections(RenderDevice* dev, const Layout& L, const RegionHandle& rh,
                           int hoverCell) {
    const float s = L.s;
    const float contentW = contentWOf(rh, L.view.size.x);
    const float dy = -rh.scrollY;
    const ThemeColors& c = currentColors();
    const std::vector<WinSection> secs = collectWinSections();
    const WinGrid G = winGridOf(contentW, s);
    const float inner = kWinPadDp * s;
    const float rad = kCardRadDp * s * g_uiCtx.radiusScale();
    const float line1H = 18.0f * s;
    const float line2H = 12.0f * s;
    const float headH = kGroupHDp * s;
    const float headGap = kGroupPadDp * s;
    const float secGap = kGroupGapDp * s;

    if (secs.empty()) {
        const Rect emptyR(L.view.pos.x, L.view.pos.y + dy, contentW, 32.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"暂无悬浮窗", emptyR,
                             c.text, kWinSubPx, 0);
        return 32.0f * s + kPadDp * s;
    }

    float y = L.view.pos.y + dy;
    int base = 0;
    for (const WinSection& sec : secs) {
        // 归档标题：类型色条 + 「类型 · 数量」
        drawRoundedRect(dev, Rect(L.view.pos.x, y + 3.0f * s, 3.0f * s, headH - 6.0f * s),
                        winCatColor(sec.cat, c), 1.5f * s);
        char head[64];
        std::snprintf(head, sizeof(head), u8"%s · %d", kWinCatLabels[sec.cat], (int)sec.items.size());
        wctl::drawTextScaled(dev, g_uiCtx.font, head,
                             Rect(L.view.pos.x + 8.0f * s, y, contentW - 8.0f * s, headH),
                             c.title, kWinGroupPx, 0);
        y += headH + headGap;

        // 归档卡片：标题 + id·尺寸·关闭方式（类型已由归档标题表达，卡片不再贴标签）
        for (size_t j = 0; j < sec.items.size(); ++j) {
            const WindowConfig& cfg = *sec.items[j];
            const int row = (int)j / G.cols;
            const int col = (int)j % G.cols;
            const Rect cell(L.view.pos.x + (float)col * (G.cellW + G.gap),
                            y + (float)row * (G.cellH + G.gap),
                            G.cellW, G.cellH);
            const int flat = base + (int)j;
            drawRoundedRect(dev, cell, flat == hoverCell ? surfaceCardHover(c) : surfaceCard(c), rad);
            drawRoundedBorder(dev, cell, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 0.55f),
                              g_uiCtx.borderWidth(), rad);

            const float lx = cell.pos.x + inner;
            const float lw = std::max(1.0f, cell.size.x - inner * 2.0f);
            // 文字一律走系统自适一口径（drawTextLeftFit：宽+高双向收缩）——绝不越出卡片边界
            wctl::drawTextLeftFit(dev, g_uiCtx.font, cfg.title ? cfg.title : "",
                                  Rect(lx, cell.pos.y + inner, lw, line1H), c.title);
            const std::string sub = cellSubLineOf(cfg);
            wctl::drawTextLeftFit(dev, g_uiCtx.font, sub.c_str(),
                                  Rect(lx, cell.pos.y + inner + line1H, lw, line2H),
                                  Color(c.text.r, c.text.g, c.text.b, 0.72f));
        }
        const int rows = ((int)sec.items.size() + G.cols - 1) / G.cols;
        y += (float)rows * G.cellH + (float)(rows - 1) * G.gap + secGap;
        base += (int)sec.items.size();
    }
    return y - (L.view.pos.y + dy) - secGap + kPadDp * s;
}

// ---- 其他底页：平铺卡片网格（点卡 = requestContentSwitch 切到该 AppContent）----
float renderBasesGrid(RenderDevice* dev, const Layout& L, const RegionHandle& rh, int hoverCell) {
    const float s = L.s;
    const float contentW = contentWOf(rh, L.view.size.x);
    const float dy = -rh.scrollY;
    const ThemeColors& c = currentColors();
    const std::vector<std::string> bases = collectBases();
    const WinGrid G = winGridOf(contentW, s);
    const float inner = kWinPadDp * s;
    const float rad = kCardRadDp * s * g_uiCtx.radiusScale();
    const float line1H = 18.0f * s;
    const float line2H = 12.0f * s;

    if (bases.empty()) {
        const Rect emptyR(L.view.pos.x, L.view.pos.y + dy, contentW, 32.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"暂无其他底页", emptyR, c.text, kWinSubPx, 0);
        return 32.0f * s + kPadDp * s;
    }

    for (int i = 0; i < (int)bases.size(); ++i) {
        const int row = i / G.cols;
        const int col = i % G.cols;
        const Rect cell(L.view.pos.x + (float)col * (G.cellW + G.gap),
                        L.view.pos.y + dy + (float)row * (G.cellH + G.gap),
                        G.cellW, G.cellH);
        drawRoundedRect(dev, cell, i == hoverCell ? surfaceCardHover(c) : surfaceCard(c), rad);
        drawRoundedBorder(dev, cell, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 0.55f),
                          g_uiCtx.borderWidth(), rad);
        const float lx = cell.pos.x + inner;
        const float lw = std::max(1.0f, cell.size.x - inner * 2.0f);
        wctl::drawTextLeftFit(dev, g_uiCtx.font, bases[(size_t)i].c_str(),
                              Rect(lx, cell.pos.y + inner, lw, line1H), c.title);
        wctl::drawTextLeftFit(dev, g_uiCtx.font, u8"应用底页 · 点按进入",
                              Rect(lx, cell.pos.y + inner + line1H, lw, line2H),
                              Color(c.text.r, c.text.g, c.text.b, 0.72f));
    }
    const int rows = ((int)bases.size() + G.cols - 1) / G.cols;
    const float gridH = (float)rows * G.cellH + (float)(rows - 1) * G.gap;
    return gridH + kPadDp * s;
}

// ---- 快捷模板：卡片网格（wctl::drawCtl 系统绘制）----
float renderTemplateGrid(RenderDevice* dev, const Layout& L, const RegionHandle& rh) {
    const float s = L.s;
    const float contentW = contentWOf(rh, L.view.size.x);
    const float dy = -rh.scrollY;
    const ThemeColors& c = currentColors();
    const int count = wctl::ctlCount();

    const float gap = kTplGapDp * s;
    const float cardH = kTplHDp * s;
    const float minW = kTplMinWDp * s;
    const int cols = std::max(1, (int)std::floor((contentW + gap) / (minW + gap)));
    const float cardW = std::max(1.0f, (contentW - gap * (float)(cols - 1)) / (float)cols);
    const float inner = kTplPadDp * s;
    const float nameH = kTplNameHDp * s;
    const float cardRad = kCardRadDp * s * g_uiCtx.radiusScale();

    for (int i = 0; i < count; i++) {
        const int kind = wctl::ctlOrder(i);
        const wctl::CtlDef& d = wctl::ctlDef(kind);
        const int row = i / cols, col = i % cols;
        const Rect card(L.view.pos.x + (float)col * (cardW + gap),
                        L.view.pos.y + dy + (float)row * (cardH + gap),
                        cardW, cardH);
        drawRoundedRect(dev, card, surfaceCard(c), cardRad);
        drawRoundedBorder(dev, card, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 0.55f),
                          g_uiCtx.borderWidth(), cardRad);

        const float prevW = std::max(1.0f, card.size.x - inner * 2.0f);
        const float prevH = std::max(1.0f, card.size.y - nameH - inner * 2.0f);
        const float dw = d.w > 1.0f ? d.w : 100.0f;
        const float dh = d.h > 1.0f ? d.h : 40.0f;
        const float zp = std::min(prevW / dw, prevH / dh);
        wctl::CtlSpec ps;
        ps.center = Vec2(card.pos.x + card.size.x * 0.5f, card.pos.y + inner + prevH * 0.5f);
        ps.size = Vec2(dw, dh);
        ps.zoom = zp;
        ps.kind = kind;
        ps.label = d.text;
        ps.on = d.hasOn;
        ps.val = 60.0f;
        ps.idx = 0;
        ps.segs = d.segs;
        ps.font = g_uiCtx.font;
        ps.alpha = 1.0f;
        if (kind == wctl::CTL_SUPER_BTN) {
            // 超级按钮没选图时给「新建默认」那套占位（与编辑器模板卡片同一口径）
            ps.imgPath = "shape:circle";
            ps.hasSupTint = true;  ps.supTint = Color(0.0f, 0.0f, 0.0f, 1.0f);
            ps.imgAlpha = 0.4f;
            ps.img2Path = "shape:star";
            ps.hasImg2Tint = true; ps.img2Tint = Color(1.0f, 1.0f, 1.0f, 1.0f);
            ps.img2Size = 0.45f;
            ps.supText = u8"测试";
            ps.hasSupTextColor = true; ps.supTextColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
            ps.supTextSize = 0.16f;
            ps.supTextAnch = 7;
            ps.supTextDy = 0.12f * std::min(dw, dh);
        }
        if (kind == wctl::CTL_OPTION_SWITCH) {
            ps.listItems = kOptionDemo; ps.listN = 3; ps.idx = 0;
        }
        wctl::drawCtl(dev, ps);

        const Rect nameR(card.pos.x + inner, card.pos.y + card.size.y - inner - nameH,
                         card.size.x - inner * 2.0f, nameH);
        wctl::drawTextCenterAt(dev, g_uiCtx.font, d.name, nameR, c.title);
    }

    const int rows = (count + cols - 1) / cols;
    const float gridH = rows > 0 ? (float)rows * cardH + (float)(rows - 1) * gap : 0.0f;
    return gridH + kPadDp * s;
}

void previewInit(AppWindow* app) {
    auto* st = new State();
    st->tab = kTabWinsAll;
    app->setContentData(st);
    UI_LOG_INFO("[preview] main page ready: tabs=%d windows(all=%d) templates=%d bases=%d",
                kTabCount, (int)collectWindowConfigs().size(), wctl::ctlCount(),
                (int)collectBases().size());
}

void previewShutdown(AppWindow* app) {
    delete stateOf(app);
    app->setContentData(nullptr);
}

void previewResize(AppWindow* app, int w, int h) {
    State* st = stateOf(app);
    if (!st) return;
    st->winW = w;
    st->winH = h;
}

void previewUpdate(AppWindow* app, Input& in) {
    State* st = stateOf(app);
    if (!st) return;
    const Layout L = computeLayout(app);
    syncViewWin(*st, L);
    const Vec2 m = in.mouse();

    // 悬浮窗 / 悬浮球命中，或本帧输入已被悬浮窗执行器消费 → 页面整体屏蔽（防穿层点击：
    // 悬浮窗在屏上时点它不会落到页面；点按钮关窗的那一下也不会顺带点到页面）。
    const bool covered = g_layerStack.hitTest(m) != nullptr ||
                         g_layerStack.hitTestBall(m) != nullptr ||
                         g_winMgr.consumedThisFrame();
    if (covered) {
        st->hoverSeg = -1;
        st->hoverCell = -1;
        st->touchArmed = false;
        g_regions.endDrag();
        return;
    }

    const bool isTouch = in.lastPointerWasTouch();   // 平台层把触摸折算成指针，此处只认来源
    const bool pressed = in.mousePressed(0);
    const bool down = in.mouseDown(0);
    const bool released = in.mouseReleased(0);
    const char* rid = kRegionIds[st->tab];

    // 顶部分段选项：命中即悬停；按下切换 tab（消费本帧点击，不下发给列表）
    int hitSeg = -1;
    for (int i = 0; i < kTabCount; ++i)
        if (L.segs[i].contains(m)) hitSeg = i;
    st->hoverSeg = hitSeg;
    if (pressed && hitSeg >= 0) {
        st->touchArmed = false;
        if (st->tab != hitSeg) {
            st->tab = hitSeg;
            UI_LOG_INFO("[preview] tab -> %d (%s)", st->tab, kTabLabels[st->tab]);
        }
        return;
    }

    // 点卡片 → 打开该悬浮窗（已开则置顶）/ 其他底页 → 切到该 AppContent 底页
    auto openCell = [&](int cell) {
        if (st->tab == kTabTemplates) return;
        if (st->tab == kTabBases) {
            const std::vector<std::string> bases = collectBases();
            if (cell < 0 || cell >= (int)bases.size()) return;
            const std::string& name = bases[(size_t)cell];
            UI_LOG_INFO("[preview] switch content: %s", name.c_str());
            app->requestContentSwitch(name);
            return;
        }
        const std::vector<const WindowConfig*> list = flatWinConfigs();
        if (cell < 0 || cell >= (int)list.size()) return;
        const WindowConfig* cfg = list[(size_t)cell];
        if (!cfg || !cfg->id) return;
        const int wid = g_winMgr.openWindow(cfg->id);
        UI_LOG_INFO("[preview] open window: %s -> id=%d", cfg->id, wid);
    };

    // 列表区悬停卡片
    const bool inView = L.view.contains(m);
    st->hoverCell = inView ? cellIndexAt(L, *st, m) : -1;

    // 列表/网格滚动区：滚轮 / 滚动条 / 触摸单指滑动滚动 / 点卡打开 / 悬停统一派发
    if (inView) {
        if (in.wheelDelta() != 0.0f)
            (void)g_regions.handleWheel(st->vwin, m, in.wheelDelta());
        if (pressed) {
            if (g_regions.handlePress(st->vwin, m)) {   // 按住滚动条：交给系统拖条
                st->touchArmed = false;
                return;
            }
            if (isTouch) {
                // 触摸按下先记待定：滑动 = 滚内容；没滑动就松手 = 轻点打开卡片
                st->touchArmed = true;
                st->touchMoved = false;
                st->touchPressPos = m;
                st->touchLast = m;
                st->touchCell = st->hoverCell;
            } else if (st->hoverCell >= 0) {
                openCell(st->hoverCell);
                return;
            }
        }
        // 触摸单指滑动 = 滚动当前列表（与悬浮窗 WindowManager 触摸滚动同口径：g_regions.scrollBy）
        if (st->touchArmed && down) {
            const float slop = kTapSlopDp * L.s;
            if (!st->touchMoved &&
                (std::fabs(m.x - st->touchPressPos.x) > slop ||
                 std::fabs(m.y - st->touchPressPos.y) > slop))
                st->touchMoved = true;
            const float dy = st->touchLast.y - m.y;   // 手指往上 = 内容往下滚（与滚轮同号）
            if (st->touchMoved && dy != 0.0f) g_regions.scrollBy(st->vwin.id, rid, 0.0f, dy);
            st->touchLast = m;
        }
        if (down) g_regions.handleDrag(st->vwin, m);
        if (released) {
            g_regions.endDrag();
            if (st->touchArmed) {
                if (!st->touchMoved && st->touchCell >= 0) openCell(st->touchCell);
                st->touchArmed = false;
            }
        } else if (!down) {
            st->touchArmed = false;
        }
        g_regions.updateHover(st->vwin, m);
    } else {
        g_regions.endDrag();
        st->touchArmed = false;
    }
}

void previewRender(AppWindow* app, RenderDevice* dev) {
    State* st = stateOf(app);
    if (!st || !dev) return;
    const Layout L = computeLayout(app);
    syncViewWin(*st, L);
    const ThemeColors& c = currentColors();

    // 标题行：左标题 + 右计数
    const int count = (st->tab == kTabTemplates)
        ? wctl::ctlCount()
        : (st->tab == kTabBases ? (int)collectBases().size()
                                : (int)collectWindowConfigs().size());
    wctl::drawTextScaled(dev, g_uiCtx.font, kTabTitles[st->tab], L.title, c.title, kTitlePx, 0);
    char cnt[48];
    std::snprintf(cnt, sizeof(cnt), u8"共 %d 项", count);
    wctl::drawTextScaled(dev, g_uiCtx.font, cnt, L.title, c.text, kWinSubPx, 2);

    // 切换选项（分段按钮三态：选中 / 悬停 / 常态）
    for (int i = 0; i < kTabCount; ++i) {
        const int state = (i == st->tab) ? pctl::STATE_ACTIVE
                        : (i == st->hoverSeg ? pctl::STATE_HOVER : pctl::STATE_NORMAL);
        pctl::drawSegItem(dev, L.segs[i], kTabLabels[i], state, g_uiCtx.font);
    }

    // 当前标签内容（独立 Region id，切换标签各自记住滚动位置）
    RegionRequest req;
    req.x = 0.0f; req.y = 0.0f;
    req.w = L.view.size.x; req.h = L.view.size.y;
    req.tabId = 0;
    req.id = kRegionIds[st->tab];
    RegionHandle rh = g_regions.begin(dev, st->vwin, req);
    if (!rh.valid) return;

    float contentH = 0.0f;
    if (st->tab == kTabTemplates)
        contentH = renderTemplateGrid(dev, L, rh);
    else if (st->tab == kTabBases)
        contentH = renderBasesGrid(dev, L, rh, st->hoverCell);
    else
        contentH = renderWindowSections(dev, L, rh, st->hoverCell);

    g_regions.end(dev, rh, contentH);
    g_regions.renderScrollbars(dev, st->vwin, 1.0f);
}

void previewCollectText(AppWindow* app, std::string& out) {
    (void)app;
    out += u8"共项暂无悬浮窗点外关模态关ESC关 ";
    for (int i = 0; i < kTabCount; ++i) {
        out += kTabLabels[i]; out += " ";
        out += kTabTitles[i]; out += " ";
    }
    for (int i = 0; i < WC_COUNT; ++i) { out += kWinCatLabels[i]; out += " "; }
    for (const WindowConfig* cfg : collectWindowConfigs()) {
        if (cfg->title) { out += cfg->title; out += " "; }
        if (cfg->id) { out += cfg->id; out += " "; }
    }
    out += u8"快捷绘制模板预览 应用底页 点按进入 暂无其他底页 ";
    for (const std::string& name : collectBases()) { out += name; out += " "; }
    const int n = wctl::ctlCount();
    for (int i = 0; i < n; i++) {
        const wctl::CtlDef& d = wctl::ctlDef(wctl::ctlOrder(i));
        if (d.name) { out += d.name; out += " "; }
        if (d.text) { out += d.text; out += " "; }
    }
}

} // namespace

namespace mainpreview {

void init(AppWindow* app) { previewInit(app); }
void shutdown(AppWindow* app) { previewShutdown(app); }
void resize(AppWindow* app, int w, int h) { previewResize(app, w, h); }
void update(AppWindow* app, Input& in) { previewUpdate(app, in); }
void render(AppWindow* app, RenderDevice* dev) { previewRender(app, dev); }
void collectText(AppWindow* app, std::string& out) { previewCollectText(app, out); }

} // namespace mainpreview
} // namespace ui