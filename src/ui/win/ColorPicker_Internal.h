#pragma once
// ColorPicker_Internal.h：picker 模块私有状态 / 布局 / 工具与色区绘制助手（两个 cpp 共用）
// 从 WinHandlers_ColorPicker.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
// AI生成
// ============================================================
// 颜色选择器处理器（HSV 拾色 + Alpha 滑条 + 精确输入 + 预设色）
// 布局单源化：layout() 一次计算，render/hover/click 共用。
// 拖拽交互（SV 区/Hue 条/Alpha 滑条）由 WindowManager 转发 drag/release。
//
// 精确输入：R/G/B/Alpha/Hex 值框统一走 TextInputSystem（全引擎输入框
// 唯一认知）：click 命中值框 requestFocus（预填当前值），Enter/点击他处
// 提交（onCommit 解析写 HSV/Alpha/写回目标），Esc 放弃恢复原值，
// 编辑中快捷键系统自动豁免。Hex 支持 #RGB / #RRGGBB / #AARRGGBB
// （# 可省略）；Alpha 滑条与数值输入并存。
//
// 写回目标四种绑定模式（注入后帧末 Poll 消费）：
//   0 = 独立模式（不写回）
//   1 = 主题色项（55 色项表：g_themes[theme].colors.*member）
//   2 = 自定义背景槽位（g_bgCustom：纯色/渐变四角/网格底/网格线）
//   3 = 任意 Color* 目标
//   4 = 主题色令牌（写 int：0=非主题色，n=色项下标+1）——与本文件的 Color* 目标可并存：
//       点主题色块 → 只写令牌（附一份解析色快照给只认 Color 的消费方）；
//       再动 SV/Hue/预设/RGB/Hex/步进 → 令牌清 0，回裸色路径。
//       拿到令牌的一方必须经 ColorItemValue(令牌-1) 到系统现查 —— 所以元素色
//       跟着主题切换实时变化，不是把当时那个色值拷走。色块本身只是「现值的预览」。
// ============================================================
#include "WinHandlers.h"
#include "core/Text.h"
#include "UiContext.h"
#include "RegionSystem.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "TextInputSystem.h"
#include "WindowManager.h"   // g_winMgr.textInput()：统一文本输入系统访问
#include "../Element.h"
#include "../Theme.h"
#include "../Background.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>


namespace ui {
namespace picker {

// ====== 模块私有状态（每窗口实例独立） ======
struct State {
    float h = 210.0f, s = 0.7f, v = 0.8f;  // HSV
    int alpha = 255;
    int drag = 0;               // 拖拽目标：0=无 1=SV区 2=Hue条 3=Alpha
    bool hoverSV = false, hoverHue = false, hoverAlpha = false;
    int hoverPreset = -1;
    int tab = 0;                // 当前页：0 自己调色 1 快捷颜色 2 系统配色
    int hoverTab = -1;

    // ---- 当前色 | 之前色 双色块 ----
    // 绑定模式（主题工作室注入，bindMode!=0）：绑定时快照目标原色 → hasPrev=true，
    //   「之前色」显示该快照，按下还原；独立模式（bindMode==0，用户调用打开）：
    //   hasPrev 不参与 → 「之前色」实时等同当前色（跟随，显示一样）。
    int  prevR = 0, prevG = 0, prevB = 0, prevA = 255;
    bool hasPrev = false;
    bool hoverPrev = false;

    // ---- 明亮 / 饱和度 步进按钮 hover（0=明亮- 1=明亮+ 2=饱和- 3=饱和+） ----
    bool hoverStep[4] = {false, false, false, false};

    // ---- 写回目标（绑定模式见文件头注释；bindMode=0 时全部写回跳过） ----
    int bindMode = 0;                       // 0=独立 1=主题色项 2=背景槽位 3=自定义Color* 4=含令牌绑定
    int targetTheme = -1;                   // bindMode=1：目标主题索引
    int targetItemIndex = -1;               // bindMode=1：55 色项表索引（调试展示用）
    Color ThemeColors::*targetField = nullptr;  // bindMode=1：目标颜色成员指针
    int targetBgSlot = -1;                  // bindMode=2：背景槽位 0-6
    Color* targetCustom = nullptr;          // bindMode=3：自定义颜色目标指针

    // ---- 主题色令牌（与 Color* 目标并存；选择器只写这个 int，颜色由消费方现查）----
    int* targetRole = nullptr;              // 目标 int（0=非主题色，n=色项下标+1）
    int  roleSel = -1;                      // 当前选中的色项下标（-1 = 正在用 HSV 自定义色）
    int  hoverRole = -1;
    // 本次打开只允许裸色（基本色 / 图标色这类要落盘的真实颜色）：
    // 「系统配色」页不画、不响应，绝不可能存成跟随主题的令牌。
    bool bareOnly = false;

    // ---- 精确输入（R/G/B/Alpha/Hex 值框；交互全归 TextInputSystem） ----
    EditText edits[5];   // 0=R 1=G 2=B 3=Alpha 4=Hex（beginEdit 配置）

    // 字形预热是否做过（每窗口一次；原 CP::bakeGlyphs 的 static 收进窗口 State）
    bool baked = false;
};

// ====== 布局（单源计算） ======
// 版式：顶部三页签（自己调色 / 快捷颜色 / 系统配色）→ 当前页内容区 → 底部当前色/之前色。
// 「系统配色」不再挤在页面最下面当一条尾巴：它自己占一整页，55 项在页内走系统滚动容器。
struct Layout {
    float pad = 0, cx = 0, cw = 0;
    Rect tabRow;                // 页签行
    Rect tabs[3];               // 三枚等宽页签
    Rect body;                  // 当前页内容区（render / click / hover 共用）
    Rect preview;               // 当前色（底部常驻，三页共用）
    Rect prevSwatch;            // 之前色（底部常驻；按下还原）
    Rect curLbl, prevLbl;

    // ---- 页 0：自己调色 ----
    Rect sv, hue;               // SV 拾色区 / Hue 竖条
    Rect rgbLbl[3], rgbVal[3];
    Rect alphaLbl, alphaSlider, alphaVal;
    Rect hexLbl, hexVal;
    Rect brightLbl, brightMinus, brightPlus;
    Rect satLbl, satMinus, satPlus;

    // ---- 页 1：快捷颜色（48 个预设，8×6 排布）----
    Rect presets[48];
    int  presetCols = 0, presetCount = 0;

    // ---- 页 2：系统配色（3 列卡片网格：一组一张卡，卡内只有色块，不码字符）----
    Rect  roleName;             // 顶部一行：悬停/选中项的「名称 + 精确色值」
    Rect  roleArea;             // 卡片区（系统滚动容器）
    Rect  roleCards[16];        // 每张组卡（内容坐标）
    int   roleCardGroup[16];    // 卡 → 组下标
    int   roleCardCount = 0;
    float roleHeadH = 0;        // 卡内标题行高
    float roleSwSide = 0;       // 色块边长
    Rect  roleSwatch[64];       // 每个色块（内容坐标）
    int   roleSwatchItem[64];   // 色块 → 色项下标
    int   roleSwatchCount = 0;
    float roleContentH = 0;
};

static const char* kTabNames[3] = { u8"自己调色", u8"快捷颜色", u8"系统配色" };
static const char* kRoleHint = u8"点选 = 存令牌（跟随主题）";

static Layout layout(const WindowInstance& win) {
    Layout L;
    const float s = g_uiCtx.scale;
    const float titleH = win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f;
    L.pad = 14.0f * s;
    L.cx = win.x + L.pad;
    L.cw = std::max(40.0f, win.w - L.pad * 2.0f);

    // 页签行（三枚等宽，间距 4）
    const float tabH = 24.0f * s, tabGap = 4.0f * s;
    L.tabRow = Rect(Vec2(L.cx, win.y + titleH + 10.0f * s), Vec2(L.cw, tabH));
    const float tabW = std::max(20.0f, (L.cw - tabGap * 2.0f) / 3.0f);
    for (int i = 0; i < 3; i++)
        L.tabs[i] = Rect(Vec2(L.cx + (float)i * (tabW + tabGap), L.tabRow.pos.y),
                         Vec2(tabW, tabH));

    // 底部常驻：当前色 / 之前色（标签在色块下面，占 lblH）
    const float footSw = 34.0f * s, footH = 26.0f * s, lblH = 11.0f * s, footGap = 6.0f * s;
    const float footY = win.y + win.h - L.pad - footH - lblH - 2.0f * s;
    L.preview    = Rect(Vec2(L.cx, footY), Vec2(footSw, footH));
    L.prevSwatch = Rect(Vec2(L.cx + footSw + footGap, footY), Vec2(footSw, footH));
    L.curLbl  = Rect(Vec2(L.cx, footY + footH + 1.0f * s), Vec2(footSw, lblH));
    L.prevLbl = Rect(Vec2(L.cx + footSw + footGap, footY + footH + 1.0f * s), Vec2(footSw, lblH));

    // 内容区 = 页签行下方 → 底部色块上方
    const float bodyY = L.tabRow.pos.y + tabH + 8.0f * s;
    const float bodyB = footY - 10.0f * s;
    L.body = Rect(Vec2(L.cx, bodyY), Vec2(L.cw, std::max(60.0f, bodyB - bodyY)));

    const float rowH = 26.0f * s, aRowH = 22.0f * s, stpRowH = 22.0f * s, rowGap = 8.0f * s;
    const float fixedH = rowH + aRowH + rowH + stpRowH + rowGap * 4.0f;   // 页0 四行 + 间距

    // ---- 页 0：SV + Hue，下面 RGB / 透明度 / Hex / 明暗饱和 四行 ----
    {
        const float hueW = 22.0f * s, hueGap = 8.0f * s;
        const float svH = std::max(50.0f * s, std::min(240.0f * s, L.body.size.y - fixedH - 8.0f * s));
        L.sv  = Rect(L.body.pos, Vec2(std::max(20.0f, L.body.size.x - hueW - hueGap), svH));
        L.hue = Rect(Vec2(L.body.pos.x + L.body.size.x - hueW, L.body.pos.y), Vec2(hueW, svH));

        float cy = L.body.pos.y + svH + rowGap;
        const float lblW = 12.0f * s, rgbGap = 10.0f * s;
        const float cellW = std::max(40.0f, (L.cw - lblW * 3.0f - rgbGap * 2.0f) / 3.0f);
        for (int i = 0; i < 3; i++) {
            const float rx = L.cx + (float)i * (cellW + rgbGap);
            L.rgbLbl[i] = Rect(Vec2(rx, cy), Vec2(lblW, rowH));
            L.rgbVal[i] = Rect(Vec2(rx + lblW + 4.0f * s, cy),
                               Vec2(std::max(20.0f, cellW - lblW - 4.0f * s), rowH));
        }
        cy += rowH + rowGap;
        L.alphaLbl    = Rect(Vec2(L.cx, cy), Vec2(42.0f * s, aRowH));
        L.alphaSlider = Rect(Vec2(L.cx + 46.0f * s, cy + aRowH * 0.35f),
                             Vec2(std::max(20.0f, L.cw - 46.0f * s - 58.0f * s), 6.0f * s));
        L.alphaVal    = Rect(Vec2(L.cx + L.cw - 50.0f * s, cy), Vec2(50.0f * s, aRowH));
        cy += aRowH + rowGap;
        L.hexLbl = Rect(Vec2(L.cx, cy), Vec2(42.0f * s, rowH));
        L.hexVal = Rect(Vec2(L.cx + 46.0f * s, cy),
                        Vec2(std::max(20.0f, L.cw - 46.0f * s), rowH));
        cy += rowH + rowGap;
        const float stpBtnW = 22.0f * s, stpGap = 4.0f * s, stpLblW = 36.0f * s;
        L.brightLbl   = Rect(Vec2(L.cx, cy), Vec2(stpLblW, stpRowH));
        L.brightMinus = Rect(Vec2(L.cx + stpLblW + stpGap, cy), Vec2(stpBtnW, stpRowH));
        L.brightPlus  = Rect(Vec2(L.cx + stpLblW + stpGap + stpBtnW + stpGap, cy),
                             Vec2(stpBtnW, stpRowH));
        const float rx2 = L.cx + L.cw * 0.5f;
        L.satLbl   = Rect(Vec2(rx2, cy), Vec2(stpLblW, stpRowH));
        L.satMinus = Rect(Vec2(rx2 + stpLblW + stpGap, cy), Vec2(stpBtnW, stpRowH));
        L.satPlus  = Rect(Vec2(rx2 + stpLblW + stpGap + stpBtnW + stpGap, cy),
                          Vec2(stpBtnW, stpRowH));
    }

    // ---- 页 1：快捷颜色（48 个预设，整页居中排布）----
    {
        const float gap2 = 6.0f * s;
        L.presetCols = 8;                              // 48 = 8×6：正好整除，不留孤块
        const float chip = std::max(14.0f * s,
                                    (L.body.size.x - gap2 * (float)(L.presetCols - 1)) /
                                        (float)L.presetCols);
        L.presetCount = 48;
        const int rows = (L.presetCount + L.presetCols - 1) / L.presetCols;
        const float totalH = (float)rows * chip + (float)(rows - 1) * gap2;
        const float y0 = L.body.pos.y + std::max(0.0f, (L.body.size.y - totalH) * 0.5f);
        for (int i = 0; i < L.presetCount; i++) {
            const int col = i % L.presetCols, row = i / L.presetCols;
            L.presets[i] = Rect(Vec2(L.cx + (float)col * (chip + gap2),
                                     y0 + (float)row * (chip + gap2)),
                                Vec2(chip, chip));
        }
    }

    // ---- 页 2：系统配色（3 列卡片网格，参照主题工作室：组名 + 卡内色块）----
    {
        L.roleName = Rect(L.body.pos, Vec2(L.body.size.x, 13.0f * s));
        const float y0 = L.roleName.pos.y + L.roleName.size.y + 6.0f * s;
        L.roleArea = Rect(Vec2(L.cx, y0),
                          Vec2(L.body.size.x,
                               std::max(40.0f, L.body.pos.y + L.body.size.y - y0)));

        const float cardGap = 8.0f * s;
        const float sbReserve = 14.0f * s;        // 滚动条轨道让位
        const int   cardCols = 3;                 // 一行三张卡
        const float cardW = std::max(60.0f,
                                     (L.roleArea.size.x - sbReserve - cardGap * (float)(cardCols - 1)) /
                                         (float)cardCols);
        const float cardPad = 6.0f * s;           // 卡内边距
        const float inGap   = 4.0f * s;           // 卡内色块间距
        const int   inCols  = 3;                  // 卡内三列色块
        L.roleSwSide = std::max(10.0f,
                                (cardW - cardPad * 2.0f - inGap * (float)(inCols - 1)) /
                                    (float)inCols);
        L.roleHeadH = 14.0f * s;
        L.roleCardCount = 0;
        L.roleSwatchCount = 0;

        const int gc = ColorItemGroupCount();
        const int maxCards = (int)(sizeof(L.roleCards) / sizeof(L.roleCards[0]));
        float y = 0.0f;
        for (int gi = 0; gi < gc; gi += cardCols) {
            // 本行三张卡先量高（卡片行对齐，跟参考图一致），再统一摆放
            float rowH = 0.0f;
            for (int k = 0; k < cardCols && gi + k < gc; k++) {
                const int cnt = ColorItemGroupSize(gi + k);
                const int rows = std::max(1, (cnt + inCols - 1) / inCols);
                const float h = cardPad * 2.0f + L.roleHeadH + (float)rows * L.roleSwSide +
                                (float)(rows - 1) * inGap;
                if (h > rowH) rowH = h;
            }
            for (int k = 0; k < cardCols && gi + k < gc; k++) {
                const int g = gi + k;
                if (L.roleCardCount >= maxCards) break;
                const Rect card(Vec2(L.roleArea.pos.x + (float)k * (cardW + cardGap),
                                     L.roleArea.pos.y + y),
                                Vec2(cardW, rowH));
                L.roleCards[L.roleCardCount] = card;
                L.roleCardGroup[L.roleCardCount] = g;
                L.roleCardCount++;

                const int cnt = ColorItemGroupSize(g);
                const int start = ColorItemGroupStart(g);
                const int total = ColorItemCount();
                for (int t = 0; t < cnt; t++) {
                    const int idx = start + t;
                    if (idx < 0 || idx >= total) continue;
                    if (L.roleSwatchCount >= (int)(sizeof(L.roleSwatch) / sizeof(L.roleSwatch[0])))
                        break;
                    L.roleSwatch[L.roleSwatchCount] =
                        Rect(Vec2(card.pos.x + cardPad + (float)(t % inCols) * (L.roleSwSide + inGap),
                                  card.pos.y + cardPad + L.roleHeadH +
                                      (float)(t / inCols) * (L.roleSwSide + inGap)),
                             Vec2(L.roleSwSide, L.roleSwSide));
                    L.roleSwatchItem[L.roleSwatchCount] = idx;
                    L.roleSwatchCount++;
                }
            }
            y += rowH + cardGap;
        }
        L.roleContentH = std::max(0.0f, y - cardGap);
    }
    return L;
}

// 色块矩形：screen 坐标，随 scrollY 平移（roleSwatch 里存的是未滚动的屏幕基准）
static Rect roleSwatchRect(const Layout& L, int i, float scrollY) {
    if (i < 0 || i >= L.roleSwatchCount) return Rect();
    const Rect r = L.roleSwatch[i];
    return Rect(Vec2(r.pos.x, r.pos.y - scrollY), r.size);
}

// ====== 预设色表（48 色：彩虹六排 + 中性灰白黑；8×6 排布） ======
static const uint32_t kPresets[] = {
    // 红 / 粉
    0xFF0000, 0xE53935, 0xD81B60, 0xFF1493, 0xFF69B4, 0xFF8A80, 0xF4511E, 0xFF5722,
    // 橙 / 黄
    0xFF9800, 0xFFA000, 0xFFD700, 0xFFEB3B, 0xFFFF00, 0xFFFF99, 0xF9A825, 0xFFCC80,
    // 绿
    0x00FF00, 0x4CAF50, 0x2E7D32, 0x9ACD32, 0x00FA9A, 0x00CED1, 0x69F0AE, 0xB2FF59,
    // 青 / 蓝
    0x00BCD4, 0x1E90FF, 0x2196F3, 0x3D84CC, 0x2979FF, 0x0000FF, 0x0D47A1, 0x64B5F6,
    // 紫 / 品红
    0x4B0082, 0x8A2BE2, 0x9C27B0, 0xBA68C8, 0x673AB7, 0x3F51B5, 0xE040FB, 0xD500F9,
    // 中性（黑→白 + 米/棕）
    0x000000, 0x212121, 0x404040, 0x616161, 0x808080, 0xC0C0C0, 0xF5F5DC, 0xFFFFFF,
};

// ====== 通用：HSV 状态 → RGB int ======
static void currentRGB(const State& st, int& r, int& g, int& b) {
    HSVtoRGB(st.h, st.s, st.v, r, g, b);
}

// ====== RGB → HSV 写入状态（不写回；预设/输入/令牌共用） ======
static void rgbToHSV(float rf, float gf, float bf, float& h, float& s, float& v) {
    rf = clampf(rf, 0.0f, 1.0f); gf = clampf(gf, 0.0f, 1.0f); bf = clampf(bf, 0.0f, 1.0f);
    float mx = rf > gf ? rf : gf; if (bf > mx) mx = bf;
    float mn = rf < gf ? rf : gf; if (bf < mn) mn = bf;
    const float d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 0)          h = 0;
    else if (mx == rf)   h = 60.0f * (gf - bf) / d + (gf < bf ? 360.0f : 0);
    else if (mx == gf)   h = 60.0f * (bf - rf) / d + 120.0f;
    else                 h = 60.0f * (rf - gf) / d + 240.0f;
}

// ====== 选主题色令牌：只写 int（另附一份解析色快照给只认 Color 的消费方） ======
// 颜色本身不落在这里 —— 消费方拿令牌到系统现查（ColorItemValue），
// 所以主题一换，它的颜色跟着变；这里的色块只是「令牌现在的颜色」预览。
static void pickRole(State& st, int idx) {
    if (idx < 0 || idx >= ColorItemCount()) return;
    st.roleSel = idx;
    if (st.targetRole) *st.targetRole = idx + 1;
    const Color rc = ColorItemValue(idx);
    rgbToHSV(rc.r, rc.g, rc.b, st.h, st.s, st.v);
    st.alpha = (int)(clampf(rc.a, 0.0f, 1.0f) * 255.0f + 0.5f);
    if (st.targetCustom) *st.targetCustom = rc;      // 快照（bindMode=3 的消费方兜底）
}

// ====== 取值写回目标（按绑定模式分发；独立模式直接返回） ======
static void writeBack(State& st) {
    if (st.roleSel >= 0) {                  // 改成了裸色 → 主题色令牌作废
        st.roleSel = -1;
        if (st.targetRole) *st.targetRole = 0;
    }
    int r, g, b;
    currentRGB(st, r, g, b);
    if (st.bindMode == 1) {                 // 主题色项
        if (st.targetTheme < 0 || st.targetTheme >= THEME_COUNT || !st.targetField) return;
        Color& dst = g_themes[st.targetTheme].colors.*st.targetField;
        dst.r = r / 255.0f;
        dst.g = g / 255.0f;
        dst.b = b / 255.0f;
        dst.a = st.alpha / 255.0f;          // 透明度一并写回
    } else if (st.bindMode == 2) {          // 自定义背景槽位
        Color* dst = BgSlotColor(st.targetBgSlot);
        if (!dst) return;
        dst->r = r / 255.0f;
        dst->g = g / 255.0f;
        dst->b = b / 255.0f;
        dst->a = st.alpha / 255.0f;         // 透明度一并写回
    } else if (st.bindMode == 3 && st.targetCustom) {  // 自定义Color*
        st.targetCustom->r = r / 255.0f;
        st.targetCustom->g = g / 255.0f;
        st.targetCustom->b = b / 255.0f;
        st.targetCustom->a = st.alpha / 255.0f;
    }
}

// ====== 从目标色同步到 HSV（绑定时一次性；按模式取源色） ======
static void syncFromTarget(State& st) {
    // 绑了令牌目标且已有令牌：先按令牌解析（这是「显示颜色」的来源，不是拷贝色值）
    if (st.targetRole && *st.targetRole > 0) {
        st.roleSel = *st.targetRole - 1;
        const Color rc = ColorItemValue(st.roleSel);
        rgbToHSV(rc.r, rc.g, rc.b, st.h, st.s, st.v);
        st.alpha = (int)(clampf(rc.a, 0.0f, 1.0f) * 255.0f + 0.5f);
        return;
    }
    st.roleSel = -1;
    const Color* src = nullptr;
    if (st.bindMode == 1) {
        if (st.targetTheme < 0 || st.targetTheme >= THEME_COUNT || !st.targetField) return;
        src = &(g_themes[st.targetTheme].colors.*st.targetField);
    } else if (st.bindMode == 2) {
        src = BgSlotColor(st.targetBgSlot);
    } else if (st.bindMode == 3) {
        src = st.targetCustom;
    }
    if (!src) return;
    // 透明度一并同步（此前只同步 RGB，打开绑定色时 alpha 未带进来）
    st.alpha = (int)(clampf(src->a * 255.0f + 0.5f, 0.0f, 255.0f));
    float r = src->r, g = src->g, b = src->b;
    float mx = r > g ? r : g; if (b > mx) mx = b;
    float mn = r < g ? r : g; if (b < mn) mn = b;
    float d = mx - mn;
    st.v = mx;
    st.s = mx > 0 ? d / mx : 0;
    if (d <= 0) { st.h = 0; return; }
    if (mx == r)      st.h = 60.0f * (g - b) / d + (g < b ? 360.0f : 0);
    else if (mx == g) st.h = 60.0f * (b - r) / d + 120.0f;
    else              st.h = 60.0f * (r - g) / d + 240.0f;
}

// ====== RGB → HSV 写入状态（预设色点击/输入框提交共用唯一实现） ======
static void setRGB(State& st, int r, int g, int b) {
    float rf = clampf(r / 255.0f, 0.0f, 1.0f);
    float gf = clampf(g / 255.0f, 0.0f, 1.0f);
    float bf = clampf(b / 255.0f, 0.0f, 1.0f);
    float mx = rf > gf ? rf : gf; if (bf > mx) mx = bf;
    float mn = rf < gf ? rf : gf; if (bf < mn) mn = bf;
    float d = mx - mn;
    st.v = mx;
    st.s = mx > 0 ? d / mx : 0;
    if (d <= 0) st.h = 0;
    else if (mx == rf) st.h = 60.0f * (gf - bf) / d + (gf < bf ? 360.0f : 0);
    else if (mx == gf) st.h = 60.0f * (bf - rf) / d + 120.0f;
    else st.h = 60.0f * (rf - gf) / d + 240.0f;
    writeBack(st);
}

// ====== Hex 解析：#RGB / #RRGGBB / #AARRGGBB（# 可省略） ======
static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
// 成功返回 true 并写 rgb；a=-1 表示串中无 alpha（8 位时为前两位）
static bool parseHex(const char* s, int& r, int& g, int& b, int& a) {
    r = g = b = 0; a = -1;
    if (!s) return false;
    if (s[0] == '#') s++;
    int n = (int)strlen(s);
    if (n != 3 && n != 6 && n != 8) return false;
    for (int i = 0; i < n; i++)
        if (hexVal(s[i]) < 0) return false;
    if (n == 3) {
        r = hexVal(s[0]) * 17; g = hexVal(s[1]) * 17; b = hexVal(s[2]) * 17;
    } else if (n == 6) {
        r = hexVal(s[0]) * 16 + hexVal(s[1]);
        g = hexVal(s[2]) * 16 + hexVal(s[3]);
        b = hexVal(s[4]) * 16 + hexVal(s[5]);
    } else {
        a = hexVal(s[0]) * 16 + hexVal(s[1]);
        r = hexVal(s[2]) * 16 + hexVal(s[3]);
        g = hexVal(s[4]) * 16 + hexVal(s[5]);
        b = hexVal(s[6]) * 16 + hexVal(s[7]);
    }
    return true;
}

// ====== 精确输入：提交解析（EditText::onCommit 目标，field 0-4） ======
static void applyInput(State& st, int field, const std::string& v) {
    if (field <= 2) {                                   // R/G/B
        int n = (int)clampf((float)atoi(v.c_str()), 0.0f, 255.0f);
        int r, g, b; currentRGB(st, r, g, b);
        if (field == 0) r = n; else if (field == 1) g = n; else b = n;
        setRGB(st, r, g, b);
    } else if (field == 3) {                            // Alpha
        st.alpha = (int)clampf((float)atoi(v.c_str()), 0.0f, 255.0f);
    } else {                                            // Hex（非法串静默放弃）
        int r, g, b, a;
        if (parseHex(v.c_str(), r, g, b, a)) {
            setRGB(st, r, g, b);
            if (a >= 0) st.alpha = a;
        }
    }
}

// ====== 精确输入：进入编辑（配置 EditText + 申请焦点；预填当前值） ======
// State 经 getState 堆分配稳定（铁律 1.6），onCommit 捕其指针在窗口
// 存活期内有效；窗口销毁时系统 validateOwners 先静默清焦点，不触发回调。
// box = 该输入框屏幕矩形（鼠标点击定位光标用；nullptr = 不定位，光标落行尾）
static void beginEdit(WindowInstance& win, State& st, int field,
                      const Rect* box = nullptr, float mouseX = 0.0f) {
    EditText& e = st.edits[field];
    char buf[10];
    if (field <= 2) {
        int r, g, b; currentRGB(st, r, g, b);
        snprintf(buf, sizeof(buf), "%d", field == 0 ? r : field == 1 ? g : b);
    } else if (field == 3) {
        snprintf(buf, sizeof(buf), "%d", st.alpha);
    } else {
        int r, g, b; currentRGB(st, r, g, b);
        snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
    }
    e.filter = (field == 4) ? TEXT_HEX : TEXT_INT;
    e.maxBytes = (field == 4) ? 9 : 3;
    e.buf = buf;
    e.onCommit = [&st, field](const std::string& v) { applyInput(st, field, v); };
    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, e);
    if (box) g_winMgr.textInput().placeCaret(e, *box, mouseX);   // 鼠标点击定位
}

// ====== SV 区绘制（纯色底 + 白→黑渐变覆盖） ======
inline void drawColorSVArea(RenderDevice* dev, const Rect& r, float hue, float a) {
    int pr, pg, pb;
    HSVtoRGB(hue, 1.0f, 1.0f, pr, pg, pb);
    drawRect(dev, r, Color(pr / 255.f, pg / 255.f, pb / 255.f, a));
    int w = (int)r.size.x, h = (int)r.size.y;
    for (int col = 0; col < w; col++) {
        float sRatio = 1.0f - (float)col / w;   // 左满饱和 → 右白
        int alpha = (int)(255 * sRatio * a);
        drawRect(dev, Rect(r.pos.x + col, r.pos.y, 1, h), Color(1, 1, 1, alpha / 255.f));
    }
    for (int row = 0; row < h; row++) {
        float vRatio = (float)row / h;           // 上亮 → 下黑
        int alpha = (int)(255 * vRatio * a);
        drawRect(dev, Rect(r.pos.x, r.pos.y + row, w, 1), Color(0, 0, 0, alpha / 255.f));
    }
}

// ====== Hue 竖条绘制（彩虹渐变） ======
inline void drawColorHueBar(RenderDevice* dev, const Rect& r, float a) {
    int h = (int)r.size.y;
    for (int row = 0; row < h; row++) {
        float hueRatio = 1.0f - (float)row / h;  // 顶红 → 底紫
        int hr, hg, hb;
        HSVtoRGB(hueRatio * 360.0f, 1.0f, 1.0f, hr, hg, hb);
        drawRect(dev, Rect(r.pos.x, r.pos.y + row, r.size.x, 1),
                 Color(hr / 255.f, hg / 255.f, hb / 255.f, a));
    }
}

// ====== 透明棋盘格（预览透明度背景） ======
static void drawCheckerboard(RenderDevice* dev, const Rect& r, float a, float radius) {
    // 对齐网格 + 整格内缩：格子边长固定、网格锚在 r.pos；圆角处按「整格」收缩，
    // 不再逐像素行扫描 → 左右格宽不再逐行变化，观感规整。
    float cs = 6.0f * g_uiCtx.scale;
    if (cs < 3.0f) cs = 3.0f;
    float R = radius;
    if (R > r.size.y * 0.5f) R = r.size.y * 0.5f;
    if (R > r.size.x * 0.5f) R = r.size.x * 0.5f;
    float top = r.pos.y, bot = r.pos.y + r.size.y;
    int rows = (int)std::ceil(r.size.y / cs);
    int cols = (int)std::ceil(r.size.x / cs);
    for (int j = 0; j < rows; ++j) {
        float y0 = top + j * cs;
        float y1 = y0 + cs; if (y1 > bot) y1 = bot;
        if (y1 - y0 <= 0.5f) continue;
        float inset = 0.0f;
        if (R > 0.0f) {                     // 取本行带内缩最大（最靠近边缘）的值，保证不越界
            float dy = -1.0f;
            if (y0 < top + R) dy = (top + R) - y0;
            else if (y1 > bot - R) dy = y1 - (bot - R);
            if (dy > R) dy = R;
            if (dy > 0.0f) inset = R - std::sqrt(R * R - dy * dy);
        }
        float xl = r.pos.x + inset;
        float xr = r.pos.x + r.size.x - inset;
        if (xr - xl <= 0.5f) continue;
        for (int i = 0; i < cols; ++i) {
            float x0 = r.pos.x + i * cs;
            float x1 = x0 + cs; if (x1 > r.pos.x + r.size.x) x1 = r.pos.x + r.size.x;
            float cx0 = x0 < xl ? xl : x0;
            float cx1 = x1 > xr ? xr : x1;
            if (cx1 - cx0 <= 0.5f) continue;
            bool light = ((i + j) & 1) == 0;
            Color cb = light ? Color(1.0f, 1.0f, 1.0f, a)
                             : Color(226.0f / 255.0f, 226.0f / 255.0f,
                                     226.0f / 255.0f, a);
            drawRect(dev, Rect(cx0, y0, cx1 - cx0, y1 - y0), cb);
        }
    }
}

} // namespace picker
} // namespace ui
