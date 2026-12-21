// AI生成
// ============================================================
// 主界面页面共享控件库实现（画法 1:1 迁移自原 MainUI.cpp，零视觉变更）
// 对照行号均指重写前的 MainUI.cpp
// ============================================================
#include "PageControls.h"
#include "core/Math.h"   // kPi / kDegToRad 单源
#include "../Theme.h"
#include "../win/UiContext.h"
#include "../win/WinControls.h"
#include <cmath>
#include <cstdio>

namespace ui {

namespace pctl {

// ---------------- 文本排版（原 MainUI L169-190 迁出） ----------------

void drawTextCentered(RenderDevice* dev, Font* f, const char* utf8,
                      const Rect& r, const Color& c) {
    if (!f || !f->isReady() || !utf8) return;
    float sc = wctl::uiTextFit(f, utf8, 1.0f, r.size.y);   // 系统兜底：超界自动缩小
    float tw = f->measureText(utf8) * sc;
    float th = f->scaledLineHeight() * sc;
    Vec2 pos = {r.pos.x + (r.size.x - tw) * 0.5f, r.pos.y + (r.size.y - th) * 0.5f};
    drawText(dev, f, utf8, pos, c, sc);
}

void drawTextLeft(RenderDevice* dev, Font* f, const char* utf8,
                  const Rect& r, const Color& c) {
    if (!f || !f->isReady() || !utf8) return;
    float sc = wctl::uiTextFit(f, utf8, 1.0f, r.size.y);   // 系统兜底：超界自动缩小
    float th = f->scaledLineHeight() * sc;
    Vec2 pos = {r.pos.x, r.pos.y + (r.size.y - th) * 0.5f};
    drawText(dev, f, utf8, pos, c, sc);
}

void drawTextRight(RenderDevice* dev, Font* f, const char* utf8,
                   const Rect& r, const Color& c) {
    if (!f || !f->isReady() || !utf8) return;
    float sc = wctl::uiTextFit(f, utf8, 1.0f, r.size.y);   // 系统兜底：超界自动缩小
    float tw = f->measureText(utf8) * sc;
    float th = f->scaledLineHeight() * sc;
    Vec2 pos = {r.pos.x + r.size.x - tw, r.pos.y + (r.size.y - th) * 0.5f};
    drawText(dev, f, utf8, pos, c, sc);
}

// UTF-8 编码追加已并入 TextInputSystem（输入框系统单源实现，本库不再提供）

// ---------------- tab 项（原 drawTabBar L203-226） ----------------

void drawTabItem(RenderDevice* dev, const Rect& r, const char* utf8,
                 int state, Font* f) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float topRadius = 10.0f * s * g_uiCtx.radiusScale();
    float bw = g_uiCtx.borderWidth();

    if (state == STATE_ACTIVE) {
        // 选中：顶部圆角渐变底 + accent 边框 + 高亮文字
        if (c.antialias) {
            drawTopRoundedGradientRect(dev, r, c.tabSelBg, c.accent2, topRadius);
        } else {
            drawTopRoundedRect(dev, r, c.tabSelBg, topRadius);
        }
        drawTopRoundedBorder(dev, r, c.accent, bw, topRadius);
        drawTextCentered(dev, f, utf8, r, c.tabSelText);
    } else if (state == STATE_HOVER) {
        // 悬停：实底提亮 + 分组边框
        Color hoverBg = Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 240.0f / 255.0f);
        drawTopRoundedRect(dev, r, hoverBg, topRadius);
        drawTopRoundedBorder(dev, r,
            Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 160.0f / 255.0f),
            bw, topRadius);
        drawTextCentered(dev, f, utf8, r, c.tabText);
    } else {
        // 普通：半透明底 + 淡边框 + 淡文字
        Color bgAlpha = Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 180.0f / 255.0f);
        drawTopRoundedRect(dev, r, bgAlpha, topRadius);
        drawTopRoundedBorder(dev, r,
            Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 80.0f / 255.0f),
            bw, topRadius);
        Color textAlpha = Color(c.tabText.r, c.tabText.g, c.tabText.b, 160.0f / 255.0f);
        drawTextCentered(dev, f, utf8, r, textAlpha);
    }
}

// ---------------- 侧栏项（原 drawSidePanel L244-262） ----------------

void drawSideItem(RenderDevice* dev, const Rect& r, const char* utf8,
                  int state, Font* f) {
    ThemeColors& c = currentColors();
    // 胶囊圆角 = 高度一半 × 圆润系数
    float pillRadius = r.size.y * 0.5f * g_uiCtx.radiusScale();

    if (state == STATE_ACTIVE) {
        // 选中：accent→accent2 渐变胶囊
        if (c.antialias) {
            drawRoundedGradientRect(dev, r, c.accent, c.accent2, pillRadius);
        } else {
            drawRoundedRect(dev, r, c.accent, pillRadius);
        }
        drawTextCentered(dev, f, utf8, r, c.btnText);
    } else if (state == STATE_HOVER) {
        // 悬停：菜单选中色半透明底
        Color hoverBg = Color(c.menuSelBg.r, c.menuSelBg.g, c.menuSelBg.b, 160.0f / 255.0f);
        drawRoundedRect(dev, r, hoverBg, pillRadius);
        drawTextCentered(dev, f, utf8, r, c.text);
    } else {
        Color textAlpha = Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f);
        drawTextCentered(dev, f, utf8, r, textAlpha);
    }
}

// ---------------- 分段按钮项（原 drawSegmented L447-460） ----------------

void drawSegItem(RenderDevice* dev, const Rect& r, const char* utf8,
                 int state, Font* f) {
    ThemeColors& c = currentColors();

    if (state == STATE_ACTIVE) {
        drawRoundedGradientRect(dev, r, c.accent, c.accent2, r.size.y * 0.5f);
        drawTextCentered(dev, f, utf8, r, c.btnText);
    } else if (state == STATE_HOVER) {
        Color hoverBg = Color(c.menuSelBg.r, c.menuSelBg.g, c.menuSelBg.b, 130.0f / 255.0f);
        drawRoundedRect(dev, r, hoverBg, r.size.y * 0.5f);
        drawTextCentered(dev, f, utf8, r, c.text);
    } else {
        Color textAlpha = Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f);
        drawTextCentered(dev, f, utf8, r, textAlpha);
    }
}

// ---------------- 输入框底（原 L295-306 边框三态） ----------------


// ---------------- 步进器（转发到 wctl::drawStepper 唯一实现） ----------------
// 文字基准传 1.0f（主界面历史观感）；画法只有一份，禁止两处各写一遍。

void drawStepper(RenderDevice* dev, const Rect& minus, const Rect& val,
                 const Rect& plus, const char* valText,
                 bool hoverMinus, bool hoverPlus, Font* f, Font* bigF,
                 bool valFocused, bool valCaretOn, int valCaretByte, bool valHover) {
    wctl::drawStepper(dev, minus, val, plus, valText, hoverMinus, hoverPlus,
                      f, bigF, valFocused, valCaretOn, valCaretByte, valHover,
                      1.0f);
}

// ---------------- 选项切换器（转发到 wctl::drawOptionSwitch 唯一实现） ----------------
void drawOptionSwitch(RenderDevice* dev, const Rect& left, const Rect& val,
                      const Rect& right, const char* optionText,
                      bool hoverLeft, bool hoverRight, Font* f, Font* bigF) {
    wctl::drawOptionSwitch(dev, left, val, right, optionText, hoverLeft, hoverRight,
                           f, bigF, 1.0f);
}

// ---------------- 聚焦光晕（原 L492-495） ----------------

void drawFocusGlow(RenderDevice* dev, const Rect& r,
                   float glowA, float ringA, float ringW, float radius) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    // 外扩 4px 光晕底
    Rect glowRect = Rect(Vec2(r.pos.x - 4.0f * s, r.pos.y - 4.0f * s),
                         Vec2(r.size.x + 8.0f * s, r.size.y + 8.0f * s));
    drawRoundedRect(dev, glowRect,
                    Color(c.accent.r, c.accent.g, c.accent.b, glowA), radius + 4.0f * s);
    // 外扩 3px 描边环
    Rect ringRect = Rect(Vec2(r.pos.x - 3.0f * s, r.pos.y - 3.0f * s),
                         Vec2(r.size.x + 6.0f * s, r.size.y + 6.0f * s));
    drawRoundedBorder(dev, ringRect,
                      Color(c.accent.r, c.accent.g, c.accent.b, ringA), ringW, radius + 3.0f * s);
}

// ---------------- 渐变弧（原 static L554-571） ----------------

void drawGradientArc(RenderDevice* dev, float cx, float cy, float radius,
                     float penW, float startAngleDeg, float sweepDeg,
                     const Color& c1, const Color& c2) {
    if (!dev || sweepDeg <= 0.01f) return;
    // 分段绘制（每段约 3°）+ 段间轻微重叠（0.5°），颜色沿角度 c1→c2 插值。
    // 段更细且无缝衔接 → 渐变过渡自然，无带状断层（此前 6° 分段偏粗、且相邻段无重叠）。
    int seg = (int)(sweepDeg / 3.0f) + 1;
    if (seg < 2) seg = 2;
    float step = sweepDeg / seg;
    for (int i = 0; i < seg; i++) {
        float t = (i + 0.5f) / seg;
        Color col(c1.r + (c2.r - c1.r) * t, c1.g + (c2.g - c1.g) * t,
                  c1.b + (c2.b - c1.b) * t, c1.a + (c2.a - c1.a) * t);
        float sw = step + (i < seg - 1 ? 0.5f : 0.0f);   // 仅段间重叠，末段不越界
        drawArc(dev, cx, cy, radius, penW, startAngleDeg + step * i, sw, col, false);
    }
    float r0 = startAngleDeg * kDegToRad;
    float r1 = (startAngleDeg + sweepDeg) * kDegToRad;
    fillCircle(dev, cx + cosf(r0) * radius, cy + sinf(r0) * radius, penW * 0.5f, c1);
    fillCircle(dev, cx + cosf(r1) * radius, cy + sinf(r1) * radius, penW * 0.5f, c2);
}

// ---------------- 环形进度（原 drawCircularProgress L573-613） ----------------

void drawCircularProgress(RenderDevice* dev, const Rect& r, bool loading,
                          float animTime, Font* f, Font* bigF, Font* smallF,
                          const char* hint, float penW, float zoom,
                          float textPx, const Color* textCol) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float cx = r.pos.x + r.size.x * 0.5f;
    float cy = r.pos.y + r.size.y * 0.5f;
    // 缩放的唯一基准：块内按「环直径/100」等比（100 = 设计基准），屏幕调用仍用 g_uiCtx.scale。
    // 原来是 6*scale / 9*scale 的固定像素 —— 元素框放大后环和环宽都锁死不变，看着像贴上去的。
    const float mn = std::min(r.size.x, r.size.y);
    const float u = (zoom > 0.0f) ? (mn / 100.0f) : s;
    float radius = mn * 0.5f - 6.0f * u;
    float penWReal = (penW > 0.0f) ? penW * u : 9.0f * u;
    if (penWReal > radius * 0.9f) penWReal = radius * 0.9f;   // 环宽别把洞吃没
    const float pen = penWReal;


    // 底轨整圈
    Color trackColor = Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 60.0f / 255.0f);
    drawArc(dev, cx, cy, radius, pen, 0.0f, 360.0f, trackColor, false);

    // 模板联动（g_uiCtx.ringStyle 单源）：1=加载环模板 → 恒显加载态；
    // 0=进度环模板 → 由 loading 参数（页面点击切换）决定。使环形下拉成为真开关，而非空控件。
    bool load = loading || (g_uiCtx.ringStyle == 1);
    if (load) {
        // 加载态：60° 弧随时间旋转（1.2s/圈）
        float sweep = 60.0f;
        float startAngle = fmodf(animTime / 1.2f, 1.0f) * 360.0f;
        if (g_uiCtx.circGrad)
            drawGradientArc(dev, cx, cy, radius, pen, startAngle, sweep, c.accent, c.accent2);
        else
            drawArc(dev, cx, cy, radius, pen, startAngle, sweep, c.accent, true);
        drawTextCentered(dev, bigF, u8"…", r, c.accent);
    } else {
        // 进度态：0→100% 循环填充（3s/圈，12 点钟方向起）
        float progress = fmodf(animTime / 3.0f, 1.0f) * 100.0f;
        float sweep = progress / 100.0f * 360.0f;
        if (g_uiCtx.circGrad)
            drawGradientArc(dev, cx, cy, radius, pen, -90.0f, sweep, c.accent, c.accent2);
        else
            drawArc(dev, cx, cy, radius, pen, -90.0f, sweep, c.accent, true);
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", (int)progress);
        // 环中心百分比：字号跟「环直径」走（textPx 由调用方按块高给），不再用固定字号的 drawTextCentered
        if (textPx > 0.0f) {
            wctl::drawTextScaled(dev, f, buf, r,
                                 textCol ? Color(textCol->r, textCol->g, textCol->b, textCol->a)
                                         : c.accent, textPx, 1);
        } else {
            drawTextCentered(dev, f, buf, r, c.accent);
        }
    }

    // 环下方小字提示（可省）
    if (hint && hint[0]) {
        drawTextCentered(dev, smallF, hint,
                         Rect(Vec2(r.pos.x - 10.0f * s, r.pos.y + r.size.y + 2.0f * s),
                              Vec2(r.size.x + 20.0f * s, 16.0f * s)),
                         Color(c.text.r, c.text.g, c.text.b, 130.0f / 255.0f));
    }
}

// ---------------- 条形进度（原 drawProgressBar L615-639） ----------------

void drawProgressBar(RenderDevice* dev, const Rect& r, float t,
                     const char* label, Font* smallF) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float progress = t * 100.0f;

    // 左上标签 + 右上百分比
    drawTextLeft(dev, smallF, label,
                 Rect(Vec2(r.pos.x, r.pos.y - 20.0f * s), Vec2(120.0f * s, 20.0f * s)),
                 Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f));
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", (int)progress);
    drawTextRight(dev, smallF, buf,
                  Rect(Vec2(r.pos.x + r.size.x - 60.0f * s, r.pos.y - 20.0f * s),
                       Vec2(60.0f * s, 20.0f * s)), c.accent);

    // 轨道+填充统一走 wctl::drawProgress 共享原语（circGrad 开关联动）
    wctl::drawProgress(dev, r, t);
}

// ---------------- 三风格开关（原 drawToggleSwitch L683-752） ----------------

void drawToggle(RenderDevice* dev, const Rect& r, bool on) {
    // 三风格 on/off 单源实现已收编到 wctl::drawToggle（悬浮窗与页面共用）
    wctl::drawToggle(dev, r, on, 1.0f);
}

// ---------------- 完整滑条（原 drawSlider L641-681） ----------------

void drawSliderFull(RenderDevice* dev, const Rect& groove, float t, bool hover,
                    float zoom) {
    ThemeColors& c = currentColors();
    // zoom：局部缩放（默认 1）；细节尺寸与 groove 同比例，外观不失调
    float s = g_uiCtx.scale * zoom;

    // 值文字条模板已删除；非默认风格（1..5 纯图形、6..7 带值两档）统一委托 wctl。
    if (g_uiCtx.sliderStyle != 0) {
        wctl::drawSlider(dev, groove, t, hover, 1.0f, zoom);
        return;
    }

    // 默认风格：8px 圆角槽 + 渐变填充 + 圆形手柄 + 边框
    float grooveH = 8.0f * s;
    float grooveY = groove.pos.y + groove.size.y * 0.5f - grooveH * 0.5f;
    float grooveRad = grooveH * 0.5f;
    drawRoundedRect(dev, Rect(Vec2(groove.pos.x, grooveY), Vec2(groove.size.x, grooveH)),
                    Color(c.sliderGroove.r, c.sliderGroove.g, c.sliderGroove.b, 200.0f / 255.0f), grooveRad);
    float fillW = t * groove.size.x;
    if (fillW > 0) {
        // 起点端圆角单源：左端继承轨道圆角，右端随进度保持直角
        wctl::drawFillGradientH(dev, Rect(Vec2(groove.pos.x, grooveY), Vec2(fillW, grooveH)),
                                groove.size.x, c.accent, c.accent2, grooveRad);
    }
    float handleSize = 16.0f * s;
    float handleX = groove.pos.x + fillW - handleSize * 0.5f;
    float handleY = groove.pos.y + groove.size.y * 0.5f - handleSize * 0.5f;
    Rect handleRect = Rect(Vec2(handleX, handleY), Vec2(handleSize, handleSize));
    drawRoundedRect(dev, handleRect, c.sliderHandle, handleSize * 0.5f);
    drawRoundedBorder(dev, handleRect, c.sliderHandleBorder, g_uiCtx.borderWidth(), handleSize * 0.5f);
}

} // namespace pctl
} // namespace ui