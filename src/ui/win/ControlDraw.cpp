// AI生成
// ============================================================
// 交互控件（画板作品）系统绘制 —— 模板表 + 唯一实现
//
// 收编来源：布局编辑页曾在处理器里自己三角拼控件，模板表也散在处理器里。
// 现在：模板表 = ctlDef（唯一数据源）；绘制 = drawCtl（唯一实现）。
//
// 本族不新造画法，全部复用引擎既有实现：
//   开关/滑条/计数器/输入框/复选框/下拉/分段(横) → WinControls 既有原语
//   页签·横/竖 → 顶部圆角/左侧圆角矩形原语
//   进度条 → wctl::drawProgress（随 g_uiCtx.progressStyle 的分段/霓虹/斜纹特别绘制）
//   环形进度 → pctl::drawCircularProgress（同一套环/渐变弧，animTime 定格到 val%）
//   调色板 → 一块色块（口）；按下由布局页打开系统取色窗 color_picker（颜色写回 tint）
//   窗口功能按钮 → wbtn::drawIconBtnBg + wctl::drawCloseBtn（与窗口 chrome 同配色）
//   分割线 → 系统分割器 SplitterSystem 的统一视觉（drawSplitterVisual）
//   滚轮容器/沙盘/格子/文本按钮 → 由上述圆角/边框/渐变原语按系统常量组合
// 于是圆润(radiusScale)、线宽(borderWidth)、主题色(currentColors)、风格模板
// 全部自动跟随系统；抗锯齿由 SDF 图元自带。
//
// 为什么单独一个 .cpp：本文件要调「页面控件库 pctl」（进度/环/分段），
// 而 WinControls.h 属窗口层公共头，不能反向依赖 page 层；故把本族实现
// 放在窗口层这个「系统组合件」里，头文件仍只声明 CtlKind/CtlDef/CtlSpec。
//
// 旋转/翻折/缩放：SDF 图元按屏幕坐标求距离场，只能轴对齐。转过/翻过的块走
// 引擎既有的「顶点投影 + 页面坐标 SDF」两个开关（倾斜页面同一套能力）：
// 顶点由 ctlProject 从「块内局部坐标」投影到屏幕，片元再用逆仿射变回局部
// 坐标比对 SDF 矩形——所以转过的控件也是正确软边，不是轴对齐贴片。
// ============================================================
#include "WinControls.h"
#include "CtlParams.h"       // 颜色参数串解析（colorParamRead）+ 专属参数表
#include "StyleTpl.h"        // 风格「游戏ID → 内部 0 基值」唯一换算（tpl::internalOf）
#include "SplitterSystem.h"  // 分割线视觉唯一实现（drawSplitterVisual，系统侧）
#include "WindowButtons.h"
#include "WinHandlers.h"
#include "UiContext.h"
#include "../Element.h"
#include "ImageSystem.h"     // 超级按钮内容图（元件那套 png 绘制）
#include "../Font.h"
#include "../Theme.h"
#include "../page/PageControls.h"
#include "../../core/Math.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include "ControlDraw_Internal.h"

namespace ui {
namespace wctl {
using namespace detail;

// 专属「颜色」参数没设过时 = 跟随主题：这里给面板/调色板一个「现在长什么样」的预览色。
// 取值按绘制侧「未指定 → 用哪个主题字段」对齐（改主题这三处和控件一起变）。
Color paramDefaultColor(int id, int kind) {
    const ThemeColors& c = currentColors();
    // 分段/页签的「常态色（集体）」没设过 = 不铺底，看上去就是轨道的 tabBg，
    // 所以预览色也得给 tabBg（不然色块显示开关关闭色，和实际不一致）
    const bool segTab = (kind == CTL_SEGMENTED || kind == CTL_SEG_V ||
                         kind == CTL_TAB_H || kind == CTL_TAB_V);
    switch (id) {
    case P_TEXT_COLOR:        return c.text;
    case P_CTL_COLOR:         return c.toggleOnBg;
    case P_BTN_COLOR:         return c.btnBg1;
    case P_HOVER_COLOR:       return c.btnHover1;
    case P_HOVER_TEXT:        return c.btnText;
    case P_SEL_BG:            return c.accent;
    case P_SEL_TEXT_COLOR:    return c.btnText;
    case P_HOVER_SEL_BG:      return c.accent;
    case P_HOVER_SEL_TEXT:    return c.btnText;
    case P_OFF_BG:            return segTab ? c.tabBg : c.toggleOffBg;
    case P_TRACK_COLOR:       return c.sliderGroove;
    case P_FILL_COLOR:        return c.accent;
    case P_KNOB_COLOR:        return c.accent;
    case P_TICK_COLOR:        return c.accent;
    case P_CELL_COLOR:        return c.listBg;
    case P_FOLD_CARD:         return surfaceCard(c);
    case P_FOLD_HEADBG:       return surfaceCardHover(c);
    case P_FOLD_BODY:         return surfaceCard(c);
    case P_FOLD_MARKC:        return c.accent;
    // 超级按钮三层内容：乘色类（主图 / 副图）没设过 = 白色（乘色中立，图保持原色）；
    // 文本色没设过 = 主题文字色（与正文同一支）。
    case P_SUP2_TINT:
    case P_SUP2_HOVER:
    case P_SUP_TINT:          return Color(1.0f, 1.0f, 1.0f, 1.0f);
    case P_SUP_TCOLOR:
    case P_SUP_THOVER:        return c.text;
    case P_SUP_TSHCOLOR:
    case P_SUP_TSTROKEC:      return Color(0.0f, 0.0f, 0.0f, 1.0f);
    default:                  return c.accent;
    }
}

using BFn = void (BCtx::*)();
struct BKind { int kind; BFn draw; };
static const BKind kBodies[] = {
    { CTL_SWITCH, &BCtx::b1 },
    { CTL_SLIDER, &BCtx::b2 },
    { CTL_COUNTER, &BCtx::b3 },
    { CTL_INPUT, &BCtx::b4 },
    { CTL_CHECK, &BCtx::b5 },
    { CTL_DROPDOWN, &BCtx::b6 },
    { CTL_SEGMENTED, &BCtx::b7 },
    { CTL_SEG_V, &BCtx::b8 },
    { CTL_TAB_H, &BCtx::b9 },
    { CTL_TAB_V, &BCtx::b10 },
    { CTL_PROGRESS, &BCtx::b11 },
    { CTL_RING, &BCtx::b12 },
    { CTL_PALETTE, &BCtx::b13 },
    { CTL_WINBTNS, &BCtx::b14 },
    { CTL_TEXTBTN, &BCtx::b15 },
    { CTL_CELLS, &BCtx::b16 },
    { CTL_SCROLLBOX, &BCtx::b17 },
    { CTL_SANDBOX, &BCtx::b18 },
    { CTL_DIVIDER, &BCtx::b19 },
    { CTL_BUTTON, &BCtx::b20 },
    { CTL_SUPER_BTN, &BCtx::b21 },
    { CTL_FOLD, &BCtx::b22 },
    { CTL_FOLD_FRAME, &BCtx::b23 },
    { CTL_OPTION_SWITCH, &BCtx::b24 },
};

void drawCtlBody(RenderDevice* dev, const Rect& box, const CtlSpec& spec,
                 int kind, Font* f, float zoomPass) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const float a = spec.alpha;
    const std::string label = spec.label ? spec.label : "";
    // 字号只按「块高」给，**禁止再乘 zoom**：drawCtl 非 1:1 时把整块顶点交给 ctlProject 投影，
    // 文字四边形也在其中，字已经跟着视口等比缩放了 —— 字号再乘一次 = 双重缩放（放大翻倍、缩小也翻倍）。
    // 换逻辑像素走 textPxForBlock（共用 0.46 比例核，仅去掉浮窗的 11px 可读地板）。
    const float px  = textPxForBlock(box.size.y, kCtlTextOfH);
    const Color ink (c.text.r, c.text.g, c.text.b, a);
    const Color btnT(c.btnText.r, c.btnText.g, c.btnText.b, a);
    const float gap = 8.0f * s;
    // 专属「文字颜色」：设过就用（画板各控件的文字色），否则跟随系统令牌
    const Color inkCustom(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * a);
    const Color* inkP = spec.hasTextColor ? &inkCustom : nullptr;
    // 四态文字色（常态 → 停留 → 选中/开启 → 停留+选中）：优先级 停留+选中 > 选中 > 停留 > 常态
    const Color hoverT(spec.hoverText.r, spec.hoverText.g, spec.hoverText.b, spec.hoverText.a * a);
    const Color selT(spec.selText.r, spec.selText.g, spec.selText.b, spec.selText.a * a);
    const Color hoverSelT(spec.hoverSelText.r, spec.hoverSelText.g, spec.hoverSelText.b, spec.hoverSelText.a * a);
    const Color* t4 = inkP;
    if (spec.hover && spec.hasHoverText) t4 = &hoverT;
    if (spec.on && spec.hasSelText) t4 = &selT;
    if (spec.on && spec.hover && spec.hasHoverSelText) t4 = &hoverSelT;
    // 三态配色（未设 = 主题）：常态底色 / 停留 / 选中(开启) / 停留+选中
    const bool hov = spec.hover;
    const Color offC(spec.offColor.r, spec.offColor.g, spec.offColor.b, a);
    const Color selC(spec.selColor.r, spec.selColor.g, spec.selColor.b, a);
    const Color hovC(spec.hoverColor.r, spec.hoverColor.g, spec.hoverColor.b, a);
    const Color hovSelC(spec.hoverSelColor.r, spec.hoverSelColor.g, spec.hoverSelColor.b, a);
    const Color knobC(spec.knobColor.r, spec.knobColor.g, spec.knobColor.b, a);

    BCtx b{dev, box, spec, f, zoomPass, c, s, a, label, px, ink, btnT, gap,
           inkCustom, inkP, hoverT, selT, hoverSelT, t4, hov, offC, selC, hovC, hovSelC, knobC};
    for (const BKind& row : kBodies) {
        if (row.kind == kind) { (b.*row.draw)(); return; }
    }
    // 未登记的类型 = 什么都不画（与原 default: break 一致）
}

// ---- CTL_SWITCH
void BCtx::b1() {
        // 尺寸一个基准：胶囊高 = 块高 × 0.62 × 按钮大小，宽 = 高 × 56/32（系统设计比）。
        // 拉高拉宽、缩放到多大都是同一套比例，胶囊既不会被块宽压扁，内边距也不会「锁死」
        const float ph = std::min(box.size.y, box.size.y * kSwitchHOfBlock * spec.toggleScale);
        const float pw = ph * kSwitchAspect;                       // 纯等比，不吃块宽
        const float gapSw = box.size.y * kCtlGapOfH;                // 与「字↔控件」同一比例
        // 文字位置 0/1 = 左/右、2 = 不显示；开关位置 0 左 / 1 右（开关本体强制显示）
        const int lp = std::min(2, std::max(0, spec.labelPos));
        const int cp = (spec.ctlPos == 0) ? 0 : 1;
        const bool hasText = (lp <= 1) && !label.empty();
        const bool labelLeft = (lp == 0);
        const bool ctlLeft   = (cp == 0);
        const float cy = box.pos.y + (box.size.y - ph) * 0.5f;
        // 开关贴它自己那一侧
        const float cx = ctlLeft ? box.pos.x : (box.pos.x + box.size.x - pw);
        float tx = box.pos.x, tw = box.size.x;
        int align = 0;
        if (hasText) {
            if (labelLeft == ctlLeft) {               // 同一侧：开关贴边，文字排在它内侧
                if (ctlLeft) {                        // 都在左：开关在左，文字在右半段，左对齐
                    tx = cx + pw + gapSw;
                    tw = box.size.x - (tx - box.pos.x);
                    align = 0;
                } else {                              // 都在右：开关在右，文字在左半段，右对齐
                    tw = (cx - box.pos.x) - gapSw;
                    align = 2;
                }
            } else if (labelLeft) {                   // 分两侧：文字贴它自己那一侧，另一条给开关
                tw = (cx - box.pos.x) - gapSw;
                align = 0;
            } else {
                tx = cx + pw + gapSw;
                tw = box.size.x - (tx - box.pos.x);
                align = 2;
            }
        }
        if (hasText) {
            const Color tInk = t4 ? *t4 : ink;
            // 禁用演示：文字与开关一起灰化（公式单源 shadeColor，drawToggle 内部同一套）
            drawTextScaled(dev, f, label.c_str(),
                           Rect(Vec2(tx, box.pos.y), Vec2(std::max(0.0f, tw), box.size.y)),
                           shadeColor(tInk, nullptr, spec.disabled, 1.0f),
                           px * spec.textScale, align);
        }
        // 开关色：关闭(P_OFF_BG) / 开启(P_CTL_COLOR) / 停留 / 开启停留 / 滑块
        const Color onC(spec.onColor.r, spec.onColor.g, spec.onColor.b, a);
        drawToggle(dev, Rect(Vec2(cx, cy), Vec2(pw, ph)), spec.on, a,
                   spec.hasOnColor ? &onC : nullptr, spec.disabled,
                   spec.swStyle, spec.swExtra,
                   spec.hasOffColor ? &offC : nullptr,
                   spec.hasHoverColor ? &hovC : nullptr,
                   spec.hasHoverSelColor ? &hovSelC : nullptr,
                   spec.hasKnobColor ? &knobC : nullptr,
                   hov);
}

// ---- CTL_SLIDER
void BCtx::b2() {
        // 文本宽度按**实测字宽**给（不再固定 0.28 块宽）：右侧不会留一大片空位，
        // 轨道吃「块宽 − 字宽 − 间距」；位置可换「文本｜滑动条」/「滑动条｜文本」。
        const int vm = spec.showVal;                     // 0 不显示 / 1 百分比 / 2 分数 / 3 数值
        const bool showVal = (vm >= 1 && vm <= 3);
        // 显示值位置 0 文本在左 / 1 文本在右 / 2 值在滑块内（按钮按字宽加宽）
        const bool inKnob = (spec.valPos == 2);
        const int vp = (spec.valPos == 0) ? 0 : 1;
        const float t = std::min(100.0f, std::max(0.0f, spec.val)) * 0.01f;
        char buf[40] = { 0 };
        float valW = 0.0f;
        if (showVal) {
            // 显示值：min/max 由属性页给，按滑块位置自动算，只做显示（不影响滑动位置本身）
            const float v = spec.valMin + (spec.valMax - spec.valMin) * t;
            if (vm == 1)      snprintf(buf, sizeof(buf), "%.2f%%", v);   // 10.22%
            else if (vm == 2) snprintf(buf, sizeof(buf), "%d/%d", (int)std::lround(v),
                                       (int)std::lround(spec.valMax));   // 10/46
            else              snprintf(buf, sizeof(buf), "%.2f", v);      // 10.22
            if (!inKnob) {
                valW = measureTextScaled(f, buf, px * spec.textScale);
                const float capW = box.size.x * 0.60f;   // 极端长文本不让它吃掉整条
                if (valW > capW) valW = capW;
            }
        }
        const float gapW = box.size.x * std::max(0.0f, spec.valGap);
        float gx = box.pos.x, gw = box.size.x, vx = box.pos.x;
        if (showVal && !inKnob) {
            gw -= valW + gapW;
            if (gw < 4.0f) gw = 4.0f;
            if (vp == 0) gx += valW + gapW;              // 文本在左 → 轨道右移
            vx = (vp == 0) ? box.pos.x : (box.pos.x + box.size.x - valW);
        }
        // 条高口径与进度条**完全同一套算法**（存储/参数各管各的，比例核共用）：
        //   块内 = 块高 × 1.0（等值于元素框：上下也填满，不再留一半空）
        //   屏幕 = min(10px × scale, 块高 × 0.62)（页面历史观感）
        const float th = (zoomPass > 0.0f) ? (box.size.y * 1.0f)
                                           : std::min(kPageThinCtl * s, box.size.y * 0.62f);
        const int st = (spec.slStyle >= 0) ? spec.slStyle : -1;
        const float tpx = px * ((spec.textScale > 0.05f) ? spec.textScale : 1.0f);
        // 值在滑块内：中间档没有 `|间隔| 中间区域 |间隔|` 这种左右排布了，
        // 但「文字间距」不作废 —— 它改成**胶囊到槽两端的留白**（块宽百分比；0 = 自动取 条高×0.55）。
        if (showVal && inKnob) {
            float inset = th * 0.55f;
            if (spec.valGap > 0.001f) inset = box.size.x * spec.valGap;
            if (box.size.x > inset * 3.0f) { gx += inset; gw -= inset * 2.0f; }
        }
        // 专属配色：轨道 / 填充 / 滑块 / 停留填充 / 停留滑块（未设 = 主题）
        const Color trkC(spec.trackColor.r, spec.trackColor.g, spec.trackColor.b, a);
        const Color filC(spec.fillColor.r, spec.fillColor.g, spec.fillColor.b, a);
        // 「滑块内」：值文字交给 drawSlider 画进加宽胶囊（字号按块高派生，色可自定义或自动对比）
        const char* kText = (showVal && inKnob) ? buf : nullptr;
        const Color* kTextCol = (kText && spec.hasTextColor) ? &inkCustom : nullptr;
        drawSlider(dev, Rect(Vec2(gx, box.pos.y + (box.size.y - th) * 0.5f),
                             Vec2(gw, th)),
                   t, hov, spec.disabled ? a * 0.55f : a, 1.0f, st, th, spec.knobScale,
                   spec.hasTrackColor ? &trkC : nullptr,
                   spec.hasFillColor ? &filC : nullptr,
                   spec.hasKnobColor ? &knobC : nullptr,
                   spec.hasHoverColor ? &hovC : nullptr,
                   spec.hasHoverSelColor ? &hovSelC : nullptr,
                   kText, tpx, kTextCol, spec.roundMode, spec.roundVal, &box);
        if (showVal && !inKnob) {
            const Color* vt = spec.hasTextColor ? &inkCustom : nullptr;
            if (hov && spec.hasHoverText) vt = &hoverT;
            const Color tInk = vt ? *vt : ink;
            drawTextScaled(dev, f, buf,
                           Rect(Vec2(vx, box.pos.y), Vec2(valW, box.size.y)),
                           shadeColor(tInk, nullptr, spec.disabled, 1.0f),
                           px * spec.textScale, vp == 0 ? 2 : 0);
        }
}

// ---- CTL_COUNTER
void BCtx::b3() {
        const float bw = std::min(box.size.x * 0.24f, box.size.y * 1.1f);
        const Rect minus(box.pos, Vec2(bw, box.size.y));
        const Rect val(Vec2(box.pos.x + bw, box.pos.y), Vec2(box.size.x - bw * 2.0f, box.size.y));
        const Rect plus(Vec2(box.pos.x + box.size.x - bw, box.pos.y), Vec2(bw, box.size.y));
        char buf[32]; snprintf(buf, sizeof(buf), "%.0f", spec.val);
        // 专属：文字大小（textBase 倍率）、文字颜色（数值色）
        drawStepper(dev, minus, val, plus, buf, false, false, f, g_uiCtx.bigFont,
                    false, false, -1, false,
                    kWinFontScale * spec.textScale, inkP,
                    spec.roundMode, spec.roundVal);
}

// ---- CTL_OPTION_SWITCH
void BCtx::b24() {
        // 选项切换器：左 < | 当前选项文字 | 右 >（wctl::drawOptionSwitch 唯一画法）
        const float bw = std::min(box.size.y * 1.1f, box.size.x * 0.20f);
        const Rect left(box.pos, Vec2(bw, box.size.y));
        const Rect right(Vec2(box.pos.x + box.size.x - bw, box.pos.y), Vec2(bw, box.size.y));
        const Rect val(Vec2(box.pos.x + bw, box.pos.y),
                       Vec2(std::max(1.0f, box.size.x - bw * 2.0f), box.size.y));
        std::string show = label;
        if (spec.listItems && spec.listN > 0) {
            int si = spec.idx % spec.listN;
            if (si < 0) si += spec.listN;
            if (spec.listItems[si] && spec.listItems[si][0]) show = spec.listItems[si];
        }
        bool hl = false, hr = false;
        if (hov && spec.hoverN.x >= 0.0f && box.size.x > 0.001f) {
            const float f = bw / box.size.x;
            hl = spec.hoverN.x <= f;
            hr = spec.hoverN.x >= 1.0f - f;
        }
        const Color vcol(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * a);
        drawOptionSwitch(dev, left, val, right, show.c_str(), hl, hr, f, g_uiCtx.bigFont,
                         kWinFontScale * spec.textScale,
                         spec.hasTextColor ? &vcol : nullptr,
                         spec.roundMode, spec.roundVal);
}
// ---- CTL_INPUT
void BCtx::b4() {
        drawInput(dev, box, "", label.c_str(), false, false, a,
                  px * spec.textScale, -1, inkP,
                  spec.roundMode, spec.roundVal);
}

// ---- CTL_CHECK
void BCtx::b5() {
        // 方框：块内等值于元素框（边高 = 块高，左右不够才收）；页面路径仍按 10px 细控件基准
        float sz = std::min(box.size.y, box.size.x * 0.5f);
        if (zoomPass <= 0.0f) sz = std::min(sz, kPageThinCtl * s);
        const Rect sq(Vec2(box.pos.x, box.pos.y + (box.size.y - sz) * 0.5f), Vec2(sz, sz));
        const Color tickC(spec.tickColor.r, spec.tickColor.g, spec.tickColor.b, a);
        drawCheck(dev, sq, spec.on, hov, a, 0,
                  spec.hasOffColor ? &offC : nullptr,
                  spec.hasSelColor ? &selC : nullptr,
                  spec.hasTickColor ? &tickC : nullptr,
                  spec.hasHoverColor ? &hovC : nullptr,
                  spec.hasHoverSelColor ? &hovSelC : nullptr);
        drawTextScaled(dev, f, label.c_str(),
                       Rect(Vec2(sq.pos.x + sz + gap, box.pos.y),
                            Vec2(std::max(1.0f, box.size.x - sz - gap), box.size.y)),
                       t4 ? *t4 : ink, px * spec.textScale, 0);
}

// ---- CTL_DROPDOWN
void BCtx::b6() {
        // 选项列表是专属参数：有选项就显示当前项，没有就显示占位文字（label）
        std::string show = label;
        if (spec.listItems && spec.listN > 0) {
            const int si = std::min(std::max(spec.idx, 0), spec.listN - 1);
            if (spec.listItems[si] && spec.listItems[si][0]) show = spec.listItems[si];
        }
        // 专属：文字大小（预览字号倍率）、文字颜色（预览文字色）
        // 专属：风格（0 跟随系统 → g_uiCtx.dropdownStyle；1..3 = StyleTpl 的 dropdown 游戏ID）
        // 换算只走 tpl::internalOf（内部 0 基值：0 系统默认 / 1 圆角胶囊 / 2 空心描边）
        int ds = tpl::internalOf(spec.ddStyle, g_uiCtx.dropdownStyle);
        ds = std::min(2, std::max(0, ds));
        // 字号仍由画法按控件高换算（不收外部字号，避免块内单位再换一次导致忽大忽小）
        // 几何：一条公式「控件高 / 32」派生（块内与屏幕同一套），块内再把描边兜到 ≥1 屏幕像素
        drawDropdownButton(dev, box, show.c_str(), false, false, a, f, ds,
                           inkP, spec.textScale, zoomPass,
                           spec.roundMode, spec.roundVal);
}

// ---- CTL_SEGMENTED
void BCtx::b7() {
        drawSegmented(dev, box, spec, label, f, false);
}

// ---- CTL_SEG_V
void BCtx::b8() {
        drawSegmented(dev, box, spec, label, f, true);
}

// ---- CTL_TAB_H
void BCtx::b9() {
        drawTabs(dev, box, spec, label, f, false, zoomPass);
}

// ---- CTL_TAB_V
void BCtx::b10() {
        drawTabs(dev, box, spec, label, f, true, zoomPass);
}

// ---- CTL_PROGRESS
void BCtx::b11() {
        // 条高：与滑动条一字不差同一公式（块内满框、屏幕 10px 基准）
        const float bh = (zoomPass > 0.0f) ? (box.size.y * 1.0f)
                                           : std::min(kPageThinCtl * s, box.size.y * 0.62f);
        const float t = std::min(100.0f, std::max(0.0f, spec.val)) * 0.01f;
        const float tpx = px * ((spec.textScale > 0.05f) ? spec.textScale : 1.0f);
        const bool show = (spec.showPct != 0);
        char buf[16] = { 0 };
        if (show) snprintf(buf, sizeof(buf), "%.0f%%", t * 100.0f);
        const int tp = spec.textPos;                     // 0 左 / 1 右 / 2 居中（跟填充头）
        Rect groove(Vec2(box.pos.x, box.pos.y + (box.size.y - bh) * 0.5f),
                    Vec2(box.size.x, bh));
        // 居中：槽两端只留「条高 × 0.55」的固定边距（不随字宽增长），胶囊圆心跟填充头，
        // 贴边时整体夹在元素框内 —— 与滑动条「居中（滑块内）」同一口径。
        if (show && tp == 2 && box.size.x > bh * 1.65f) {
            groove.pos.x += bh * 0.55f;
            groove.size.x -= bh * 1.1f;
        }
        const Color trkC = spec.hasTrackColor
            ? Color(spec.trackColor.r, spec.trackColor.g, spec.trackColor.b, a)
            : Color(c.sliderGroove.r, c.sliderGroove.g, c.sliderGroove.b, 200.0f / 255.0f * a);
        const Color filC = spec.hasFillColor
            ? Color(spec.fillColor.r, spec.fillColor.g, spec.fillColor.b, a)
            : Color(c.accent.r, c.accent.g, c.accent.b, a);
        const Color knbC = spec.hasKnobColor
            ? Color(spec.knobColor.r, spec.knobColor.g, spec.knobColor.b, a)
            : Color(c.accent.r, c.accent.g, c.accent.b, a);
        const Color ptc(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * a);
        // 模板：0 跟随系统 / 其余为滑块模板；默认档才吃「圆润值」（其它档有自己的形状）
        const int st = (spec.slStyle >= 0) ? spec.slStyle : -1;
        wctl::drawSlider(dev, groove, t, false, a, 1.0f, st, bh, 1.0f,
                         spec.hasTrackColor ? &trkC : nullptr,
                         spec.hasFillColor ? &filC : nullptr,
                         spec.hasKnobColor ? &knbC : nullptr,
                         nullptr, nullptr,
                         (show && tp == 2) ? buf : nullptr, tpx,
                         spec.hasTextColor ? &ptc : nullptr,
                         spec.roundMode, spec.roundVal, &box);
        // 左 / 右：文字按钮贴在那端不动（居中档的按钮已由 drawSlider 的「值画在滑块内」画出）
        if (show && tp != 2) {
            // 形随模板：圆角 / 留白 / 加宽 / 描边 / 白芯都取 sliderChipSkinOf（与滑块内同一套）
            const int ssRes = (st >= 0) ? st : g_uiCtx.sliderStyle;
            const wctl::SliderChipSkin chip = wctl::sliderChipSkinOf(ssRes);
            const float fpx = wctl::sliderKnobTextFont(f, buf, tpx, bh, box.size.x);
            const float ch  = wctl::sliderKnobTextH(fpx, bh);
            const float bw  = wctl::sliderKnobTextW(f, buf, tpx, bh, box.size.x,
                                                    chip.padK, chip.widenK);
            const float bx = (tp == 0) ? box.pos.x
                                       : (box.pos.x + box.size.x - bw);
            const float by = groove.pos.y + (bh - ch) * 0.5f;
            const float rad2 = ch * chip.roundK;
            const Rect btn(Vec2(bx, by), Vec2(bw, ch));
            const Color fill = (chip.whiteFill && !spec.hasKnobColor)
                ? Color(1, 1, 1, a) : knbC;
            drawRoundedRect(dev, btn, fill, rad2);
            if (chip.border) {
                const float lw = std::max(1.0f, ch * 0.045f);
                drawRoundedBorder(dev, btn,
                                  Color(c.accent.r, c.accent.g, c.accent.b, a), lw, rad2);
            }
            const Color autoT = textOnAccent(fill, c.text);
            const Color tcol = spec.hasTextColor ? ptc : Color(autoT.r, autoT.g, autoT.b, a);
            drawTextScaled(dev, f, buf, btn, tcol, fpx, 1);
        }
}

// ---- CTL_RING

// 矢量图形当图标：`shape:xxx` → 用画板同一套原语画出来（图标窗与控件槽位共用这一份）。

bool drawShapeIcon(RenderDevice* dev, const char* value, const Rect& box, float alpha,
                   const Color& tint) {
    if (!value || std::strncmp(value, "shape:", 6) != 0) return false;
    const std::string k(value + 6);
    const float side = std::min(box.size.x, box.size.y) * 0.66f;
    if (side < 1.0f) return true;
    const float cx = box.pos.x + box.size.x * 0.5f;
    const float cy = box.pos.y + box.size.y * 0.5f;
    const float r  = side * 0.5f;
    const Color ink(tint.r, tint.g, tint.b, alpha);
    if (k == "square") {
        drawRoundedRect(dev, Rect(Vec2(cx - r, cy - r), Vec2(side, side)), ink, side * 0.18f);
    } else if (k == "circle") {
        fillCircle(dev, cx, cy, r, ink);
    } else if (k == "capsule") {
        // 胶囊：左右半圆 + 中间方形（高 = 图标短边的 0.66，宽铺到框的 92%，圆角 = 高的一半）
        const float w = std::max(side, box.size.x * 0.92f);
        drawRoundedRect(dev, Rect(Vec2(cx - w * 0.5f, cy - r), Vec2(w, side * 1.0f)), ink, r);
    } else if (k == "diamond") {
        ui::fillRoundedPolygon(dev, Vec2(cx, cy), Vec2(r, r), 0.0f, 4, 0.0f, r * 0.10f, true, ink);
    } else if (k == "star" || k == "arrow") {
        ui::fillPresetShape(dev, Vec2(cx, cy), Vec2(r, r), 0.0f,
                            (k == "star") ? ui::kPresetStar : ui::kPresetArrow, 0.0f, true, ink);
    } else if (k == "triangle" || k == "polygon") {
        // 三角 / 六边形：与画板同一套顶点规则（单位圆 → 包围盒归一化铺满）
        const int n = (k == "triangle") ? 3 : 6;
        Vec2 u[6];
        float minx = 1e30f, maxx = -1e30f, miny = 1e30f, maxy = -1e30f;
        for (int i = 0; i < n; i++) {
            const float th = -1.5707963f + (float)i * 6.2831853f / (float)n;
            u[i] = Vec2(std::cos(th), std::sin(th));
            minx = std::min(minx, u[i].x); maxx = std::max(maxx, u[i].x);
            miny = std::min(miny, u[i].y); maxy = std::max(maxy, u[i].y);
        }
        const float ox = (minx + maxx) * 0.5f, oy = (miny + maxy) * 0.5f;
        const float sx = (maxx - minx > 1e-5f) ? 2.0f / (maxx - minx) : 1.0f;
        const float sy = (maxy - miny > 1e-5f) ? 2.0f / (maxy - miny) : 1.0f;
        Vec2 pts[6];
        for (int i = 0; i < n; i++)
            pts[i] = Vec2(cx + r * (u[i].x - ox) * sx, cy + r * (u[i].y - oy) * sy);
        fillPolygon(dev, pts, n, ink);
    } else {
        return false;                                  // 不认识的形状：当没设，调用方退回 png
    }
    return true;
}

// ====== 窗口按钮（CTL_WINBTNS）布局单源：解析 / 排序 / 排布 ======
// 放匿名命名空间外：头文件声明在 wctl，绘制（drawCtlBody）与运行时命中（页面窗 ✕）
// 必须链接到同一份，禁止各写一遍。
// 名称 → 内置图标键（中文名也认，面板存的就是中文名）
static std::string winBtnsKeyOfName(const std::string& nm) {
    if (nm == "close" || nm == u8"关闭" || nm == u8"叉") return "close";
    if (nm == "min"   || nm == u8"最小化" || nm == u8"最小") return "min";
    if (nm == "max"   || nm == u8"最大化" || nm == u8"最大") return "max";
    return std::string();
}

int winBtnsParse(const CtlSpec& spec, std::vector<WinBtnDef>& out) {
    out.clear();
    bool pSeen[3] = { false, false, false };   // 参数里是否已经存在这三颗预设（禁用也算存在）
    auto trimS = [](std::string x) {
        while (!x.empty() && (x.front() == ' ' || x.front() == '\t')) x.erase(x.begin());
        while (!x.empty() && (x.back()  == ' ' || x.back()  == '\t')) x.pop_back();
        return x;
    };
    auto readCol = [](const std::string& sIn, Color& o) {
        std::string t = sIn;
        while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.erase(t.begin());
        while (!t.empty() && (t.back()  == ' ' || t.back()  == '\t')) t.pop_back();
        if (t.empty()) return false;
        int tok = 0; Color rgb(1, 1, 1, 1);
        if (!colorParamRead(&t, tok, rgb)) return false;
        o = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
        return true;
    };
    if (spec.btnItems && spec.btnN > 0) {
        for (int i = 0; i < spec.btnN; i++) {
            std::string line = spec.btnItems[i] ? spec.btnItems[i] : "";
            // 全角竖线也当分隔符（手输时很容易打成 ｜）
            for (size_t q = 0; (q = line.find(u8"｜", q)) != std::string::npos; ) line.replace(q, 3, "|");
            WinBtnDef b;
            // 按 | 切六段：名称 | 底 | 停留 | 图标色 | png 路径 | 启动
            std::string f[6];
            int fi = 0;
            for (char ch : line) {
                if (ch == '|') { if (fi < 5) fi++; continue; }
                f[fi] += ch;
            }
            b.icon = trimS(f[0]);
            if (b.icon.empty()) b.icon = "close";
            b.png  = trimS(f[4]);
            b.hb = readCol(f[1], b.bg);
            b.hh = readCol(f[2], b.hv);
            b.hi = readCol(f[3], b.ik);
            b.key = winBtnsKeyOfName(b.icon);
            // 顺序固定、排布不留空隙：禁用的那颗直接从这一排去掉，回到启用位固定
            if (b.key == "close") pSeen[0] = true;
            else if (b.key == "min") pSeen[1] = true;
            else if (b.key == "max") pSeen[2] = true;
            if (!(trimS(f[5]) == "0")) out.push_back(b);
        }
    }
    // 系统预设永远齐三颗（参数里一条都没有才补默认）：关闭 / 最小化 / 最大化
    {
        const char* const kPKeys[3] = { "close", "min", "max" };
        for (int p = 0; p < 3; p++) {
            if (pSeen[p]) continue;
            WinBtnDef b;
            b.icon = kPKeys[p];
            b.key  = kPKeys[p];
            out.insert(out.begin(), b);
        }
    }
    // 排列（左 → 右）：自定义按钮在左，系统预设固定靠右：最大化 → 最小化 → 关闭
    {
        std::vector<WinBtnDef> sorted;
        sorted.reserve(out.size());
        for (auto& b : out) if (b.key.empty()) sorted.push_back(b);
        const char* const kPOrder[3] = { "max", "min", "close" };
        for (int p = 0; p < 3; p++)
            for (auto& b : out)
                if (b.key == kPOrder[p]) sorted.push_back(b);
        out.swap(sorted);
    }
    return (int)out.size();
}

void winBtnsRects(const Rect& box, int count, Rect* out) {
    if (count <= 0 || !out) return;
    const int   nb = count;
    // 一排塞得下：单位宽 = 钮 + 0.18 缝
    const float unit = (float)nb + 0.18f * (float)(nb - 1);
    const float bh = std::min(box.size.y, box.size.x / unit);
    const float gg = bh * 0.18f;
    const float x0 = box.pos.x + box.size.x - (bh * (float)nb + gg * (float)(nb - 1));
    const float y0 = box.pos.y + (box.size.y - bh) * 0.5f;
    for (int i = 0; i < nb; i++)
        out[i] = Rect(Vec2(x0 + (bh + gg) * (float)i, y0), Vec2(bh, bh));
}

int ctlCount() { return (int)CTL_COUNT; }

void drawCtl(RenderDevice* dev, const CtlSpec& spec) {
    if (!dev) return;
    if (spec.size.x < 2.0f || spec.size.y < 2.0f) return;
    const int kind = std::min(std::max(spec.kind, 0), (int)CTL_COUNT - 1);
    Font* f = spec.font ? spec.font : g_uiCtx.font;

    const float zoom = (spec.zoom > 1e-4f) ? spec.zoom : 1e-4f;
    const bool plain = (spec.angle == 0.0f && !spec.flipH && !spec.flipV &&
                        std::fabs(zoom - 1.0f) < 1e-4f);
    if (plain) {
        // 轴对齐 + 1:1（悬浮窗内容、卡片预览）：直接用屏幕矩形画，零额外状态
        drawCtlBody(dev, Rect(Vec2(spec.center.x - spec.size.x * 0.5f,
                                   spec.center.y - spec.size.y * 0.5f), spec.size), spec, kind, f, 0.0f);
        return;
    }
    // 缩放 / 旋转 / 翻折：块内用「设计尺寸」画（原点在块中心），
    // 顶点按 zoom·R·F 投影到屏幕，片元再按逆仿射回到设计坐标求 SDF，软边不变
    CtlAffine aff;
    aff.cx = spec.center.x; aff.cy = spec.center.y;
    const float rad = spec.angle * kPi / 180.0f;
    aff.ca = std::cos(rad); aff.sa = std::sin(rad);
    aff.zoom = zoom;
    aff.fh = spec.flipH;    aff.fv = spec.flipV;

    float inv[9];
    ctlInverse(aff, inv);
    dev->setVertexProjector(&ctlProject, &aff);
    dev->setPageTransform(true, inv);
    drawCtlBody(dev, Rect(Vec2(-spec.size.x * 0.5f, -spec.size.y * 0.5f), spec.size),
                spec, kind, f, zoom);
    dev->setPageTransform(false, nullptr);
    dev->setVertexProjector(nullptr, nullptr);
}

} // namespace wctl
} // namespace ui