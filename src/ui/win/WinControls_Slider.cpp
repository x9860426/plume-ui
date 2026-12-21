#include "WinControls_Internal.h"
#include "../Font.h"
#include "../Theme.h"
#include "UiContext.h"
#include <algorithm>

namespace ui {
namespace wctl {

float sliderKnobTextH(float px, float barH) {
    // 胶囊高跟随**字号**（字 × 1.55 的上下留白），只被条高夹出上下限：
    //   下限 条高 × 1.1（至少比槽粗一点点，不然胶囊被槽吃掉）
    //   上限 条高 × 2.2（字放得再大也不会变成一块巨物）
    // → 把「文字大小」调小，胶囊会跟着矮；调大也只封顶到 2.2 倍，不再是死高度。
    float h = px * 1.55f;
    if (h < barH * 1.1f) h = barH * 1.1f;
    if (h > barH * 2.2f) h = barH * 2.2f;
    return (h < 4.0f) ? 4.0f : h;
}

float sliderKnobTextFont(Font* f, const char* text, float px, float barH, float availW) {
    // 字体单独缩放（适配中间值）：不硬锁用户字号，而是按「胶囊内高 + 可用宽」两路缩放，
    // 放不下就等比缩到刚好装进去。字小的时候原样不放大。
    float fp = px;
    if (fp < 2.0f) fp = 2.0f;
    const float capH = sliderKnobTextH(fp, barH) * 0.62f;   // 高度：字要留出上下内边
    if (fp > capH) fp = capH;
    if (availW > 2.0f) {                                     // 宽度：字+留白超出可用宽就缩
        const float need = measureTextScaled(f, text, fp) + fp * 1.1f;
        if (need > availW) fp *= availW / need;
    }
    return (fp < 2.0f) ? 2.0f : fp;
}

SliderChipSkin sliderChipSkinOf(int style) {
    // 每种滑块模板给值胶囊一套自己的「形 + 描边 + 留白 + 加宽」；不适配的一律退回默认。
    SliderChipSkin s{ 0.5f, 0.55f, 1.0f, false, false };
    switch (style) {
    case 1: s.padK = 0.50f; break;                                  // 霓虹细轨：细长胶囊
    case 2: s.padK = 0.50f; s.widenK = 1.05f; break;                  // 竖柄霓虹：竖向胶囊略宽
    case 3: s.whiteFill = true; s.border = true; s.padK = 0.70f; break; // 春意描边：白芯 + 强调描边
    case 4: s.roundK = 0.15f; s.border = true; s.padK = 0.40f; break;  // 像素霓虹：方块 + 描边
    case 5: s.padK = 0.60f; break;                                   // 圆润：胶囊
    case 6: s.whiteFill = true; s.border = true; s.padK = 0.70f; break; // 值-圆柄：白芯 + 强调描边
    case 7: s.roundK = 0.12f; s.border = true; s.padK = 0.35f; s.widenK = 0.95f; break; // 值-分段：小方角块
    default: break;                                                  // 默认 / 未知：胶囊
    }
    if (s.widenK <= 0.01f) s.widenK = 1.0f;                          // 不适配 → 退回默认加宽
    return s;
}

float sliderKnobTextW(Font* f, const char* text, float px, float barH, float maxW,
                      float padK, float widenK) {
    if (!text || !text[0] || px <= 0.0f) return 0.0f;
    const float fpx = sliderKnobTextFont(f, text, px, barH, maxW);   // 与画字同一缩放单源
    float w = measureTextScaled(f, text, fpx) + fpx * padK * 2.0f;    // 字宽 + 模板自己的左右留白
    if (widenK > 0.01f) w *= widenK;                                 // 模板自己的加宽值
    const float minW = barH * 2.2f;                                  // 太窄胶囊成竖条
    if (w < minW) w = minW;
    if (w > maxW) w = maxW;
    return w;
}

void drawSlider(RenderDevice* dev, const Rect& groove, float t,
                bool hover, float alpha, float zoom, int style, float trackH,
                float knobScale, const Color* trackCol, const Color* fillCol,
                const Color* knobCol, const Color* hoverFillCol, const Color* hoverKnobCol,
                const char* knobText, float knobTextPx, const Color* knobTextCol,
                int roundMode, float roundVal, const Rect* clampBox) {

    ThemeColors& c = currentColors();
    if (t < 0) t = 0; if (t > 1) t = 1;
    // 触摸仲裁：整个槽（上下放宽 8 逻辑像素）算控件抓取区 —— 手指按上去
    // 只走「按下跳值 + 跟随拖动」，系统不许把它当容器滚动
    {
        const float pad = 8.0f * g_uiCtx.scale;
        grab::claimRect(Rect(Vec2(groove.pos.x, groove.pos.y - pad),
                             Vec2(groove.size.x, groove.size.y + pad * 2.0f)));
    }
    // 专属配色（未设 = 主题）：轨道 / 填充（渐变两端同一色 = 纯色填充）/ 手柄；
    // 停留时再各有一路（hoverFillCol / hoverKnobCol），鼠标压上去能看出变化
    const Color trk = trackCol ? *trackCol : c.sliderGroove;
    const Color fA  = (hover && hoverFillCol) ? *hoverFillCol
                    : (fillCol ? *fillCol : c.accent);
    const Color fB  = (hover && hoverFillCol) ? *hoverFillCol
                    : (fillCol ? *fillCol : c.accent2);
    const Color knob = (hover && hoverKnobCol) ? *hoverKnobCol
                    : (knobCol ? *knobCol : c.sliderHandle);
    (void)hover;  // 参考无 hover 放大效果（固定手柄），参数保留供调用方语义
    // 滑块大小单独乘子：只缩放「中间那个手柄」，槽/填充/圆角一律不动
    const float ks = (knobScale > 0.05f) ? knobScale : 0.05f;
    // 风格单源：画板元素自己选了模板就用它（style ≥ 0，内部值），否则跟随 g_uiCtx.sliderStyle
    const int ss = (style >= 0) ? style : g_uiCtx.sliderStyle;
    // zoom：沙盘等局部缩放场景传视口倍率（默认 1 = 全局一致标准外观）；
    // 槽高/手柄/圆角/边框整体 ×zoom，与 groove 矩形同比例，外观不失调
    float fillW = groove.size.x * t;
    float s = g_uiCtx.scale * zoom;
    // 槽高单源（这条是「不同风格滑块凸出/锁死」的根治点）：
    //   trackH > 0 → 用调用方给的设计高（画板元素 = 块高 × 0.14），
    //                槽、手柄、圆角、边框全部由这一个数按比例派生 → 放大缩小都等比，
    //                手柄直径恒等于槽高，不会再比槽大出一截变成「轨道上冒出的深色块」；
    //   trackH = 0 → 各风格沿用历史像素值（页面 / 悬浮窗逐像素不变）。
    const bool follow = (trackH > 0.5f);
    const float cy = groove.pos.y + groove.size.y * 0.5f;

    // ===== 值画在滑块内（knobText 非空）：一个「文字按钮」顶替手柄 =====
    // 宽度按实测字宽给（不再固定比例），左端点对齐滑块位置，超出槽就夹在槽内；
    // 高度至少容得下字（槽太扁时向上长），圆角 = 半高（胶囊）。
    const bool withText = (knobText && knobText[0] && knobTextPx > 0.5f);
    const SliderChipSkin chip = sliderChipSkinOf(ss);   // 值胶囊按模板走自己的形/描边/加宽
    auto textKnob = [&](float atX, float barH, const Color& col) -> bool {
        if (!withText) return false;
        const Rect& cb = clampBox ? *clampBox : groove;          // 夹取边界（元素框）
        const float fpx = sliderKnobTextFont(g_uiCtx.font, knobText, knobTextPx, barH, cb.size.x);
        const float bh  = sliderKnobTextH(fpx, barH);
        const float bw  = sliderKnobTextW(g_uiCtx.font, knobText, knobTextPx, barH, cb.size.x,
                                         chip.padK, chip.widenK);
        float bx = atX - bw * 0.5f;
        if (bx < cb.pos.x) bx = cb.pos.x;
        if (bx + bw > cb.pos.x + cb.size.x) bx = cb.pos.x + cb.size.x - bw;
        const Rect br(Vec2(bx, cy - bh * 0.5f), Vec2(bw, bh));
        const float rad = bh * chip.roundK;
        // 填充：模板要白芯就白芯（用户设了滑块颜色则仍按用户的），否则用该模板的手柄色
        const Color fill = (chip.whiteFill && !knobCol) ? Color(1, 1, 1, alpha) : col;
        drawRoundedRect(dev, br, fill, rad);
        if (chip.border) {
            const float lw = std::max(1.0f, bh * 0.045f);
            drawRoundedBorder(dev, br, Color(c.accent.r, c.accent.g, c.accent.b, alpha), lw, rad);
        }
        const Color tc = knobTextCol ? *knobTextCol : textOnAccent(fill, c.text);
        drawTextScaled(dev, g_uiCtx.font, knobText, br, tc, fpx, 1);
        return true;
    };

    // 带值族（内部 6..7 = 游戏ID 7..8）：几何照旧，数值文字仍未接（传 nullptr = 只画槽/填充/手柄）。
    if (ss >= 6) {
        int var = ss - 6;
        if (var < 0) var = 0;
        if (var > 1) var = 1;                      // 0 值-圆柄 / 1 值-分段
        drawSliderValueBar(dev, groove, t, nullptr, hover, alpha, zoom, var, trackH, ks,
                           knobText, knobTextPx, knobTextCol, clampBox);
        return;
    }

    if (ss == 1 || ss == 2) {
        // 霓虹细轨（对照暗黑.py：6px 细槽 圆角3 + accent 手柄；2=竖直胶囊手柄）
        // 槽高 follow = trackH：圆角 = 槽高一半，手柄直径 = 槽高（不再溢出轨道）
        const float gh = follow ? trackH : 6.0f * s;
        Rect gr(Vec2(groove.pos.x, cy - gh * 0.5f), Vec2(groove.size.x, gh));
        drawRoundedRect(dev, gr,
                        Color(trk.r, trk.g, trk.b,
                              220.0f / 255.0f * alpha), gh * 0.5f);
        if (fillW > 0.5f) {
            // 渐变铺满填充长度；左端跟随轨道圆角、右端随进度保持直角
            Color cl(fA.r, fA.g, fA.b, 220.0f / 255.0f * alpha);
            Color cr(fB.r, fB.g, fB.b, 220.0f / 255.0f * alpha);
            drawFillGradientH(dev, Rect(gr.pos, Vec2(fillW, gh)), gr.size.x, cl, cr, gh * 0.5f);
        }
        float hx = groove.pos.x + fillW;
        Color hc(knob.r, knob.g, knob.b, alpha);
        if (textKnob(hx, gh, hc)) {
            // 值在滑块内：已画加宽胶囊（不另画小手柄）
        } else if (ss == 2) {
            // 竖柄：follow 时宽 = 槽高×0.28、高 = 槽高；历史档仍 4×16；整体再乘滑块大小
            const float hw = (follow ? gh * 0.28f : 4.0f * s) * ks;
            const float hh = (follow ? gh : 16.0f * s) * ks;
            Rect hr(Vec2(hx - hw * 0.5f, cy - hh * 0.5f), Vec2(hw, hh));
            drawRoundedRect(dev, hr, hc, hw * 0.5f);
        } else {
            fillCircle(dev, hx, cy, (follow ? gh * 0.5f : 8.0f * s) * ks, hc);
        }
        return;
    }
    if (ss == 3) {
        // 春意描边（对照春天.py：8px 槽 圆角4 + 1px 边框 + 18px 白圆手柄 + accent 描边）
        const float gh = follow ? trackH : 8.0f * s;
        const float rr = gh * 0.5f;
        const float bw = follow ? gh * 0.12f : 1.0f * s;
        Rect gr(Vec2(groove.pos.x, cy - gh * 0.5f), Vec2(groove.size.x, gh));
        drawRoundedRect(dev, gr,
                        Color(trk.r, trk.g, trk.b,
                              220.0f / 255.0f * alpha), rr);
        drawRoundedBorder(dev, gr,
                          Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                                160.0f / 255.0f * alpha), bw, rr);
        if (fillW > 0.5f) {
            // 渐变填充：左端跟随轨道圆角、右端随进度保持直角
            Color cl(fA.r, fA.g, fA.b, 220.0f / 255.0f * alpha);
            Color cr(fB.r, fB.g, fB.b, 220.0f / 255.0f * alpha);
            drawFillGradientH(dev, Rect(gr.pos, Vec2(fillW, gh)), gr.size.x, cl, cr, rr);
        }
        const float hd = (follow ? gh : 18.0f * s) * ks;
        if (!textKnob(groove.pos.x + fillW, gh, Color(1, 1, 1, alpha))) {
            Rect hr(Vec2(groove.pos.x + fillW - hd * 0.5f, cy - hd * 0.5f), Vec2(hd, hd));
            drawRoundedRect(dev, hr, Color(1, 1, 1, alpha), hd * 0.5f);
            drawRoundedBorder(dev, hr,
                              Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                              follow ? hd * 0.1f : 2.0f * s, hd * 0.5f);
        }
        return;
    }
    if (ss == 4) {
        // 像素霓虹（对照电玩.py：6px 直角槽 + 16px 方块手柄 + accent2 填充 + accent 描边）
        // 手柄圆角跟随全局圆润强度（历史遗留修复：原先写死 2px，导致圆润滑条对它无效）
        const float gh = follow ? trackH : 6.0f * s;
        const float hd = (follow ? gh : 16.0f * s) * ks;
        const float khRad = follow ? gh * 0.15f * g_uiCtx.radiusScale()
                                   : 2.0f * s * g_uiCtx.radiusScale();
        Rect gr(Vec2(groove.pos.x, cy - gh * 0.5f), Vec2(groove.size.x, gh));
        drawRoundedRect(dev, gr,
                        Color(trk.r, trk.g, trk.b,
                              220.0f / 255.0f * alpha), 0.0f);
        if (fillW > 0.5f) {
            // 填充完整渐变拉伸（accent → accent2 铺满填充长度；直角槽无需补圆）
            Color cl(fA.r, fA.g, fA.b, 220.0f / 255.0f * alpha);
            Color cr(fB.r, fB.g, fB.b, 220.0f / 255.0f * alpha);
            drawHorizontalGradientRect(dev, Rect(gr.pos, Vec2(fillW, gh)), cl, cr);
        }
        if (!textKnob(groove.pos.x + fillW, gh, Color(knob.r, knob.g, knob.b, alpha))) {
            Rect hr(Vec2(groove.pos.x + fillW - hd * 0.5f, cy - hd * 0.5f), Vec2(hd, hd));
            drawRoundedRect(dev, hr,
                            Color(knob.r, knob.g, knob.b, alpha), khRad);
            drawRoundedBorder(dev, hr,
                              Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                              follow ? hd * 0.08f : 1.0f * s, khRad);
        }
        return;
    }
    if (ss == 5) {
        // 圆润：胶囊槽（圆角=高一半）+ 渐变填充 + 大圆角手柄 + accent 描边
        const float gh = follow ? trackH : 8.0f * s;
        const float rr = gh * 0.5f;
        Rect gr(Vec2(groove.pos.x, cy - gh * 0.5f), Vec2(groove.size.x, gh));
        drawRoundedRect(dev, gr,
                        Color(trk.r, trk.g, trk.b,
                              220.0f / 255.0f * alpha), rr);
        if (fillW > 0.5f) {
            Color cl(fA.r, fA.g, fA.b, 220.0f / 255.0f * alpha);
            Color cr(fB.r, fB.g, fB.b, 220.0f / 255.0f * alpha);
            drawFillGradientH(dev, Rect(gr.pos, Vec2(fillW, gh)), gr.size.x, cl, cr, rr);
        }
        const float hd = (follow ? gh : 16.0f * s) * ks;
        if (!textKnob(groove.pos.x + fillW, gh, Color(knob.r, knob.g, knob.b, alpha))) {
            Rect hr(Vec2(groove.pos.x + fillW - hd * 0.5f, cy - hd * 0.5f), Vec2(hd, hd));
            drawRoundedRect(dev, hr,
                            Color(knob.r, knob.g, knob.b, alpha),
                            hd * 0.28f);
            drawRoundedBorder(dev, hr,
                              Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                              follow ? hd * 0.1f : 1.0f * s, hd * 0.28f);
        }
        return;
    }

    // 默认（sliderStyle==0）：槽 sliderGroove@200 胶囊 + 水平渐变填充 + 圆手柄
    // follow 时槽高 = trackH、手柄直径 = 槽高（此前手柄写死 14px，画板放大就比槽粗）
    const float gh = follow ? trackH : groove.size.y;
    const float rr = gh * 0.5f;
    const float rad = ctlRoundOf(Rect(Vec2(groove.pos.x, cy - gh * 0.5f), Vec2(groove.size.x, gh)),
                                 rr, roundMode, roundVal);
    const Rect gr(Vec2(groove.pos.x, cy - gh * 0.5f), Vec2(groove.size.x, gh));
    drawRoundedRect(dev, gr,
                    Color(trk.r, trk.g, trk.b,
                          200.0f / 255.0f * alpha), rr);
    if (fillW > 0.5f) {
        // 渐变铺满填充长度；左端继承轨道胶囊圆角，右端随进度保持直角
        // （旧版画的是四角同圆矩形 + 两端补圆，等于把左端圆角盖成方角）
        Color cl(fA.r, fA.g, fA.b, alpha);
        Color cr(fB.r, fB.g, fB.b, alpha);
        drawFillGradientH(dev, Rect(gr.pos, Vec2(fillW, gh)), gr.size.x, cl, cr, rad);
    }
    // 手柄：历史 14px 圆 sliderHandle；follow 时直径 = 槽高
    // 传了 knobText = 值画在加宽胶囊里（宽度按实测字宽适配）
    const float hd = (follow ? gh : 14.0f * g_uiCtx.scale) * ks;
    if (!textKnob(groove.pos.x + fillW, gh, Color(knob.r, knob.g, knob.b, alpha))) {
        fillCircle(dev, groove.pos.x + fillW, cy, hd * 0.5f,
                   Color(knob.r, knob.g, knob.b, alpha));
    }
}

void drawSliderValue(RenderDevice* dev, const Rect& groove, float t,
                     const char* valueText, bool hover, float alpha, float zoom) {
    // 对照参考 ImGui::SliderScalar 主绘制 1:1（主题色单源）：
    //   ① 整框 RenderFrame：FrameBg 底 + 边框（FrameRounding）
    //   ② 竖直抓块 grab：宽 = GrabMinSize(12)，高 = 框高 - 2×grab_padding(2)，
    //      位置 = lerp(左可用点, 右可用点, t)（可用点 = 边 + pad + 抓块宽/2）
    //   ③ 值文字 RenderTextClipped：整框居中（不随抓块移动）
    // 与参考一致：**无"左侧填充"**，抓块是一条窄竖条（此前画成宽块 = 错误）。
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale * zoom;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float rad = c.inputRadius * s * g_uiCtx.radiusScale();

    // ① 整框（输入框质感底 + 边框）
    const Color& fc = hover ? c.bg3 : c.inputBg;
    drawRoundedRect(dev, groove,
                    Color(fc.r, fc.g, fc.b,
                          (hover ? 200.0f : 220.0f) / 255.0f * alpha), rad);
    Color bc = hover
        ? Color(c.accent.r, c.accent.g, c.accent.b, 180.0f / 255.0f * alpha)
        : Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                120.0f / 255.0f * alpha);
    drawRoundedBorder(dev, groove, bc, g_uiCtx.borderWidth() * zoom, rad);

    // ② 竖直抓块（参考：grab_padding=2，grab_sz=GrabMinSize=12，位置 lerp 可用区间）
    const float grabPad = 2.0f * s;
    const float grabMin = 12.0f * s;
    float sliderSz = groove.size.x - grabPad * 2.0f;
    if (sliderSz >= 1.0f) {
        float gsz = grabMin < sliderSz ? grabMin : sliderSz;    // min(GrabMinSize, slider_sz)
        float usableMin = groove.pos.x + grabPad + gsz * 0.5f;
        float usableMax = groove.pos.x + groove.size.x - grabPad - gsz * 0.5f;
        float gpos = usableMin + t * (usableMax - usableMin);
        Rect grab(Vec2(gpos - gsz * 0.5f, groove.pos.y + grabPad),
                  Vec2(gsz, groove.size.y - grabPad * 2.0f));
        // SliderGrab / SliderGrabActive：普通 = sliderHandle，hover = accent；
        // GrabRounding 默认 0 → 直角竖条
        Color gc = hover ? c.accent : c.sliderHandle;
        drawRoundedRect(dev, grab, Color(gc.r, gc.g, gc.b, alpha), 0.0f);
    }

    // ③ 值文字：整框中心（参考 RenderTextClipped 居中；不随抓块移动）
    if (valueText && valueText[0])
        drawTextCenterAt(dev, g_uiCtx.smallFont, valueText, groove,
                         Color(c.text.r, c.text.g, c.text.b, alpha));
}

void drawSliderValueBar(RenderDevice* dev, const Rect& groove, float t,
                        const char* valueText, bool hover, float alpha,
                        float zoom, int variant, float trackH, float knobScale,
                        const char* knobText, float knobTextPx,
                        const Color* knobTextCol, const Rect* clampBox) {
    // 带值族只剩两档（值-霓虹 / 值-大圆 / 值文字条 已按用户要求删除）：
    // variant 0 值-圆柄 / 1 值-分段；数值文字仍未接，valueText 传空即只画几何。
    // trackH > 0（画板）：槽高以它为准，手柄按槽高比例算，不吃固定像素上限。
    const bool follow = (trackH > 0.5f);
    const float ks = (knobScale > 0.05f) ? knobScale : 0.05f;   // 滑块大小单独乘子（槽不动）
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale * zoom;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (variant < 0) variant = 0;
    if (variant > 1) variant = 1;
    float h     = follow ? trackH : groove.size.y;
    float cy    = groove.pos.y + groove.size.y * 0.5f;
    float rad   = h * 0.5f;                 // 胶囊半径（自适应任意控件高）
    float fillW = groove.size.x * t;
    // 填充渐变端点（accent → accent2，与既有滑条公式一致）
    Color cl(c.accent.r, c.accent.g, c.accent.b, alpha);
    Color cr(c.accent2.r, c.accent2.g, c.accent2.b, alpha);
    // 轨道色（sliderGroove@200，与默认滑条一致）
    Color tk(c.sliderGroove.r, c.sliderGroove.g, c.sliderGroove.b, 200.0f / 255.0f * alpha);

    switch (variant) {
    case 0: { // 值-圆柄：胶囊槽 + 渐变填充 + 白色圆手柄（accent 外圈）
        drawRoundedRect(dev, groove, tk, rad);
        if (fillW > 0.5f)
            drawFillGradientH(dev, Rect(groove.pos, Vec2(fillW, h)), groove.size.x, cl, cr, rad);
        float hr = (follow ? h * 0.55f : h * 0.5f) * ks;        // 画板：手柄直径 = 槽高 1.1 倍
        if (!follow && hr > 10.0f * s * ks) hr = 10.0f * s * ks;
        float hx = groove.pos.x + fillW;                 // t=0 → 左端
        const float ring = (follow ? h * 0.12f : 1.5f * s) * ks;
        // 传了值文字 = 手柄位置改画「值胶囊」（下面统一画），这里不画圆柄
        if (!(knobText && knobText[0])) {
            fillCircle(dev, hx, cy, hr + ring, cl);      // accent 外圈
            fillCircle(dev, hx, cy, hr, Color(1, 1, 1, alpha));  // 白色内芯
        }
        break; }

    case 1: { // 值-分段：胶囊槽 + 10 段色块（填充段按 index 从 accent 过渡到 accent2）
        drawRoundedRect(dev, groove, tk, rad);
        const int N = 10;
        const float gap   = follow ? h * 0.10f : 3.0f * s;
        const float padY  = follow ? h * 0.07f : 2.0f * s;
        const float segR  = follow ? h * 0.10f : 2.0f * s;
        float segW = (groove.size.x - gap * (float)(N - 1)) / (float)N;
        if (segW >= 1.0f) {
            int lit = (int)(t * (float)N + 0.5f);
            for (int i = 0; i < N; i++) {
                Rect seg(Vec2(groove.pos.x + (segW + gap) * (float)i,
                              groove.pos.y + padY),
                         Vec2(segW, h - padY * 2.0f));
                if (i < lit) {
                    float u = (N > 1) ? (float)i / (float)(N - 1) : 0.0f;
                    Color col(cl.r + (cr.r - cl.r) * u, cl.g + (cr.g - cl.g) * u,
                              cl.b + (cr.b - cl.b) * u, alpha);
                    drawRoundedRect(dev, seg, col, segR);
                } else {
                    drawRoundedRect(dev, seg,
                                    Color(c.sliderGroove.r, c.sliderGroove.g,
                                          c.sliderGroove.b, 120.0f / 255.0f * alpha), segR);
                }
            }
        }
        break; }
    }

    // 值文字：整框居中（valueText 传空 = 不画）
    if (valueText && valueText[0])
        drawTextCenterAt(dev, g_uiCtx.smallFont, valueText, groove,
                         Color(c.text.r, c.text.g, c.text.b, alpha));

    // 值胶囊（滑块内那套）：带值族也要能显示值 —— 圆心 = 填充头，夹在元素框内
    if (knobText && knobText[0] && knobTextPx > 0.5f) {
        const SliderChipSkin chip = sliderChipSkinOf(variant + 6);   // 值-圆柄 / 值-分段各自的形
        const Rect& cb = clampBox ? *clampBox : groove;
        const float fpx = sliderKnobTextFont(g_uiCtx.font, knobText, knobTextPx, h, cb.size.x);
        const float bh  = sliderKnobTextH(fpx, h);
        const float bw  = sliderKnobTextW(g_uiCtx.font, knobText, knobTextPx, h, cb.size.x,
                                         chip.padK, chip.widenK);
        float bx = groove.pos.x + fillW - bw * 0.5f;
        if (bx < cb.pos.x) bx = cb.pos.x;
        if (bx + bw > cb.pos.x + cb.size.x) bx = cb.pos.x + cb.size.x - bw;
        const Rect br2(Vec2(bx, cy - bh * 0.5f), Vec2(bw, bh));
        const float rad2 = bh * chip.roundK;
        const Color fill = chip.whiteFill ? Color(1, 1, 1, alpha) : cl;
        drawRoundedRect(dev, br2, fill, rad2);
        if (chip.border) {
            const float lw2 = std::max(1.0f, bh * 0.045f);
            drawRoundedBorder(dev, br2, Color(cl.r, cl.g, cl.b, alpha), lw2, rad2);
        }
        const Color tc = knobTextCol ? *knobTextCol : textOnAccent(fill, c.text);
        drawTextScaled(dev, g_uiCtx.font, knobText, br2, tc, fpx, 1);
    }
}

float sliderValueAt(const Rect& groove, float x) {
    if (groove.size.x <= 0) return 0;
    float t = (x - groove.pos.x) / groove.size.x;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return t;
}

} // namespace wctl
} // namespace ui
