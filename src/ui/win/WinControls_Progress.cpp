#include "WinControls_Internal.h"
#include "../Theme.h"
#include "UiContext.h"
#include <algorithm>

namespace ui {
namespace wctl {

// ============================================================
// 填充型控件（滑条/进度）的「起点端圆角」单源：
//   填充从轨道左端生长，左端必须继承轨道胶囊圆角；右端随进度保持直角
//   （t=1 时两端都圆，和轨道重合）。旧版用四角同圆的渐变矩形，填充把
//   轨道左圆角盖成方角，看起来"圆角跑到右边去了"。
// ============================================================
void drawFillGradientH(RenderDevice* dev, const Rect& fillR, float trackW,
                       const Color& left, const Color& right, float rad) {
    if (fillR.size.x <= 0.5f) return;
    const bool full = fillR.size.x >= trackW - 0.5f;   // 满进度：右端也要圆
    drawCornerRadiiGradientRectH(dev, fillR, left, right,
                                 rad, full ? rad : 0.0f,
                                 full ? rad : 0.0f, rad);
}

// 同上的纯色版（无渐变开关时用）
void drawFillSolidH(RenderDevice* dev, const Rect& fillR, float trackW,
                    const Color& c, float rad) {
    if (fillR.size.x <= 0.5f) return;
    const bool full = fillR.size.x >= trackW - 0.5f;
    drawCornerRadiiRect(dev, fillR, c, rad, full ? rad : 0.0f,
                        full ? rad : 0.0f, rad);
}

void drawProgress(RenderDevice* dev, const Rect& r, float t, float alpha,
                  int roundMode, float roundVal) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    // 「特别绘制」族（内部 1..10 = 游戏ID 2..11）：统一委托，默认分支一字未动
    if (g_uiCtx.progressStyle > 0) {
        drawProgressStyled(dev, r, t, alpha, g_uiCtx.progressStyle);
        return;
    }
    ThemeColors& c = currentColors();
    // 胶囊轨道：圆角 = 高度一半（任意高度自适应）
    float trackRad = r.size.y * 0.5f;
    drawRoundedRect(dev, r,
                    Color(c.sliderGroove.r, c.sliderGroove.g, c.sliderGroove.b,
                          200.0f / 255.0f * alpha), trackRad);
    // 填充：circGrad 开 = accent→accent2 水平渐变（与环形进度同开关联动），关 = 纯 accent
    float fillW = t * r.size.x;
    if (fillW > 0.0f) {
        Rect fill(r.pos, Vec2(fillW, r.size.y));
        if (g_uiCtx.circGrad) {
            drawFillGradientH(dev, fill, r.size.x,
                Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                Color(c.accent2.r, c.accent2.g, c.accent2.b, alpha), trackRad);
        } else {
            drawFillSolidH(dev, fill, r.size.x,
                Color(c.accent.r, c.accent.g, c.accent.b, alpha), trackRad);
        }
    }
}

// ============================================================
// 条形进度「特别绘制」族（内部 1..3 = 游戏ID 2..4）
// ============================================================
// 由 wctl::drawProgress 在 g_uiCtx.progressStyle>0 时统一分发到此。
// 主题色单源、零裸色；各 case 只负责「轨道 + 填充」，
// 左上标签 / 右上百分比仍由 pctl::drawProgressBar 在外层绘制（本函数不碰文字）。
// 1=分段 2=霓虹 3=斜纹。
void drawProgressStyled(RenderDevice* dev, const Rect& r, float t, float alpha, int style) {
    if (!dev || r.size.x <= 0.0f || r.size.y <= 0.0f) return;
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float bw = g_uiCtx.borderWidth();
    Color ac (c.accent.r,  c.accent.g,  c.accent.b,  alpha);
    Color ac2(c.accent2.r, c.accent2.g, c.accent2.b, alpha);
    Color grv(c.sliderGroove.r, c.sliderGroove.g, c.sliderGroove.b, 200.0f / 255.0f * alpha);
    Color ib (c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, alpha);
    Color bg1(c.bg1.r, c.bg1.g, c.bg1.b, alpha);
    float h = r.size.y;
    float rad = h * 0.5f;               // 胶囊圆角（随高度自适应）
    float fillW = t * r.size.x;
    Rect fill(r.pos, Vec2(fillW, h));

    switch (style) {
    case 1: { // 分段：10 段块 + 段间隔，点亮段按序 accent→accent2
        const int N = 10;
        float gap = 2.0f * s;
        float sw = (r.size.x - gap * (float)(N - 1)) / (float)N;
        if (sw <= 0.0f) { drawRoundedRect(dev, r, grv, rad); break; }
        for (int i = 0; i < N; i++) {
            Rect seg(Vec2(r.pos.x + (float)i * (sw + gap), r.pos.y), Vec2(sw, h));
            float lit = t * (float)N - (float)i;      // >0 = 该段被点亮
            if (lit <= 0.0f) {
                drawRoundedRect(dev, seg, grv, 2.0f * s);
            } else {
                float k = (float)i / (float)(N - 1);   // 0..1 → accent→accent2
                Color lc(ac.r + (ac2.r - ac.r) * k, ac.g + (ac2.g - ac.g) * k,
                         ac.b + (ac2.b - ac.b) * k, alpha);
                drawRoundedRect(dev, seg, lc, 2.0f * s);
            }
        }
        break; }

    case 2: { // 霓虹：暗底轨 + 外发光 + 渐变填充 + accent 描边
        drawRoundedRect(dev, r, Color(bg1.r, bg1.g, bg1.b, 210.0f / 255.0f * alpha), rad);
        if (fillW > 0.0f) {
            drawFillGradientH(dev, fill, r.size.x, ac, ac2, rad);
            Rect g1(Vec2(r.pos.x - 1.0f * s, r.pos.y - 1.0f * s),
                    Vec2(fillW + 2.0f * s, h + 2.0f * s));
            // 外发光描边跟随填充形状：左端圆、右端直（满进度才两端圆）
            const Color glow(ac.r, ac.g, ac.b, 70.0f / 255.0f * alpha);
            if (fillW >= r.size.x - 0.5f)
                drawRoundedBorder(dev, g1, glow, bw + 1.0f * s, rad + 1.0f * s);
            else
                drawLeftRoundedBorder(dev, g1, glow, bw + 1.0f * s, rad + 1.0f * s);
            drawRoundedBorder(dev, r, Color(ac.r, ac.g, ac.b, 180.0f / 255.0f * alpha), bw, rad);
        } else {
            drawRoundedBorder(dev, r, Color(ib.r, ib.g, ib.b, 140.0f / 255.0f * alpha), bw, rad);
        }
        break; }

    case 3: { // 斜纹：轨道 + 渐变填充 + 填充体内 45° 斜线段（数学裁剪到填充矩形）
        drawRoundedRect(dev, r, grv, rad);
        if (fillW > 0.0f) {
            drawFillGradientH(dev, fill, r.size.x, ac, ac2, rad);
            float step = 8.0f * s;
            Color sl(1, 1, 1, 55.0f / 255.0f * alpha);
            float right = r.pos.x + fillW;
            for (float x0 = r.pos.x - h; x0 < right; x0 += step) {
                float x1 = x0,        y1 = r.pos.y;
                float x2 = x0 + h,    y2 = r.pos.y + h;
                float lo = (r.pos.x > x1) ? r.pos.x : x1;
                float hi = (right  < x2) ? right  : x2;
                if (hi <= lo) continue;
                float t1 = (lo - x1) / (x2 - x1);
                float t2 = (hi - x1) / (x2 - x1);
                drawLine(dev, x1 + (x2 - x1) * t1, y1 + (y2 - y1) * t1,
                         x1 + (x2 - x1) * t2, y1 + (y2 - y1) * t2, 2.0f * s, sl);
            }
        }
        break; }

    default: // 兜底 = 胶囊轨 + 通用填充（等价默认）
        drawRoundedRect(dev, r, grv, rad);
        if (fillW > 0.0f) drawRoundedRect(dev, fill, ac, rad);
        break;
    }
}

} // namespace wctl
} // namespace ui
