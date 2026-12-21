#include "WinControls_Internal.h"
#include "../Font.h"
#include "../Theme.h"
#include "UiContext.h"
#include "StyleTpl.h"
#include <algorithm>

namespace ui {
namespace wctl {

// ---- 按钮圆角单源（btnStyle：0 跟随全局 / 1 方形 / 2 圆润） ----// drawBtn / drawBtnSecondary / drawBtnAccent 三处共用，改规则只动这里
static float btnRadiusOf(const Rect& r, float zoom, int id) {
    ThemeColors& c = currentColors();
    int style = tpl::internalOf(id, g_uiCtx.btnStyle);
    float rad = c.btnRadius * g_uiCtx.scale * g_uiCtx.radiusScale() * zoom;
    if (style == 1)       rad = 0.0f;                                 // 方形（内部 1）
    else if (style == 2)  rad = std::min(r.size.x, r.size.y) * 0.5f;  // 圆润（内部 2）
    return rad;
}

// ---- 两色混合（强调按钮 hover 提亮用；t=0 取 a，t=1 取 b） ----
static Color mixColor(const Color& a, const Color& b, float t) {
    return Color(a.r + (b.r - a.r) * t,
                 a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t, a.a);
}

// ---- 强调面上的文字色：在「白」与「主题文字色」之间取对比更大的那个 ----
// 不新增色值：两者都是系统既有来源；浅色 accent（黄/青）自动落到深字，
// 深色 accent（蓝/紫）自动落到白字，任何主题都不会出现「同色压同色」
Color textOnAccent(const Color& bg, const Color& themed) {
    auto lum = [](const Color& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
    float lb = lum(bg);
    float dWhite = 1.0f - lb;
    if (dWhite < 0.0f) dWhite = -dWhite;
    float dThemed = lum(themed) - lb;
    if (dThemed < 0.0f) dThemed = -dThemed;
    return (dWhite >= dThemed) ? Color(1.0f, 1.0f, 1.0f, 1.0f) : themed;
}

void drawBtn(RenderDevice* dev, const Rect& r, const char* utf8,
              bool hover, float alpha, float px, float zoom, int id,
              const Color* tint, bool disabled, const Color* textCol,
              const Color* hoverFill, const Color* hoverText,
              bool on, const Color* selFill, const Color* selTextCol,
              const Color* hoverSelFill, const Color* hoverSelTextCol,
              int roundMode, float roundVal) {
    ThemeColors& c = currentColors();
    // zoom：沙盘等局部缩放场景传视口倍率（默认 1）；圆角/边框与矩形同比例
    float rad = btnRadiusOf(r, zoom, id);
    // 专属「圆润值/圆润模式」：设了就盖掉模板算出来的圆角（-1 = 跟随系统）
    rad = ctlRoundOf(r, rad, roundMode, roundVal);
    // 逐色派生：乘 tint + 禁用灰化 + alpha（公式在 core/Math.h shadeColor，单源）
    auto shade = [&](const Color& src) { return shadeColor(src, tint, disabled, alpha); };
    // 四态优先级：停留+开启 > 开启 > 停留 > 常态；全部缺省 = 主题（开启态用强调色渐变）
    const Color* fill = nullptr;
    if (hover && hoverSelFill && on)  fill = hoverSelFill;
    else if (on && selFill)           fill = selFill;
    else if (hover && hoverFill)      fill = hoverFill;
    // 文字：同一条优先级（停留+开启 > 开启 > 停留 > 常态）
    const Color* tcol = nullptr;
    if (hover && hoverSelTextCol && on) tcol = hoverSelTextCol;
    else if (on && selTextCol)          tcol = selTextCol;
    else if (hover && hoverText)        tcol = hoverText;
    else if (textCol)                   tcol = textCol;
    if (fill) {
        // 专属底色：实色一块 + 描边（强调色描边保证边界，不掺别的颜色）
        drawRoundedRect(dev, r, shadeColor(Color(fill->r, fill->g, fill->b, alpha), tint,
                                           disabled, 1.0f), rad);
        drawRoundedBorder(dev, r, Color(c.accent.r, c.accent.g, c.accent.b,
                                        200.0f / 255.0f * alpha),
                          g_uiCtx.borderWidth() * zoom, rad);
    } else if (on) {
        // 开启态默认跟随系统 = 强调色渐变（和 drawBtnAccent 同一口径，不新造色）
        Color top = hover ? mixColor(c.accent, c.btnText, 0.12f) : c.accent;
        Color bot = hover ? mixColor(c.accent2, c.btnText, 0.12f) : c.accent2;
        drawRoundedGradientRect(dev, r, shade(top), shade(bot), rad);
        drawRoundedBorder(dev, r, shade(c.accent), g_uiCtx.borderWidth() * zoom, rad);
    } else {
        // 垂直渐变底（参考 FillGradientRoundedRect：btnBg1→btnBg2 / hover btnHover1→btnHover2）
        const Color& c1 = hover ? c.btnHover1 : c.btnBg1;
        const Color& c2 = hover ? c.btnHover2 : c.btnBg2;
        drawRoundedGradientRect(dev, r, shade(c1), shade(c2), rad);
        // 边框（参考 BorderWidth()：厚度驱动线宽；沙盘 zoom 同比例）
        const Color& bc = hover ? c.btnHoverBorder : c.btnBorder;
        drawRoundedBorder(dev, r, shade(bc), g_uiCtx.borderWidth() * zoom, rad);
    }
    // 文字：四态色 → 专属常态色 → 主题（开启态默认用 textOnAccent 的对比色）
    Color tc;
    if (tcol) tc = Color(tcol->r, tcol->g, tcol->b, alpha);
    else if (on && !fill) {
        const Color mid = mixColor(c.accent, c.accent2, 0.5f);
        tc = textOnAccent(mid, c.btnText);
        tc.a = alpha;
    } else tc = shade(c.btnText);
    if (px > 0.0f) {
        drawTextScaled(dev, g_uiCtx.font, utf8, r, tc, px, 1);
    } else {
        drawTextCenterAt(dev, g_uiCtx.font, utf8, r, tc);
    }
}

void drawBtnAccent(RenderDevice* dev, const Rect& r, const char* utf8,
                   bool hover, float alpha, float px) {
    ThemeColors& c = currentColors();
    float rad = btnRadiusOf(r, 1.0f, 0);
    // 底：accent→accent2 垂直渐变；hover 向 btnText 提亮 12%（不引入新色值）
    Color top = hover ? mixColor(c.accent, c.btnText, 0.12f) : c.accent;
    Color bot = hover ? mixColor(c.accent2, c.btnText, 0.12f) : c.accent2;
    drawRoundedGradientRect(dev, r,
                            Color(top.r, top.g, top.b, alpha),
                            Color(bot.r, bot.g, bot.b, alpha), rad);
    drawRoundedBorder(dev, r, Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                      g_uiCtx.borderWidth(), rad);
    // 文字：在与底色对比更大的那个「白 / 主题文字色」上落字
    Color tc = textOnAccent(mixColor(top, bot, 0.5f), c.btnText);
    tc.a = alpha;
    if (px > 0.0f) {
        drawTextScaled(dev, g_uiCtx.font, utf8, r, tc, px, 1);
    } else {
        drawTextCenterAt(dev, g_uiCtx.font, utf8, r, tc);
    }
}

void drawBtnSecondary(RenderDevice* dev, const Rect& r, const char* utf8,
                      bool hover, float alpha, float px, int id) {
    ThemeColors& c = currentColors();
    float rad = btnRadiusOf(r, 1.0f, id);
    // 底：inputBg@220（参考 L1057：SolidBrush cancelBg(inputBg, 220*a)）
    drawRoundedRect(dev, r,
                    Color(c.inputBg.r, c.inputBg.g, c.inputBg.b,
                          220.0f / 255.0f * alpha), rad);
    // 边框：hover accent@180 / 普通 inputBorder@120（参考 L1059）
    Color bc = hover
        ? Color(c.accent.r, c.accent.g, c.accent.b, 180.0f / 255.0f * alpha)
        : Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                120.0f / 255.0f * alpha);
    drawRoundedBorder(dev, r, bc, g_uiCtx.borderWidth(), rad);
    // 文字：hover accent / 普通 text（参考 L1061）
    Color tc = hover
        ? Color(c.accent.r, c.accent.g, c.accent.b, alpha)
        : Color(c.text.r, c.text.g, c.text.b, alpha);
    if (px > 0.0f) drawTextScaled(dev, g_uiCtx.font, utf8, r, tc, px, 1);
    else           drawTextCenterAt(dev, g_uiCtx.font, utf8, r, tc);
}

// ============================================================
// 关闭按钮（窗口标题栏 + 页面账号面板统一单源）
// ============================================================
void drawCloseBtn(RenderDevice* dev, const Rect& r, bool hover, float alpha) {
    ThemeColors& c = currentColors();
    Color bg = hover
        ? Color(0xFF / 255.0f, 0x6B / 255.0f, 0x6B / 255.0f, alpha)  // 参考红 0xFF6B6B
        : Color(c.tabText.r, c.tabText.g, c.tabText.b, 120.0f / 255.0f * alpha);
    drawRoundedRect(dev, r, bg, 4.0f * g_uiCtx.scale);
    Color white(1, 1, 1, alpha);
    // 图案改用本地 png（assets/images/ui/ui_window/close.png）；图缺失才退回矢量 X
    if (drawGlyphPng(dev, "close", r, alpha, white, 0.58f)) return;
    float inset = r.size.x * 0.30f;
    float cx = r.pos.x + r.size.x * 0.5f, cy = r.pos.y + r.size.y * 0.5f;
    float lw = r.size.x * 0.10f;
    drawLine(dev, cx - inset, cy - inset, cx + inset, cy + inset, lw, white);
    drawLine(dev, cx - inset, cy + inset, cx + inset, cy - inset, lw, white);
}

} // namespace wctl
} // namespace ui
