// 开发者工具·设置（布局组件）
//
// 用户口径（2026-11-21）：
//   「这个设置是这套开发者工具的设置，不是全局设置」
//   「你看得到中间 3 区域吗（分割区域），UI 绘制到这里面，不是打开新悬浮窗」
//   → 设置不是独立窗：它画在模组页右侧那块内容区里（道具栏同一块地），
//     本文件只提供「给一个矩形就把设置画进去」的组件，谁调用谁负责定位。
//   左选项：页面风格 / 智能体；页面风格页暂时只预览「已满意的那套 UI」；本版只做布局。
//
// 本文件不再注册窗口处理器：dev_setting 窗口配置保留但不再被打开，
// 真正的入口是模组页【+】浮窗里的「设置」→ 模组页进入设置模式。
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowButtons.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include "SliderSystem.h"
#include "ImageSystem.h"
#include "UiContext.h"
#include "../Element.h"
#include "../Theme.h"
#include <algorithm>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace devset {

// ============================================================
// 左栏选项
// ============================================================
enum Page { PAGE_STYLE = 0, PAGE_AGENT = 1, PAGE_COUNT = 2 };

inline const char* pageLabel(int i) {
    static const char* kNames[PAGE_COUNT] = { u8"页面风格", u8"智能体" };
    return (i >= 0 && i < PAGE_COUNT) ? kNames[i] : "";
}

// ============================================================
// 几何（逻辑像素；运行时 × g_uiCtx.scale）
// ============================================================
constexpr float kPad        = 6.0f;    // 内容区内边距（收小，省出上下空间）
constexpr float kNavW       = 156.0f;  // 左导航宽
constexpr float kNavPad     = 8.0f;    // 选项左右缩进
constexpr float kNavTitleH  = 26.0f;   // 导航顶部标题带（压扁，往上抬）
constexpr float kRowH       = 38.0f;   // 单个选项行高
constexpr float kRowGap     = 4.0f;
constexpr float kContentGap = 12.0f;   // 导航 → 内容
constexpr float kHeadH      = 26.0f;   // 内容区标题带（压扁，给下面多留空间）
constexpr float kNavRadius  = 8.0f;
constexpr float kCardRadius = 10.0f;
constexpr float kTitlePx    = 15.0f;
constexpr float kRowPx      = 13.0f;
constexpr float kHintPx     = 11.0f;

constexpr float kSelFillA   = 0.10f;
constexpr float kHoverFillA = 0.06f;
constexpr float kCardFillA  = 0.04f;
constexpr float kCardEdgeA  = 0.12f;

// ---- 选项行（一个包裹里一行一个选项，行高固定；右侧是「可更换」的控件）----
constexpr int   kOptCount  = 3;
constexpr float kOptRowH   = 24.0f;    // 单行高（再压：滑条槽 16 + 上下留 4）
constexpr float kOptPadX   = 14.0f;    // 包裹内左右内边距
constexpr float kOptPadY   = 4.0f;     // 包裹内上下内边距（再压）
constexpr float kOptCtrlW  = 96.0f;    // 右侧控件宽
constexpr float kOptCtrlH  = 24.0f;    // 右侧控件高
constexpr float kOptGapY   = 12.0f;    // 分节标题（切割线）→ 包裹的间距（紧凑）

struct PanelLayout {
    Rect nav;
    Rect navTitle;
    Rect row[PAGE_COUNT];
    Rect content;
    Rect head;
    Rect body;
    Rect divider;
    Rect card;                  // 第一个包裹（选项）
    Rect optRow[kOptCount];     // 每个选项整行（命中用）
    Rect optCtrl[kOptCount];    // 行内右侧控件
    Rect optSlide;              // 「透明度」滑条槽（页面风格页唯一可调项，渲染/命中同源）
    Rect optValue;              // 滑条右侧百分比数字
    Rect optSwatch;             // 「背景色 / UI 色」右侧色块（两行同一列位，按行算可见区域）
    Rect card2;                 // 第二个包裹（预览）
};

// 选项值（只做布局观察：点一下换下一个值）
struct OptState {
    bool showPreview = true;   // 行1：是否显示预览包裹
    int  density     = 0;      // 行2：排列密度 0默认 1紧凑 2宽松
    int  size        = 1;      // 行3：控件尺寸 0小 1中 2大
};

inline OptState& optState() { static OptState s; return s; }
// 给一块矩形 → 整套设置布局（渲染与命中同源）
inline PanelLayout panelLayout(const Rect& area) {
    const float s = g_uiCtx.scale;
    PanelLayout L;
    // 三块分割区域里各放一份时，区域可能只有屏宽的 1/3：
    // 导航宽取「156×scale」与「区域宽 40%」的较小值，保证右边内容还有地方。
    const float navW = std::min(kNavW * s, area.size.x * 0.40f);
    L.nav = Rect(Vec2(area.pos.x + kPad * s, area.pos.y + kPad * s),
                 Vec2(navW, std::max(0.0f, area.size.y - 2.0f * kPad * s)));
    L.navTitle = Rect(Vec2(L.nav.pos.x + 14.0f * s, L.nav.pos.y + 8.0f * s),
                      Vec2(std::max(0.0f, L.nav.size.x - 28.0f * s), 20.0f * s));
    for (int i = 0; i < PAGE_COUNT; i++) {
        L.row[i] = Rect(Vec2(L.nav.pos.x + kNavPad * s,
                             L.nav.pos.y + kNavTitleH * s + (float)i * kRowH * s),
                        Vec2(std::max(0.0f, L.nav.size.x - 2.0f * kNavPad * s),
                             kRowH * s - kRowGap * s));
    }
    const float cx = L.nav.pos.x + L.nav.size.x + kContentGap * s;
    L.content = Rect(Vec2(cx, area.pos.y + kPad * s),
                     Vec2(std::max(0.0f, area.pos.x + area.size.x - kPad * s - cx),
                          std::max(0.0f, area.size.y - 2.0f * kPad * s)));
    L.head = Rect(Vec2(L.content.pos.x, L.content.pos.y),
                  Vec2(L.content.size.x, kHeadH * s));
    L.body = Rect(Vec2(L.content.pos.x, L.content.pos.y + kHeadH * s),
                  Vec2(L.content.size.x, std::max(0.0f, L.content.size.y - kHeadH * s)));
    L.divider = Rect(Vec2(L.nav.pos.x + L.nav.size.x + kContentGap * 0.5f * s, L.nav.pos.y),
                     Vec2(1.0f * s, L.nav.size.y));

    // 第一个包裹：标题带下方，3 行（透明度 / 背景色 / UI 色）+ 上下内边距
    const float cardTop = L.body.pos.y + kOptGapY * s;
    const float avail = std::max(0.0f, L.body.pos.y + L.body.size.y - cardTop);
    const float cardH = std::min(avail, (float)kOptCount * kOptRowH * s + 2.0f * kOptPadY * s);
    L.card = Rect(Vec2(L.body.pos.x, cardTop), Vec2(L.body.size.x, cardH));
    for (int i = 0; i < kOptCount; i++) {
        L.optRow[i] = Rect(Vec2(L.card.pos.x, L.card.pos.y + kOptPadY * s + (float)i * kOptRowH * s),
                           Vec2(L.card.size.x, kOptRowH * s));
        L.optCtrl[i] = Rect(Vec2(L.card.pos.x + L.card.size.x - kOptPadX * s - kOptCtrlW * s,
                                 L.optRow[i].pos.y + (kOptRowH * s - kOptCtrlH * s) * 0.5f),
                            Vec2(kOptCtrlW * s, kOptCtrlH * s));
    }
    // 色块：右侧固定 20×20 的方块（两行共用同一列位）
    const float sw = 20.0f * s;
    L.optSwatch = Rect(Vec2(L.card.pos.x + L.card.size.x - kOptPadX * s - sw,
                            L.optRow[1].pos.y + (L.optRow[1].size.y - sw) * 0.5f),
                       Vec2(sw, sw));
    // 第二个包裹：第一个包裹下方（预览用），吃掉剩余高度
    const float c2Top = L.card.pos.y + L.card.size.y + 26.0f * s;
    L.card2 = Rect(Vec2(L.body.pos.x, c2Top),
                   Vec2(L.body.size.x, std::max(0.0f, L.body.pos.y + L.body.size.y - c2Top)));

    // 「透明度」那一行：标签固定 56×s，右边 40×s 放百分比，中间全部给滑条（不再留大空隙）
    {
        const Rect row = L.optRow[0];
        const float padX = kOptPadX * s;
        const float valW = 40.0f * s;
        const float labelW = 56.0f * s;
        const float gx = row.pos.x + padX + labelW + 8.0f * s;
        const float gw = std::max(24.0f * s,
                                  row.size.x - padX * 2.0f - labelW - 8.0f * s - valW - 8.0f * s);
        L.optValue = Rect(Vec2(row.pos.x + row.size.x - padX - valW, row.pos.y),
                          Vec2(std::max(0.0f, valW), row.size.y));
        L.optSlide = Rect(Vec2(gx, row.pos.y + (row.size.y - 16.0f * s) * 0.5f),
                          Vec2(gw, 16.0f * s));
    }
    return L;
}

// 色块按行取位（x/尺寸取 PanelLayout 那列，y 按第 rowIdx 行垂直居中）
inline Rect swatchRect(const PanelLayout& L, int rowIdx) {
    const float sw = L.optSwatch.size.x;
    const Rect row = L.optRow[rowIdx];
    return Rect(Vec2(L.optSwatch.pos.x, row.pos.y + (row.size.y - sw) * 0.5f), L.optSwatch.size);
}

// ---- 导航行前的图标（PNG 单源）：0=页面风格 1=智能体 ----
// 用户口径（2026-11-22）：「代码画的太丑」→ 不再自绘，走 assets/images/ui。
inline void drawNavIcon(RenderDevice* dev, int kind, const Rect& box, const Color& c) {
    const char* p = (kind == 0) ? UI_ICON("palette.png")
                                : UI_ICON("robot.png");
    const ImageTex& tex = g_images.load(dev, p, 128);
    if (!tex.ok()) return;
    const float side = std::min(box.size.x, box.size.y);
    const Rect dst(Vec2(box.pos.x + (box.size.x - side) * 0.5f,
                        box.pos.y + (box.size.y - side) * 0.5f), Vec2(side, side));
    g_images.draw(dev, tex, dst, c.a, Color(c.r, c.g, c.b, 1.0f));
}

// ---- 行内控件（三种，都点一下换值）----
// 1) 开关：胶囊轨道 + 圆钮
// 2) 下拉：圆角框 + 文字 + 右侧小三角
inline void drawOptSelect(RenderDevice* dev, const Rect& r, const char* txt,
                          const Color& fg, float alpha) {
    const float s = g_uiCtx.scale;
    drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b, 0.06f * alpha), 6.0f * s);
    drawRoundedBorder(dev, r, Color(fg.r, fg.g, fg.b, 0.16f * alpha), 1.0f * s, 6.0f * s);
    const float ar = 5.0f * s;   // 三角半宽
    const float ax = r.pos.x + r.size.x - 14.0f * s;
    const float ay = r.pos.y + r.size.y * 0.54f;
    drawLine(dev, ax - ar, ay - ar * 0.4f, ax, ay + ar * 0.6f, 1.0f * s,
             Color(fg.r, fg.g, fg.b, 0.55f * alpha));
    drawLine(dev, ax + ar, ay - ar * 0.4f, ax, ay + ar * 0.6f, 1.0f * s,
             Color(fg.r, fg.g, fg.b, 0.55f * alpha));
    wctl::drawTextScaled(dev, g_uiCtx.font, txt,
                         Rect(r.pos.x + 10.0f * s, r.pos.y,
                              std::max(0.0f, r.size.x - 34.0f * s), r.size.y),
                         Color(fg.r, fg.g, fg.b, 0.85f * alpha), 12.0f, 0);
}

// 3) 分段：三格，选中那格提亮
inline void drawOptSeg(RenderDevice* dev, const Rect& r,
                       const char* const* labels, int count, int sel,
                       const Color& fg, float alpha) {
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const float gap = 2.0f * s;
    const float w = (r.size.x - gap * (float)(count - 1)) / (float)count;
    for (int i = 0; i < count; i++) {
        const Rect seg(Vec2(r.pos.x + (float)i * (w + gap), r.pos.y), Vec2(w, r.size.y));
        const bool on = (i == sel);
        drawRoundedRect(dev, seg,
                        on ? Color(c.accent.r, c.accent.g, c.accent.b, 0.30f * alpha)
                           : Color(fg.r, fg.g, fg.b, 0.06f * alpha),
                        5.0f * s);
        drawRoundedBorder(dev, seg,
                          Color(fg.r, fg.g, fg.b, (on ? 0.34f : 0.12f) * alpha), 1.0f * s, 5.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, labels[i], seg,
                             Color(fg.r, fg.g, fg.b, (on ? 0.95f : 0.60f) * alpha), 11.0f, 1);
    }
}

// ---- 页面风格·预览：把"已满意的那套 UI"画成示意图 ----
}  // namespace devset

// ============================================================
// 对外接口：给一块矩形，把「开发者工具设置」画进去 / 命中
// 调用方：模组页右侧内容区（模组页设置模式）。本组件不铺自己的底板，
// 底板由调用方那块圆角包裹负责。
// ============================================================
void renderDevSettingPanel(RenderDevice* dev, WindowInstance& win, const Rect& area,
                           int page, int hoverTab, float alpha, int slot) {
    using namespace devset;
    if (!dev || area.size.x < 2.0f || area.size.y < 2.0f) return;
    const float s = g_uiCtx.scale;
    const Color fg = modPageFgColor();   // UI 色单源（设置页色块可调，默认白）

    // ---- 内容区不再套圆润包裹（用户口径：省空间，改用切割线）----
    // 结构：顶部一条切线 → 标题带 → 标题下一条切割线 → 下面就是裸区域（无包裹）
    drawRect(dev, Rect(Vec2(area.pos.x, area.pos.y + 2.0f * s),
                       Vec2(area.size.x, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.12f * alpha));

    const PanelLayout L = panelLayout(area);

    // ---- 左导航 ----
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"开发者工具",
                         L.navTitle, Color(fg.r, fg.g, fg.b, 0.62f * alpha), kHintPx, 0);

    for (int i = 0; i < PAGE_COUNT; i++) {
        const Rect r = L.row[i];
        const bool sel = (page == i);
        const bool hov = (hoverTab == i);
        if (sel || hov)
            drawRoundedRect(dev, r,
                            Color(fg.r, fg.g, fg.b, (sel ? kSelFillA : kHoverFillA) * alpha),
                            kNavRadius * s);
        if (sel) {
            const ThemeColors& c = currentColors();
            drawRect(dev, Rect(r.pos.x + 2.0f * s, r.pos.y + 8.0f * s,
                               2.0f * s, r.size.y - 16.0f * s),
                     Color(c.accent.r, c.accent.g, c.accent.b, 0.90f * alpha));
        }
        const Rect icon(r.pos.x + 10.0f * s, r.pos.y + r.size.y * 0.5f - 8.0f * s,
                        16.0f * s, 16.0f * s);
        drawNavIcon(dev, i, icon, Color(fg.r, fg.g, fg.b, (sel ? 0.92f : 0.55f) * alpha));
        wctl::drawTextScaled(dev, g_uiCtx.font, pageLabel(i),
                             Rect(icon.pos.x + icon.size.x + 10.0f * s, r.pos.y,
                                  std::max(0.0f, r.pos.x + r.size.x -
                                           (icon.pos.x + icon.size.x + 16.0f * s)),
                                  r.size.y),
                             Color(fg.r, fg.g, fg.b, (sel ? 0.92f : 0.62f) * alpha),
                             kRowPx, 0);
    }

    drawRect(dev, L.divider, Color(fg.r, fg.g, fg.b, 0.10f * alpha));

    // ---- 右内容标题 ----
    // 标题带压到 26 后，文字再往下让 3×scale，视觉上正落在标题带中间（用户口径：向下一点点居中）
    const float titleY = L.head.pos.y + L.head.size.y * 0.5f - 13.0f * s + 3.0f * s;
    wctl::drawTextScaled(dev, g_uiCtx.font, pageLabel(page),
                         Rect(L.head.pos.x + 4.0f * s, titleY,
                              std::max(0.0f, L.head.size.x - 100.0f * s), 26.0f * s),
                         Color(fg.r, fg.g, fg.b, 0.95f * alpha), kTitlePx, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"开发者工具设置",
                         Rect(L.head.pos.x + 4.0f * s, titleY + 3.0f * s,
                              std::max(0.0f, L.head.size.x - 8.0f * s), 20.0f * s),
                         Color(fg.r, fg.g, fg.b, 0.40f * alpha), kHintPx, 2);
    drawRect(dev, Rect(L.body.pos.x, L.body.pos.y - 1.0f * s, L.body.size.x, 1.0f * s),
             Color(fg.r, fg.g, fg.b, 0.10f * alpha));

    // ---- 右内容主体 ----
    // 「页面风格」页：一个标题 → 一个包裹，包裹里三行：透明度 / 背景色 / UI 色。
    // 透明度驱动开发者工具底的 alpha；两个色块调底色与前景色（走系统调色板）。
    if (page == PAGE_STYLE) {
        drawRoundedRect(dev, L.card, Color(1.0f, 1.0f, 1.0f, kCardFillA * alpha), kCardRadius * s);
        drawRoundedBorder(dev, L.card, Color(fg.r, fg.g, fg.b, kCardEdgeA * alpha),
                          1.0f * s, kCardRadius * s);

        static const char* kLabels[3] = { u8"透明度", u8"背景色", u8"UI 色" };
        for (int i = 0; i < kOptCount; i++) {
            const Rect row = L.optRow[i];
            if (i + 1 < kOptCount)
                drawRect(dev, Rect(Vec2(row.pos.x + kOptPadX * s,
                                        row.pos.y + row.size.y - 0.5f * s),
                                   Vec2(std::max(0.0f, row.size.x - 2.0f * kOptPadX * s), 1.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.06f * alpha));
            wctl::drawTextScaled(dev, g_uiCtx.font, kLabels[i],
                                 Rect(Vec2(row.pos.x + kOptPadX * s, row.pos.y),
                                      Vec2(56.0f * s, row.size.y)),
                                 Color(fg.r, fg.g, fg.b, 0.78f * alpha), kRowPx, 0);
        }

        // 行 1：透明度滑条 + 百分比（滑条交给系统 g_sliders，本模块只声明）
        char slideId[32];
        snprintf(slideId, sizeof(slideId), "dev_box_alpha#%d", slot);
        SliderRequest sreq;
        sreq.groove = L.optSlide;
        sreq.value = modPageBoxAlpha();
        sreq.target = modPageBoxAlphaPtr();
        sreq.id = slideId;
        sreq.style = 5;      // 圆润风格：细轨道 + 圆手柄（不跟全局主题，设置页固定这套）
        const SliderHandle sh = g_sliders.draw(dev, win, sreq, alpha);

        char buf[24];
        snprintf(buf, sizeof(buf), "%.0f%%", sh.t * 100.0f);
        wctl::drawTextScaled(dev, g_uiCtx.font, buf, L.optValue,
                             Color(fg.r, fg.g, fg.b, 0.72f * alpha), kHintPx, 2);

        // 行 2/3：色块 + 十六进制文字（点色块开系统调色板）
        struct RowColor { Color col; Color* tgt; };
        RowColor rows[2] = {
            { *modPageBoxColorPtr(), modPageBoxColorPtr() },
            { *modPageFgColorPtr(),  modPageFgColorPtr() },
        };
        for (int k = 0; k < 2; k++) {
            const Rect swatch = swatchRect(L, k + 1);
            char hex[16];
            snprintf(hex, sizeof(hex), "#%02X%02X%02X",
                     (int)(std::min(1.0f, std::max(0.0f, rows[k].col.r)) * 255.0f + 0.5f),
                     (int)(std::min(1.0f, std::max(0.0f, rows[k].col.g)) * 255.0f + 0.5f),
                     (int)(std::min(1.0f, std::max(0.0f, rows[k].col.b)) * 255.0f + 0.5f));
            wctl::drawTextScaled(dev, g_uiCtx.font, hex,
                                 Rect(Vec2(swatch.pos.x - 76.0f * s, swatch.pos.y),
                                      Vec2(68.0f * s, swatch.size.y)),
                                 Color(fg.r, fg.g, fg.b, 0.62f * alpha), kHintPx, 2);
            // 色块本体：填该色 + 描边（半透底时描边提亮，保证看得见位置）
            drawRoundedRect(dev, swatch, Color(rows[k].col.r, rows[k].col.g, rows[k].col.b,
                                               (rows[k].col.a > 0.0f ? rows[k].col.a : 1.0f) * alpha),
                            4.0f * s);
            drawRoundedBorder(dev, swatch, Color(fg.r, fg.g, fg.b, 0.30f * alpha), 1.0f * s, 4.0f * s);
        }
    }
}

bool clickDevSettingPanel(const Rect& area, const Vec2& m, int& page) {
    using namespace devset;
    const PanelLayout L = panelLayout(area);
    for (int i = 0; i < PAGE_COUNT; i++) {
        if (!L.row[i].contains(m)) continue;
        page = i;
        return true;
    }
    // 两个色块：开系统调色板（目标指针交给引擎，取色后自动写回单源）
    if (page == PAGE_STYLE) {
        for (int k = 0; k < 2; k++) {
            if (!swatchRect(L, k + 1).contains(m)) continue;
            Color* tgt = (k == 0) ? modPageBoxColorPtr() : modPageFgColorPtr();
            if (!tgt) return true;
            BindColorPickerCustom(tgt);
            WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
            if (mp) SetColorPickerSpawnNear(mp->id);
            g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
            return true;
        }
    }
    return false;      // 内容区控件（滑条等）由各系统自己吃点击
}

void hoverDevSettingPanel(const Rect& area, const Vec2& m, int& hoverTab) {
    using namespace devset;
    const PanelLayout L = panelLayout(area);
    hoverTab = -1;
    for (int i = 0; i < PAGE_COUNT; i++)
        if (L.row[i].contains(m)) { hoverTab = i; break; }
}

}  // namespace ui
