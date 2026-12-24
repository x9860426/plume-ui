// ControlDraw_Bodies.cpp：控件分支画法 b12~b23（从 ControlDraw.cpp 拆出，行数上限 ≤1000，纯搬家）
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

// ---- 滚轮容器滚动条几何发布（绘制 → 命中/拖动，单源）----
// 一帧里可能画到多个滚轮容器（容器里再套容器），所以按 ownerId 各存一份；
// 同一个 id 重复发布 = 覆盖成最新那份（隐藏滚动条时发布的是空几何，命中侧自然失效）。
namespace {
std::vector<ScrollBarHit> g_scrollBarHits;
}
void scrollboxBarPublish(const ScrollBarHit& hit) {
    for (ScrollBarHit& h : g_scrollBarHits) {
        if (h.ownerId == hit.ownerId) { h = hit; return; }
    }
    if (g_scrollBarHits.size() >= 16) g_scrollBarHits.erase(g_scrollBarHits.begin());
    g_scrollBarHits.push_back(hit);
}
bool scrollboxBarLast(int ownerId, ScrollBarHit& out) {
    for (const ScrollBarHit& h : g_scrollBarHits) {
        if (h.ownerId == ownerId) { out = h; return true; }
    }
    return false;
}

void BCtx::b12() {
        const float side = std::max(8.0f, std::min(box.size.x, box.size.y));
        const Rect r(Vec2(box.pos.x + (box.size.x - side) * 0.5f,
                          box.pos.y + (box.size.y - side) * 0.5f), Vec2(side, side));
        const float t = std::min(100.0f, std::max(0.0f, spec.val)) * 0.01f;
        // 该实现按 animTime 推进（3s 一圈 = 100%）：传 t*3 即把进度定格在 t，
        // 环内百分比文字由它自画（同一份实现，不另写环）。
        // 专属「环宽」= P_RING_W（0 = 跟随系统 9/100）；zoomPass 让它按环直径等比缩放
        // 中心百分比：字号跟环直径走（textPxForBlock），专属「文字大小」再乘倍率，颜色可自定义
        const Color rtcol(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * a);
        pctl::drawCircularProgress(dev, r, false, t * 3.0f, f, g_uiCtx.bigFont,
                                   g_uiCtx.smallFont, nullptr, spec.ringW, zoomPass,
                                   px * spec.textScale,
                                   spec.hasTextColor ? &rtcol : nullptr);
}

// ---- CTL_PALETTE
void BCtx::b13() {
        // 沙盘里按它不弹窗：它只是一块被标记的 UI（颜色由属性面板「颜色」改）。
        // 专属参数：标签文字 / 文字位置（左 / 右 / 不显示）/ 文字大小 / 文字颜色 / 文字字体
        // 等比例口径与复选框一致：正方形边长 = min(块高, 块宽 × 0.5)
        const float sz = std::min(box.size.y, box.size.x * 0.5f);
        const int   lp = std::min(2, std::max(0, spec.labelPos));   // 0 左 / 1 右 / 2 不显示
        // 文字在左时色块贴右，文字在右（历史默认）时色块贴左
        const float chipX = (lp == 0) ? (box.pos.x + box.size.x - sz) : box.pos.x;
        const Rect chip(Vec2(chipX, box.pos.y + (box.size.y - sz) * 0.5f), Vec2(sz, sz));
        const float rad = std::min(c.inputRadius * 3.0f * s * g_uiCtx.radiusScale(),
                                   std::min(chip.size.x, chip.size.y) * 0.18f);
        // 色块反映**它自己的透明度**（元素不透明度 × 颜色 A）：
        // 有透明就垫一层黑白棋盘（底色白 + 深格），再叠真色，改透明度立刻看得见。
        const float ca = std::min(1.0f, std::max(0.0f, a * spec.tint.a));
        drawRoundedRect(dev, chip, Color(1.0f, 1.0f, 1.0f, a), rad);
        if (ca < 0.995f) {
            // 棋盘：格 = 色块边长的 1/8，只画**整格落在圆角内缩矩形**里的，避免溢出圆角
            const float cell = std::max(1.0f, chip.size.x / 8.0f);
            const float m = rad * 0.5f;
            const Rect in(Vec2(chip.pos.x + m, chip.pos.y + m),
                          Vec2(chip.size.x - m * 2.0f, chip.size.y - m * 2.0f));
            const int nx = std::max(1, (int)(in.size.x / cell));
            const int ny = std::max(1, (int)(in.size.y / cell));
            const float cw2 = in.size.x / (float)nx, ch2 = in.size.y / (float)ny;
            for (int iy = 0; iy < ny; iy++)
                for (int ix = 0; ix < nx; ix++) {
                    if (((ix + iy) & 1) == 0) continue;
                    drawRect(dev, Rect(Vec2(in.pos.x + ix * cw2, in.pos.y + iy * ch2),
                                       Vec2(cw2, ch2)),
                             Color(0.0f, 0.0f, 0.0f, 0.55f * a));
                }
        }
        drawRoundedRect(dev, chip, Color(spec.tint.r, spec.tint.g, spec.tint.b, ca), rad);
        drawRoundedBorder(dev, chip,
                          Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                                200.0f / 255.0f * a),
                          g_uiCtx.borderWidth(), rad);
        // 沙盘文字 = **色值本身**（不是标签文字）：`#RRGGBBAA` 或 `(R,G,B,A)`，
        // 写法由属性面板颜色行点选切换（wctl::g_ctlColorFmt 全项目一份，两处永远同一种）
        if (lp != 2) {
            char cvt[40];
            auto q8 = [](float v) {
                int i = (int)(v * 255.0f + 0.5f);
                return std::min(255, std::max(0, i));
            };
            const int R8 = q8(spec.tint.r), G8 = q8(spec.tint.g),
                      B8 = q8(spec.tint.b), A8 = q8(spec.tint.a);
            if (wctl::g_ctlColorFmt == 0) {
                // `#RRGGBB-222`：透明度是十进制 0..255，用「-」接在后面
                if (wctl::g_ctlShowAlpha > 0)
                    std::snprintf(cvt, sizeof cvt, "#%02X%02X%02X-%d", R8, G8, B8, A8);
                else
                    std::snprintf(cvt, sizeof cvt, "#%02X%02X%02X", R8, G8, B8);
            } else {
                if (wctl::g_ctlShowAlpha > 0)
                    std::snprintf(cvt, sizeof cvt, "(%d,%d,%d)-%d", R8, G8, B8, A8);
                else
                    std::snprintf(cvt, sizeof cvt, "(%d,%d,%d)", R8, G8, B8);
            }
            // 字号口径**与复选框完全一致**：px × 文字大小%，不做任何「按宽收窄/拉伸」的二次换算
            // （之前这里是先算 tpx0 再按可用宽收窄，观感就和复选框不一样了）
            const float tpx = px * spec.textScale;
            const Color tInk = spec.hasTextColor ? inkCustom : ink;
            // 块内间距按块高比例（8/32），屏幕路径沿用 8×scale
            const float gC = (zoomPass > 0.0f) ? (box.size.y / 32.0f * 8.0f) : gap;
            // 文字可用区域（右侧 = 色块右缘之后；左侧 = 色块左缘之前）；高度整框，垂直居中同复选框
            const float tx   = (lp == 1) ? (chip.pos.x + chip.size.x + gC) : box.pos.x;
            const float availW = (lp == 1) ? (box.pos.x + box.size.x - tx)
                                           : (chip.pos.x - gC - tx);
            if (availW > 4.0f * gC) {
                // 放不下就不画长串：退回固定短文本「颜色」（不再压字号、也不许溢出框）
                const float wv = measureTextScaled(f, cvt, tpx);
                const char* show = (wv <= availW * 0.98f) ? cvt : u8"颜色";
                drawTextScaled(dev, f, show,
                               Rect(Vec2(tx, box.pos.y), Vec2(availW, box.size.y)),
                               tInk, tpx, (lp == 1) ? 0 : 2);
            }
        }
}

// ---- CTL_WINBTNS
void BCtx::b14() {
        // 按钮解析 / 固定排序 / 排布统一走 winBtnsParse + winBtnsRects（布局单源），
        // 运行时命中（页面窗点 ✕ 关闭）也复用这一份，本分支只负责「画」。
        std::vector<WinBtnDef> items;
        const int nb = winBtnsParse(spec, items);
        if (nb <= 0) return;                   // 全禁用 = 这一排什么都不画
        std::vector<Rect> rts((size_t)nb);
        winBtnsRects(box, nb, rts.data());
        const ThemeColors& tc = c;
        // 停在哪一颗：用块内归一化指针位置（旋转/翻折也对）
        int hovI = -1;
        if (hov && spec.hoverN.x >= 0.0f) {
            const float lu = spec.hoverN.x;
            const float lv = spec.hoverN.y;
            const float bh = rts[0].size.y;
            const float gg = bh * 0.18f;
            if (lu * box.size.x >= (rts[0].pos.x - box.pos.x) - 0.01f && lv >= 0.0f && lv <= 1.0f) {
                const int k = (int)std::floor((lu * box.size.x - (rts[0].pos.x - box.pos.x)) / (bh + gg));
                if (k >= 0 && k < nb) hovI = k;
            }
        } else if (hov) {
            hovI = nb - 1;   // 兜底：整块停 = 最后一颗（旧观感：整排一起亮）
        }
        for (int i = 0; i < nb; i++) {
            const WinBtnDef& b = items[(size_t)i];
            const Rect& r = rts[(size_t)i];
            const bool on = (i == hovI);
            const std::string& key = b.key;
            // 停留默认色：**关闭 = 红**（与窗口 chrome 的关闭钮一致），其余 = accent
            const Color dftHover = (key == "close")
                ? Color(0xFF / 255.0f, 0x6B / 255.0f, 0x6B / 255.0f, 220.0f / 255.0f)
                : Color(tc.accent.r, tc.accent.g, tc.accent.b, 220.0f / 255.0f);
            {
                const Color bg = on
                    ? (b.hh ? Color(b.hv.r, b.hv.g, b.hv.b, b.hv.a * a)
                            : Color(dftHover.r, dftHover.g, dftHover.b, dftHover.a * a))
                    : (b.hb ? Color(b.bg.r, b.bg.g, b.bg.b, b.bg.a * a)
                            : Color(tc.tabText.r, tc.tabText.g, tc.tabText.b, 120.0f / 255.0f * a));
                drawRoundedRect(dev, r, bg, 4.0f * s * g_uiCtx.radiusScale());
            }
            const Color inkI = b.hi ? Color(b.ik.r, b.ik.g, b.ik.b, b.ik.a * a)
                                    : Color(1.0f, 1.0f, 1.0f, a);
            const float cx = r.pos.x + r.size.x * 0.5f, cy = r.pos.y + r.size.y * 0.5f;
            const float arm = r.size.y * 0.22f;
            const float lw = std::max(1.4f * s, r.size.y * 0.045f);
            // 图案解析（无任何按名字的特例）：
            //   系统预设（关闭/最小化/最大化）= **只认内置 png**（参数里的 png 不参与，改不了）
            //   自定义按钮 = **只认自己选的 png**；没设就空着（不再把名字画成多行文字）
            if (!key.empty()) {
                if (wctl::drawGlyphPng(dev, key.c_str(), r, a, inkI, 0.58f)) continue;
                if (key == "close") {                         // 内置图缺失才退矢量
                    drawLine(dev, cx - arm, cy - arm, cx + arm, cy + arm, lw, inkI);
                    drawLine(dev, cx - arm, cy + arm, cx + arm, cy - arm, lw, inkI);
                } else if (key == "min") {
                    drawRect(dev, Rect(Vec2(cx - arm, cy - lw * 0.5f), Vec2(arm * 2.0f, lw)), inkI);
                } else {
                    drawBorder(dev, Rect(Vec2(cx - arm, cy - arm), Vec2(arm * 2.0f, arm * 2.0f)),
                               inkI, lw);
                }
                continue;
            }
            if (!b.png.empty()) {
                wctl::drawIconPngFile(dev, b.png.c_str(), r, a, inkI, 0.58f);
                continue;
            }
            // 自定义按钮还没设图：什么图案都不画（底留着，去面板里按图标选 png）
        }
}

// ---- CTL_TEXTBTN
void BCtx::b15() {
        // 同按钮口径：专属按钮颜色优先，其次通用乘色；禁用态灰化（公式单源 shadeColor）
        const Color btn(spec.btnColor.r, spec.btnColor.g, spec.btnColor.b, 1.0f);
        const Color* tint = spec.hasBtnColor ? &btn : &spec.tint;
        const float bts = (spec.textScale > 0.05f ? spec.textScale : 1.0f);
        // 等值于元素框：**按框「塞满」算字号**（高度、宽度双约束取小），
        // 不再用 0.46 块高的固定比例 —— 短文本会被放大到满框，长文本自动按宽度收。
        float fpx = px * bts;
        if (zoomPass > 0.0f && !label.empty()) {
            const float w1 = measureTextScaled(f, label.c_str(), 1.0f);   // 每 1 字号的宽
            if (w1 > 0.01f) {
                const float byH = box.size.y * 0.98f;                      // 高度上限
                const float byW = box.size.x * 0.96f / w1;                 // 宽度上限
                fpx = std::min(byH, byW) * bts;
            }
        }
        const Color tcol(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * a);
        // 停留（无底，只有字）：悬停时字色 = 专属「停留文字颜色」，没设就保持原字色
        const Color htcl(spec.hoverText.r, spec.hoverText.g, spec.hoverText.b, spec.hoverText.a * a);
        const bool hov = (spec.hoverIdx >= 0);
        const Color tInk = (hov && spec.hasHoverText)
            ? htcl
            : (spec.hasTextColor
                ? tcol
                : shadeColor(Color(c.accent.r, c.accent.g, c.accent.b, 1.0f), tint, spec.disabled, a));
        drawTextScaled(dev, f, label.c_str(), box, tInk, fpx, 1);
        // 「显示下划线」：宽度按实测字宽给（不是整块宽），压在字底下一点
        if (spec.underline && !label.empty()) {
            const float tw2 = std::min(box.size.x, measureTextScaled(f, label.c_str(), fpx));
            const float lw2 = std::max(1.0f * s, fpx * 0.08f);
            const float uy  = box.pos.y + box.size.y * 0.5f + fpx * 0.42f;
            drawRect(dev, Rect(Vec2(box.pos.x + (box.size.x - tw2) * 0.5f, uy), Vec2(tw2, lw2)),
                     tInk);
        }
}

// ---- CTL_CELLS
void BCtx::b16() {
        // 格子宽/高 = 固定像素（世界单位）；数量自动填满元素，设了格子数量则只画前 N 个。
        const float cw = spec.cellSize;                       // 格子宽
        const float ch = spec.cellH;                          // 格子高
        const float gp = spec.cellGap;                        // 间隔
        // 列/行数 = floor((框 + 缝) / (格 + 缝))。加 EPS 再取整：
        // 调用方常把框宽设成「正好 N 列」，浮点算下来会是 5.99999…，直接 (int) 就少一列，
        // 表现是「某些分辨率/窗口大小下右边最后一列格子不绘制」（用户 2026-12-12 报）。
        constexpr float kCellCountEps = 1e-3f;   // 千分之一列，远小于一列，不会多算
        int cols = (int)std::floor((box.size.x + gp) / (cw + gp) + kCellCountEps); if (cols < 1) cols = 1;
        int rows = (int)std::floor((box.size.y + gp) / (ch + gp) + kCellCountEps); if (rows < 1) rows = 1;
        // 圆润：× 系统圆润强度，封顶半短边
        const float rad = std::min(std::min(cw, ch) * 0.5f, spec.cellRound * g_uiCtx.radiusScale());
        // 格子数量：0 = 全画；>0 = 只画前 N 个（元素高已自动调整，最后一行可能不满）
        const int total = cols * rows;
        const int drawN = (spec.cellCount > 0 && spec.cellCount < total) ? spec.cellCount : total;
        int drawn = 0;
        for (int j = 0; j < rows && drawn < drawN; j++)
            for (int i = 0; i < cols && drawn < drawN; i++) {
                const Rect cellR(Vec2(box.pos.x + (cw + gp) * (float)i,
                                      box.pos.y + (ch + gp) * (float)j),
                                 Vec2(cw, ch));
                // 底色 = 格子颜色（没设 = 黑）× 元素不透明度（100 = 不透明）
                const Color cc = spec.hasCellColor ? spec.cellColor : Color(0.0f, 0.0f, 0.0f, 1.0f);
                drawRoundedRect(dev, cellR, Color(cc.r, cc.g, cc.b, a), rad);
                ++drawn;
            }
}

// ---- 滚轮容器圆角半径单源（b17 画圆角底/描边、编辑器圆角裁剪共用这一份）----
float scrollboxCornerRadius(const Rect& box, int roundMode, float roundVal, float unitScale) {
    const ThemeColors& c = currentColors();
    const float base = c.inputRadius * 2.0f * g_uiCtx.scale * g_uiCtx.radiusScale();
    return ctlRoundOf(box, base, roundMode, roundVal * (unitScale > 1e-4f ? unitScale : 1.0f));
}

// ---- CTL_SCROLLBOX
void BCtx::b17() {
        const float rad3 = scrollboxCornerRadius(box, spec.roundMode, spec.roundVal, spec.unitScale);
        // 外观（P_SB_SHOW）：0 底+描边（默认）/ 1 仅描边 / 2 仅底 / 3 都隐藏
        const int sbShow = (spec.sbShow >= 0 && spec.sbShow <= 3) ? spec.sbShow : 0;
        const bool showFill   = (sbShow == 0 || sbShow == 2);
        const bool showBorder = (sbShow == 0 || sbShow == 1);
        // 内部编辑根：白可视区/灰扩展区由模块画布先铺好，模板这里只留边框与滚动条
        if (!spec.sbEditorRoot && showFill)
            drawRoundedRect(dev, box, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, a), rad3);
        if (showBorder)
            drawRoundedBorder(dev, box,
                              Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 160.0f / 255.0f * a),
                              g_uiCtx.borderWidth(), rad3);   // 圆角描边（与圆角底同半径，不再直角方框）
        // ---- 滚动条：画法直接吃系统那一套（StyleTpl::scrollbar 单源几何），另有「隐藏」----
        // 0 跟随系统 / 1 系统默认（细轨）/ 2 胶囊·带上下按钮 / 3 胶囊·无按钮 / 4 隐藏
        // 先发一份空几何：隐藏 / 早退时命中侧拿不到上一帧的旧矩形（不会「明明没画却还能拖」）
        {
            ScrollBarHit empty;
            empty.ownerId = spec.sbOwnerId;
            scrollboxBarPublish(empty);
        }
        int barStyle = (spec.sbBar >= 0 && spec.sbBar <= 4) ? spec.sbBar : 0;
        if (barStyle == 4) return;                       // 隐藏：只留容器框，一条都不画
        const int dir = (spec.sbDir >= 0 && spec.sbDir <= 2) ? spec.sbDir : 0;
        const int internal = (barStyle == 0) ? g_uiCtx.scrollbarStyle : (barStyle - 1);
        const tpl::scrollbar::Geom gm = tpl::scrollbar::geomOf(internal);
        const float barT = std::max(2.0f, gm.trackW);
        const float pad  = std::max(1.0f, gm.pad);
        const float btn  = std::max(0.0f, gm.btnH);      // 两端箭头按钮（只有「带按钮」模板有）
        const float radB = barT * 0.5f;                  // 胶囊/细轨统一半宽圆角
        const Color trk(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b,
                        (gm.capsule ? 90.0f : 60.0f) / 255.0f * a);
        const Color thm(c.tabText.r, c.tabText.g, c.tabText.b, 150.0f / 255.0f * a);
        const Color btnBg(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 45.0f / 255.0f * a);
        const bool  vBar = (dir == 0 || dir == 2);
        const bool  hBar = (dir == 1 || dir == 2);
        const float hArea = hBar ? (barT + pad * 2.0f) : 0.0f;   // 竖条给底条让位
        const float vArea = vBar ? (barT + pad * 2.0f) : 0.0f;
        // 箭头（两笔折线，无需额外图）：朝上/朝下，或朝左/朝右
        auto chevron = [&](const Rect& br, bool up, bool vertical) {
            const float cx = br.pos.x + br.size.x * 0.5f, cy = br.pos.y + br.size.y * 0.5f;
            const float ext = std::min(br.size.x, br.size.y) * 0.30f;
            const float lw  = std::max(1.0f, ext * 0.34f);
            const Color ic(c.tabText.r, c.tabText.g, c.tabText.b, 170.0f / 255.0f * a);
            if (vertical) {
                const float sgn = up ? -1.0f : 1.0f;
                drawLine(dev, cx - ext, cy + ext * sgn, cx, cy - ext * sgn, lw, ic);
                drawLine(dev, cx + ext, cy + ext * sgn, cx, cy - ext * sgn, lw, ic);
            } else {
                const float sgn = up ? -1.0f : 1.0f;   // up = 朝左
                drawLine(dev, cx + ext * sgn, cy - ext, cx - ext * sgn, cy, lw, ic);
                drawLine(dev, cx + ext * sgn, cy + ext, cx - ext * sgn, cy, lw, ic);
            }
        };
        // 圆角容器：滚动条内缩一小段，整条落在圆角内（不越过圆角拐角）
        const float sbIn = std::min(rad3 * 0.35f, std::min(box.size.x, box.size.y) * 0.2f);
        // 滑块长度/位置来自「内容 vs 视口」的真实比例（spec.sbThumbRatio/sbThumbPos）；
        //   没接计算的业务（缺省 0.42 / 0）观感与以前一致。画完把实际矩形发布出去，
        //   编辑器内嵌编辑的命中/拖动读这同一份几何，不再另算一套。
        ScrollBarHit hit;
        hit.ownerId = spec.sbOwnerId;
        if (vBar) {
            const float top = box.pos.y + pad + btn + sbIn;
            const float hgt = std::max(barT * 1.6f, box.size.y - pad * 2.0f - btn * 2.0f - hArea - sbIn * 2.0f);
            const Rect track(Vec2(box.pos.x + box.size.x - barT - pad - sbIn, top), Vec2(barT, hgt));
            drawRoundedRect(dev, track, trk, radB);
            const float ratio = std::min(1.0f, std::max(0.05f, spec.sbThumbRatio));
            const float thH   = std::max(barT * 1.6f, track.size.y * ratio);
            const float posV  = std::min(1.0f, std::max(0.0f, spec.sbThumbPos));
            const float travel = std::max(0.0f, track.size.y - thH);
            const Rect thumb(Vec2(track.pos.x, track.pos.y + travel * posV), Vec2(barT, thH));
            drawRoundedRect(dev, thumb, thm, radB);
            hit.vBar = true; hit.vTrack = track; hit.vThumb = thumb;
            if (btn > 0.0f) {
                const Rect bu(Vec2(track.pos.x, box.pos.y + pad), Vec2(barT, btn));
                const Rect bd(Vec2(track.pos.x, top + track.size.y), Vec2(barT, btn));
                drawRoundedRect(dev, bu, btnBg, radB);
                drawRoundedRect(dev, bd, btnBg, radB);
                chevron(bu, true, true);
                chevron(bd, false, true);
            }
        }
        if (hBar) {
            const float left = box.pos.x + pad + btn + sbIn;
            const float wid  = std::max(barT * 1.6f, box.size.x - pad * 2.0f - btn * 2.0f - vArea - sbIn * 2.0f);
            const Rect track(Vec2(left, box.pos.y + box.size.y - barT - pad - sbIn), Vec2(wid, barT));
            drawRoundedRect(dev, track, trk, radB);
            const float ratio = std::min(1.0f, std::max(0.05f, spec.sbThumbRatio));
            const float thW   = std::max(barT * 1.6f, track.size.x * ratio);
            const float posH  = std::min(1.0f, std::max(0.0f, spec.sbThumbPosH));
            const float travel = std::max(0.0f, track.size.x - thW);
            const Rect thumb(Vec2(track.pos.x + travel * posH, track.pos.y), Vec2(thW, barT));
            drawRoundedRect(dev, thumb, thm, radB);
            hit.hBar = true; hit.hTrack = track; hit.hThumb = thumb;
            if (btn > 0.0f) {
                const Rect bl(Vec2(box.pos.x + pad, track.pos.y), Vec2(btn, barT));
                const Rect br(Vec2(left + track.size.x, track.pos.y), Vec2(btn, barT));
                drawRoundedRect(dev, bl, btnBg, radB);
                drawRoundedRect(dev, br, btnBg, radB);
                chevron(bl, true,  false);
                chevron(br, false, false);
            }
        }
        scrollboxBarPublish(hit);
}

// ---- CTL_SANDBOX
void BCtx::b18() {
        // 沙盘：世界（宽/高，0 = 无限）铺白 + 等距网格；框内世界之外 = 边缘灰（用户的沙盘设计）。
        // 用户口径：「我设计的沙盘是边缘灰色的」「宽无限，高无限，有限沙盘（0=无限，大于1=设置值）」
        // 两轴独立：无限轴 = 世界铺满框（没有那条边）；有限轴 = 设定边长居中，多出来的部分才是灰边。
        const float rad4 = c.inputRadius * 2.0f * s * g_uiCtx.radiusScale();
        const Color edge(kSandboxEdgeGray, kSandboxEdgeGray, kSandboxEdgeGray, a);
        drawRoundedRect(dev, box, edge, rad4);                        // 边缘灰
        const bool finW = spec.sbW > 1.0f, finH = spec.sbH > 1.0f;
        const float ww = finW ? spec.sbW : box.size.x;
        const float wh = finH ? spec.sbH : box.size.y;
        // 画面平移（编辑器拖沙盘 = 移画面）：世界原点 (0,0) 的屏幕位置整体偏 (sbOx, sbOy)。
        const float gx = box.pos.x + (box.size.x - ww) * 0.5f + spec.sbOx;   // 世界 x=0 的屏幕 x
        const float gy = box.pos.y + (box.size.y - wh) * 0.5f + spec.sbOy;   // 世界 y=0 的屏幕 y
        const Rect world(Vec2(gx, gy), Vec2(ww, wh));
        // 世界与框的交集（世界比框大时只画看得见的那块）。无限轴没有边：白底铺满框（偏移只挪网格相位）。
        const float wx0 = finW ? world.pos.x : box.pos.x;
        const float wy0 = finH ? world.pos.y : box.pos.y;
        const float wx1 = finW ? world.pos.x + ww : box.pos.x + box.size.x;
        const float wy1 = finH ? world.pos.y + wh : box.pos.y + box.size.y;
        const float vx0 = std::max(wx0, box.pos.x), vy0 = std::max(wy0, box.pos.y);
        const float vx1 = std::min(wx1, box.pos.x + box.size.x);
        const float vy1 = std::min(wy1, box.pos.y + box.size.y);
        if (vx1 > vx0 && vy1 > vy0) {
            drawRect(dev, Rect(Vec2(vx0, vy0), Vec2(vx1 - vx0, vy1 - vy0)),
                     Color(1.0f, 1.0f, 1.0f, a));                     // 世界 = 白
            const float step = 48.0f * s;
            const Color gc(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 45.0f / 255.0f * a);
            // 网格以世界原点 (gx, gy) 为相位：画面平移时网格跟着走，不跳格
            for (float x = gx + std::ceil((vx0 - gx) / step) * step; x < vx1 - 0.01f; x += step)
                drawRect(dev, Rect(Vec2(x, vy0), Vec2(1.0f, vy1 - vy0)), gc);
            for (float y = gy + std::ceil((vy0 - gy) / step) * step; y < vy1 - 0.01f; y += step)
                drawRect(dev, Rect(Vec2(vx0, y), Vec2(vx1 - vx0, 1.0f)), gc);
            // 世界边线：只画真的落在框里的那几条（无限轴没有边）
            const Color wb(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 130.0f / 255.0f * a);
            const float lw = g_uiCtx.borderWidth();
            if (finW && world.pos.x >= box.pos.x - 0.5f)
                drawRect(dev, Rect(Vec2(world.pos.x, vy0), Vec2(lw, vy1 - vy0)), wb);
            if (finW && world.pos.x + ww <= box.pos.x + box.size.x + 0.5f)
                drawRect(dev, Rect(Vec2(world.pos.x + ww - lw, vy0), Vec2(lw, vy1 - vy0)), wb);
            if (finH && world.pos.y >= box.pos.y - 0.5f)
                drawRect(dev, Rect(Vec2(vx0, world.pos.y), Vec2(vx1 - vx0, lw)), wb);
            if (finH && world.pos.y + wh <= box.pos.y + box.size.y + 0.5f)
                drawRect(dev, Rect(Vec2(vx0, world.pos.y + wh - lw), Vec2(vx1 - vx0, lw)), wb);
        }
        drawBorder(dev, box,
                   Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 150.0f / 255.0f * a),
                   g_uiCtx.borderWidth());                            // 元素框
}

// ---- CTL_DIVIDER
void BCtx::b19() {
        // 样式：专属值 0 = 跟随内核 g_uiCtx.splitterStyle；1..5 就是内核 splitterStyle 的
        //       内部编号 0..4（胶囊/细线/双线/点状/渐变），选项名表与内核同源，不再另存映射。
        // 方向：0 左右（竖线分左右）/ 1 上下（横线分上下）。缝落在 splitRatio 处，
        //       位置与布局解算（两片让缝）同一份，视觉条居中画在这条缝热区里。
        const int style  = spec.divStyle > 0 ? spec.divStyle - 1 : -1;
        const bool vertical = (spec.divDir == 0);
        const float ratio = std::min(0.95f, std::max(0.05f, spec.splitRatio));
        // 缝热区宽用「世界单位」（与布局解算的 seam 同一份）：两片 = (整块 - 缝) 按比例分，
        // 缝落在两片之间的那段缝上（不是整块的 ratio 处），否则比例一偏缝就和两片错开。
        const float seamW = std::max(1.0f, spec.divSeam);
        Rect bar;
        if (vertical) {
            const float cx = box.pos.x + (box.size.x - seamW) * ratio + seamW * 0.5f;
            bar = Rect(Vec2(cx - seamW * 0.5f, box.pos.y), Vec2(seamW, box.size.y));
        } else {
            const float cy = box.pos.y + (box.size.y - seamW) * ratio + seamW * 0.5f;
            bar = Rect(Vec2(box.pos.x, cy - seamW * 0.5f), Vec2(box.size.x, seamW));
        }
        drawSplitterVisual(dev, bar, vertical, style, s, a, 0);
}

// ---- CTL_BUTTON
void BCtx::b20() {
        // 颜色：专属「按钮颜色」优先（乘色），没设过则用通用「颜色」的乘色（白 = 原样）；
        // 专属「不可用状态」= 灰化
        const Color btn(spec.btnColor.r, spec.btnColor.g, spec.btnColor.b, 1.0f);
        const Color* tint = spec.hasBtnColor ? &btn : &spec.tint;
        // 专属「文字大小」= 字号倍率（px 由块高换算后再乘）；专属「文字颜色」= 直接落字
        const float bts = (spec.textScale > 0.05f ? spec.textScale : 1.0f);
        // 「文字透明度」只在字上（按钮底仍是整块 alpha）—— 文字/停留文字/选中文字统一乘它
        const float tA  = std::max(0.0f, std::min(1.0f, spec.textAlpha));
        const float tAa = a * tA;
        const Color tcol(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * tAa);
        const Color hcol(spec.hoverColor.r, spec.hoverColor.g, spec.hoverColor.b, a);
        const Color htcl(spec.hoverText.r, spec.hoverText.g, spec.hoverText.b, spec.hoverText.a * tAa);
        const Color scol(spec.selColor.r, spec.selColor.g, spec.selColor.b, a);
        const Color stcl(spec.selText.r, spec.selText.g, spec.selText.b, spec.selText.a * tAa);
        const Color hscol(spec.hoverSelColor.r, spec.hoverSelColor.g, spec.hoverSelColor.b, a);
        const Color hstcl(spec.hoverSelText.r, spec.hoverSelText.g, spec.hoverSelText.b, spec.hoverSelText.a * tAa);
        // 文字透明度 < 100 时必须显式给字色（否则 drawBtn 用主题字色，降透明不生效）
        const Color defInk(c.btnText.r, c.btnText.g, c.btnText.b, tAa);
        const Color* inkPtr = spec.hasTextColor ? &tcol : ((tA < 0.999f) ? &defInk : nullptr);
        const bool hov = (spec.hoverIdx >= 0);
        // 按钮文字可以是 `图标|文本`（图标 = png 相对路径或内置图标键；没有竖线就是纯文字）
        std::string lab = label.empty() ? std::string(u8"按钮") : label;
        std::string ico, btxt = lab;
        {
            const size_t bar = lab.find('|');
            if (bar != std::string::npos && bar > 0) {
                ico  = lab.substr(0, bar);
                btxt = lab.substr(bar + 1);
            }
        }
        const bool drawIco = !ico.empty();
        drawBtn(dev, box, drawIco ? "" : btxt.c_str(), hov, a, px * bts, 1.0f,
                spec.btnStyle, tint, spec.disabled,
                inkPtr,
                spec.hasHoverColor ? &hcol : nullptr,
                spec.hasHoverText ? &htcl : nullptr,
                spec.on,
                spec.hasSelColor ? &scol : nullptr,
                spec.hasSelText ? &stcl : nullptr,
                spec.hasHoverSelColor ? &hscol : nullptr,
                spec.hasHoverSelText ? &hstcl : nullptr,
                spec.roundMode, spec.roundVal);
        if (drawIco) {
            // 字色与按钮文字同一套优先级（选中 / 停留 / 自定义）
            const Color inkT = spec.hasSelText && spec.on ? stcl
                             : spec.hasHoverText && hov ? htcl
                             : spec.hasTextColor ? tcol
                                                 : Color(c.btnText.r, c.btnText.g, c.btnText.b, 1.0f);
            SegSlot sl;
            sl.icon = ico.c_str();
            sl.text = btxt.c_str();
            // 「文字透明度」只作用在文字/图标上（按钮底走整块 alpha；inkT 里的 alpha 已经是 a×tA）
            const float inkA = tAa;
            drawSegContent(dev, f, &sl, box, px * bts,
                           spec.segIconGap * std::max(0.01f, spec.unitScale),
                           inkT, inkA, 1, spec.iconPos, spec.segMode,
                           spec.segXOff * std::max(0.01f, spec.unitScale));
        }
}

// ---- CTL_SUPER_BTN
void BCtx::b21() {
        // 用户口径（2026-12-06）：这是元件那套的东西 —— 元素框就是图的框，
        // **不许先铺一块按钮底**，否则图被塞进按钮里、框和参数对不上。
        // 仍保留按钮的四态语义（停留判 spec.hoverIdx / 不可用 / 开启 / 停留开启）：
        // 状态色作用在**内容乘色**上（只有用户真设了这一档颜色才生效，没设 = 不动图），
        // 所以没有底也能看得出停留 / 开启 / 禁用。
        const bool hov = (spec.hoverIdx >= 0);
        Color ct(spec.tint.r, spec.tint.g, spec.tint.b, 1.0f);
        // 主图常态乘色（底图形状的色）：没设 = 白 = 不动原色；画圆底/色块底靠这一条
        if (spec.hasSupTint) {
            ct.r *= spec.supTint.r; ct.g *= spec.supTint.g; ct.b *= spec.supTint.b;
        }
        if (spec.disabled) {
            ct.r *= 0.62f; ct.g *= 0.62f; ct.b *= 0.62f;
        } else if (spec.on) {
            if (spec.hasSelColor) {
                ct.r *= spec.selColor.r; ct.g *= spec.selColor.g; ct.b *= spec.selColor.b;
            }
            if (hov && spec.hasHoverSelColor) {
                ct.r *= spec.hoverSelColor.r; ct.g *= spec.hoverSelColor.g; ct.b *= spec.hoverSelColor.b;
            }
        } else if (hov && spec.hasHoverColor) {
            ct.r *= spec.hoverColor.r; ct.g *= spec.hoverColor.g; ct.b *= spec.hoverColor.b;
        }
        // 内容区：内边距默认 0（= 元素框就是图的框）；要留白自己调「内容内边距%」
        const float pad = (spec.imgPad > 0.0f) ? spec.imgPad : 0.0f;
        const float cx = std::max(0.0f, box.size.x * 0.5f - pad);
        const float cy = std::max(0.0f, box.size.y * 0.5f - pad);
        if (cx > 0.5f && cy > 0.5f) {
            const Rect inner(Vec2(box.pos.x + box.size.x * 0.5f - cx,
                                  box.pos.y + box.size.y * 0.5f - cy),
                             Vec2(cx * 2.0f, cy * 2.0f));
            // 三层内容各自摆位（锚点 + 大小 + 偏移 + 透明度）：主图 → 副图 → 文本
            // 顺序固定（后画的压在上面），每层的停留色只作用在自己那一层。
            if (spec.imgPath && spec.imgPath[0]) {
                const Rect r = superLayerBox(inner, spec.imgAnch, spec.imgSize,
                                             spec.imgDx, spec.imgDy);
                drawSuperContent(dev, spec.imgPath, r, spec.imgFit,
                                 a * std::max(0.0f, std::min(1.0f, spec.imgAlpha)), ct);
            }
            if (spec.img2Path && spec.img2Path[0]) {
                Color c2 = spec.hasImg2Tint ? spec.img2Tint : Color(1.0f, 1.0f, 1.0f, 1.0f);
                if (hov && spec.hasImg2Hover) {
                    c2.r *= spec.img2Hover.r; c2.g *= spec.img2Hover.g; c2.b *= spec.img2Hover.b;
                }
                if (spec.disabled) { c2.r *= 0.62f; c2.g *= 0.62f; c2.b *= 0.62f; }
                const float c2a = a * std::max(0.0f, std::min(1.0f, spec.img2Alpha)) * c2.a;
                const Rect r = superIconBox(inner, spec.img2Anch, spec.img2Size,
                                            spec.img2Dx, spec.img2Dy);
                drawSuperContent(dev, spec.img2Path, r, spec.img2Fit, c2a,
                                 Color(c2.r, c2.g, c2.b, 1.0f));
            }
            if (spec.supText && spec.supText[0]) {
                const float shortSide = std::min(inner.size.x, inner.size.y);
                const float tpx = std::max(4.0f, shortSide *
                                   ((spec.supTextSize > 0.0f) ? spec.supTextSize : 0.18f));
                const float th = tpx * 1.6f;
                const int ta = std::min(8, std::max(0, spec.supTextAnch));
                const float ax = (float)(ta % 3) * 0.5f;
                const float ay = (float)(ta / 3) * 0.5f;
                const float tw = inner.size.x;
                const Rect tr(Vec2(inner.pos.x + ax * (inner.size.x - tw) + spec.supTextDx,
                                   inner.pos.y + ay * (inner.size.y - th) + spec.supTextDy),
                              Vec2(tw, th));
                // 文字色：专属「文本色」优先，没设 = 主题文字色；停留时用「停留文字色」
                Color tc = spec.hasSupTextColor ? spec.supTextColor : c.text;
                if (hov && spec.hasSupTextHover) tc = spec.supTextHover;
                if (spec.disabled) { tc.r *= 0.62f; tc.g *= 0.62f; tc.b *= 0.62f; }
                const float ta2 = a * std::max(0.0f, std::min(1.0f, spec.supTextAlpha)) * tc.a;
                Font* tf = spec.font ? spec.font : f;
                if (tf && ta2 > 0.004f) {
                    const Color drawC(tc.r, tc.g, tc.b, ta2);
                    const int align = std::min(2, std::max(0, spec.supTextAlign));
                    // 文本装饰与「文本」元素同一套口径：先阴影、再描边（八向偏移）、最后字身
                    if (spec.supTextShadow && spec.supShadowDist > 0.01f) {
                        const float rad = spec.supShadowAng * kPi / 180.0f;
                        Color sc = spec.hasSupShadowColor ? spec.supShadowColor : Color(0, 0, 0, 1);
                        if (spec.disabled) { sc.r *= 0.62f; sc.g *= 0.62f; sc.b *= 0.62f; }
                        const Rect sr(Vec2(tr.pos.x + std::cos(rad) * spec.supShadowDist,
                                           tr.pos.y + std::sin(rad) * spec.supShadowDist), tr.size);
                        drawTextScaled(dev, tf, spec.supText, sr,
                                       Color(sc.r, sc.g, sc.b, ta2 * sc.a), tpx, align);
                    }
                    if (spec.supTextStroke > 0.01f) {
                        Color kc = spec.hasSupStrokeColor ? spec.supStrokeColor : Color(0, 0, 0, 1);
                        if (spec.disabled) { kc.r *= 0.62f; kc.g *= 0.62f; kc.b *= 0.62f; }
                        const Color strokeC(kc.r, kc.g, kc.b, ta2 * kc.a);
                        static const float kOff8[8][2] = {
                            { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
                            { 0.7f, 0.7f }, { -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f }
                        };
                        for (int oi = 0; oi < 8; oi++) {
                            const Rect orc(Vec2(tr.pos.x + kOff8[oi][0] * spec.supTextStroke,
                                                tr.pos.y + kOff8[oi][1] * spec.supTextStroke),
                                           tr.size);
                            drawTextScaled(dev, tf, spec.supText, orc, strokeC, tpx, align);
                        }
                    }
                    drawTextScaled(dev, tf, spec.supText, tr, drawC, tpx, align);
                }
            }
            // 第四层：数量 / 数值 —— 固定右中、右对齐（金币 1000、钻石 10000 那种）
            if (spec.supNum && spec.supNum[0]) {
                const float nShort = std::min(inner.size.x, inner.size.y);
                const float npx = std::max(4.0f, nShort *
                                   ((spec.supNumSize > 0.0f) ? spec.supNumSize : 0.22f));
                const float nh = npx * 1.6f;
                const Rect nr(Vec2(inner.pos.x + spec.supNumDx,
                                   inner.pos.y + (inner.size.y - nh) * 0.5f + spec.supNumDy),
                              Vec2(inner.size.x, nh));
                Color nc = spec.hasSupNumColor ? spec.supNumColor : c.text;
                if (hov && spec.hasSupNumHover) nc = spec.supNumHover;
                if (spec.disabled) { nc.r *= 0.62f; nc.g *= 0.62f; nc.b *= 0.62f; }
                const float na = a * std::max(0.0f, std::min(1.0f, spec.supNumAlpha)) * nc.a;
                Font* nf = spec.font ? spec.font : f;
                if (nf && na > 0.004f)
                    drawTextScaled(dev, nf, spec.supNum, nr, Color(nc.r, nc.g, nc.b, na), npx, 2);
            }
        }
}

// ---- CTL_FOLD
void BCtx::b22() {
        // 全部设计单位（世界 px，最终由顶点投影统一乘 zoom），与分割线 / 格子同一口径。
        // 卡片底：专属「卡片底色」优先，否则主题 surfaceCard（与 F4 设置同源派生）。
        const float rad = ctlRoundOf(box, 10.0f * g_uiCtx.radiusScale(), spec.roundMode, spec.roundVal);
        const float headH = std::min(std::max(1.0f, spec.foldHead), box.size.y);
        const float ts = (spec.textScale > 0.05f) ? spec.textScale : 1.0f;
        const Color cardC = surfaceCard(c);
        const Color cardBg = spec.hasFoldCard
            ? Color(spec.foldCard.r, spec.foldCard.g, spec.foldCard.b, a)
            : Color(cardC.r, cardC.g, cardC.b, 210.0f / 255.0f * a);
        const Color headBg = spec.hasFoldHeadBg
            ? Color(spec.foldHeadBg.r, spec.foldHeadBg.g, spec.foldHeadBg.b, a)
            : Color(surfaceCardHover(c).r, surfaceCardHover(c).g, surfaceCardHover(c).b, a);
        const Color bodyBg = spec.hasFoldBody
            ? Color(spec.foldBody.r, spec.foldBody.g, spec.foldBody.b, a)
            : Color(cardC.r, cardC.g, cardC.b, 190.0f / 255.0f * a);
        const Color lineC(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 70.0f / 255.0f * a);
        const Color markC = spec.hasFoldMarkC
            ? Color(spec.foldMarkC.r, spec.foldMarkC.g, spec.foldMarkC.b, a)
            : Color(c.accent.r, c.accent.g, c.accent.b, a);
        const Color tInk = spec.hasTextColor
            ? Color(spec.textColor.r, spec.textColor.g, spec.textColor.b, spec.textColor.a * a)
            : Color(c.text.r, c.text.g, c.text.b, a);
        // 标题条 + 三角（折叠 / 展开共用这一份，展开态文字落在 34 高的标题条里垂直居中）
        auto drawFoldTitle = [&](const Rect& head) {
            const bool markLeft = (spec.foldMark == 1);
            const float markW = headH;                       // 三角命中区 = 一个标题条高见方
            const float pad   = headH * 0.35f;
            const float cx = markLeft ? (head.pos.x + markW * 0.5f)
                                      : (head.pos.x + head.size.x - markW * 0.5f);
            const float cy = head.pos.y + headH * 0.5f;
            const float ext = headH * 0.16f;
            const float lw  = std::max(1.0f, headH * 0.07f);
            if (!spec.foldOpen) {          // 折叠 ▼（向下，可展开）
                drawLine(dev, cx - ext, cy - ext * 0.5f, cx, cy + ext, lw, markC);
                drawLine(dev, cx + ext, cy - ext * 0.5f, cx, cy + ext, lw, markC);
            } else {                       // 展开 ▲（向上，可收起）
                drawLine(dev, cx - ext, cy + ext * 0.5f, cx, cy - ext, lw, markC);
                drawLine(dev, cx + ext, cy + ext * 0.5f, cx, cy - ext, lw, markC);
            }
            // 标题文字：三角在右 = 文字左对齐；三角在左 = 文字排在三角右侧
            const Rect tr = markLeft
                ? Rect(Vec2(head.pos.x + markW, head.pos.y),
                       Vec2(std::max(1.0f, head.size.x - markW - pad), headH))
                : Rect(Vec2(head.pos.x + pad, head.pos.y),
                       Vec2(std::max(1.0f, head.size.x - markW - pad * 1.5f), headH));
            const float px = textPxForBlock(headH, 1.0f) * ts;
            const std::string lbl = (spec.label && spec.label[0]) ? spec.label : u8"折叠标题";
            drawTextScaled(dev, f, lbl.c_str(), tr, tInk, px, 0);
        };
        if (!spec.foldOpen) {
            // 折叠：整卡收成一条标题条（四角都圆）
            const Rect r(box.pos, Vec2(box.size.x, headH));
            drawRoundedRect(dev, r, headBg, rad);
            drawRoundedBorder(dev, r, lineC, g_uiCtx.borderWidth(), rad);
            drawFoldTitle(r);
        } else {
            // 展开：完整卡（卡底 → 标题条 → 内容区 → 描边）
            drawRoundedRect(dev, box, cardBg, rad);
            const Rect head(box.pos, Vec2(box.size.x, headH));
            drawTopRoundedRect(dev, head, headBg, rad);
            if (box.size.y > headH + 1.0f) {
                const Rect body(Vec2(box.pos.x, box.pos.y + headH),
                                Vec2(box.size.x, box.size.y - headH));
                drawBottomRoundedRect(dev, body, bodyBg, rad);
                // 标题条与内容区之间一条细分隔线
                drawRect(dev, Rect(Vec2(box.pos.x, box.pos.y + headH),
                                   Vec2(box.size.x, 1.0f)), lineC);
            }
            drawRoundedBorder(dev, box, lineC, g_uiCtx.borderWidth(), rad);
            drawFoldTitle(head);
        }
}

// ---- CTL_FOLD_FRAME
void BCtx::b23() {
        // 折叠框架：纯逻辑容器，不绘制任何 UI（卡片 / 标题条 / 边框一概不画）。
        // 分组靠 parentId，折叠收放靠布局解算（resolveFoldChild）+ 绘制跳过（wiLayerFoldedAway）。
}


} // namespace wctl
} // namespace ui
