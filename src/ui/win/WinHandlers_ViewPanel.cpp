// 查看面板（handler_view_panel）——开发工具条第 6 钮「查看」打开的层级视图
//
// 2026-11-20 用户口径：
//   ① 悬浮窗底色 = 纯黑 40%（与左上角工具条同一口径，要能透出 60% 画面）
//   ② 布局参照「设置」：左侧选项导航 + 右侧内容区
//   ③ 关闭：右上角关闭钮（系统 chrome，配置 WIN_HAS_CLOSE）/ 再点「查看」/ Esc
//   ④ 「层级」页：**截取 F2 调试层级页的「底层级悬浮窗」那一组的「数据 + 绘制」**——
//      数据 = dbset::buildLayerPageData()（调试页同一份，本面板不另造）；
//      绘制 = LayerGraphSystem::drawRowCard（编号徽标 / 昵称 / 层名·《ID：注册名 #实例号》· 状态 /
//      绑定=》《ID：content:底名》/ 介绍 / 参数），字号与行距也取引擎常量。
//      警告层 / 工具层 / 底页本身属开发者视角，留在 F2 调试窗；本面板是给玩家看的（2026-11-21）
//   ⑤ 「沙盘」页：调 UI 引擎的 SandboxSystem（白盒：可滚轮缩放、可拖动平移，
//      缩放%/操作提示由系统/本模块给出），层级关系以节点铺在无限画布上
//
// WIN_TRANSPARENT：系统不画底板/标题栏，40% 黑底圆角由本文件自绘；
// 颜色取 ThemeColors 的 devOverlayBg / devOverlayText（默认黑白），
// 透明度是「叠加强度」常量，不写进颜色。关闭钮仍走系统 chrome
// （wbtn::drawTitleBarButtons / handlePress），本模块不自画按钮、不自测命中。
// 滚动/裁剪：层级列表走 RegionSystem，沙盘走 SandboxSystem —— 都不手写。
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowButtons.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include "RegionSystem.h"
#include "SandboxSystem.h"
#include "UiContext.h"
#include "../Element.h"
#include "../Theme.h"
#include "UiEngineContext.h"
#include "app/AppWindow.h"
#include "app/AppContent.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ui {
namespace view_panel {

// ============================================================
// 左栏页签（新增一页 = 这里加一行 + render 里加一个分支）
// ============================================================
enum Tab { TAB_LAYERS = 0, TAB_SANDBOX = 1, TAB_COUNT = 2 };

inline const char* tabLabel(int i) {
    static const char* kNames[TAB_COUNT] = { u8"层级", u8"沙盘" };
    return (i >= 0 && i < TAB_COUNT) ? kNames[i] : "";
}

// ============================================================
// 几何（逻辑像素；运行时 × scale）
// ============================================================
constexpr float kPad        = 12.0f;   // 面板外内边距
constexpr float kNavW       = 150.0f;  // 左侧导航宽
constexpr float kNavPad     = 8.0f;    // 选项左右缩进（相对导航）
constexpr float kNavTitleH  = 40.0f;   // 导航顶部标题区
constexpr float kTabH       = 42.0f;   // 单个页签行高
constexpr float kTabGap     = 4.0f;    // 页签之间的缝
constexpr float kContentGap = 12.0f;   // 导航 → 内容区
constexpr float kHeadH      = 30.0f;   // 内容区顶部标题带（也给系统关闭钮让位）
constexpr float kRadius     = 12.0f;   // 整窗圆角（与设置窗同口径）
constexpr float kNavRadius  = 8.0f;
constexpr float kTitlePx    = 15.0f;
constexpr float kTabPx      = 13.0f;
constexpr float kHeadPx     = 13.0f;
constexpr float kHintPx     = 11.0f;

// 行高（层级列表；逻辑像素）——行高/行距从 LayerGraphSystem 取，对齐调试页卡片
constexpr float kRowGroupH = 28.0f;

// 行字号
constexpr float kRowGroupPx = 13.0f;
constexpr float kRowItemPx  = 12.5f;

// ============================================================
// 叠加强度（不是颜色）：底色取主题 devOverlayBg / 文字取 devOverlayText
//   规范：颜色进 ThemeColors，模块禁止自存裸 RGB；这里只定义透明度层级。
//   不加投影：系统 chrome 的阴影由 WindowConfig 驱动，透明窗不画 chrome；
//   40% 黑底的轮廓已经够，手写 drawShadow 属于抢系统的活（用户反馈「阴影离谱」）。
// ============================================================
constexpr float kBgAlpha      = 0.40f;  // 整窗：黑 40%（透出 60% 画面）
constexpr float kNavAlpha     = 0.18f;  // 导航再压暗一层（叠加后约 51%）
constexpr float kSelAlpha     = 0.14f;  // 选中项：文字色提亮
constexpr float kTabBaseAlpha = 0.05f;  // 页签常驻底（按钮感）
constexpr float kHoverAlpha   = 0.08f;
constexpr float kTextAlpha    = 0.95f;
constexpr float kTextDimAlpha = 0.86f;
constexpr float kDividerAlpha = 0.10f;
constexpr float kBarAlpha     = 0.85f;  // 选中项左侧指示条
constexpr float kHintAlpha    = 0.60f;  // 沙盘操作提示

// 层级页用调试页的卡片绘制（LayerGraphSystem::drawRowCard），行高/卡高也从那儿取，
// 本面板只负责「框多大、组头写什么、空态写什么」。

// 页签图标（与开发工具条同一套「圆头粗笔 + 白色描边」语言；都是矢量自绘，不带 PNG）
//   层级 = 三层叠板（上小下大，垂直堆叠）；
//   沙盘 = 四个节点 + 连线（无限画布上的层级关系）
inline void tabIcon(RenderDevice* dev, int tab, const Rect& box, const Color& col) {
    const float sz = box.size.x;
    const float cx = box.pos.x + sz * 0.5f;
    const float cy = box.pos.y + sz * 0.5f;
    const float t  = sz * 0.075f;

    if (tab == TAB_LAYERS) {
        for (int i = 0; i < 3; i++) {
            const float bw = sz * (0.66f - 0.11f * (float)i);
            const float by = cy - sz * 0.24f + (float)i * sz * 0.165f;
            drawRoundedRect(dev, Rect(Vec2(cx - bw * 0.5f, by), Vec2(bw, sz * 0.115f)),
                            col, sz * 0.042f);
        }
        return;
    }

    const float nx[4] = { cx - sz * 0.26f, cx + sz * 0.26f,
                          cx - sz * 0.26f, cx + sz * 0.26f };
    const float ny[4] = { cy - sz * 0.21f, cy - sz * 0.21f,
                          cy + sz * 0.21f, cy + sz * 0.21f };
    const Color dim(col.r, col.g, col.b, col.a * 0.55f);
    drawLine(dev, nx[0], ny[0], nx[1], ny[1], t * 0.7f, dim);
    drawLine(dev, nx[0], ny[0], nx[2], ny[2], t * 0.7f, dim);
    drawLine(dev, nx[1], ny[1], nx[3], ny[3], t * 0.7f, dim);
    drawLine(dev, nx[2], ny[2], nx[3], ny[3], t * 0.7f, dim);
    for (int i = 0; i < 4; i++)
        drawCircle(dev, nx[i], ny[i], sz * 0.078f, t * 0.9f, col);
}

struct Layout {
    Rect panel;                  // 整窗（圆角底板）
    Rect nav;                    // 左栏
    Rect navTitle;               // 左栏顶部页名
    Rect tab[TAB_COUNT];         // 页签行
    Rect content;                // 右侧内容区（含标题带）
    Rect head;                   // 内容区标题带
    Rect body;                   // 内容区主体（标题带之下）
    Rect divider;                // 左栏/内容区之间的竖细线
};

inline Layout layout(const WindowInstance& win) {
    const float s = g_uiCtx.scale;
    Layout L;

    L.panel = Rect(Vec2(win.x, win.y), Vec2(win.w, win.h));
    L.nav = Rect(Vec2(win.x + kPad * s, win.y + kPad * s),
                 Vec2(kNavW * s, win.h - 2.0f * kPad * s));

    L.navTitle = Rect(Vec2(L.nav.pos.x + 14.0f * s, L.nav.pos.y + 10.0f * s),
                      Vec2(L.nav.size.x - 28.0f * s, 22.0f * s));

    for (int i = 0; i < TAB_COUNT; i++) {
        L.tab[i] = Rect(Vec2(L.nav.pos.x + kNavPad * s,
                             L.nav.pos.y + kNavTitleH * s + (float)i * kTabH * s),
                        Vec2(L.nav.size.x - 2.0f * kNavPad * s,
                             kTabH * s - kTabGap * s));
    }

    const float contentX = L.nav.pos.x + L.nav.size.x + kContentGap * s;
    L.content = Rect(Vec2(contentX, win.y + kPad * s),
                     Vec2(win.x + win.w - kPad * s - contentX,
                          win.h - 2.0f * kPad * s));
    L.head = Rect(Vec2(L.content.pos.x, L.content.pos.y),
                  Vec2(L.content.size.x, kHeadH * s));
    L.body = Rect(Vec2(L.content.pos.x, L.content.pos.y + kHeadH * s),
                  Vec2(L.content.size.x, L.content.size.y - kHeadH * s));

    L.divider = Rect(Vec2(L.nav.pos.x + L.nav.size.x + kContentGap * 0.5f * s,
                          L.nav.pos.y),
                     Vec2(1.0f * s, L.nav.size.y));
    return L;
}

struct State {
    int  hoverTab = -1;
};

// 层级列表（玩家视角）：直接截取 F2 调试层级页里「底层级悬浮窗」那一组——
//   数据 = dbset::buildLayerPageData()（与调试页同一份，本面板禁止另造一份）
//   行   = 该组里的窗：层=玩家，且已声明 WIN_PAGE_BOUND 绑到当前底（含「快捷栏」合成行）
//   绘制 = appLayerGraph().drawRowCard(...)（同一套卡片：编号徽标 / 昵称 /
//          层·《ID：注册名 #实例号》· 状态 / 绑定底 / 介绍 / 参数）
// 警告层、工具层、底页本身是开发者要看的东西，归 F2 调试窗，不给玩家看。
inline void collectBoundRows(std::vector<LayerGraphRow>& rows) {
    rows.clear();
    LayerGraphPage page = dbset::buildLayerPageData();
    for (const LayerGraphRow& r : page.shown) {
        if (r.layer != LAYER_PLAYER) continue;                       // 只取玩家层浮窗
        if (!r.shown) continue;                                      // 收起/隐藏不算
        if (r.base.empty() || r.base == "-" || r.base == u8"—") continue;  // 没绑底的不算
        rows.push_back(r);
    }
}

// 沙盘节点：层级关系铺在无限画布上（每层一横排，最上是警告级，最下是游戏页面）
inline void buildNodes(std::vector<SandboxNode>& nodes) {
    nodes.clear();
    for (int layer = LAYER_GLOBAL; layer >= LAYER_SCENE; --layer) {
        std::vector<WindowInstance*> ws;
        for (WindowInstance* w : g_layerStack.allWindows()) {
            if (!w || w->disposed) continue;
            const WindowConfig* cfg = w->config();
            if (cfg && cfg->layer == layer) ws.push_back(w);
        }
        const float y = (float)(LAYER_GLOBAL - layer) * 80.0f - 120.0f;
        const int cnt = (int)ws.size();
        for (int i = 0; i < cnt; i++) {
            SandboxNode nd;
            nd.world = Vec2(((float)i - (float)(cnt - 1) * 0.5f) * 150.0f, y);
            nd.label = ws[i]->config()->id;    // 配置表 id 是静态串，可安全持有
            nd.mode = 0;                        // 跟随缩放
            nd.colorMode = (layer == LAYER_DEV) ? 0 : 1;
            nd.size = 22.0f;
            nd.lodHigh = 0.55f;
            nd.lodLow = 0.25f;
            nodes.push_back(nd);
        }
    }
    // 游戏页面节点（最底）
    AppWindow* app = currentApp();
    SandboxNode page;
    page.world = Vec2(0.0f, 200.0f);
    page.label = (app && app->content() && app->content()->name)
                 ? app->content()->name : "page";
    page.mode = 0;
    page.colorMode = 2;
    page.size = 26.0f;
    page.lodHigh = 0.55f;
    page.lodLow = 0.25f;
    nodes.push_back(page);
}

}  // namespace view_panel

void renderViewPanel(RenderDevice* dev, WindowInstance& win, float alpha) {
    using namespace view_panel;
    const float s = g_uiCtx.scale;
    const Layout L = layout(win);
    State& st = win.getState<State>();

    // 颜色单源：开发叠加层配色从主题读（默认黑白，任何主题都一致）
    const ThemeColors& c = currentColors();
    const Color bg = c.devOverlayBg;
    const Color fg = c.devOverlayText;

    // ---- 整窗：纯黑 40% 圆角底板（不画投影；关闭钮由系统 chrome 画）----
    drawRoundedRect(dev, L.panel,
                    Color(bg.r, bg.g, bg.b, kBgAlpha * alpha), kRadius * s);

    // ---- 左栏：再压一层，和右侧内容区拉开层次 ----
    drawRoundedRect(dev, L.nav,
                    Color(bg.r, bg.g, bg.b, kNavAlpha * alpha), kNavRadius * s);
    drawRect(dev, L.divider, Color(fg.r, fg.g, fg.b, kDividerAlpha * alpha));

    // 左栏页名（对应「设置」左上角的页标题）
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"查看", L.navTitle,
                         Color(fg.r, fg.g, fg.b, kTextAlpha * alpha),
                         kTitlePx, 0);

    // ---- 左栏页签：层级 / 沙盘 ----
    for (int i = 0; i < TAB_COUNT; i++) {
        const Rect& r = L.tab[i];
        const bool sel = (win.tabSel == i);
        const bool hov = (st.hoverTab == i);

        // 每个页签都先铺一层极淡底：它们是「按钮」而不是裸文字行
        // （选中/悬停再各自加亮，见下）
        drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b, kTabBaseAlpha * alpha), 6.0f * s);

        if (sel) {
            drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b, kSelAlpha * alpha), 6.0f * s);
            drawRect(dev,
                     Rect(Vec2(r.pos.x + 3.0f * s, r.pos.y + 8.0f * s),
                          Vec2(2.0f * s, r.size.y - 16.0f * s)),
                     Color(fg.r, fg.g, fg.b, kBarAlpha * alpha));
        } else if (hov) {
            drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b, kHoverAlpha * alpha), 6.0f * s);
        }

        // 页签 = 图标 + 文字（图标占左侧 16px 方框，文字从 +42 起，不再贴边）
        const float iw = 16.0f * s;
        Rect iconBox(Vec2(r.pos.x + 12.0f * s, r.pos.y + (r.size.y - iw) * 0.5f),
                     Vec2(iw, iw));
        tabIcon(dev, i, iconBox,
                Color(fg.r, fg.g, fg.b, (sel ? kTextAlpha : 0.70f) * alpha));

        wctl::drawTextScaled(dev, g_uiCtx.font, tabLabel(i),
                             Rect(Vec2(r.pos.x + 42.0f * s, r.pos.y),
                                  Vec2(r.size.x - 50.0f * s, r.size.y)),
                             Color(fg.r, fg.g, fg.b,
                                   (sel ? 1.00f : kTextDimAlpha) * alpha),
                             kTabPx, 0);
    }

    // ---- 内容区标题带（右侧给系统关闭钮让位）----
    const char* headText = (win.tabSel == TAB_SANDBOX) ? u8"层级沙盘" : u8"页面悬浮窗";
    wctl::drawTextScaled(dev, g_uiCtx.font, headText,
                         Rect(Vec2(L.head.pos.x, L.head.pos.y),
                              Vec2(L.head.size.x - 34.0f * s, L.head.size.y)),
                         Color(fg.r, fg.g, fg.b, kTextAlpha * alpha), kHeadPx, 0);

    if (win.tabSel == TAB_SANDBOX) {
        // ---- 沙盘页：系统沙盘（滚轮缩放 / 拖动平移 / 系统画网格与 zoom% HUD）----
        std::vector<SandboxNode> nodes;
        buildNodes(nodes);

        SandboxRequest req;
        req.viewRect = L.body;
        req.id = "vp_stack";
        req.minZoom = 0.15f;
        req.maxZoom = 3.0f;
        req.initZoom = 1.0f;
        req.panEnabled = true;
        req.zoomEnabled = true;
        req.showGrid = true;
        req.showZoomHud = true;
        req.worldW = 0.0f;     // 无限沙盘：层级多时靠拖动看
        req.worldH = 0.0f;

        SandboxHandle h = g_sandboxes.begin(dev, win, req);
        if (h.valid) {
            for (const auto& n : nodes) g_sandboxes.drawNode(dev, h, n, alpha);
            g_sandboxes.end(dev, h, alpha);
        }

        // 操作提示（系统 HUD 在右下显示 zoom%；这里补手势说明）
        wctl::drawTextScaled(dev, g_uiCtx.font,
                             u8"滚轮 缩放 · 拖动 平移 · Shift+滚轮 横移",
                             Rect(Vec2(L.body.pos.x + 4.0f * s,
                                       L.body.pos.y + L.body.size.y - 18.0f * s),
                                  Vec2(L.body.size.x - 8.0f * s, 16.0f * s)),
                             Color(fg.r, fg.g, fg.b, kHintAlpha * alpha),
                             kHintPx, 0);
        return;
    }

    // ---- 层级页：截取 F2 调试页「底层级悬浮窗」一组的「数据 + 绘制」----
    // 滚动/裁剪仍由 RegionSystem 管；行卡片交给 LayerGraphSystem::drawRowCard，
    // 所以这一页的字号、五行结构、编号徽标、绑定行与调试页逐像素一致。
    std::vector<LayerGraphRow> rows;
    collectBoundRows(rows);

    RegionRequest req;
    req.x = L.body.pos.x - win.x;
    req.y = L.body.pos.y - win.y;
    req.w = L.body.size.x;
    req.h = L.body.size.y;
    req.tabId = TAB_LAYERS;
    req.id = "vp_layers";

    RegionHandle h = g_regions.begin(dev, win, req);
    if (!h.valid) return;

    const float x0 = h.clipX;
    const float w0 = h.contentW;
    float y = h.clipY - h.scrollY;

    // 组头：与调试页同一口径（组名 + 数量）
    {
        char cnt[32];
        snprintf(cnt, sizeof(cnt), u8"%d 个", (int)rows.size());
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"底层级悬浮窗",
                             Rect(Vec2(x0, y), Vec2(w0 - 46.0f * s, kRowGroupH * s)),
                             Color(fg.r, fg.g, fg.b, kTextAlpha * alpha),
                             kRowGroupPx * s, 0);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, cnt,
                             Rect(Vec2(x0 + w0 - 46.0f * s, y),
                                  Vec2(46.0f * s, kRowGroupH * s)),
                             Color(fg.r, fg.g, fg.b, 0.55f * alpha),
                             kRowItemPx * s, 2);
        y += kRowGroupH * s;
    }

    if (rows.empty()) {
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"这张底上没有悬浮窗",
                             Rect(Vec2(x0 + 6.0f * s, y), Vec2(w0 - 8.0f * s, kRowGroupH * s)),
                             Color(fg.r, fg.g, fg.b, 0.50f * alpha),
                             kRowItemPx * s, 0);
        y += kRowGroupH * s;
    }

    // z = s（逻辑→屏幕倍率），fontZoom 也给 s：卡片盒与字号同倍放大，
    // 与调试页（盒与字都用 zoom）保持同一视觉比例，不会出现大字挤小盒。
    const float pitch = LayerGraphSystem::rowPitch() * s;
    const float boxH  = LayerGraphSystem::cellBox() * s;
    for (const LayerGraphRow& r : rows) {
        Rect cell = Rect(Vec2(x0, y), Vec2(w0, boxH));
        appLayerGraph().drawRowCard(dev, cell, r, s, s, alpha);
        y += pitch;
    }

    g_regions.end(dev, h, y - (h.clipY - h.scrollY));
}

bool clickViewPanel(WindowInstance& win, const Vec2& m) {
    using namespace view_panel;
    const Layout L = layout(win);

    // 页签优先（内容区之前）
    for (int i = 0; i < TAB_COUNT; i++) {
        if (L.tab[i].contains(m)) {
            win.tabSel = i;
            return true;
        }
    }

    if (win.tabSel == TAB_SANDBOX) {
        if (!L.body.contains(m)) return false;
        // 左键拖动 = 平移（沙盘 demo 同口径；缩放走滚轮）
        return g_sandboxes.handlePress(win, m, true);
    }

    // 层级页：行不可点；空白处不消费 → 系统按「无标题栏可拖窗」整窗拖动
    return false;
}

void hoverViewPanel(WindowInstance& win, const Vec2& m) {
    using namespace view_panel;
    const Layout L = layout(win);
    State& st = win.getState<State>();

    st.hoverTab = -1;
    for (int i = 0; i < TAB_COUNT; i++) {
        if (L.tab[i].contains(m)) st.hoverTab = i;
    }

    if (win.tabSel == TAB_SANDBOX && L.body.contains(m)) {
        g_sandboxes.updateHover(win, m);
    }
}

void dragViewPanel(WindowInstance& win, const Vec2& m) {
    if (win.tabSel != view_panel::TAB_SANDBOX) return;
    g_sandboxes.handleDrag(win, m);
}

void releaseViewPanel(WindowInstance& win, const Vec2&) {
    (void)win;
    g_sandboxes.endDrag();
}

bool wheelViewPanel(WindowInstance&, const Vec2&, float) {
    // 滚轮缩放已由系统派发（WindowManager::onWheel → g_sandboxes.handleWheel）：
    // 默认光标锚点 + kDefaultWheelZoomStep 档。需要改档/禁用请调
    // g_sandboxes.applyWheelZoom(win, id, ...)，不要在页面里再转一次。
    return false;
}

}  // namespace ui
