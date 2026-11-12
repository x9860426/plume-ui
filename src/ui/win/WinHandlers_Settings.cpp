// AI生成
// ============================================================
// 设置悬浮窗（参考引擎版式移植：左侧导航 + 右侧分组卡片）
//   入口：F4（全局）/ 「其他」页按钮墙「设置」
//
// 版式（与参考引擎同一套卡片语言）：
//   左侧导航：顶部标题 + 页项（主标题 + 副标题，选中左竖条）
//   右上角：关闭钮，其左侧「全部折叠 / 展开」方形图标钮
//   右侧内容：无标题、无页脚，从上到下整块给选项
//   内容 = 分组卡片（点标题折叠 / 展开；行：滑条 / 开关 / 下拉 / 复选条 / 说明）
//
// 页表（本引擎自己的选项，不含游戏桥接项）：
//   基础 = 窗口形态 / 缩放 / 圆润 / 全屏
//   画面 = 抗锯齿 / 圆角 / 阴影 / 厚度 / 渐变 / 勾
//   控件 = 风格模板（全部控件族下拉）
//   性能 = 帧率（最小化 / 自适应 / 最低 / 区域 / 封顶）+ 渲染线程
//   主题 = 主题模板（35 套）
//
// 规范：
//   布局单源（layout / layoutContent：渲染与交互共用同一份几何）
//   滚动走 RegionSystem（裁剪/滚轮/滚动条全系统派发）
//   下拉走 DropdownSystem（展开/翻转/裁剪/写值全系统派发）
//   零硬编码：选项文案 / 绑定目标 / 取值区间全在行表里
// ============================================================
#include "WinHandlers.h"
#include "UiContext.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "WinControls.h"
#include "StyleTpl.h"        // 控件风格名表/档数唯一单源
#include "WindowButtons.h"   // 标题栏按钮几何（折叠钮贴关闭钮左侧）
#include "../page/PageControls.h"   // 全局标准页面控件（开关）
#include "../Element.h"
#include "../Theme.h"
#include "../../app/AppFwd.h"
#include "../../app/AppWindow.h"    // currentApp()->window()（全屏开关）
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace ui {

namespace gset {

// ============================================================
// 页表（导航顺序 = 常用度）
//   内核演示只保三页：壳/交互/下拉/滚动/折叠都能演到即可；
//   帧率开关在主界面「其他」页、主题在 F3 与「主题工作室」，
//   不在这里再铺一遍（内核不是项目，设置窗只做版式示例）。
// ============================================================
struct PageDef {
    const char* nav;   // 导航主标题
    const char* sub;   // 导航副标题
};

static const PageDef PAGES[] = {
    {u8"基础", u8"窗口 · 缩放 · 全屏"},
    {u8"画面", u8"观感 · 圆角 · 阴影"},
    {u8"控件", u8"风格模板"},
};
static constexpr int PAGE_COUNT = (int)(sizeof(PAGES) / sizeof(PAGES[0]));
static constexpr int MAX_PAGES  = 8;              // 折叠位图容量（页表不得超此数）
static const char*    REGION_ID = "settings_content";

// ============================================================
// 几何常量（零硬编码唯一来源：全部逻辑像素，使用时乘 scale）
// ============================================================
namespace metrics {
// ---- 窗口壳 ----
constexpr float kNavW        = 150.0f;  // 左侧导航宽
constexpr float kNavInset    = 10.0f;   // 导航项左右内缩
constexpr float kNavTop      = 64.0f;   // 导航首项距顶
constexpr float kNavItemH    = 54.0f;   // 导航项高（两行：主标题 + 副标题）
constexpr float kNavItemGap  = 6.0f;
constexpr float kPad         = 20.0f;   // 内容区左右留白
constexpr float kContentTop  = 34.0f;   // 顶部只让开右上角按钮
constexpr float kContentBot  = 10.0f;
// ---- 左侧窗口标题 ----
constexpr float kTitleTop    = 16.0f;
constexpr float kTitleH      = 30.0f;
// ---- 卡片 ----
constexpr float kCardPad     = 16.0f;
constexpr float kCardTitleH  = 30.0f;
constexpr float kCardRadius  = 10.0f;
constexpr float kCardGap     = 12.0f;
constexpr float kCardHeadH   = 34.0f;   // 标题条高：展开/折叠同一个值
constexpr float kMarkW       = 22.0f;
// ---- 行 ----
constexpr float kRowH        = 34.0f;
constexpr float kHintH       = 24.0f;   // 说明行行距（单行，文案表里控制长度）
constexpr float kCtrlW       = 210.0f;
constexpr float kValW        = 56.0f;
constexpr float kLabelGap    = 12.0f;
constexpr float kSliderTrackH = 8.0f;
constexpr float kSliderHitPad = 8.0f;
constexpr float kToggleW     = 50.0f;
constexpr float kToggleH     = 26.0f;
constexpr float kCheckSize   = 22.0f;
constexpr float kCheckTextGap = 6.0f;
constexpr float kComboH      = 26.0f;
// ---- 导航项文字 / 选中竖条 ----
constexpr float kNavTextPadX = 12.0f;
constexpr float kNavTextTop  = 8.0f;
constexpr float kNavTextH    = 20.0f;
constexpr float kNavSubTop   = 28.0f;
constexpr float kNavSubH     = 16.0f;
constexpr float kNavBarW     = 3.0f;
constexpr float kNavBarInsetY = 12.0f;
constexpr float kNavBarGapX  = 4.0f;
constexpr float kNavRadius   = 8.0f;
} // namespace metrics

// ============================================================
// 行模型（内容区每一行）
// ============================================================
enum RowKind { RK_GROUP, RK_DROPDOWN, RK_SLIDER, RK_TOGGLE, RK_CHECKS, RK_HINT };
// 特殊动作（写 ctx / 窗口之外的副作用）
enum RowAct { RA_NONE = 0, RA_FULLSCREEN, RA_FRAME_SYS, RA_FRAME_SELF };

struct Row {
    RowKind kind = RK_GROUP;
    const char* label = nullptr;
    // 下拉
    const char* const* items = nullptr;
    int  itemCount = 0;
    int* itarget = nullptr;     // 改选写值目标（系统直接写）
    bool* idirty = nullptr;     // 值变化标记（写完由本模块消费）
    // 滑条
    float* ftarget = nullptr;
    float fmin = 0.0f, fmax = 1.0f;
    float vscale = 1.0f;        // 数值显示倍率（百分比=100、像素=基准值）
    const char* fmt = "%.0f";   // 数值文本格式（只用浮点占位符）
    bool defer = false;         // 拖动中不提交、松手才提交（UI 缩放）
    // 开关
    bool* btarget = nullptr;
    RowAct act = RA_NONE;       // RA_FULLSCREEN 等窗口级动作
    // 复选条（RK_CHECKS）：items = 各格文字，acts = 各格动作
    const RowAct* acts = nullptr;
};

struct State {
    int  hoverNav = -1;
    int  hoverCard = -1;     // 悬停的分组卡片（标题栏高亮）
    int  hoverRow = -1;      // 开关悬停
    int  hoverCheck = -1;    // 复选条内悬停格号
    bool hoverSlider = false;
    bool hoverFold = false;  // 右上「全部折叠/展开」
    int  dragRow = -1;       // 正在拖拽的滑条行号
    float pendingScale = 1.0f;
    // 分组折叠位图：按页存，bit = 该页第几张卡片
    uint64_t collapsed[MAX_PAGES] = {};
};

// ============================================================
// 复选条几何（单源）：一行均分 itemCount 段，每段 = 小方块 + 文字
// ============================================================
struct CheckSeg { Rect box; Rect text; };
static CheckSeg checkStripSeg(const Rect& strip, int itemCount, int i) {
    const float s = g_uiCtx.scale;
    const float segW = strip.size.x / (float)itemCount;
    const float cs = metrics::kCheckSize * s;
    const float gap = metrics::kCheckTextGap * s;
    const float x0 = strip.pos.x + segW * (float)i;
    CheckSeg g;
    g.box = Rect(Vec2(x0, strip.pos.y + (strip.size.y - cs) * 0.5f), Vec2(cs, cs));
    g.text = Rect(Vec2(x0 + cs + gap, strip.pos.y),
                  Vec2(segW - cs - gap * 2.0f, strip.size.y));
    return g;
}

// 窗口形态档位：0 = 系统边框，1 = 完全自绘（UiContext::windowFrame 单源）
static int frameIndexOf(RowAct a) {
    if (a == RA_FRAME_SYS)  return 0;
    if (a == RA_FRAME_SELF) return 1;
    return -1;
}

// 复选条勾选态：形态三项读当前形态（单选组），全屏读窗口真实全屏态
static bool actChecked(RowAct a) {
    if (frameIndexOf(a) >= 0) return g_uiCtx.windowFrame == frameIndexOf(a);
    if (a == RA_FULLSCREEN) return currentApp() != nullptr && currentApp()->window().isFullscreen();
    return false;
}

// ============================================================
// 行表（内容区的全部选项；加一项只改这张表）
// ============================================================
static constexpr int MAX_ROWS  = 192;
static constexpr int MAX_CARDS = 48;

static const char* const CHROME_LABELS[] = { u8"系统边框", u8"完全自绘", u8"全屏" };
static const RowAct CHROME_ACTS[] = { RA_FRAME_SYS, RA_FRAME_SELF, RA_FULLSCREEN };
static const int CHROME_COUNT = (int)(sizeof(CHROME_LABELS) / sizeof(CHROME_LABELS[0]));

static int buildRows(Row* r, State& st, int page) {
    int n = 0;
    auto group = [&](const char* title) {
        if (n >= MAX_ROWS) return;
        Row x; x.kind = RK_GROUP; x.label = title; r[n++] = x;
    };
    auto hint = [&](const char* text) {
        if (n >= MAX_ROWS) return;
        Row x; x.kind = RK_HINT; x.label = text; r[n++] = x;
    };
    auto slider = [&](const char* label, float* target,
                      float mn, float mx, float vscale, const char* fmt, bool defer) {
        if (n >= MAX_ROWS) return;
        Row x; x.kind = RK_SLIDER; x.label = label;
        x.ftarget = target; x.fmin = mn; x.fmax = mx;
        x.vscale = vscale; x.fmt = fmt; x.defer = defer;
        r[n++] = x;
    };
    auto toggle = [&](const char* label, bool* target) {
        if (n >= MAX_ROWS) return;
        Row x; x.kind = RK_TOGGLE; x.label = label; x.btarget = target;
        r[n++] = x;
    };
    auto combo = [&](const char* label, const char* const* items, int count,
                     int* target, bool* dirty) {
        if (n >= MAX_ROWS) return;
        Row x; x.kind = RK_DROPDOWN; x.label = label;
        x.items = items; x.itemCount = count; x.itarget = target; x.idirty = dirty;
        r[n++] = x;
    };
    // 控件风格族：NAMES 下标即游戏ID（0 = 系统跟随），下拉内部值 = ID-1
    auto styleCombo = [&](const char* label, const char* const* names, int count, int* target) {
        combo(label, names + 1, count - 1, target, nullptr);
    };

    switch (page) {
    case 0:   // ---- 基础：窗口形态 / 布局 ----
        group(u8"窗口外观");
        if (n < MAX_ROWS) {
            Row x; x.kind = RK_CHECKS;
            x.items = CHROME_LABELS; x.itemCount = CHROME_COUNT; x.acts = CHROME_ACTS;
            r[n++] = x;
        }
        hint(u8"切换窗口形态会重启应用（布局与设置自动恢复）；全屏随时可按 F11");
        group(u8"布局");
        slider(u8"页面缩放", &g_uiCtx.uiScaleUser, 0.8f, 1.5f, 100.0f, "%.0f%%", true);
        slider(u8"窗口圆润值", &g_uiCtx.windowRound, 0.0f, 2.0f,
               UiContext::WINDOW_ROUND_BASE, "%.0fpx", false);
        toggle(u8"全屏隐藏顶部界面", &g_uiCtx.fullscreenHideBar);
        hint(u8"缩放拖动松手后生效，主界面与悬浮窗等比跟随");
        break;

    case 1:   // ---- 画面：观感 ----
        group(u8"观感");
        toggle(u8"抗锯齿（SDF 软边）", &g_uiCtx.sdfAA);
        slider(u8"圆角强度", &g_uiCtx.radiusScaleUser, 0.0f, 2.0f, 1.0f, "%.1f", false);
        slider(u8"阴影强度", &g_uiCtx.shadowStrength, 0.0f, 1.0f, 100.0f, "%.0f%%", false);
        slider(u8"边框厚度", &g_uiCtx.thicknessUser, 0.0f, 2.0f, 1.0f, "%.1f", false);
        group(u8"图形细节");
        toggle(u8"圆形进度渐变", &g_uiCtx.circGrad);
        toggle(u8"复选框显示勾", &g_uiCtx.checkboxShowTick);
        hint(u8"外观参数即时生效，不重启；圆角为 0 时窗口变直角");
        break;

    case 2:   // ---- 控件：风格模板 ----
        group(u8"交互控件");
        styleCombo(u8"按钮",     tpl::button::NAMES,    tpl::button::COUNT,    &g_uiCtx.btnStyle);
        styleCombo(u8"开关",     tpl::sw::NAMES,        tpl::sw::COUNT,        &g_uiCtx.switchStyle);
        styleCombo(u8"开关图案", tpl::swExtra::NAMES,   tpl::swExtra::COUNT,   &g_uiCtx.switchExtra);
        styleCombo(u8"滑条",     tpl::slider::NAMES,    tpl::slider::COUNT,    &g_uiCtx.sliderStyle);
        styleCombo(u8"下拉",     tpl::dropdown::NAMES,  tpl::dropdown::COUNT,  &g_uiCtx.dropdownStyle);
        styleCombo(u8"复选框",   tpl::check::NAMES,     tpl::check::COUNT,     &g_uiCtx.checkStyle);
        styleCombo(u8"滚动条",   tpl::scrollbar::NAMES, tpl::scrollbar::COUNT, &g_uiCtx.scrollbarStyle);
        group(u8"容器与页面");
        styleCombo(u8"悬浮球",   tpl::ball::NAMES,      tpl::ball::COUNT,      &g_uiCtx.ballStyle);
        styleCombo(u8"分割线",   tpl::splitter::NAMES,  tpl::splitter::COUNT,  &g_uiCtx.splitterStyle);
        styleCombo(u8"环形进度", tpl::ring::NAMES,      tpl::ring::COUNT,      &g_uiCtx.ringStyle);
        styleCombo(u8"条形进度", tpl::progress::NAMES,  tpl::progress::COUNT,  &g_uiCtx.progressStyle);
        styleCombo(u8"页签",     tpl::tab::NAMES,       tpl::tab::COUNT,       &g_uiCtx.tabStyle);
        styleCombo(u8"侧栏",     tpl::side::NAMES,      tpl::side::COUNT,      &g_uiCtx.sideStyle);
        styleCombo(u8"分段按钮", tpl::seg::NAMES,       tpl::seg::COUNT,       &g_uiCtx.segStyle);
        styleCombo(u8"计数器",   tpl::stepper::NAMES,   tpl::stepper::COUNT,   &g_uiCtx.stepperStyle);
        styleCombo(u8"输入框",   tpl::input::NAMES,     tpl::input::COUNT,     &g_uiCtx.inputStyle);
        hint(u8"「系统跟随」= 跟随该控件的全局默认；改动即时生效，不重启");
        break;
    default:
        break;
    }
    return n;
}

// ============================================================
// 窗口壳布局（渲染/交互共用）
// ============================================================
struct Layout {
    Rect nav;
    Rect navItem[MAX_PAGES];
    Rect title;       // 左侧导航顶部标题
    Rect foldBtn;     // 关闭钮左侧的「全部折叠/展开」方形图标钮
    Rect scrollR;
    float contentX = 0.0f;
    float contentW = 0.0f;
};

static Layout layout(const WindowInstance& win) {
    using namespace metrics;
    const float s = g_uiCtx.scale;
    Layout L;
    L.nav = Rect(Vec2(win.x, win.y), Vec2(kNavW * s, win.h));
    L.title = Rect(Vec2(win.x + (kNavInset + kNavTextPadX) * s, win.y + kTitleTop * s),
                   Vec2(kNavW * s - (kNavInset + kNavTextPadX) * 2.0f * s, kTitleH * s));
    const float ix = win.x + kNavInset * s;
    const float iw = kNavW * s - kNavInset * 2.0f * s;
    for (int i = 0; i < PAGE_COUNT; i++) {
        const float y = win.y + kNavTop * s + (float)i * (kNavItemH + kNavItemGap) * s;
        L.navItem[i] = Rect(Vec2(ix, y), Vec2(iw, kNavItemH * s));
    }
    // 全部折叠钮：贴关闭钮左侧的正方形图标钮（尺寸/间距取标题栏按钮单源）
    {
        const Rect closeR = wbtn::closeBtnRect(win);
        const float bs = wbtn::btnSize(win);
        L.foldBtn = Rect(Vec2(closeR.pos.x - bs - wbtn::btnGap(), closeR.pos.y), Vec2(bs, bs));
    }
    L.contentX = win.x + kNavW * s + kPad * s;
    L.contentW = win.w - kNavW * s - kPad * 2.0f * s;
    L.scrollR = Rect(Vec2(L.contentX, win.y + kContentTop * s),
                     Vec2(L.contentW, win.h - (kContentTop + kContentBot) * s));
    return L;
}

// 交互期没有 RegionHandle：向系统取同一份内容宽 / 滚动偏移
static float contentWidthFor(const WindowInstance& win) {
    const float cw = g_regions.getContentW(win.id, REGION_ID);
    if (cw > 1.0f) return cw;
    return layout(win).contentW;
}
static float scrollFor(const WindowInstance& win) {
    return g_regions.getScroll(win.id, REGION_ID);
}

// ============================================================
// 卡片 / 行几何（渲染/命中共用；内容空间起点 = 视口顶 - 滚动偏移）
// ============================================================
struct RowGeom {
    Rect label;
    Rect ctrl;
    Rect value;
    Rect hit;
};

struct CardGeom {
    Rect box;
    Rect head;
    Rect titleR;
    Rect markR;
    const char* title = nullptr;
    int first = 0;
    int count = 0;
    bool collapsed = false;
};

struct Geo {
    CardGeom card[MAX_CARDS];
    int cardN = 0;
    RowGeom row[MAX_ROWS];
    float totalH = 0.0f;
};

static void layoutContent(const WindowInstance& win, const Row* rows, int n,
                          float contentW, float top, Geo& G, State& st, int page) {
    using namespace metrics;
    const float s = g_uiCtx.scale;
    const float x = win.x + kNavW * s + kPad * s;
    const float w = (contentW > 1.0f) ? contentW : layout(win).contentW;
    const uint64_t mask = (page >= 0 && page < MAX_PAGES) ? st.collapsed[page] : 0ull;
    float y = top;

    int i = 0;
    while (i < n && G.cardN < MAX_CARDS) {
        const char* title = nullptr;
        if (rows[i].kind == RK_GROUP) { title = rows[i].label; i++; }
        const int first = i;
        while (i < n && rows[i].kind != RK_GROUP) i++;
        const int count = i - first;
        if (count <= 0) continue;   // 空组不画空卡

        const int cardIdx = G.cardN;
        const bool collapsed = (mask & (1ull << cardIdx)) != 0ull;

        float bodyH = 0.0f;
        for (int k = first; k < i; k++)
            bodyH += (rows[k].kind == RK_HINT ? kHintH : kRowH) * s;

        const float headH = kCardHeadH * s;
        const float cardH = collapsed ? headH : headH + bodyH;
        Rect box(Vec2(x, y), Vec2(w, cardH));

        CardGeom& cg = G.card[G.cardN++];
        cg.box = box;
        cg.title = title;
        cg.first = first;
        cg.count = count;
        cg.collapsed = collapsed;

        const float titleH = (title != nullptr ? kCardTitleH : 0.0f) * s;
        const float padY = (kCardHeadH * s - titleH) * 0.5f;
        cg.titleR = Rect(Vec2(box.pos.x + kCardPad * s, box.pos.y + padY),
                         Vec2(w - (kCardPad * 2.0f + kMarkW) * s, titleH));
        cg.markR  = Rect(Vec2(box.pos.x + w - (kCardPad + kMarkW) * s, box.pos.y + padY),
                         Vec2(kMarkW * s, titleH));
        cg.head   = Rect(Vec2(box.pos.x, box.pos.y), Vec2(w, headH));

        if (collapsed) {
            for (int k = first; k < i; k++) {
                G.row[k].label = Rect();
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
            }
            y += cardH + kCardGap * s;
            continue;
        }

        const float innerX = box.pos.x + kCardPad * s;
        const float innerW = box.size.x - kCardPad * 2.0f * s;
        const float ctrlW = kCtrlW * s;
        const float valW = kValW * s;
        const float labelW = innerW - ctrlW - kLabelGap * s;
        const float ctrlX = innerX + innerW - ctrlW;
        float ry = box.pos.y + headH;

        for (int k = first; k < i; k++) {
            const Row& r = rows[k];
            if (r.kind == RK_HINT) {
                const float h = kHintH * s;
                G.row[k].label = Rect(Vec2(innerX, ry), Vec2(innerW, h));
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
                ry += h;
                continue;
            }
            const float h = kRowH * s;
            G.row[k].label = Rect(Vec2(innerX, ry), Vec2(labelW, h));
            if (r.kind == RK_SLIDER) {
                G.row[k].ctrl = Rect(Vec2(ctrlX, ry + (h - kSliderTrackH * s) * 0.5f),
                                     Vec2(ctrlW - valW - kSliderTrackH * s,
                                          kSliderTrackH * s));
                G.row[k].value = Rect(Vec2(ctrlX + ctrlW - valW, ry), Vec2(valW, h));
                G.row[k].hit = Rect(
                    Vec2(ctrlX - kSliderHitPad * s,
                         ry + (h - kSliderTrackH * s) * 0.5f - kSliderHitPad * s),
                    Vec2(ctrlW - valW - kSliderTrackH * s + kSliderHitPad * 2.0f * s,
                         (kSliderTrackH + kSliderHitPad * 2.0f) * s));
            } else if (r.kind == RK_TOGGLE) {
                const float tw = kToggleW * s, th = kToggleH * s;
                G.row[k].ctrl = Rect(Vec2(ctrlX + ctrlW - tw, ry + (h - th) * 0.5f),
                                     Vec2(tw, th));
                G.row[k].value = Rect();
                G.row[k].hit = Rect(Vec2(G.row[k].ctrl.pos.x - 10.0f * s, ry),
                                    Vec2(tw + 10.0f * s, h));
            } else if (r.kind == RK_CHECKS) {
                G.row[k].label = Rect(Vec2(innerX, ry), Vec2(innerW, h));
                G.row[k].ctrl = G.row[k].label;
                G.row[k].value = Rect();
                G.row[k].hit = G.row[k].ctrl;
            } else {   // RK_DROPDOWN
                G.row[k].ctrl = Rect(Vec2(ctrlX, ry + (h - kComboH * s) * 0.5f),
                                     Vec2(ctrlW, kComboH * s));
                G.row[k].value = Rect();
                G.row[k].hit = G.row[k].ctrl;
            }
            ry += h;
        }
        y += cardH + kCardGap * s;
    }
    G.totalH = y - top;
}

// ============================================================
// 绘制原语
// ============================================================
static Color col(const Color& base, float a255, float alpha) {
    return Color(base.r, base.g, base.b, a255 / 255.0f * alpha);
}

static void drawCardBox(RenderDevice* dev, const Rect& r, float alpha) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const float rad = metrics::kCardRadius * s * g_uiCtx.radiusScale();
    drawRoundedRect(dev, r, col(c.cardBg1, 210.0f, alpha), rad);
    drawRoundedBorder(dev, r, col(c.inputBorder, 70.0f, alpha), 1.0f * s, rad);
}

// 全部折叠钮图标：双人字箭头（收起=▲▲，展开=▼▼）
static void drawFoldIcon(RenderDevice* dev, const Rect& r, bool expand, float alpha) {
    const float s = g_uiCtx.scale;
    const Color fg(1, 1, 1, alpha);
    const float cx = r.pos.x + r.size.x * 0.5f;
    const float cy = r.pos.y + r.size.y * 0.5f;
    const float hw = 4.4f * s, hh = 2.3f * s, gap = 2.0f * s, th = 1.5f * s;
    for (int i = 0; i < 2; ++i) {
        const float oy = cy + (i == 0 ? -gap : gap);
        if (expand) {
            drawLine(dev, cx - hw, oy - hh, cx, oy + hh, th, fg);
            drawLine(dev, cx, oy + hh, cx + hw, oy - hh, th, fg);
        } else {
            drawLine(dev, cx - hw, oy + hh, cx, oy - hh, th, fg);
            drawLine(dev, cx, oy - hh, cx + hw, oy + hh, th, fg);
        }
    }
}

// 滑条当前值（UI 缩放拖动中显示暂存值）
static float sliderValue(const Row& r, const State& st) {
    if (r.defer && st.dragRow >= 0) return st.pendingScale;
    return r.ftarget ? *r.ftarget : 0.0f;
}

static void rowSetFloat(const Row& r, float v) {
    if (r.defer) return;                 // defer 行由 release 统一提交
    if (r.ftarget) *r.ftarget = v;
}

static bool rowBool(const Row& r) {
    if (r.act != RA_NONE) return actChecked(r.act);
    return r.btarget ? *r.btarget : false;
}

// ============================================================
// 绘制
// ============================================================
static void render(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    State& st = win.getState<State>();
    if (win.tabSel < 0 || win.tabSel >= PAGE_COUNT) win.tabSel = 0;
    const int page = win.tabSel;

    const Layout L = layout(win);
    const float s = g_uiCtx.scale;

    // ---- 左导航底板 ----
    const float navRad = 12.0f * s * g_uiCtx.radiusScale();
    drawLeftRoundedRect(dev, L.nav, col(c.bg3, 245.0f, alpha), navRad);
    drawLeftRoundedBorder(dev, L.nav, col(c.accent, 60.0f, alpha),
                          g_uiCtx.borderWidth(), navRad);

    // ---- 导航项（选中 = 左侧竖条 + 文字高亮）----
    for (int i = 0; i < PAGE_COUNT; i++) {
        const Rect& r = L.navItem[i];
        const bool selected = (page == i);
        const bool hover = (st.hoverNav == i);
        if (selected) {
            drawRoundedRect(dev, r, col(c.tabBg, 190.0f, alpha),
                            metrics::kNavRadius * s * g_uiCtx.radiusScale());
            drawRoundedRect(dev, Rect(Vec2(r.pos.x - metrics::kNavBarGapX * s,
                                           r.pos.y + metrics::kNavBarInsetY * s),
                                      Vec2(metrics::kNavBarW * s,
                                           r.size.y - metrics::kNavBarInsetY * 2.0f * s)),
                            col(c.accent, 255.0f, alpha), metrics::kNavBarW * 0.5f * s);
        } else if (hover) {
            drawRoundedRect(dev, r, col(c.tabBg, 110.0f, alpha),
                            metrics::kNavRadius * s * g_uiCtx.radiusScale());
        }
        Rect nameR(Vec2(r.pos.x + metrics::kNavTextPadX * s,
                        r.pos.y + metrics::kNavTextTop * s),
                   Vec2(r.size.x - metrics::kNavTextPadX * 2.0f * s,
                        metrics::kNavTextH * s));
        Rect subR(Vec2(r.pos.x + metrics::kNavTextPadX * s,
                       r.pos.y + metrics::kNavSubTop * s),
                  Vec2(r.size.x - metrics::kNavTextPadX * 2.0f * s,
                       metrics::kNavSubH * s));
        wctl::drawTextScaled(dev, g_uiCtx.font, PAGES[i].nav, nameR,
                             selected ? col(c.accent, 255.0f, alpha)
                                      : col(c.text, hover ? 215.0f : 165.0f, alpha),
                             15.0f, 0);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, PAGES[i].sub, subR,
                             col(c.text, selected ? 180.0f : 110.0f, alpha), 10.5f, 0);
    }

    // ---- 左侧窗口标题 ----
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"设置", L.title,
                         col(c.title, 250.0f, alpha), 19.0f, 0);

    // ---- 内容区（RegionSystem：裁剪 + 滚动 + 滚动条全系统派发）----
    RegionRequest req;
    req.x = L.scrollR.pos.x - win.x;
    req.y = L.scrollR.pos.y - win.y;
    req.w = L.scrollR.size.x;
    req.h = L.scrollR.size.y;
    req.tabId = page;
    req.id = REGION_ID;
    RegionHandle h = g_regions.begin(dev, win, req);
    if (!h.valid) { g_dropdowns.renderPopups(dev, win, alpha); return; }

    Row rows[MAX_ROWS];
    const int n = buildRows(rows, st, page);

    // 说明行入集（热路径 O(1)；避免首帧占位宽导致文字跳变）
    for (int i = 0; i < n; i++)
        if (rows[i].kind == RK_HINT && rows[i].label != nullptr && g_uiCtx.smallFont)
            g_uiCtx.smallFont->ensureGlyphs(dev, rows[i].label);

    Geo G;
    layoutContent(win, rows, n, h.contentW, h.clipY - h.scrollY, G, st, page);

    // ---- 卡片底 + 标题 + 折叠标记 ----
    for (int i = 0; i < G.cardN; i++) {
        const CardGeom& cg = G.card[i];
        drawCardBox(dev, cg.box, alpha);
        if (cg.title == nullptr) continue;

        const bool hover = (st.hoverCard == i);
        wctl::drawTextScaled(dev, g_uiCtx.font, cg.title, cg.titleR,
                             col(c.title, hover ? 255.0f : 235.0f, alpha), 14.5f, 0);

        const float cx = cg.markR.pos.x + cg.markR.size.x * 0.5f;
        const float cy = cg.markR.pos.y + cg.markR.size.y * 0.5f;
        const float hw = cg.markR.size.y * (hover ? 0.29f : 0.26f);
        const float hh = cg.markR.size.y * (hover ? 0.22f : 0.20f);
        const Color mark = col(c.accent, hover ? 255.0f : 205.0f, alpha);
        if (cg.collapsed)
            fillTriangle(dev, cx - hw, cy - hh, cx + hw, cy - hh, cx, cy + hh, mark);
        else
            fillTriangle(dev, cx - hw, cy + hh, cx + hw, cy + hh, cx, cy - hh, mark);
    }

    // ---- 行 ----
    const Color lbl = col(c.text, 185.0f, alpha);
    for (int i = 0; i < n; i++) {
        const Row& r = rows[i];
        const RowGeom& g = G.row[i];
        if (r.kind == RK_GROUP) continue;
        if (g.label.size.y <= 0.0f) continue;   // 折叠卡片内的行：不画
        if (r.kind == RK_HINT) {
            wctl::drawTextScaled(dev, g_uiCtx.smallFont, r.label, g.label,
                                 col(c.text, 110.0f, alpha), 11.0f, 0);
            continue;
        }
        if (r.label != nullptr)
            // 行标签按引擎页面统一字号（13px），与底 UI 其它页一致；
            // 不再用 drawTextLeftAt 的字体自然尺寸（在 34 行高里会偏大）
            wctl::drawTextScaled(dev, g_uiCtx.font, r.label, g.label, lbl, 13.0f, 0);

        if (r.kind == RK_CHECKS) {
            for (int k = 0; k < r.itemCount; ++k) {
                const CheckSeg seg = checkStripSeg(g.ctrl, r.itemCount, k);
                wctl::drawCheck(dev, seg.box, actChecked(r.acts[k]),
                                st.hoverCheck == k, alpha);
                wctl::drawTextScaled(dev, g_uiCtx.font, r.items[k], seg.text,
                                     lbl, 12.0f, 0);
            }
            continue;
        }
        if (r.kind == RK_DROPDOWN) {
            static char ddIds[MAX_ROWS][24];
            std::snprintf(ddIds[i], sizeof(ddIds[i]), "set_dd_%d_%d", page, i);
            DropdownRequest dr;
            dr.btnRect = g.ctrl;
            dr.items = r.items;
            dr.itemCount = r.itemCount;
            dr.selected = r.itarget ? *r.itarget : 0;
            dr.target = r.itarget;
            dr.dirty = r.idirty;
            dr.id = ddIds[i];
            dr.font = g_uiCtx.font;
            dr.itemH = 28.0f * s;
            dr.upBound = L.scrollR.pos.y;
            dr.downBound = L.scrollR.pos.y + L.scrollR.size.y;
            g_dropdowns.draw(dev, win, dr, alpha);
        } else if (r.kind == RK_SLIDER) {
            const float v = sliderValue(r, st);
            float t = (r.fmax > r.fmin) ? (v - r.fmin) / (r.fmax - r.fmin) : 0.0f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            const bool active = (st.dragRow == i) || (st.hoverSlider && st.dragRow < 0);
            wctl::drawSlider(dev, g.ctrl, t, active, alpha);
            char vb[32];
            std::snprintf(vb, sizeof(vb), r.fmt, (double)(v * r.vscale));
            wctl::drawTextScaled(dev, g_uiCtx.smallFont, vb, g.value, lbl, 12.0f, 2);
        } else {   // RK_TOGGLE
            pctl::drawToggle(dev, g.ctrl, rowBool(r));
        }
    }

    g_regions.end(dev, h, G.totalH);

    // ---- 右上：一键折叠 / 展开当前页全部分组 ----
    if (G.cardN > 1) {
        const uint64_t full = (G.cardN >= 64) ? ~0ull : ((1ull << G.cardN) - 1ull);
        const bool anyCollapsed = (st.collapsed[page] & full) != 0ull;
        const float rad = 6.0f * s * g_uiCtx.radiusScale();
        drawRoundedRect(dev, L.foldBtn,
                        col(c.tabBg, st.hoverFold ? 240.0f : 180.0f, alpha), rad);
        drawRoundedBorder(dev, L.foldBtn, col(c.inputBorder, 90.0f, alpha),
                          1.0f * s, rad);
        drawFoldIcon(dev, L.foldBtn, anyCollapsed, alpha);
    }

    // 下拉展开浮层最后画（覆盖本窗其它内容）
    g_dropdowns.renderPopups(dev, win, alpha);
}

// ============================================================
// 交互
// ============================================================
static bool click(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    const Layout L = layout(win);
    if (win.tabSel < 0 || win.tabSel >= PAGE_COUNT) win.tabSel = 0;

    // 侧栏导航
    for (int i = 0; i < PAGE_COUNT; i++) {
        if (L.navItem[i].contains(m)) { win.tabSel = i; return true; }
    }

    // 下拉（系统派发：展开/收起/选项命中/写值）
    DropdownHit hit = g_dropdowns.handlePress(win, m);
    if (hit.consumed) return true;

    if (!L.scrollR.contains(m)) {
        // 右上「全部折叠 / 展开」图标钮
        if (L.foldBtn.contains(m)) {
            Row rows[MAX_ROWS];
            const int n = buildRows(rows, st, win.tabSel);
            Geo G;
            layoutContent(win, rows, n, contentWidthFor(win),
                          L.scrollR.pos.y - scrollFor(win), G, st, win.tabSel);
            if (G.cardN <= 1) return false;
            const uint64_t full = (G.cardN >= 64) ? ~0ull : ((1ull << G.cardN) - 1ull);
            if ((st.collapsed[win.tabSel] & full) != 0ull) st.collapsed[win.tabSel] = 0ull;
            else st.collapsed[win.tabSel] = full;
            return true;
        }
        return false;
    }

    Row rows[MAX_ROWS];
    const int n = buildRows(rows, st, win.tabSel);
    Geo G;
    layoutContent(win, rows, n, contentWidthFor(win),
                  L.scrollR.pos.y - scrollFor(win), G, st, win.tabSel);

    // 卡片标题栏：点一下折叠 / 展开
    for (int i = 0; i < G.cardN; i++) {
        if (G.card[i].title != nullptr && G.card[i].head.contains(m)) {
            st.collapsed[win.tabSel] ^= (1ull << i);
            return true;
        }
    }

    for (int i = 0; i < n; i++) {
        const Row& r = rows[i];
        const RowGeom& g = G.row[i];
        if (r.kind == RK_SLIDER) {
            if (g.hit.contains(m)) {
                const float t = wctl::sliderValueAt(g.ctrl, m.x);
                const float v = r.fmin + t * (r.fmax - r.fmin);
                if (r.defer) st.pendingScale = v; else rowSetFloat(r, v);
                st.dragRow = i;
                return true;
            }
        } else if (r.kind == RK_CHECKS) {
            if (g.hit.contains(m)) {
                for (int k = 0; k < r.itemCount; ++k) {
                    const CheckSeg seg = checkStripSeg(g.ctrl, r.itemCount, k);
                    if (!seg.box.contains(m) && !seg.text.contains(m)) continue;
                    if (r.acts[k] == RA_FULLSCREEN) {
                        if (AppWindow* app = currentApp()) app->window().toggleFullscreen();
                    } else if (frameIndexOf(r.acts[k]) >= 0) {
                        // 形态切换：置脏由 AppWindow 帧边界消费（快照重启）
                        const int idx = frameIndexOf(r.acts[k]);
                        if (g_uiCtx.windowFrame != idx) {
                            g_uiCtx.windowFrame = idx;
                            g_uiCtx.windowFrameDirty = true;
                        }
                    }
                    return true;
                }
            }
        } else if (r.kind == RK_TOGGLE) {
            if (g.hit.contains(m)) {
                if (r.act == RA_FULLSCREEN) {
                    if (AppWindow* app = currentApp()) app->window().toggleFullscreen();
                } else if (r.btarget != nullptr) {
                    *r.btarget = !*r.btarget;
                }
                return true;
            }
        }
    }
    return false;
}

static void hover(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    const Layout L = layout(win);
    if (win.tabSel < 0 || win.tabSel >= PAGE_COUNT) win.tabSel = 0;

    st.hoverNav = -1;
    for (int i = 0; i < PAGE_COUNT; i++)
        if (L.navItem[i].contains(m)) { st.hoverNav = i; break; }

    st.hoverSlider = false;
    st.hoverRow = -1;
    st.hoverCheck = -1;
    st.hoverCard = -1;
    st.hoverFold = L.foldBtn.contains(m);
    if (L.scrollR.contains(m)) {
        Row rows[MAX_ROWS];
        const int n = buildRows(rows, st, win.tabSel);
        Geo G;
        layoutContent(win, rows, n, contentWidthFor(win),
                      L.scrollR.pos.y - scrollFor(win), G, st, win.tabSel);
        for (int i = 0; i < G.cardN; i++) {
            if (G.card[i].title != nullptr && G.card[i].head.contains(m)) {
                st.hoverCard = i;
                break;
            }
        }
        for (int i = 0; i < n; i++) {
            const RowGeom& g = G.row[i];
            if (rows[i].kind == RK_SLIDER && g.hit.contains(m)) st.hoverSlider = true;
            else if (rows[i].kind == RK_TOGGLE && g.hit.contains(m)) st.hoverRow = i;
            else if (rows[i].kind == RK_CHECKS && g.hit.contains(m)) {
                for (int k = 0; k < rows[i].itemCount; ++k) {
                    const CheckSeg seg = checkStripSeg(g.ctrl, rows[i].itemCount, k);
                    if (seg.box.contains(m) || seg.text.contains(m)) {
                        st.hoverCheck = k;
                        break;
                    }
                }
            }
        }
    }
    g_dropdowns.updateHover(win, m);
}

static void drag(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    if (st.dragRow < 0) return;
    const Layout L = layout(win);
    if (win.tabSel < 0 || win.tabSel >= PAGE_COUNT) win.tabSel = 0;
    Row rows[MAX_ROWS];
    const int n = buildRows(rows, st, win.tabSel);
    Geo G;
    layoutContent(win, rows, n, contentWidthFor(win),
                  L.scrollR.pos.y - scrollFor(win), G, st, win.tabSel);
    if (st.dragRow >= n) return;
    const Row& r = rows[st.dragRow];
    const RowGeom& g = G.row[st.dragRow];
    const float t = wctl::sliderValueAt(g.ctrl, m.x);
    const float value = r.fmin + t * (r.fmax - r.fmin);
    if (r.defer) st.pendingScale = value;
    else rowSetFloat(r, value);
}

static void release(WindowInstance& win, const Vec2&) {
    State& st = win.getState<State>();
    if (st.dragRow >= 0) {
        // 延迟提交的行（页面缩放）：松手才写入全局，主界面/字号等比跟随
        if (win.tabSel < 0 || win.tabSel >= PAGE_COUNT) win.tabSel = 0;
        Row rows[MAX_ROWS];
        const int n = buildRows(rows, st, win.tabSel);
        if (st.dragRow < n) {
            const Row& r = rows[st.dragRow];
            if (r.defer && r.ftarget != nullptr) *r.ftarget = st.pendingScale;
        }
    }
    st.dragRow = -1;
}

static bool wheel(WindowInstance& win, const Vec2& m, float delta) {
    // 下拉展开时滚轮滚动下拉列表；未展开则交 RegionSystem 滚内容
    return g_dropdowns.handleWheel(win, m, delta);
}

} // namespace gset

// ============================================================
// 对外接口（注册表按 handlerName 派发）
// ============================================================
void renderSettings(RenderDevice* dev, WindowInstance& win, float alpha) {
    gset::render(dev, win, alpha);
}
bool clickSettings(WindowInstance& win, const Vec2& m) {
    return gset::click(win, m);
}
void hoverSettings(WindowInstance& win, const Vec2& m) {
    gset::hover(win, m);
}
void dragSettings(WindowInstance& win, const Vec2& m) {
    gset::drag(win, m);
}
void releaseSettings(WindowInstance& win, const Vec2& m) {
    gset::release(win, m);
}
bool wheelSettings(WindowInstance& win, const Vec2& m, float delta) {
    return gset::wheel(win, m, delta);
}

} // namespace ui
