// AI生成
// 层级图系统实现（横排序布局，口径见 LayerGraphSystem.h 头注释）
//
// 2026-11-20 第四版（用户原话「横排序不要竖的」「警告隐藏|软件隐藏（缺少）|
// 正在使用层级|当前使用底（固定第一位，注意更换底要快速更新）|（横排序）底1....」）：
//   · 栏目横排：警告隐藏 → 软件隐藏 → 正在使用层级 → 当前使用底 → 底1 → 底2…
//   · 当前底固定排底页第一位；数据每帧重建，换底下一帧即刷新（无缓存）
//   · 空栏标「缺少」；每行带栈序号（1 = 该层最底）
//
// 规范对照：
//   《代码规范》§1.1 零硬编码（尺寸/字号进常量区，颜色取 ThemeColors）；
//   §15 单位契约：世界→屏幕 worldToScreenRect；字号 nodeFontPx（世界字号 × zoom）
//        直交 wctl——字与盒子同步缩放。
// ============================================================
#include "LayerGraphSystem.h"
#include "SandboxSystem.h"
#include "WindowManager.h"
#include "WinControls.h"
#include "UiContext.h"
#include "UiEngineContext.h"
#include "../Element.h"
#include "../Theme.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace ui {
namespace {

// ---- 版式（世界坐标；栏宽按内容自适应，底页数量不定、总宽随之伸缩） ----
// 2026-11-20：栏宽不再写死——按「昵称 / 层·id·状态 / 介绍 / 参数」四行里最长的一行
// 估宽（approxTextW），装不下才由 ellipText 兜底，避免参数/介绍被省略号截掉。
constexpr float kColMinW = 140.0f;  // 隐藏栏最小宽
constexpr float kShowMinW = 170.0f; // 兼容保留（旧「正在使用层级」栏最小宽）
constexpr float kColMaxW = 340.0f;  // 单栏上限（防超长介绍把版面拉爆）
constexpr float kColGap = 8.0f;
constexpr float kPadX   = 7.0f;
constexpr float kHeadH  = 26.0f;   // 栏头 / 组头高
constexpr float kRowH   = LayerGraphSystem::rowPitch();   // 行距（五行：名/层·ID·状态/绑定/介绍/参数）
constexpr float kCellH  = LayerGraphSystem::cellBox();
// 底牌里「一个绑定窗」占三行（用户口径 2026-11-21）：
//   第 1 行 昵称（游戏菜单）
//   第 2 行 层名·《ID：注册名 #实例号》（工具·《ID：game_menu #2》）
//   第 3 行 绑定=》《ID：content:底名》（回答"这窗挂在哪张底上"）
constexpr float kBaseLineH = 13.0f;                    // 行距
constexpr float kBaseWinH  = kBaseLineH * 3.0f + 2.0f; // 一个绑定窗的块高（≈41）
constexpr float kRadius = 9.0f;
constexpr float kCellRadius = 5.0f;
constexpr float kOrderW = 20.0f;   // 顺序徽标宽
constexpr float kTextPadX = 5.0f;
constexpr float kGroupGap = 6.0f;  // 层级栏内四组之间（警告/软件/底层级悬浮窗/底层级）

// ---- 字号（世界字号；屏幕 ≈ ×zoom×scale×1.2） ----
constexpr float kTitlePx  = 13.0f;
constexpr float kNamePx   = 12.0f;
constexpr float kOrderPx  = 10.5f;
constexpr float kSubPx    = 10.0f;
constexpr float kEmptyPx  = 11.0f;
constexpr float kHintPx   = 12.0f;
constexpr float kMinFitPx = 8.5f;

constexpr float kLodText = 0.55f;
constexpr float kLodBar  = 0.25f;

// 文本宽度粗估（UTF-8：ASCII ≈ 0.56em，非 ASCII 首字节 ≈ 1em）——
// 供"栏宽按内容自适应"用，避免介绍/参数被省略号裁掉。
inline float approxTextW(const std::string& s, float px) {
    float w = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char u = (unsigned char)s[i];
        if (u < 0x80) w += px * 0.56f;
        else if ((u & 0xC0) != 0x80) w += px * 1.0f;
    }
    return w;
}

inline std::string rowSubText(const LayerGraphRow& r) {
    // 格式固定：《ID：注册名 #实例号》——用户口径 2026-11-20「我不知道 ID 叫什么」
    std::string sub = r.layerName;
    if (!r.regId.empty() && r.regId != "-") {
        std::string id = r.regId;
        if (r.id > 0) { char b[16]; snprintf(b, sizeof(b), " #%d", r.id); id += b; }
        sub += u8" · 《ID：" + id + u8"》";
    }
    if (!r.state.empty()) sub += u8" · " + r.state;
    return sub;
}

inline float rowNeedW(const LayerGraphRow& r) {
    float w = approxTextW(r.nickname, kNamePx);
    w = std::max(w, approxTextW(rowSubText(r), kSubPx));
    w = std::max(w, approxTextW(r.intro,  kSubPx));
    w = std::max(w, approxTextW(r.params, kSubPx));
    return w + kOrderW + kTextPadX + 4.0f;   // 顺序徽标 + 两侧内边距
}

// ---- 右侧 chrome（归位按钮 + 竖向缩放滑条）----
// 口径 2026-11-20：这一列是**界面 chrome**，不进沙盘世界、不随 zoom/pan 动；
// 尺寸全为逻辑像素（×scale），为将来移动端（触摸缩放/归位）预留同一操作面。
// 本轮只画外观，不接点击/拖动（用户要求「只要添加 UI」）。
constexpr float kZoomBarW   = 26.0f;   // 竖条总宽
constexpr float kZoomBarGap = 8.0f;    // 距视口右/上边的留白
constexpr float kZoomTrackW = 4.0f;    // 滑轨宽
constexpr float kZoomKnob   = 12.0f;   // 滑块边长
constexpr float kZoomBtnH   = 26.0f;   // 归位钮边长（= 条宽 - 0）
constexpr float kZoomBtnGap = 4.0f;    // 刷新钮与归位钮之间
constexpr float kZoomRadius = 6.0f;
constexpr float kZoomPadV   = 8.0f;    // 条内上下留白
constexpr float kZoomLabelPx = 11.0f;  // 归位钮内字号（逻辑）
constexpr float kZoomLabelH  = 15.0f;  // 条底缩放百分比文本占高（逻辑）

// 右侧 chrome 几何：渲染与命中同源（禁止渲染、命中各算一套，尺寸漂移必错位）
struct ZoomBarGeo { Rect panel, rbtn, btn, track; };

inline ZoomBarGeo zoomBarGeo(const Rect& v, float s) {
    const float barW = kZoomBarW * s;
    const float gap  = kZoomBarGap * s;
    const float btnH = kZoomBtnH * s;
    ZoomBarGeo g;
    // 竖向拉满视口：滑轨吃掉按钮以下的全部高度（用户口径：滑条太短 → 加长）
    const float panelH = std::max(btnH + kZoomPadV * 2.0f * s, v.size.y - gap * 2.0f);
    g.panel = Rect(Vec2(v.pos.x + v.size.x - gap - barW, v.pos.y + gap), Vec2(barW, panelH));
    // 顶：刷新（彻底重算视图状态）；次：归位
    g.rbtn  = Rect(Vec2(g.panel.pos.x + (barW - btnH) * 0.5f, g.panel.pos.y + kZoomPadV * s),
                   Vec2(btnH, btnH));
    g.btn   = Rect(Vec2(g.rbtn.pos.x, g.rbtn.pos.y + btnH + kZoomBtnGap * s),
                   Vec2(btnH, btnH));
    const float ty = g.btn.pos.y + btnH + kZoomPadV * s;
    // 轨底留出 kZoomLabelH 给百分比文本（否则文本会被滑块压住）
    const float th = std::max(1.0f, (g.panel.pos.y + g.panel.size.y - kZoomPadV * s
                                     - kZoomLabelH * s) - ty);
    const float tw = kZoomTrackW * s;
    g.track = Rect(Vec2(g.panel.pos.x + (barW - tw) * 0.5f, ty), Vec2(tw, th));
    return g;
}

// 滑条命中区：按钮以下整条竖列（轨只有 4 宽，手指按不中，命中放宽到条宽）
inline Rect zoomBarHit(const ZoomBarGeo& g) {
    const float top = g.btn.pos.y + g.btn.size.y;
    return Rect(Vec2(g.panel.pos.x, top),
                Vec2(g.panel.size.x, g.panel.pos.y + g.panel.size.y - top));
}

inline Color withAlpha(const Color& c, float a) { return Color(c.r, c.g, c.b, a); }
inline Color shade(const Color& c, float k, float a) { return Color(c.r * k, c.g * k, c.b * k, a); }

// 层 → 颜色：警告红 / 软件（工具+玩家）蓝 / 底绿
inline Color layerColor(const ThemeColors& c, int layer) {
    if (layer >= 3) return c.layerWarnBg;    // GLOBAL
    if (layer >= 1) return c.layerProjBg;    // DEV / PLAYER
    return c.layerBaseBg;                    // SCENE
}

inline Font* fontOf() { return g_uiCtx.font; }

inline float fitPx(Font* f, const char* s, float px, float availW) {
    if (!s || !s[0] || availW <= 0.0f) return px;
    const float w = wctl::measureTextScaled(f, s, px);
    if (w <= 0.0f || w <= availW) return px;
    const float fit = px * (availW / w);
    return fit < kMinFitPx ? kMinFitPx : fit;
}

// 超长文本：fitPx 有 8.5 下限（保可读），长串只靠缩仍会撑出格子——
// 这里按 UTF-8 字符边界从尾部逐字裁，补「…」直到量宽装下。
inline std::string ellipText(Font* f, const std::string& src, float px, float availW) {
    if (!f || src.empty() || availW <= 0.0f) return src;
    if (px <= 0.0f) return src;
    if (wctl::measureTextScaled(f, src.c_str(), px) <= availW) return src;
    size_t n = src.size();
    while (n > 0) {
        n -= 1;
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n -= 1;  // 退到字符首字节
        const std::string t = src.substr(0, n) + u8"…";
        if (wctl::measureTextScaled(f, t.c_str(), px) <= availW) return t;
    }
    return u8"…";
}

}  // namespace

void LayerGraphSystem::drawRowCard(RenderDevice* dev, const Rect& cell,
                                   const LayerGraphRow& r, float z, float fontZoom,
                                   float alpha) {
    if (!dev) return;
    const ThemeColors& c = currentColors();
    drawRoundedRect(dev, cell, withAlpha(c.layerCellBg, alpha), kCellRadius * z);
    const Color tint = layerColor(c, r.layer);
    Rect badge = Rect(Vec2(cell.pos.x + 3.0f * z, cell.pos.y + 3.0f * z),
                      Vec2(kOrderW * z, cell.size.y - 6.0f * z));
    drawRoundedRect(dev, badge, withAlpha(tint, 0.95f * alpha), 3.0f * z);

    // 编号 = 该层从底往上数（合成行也占位：快捷栏=1、底级=1），与实例号 #N 分开
    if (r.order > 0) {
        char ob[8];
        snprintf(ob, sizeof(ob), "%d", r.order);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, ob, badge,
                             withAlpha(c.layerBandText, alpha),
                             fitPx(g_uiCtx.smallFont, ob, kOrderPx * fontZoom,
                                   badge.size.x - 2.0f * z), 1);
    }

    const float tx = cell.pos.x + (kOrderW + 5.0f) * z;
    const float tw = cell.size.x - (kOrderW + 5.0f + kTextPadX) * z;
    const float namePx = kNamePx * fontZoom;
    const float subPx  = kSubPx * fontZoom;

    // ① 昵称
    Rect nameR = Rect(Vec2(tx, cell.pos.y + 1.0f * z), Vec2(tw, 15.0f * z));
    wctl::drawTextScaled(dev, fontOf(), r.nickname.c_str(), nameR,
                         withAlpha(c.layerBandText, (r.active ? 1.0f : 0.45f) * alpha),
                         fitPx(fontOf(), r.nickname.c_str(), namePx, nameR.size.x), 0);

    // ② 层名 · 《ID：注册名 #实例号》 · 状态
    const std::string sub = rowSubText(r);
    Rect subR = Rect(Vec2(tx, cell.pos.y + 16.0f * z), Vec2(tw, 12.0f * z));
    const std::string subFit = ellipText(g_uiCtx.smallFont, sub, subPx, subR.size.x);
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, subFit.c_str(), subR,
                         withAlpha(c.layerBandText, 0.55f * alpha),
                         fitPx(g_uiCtx.smallFont, subFit.c_str(), subPx, subR.size.x), 0);

    // ③ 绑定底：喊出「这窗挂在哪张底上」（没绑底/底页本身不占位）
    float yLine = cell.pos.y + 28.0f * z;
    if (r.layer != LAYER_SCENE && !r.base.empty() && r.base != "-" && r.base != u8"—") {
        Rect br = Rect(Vec2(tx, yLine), Vec2(tw, 12.0f * z));
        const std::string bind = u8"绑定=》《ID：content:" + r.base + u8"》";
        const std::string bFit = ellipText(g_uiCtx.smallFont, bind, subPx, br.size.x);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, bFit.c_str(), br,
                             withAlpha(c.layerBandText, 0.62f * alpha),
                             fitPx(g_uiCtx.smallFont, bFit.c_str(), subPx, br.size.x), 0);
        yLine += 12.0f * z;
    }

    // ④ 介绍（怎么开 / 怎么关）；没写介绍就不占位，参数行上移
    if (!r.intro.empty()) {
        Rect ir = Rect(Vec2(tx, yLine), Vec2(tw, 12.0f * z));
        const std::string iFit = ellipText(g_uiCtx.smallFont, r.intro, subPx, ir.size.x);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, iFit.c_str(), ir,
                             withAlpha(c.layerBandText, 0.5f * alpha),
                             fitPx(g_uiCtx.smallFont, iFit.c_str(), subPx, ir.size.x), 0);
        yLine += 12.0f * z;
    }
    // ⑤ 参数（可拖/可缩/尺寸/关闭方式，配置推导）
    if (!r.params.empty()) {
        Rect pr = Rect(Vec2(tx, yLine), Vec2(tw, 12.0f * z));
        const std::string pFit = ellipText(g_uiCtx.smallFont, r.params, subPx, pr.size.x);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, pFit.c_str(), pr,
                             withAlpha(c.layerBandText, 0.42f * alpha),
                             fitPx(g_uiCtx.smallFont, pFit.c_str(), subPx, pr.size.x), 0);
    }
}

LayerGraphSystem& appLayerGraph() {
    static LayerGraphSystem inst;
    return inst;
}

void LayerGraphSystem::render(RenderDevice* dev, WindowInstance& win,
                              const LayerGraphPage& page,
                              const LayerGraphRequest& req, float alpha) {
    if (!dev) return;

    const ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;

    // ============================================================
    // 版式测算（**必须在 begin 之前**：结果作为有限沙盘的世界尺寸，
    // 系统据此算 fit 缩放，整排一屏装下、左边贴齐不留居中空隙）
    // ============================================================
    // 版式口径（用户定版 2026-11-20，2026-11-21 还原）：三根横栏
    //   警告隐藏 | 软件隐藏 | 正在使用层级（内含四组纵向：警告/软件/底悬浮窗/底）
    // 四组只列**显示中**的窗口；没显示的按层归到前两栏（这是原定版式，别再动）。
    // 分组口径（2026-11-21 用户定版）：**按绑定，不按层号**
    //   警告层级   = 警告层（等级最高，永远单独一组）
    //   软件层级   = 没绑底的工具窗（设置/调试/查看这类"不属于任何底"的窗）
    //   底层级悬浮窗 = 绑了底的窗（有 绑定=》《ID：content:xxx》，真的跟着底走）
    //   底层级     = 底页本身
    auto rowIsScene = [](const LayerGraphRow& r) { return r.layer == LAYER_SCENE; };
    auto rowIsWarn  = [](const LayerGraphRow& r) { return r.layer == LAYER_GLOBAL; };
    auto rowIsBound = [](const LayerGraphRow& r) {
        return r.layer != LAYER_SCENE && r.layer != LAYER_GLOBAL
               && !r.base.empty() && r.base != "-" && r.base != u8"—";
    };
    auto countIf = [](const std::vector<LayerGraphRow>& rows,
                      bool (*pred)(const LayerGraphRow&)) {
        int n = 0;
        for (const LayerGraphRow& r : rows) if (pred(r)) ++n;
        return n;
    };
    const int nWarnShown    = countIf(page.shown, rowIsWarn);
    const int nBoundShown   = countIf(page.shown, rowIsBound);
    const int nSoftShown    = (int)page.shown.size() - nWarnShown - nBoundShown
                            - countIf(page.shown, rowIsScene);
    const int nBaseShown    = countIf(page.shown, rowIsScene);

    const float showH = (kHeadH + (float)std::max(1, nWarnShown) * kRowH)
                      + kGroupGap
                      + (kHeadH + (float)std::max(1, nSoftShown) * kRowH)
                      + kGroupGap
                      + (kHeadH + (float)std::max(1, nBoundShown) * kRowH)
                      + kGroupGap
                      + (kHeadH + (float)std::max(1, nBaseShown) * kRowH);

    const float warnH  = kHeadH + (float)std::max(1, (int)page.hiddenWarn.size()) * kRowH;
    const float softH  = kHeadH + (float)std::max(1, (int)page.hiddenSoft.size()) * kRowH;

    // 底牌高：底ID 行 + 每个绑定窗三行块
    float baseH = 0.0f;
    for (const LayerGraphBase& b : page.bases)
        baseH = std::max(baseH, kHeadH + kBaseLineH
                               + (float)std::max(1, (int)b.windows.size()) * kBaseWinH);

    const float totalH = std::max({ warnH, softH, showH, baseH });

    // 栏 x 位置：警告隐藏 → 软件隐藏 → 正在使用层级 → 当前底 → 其余底…
    const int nBases = (int)page.bases.size();

    // 栏宽按内容自适应（最长一行估宽），上下限见 kColMinW / kColMaxW
    auto colNeedW = [](const std::vector<LayerGraphRow>& rows, float minW) {
        float w = minW;
        for (const LayerGraphRow& r : rows) w = std::max(w, rowNeedW(r));
        return std::min(w, kColMaxW);
    };
    const float warnW = colNeedW(page.hiddenWarn, kColMinW);
    const float softW = colNeedW(page.hiddenSoft, kColMinW);
    const float showW = colNeedW(page.shown,      kShowMinW);

    // 底牌宽：标题 + 底ID + 绑定窗三行里最长的一行
    float baseW = 112.0f;
    for (const LayerGraphBase& b : page.bases) {
        baseW = std::max(baseW, approxTextW(b.name, kTitlePx) + 48.0f);
        baseW = std::max(baseW, approxTextW(u8"《ID：" + b.baseId + u8"》", kSubPx) + 16.0f);
        for (const LayerGraphRow& r : b.windows) {
            std::string wid = r.regId;
            if (r.id > 0) { char bb[16]; snprintf(bb, sizeof(bb), " #%d", r.id); wid += bb; }
            if (wid.empty() || wid == "-") wid = "-";
            baseW = std::max(baseW, approxTextW(r.nickname, kSubPx) + 16.0f);
            baseW = std::max(baseW, approxTextW(r.layerName + u8"·《ID：" + wid + u8"》", kSubPx) + 16.0f);
            baseW = std::max(baseW, approxTextW(u8"绑定=》《ID：" + b.baseId + u8"》", kSubPx) + 16.0f);
        }
    }
    baseW = std::min(baseW, kColMaxW);

    const float totalW = warnW + kColGap + softW + kColGap + showW + kColGap
                       + (float)std::max(1, nBases) * baseW
                       + (float)std::max(0, nBases - 1) * kColGap;

    SandboxRequest sreq;
    sreq.viewRect    = req.viewRect;
    sreq.id          = req.id;
    sreq.minZoom     = req.minZoom;
    sreq.maxZoom     = req.maxZoom;
    sreq.initZoom    = 0.2f;          // 故意取小：由系统 fit 动态下限抬到"整排刚好装下"
    sreq.panEnabled  = true;
    sreq.zoomEnabled = true;
    sreq.showGrid    = false;
    sreq.showZoomHud = false;         // 缩放文本改画进右侧滑条，系统 HUD 会被条压住
    sreq.worldW      = totalW;        // 有限沙盘 = 内容本身：系统相对灰边 + fit 后整排完整可见
    sreq.worldH      = totalH;

    SandboxHandle h = g_sandboxes.begin(dev, win, sreq);
    if (!h.valid) return;

    const float z       = h.zoom * s;
    const bool  textOn  = z >= kLodText;
    const bool  barOnly = z < kLodBar;

    // ============================================================
    // 版式落位：世界 = 内容本身，(0,0) 就是左上角；相对灰边与平移范围由系统派发
    // ============================================================
    // 版式落位：世界 = 内容本身，以 (0,0) 为中心（沙盘口径 2026-11-30）→ 内容从 -W/2,-H/2 起排。
    const float topY = -totalH * 0.5f;
    float x = -totalW * 0.5f;   // 游标：从最左栏开始推进

    // ============================================================
    // 通用绘制件
    // ============================================================
    auto drawCard = [&](float cx, float y, float w, float hh, const Color& tint,
                        const char* title, const char* countText) {
        Rect card = g_sandboxes.worldToScreenRect(h, Vec2(cx + w * 0.5f, y + hh * 0.5f), Vec2(w, hh));
        drawRoundedRect(dev, card, withAlpha(tint, 0.92f * alpha), kRadius * z);
        if (barOnly) return card;
        Rect divider = Rect(Vec2(card.pos.x + kPadX * z, card.pos.y + kHeadH * z - 1.0f * z),
                            Vec2(card.size.x - kPadX * 2.0f * z, 1.0f * z));
        drawRect(dev, divider, shade(tint, 0.62f, 0.45f * alpha));
        if (textOn) {
            Rect t = Rect(Vec2(card.pos.x + kPadX * z, card.pos.y),
                          Vec2(card.size.x - (kPadX + 40.0f) * z, kHeadH * z));
            wctl::drawTextScaled(dev, fontOf(), title, t, withAlpha(c.layerBandText, alpha),
                                 fitPx(fontOf(), title, g_sandboxes.nodeFontPx(h, kTitlePx), t.size.x), 0);
            if (countText && countText[0]) {
                Rect cr = Rect(Vec2(card.pos.x + card.size.x - (kPadX + 38.0f) * z, card.pos.y),
                               Vec2(38.0f * z, kHeadH * z));
                wctl::drawTextScaled(dev, g_uiCtx.smallFont, countText, cr,
                                     withAlpha(c.layerBandText, 0.62f * alpha),
                                     fitPx(g_uiCtx.smallFont, countText,
                                           g_sandboxes.nodeFontPx(h, kSubPx), cr.size.x), 2);
            }
        }
        return card;
    };

    // 一行卡片：绘制体在 drawRowCard（跨面板复用同一套「数据和绘制」）
    auto drawRow = [&](const Rect& cell, const LayerGraphRow& r) {
        if (!textOn) return;
        drawRowCard(dev, cell, r, z, h.zoom, alpha);
    };

    auto emptyCell = [&](const Rect& cell, const char* tip) {
        drawRoundedRect(dev, cell, withAlpha(c.layerCellBg, 0.35f * alpha), kCellRadius * z);
        if (!textOn) return;
        Rect t = Rect(Vec2(cell.pos.x + 6.0f * z, cell.pos.y), Vec2(cell.size.x - 8.0f * z, cell.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, tip, t,
                             withAlpha(c.layerBandText, 0.45f * alpha),
                             fitPx(g_uiCtx.smallFont, tip, g_sandboxes.nodeFontPx(h, kEmptyPx),
                                   t.size.x), 1);
    };

    // ============================================================
    // 栏 1：警告隐藏（GLOBAL 层打开却没显示）
    // ============================================================
    {
        char cnt[16]; snprintf(cnt, sizeof(cnt), "%d 个", (int)page.hiddenWarn.size());
        Rect card = drawCard(x, topY, warnW, warnH, c.layerWarnBg, u8"警告隐藏", cnt);
        if (!barOnly) {
            const float left = card.pos.x + kPadX * z;
            const float rowW = (warnW - kPadX * 2.0f) * z;
            const float y0   = card.pos.y + kHeadH * z;
            const int n = std::max(1, (int)page.hiddenWarn.size());
            for (int i = 0; i < n; ++i) {
                Rect cell = Rect(Vec2(left, y0 + (float)i * kRowH * z + 2.0f * z),
                                 Vec2(rowW, kCellH * z));
                if (i < (int)page.hiddenWarn.size()) drawRow(cell, page.hiddenWarn[i]);
                else emptyCell(cell, u8"缺少");
            }
        }
        x += warnW + kColGap;
    }

    // ============================================================
    // 栏 2：软件隐藏（DEV+PLAYER 层打开却没显示）
    // ============================================================
    {
        char cnt[16]; snprintf(cnt, sizeof(cnt), "%d 个", (int)page.hiddenSoft.size());
        Rect card = drawCard(x, topY, softW, softH, c.layerProjBg, u8"软件隐藏", cnt);
        if (!barOnly) {
            const float left = card.pos.x + kPadX * z;
            const float rowW = (softW - kPadX * 2.0f) * z;
            const float y0   = card.pos.y + kHeadH * z;
            const int n = std::max(1, (int)page.hiddenSoft.size());
            for (int i = 0; i < n; ++i) {
                Rect cell = Rect(Vec2(left, y0 + (float)i * kRowH * z + 2.0f * z),
                                 Vec2(rowW, kCellH * z));
                if (i < (int)page.hiddenSoft.size()) drawRow(cell, page.hiddenSoft[i]);
                else emptyCell(cell, u8"缺少");
            }
        }
        x += softW + kColGap;
    }

    // ============================================================
    // 栏 3：正在使用层级（警告 / 软件 / 底悬浮窗 / 底 四组纵向，只列显示中的）
    // ============================================================
    {
        Rect card = drawCard(x, topY, showW, showH, c.layerCellBg, u8"正在使用层级", nullptr);
        if (!barOnly) {
            const float left = card.pos.x + kPadX * z;
            const float rowW = (showW - kPadX * 2.0f) * z;
            float y = card.pos.y + kHeadH * z;

            // kind: 0=警告层 1=软件层(未绑底) 2=底悬浮窗(已绑底) 3=底页
            auto drawGroup = [&](const char* title, int kind, const Color& tint) {
                // 组头：色块细条 + 组名
                Rect gbar = Rect(Vec2(left, y + 4.0f * z), Vec2(4.0f * z, 10.0f * z));
                drawRoundedRect(dev, gbar, withAlpha(tint, alpha), 2.0f * z);
                if (textOn) {
                    Rect gt = Rect(Vec2(left + 8.0f * z, y), Vec2(rowW - 8.0f * z, 18.0f * z));
                    wctl::drawTextScaled(dev, g_uiCtx.smallFont, title, gt,
                                         withAlpha(c.layerBandText, 0.72f * alpha),
                                         fitPx(g_uiCtx.smallFont, title,
                                               g_sandboxes.nodeFontPx(h, kSubPx), gt.size.x), 0);
                }
                y += 18.0f * z;

                int drawn = 0;
                for (const LayerGraphRow& r : page.shown) {
                    const bool inGroup =
                        kind == 0 ? rowIsWarn(r)
                      : kind == 2 ? rowIsBound(r)
                      : kind == 3 ? rowIsScene(r)
                      : (!rowIsWarn(r) && !rowIsScene(r) && !rowIsBound(r));   // 软件层 = 没绑底的工具窗
                    if (!inGroup) continue;
                    Rect cell = Rect(Vec2(left, y + (float)drawn * kRowH * z + 1.0f * z),
                                     Vec2(rowW, kCellH * z));
                    drawRow(cell, r);
                    ++drawn;
                }
                if (drawn == 0) {
                    Rect cell = Rect(Vec2(left, y + 1.0f * z), Vec2(rowW, kCellH * z));
                    emptyCell(cell, u8"本层无窗口");
                }
                y += (float)std::max(1, drawn) * kRowH * z + kGroupGap * z;
            };
            drawGroup(u8"警告层级",     0, c.layerWarnBg);    // 警告层
            drawGroup(u8"软件层级",     1, c.layerProjBg);    // 没绑底的工具窗
            drawGroup(u8"底层级悬浮窗", 2, c.layerProjBg);    // 绑了底的窗（跟着底走）
            drawGroup(u8"底层级",       3, c.layerBaseBg);    // 底页本身
        }
        x += showW + kColGap;
    }

    // ============================================================
    // 栏 4+：底页（当前底固定第一位，其余按注册序横排；换底下一帧即刷新）
    // ============================================================
    {
        // 当前底提前（固定第一位）；其余保持注册序
        std::vector<const LayerGraphBase*> ordered;
        const LayerGraphBase* cur = nullptr;
        for (const LayerGraphBase& b : page.bases) if (b.current) { cur = &b; break; }
        if (cur) ordered.push_back(cur);
        for (const LayerGraphBase& b : page.bases) if (&b != cur) ordered.push_back(&b);
        if (ordered.empty()) ordered.push_back(nullptr);   // 没有任何底：占位空牌

        for (const LayerGraphBase* bp : ordered) {
            const int nWin = bp ? (int)bp->windows.size() : 0;
            const float hh = kHeadH + kBaseLineH + (float)std::max(1, nWin) * kBaseWinH;
            // 底牌配色（2026-11-20 用户口径）：灰白 = 正在使用（前台显示中），
            // 绿 = 后台（已注册但没在前台）。当前底永远排第一位（见上方 ordered），
            // 换底后下一帧重排，绿的换成灰白、原来的灰白退回绿。
            const Color tint = bp ? (bp->current ? c.layerCellBg : c.layerBaseBg) : c.layerCellBg;
            const std::string title = bp ? (bp->current ? (bp->name + u8" · 当前") : bp->name)
                                         : std::string(u8"缺少");
            char cnt[16];
            snprintf(cnt, sizeof(cnt), u8"%d 窗", nWin);
            Rect card = drawCard(x, topY, baseW, hh, tint, title.c_str(), bp ? cnt : nullptr);
            if (bp && !barOnly) {
                const float left = card.pos.x + kPadX * z;
                const float rowW = (baseW - kPadX * 2.0f) * z;
                const float y0   = card.pos.y + kHeadH * z;
                if (textOn) {
                    Rect idr = Rect(Vec2(left, y0), Vec2(rowW, 12.0f * z));
                    const float idPx = g_sandboxes.nodeFontPx(h, kSubPx);
                    const std::string idText = u8"《ID：" + bp->baseId + u8"》";
                    const std::string idFit = ellipText(g_uiCtx.smallFont, idText, idPx, idr.size.x);
                    wctl::drawTextScaled(dev, g_uiCtx.smallFont, idFit.c_str(), idr,
                                         withAlpha(c.layerBandText, 0.55f * alpha),
                                         fitPx(g_uiCtx.smallFont, idFit.c_str(), idPx, idr.size.x), 0);
                }
                int i = 0;
                for (const LayerGraphRow& r : bp->windows) {
                    if (!textOn) { ++i; continue; }
                    const float lbPx = g_sandboxes.nodeFontPx(h, kSubPx);
                    const float yBlk = y0 + (13.0f + (float)i * kBaseWinH) * z;

                    // 三行固定结构（每行都是独立矩形：先裁断再按可用宽缩字号）
                    auto drawLine = [&](int ln, const std::string& txt, float a) {
                        Rect lr = Rect(Vec2(left, yBlk + (float)ln * kBaseLineH * z),
                                       Vec2(rowW, (kBaseLineH - 1.0f) * z));
                        const std::string fit = ellipText(g_uiCtx.smallFont, txt, lbPx, lr.size.x);
                        wctl::drawTextScaled(dev, g_uiCtx.smallFont, fit.c_str(), lr,
                                             withAlpha(c.layerBandText, a * alpha),
                                             fitPx(g_uiCtx.smallFont, fit.c_str(), lbPx, lr.size.x), 0);
                    };

                    // ① 昵称
                    drawLine(0, r.nickname.empty() ? std::string(u8"—") : r.nickname, 0.92f);

                    // ② 层名·《ID：注册名 #实例号》
                    std::string wid = r.regId;
                    if (r.id > 0) { char b[16]; snprintf(b, sizeof(b), " #%d", r.id); wid += b; }
                    if (wid.empty() || wid == "-") wid = "-";
                    drawLine(1, r.layerName + u8"·《ID：" + wid + u8"》", 0.70f);

                    // ③ 绑定=》《ID：content:底名》
                    drawLine(2, u8"绑定=》《ID：" + bp->baseId + u8"》", 0.55f);
                    ++i;
                }
            }
            x += baseW + kColGap;
        }
    }

    g_sandboxes.end(dev, h, alpha);
    drawZoomChrome(dev, win, h, req, alpha);
}

// 单栏平铺页（2026-12-13）：F2 →「游戏渲染层级」。
// 与层级页共用：同一套沙盘（缩放/平移/归位）、同一套卡片与行卡、同一段右侧 chrome。
// 只有一栏，行 = 渲染层（顺序 = 层表顺序，第一行最先画）。
void LayerGraphSystem::renderFlat(RenderDevice* dev, WindowInstance& win, const char* title,
                                  const std::vector<LayerGraphRow>& rows,
                                  const LayerGraphRequest& req, float alpha) {
    if (!dev) return;

    const ThemeColors& c = currentColors();

    // 栏宽按最长一行估宽（与层级页同一口径：装不下才省略号兜底）
    float colW = kColMinW;
    for (const LayerGraphRow& r : rows) colW = std::max(colW, rowNeedW(r));
    colW = std::min(colW, kColMaxW);

    const int   nRows = std::max(1, (int)rows.size());
    const float totalW = colW;
    const float totalH = kHeadH + (float)nRows * kRowH;

    SandboxRequest sreq;
    sreq.viewRect    = req.viewRect;
    sreq.id          = req.id;
    sreq.minZoom     = req.minZoom;
    sreq.maxZoom     = req.maxZoom;
    sreq.initZoom    = req.initZoom;  // 单栏页由调用方给「一开就看清」的默认倍率
    sreq.panEnabled  = true;
    sreq.zoomEnabled = true;
    sreq.showGrid    = false;
    sreq.showZoomHud = false;
    sreq.worldW      = totalW;
    sreq.worldH      = totalH;

    SandboxHandle h = g_sandboxes.begin(dev, win, sreq);
    if (!h.valid) return;

    const float z       = h.zoom * g_uiCtx.scale;
    const bool  textOn  = z >= kLodText;
    const bool  barOnly = z < kLodBar;

    char cnt[16];
    snprintf(cnt, sizeof(cnt), "%d 层", (int)rows.size());

    const float left = -totalW * 0.5f;
    const float topY = -totalH * 0.5f;

    // 卡片（整张底 + 栏头 + 分隔线 + 计数）
    const Rect cardFull = g_sandboxes.worldToScreenRect(h, Vec2(left + totalW * 0.5f, topY + totalH * 0.5f),
                                                        Vec2(totalW, totalH));
    drawRoundedRect(dev, cardFull, withAlpha(c.layerCellBg, 0.92f * alpha), kRadius * z);
    if (!barOnly) {
        drawRect(dev, Rect(Vec2(cardFull.pos.x + kPadX * z, cardFull.pos.y + kHeadH * z - 1.0f * z),
                           Vec2(cardFull.size.x - kPadX * 2.0f * z, 1.0f * z)),
                 shade(c.layerCellBg, 0.62f, 0.45f * alpha));
        if (textOn) {
            Rect t = Rect(Vec2(cardFull.pos.x + kPadX * z, cardFull.pos.y),
                          Vec2(cardFull.size.x - (kPadX + 40.0f) * z, kHeadH * z));
            wctl::drawTextScaled(dev, fontOf(), title, t, withAlpha(c.layerBandText, alpha),
                                 fitPx(fontOf(), title, g_sandboxes.nodeFontPx(h, kTitlePx), t.size.x), 0);
            Rect cr = Rect(Vec2(cardFull.pos.x + cardFull.size.x - (kPadX + 38.0f) * z, cardFull.pos.y),
                           Vec2(38.0f * z, kHeadH * z));
            wctl::drawTextScaled(dev, g_uiCtx.smallFont, cnt, cr,
                                 withAlpha(c.layerBandText, 0.62f * alpha),
                                 fitPx(g_uiCtx.smallFont, cnt, g_sandboxes.nodeFontPx(h, kSubPx),
                                       cr.size.x), 2);
        }
        const float rowW = (totalW - kPadX * 2.0f) * z;
        const float x0   = cardFull.pos.x + kPadX * z;
        const float y0   = cardFull.pos.y + kHeadH * z;
        for (int i = 0; i < (int)rows.size(); ++i) {
            Rect cell = Rect(Vec2(x0, y0 + (float)i * kRowH * z + 1.0f * z), Vec2(rowW, kCellH * z));
            drawRowCard(dev, cell, rows[i], z, h.zoom, alpha);
        }
    }

    g_sandboxes.end(dev, h, alpha);
    drawZoomChrome(dev, win, h, req, alpha);
}

// 右侧 chrome：归位钮 + 竖向缩放滑条（可点、可拖）
// 位置按视口算、尺寸 ×scale，不随 zoom/pan 动；移动端复用同一操作面。
// 几何走 zoomBarGeo（与命中同源）；交互状态见 applyZoomFromY / handlePress。
// 两个页签（UI引擎层级 / 游戏渲染层级）共用这一段（2026-12-13 提取）。
void LayerGraphSystem::drawZoomChrome(RenderDevice* dev, WindowInstance& win, const SandboxHandle& h,
                                      const LayerGraphRequest& req, float alpha) {
    const ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    {
        ChromeSnap* cs = chromeOf(win.id);
        if (!cs) {
            chrome_.push_back(ChromeSnap{});
            cs = &chrome_.back();
            cs->winId = win.id;
        }
        cs->id       = (req.id && req.id[0]) ? req.id : id_;
        cs->viewRect = h.viewRect;
        cs->minZoom  = req.minZoom;
        cs->maxZoom  = req.maxZoom;
        // 有限沙盘的 minZoom 由系统按 fit 抬高（req.minZoom 是请求下限），
        // 滑条必须用**运行时真值**，否则底部一段拖了没反应
        if (const SandboxState* stt = g_sandboxes.find(win.id, req.id)) {
            cs->minZoom = stt->minZoom;
            cs->maxZoom = stt->maxZoom;
        }

        const ZoomBarGeo g = zoomBarGeo(h.viewRect, s);

        drawRoundedRect(dev, g.panel, withAlpha(c.bg3, 0.86f * alpha), kZoomRadius * s);
        drawRoundedRect(dev, g.rbtn, withAlpha(c.btnBg1, alpha), 4.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, u8"刷", g.rbtn,
                             withAlpha(c.btnText, alpha), kZoomLabelPx, 1);
        drawRoundedRect(dev, g.btn, withAlpha(c.btnBg1, alpha), 4.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, u8"归", g.btn,
                             withAlpha(c.btnText, alpha), kZoomLabelPx, 1);

        // 滑轨：顶部 = 最大缩放、底部 = 最小缩放
        const float tw = g.track.size.x;
        drawRoundedRect(dev, g.track, withAlpha(c.bg1, alpha), tw * 0.5f);

        const float lo = cs->minZoom, hi = cs->maxZoom;
        const float t = (hi > lo) ? std::min(1.0f, std::max(0.0f, (h.zoom - lo) / (hi - lo))) : 1.0f;
        const float th = g.track.size.y;
        const float fillH = th * t;
        if (fillH > 0.5f) {
            Rect fill(Vec2(g.track.pos.x, g.track.pos.y + th - fillH), Vec2(tw, fillH));
            drawRoundedRect(dev, fill, withAlpha(c.accent, alpha), tw * 0.5f);
        }
        const float knob = kZoomKnob * s;
        const float kcy = std::min(g.track.pos.y + th, std::max(g.track.pos.y,
                                                              g.track.pos.y + th - fillH));
        Rect k(Vec2(g.track.pos.x + tw * 0.5f - knob * 0.5f, kcy - knob * 0.5f),
               Vec2(knob, knob));
        drawRoundedRect(dev, k, withAlpha(c.accent, alpha), knob * 0.5f);

        // 缩放百分比：画在条底专用空位（系统 HUD 已关，避免被条压住）
        char pct[16];
        snprintf(pct, sizeof(pct), "%d%%", (int)(h.zoom * 100.0f + 0.5f));
        Rect pr(Rect(Vec2(g.panel.pos.x, g.panel.pos.y + g.panel.size.y
                          - (kZoomLabelH + kZoomPadV * 0.5f) * s),
                     Vec2(g.panel.size.x, kZoomLabelH * s)));
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, pct, pr,
                             withAlpha(c.layerBandText, alpha),
                             fitPx(g_uiCtx.smallFont, pct, kZoomLabelPx,
                                   pr.size.x - 4.0f * s), 1);
    }
}

// 按窗口取 chrome 快照（渲染时写入；还没画过的窗口 = 无快照）
LayerGraphSystem::ChromeSnap* LayerGraphSystem::chromeOf(int winId) {
    for (ChromeSnap& s : chrome_) if (s.winId == winId) return &s;
    return nullptr;
}

bool LayerGraphSystem::handlePress(WindowInstance& win, const Vec2& m) {
    ChromeSnap* cs = chromeOf(win.id);
    if (!cs) return false;                        // 该窗口未渲染过快照 → 不接 chrome 命中
    const ZoomBarGeo g = zoomBarGeo(cs->viewRect, g_uiCtx.scale);
    if (g.rbtn.contains(m)) {                     // 刷新：彻底重算（丢沙盘状态 → 下一步重建+fit）
        zoomDragWin_ = 0;
        g_sandboxes.removeWindow(win.id);         // zoom/pan/world/minZoom 全部丢弃，不留旧值
        cs->minZoom = 0.0f; cs->maxZoom = 0.0f;   // 下一帧由 begin 重新算出真值
        return true;
    }
    if (g.btn.contains(m)) {                      // 归位：pan/zoom 回初始居中
        zoomDragWin_ = 0;
        g_sandboxes.resetView(win, cs->id.c_str());
        return true;
    }
    if (zoomBarHit(g).contains(m)) {              // 滑条：按下即跳到该位置并进入拖动
        zoomDragWin_ = win.id;
        applyZoomFromY(win, m.y);
        return true;
    }
    return g_sandboxes.handlePress(win, m, true);
}

void LayerGraphSystem::handleDrag(WindowInstance& win, const Vec2& m) {
    if (zoomDragWin_ != 0 && zoomDragWin_ == win.id) {
        applyZoomFromY(win, m.y);
        return;
    }
    g_sandboxes.handleDrag(win, m);
}

void LayerGraphSystem::endDrag() {
    zoomDragWin_ = 0;
    g_sandboxes.endDrag();
}

void LayerGraphSystem::applyZoomFromY(WindowInstance& win, float screenY) {
    ChromeSnap* cs = chromeOf(win.id);
    if (!cs) return;
    const ZoomBarGeo g = zoomBarGeo(cs->viewRect, g_uiCtx.scale);
    if (g.track.size.y <= 0.0f) return;
    // 顶部 = maxZoom、底部 = minZoom
    const float frac = (g.track.pos.y + g.track.size.y - screenY) / g.track.size.y;
    const float t = std::min(1.0f, std::max(0.0f, frac));
    const float z = cs->minZoom + (cs->maxZoom - cs->minZoom) * t;
    g_sandboxes.setZoom(win, cs->id.c_str(), z);
}

bool LayerGraphSystem::handleWheel(WindowInstance&, const Vec2&, float) {
    // 滚轮缩放已由系统派发（WindowManager::onWheel → g_sandboxes.handleWheel）：
    // 默认裸滚轮/Ctrl+滚轮 = 光标缩放，Shift+滚轮 = 横向平移（系统保留的旧语义）。
    // 图谱只需在 begin 里声明 wheelZoomStep 或调 applyWheelZoom 改档/禁用。
    return false;
}

void LayerGraphSystem::updateHover(WindowInstance& win, const Vec2& m) {
    g_sandboxes.updateHover(win, m);
}

bool LayerGraphSystem::resetView(WindowInstance& win, const char* id) {
    return g_sandboxes.resetView(win, id ? id : id_);
}

} // namespace ui

