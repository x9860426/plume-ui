#include "WinControls_Internal.h"
#include "../Theme.h"
#include "UiContext.h"
#include "StyleTpl.h"
#include <algorithm>
#include <cmath>

namespace ui {
namespace wctl {

void drawCheck(RenderDevice* dev, const Rect& r, bool checked,
               bool hover, float alpha, int id,
               const Color* offCol, const Color* onCol, const Color* tickCol,
               const Color* hoverCol, const Color* hoverOnCol) {
    // 全引擎唯一复选框绘制（对照参考 DrawCheckBox 1:1）：所有调用点统一走此函数
    // 选中 = checkCheckedBg + 边框 + 折线勾；未选 = checkBg@200 + checkBorder@140
    // hover = 边框 accent@180 高亮；勾显隐由 g_uiCtx.checkboxShowTick 全局单源控制
    ThemeColors& c = currentColors();
    float rad = c.checkRadius * g_uiCtx.scale * g_uiCtx.radiusScale();
    // 三态配色（未设 = 主题）：未选中底 / 选中底 / 勾色 / 未选中停留 / 选中停留
    const Color offBgC  = offCol  ? *offCol  : c.checkBg;
    const Color onBgC   = onCol   ? *onCol   : c.checkCheckedBg;
    const Color offBgS  = (hover && hoverCol)   ? *hoverCol   : offBgC;
    const Color onBgS   = (hover && hoverOnCol) ? *hoverOnCol : onBgC;
    const Color tickC   = tickCol ? *tickCol : c.btnText;
    if (checked) {
        drawRoundedRect(dev, r,
                        Color(onBgS.r, onBgS.g, onBgS.b, alpha), rad);
        Color bc = hover ?
            Color(c.accent.r, c.accent.g, c.accent.b, 180.0f / 255.0f * alpha) :
            Color(c.checkCheckedBorder.r, c.checkCheckedBorder.g,
                  c.checkCheckedBorder.b, alpha);
        drawRoundedBorder(dev, r, bc, g_uiCtx.borderWidth(), rad);
        // 勾：模板由「复选框」游戏ID 单源控制（drawCheck id → tpl::check / g_uiCtx.checkStyle）
        //   内部 0 = 系统默认（原折线勾，坐标见下，默认行为不变）
        //   内部 1 = 参考帧勾（对照参考 RenderCheckMark 精确几何，三段折线自适应）
        if (g_uiCtx.checkboxShowTick) {
            Color tick(tickC.r, tickC.g, tickC.b, alpha);
            int style = tpl::internalOf(id, g_uiCtx.checkStyle);
            if (style == 1) {
                // 参考帧勾：thickness = max(sz/5,1)；内缩 th*0.25；third = 内缩后边长/3
                float sz = r.size.x;
                float th = sz / 5.0f;
                if (th < 1.0f) th = 1.0f;
                float s2 = sz - th * 0.5f;
                float ox = r.pos.x + th * 0.25f;
                float oy = r.pos.y + th * 0.25f;
                float third = s2 / 3.0f;
                float bx = ox + third;
                float by = oy + s2 - third * 0.5f;
                drawLine(dev, bx - third, by - third, bx, by, th, tick);
                drawLine(dev, bx, by, bx + third * 2.0f, by - third * 2.0f, th, tick);
                fillCircle(dev, bx, by, th * 0.5f, tick);   // 折点补圆
            } else {
                // 系统默认（原折线勾）：参考折线坐标（固定比例，线宽 1.5f×scale btnText）
                float x = r.pos.x, y = r.pos.y, ss = r.size.x;
                float tw = 1.5f * g_uiCtx.scale;
                drawLine(dev, x + 3.0f * g_uiCtx.scale, y + ss * 0.5f,
                         x + ss * 0.35f, y + ss * 0.7f, tw, tick);
                drawLine(dev, x + ss * 0.35f, y + ss * 0.7f,
                         x + ss * 0.8f, y + ss * 0.25f, tw, tick);
            }
        }
    } else {
        drawRoundedRect(dev, r,
                        Color(offBgS.r, offBgS.g, offBgS.b,
                              200.0f / 255.0f * alpha), rad);
        Color bc = hover ?
            Color(c.accent.r, c.accent.g, c.accent.b, 180.0f / 255.0f * alpha) :
            Color(c.checkBorder.r, c.checkBorder.g, c.checkBorder.b,
                  140.0f / 255.0f * alpha);
        drawRoundedBorder(dev, r, bc, g_uiCtx.borderWidth(), rad);
    }
}

void drawSwitchExtra(RenderDevice* dev, const Rect& toggle, const Vec2& c,
                     float r, bool on, float alpha, int extra) {
    // 开关扩展图案（对照 py 脚本自绘开关的滑块装饰；颜色全部主题色派生，随主题/渐变联动）
    // 1=中心微光(轮回) 2=花朵(春天) 3=雪花(冬天) 4=齿轮(时间) 5=星月(塔罗牌) 6=宝石变色(王国)
    // 7=蝙蝠标记(吸血鬼) 8=星辉(星空) 9=太阳(潮汐) 10=拨杆(工业化) 11=猫爪(猫2) 12=镜面(液体金属)
    // 图案单源：调用方指定（画板元素）→ 否则系统 g_uiCtx.switchExtra。漏这一步 = 元素选了图案也画不出来
    const int ex = (extra >= 0) ? extra : g_uiCtx.switchExtra;
    if (ex <= 0) return;
    float s = g_uiCtx.scale;
    ThemeColors& c0 = currentColors();
    // 主题色派生：accent/accent2 主次强调 + on/off 官方滑块色作图案底圆
    // （不再用纯白底圆，浅色主题下不冲突）；高光 = 底色提亮派生，深浅主题自适应
    Color ac(c0.accent.r, c0.accent.g, c0.accent.b, alpha);
    Color ac2(c0.accent2.r, c0.accent2.g, c0.accent2.b, alpha);
    Color tx(c0.btnText.r, c0.btnText.g, c0.btnText.b, alpha);
    Color sl((on ? c0.toggleOnSlider : c0.toggleOffSlider).r,
             (on ? c0.toggleOnSlider : c0.toggleOffSlider).g,
             (on ? c0.toggleOnSlider : c0.toggleOffSlider).b, alpha);
    Color hi = lerpColor(sl, Color(1, 1, 1, alpha), 0.55f);
    Color txh = lerpColor(tx, Color(1, 1, 1, alpha), 0.6f);
    Color bgc(c0.bg2.r, c0.bg2.g, c0.bg2.b, alpha);

    if (ex == 6) {
        // 宝石变色（王国.py）：底色覆盖（on=accent / off=bg2）+ 三层宝石
        Color offc(c0.bg2.r, c0.bg2.g, c0.bg2.b, alpha);
        drawRoundedRect(dev, toggle, on ? ac : offc, toggle.size.y * 0.5f);
        Color bc(c0.text.r, c0.text.g, c0.text.b, 0.8f * alpha);
        drawRoundedBorder(dev, toggle, bc, 2.0f * s, toggle.size.y * 0.5f);
        fillCircle(dev, c.x, c.y, r, ac2);
        fillCircle(dev, c.x - r * 0.25f, c.y - r * 0.25f, r * 0.62f, tx);
        fillCircle(dev, c.x - r * 0.3f, c.y - r * 0.3f, r * 0.28f, hi);
        return;
    }
    if (ex == 10) {
        // 拨杆（工业化.py）：金属方块 + 3 条横向纹理线（全主题色）
        Rect br(Vec2(c.x - r, c.y - r), Vec2(r * 2.0f, r * 2.0f));
        drawRoundedRect(dev, br, on ? ac2 : tx, 2.0f * s);
        drawRoundedBorder(dev, br, ac, 1.0f * s, 2.0f * s);
        for (int i = 0; i < 3; i++) {
            float ly = c.y + (i - 1) * r * 0.4f;
            drawLine(dev, c.x - r * 0.4f, ly, c.x + r * 0.4f, ly, 1.0f * s, bgc);
        }
        return;
    }

    // 圆形滑块图案（先画底圆再叠装饰）
    if (ex == 1) {
        // 中心微光（轮回.py）：accent2 外圈 + 提亮亮心
        fillCircle(dev, c.x, c.y, r, ac2);
        fillCircle(dev, c.x, c.y, r * 0.55f, hi);
    } else if (ex == 2) {
        // 花朵图案（春天.py）：滑块色底 + btnText 花蕊 + accent/accent2 花瓣
        fillCircle(dev, c.x, c.y, r, sl);
        fillCircle(dev, c.x, c.y, r * 0.12f, tx);
        Color pc = on ? ac : ac2;
        for (int a = 0; a < 360; a += 72) {
            float rad = a * kDegToRad;
            fillCircle(dev, c.x + r * 0.42f * cosf(rad), c.y + r * 0.42f * sinf(rad),
                       r * 0.26f, pc);
        }
    } else if (ex == 3) {
        // 雪花图案（冬天.py）：滑块色底 + 6 向辐条 accent2 线
        fillCircle(dev, c.x, c.y, r, sl);
        for (int a = 0; a < 360; a += 60) {
            float rad = a * kDegToRad;
            drawLine(dev, c.x, c.y, c.x + r * 0.75f * cosf(rad),
                     c.y + r * 0.75f * sinf(rad), 1.2f * s, ac2);
        }
    } else if (ex == 4) {
        // 齿轮纹路（时间.py）：accent 圆 + 8 齿辐线（btnText）
        fillCircle(dev, c.x, c.y, r, on ? ac : ac2);
        for (int a = 0; a < 360; a += 45) {
            float rad = a * kDegToRad;
            drawLine(dev, c.x + r * 0.45f * cosf(rad), c.y + r * 0.45f * sinf(rad),
                     c.x + r * 0.85f * cosf(rad), c.y + r * 0.85f * sinf(rad),
                     1.2f * s, tx);
        }
    } else if (ex == 5) {
        // 星月图案（塔罗牌.py）：滑块色底 + on=accent 月牙 / off=accent 五角星
        fillCircle(dev, c.x, c.y, r, sl);
        if (on) {
            fillCircle(dev, c.x, c.y, r * 0.55f, ac);
            fillCircle(dev, c.x + r * 0.2f, c.y - r * 0.12f, r * 0.5f, sl);
        } else {
            float R = r * 0.65f;
            for (int i = 0; i < 10; i++) {
                float a0 = i * 36.0f * kDegToRad - (kPi * 0.5f);
                float a1 = (i + 1) * 36.0f * kDegToRad - (kPi * 0.5f);
                float r0 = (i % 2 == 0) ? R : R * 0.4f;
                float r1 = ((i + 1) % 2 == 0) ? R : R * 0.4f;
                fillTriangle(dev, c.x, c.y,
                             c.x + r0 * cosf(a0), c.y + r0 * sinf(a0),
                             c.x + r1 * cosf(a1), c.y + r1 * sinf(a1), ac);
            }
        }
    } else if (ex == 7) {
        // 蝙蝠标记（吸血鬼.py）：滑块色底 + btnText 蝙蝠线形（6 段折线）
        fillCircle(dev, c.x, c.y, r, sl);
        float k = r / 12.0f;
        drawLine(dev, c.x - 2 * k, c.y - 1 * k, c.x - 4 * k, c.y - 3 * k, 1.0f * s, tx);
        drawLine(dev, c.x - 2 * k, c.y - 1 * k, c.x, c.y - 3 * k, 1.0f * s, tx);
        drawLine(dev, c.x + 2 * k, c.y - 1 * k, c.x + 4 * k, c.y - 3 * k, 1.0f * s, tx);
        drawLine(dev, c.x + 2 * k, c.y - 1 * k, c.x, c.y - 3 * k, 1.0f * s, tx);
        drawLine(dev, c.x - 1 * k, c.y + 2 * k, c.x - 3 * k, c.y + 4 * k, 1.0f * s, tx);
        drawLine(dev, c.x + 1 * k, c.y + 2 * k, c.x + 3 * k, c.y + 4 * k, 1.0f * s, tx);
    } else if (ex == 8) {
        // 星辉（星空.py）：accent2 光环 + 滑块色亮圆 + accent 内小星
        fillCircle(dev, c.x, c.y, r, ac2);
        fillCircle(dev, c.x, c.y, r * 0.75f, sl);
        float R = r * 0.45f;
        for (int i = 0; i < 10; i++) {
            float a0 = i * 36.0f * kDegToRad - (kPi * 0.5f);
            float a1 = (i + 1) * 36.0f * kDegToRad - (kPi * 0.5f);
            float r0 = (i % 2 == 0) ? R : R * 0.4f;
            float r1 = ((i + 1) % 2 == 0) ? R : R * 0.4f;
            fillTriangle(dev, c.x, c.y,
                         c.x + r0 * cosf(a0), c.y + r0 * sinf(a0),
                         c.x + r1 * cosf(a1), c.y + r1 * sinf(a1), ac);
        }
    } else if (ex == 9) {
        // 太阳（潮汐.py）：accent 光晕 + accent2 本体 + 提亮心 + 8 向光芒线
        fillCircle(dev, c.x, c.y, r, ac);
        fillCircle(dev, c.x, c.y, r * 0.55f, ac2);
        fillCircle(dev, c.x, c.y, r * 0.25f, hi);
        for (int a = 0; a < 360; a += 45) {
            float rad = a * kDegToRad;
            drawLine(dev, c.x + r * 0.65f * cosf(rad), c.y + r * 0.65f * sinf(rad),
                     c.x + r * 0.95f * cosf(rad), c.y + r * 0.95f * sinf(rad),
                     1.2f * s, ac2);
        }
    } else if (ex == 11) {
        // 猫爪（猫2.py）：滑块色底 + accent 掌垫 + accent2 四趾垫
        // 部件占比放大（掌垫 0.5r/0.4r、趾垫 0.21r、趾距 0.58r），小滑块上也清晰不糊
        fillCircle(dev, c.x, c.y, r, sl);
        float px = c.x, py = c.y + r * 0.18f;
        fillEllipse(dev, px, py, r * 0.5f, r * 0.4f, ac);
        for (int i = 0; i < 4; i++) {
            float ang = (-50.0f + i * 33.33f) * kDegToRad;
            fillCircle(dev, px + r * 0.58f * sinf(ang),
                       py - r * 0.42f * cosf(ang), r * 0.21f, ac2);
        }
    } else if (ex == 12) {
        // 镜面（液体金属.py）：三层同心圆（提亮高光心 + tx 中层 + accent2 外层）
        fillCircle(dev, c.x, c.y, r, ac2);
        fillCircle(dev, c.x, c.y, r * 0.7f, tx);
        fillCircle(dev, c.x - r * 0.2f, c.y - r * 0.2f, r * 0.35f, txh);
    }
}

void drawToggleOn(RenderDevice* dev, const Rect& r, float alpha) {
    // 悬浮窗 dock 简化版（参考 L1446-1452）：胶囊 toggleOnBg@220 + 右侧圆滑块
    // 方形（switchStyle==1）直角+方块；半圆润（==2）小圆角+圆角方块（对照使命.py）
    ThemeColors& c = currentColors();
    float th = r.size.y;
    float ss = th - 4.0f * g_uiCtx.scale;  // 滑块边长 = 高 - 4
    float sx = r.pos.x + r.size.x - ss - 2.0f * g_uiCtx.scale;
    float sy = r.pos.y + 2.0f * g_uiCtx.scale;
    int ex = g_uiCtx.switchExtra;
    if (ex == 6) {
        // 宝石变色：底+滑块全由扩展绘制
        float fs = th - 8.0f * g_uiCtx.scale;
        drawSwitchExtra(dev, r,
                        Vec2(r.pos.x + r.size.x - fs * 0.5f - 4.0f * g_uiCtx.scale,
                             r.pos.y + th * 0.5f),
                        fs * 0.5f, true, alpha);
        return;
    }
    if (g_uiCtx.switchStyle > 2) {   // 开关「特别绘制」族（内部 3..4 = 游戏ID 4..5：机械/渐变）
        drawToggleStyled(dev, r, true, alpha, g_uiCtx.switchStyle);
        return;
    }
    if (g_uiCtx.switchStyle == 1) {
        // 方形滑块再缩 2px（每侧边距 3px），视觉更轻盈
        float fs = th - 6.0f * g_uiCtx.scale;
        float fx = r.pos.x + r.size.x - fs - 3.0f * g_uiCtx.scale;
        float fy = r.pos.y + 3.0f * g_uiCtx.scale;
        drawRect(dev, r,
                 Color(c.toggleOnBg.r, c.toggleOnBg.g, c.toggleOnBg.b,
                       220.0f / 255.0f * alpha));
        if (ex > 0) {
            drawSwitchExtra(dev, r, Vec2(fx + fs * 0.5f, fy + fs * 0.5f), fs * 0.5f,
                            true, alpha);
        } else {
            drawRect(dev, Rect(Vec2(fx, fy), Vec2(fs, fs)),
                     Color(c.toggleOnSlider.r, c.toggleOnSlider.g, c.toggleOnSlider.b, alpha));
        }
    } else if (g_uiCtx.switchStyle == 2) {
        // 半圆润（对照使命.py toggleSwitch：小圆角底 10/32h + 圆角方块滑块，每侧边距 4）
        float rad = th * (10.0f / 32.0f);
        float fs = th - 8.0f * g_uiCtx.scale;
        float fx = r.pos.x + r.size.x - fs - 4.0f * g_uiCtx.scale;
        float fy = r.pos.y + 4.0f * g_uiCtx.scale;
        drawRoundedRect(dev, r,
                        Color(c.toggleOnBg.r, c.toggleOnBg.g, c.toggleOnBg.b,
                              220.0f / 255.0f * alpha), rad);
        if (ex > 0) {
            drawSwitchExtra(dev, r, Vec2(fx + fs * 0.5f, fy + fs * 0.5f), fs * 0.5f,
                            true, alpha);
        } else {
            drawRoundedRect(dev, Rect(Vec2(fx, fy), Vec2(fs, fs)),
                            Color(c.toggleOnSlider.r, c.toggleOnSlider.g, c.toggleOnSlider.b, alpha),
                            fs / 3.0f);
        }
    } else {
        drawRoundedRect(dev, r,
                        Color(c.toggleOnBg.r, c.toggleOnBg.g, c.toggleOnBg.b,
                              220.0f / 255.0f * alpha), th * 0.5f);
        if (ex > 0) {
            drawSwitchExtra(dev, r, Vec2(sx + ss * 0.5f, sy + ss * 0.5f), ss * 0.5f,
                            true, alpha);
        } else {
            fillCircle(dev, sx + ss * 0.5f, sy + ss * 0.5f, ss * 0.5f,
                       Color(c.toggleOnSlider.r, c.toggleOnSlider.g, c.toggleOnSlider.b, alpha));
        }
    }
}

void drawToggleStyled(RenderDevice* dev, const Rect& r, bool on, float alpha,
                      int style, int extra) {
    // ====== 开关「特别绘制」族（内部 3..4 = 游戏ID 4..5：机械/渐变）======
    // 全部主题色单源、零裸色；on/off 双态都支持；
    // 由 wctl::drawToggleOn / pctl::drawToggle 在 switchStyle>2 时统一分发到此。
    // 尺寸与 drawToggle 同一基准（u = 胶囊高 / kToggleDesignH），32 高时与旧值逐像素等价。
    ThemeColors& c = currentColors();
    const float th = r.size.y;
    const float u  = th * (1.0f / kToggleDesignH);
    const float bw = u * g_uiCtx.thicknessUser;

    // 手柄（默认：直径 = 高-4、贴两端 2；on=右 off=左）
    float kd = th - 4.0f * u; if (kd < 2.0f * u) kd = 2.0f * u;
    float kx = on ? (r.pos.x + r.size.x - kd - 2.0f * u) : (r.pos.x + 2.0f * u);
    float ky = r.pos.y + 2.0f * u;
    float kcx = kx + kd * 0.5f, kcy = ky + kd * 0.5f;

    Color onSl(c.toggleOnSlider.r, c.toggleOnSlider.g, c.toggleOnSlider.b, alpha);
    Color offSl(c.toggleOffSlider.r, c.toggleOffSlider.g, c.toggleOffSlider.b, alpha);
    Color ac(c.accent.r, c.accent.g, c.accent.b, alpha);
    Color ac2(c.accent2.r, c.accent2.g, c.accent2.b, alpha);
    Color ib(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, alpha);
    Color gb(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, alpha);
    Color bg1(c.bg1.r, c.bg1.g, c.bg1.b, alpha);
    Color bg4(c.bg4.r, c.bg4.g, c.bg4.b, alpha);
    Color knob  = on ? onSl : offSl;

    switch (style) {
    case 3: { // 机械：金属槽（3 条横向纹理）+ 斜面方柄
        drawRoundedRect(dev, r, bg4, 3.0f * u);
        for (int i = 0; i < 3; i++) {
            float ly = r.pos.y + th * (0.25f + 0.25f * (float)i);
            drawLine(dev, r.pos.x + 4.0f * u, ly, r.pos.x + r.size.x - 4.0f * u, ly, 1.0f * u, gb);
        }
        drawRoundedBorder(dev, r, on ? ac : ib, bw, 3.0f * u);
        Rect kr(Vec2(kx, ky), Vec2(kd, kd));
        drawRoundedRect(dev, kr, knob, 2.0f * u);
        drawRoundedBorder(dev, kr, ac, bw, 2.0f * u);
        break; }

    case 4: { // 渐变：整条 accent→accent2 渐变槽 + 高对比实心柄
        drawRoundedGradientRectH(dev, r, ac, ac2, th * 0.5f);
        fillCircle(dev, kcx, kcy, kd * 0.5f, on ? bg1 : Color(1, 1, 1, alpha));
        break; }

    default:
        fillCircle(dev, kcx, kcy, kd * 0.5f, knob);
        break;
    }

    // 扩展图案叠加（ex>0 且 ≠6；6=宝石变色为整体替换，已在上游处理）
    const int ex = (extra >= 0) ? extra : g_uiCtx.switchExtra;
    if (ex > 0 && ex != 6)
        drawSwitchExtra(dev, r, Vec2(kcx, kcy), kd * 0.5f, on, alpha, ex);
}

// ============================================================
// 开关 on/off 双态（三风格单源；页面与悬浮窗共用）
// ============================================================
void drawToggle(RenderDevice* dev, const Rect& r, bool on, float alpha,
                const Color* onCol, bool disabled, int style, int extra,
                const Color* offCol, const Color* hoverCol, const Color* hoverOnCol,
                const Color* knobCol, bool hover) {
    // 风格单源：画板元素自己选了模板就用它（style ≥ 0），没选才跟随 g_uiCtx.switchStyle。
    // 0 胶囊（系统默认）/ 1 方形 / 2 半圆润 / 3..4「特别绘制」族（机械/渐变）→ drawToggleStyled
    const int ss = std::min(std::max(style >= 0 ? style : g_uiCtx.switchStyle, 0), 4);
    if (ss > 2) {
        // 特别绘制族自带图案，不逐色去饱和；禁用态只压透明度（观感上仍是灰淡的禁态）
        drawToggleStyled(dev, r, on, disabled ? alpha * 0.55f : alpha, ss, extra);
        return;
    }
    ThemeColors& c = currentColors();
    // 内边距 / 滑块 / 线宽一律按胶囊高比例派生（u = 高/32，即设计基准 32 高时的 1px）。
    // 原则：固定 `2.0f * scale` 是「32 高」的绝对值，元素框把胶囊放大后它就「锁死」——
    // 大胶囊配 2px 内距、滑块越缩越小、圆角与间距不跟随；按比例则任何尺寸同一观感。
    const float u  = r.size.y * (1.0f / kToggleDesignH);
    const float bw = u * g_uiCtx.thicknessUser;   // 32 高时 = borderWidth()，放大后同比例
    const int ex = (extra >= 0) ? extra : g_uiCtx.switchExtra;   // 图案单源：元素自己的 → 系统
    // 自定义「开」态色：只换底色与描边，滑块仍走主题 toggleOnSlider（保持可读对比）
    const Color onBgC = onCol ? *onCol : c.toggleOnBg;
    const Color onBdC = onCol ? *onCol : c.toggleOnBorder;
    // 三态配色（未设 = 主题）：关闭底色 / 开底色 / 关闭停留 / 开停留（都是整块变，开关不分格）
    const Color offBgC = offCol ? *offCol : c.toggleOffBg;
    const Color offBdC = offCol ? *offCol : c.toggleOffBorder;
    const Color onBgS  = (hover && hoverOnCol) ? *hoverOnCol : onBgC;
    const Color onBdS  = (hover && hoverOnCol) ? *hoverOnCol : onBdC;
    const Color offBgS = (hover && hoverCol) ? *hoverCol : offBgC;
    const Color offBdS = (hover && hoverCol) ? *hoverCol : offBdC;
    // 滑块色（未设 = 主题 on/off 滑块色）：开关放大后滑块最显眼，给一路能让它单独染色
    const Color knobOnC  = knobCol ? *knobCol : c.toggleOnSlider;
    const Color knobOffC = knobCol ? *knobCol : c.toggleOffSlider;
    // 所有颜色的唯一出口：禁用态在这里统一去饱和 + alpha 压 0.55（公式 core/Math.h shadeColor）
    auto col = [alpha, disabled](const Color& k) {
        return disabled ? shadeColor(k, nullptr, true, alpha)
                        : Color(k.r, k.g, k.b, alpha);
    };

    // 宝石变色(6)：底+滑块全由扩展图案绘制（含 on/off 双态底色）
    if (ex == 6) {
        float fs = r.size.y - 8.0f * u;
        float fx = on ? r.pos.x + r.size.x - fs * 0.5f - 4.0f * u
                      : r.pos.x + fs * 0.5f + 4.0f * u;
        drawSwitchExtra(dev, r, Vec2(fx, r.pos.y + r.size.y * 0.5f),
                        fs * 0.5f, on, alpha, ex);
        return;
    }

    if (ss == 1) {
        // 方形（像素街机）：直角底 + 方块滑块（滑块每侧再缩 2px 更轻盈）
        float fs = r.size.y - 6.0f * u;
        float fx = on ? r.pos.x + r.size.x - fs - 3.0f * u : r.pos.x + 3.0f * u;
        float fy = r.pos.y + 3.0f * u;
        drawRect(dev, r, col(on ? onBgS : offBgS));
        drawBorder(dev, r, col(on ? onBdS : offBdS), bw);
        if (ex > 0) {
            drawSwitchExtra(dev, r, Vec2(fx + fs * 0.5f, fy + fs * 0.5f), fs * 0.5f, on, alpha, ex);
        } else {
            drawRect(dev, Rect(Vec2(fx, fy), Vec2(fs, fs)),
                     col(on ? knobOnC : knobOffC));
        }
    } else if (ss == 2) {
        // 半圆润（使命风）：小圆角底(10/32h) + 圆角方块滑块
        float rad = r.size.y * (10.0f / 32.0f);
        float fs = r.size.y - 8.0f * u;
        float fx = on ? r.pos.x + r.size.x - fs - 4.0f * u : r.pos.x + 4.0f * u;
        float fy = r.pos.y + 4.0f * u;
        drawRoundedRect(dev, r, col(on ? onBgS : offBgS), rad);
        drawRoundedBorder(dev, r, col(on ? onBdS : offBdS), bw, rad);
        if (ex > 0) {
            drawSwitchExtra(dev, r, Vec2(fx + fs * 0.5f, fy + fs * 0.5f), fs * 0.5f, on, alpha, ex);
        } else {
            drawRoundedRect(dev, Rect(Vec2(fx, fy), Vec2(fs, fs)),
                            col(on ? knobOnC : knobOffC), fs / 3.0f);
        }
    } else {
        // 系统圆润：胶囊底 + 圆滑块
        // 圆角跟胶囊自身高度走（全圆角 = 高的一半）：开关被元素框放大时它也同比长大，
        // 不再用固定 toggleRadius 像素 —— 否则放大后大胶囊配小圆角，看着就被「锁死」成方角
        float rad = r.size.y * 0.5f;
        drawRoundedRect(dev, r, col(on ? onBgS : offBgS), rad);
        drawRoundedBorder(dev, r, col(on ? onBdS : offBdS), bw, rad);
        float sliderSize = r.size.y - 4.0f * u;
        float sliderX = on ? r.pos.x + r.size.x - sliderSize - 2.0f * u : r.pos.x + 2.0f * u;
        float sliderY = r.pos.y + 2.0f * u;
        if (ex > 0) {
            drawSwitchExtra(dev, r, Vec2(sliderX + sliderSize * 0.5f, sliderY + sliderSize * 0.5f),
                            sliderSize * 0.5f, on, alpha, ex);
        } else {
            drawRoundedRect(dev, Rect(Vec2(sliderX, sliderY), Vec2(sliderSize, sliderSize)),
                            col(on ? knobOnC : knobOffC), sliderSize * 0.5f);
        }
    }
}

} // namespace wctl
} // namespace ui
