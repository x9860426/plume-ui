#pragma once
// ControlDraw 内部共享头：控件绘制 helper（detail 命名空间）+ BCtx 画法上下文。
// 从 ControlDraw.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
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

namespace ui {
namespace wctl {
namespace detail {


// 控件几何的比例基准：块内一律用「设计单位」，所有子尺寸从块高按比例派生，
// 禁止再写 `8.0f * g_uiCtx.scale` 这类逻辑像素 —— 那会让元素框放大时内边距/
// 胶囊/滑块「锁死」不跟随（块内没有 scale，视口 zoom 由顶点投影统一乘）。
const float kCtlTextOfH     = 1.00f;             // 控件文字的行高 = 块高本身（等值于元素框，不再乘 0.62 折）
const float kCtlGapOfH      = 8.0f / 90.0f;      // 字↔控件间距 / 块高（90 = 开关模板设计高）
const float kSwitchHOfBlock = 0.62f;             // 胶囊高 / 块高（开关模板设计值）
const float kSwitchAspect   = 56.0f / 32.0f;     // 胶囊宽 : 高 = 系统 toggle 设计尺寸 56×32
const float kPageThinCtl    = 10.0f;             // 页面路径「细控件」基准：原 16px → 10px（滑条/进度条条高，复选框同基准）

// 块内局部坐标（设计尺寸）→ 屏幕：screen = ctr + zoom · R(angle) · F(flip) · p
// 关键：zoom 只在这里乘一次——控件内部的圆角/线宽/字号/内边全是设计单位，
// 视口缩放时整块等比放大，不会出现「框放大了圆角没放大」的比例崩坏。
struct CtlAffine {
    float cx = 0.0f, cy = 0.0f;
    float ca = 1.0f, sa = 0.0f;
    float zoom = 1.0f;
    bool  fh = false, fv = false;
};

inline void ctlProject(void* user, Vertex* verts, int count) {
    const CtlAffine* a = (const CtlAffine*)user;
    if (!a) return;
    for (int i = 0; i < count; i++) {
        float x = verts[i].pos.x, y = verts[i].pos.y;
        if (a->fh) x = -x;
        if (a->fv) y = -y;
        const float qx = x * a->zoom, qy = y * a->zoom;   // 先等比缩放，再旋转
        verts[i].pos = Vec2(a->cx + qx * a->ca - qy * a->sa,
                            a->cy + qx * a->sa + qy * a->ca);
    }
}

// 上式的逆（屏幕 → 设计坐标），按行主序 3×3 交给 setPageTransform
inline void ctlInverse(const CtlAffine& a, float m[9]) {
    const float k = 1.0f / ((a.zoom > 1e-4f) ? a.zoom : 1e-4f);
    const float hs = (a.fh ? -1.0f : 1.0f) * k;    // 翻转作用在旋转之后，故缩放/
    const float vs = (a.fv ? -1.0f : 1.0f) * k;    // 翻转两个系数直接并进行系数
    const float r0x = a.ca * hs, r0y = a.sa * hs;
    const float r1x = -a.sa * vs, r1y = a.ca * vs;
    m[0] = r0x;          m[1] = r0y;          m[2] = -(r0x * a.cx + r0y * a.cy);
    m[3] = r1x;          m[4] = r1y;          m[5] = -(r1x * a.cx + r1y * a.cy);
    m[6] = 0.0f;         m[7] = 0.0f;         m[8] = 1.0f;
}

// 圆角单源（分段/页签四个控件共用，按矢量图口径）：返回值单位 = 框内单位（与 box / r 同一把尺）。
//   · mode 0「跟随系统」= 系统派发：对齐矢量图的「系统派发」——
//       固定逻辑像素 10 × 屏幕缩放 g_uiCtx.scale × 全局圆润强度，**不随元素放大、不吃圆润值**
//       （面板在 mode 0 下隐藏「圆润值」行，同矢量图 vmode 0 不给圆角行）；
//       单位由屏幕像素 ÷ zoom（世界→屏幕倍率）换回框内单位。
//       （旧实现是 主题 tabRadius×4×radiusScale×unitScale → 元素一放大圆角跟着长，跟矢量图对不上，2026-12-25 用户报错）
//   · mode 1/2 且填了圆润值（val>0）：圆润值（设计像素）× 元素缩放 unitScale；
//       mode 2（拉伸）再乘「目标矩形 长边/短边」；mode 1/2 没填值 → 回落系统派发；
//   · 最后统一封顶「目标矩形 短边/2」（超过半短边在 SDF 里就是破形，矢量图也按短边封顶）。
inline float ctlRadDesign(const Rect& r, int mode, float val, float unitScale, float zoom = 0.0f) {
    const float mn = std::max(1.0f, std::min(r.size.x, r.size.y));
    const float mx = std::max(1.0f, std::max(r.size.x, r.size.y));
    float rad = 0.0f;
    const float z = (zoom > 1e-4f) ? zoom : 1.0f;
    const float sysScale = (g_uiCtx.scale > 1e-4f) ? g_uiCtx.scale : 1.0f;
    const float sysRad = (10.0f * sysScale * g_uiCtx.radiusScale()) / z;   // ① 系统派发（同矢量图 sysDesign）
    if (mode == 0 || val <= 0.0f) {
        rad = sysRad;                                           // 系统派发：固定逻辑像素，不吃圆润值
    } else {
        rad = val * std::max(0.01f, unitScale);                // ② 等比例：设计像素 × 元素缩放
        if (mode == 2) rad *= mx / mn;                          // ③ 拉伸：再按长短边比放大
    }
    if (rad > mn * 0.5f) rad = mn * 0.5f;
    return std::max(0.0f, rad);
}

// 一格/一片的内容 =（可选图标）+（可选文本），整体在格里居中；图标位置 0 左 / 1 右 / 2 上 / 3 下。
// 图标加载：png 相对路径或内置图标键都走 wctl::drawIconPngFile / drawGlyphPng（与窗口按钮同一套加载）；
// 图缺失就只画文本，绝不画占位方块。
// iconGap = 「图标 ↔ 文本」的间隔（世界/块内单位，调用方已按 unitScale 换算好）；
// inkAlpha = 文字/图标**自己的**透明度（与格底色透明度分家，用户口径 2026-12-05）。
inline bool segSlotAlive(const SegSlot* sl) {
    if (!sl) return false;
    const bool t = sl->text && sl->text[0];
    const bool i = sl->icon && sl->icon[0];
    return t || i;
}


// 一格的内容绘制（分段/页签/按钮都走这里，只有一份实现）。
// mode 是显式的内容模式，不再靠「有没有图标」猜：
//   0 混合 = 图标在前、文本在后（缺哪样就不画哪样）
//   1 只文本 = 不画图标
//   2 只图标 = 不画文本
inline void drawSegContent(RenderDevice* dev, Font* f, const SegSlot* sl, const Rect& cell,
                           float tpx, float iconGap, const Color& inkRgb, float inkAlpha,
                           int align, int iconPos, int mode, float xOff = 0.0f) {
    const char* txt = (sl && sl->text) ? sl->text : "";
    const char* ico = (sl && sl->icon) ? sl->icon : "";
    const bool hasIco = (mode != 1) && ico[0];
    const bool hasTxt = (mode != 2) && txt[0];
    const Color ink(inkRgb.r, inkRgb.g, inkRgb.b, inkAlpha);
    if (!hasIco) {
        if (hasTxt) drawTextScaled(dev, f, txt, cell, ink, tpx, align);
        return;
    }
    const float pad = std::min(tpx * 0.30f, std::min(cell.size.x, cell.size.y) * 0.12f);
    const float availW = std::max(1.0f, cell.size.x - pad * 2.0f);
    // 图标边长：跟着格高走，但不超过「可用宽的一半」，保证永远给文本留位置
    const float side = std::max(1.0f, std::min(cell.size.y * 0.62f, availW * 0.45f));
    auto drawIcon = [&](const Rect& r) {
        // 矢量图形（shape:xxx）→ 直接画形状；否则先按文件路径加载，失败再按内置图标键试一次
        if (drawShapeIcon(dev, ico, r, inkAlpha, ink)) return;
        if (!wctl::drawIconPngFile(dev, ico, r, inkAlpha, Color(1.0f, 1.0f, 1.0f, 1.0f), 0.92f))
            wctl::drawGlyphPng(dev, ico, r, inkAlpha, ink, 0.88f);
    };
    // 文本可用的最长宽度 = 格内余量（先扣图标与间隔）—— 量出来的宽必须被这个上限夹住，
    // 否则长文本会把整组撑出格子：图标被推到中间、文字挤成右边一条（用户口径 2026-12-06）
    const float textMax = std::max(1.0f, availW - side - iconGap);
    const float twRaw  = hasTxt ? measureTextScaled(f, txt, tpx) : 0.0f;
    const float tw     = std::min(twRaw, textMax);
    const float gap    = (hasTxt && twRaw > 0.5f) ? iconGap : 0.0f;
    if (iconPos == 2 || iconPos == 3) {            // 上 / 下：图标压文字上/下方，整组竖向居中
        const float lineH = std::max(tpx, 1.0f) * 1.25f;
        const float blockH = side + (hasTxt ? gap : 0.0f) + (hasTxt ? lineH : 0.0f);
        const float y0 = cell.pos.y + (cell.size.y - blockH) * 0.5f;
        // 上下排也吃「左右偏移」：整组横向挪，**不再夹回格内**（挪多少就是多少）
        const float cx = cell.pos.x + (cell.size.x - side) * 0.5f + xOff;
        const Rect icoR(Vec2(cx, (iconPos == 2) ? y0 : y0 + (hasTxt ? lineH + gap : 0.0f)),
                        Vec2(side, side));
        drawIcon(icoR);
        if (hasTxt) {
            const float ty = (iconPos == 2) ? (y0 + side + gap) : y0;
            drawTextScaled(dev, f, txt, Rect(Vec2(cell.pos.x + pad + xOff, ty), Vec2(availW, lineH)),
                           ink, tpx, align);
        }
        return;
    }
    // 左 / 右：图标 +「间隔」+ 文本 作为一个整体居中，再整体平移（不夹回格内）
    const float total = side + gap + tw;
    const float x0 = cell.pos.x + (cell.size.x - total) * 0.5f + xOff;
    const Rect icoR(Vec2((iconPos == 1) ? (x0 + tw + gap) : x0,
                         cell.pos.y + (cell.size.y - side) * 0.5f), Vec2(side, side));
    drawIcon(icoR);
    if (hasTxt) {
        const float tx = (iconPos == 1) ? x0 : (x0 + side + gap);
        drawTextScaled(dev, f, txt, Rect(Vec2(tx, cell.pos.y), Vec2(tw, cell.size.y)),
                       ink, tpx, 0);
    }
}


// 横竖只差切分方向与文字排布，禁止各写一份（否则圆角/内边两端会走调）。
// 段数不封 4 段：2..32 段都按等分画；「显示段数」>0 且小于段数时进滑动条模式 ——
// 每段尺寸 = 整条长 / 显示段数（自动分配），选中段自动滚进可视窗（只画窗内那几格，天然不越界）。
// 「段数」= 格子数（空间），「各段文字」= 真有几个选项：多出来的格子是空格子，
// **不写默认文字、不参与选中**（不许拿「选项N」的默认值冒充一个不存在的选项）。
inline void drawSegmented(RenderDevice* dev, const Rect& box, const CtlSpec& spec,
                   const std::string& label, Font* f, bool vertical) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const float a = spec.alpha;
    const int n = std::max(2, std::min(32, spec.segs > 0 ? spec.segs : ctlDef(spec.kind).segs));
    // 真选项数：给过各段文字 → 每条文字 = 一个可选格；一条都没给 = 脚本/演示态，按段数摆
    const bool hasData = (spec.segSlots && spec.segSlotN > 0);
    // 画出来的格子数 = **段数（格子空间）**：段数是设计好的位置数，设 7 段就显示满 7 格。
    // 各段文字只决定这一格写什么：没写字的格子照样占位（轨道/空位），不画选中块、不参与选中。
    // （用户口径 2026-12-24：设 7 段、显示段数 0/1/7 都要把 7 个位置全部显示满）
    const int cells = n;
    // idx 出界 = 当前值不在这组选项里 → 一段都不高亮（别把 0 号段硬点亮成选中）
    const int sel = (spec.idx >= 0 && spec.idx < cells) ? spec.idx : -1;
    // 滑动条模式：显示段数 0 或 ≥ 格数 = 不滚（视窗 = 全部）
    int vis = spec.segVis;
    if (vis < 2 || vis > cells) vis = 0;
    const bool scroll = (vis > 0 && cells > vis);
    int first = 0, shown = cells;
    if (scroll) {
        const int focus = (sel >= 0) ? sel : 0;
        first = focus - vis / 2;                       // 选中段居中
        if (first < 0) first = 0;
        if (first > cells - vis) first = cells - vis;
        shown = vis;
    }
    // ---- 圆角（按矢量图方法，一个半径值管轨道、单格、选中块）----
    // 半径 = 设计像素 × 元素缩放（ctlRadDesign 单一入口），封顶单格短边一半；
    // 选中块按 pad 内缩，内圆角 = 外圆角 − pad（同心），转角处不会露出轨道底色。
    // ---- 间隔（四件套共用 tabGap，设计像素 0..320）----
    // 口径与「圆润值 / 格子间隔」一致：设计像素 × 元素缩放（spec.unitScale）→ 世界单位，
    // 不再按厚度/32 打折（那样 320 只会被放大后撞上限，多给的值等于白给）。用户口径 2026-12-05。
    float gGapNow = 0.0f;
    {
        const float us = std::max(0.01f, spec.unitScale);
        float gap = std::max(0.0f, std::min(320.0f, (float)spec.tabGap)) * us;
        const float slice0 = (vertical ? box.size.y : box.size.x) / (float)shown;
        if (gap > slice0 * 0.8f) gap = slice0 * 0.8f;   // 缝再大也要给单格留 20%
        gGapNow = gap;
    }
    const float cellW = vertical ? box.size.x
                                 : std::max(1.0f, (box.size.x - gGapNow * (float)(shown - 1)) / (float)shown);
    const float cellH = vertical ? std::max(1.0f, (box.size.y - gGapNow * (float)(shown - 1)) / (float)shown)
                                 : box.size.y;
    const float pitchX = vertical ? 0.0f : cellW + gGapNow;
    const float pitchY = vertical ? cellH + gGapNow : 0.0f;
    const float cellShort = std::max(1.0f, std::min(cellW, cellH));
    const float rad = ctlRadDesign(Rect(box.pos, Vec2(cellW, cellH)),
                                   spec.roundMode, spec.roundVal, spec.unitScale, spec.zoom);
    const float pad = std::min(rad * 0.35f, cellShort * 0.18f);
    const float radIn = std::max(0.0f, rad - pad);
    // 轨道覆盖视窗内全部格子（= 段数；滚动模式 = 显示段数）：没文字的格子也在轨道格位里，
    // 整条长度按格子数铺满，不再按「有字的最后一格」截短。
    const int trackCells = shown;
    // 轨道长度 = 格子数 + 它们之间的缝（N 格只有 N-1 条缝，末格右/底边齐着元素框）
    const float trackLen = (vertical ? cellH : cellW) * (float)trackCells +
                           gGapNow * (float)(trackCells > 1 ? trackCells - 1 : 0);
    const Rect track = vertical
        ? Rect(box.pos, Vec2(box.size.x, trackLen))
        : Rect(box.pos, Vec2(trackLen, box.size.y));
    // 轨道用同一个半径（也封顶自己的一半，便于只有 1 格时不成破形）
    const float radTrack = std::min(rad, std::min(track.size.x, track.size.y) * 0.5f);
    drawRoundedRect(dev, track, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, a), radTrack);
    // 字号跟「单格短边」走（自动分配后格子变窄也会跟着缩），再乘专属「文字大小」倍率
    const float ts  = (spec.textScale > 0.05f) ? spec.textScale : 1.0f;
    const float px  = textPxForCtrl(std::min(cellH, box.size.y) * 0.62f) * 0.86f * ts;
    for (int k = 0; k < shown; k++) {
        const int i = first + k;
        // 空格子（图标和文本都空 / 超出已写条数）= 只有轨道格位：不画格底、选中块、悬停与文字
        if (hasData) {
            if (i >= spec.segSlotN) continue;
            if (!segSlotAlive(&spec.segSlots[i])) continue;
        }
        const Rect cell(Vec2(box.pos.x + pitchX * (float)k,
                             box.pos.y + pitchY * (float)k),
                        Vec2(cellW, cellH));
        const bool on = (i == sel);
        const bool hovCell = (i == spec.hoverIdx);
        // 颜色编辑模式（面板「颜色编辑」）：
        //   0 = 集体编辑：常态/停留/选中/字色 + 集体透明度，一次管全部段（下面这几行）
        //   1 = 每段专属：颜色/透明度回到这一段自己的槽位（老口径）
        const SegSlot* sl = (hasData && i < spec.segSlotN) ? &spec.segSlots[i] : nullptr;
        const bool perItem = (spec.segColorMode == 1);
        const float sa = sl ? std::max(0.0f, std::min(1.0f, sl->alpha)) : 1.0f;
        const float ca = a * (perItem ? sa : spec.segAlphaAll);
        auto tintA = [ca](const Color& src) { return Color(src.r, src.g, src.b, src.a * ca); };
        Color cellBg;
        bool hasCellBg = true;
        if (perItem) {
            // 每段专属：选中 > 停留 > 常态（段自己没填 = 跟随主题）
            if (on)
                cellBg = (sl && sl->hasSel) ? tintA(sl->sel)
                        : (sl && sl->hasBg) ? tintA(sl->bg)
                                            : Color(c.accent.r, c.accent.g, c.accent.b, ca);
            else if (hovCell && sl && sl->hasHover)
                cellBg = tintA(sl->hover);
            else if (sl && sl->hasBg)
                cellBg = tintA(sl->bg);
            else
                hasCellBg = false;
        } else {
            // 集体编辑：选中 = 集体选中色（没设 = 主题强调色）；停留 = 集体停留色（没设 = 集体常态色）；
            // 常态 = 集体常态色（没设 = 不铺底，轨道主题色透出来）
            if (on) {
                cellBg = spec.hasSelColor ? tintA(spec.selColor)
                                          : Color(c.accent.r, c.accent.g, c.accent.b, ca);
            } else if (hovCell) {
                hasCellBg = spec.hasHoverColor || spec.hasOffColor;
                if (spec.hasHoverColor) cellBg = tintA(spec.hoverColor);
                else if (spec.hasOffColor) cellBg = tintA(spec.offColor);
            } else {
                hasCellBg = spec.hasOffColor;
                if (spec.hasOffColor) cellBg = tintA(spec.offColor);
            }
        }
        if (hasCellBg)
            drawRoundedRect(dev,
                            Rect(Vec2(cell.pos.x + pad, cell.pos.y + pad),
                                 Vec2(std::max(1.0f, cellW - pad * 2.0f),
                                      std::max(1.0f, cellH - pad * 2.0f))),
                            cellBg, radIn);
        // 内容 = 图标 + 文本（图标与文本的整体居中；没图标就是原来的居中文字）
        // 文字/图标透明度 = 控件 alpha × 「文字透明度」，**不乘这一格的底色透明度**（两者分开）
        const float ta = a * std::max(0.0f, std::min(1.0f, spec.textAlpha));
        // 字色：专属模式下看这一段自己的，集体模式看「字色（集体）」；都没设 = 选中按钮字色 / 常态正文色
        const Color inkRgb = perItem
                           ? ((sl && sl->hasInk) ? sl->ink
                                                 : (on ? Color(c.btnText.r, c.btnText.g, c.btnText.b, 1.0f)
                                                       : Color(c.text.r, c.text.g, c.text.b, 1.0f)))
                           : (spec.hasTextColor ? spec.textColor
                                                : (on ? Color(c.btnText.r, c.btnText.g, c.btnText.b, 1.0f)
                                                      : Color(c.text.r, c.text.g, c.text.b, 1.0f)));
        const float inkA = ta * (perItem ? ((sl && sl->hasInk) ? sl->ink.a : 1.0f)
                                         : (spec.hasTextColor ? spec.textColor.a : 1.0f));
        drawSegContent(dev, f, sl, cell, px, spec.segIconGap * std::max(0.01f, spec.unitScale),
                       inkRgb, inkA, 1, spec.iconPos, spec.segMode,
                       spec.segXOff * std::max(0.01f, spec.unitScale));
    }
}

// 页签（横/竖共用唯一实现）：与分段同一套参数模型 ——
// 「页数」= 格子空间、「各页标题」= 真页签、多出来的格子留空且不可选、
// 「显示页数」>0 且小于页数时只露这么多、选中页自动滚进可视窗。
// 横竖只差切分方向与非选中片的对齐，禁止各写一份。
inline void drawTabs(RenderDevice* dev, const Rect& box, const CtlSpec& spec,
              const std::string& label, Font* f, bool vertical, float zoomPass) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const float a = spec.alpha;
    // 长度乘子：块内按「单片的短边 / 32」派生，屏幕用 g_uiCtx.scale。
    // 不能用整块高度（竖排时块高 = 一整列，会把它当基准，圆角/间隔/字号全被撑成巨型药丸）。
    const float refLen = vertical ? box.size.x : box.size.y;
    const float u = (zoomPass > 0.0f) ? (refLen / 32.0f) : s;
    const int   gapPx = std::min(320, std::max(0, spec.tabGap));   // 设计像素 0..320
    const float gap = 8.0f * u;                           // 竖排非选中片的文字内缩
    const Color btnT(c.btnText.r, c.btnText.g, c.btnText.b, a);
    const Color ink (c.text.r, c.text.g, c.text.b, 200.0f / 255.0f * a);
    const float ts = (spec.textScale > 0.05f) ? spec.textScale : 1.0f;

    const int n = std::max(2, std::min(32, spec.segs > 0 ? spec.segs : ctlDef(spec.kind).segs));
    const bool hasData = (spec.segSlots && spec.segSlotN > 0);
    // 片数 = **页数（格子空间）**：摆几片就是几片；各片文字只决定写什么，
    // 还没写字的片照样占位（同一口径 2026-12-05：先按最终数量摆好布局）。
    const int cells = n;
    const int sel = (spec.idx >= 0 && spec.idx < cells) ? spec.idx : -1;
    int vis = spec.segVis;
    if (vis < 2 || vis > cells) vis = 0;
    const bool scroll = (vis > 0 && cells > vis);
    int first = 0, shown = cells;
    if (scroll) {
        const int focus = (sel >= 0) ? sel : 0;
        first = focus - vis / 2;
        if (first < 0) first = 0;
        if (first > cells - vis) first = cells - vis;
        shown = vis;
    }
    // 间隔：设计像素 × 元素缩放（与圆润值/格子间隔同一口径，0..320 都放得开）；
    // 上限只保证「单片还留 20% 长度」。
    const float sliceLen = vertical ? (box.size.y / (float)shown) : (box.size.x / (float)shown);
    float sliceGap = (float)gapPx * std::max(0.01f, spec.unitScale);
    const float maxGap = sliceLen * 0.8f;
    if (sliceGap > maxGap) sliceGap = maxGap;
    // 间隔只在「片与片之间」：N 片只有 N-1 个缝，末片右/底边必须齐着元素框边，
    // 不能把片宽算成 总宽/N 再减缝（那样最后会多出一整条缝，看着像右边少了一片）
    const float gapsTotal = sliceGap * (float)(shown > 1 ? shown - 1 : 0);
    const float cellLen = std::max(4.0f, (sliceLen * (float)shown - gapsTotal) / (float)shown);
    const float pitch = cellLen + sliceGap;

    if (!vertical) {                              // 横排：等值于元素框（上下也填满，不再留 14% 顶部空）
        const float tw = cellLen;
        // 圆角：与分段同一入口（设计像素 × 元素缩放，封顶单片短边一半）
        const float rad = ctlRadDesign(Rect(box.pos, Vec2(tw, box.size.y)),
                                      spec.roundMode, spec.roundVal, spec.unitScale, spec.zoom);
        const float ty = box.pos.y;
        const float th = box.size.y;
        // 字号跟「单片短边」走（横排是片高，片太窄时按片宽收），别跟整块
        const float tpx = (zoomPass > 0.0f)
            ? textPxForBlock(th, 1.0f) * ts
            : textPxForCtrl(std::min(th, tw) * 0.62f) * ts;
        for (int k = 0; k < shown; k++) {
            const int i = first + k;
            // 片数 = 页数（位置），但只绘制**真有的那几页**：图标和文本都空的片不画（位置留着）
            if (hasData) {
                if (i >= spec.segSlotN) continue;
                if (!segSlotAlive(&spec.segSlots[i])) continue;
            }
            const Rect r(Vec2(box.pos.x + pitch * (float)k, ty), Vec2(tw, th));
            const bool on = (i == sel);
            const bool hovCell = (i == spec.hoverIdx);
            // 颜色编辑模式：0 = 集体（四色 + 集体透明度）/ 1 = 每片专属（老口径）
            const SegSlot* sl = (hasData && i < spec.segSlotN) ? &spec.segSlots[i] : nullptr;
            const bool perItem = (spec.segColorMode == 1);
            const float ca = a * (perItem ? (sl ? std::max(0.0f, std::min(1.0f, sl->alpha)) : 1.0f)
                                          : spec.segAlphaAll);
            auto tintA = [ca](const Color& src) { return Color(src.r, src.g, src.b, src.a * ca); };
            if (on) {
                const bool hasOwn = perItem ? (sl && (sl->hasSel || sl->hasBg)) || spec.hasSelColor
                                            : spec.hasSelColor;
                const Color acc2 = perItem
                    ? ((sl && sl->hasSel) ? tintA(sl->sel)
                       : spec.hasSelColor ? tintA(spec.selColor)
                       : (sl && sl->hasBg) ? tintA(sl->bg)
                                           : Color(c.accent.r, c.accent.g, c.accent.b, ca))
                    : (spec.hasSelColor ? tintA(spec.selColor)
                                        : Color(c.accent.r, c.accent.g, c.accent.b, ca));
                const Color acc1 = hasOwn ? acc2
                                          : Color(c.accent2.r, c.accent2.g, c.accent2.b, ca);
                drawTopRoundedGradientRect(dev, r, acc1, acc2, rad);
                drawTopRoundedBorder(dev, r, acc2, g_uiCtx.borderWidth(), rad);
            } else {
                const Color bgc = perItem
                    ? ((sl && sl->hasBg) ? tintA(sl->bg)
                                         : Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, ca))
                    : (spec.hasOffColor ? tintA(spec.offColor)
                                        : Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, ca));
                const Color bgH = perItem
                    ? ((hovCell && sl && sl->hasHover) ? tintA(sl->hover) : bgc)
                    : ((hovCell && spec.hasHoverColor) ? tintA(spec.hoverColor) : bgc);
                drawTopRoundedRect(dev, r, bgH, rad);
                drawTopRoundedBorder(dev, r, Color(c.inputBorder.r, c.inputBorder.g,
                                                   c.inputBorder.b, 150.0f / 255.0f * ca),
                                     g_uiCtx.borderWidth(), rad);
            }
            // 文字/图标透明度 = 控件 alpha × 「文字透明度」（与这一片的底色透明度分开）
            const float ta = a * std::max(0.0f, std::min(1.0f, spec.textAlpha));
            const Color tInkRgb = perItem
                                ? ((sl && sl->hasInk) ? sl->ink
                                   : (on ? Color(btnT.r, btnT.g, btnT.b, 1.0f)
                                         : Color(ink.r, ink.g, ink.b, 1.0f)))
                                : (spec.hasTextColor ? spec.textColor
                                   : (on ? Color(btnT.r, btnT.g, btnT.b, 1.0f)
                                         : Color(ink.r, ink.g, ink.b, 1.0f)));
            const float tInkA = ta * (perItem ? ((sl && sl->hasInk) ? sl->ink.a : 1.0f)
                                              : (spec.hasTextColor ? spec.textColor.a : 1.0f));
            drawSegContent(dev, f, sl, r, tpx, spec.segIconGap * std::max(0.01f, spec.unitScale),
                           tInkRgb, tInkA, 1, spec.iconPos, spec.segMode,
                           spec.segXOff * std::max(0.01f, spec.unitScale));
        }
        return;
    }
    // 竖排：一列页签，选中片左侧圆角
    const float th2 = cellLen;
    const float tpx = textPxForCtrl(std::min(th2, box.size.x) * 0.62f) * ts;
    const float rad = ctlRadDesign(Rect(box.pos, Vec2(box.size.x, th2)),
                                  spec.roundMode, spec.roundVal, spec.unitScale, spec.zoom);
    for (int k = 0; k < shown; k++) {
        const int i = first + k;
        // 同横排：图标和文本都空的页签片不绘制（位置按页数留着）
        if (hasData) {
            if (i >= spec.segSlotN) continue;
            if (!segSlotAlive(&spec.segSlots[i])) continue;
        }
        const Rect r(Vec2(box.pos.x, box.pos.y + pitch * (float)k), Vec2(box.size.x, th2));
        const bool on = (i == sel);
        const bool hovCell = (i == spec.hoverIdx);
        // 颜色编辑模式：0 = 集体 / 1 = 每片专属（与横排同一套口径）
        const SegSlot* sl = (hasData && i < spec.segSlotN) ? &spec.segSlots[i] : nullptr;
        const bool perItem = (spec.segColorMode == 1);
        const float ca = a * (perItem ? (sl ? std::max(0.0f, std::min(1.0f, sl->alpha)) : 1.0f)
                                      : spec.segAlphaAll);
        auto tintA = [ca](const Color& src) { return Color(src.r, src.g, src.b, src.a * ca); };
        if (on) {
            const Color acc = perItem
                ? ((sl && sl->hasSel) ? tintA(sl->sel)
                   : (sl && sl->hasBg) ? tintA(sl->bg)
                                       : Color(c.accent.r, c.accent.g, c.accent.b, ca))
                : (spec.hasSelColor ? tintA(spec.selColor)
                                    : Color(c.accent.r, c.accent.g, c.accent.b, ca));
            drawCornerRadiiRect(dev, r, acc, rad, 0.0f, rad, 0.0f);
            drawLeftRoundedBorder(dev, r, acc, g_uiCtx.borderWidth(), rad);
        } else {
            const Color bgc = perItem
                ? ((sl && sl->hasBg) ? tintA(sl->bg)
                                     : Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, ca))
                : (spec.hasOffColor ? tintA(spec.offColor)
                                    : Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, ca));
            const Color bgH = perItem
                ? ((hovCell && sl && sl->hasHover) ? tintA(sl->hover) : bgc)
                : ((hovCell && spec.hasHoverColor) ? tintA(spec.hoverColor) : bgc);
            drawCornerRadiiRect(dev, r, bgH, rad, 0.0f, rad, 0.0f);
            drawLeftRoundedBorder(dev, r, Color(c.inputBorder.r, c.inputBorder.g,
                                                c.inputBorder.b, 150.0f / 255.0f * ca),
                                  g_uiCtx.borderWidth(), rad);
        }
        if (i >= cells) continue;              // 兜一层：视窗外不留字
        // 文字/图标透明度与底色分开（控件 alpha × 「文字透明度」）
        const float ta = a * std::max(0.0f, std::min(1.0f, spec.textAlpha));
        const Color tInkRgb = perItem
                            ? ((sl && sl->hasInk) ? sl->ink
                               : (on ? Color(btnT.r, btnT.g, btnT.b, 1.0f)
                                     : Color(ink.r, ink.g, ink.b, 1.0f)))
                            : (spec.hasTextColor ? spec.textColor
                               : (on ? Color(btnT.r, btnT.g, btnT.b, 1.0f)
                                     : Color(ink.r, ink.g, ink.b, 1.0f)));
        const float tInkA = ta * (perItem ? ((sl && sl->hasInk) ? sl->ink.a : 1.0f)
                                          : (spec.hasTextColor ? spec.textColor.a : 1.0f));
        // 竖排：文字/图标从左内缩半个 gap 起排（左对齐，和原来一致）
        const Rect cr(Vec2(r.pos.x + gap * 0.5f, r.pos.y), Vec2(r.size.x - gap, r.size.y));
        drawSegContent(dev, f, sl, cr, tpx, spec.segIconGap * std::max(0.01f, spec.unitScale),
                       tInkRgb, tInkA, 0, spec.iconPos, spec.segMode,
                       spec.segXOff * std::max(0.01f, spec.unitScale));
    }
}

// 控件主体：box 坐标随调用方给的空间（屏幕坐标 / 块内局部坐标）语义不变，
// 所有子控件都用系统原语画，主题色 + 圆润 + SDF 软边全部由系统包办。
// zoomPass：块的顶点投影倍率，只给需要它兜底「最小 1 屏幕像素」的子控件（如下拉按钮描边）。
//   0  = 屏幕像素调用方（子控件内部用 g_uiCtx.scale）；
//   >0 = 块内设计单位（顶点最后统一乘 zoom，子控件不许再乘 scale，否则双重缩放）。

// 超级按钮的一层内容框：把 box 按 sizeScale 缩一块，再把它的锚点（九宫格）对准 box 的同一锚点，
// 最后加偏移（世界单位）。锚点 0..8 = 左上…右下（与「绑定」同一套序）。
inline Rect superLayerBox(const Rect& box, int anch, float sizeScale, float dx, float dy) {
    const int a = std::min(8, std::max(0, anch));
    const float ax = (float)(a % 3) * 0.5f;
    const float ay = (float)(a / 3) * 0.5f;
    const float w = std::max(1.0f, box.size.x * std::max(0.02f, sizeScale));
    const float h = std::max(1.0f, box.size.y * std::max(0.02f, sizeScale));
    return Rect(Vec2(box.pos.x + ax * (box.size.x - w) + dx,
                     box.pos.y + ay * (box.size.y - h) + dy),
                Vec2(w, h));
}

// 图标层（副图）的框：按「内容区短边 × 百分比」取正方形，再把九宫格锚点对准。
// 不能复用 superLayerBox —— 那个是整框等比缩放，长条形元素（胶囊 260×64）上
// 会得到一个 151×37 的扁框，圆图标就跑到框中间、正好压在文字上（看起来像少画了一层）。
inline Rect superIconBox(const Rect& box, int anch, float sizeScale, float dx, float dy) {
    const int a = std::min(8, std::max(0, anch));
    const float ax = (float)(a % 3) * 0.5f;
    const float ay = (float)(a / 3) * 0.5f;
    const float sd = std::max(1.0f, std::min(box.size.x, box.size.y) * std::max(0.02f, sizeScale));
    return Rect(Vec2(box.pos.x + ax * (box.size.x - sd) + dx,
                     box.pos.y + ay * (box.size.y - sd) + dy),
                Vec2(sd, sd));
}

// 超级按钮的内容：元件那套「一张图 / 一个矢量」。
//   val  = png 相对路径，或 `shape:square|circle|triangle|polygon|diamond|star|arrow|capsule`
//   fit  = 0 适应（等比留白）/ 1 铺满（等比裁切）/ 2 拉伸铺满
// 与按钮的文字/贴图绘制无关：这里不碰文字，也不画按钮自己的皮肤图案。
inline bool drawSuperContent(RenderDevice* dev, const char* val, const Rect& box, int fit,
                             float alpha, const Color& tint) {
    if (!dev || !val || !val[0] || box.size.x < 1.0f || box.size.y < 1.0f) return false;
    if (std::strncmp(val, "shape:", 6) == 0) {
        // 胶囊当「底」用：它就是元素框本身（两端半圆、中间方段），铺满整个内容区。
        // 不能走下面那套「按图标 0.66 反比放大」—— 那样宽会被放大 1.5 倍、横着溢出元素框。
        if (std::strcmp(val + 6, "capsule") == 0) {
            drawRoundedRect(dev, box, Color(tint.r, tint.g, tint.b, alpha),
                            std::min(box.size.x, box.size.y) * 0.5f);
            return true;
        }
        // 矢量：drawShapeIcon 的可见边长按 box 短边 × 0.66 折算；把框按反比放大，
        // 图形正好铺满内容区（同一套形状原语，不另写一份）。
        const float k = 1.0f / 0.66f;
        const Vec2 c(box.pos.x + box.size.x * 0.5f, box.pos.y + box.size.y * 0.5f);
        const Rect big(Vec2(c.x - box.size.x * 0.5f * k, c.y - box.size.y * 0.5f * k),
                       Vec2(box.size.x * k, box.size.y * k));
        return drawShapeIcon(dev, val, big, alpha, tint);
    }
    const ImageTex& tex = g_images.load(dev, val, (int)(std::min(box.size.x, box.size.y) * 3.0f));
    if (!tex.ok()) return false;
    const float iw = (float)std::max(1, tex.w), ih = (float)std::max(1, tex.h);
    // uv 四角序与元素贴图一致：左上 / 右上 / 右下 / 左下
    Vec2 uv[4] = { Vec2(0, 0), Vec2(1, 0), Vec2(1, 1), Vec2(0, 1) };
    Rect dst = box;
    if (fit == 1) {
        // 铺满（等比裁切）：不放大顶点（会画到按钮外），改成裁 UV —— 取图中心一块和框同比例的区域
        const float boxA = box.size.x / std::max(1.0f, box.size.y);
        const float imgA = iw / ih;
        if (imgA > boxA) {                       // 图更宽：左右各裁一点
            const float keep = boxA / imgA;      // 可见宽度占整图比例
            const float x0 = (1.0f - keep) * 0.5f;
            uv[0].x = uv[3].x = x0;  uv[1].x = uv[2].x = 1.0f - x0;
        } else {                                 // 图更高：上下各裁一点
            const float keep = imgA / boxA;
            const float y0 = (1.0f - keep) * 0.5f;
            uv[0].y = uv[1].y = y0;  uv[2].y = uv[3].y = 1.0f - y0;
        }
    } else if (fit != 2) {
        // 适应（等比留白）：整张图完整放进框，居中留白
        const float s = std::min(box.size.x / iw, box.size.y / ih);
        const Vec2 sz(iw * s, ih * s);
        dst = Rect(Vec2(box.pos.x + (box.size.x - sz.x) * 0.5f,
                        box.pos.y + (box.size.y - sz.y) * 0.5f), sz);
    }
    // fit==2 拉伸：整张图铺满框（uv 不动）
    const Vec2 c(dst.pos.x + dst.size.x * 0.5f, dst.pos.y + dst.size.y * 0.5f);
    ui::drawSprite(dev, tex.tex, c, Vec2(dst.size.x * 0.5f, dst.size.y * 0.5f), 0.0f,
                   uv, Color(tint.r, tint.g, tint.b, alpha));
    return true;
}

} // namespace detail

// ---- 每个控件的画法各成一函数（2026-12-11 拆分）：原来是一个 927 行的 switch，
//      二十多个分支共用同一段前导（主题色 / 字号 / 文字色 / 三态色）。把前导收进 BCtx，
//      分支各自成成员函数，按 kBodies 表派发：新增控件 = 加一条表 + 一个函数，不再动别人。
//      前导变量在分支里只读（本轮已核对无一处赋值），所以整体按值拷进 BCtx 是安全的。
struct BCtx {
    RenderDevice* dev; const Rect& box; const CtlSpec& spec; Font* f; float zoomPass;
    ThemeColors& c; float s; float a; std::string label; float px;
    Color ink; Color btnT; float gap; Color inkCustom; const Color* inkP;
    Color hoverT; Color selT; Color hoverSelT; const Color* t4; bool hov;
    Color offC; Color selC; Color hovC; Color hovSelC; Color knobC;
    void b1();   // CTL_SWITCH
    void b2();   // CTL_SLIDER
    void b3();   // CTL_COUNTER
    void b4();   // CTL_INPUT
    void b5();   // CTL_CHECK
    void b6();   // CTL_DROPDOWN
    void b7();   // CTL_SEGMENTED
    void b8();   // CTL_SEG_V
    void b9();   // CTL_TAB_H
    void b10();   // CTL_TAB_V
    void b11();   // CTL_PROGRESS
    void b12();   // CTL_RING
    void b13();   // CTL_PALETTE
    void b14();   // CTL_WINBTNS
    void b15();   // CTL_TEXTBTN
    void b16();   // CTL_CELLS
    void b17();   // CTL_SCROLLBOX
    void b18();   // CTL_SANDBOX
    void b19();   // CTL_DIVIDER
    void b20();   // CTL_BUTTON
    void b21();   // CTL_SUPER_BTN
    void b22();   // CTL_FOLD
    void b23();   // CTL_FOLD_FRAME
    void b24();   // CTL_OPTION_SWITCH
};

} // namespace wctl
} // namespace ui