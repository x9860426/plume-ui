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

#include "ColorPicker_Internal.h"

namespace ui {


// ============================================================
// 渲染
// ============================================================
// ============================================================
// 调色板一帧的绘制上下文：L / 字号 / 主题色 / 当前 RGB 只在这里算一次，
// 三页与底部常驻都从成员读（同一套几何与色值只有一处来源）。
// ============================================================
struct CP {
    RenderDevice* dev;
    WindowInstance& win;
    picker::State& st;
    ThemeColors& c;
    const picker::Layout& L;
    const float a;
    const float s;
    TextInputSystem& tis;
    float rad3 = 3.0f;
    Color cBorder, cText;
    int r = 0, g = 0, b = 0;
    CP(RenderDevice* d, WindowInstance& w, picker::State& s_, ThemeColors& c_,
       const picker::Layout& lay, float al, float sc, TextInputSystem& t)
        : dev(d), win(w), st(s_), c(c_), L(lay), a(al), s(sc), tis(t) {}
    void prepare();
    void bakeGlyphs();
    void paintTabs();
    void computeCommon();
    void paintTabAdjust();
    void paintTabPresets();
    void paintTabRoles();
    void paintFooter();
};

void CP::prepare() {
    // 只许裸色的一次打开：绝不停在「系统配色」页（那是令牌页）
    if (st.bareOnly && st.tab == 2) st.tab = 0;

    // 令牌态：每帧按当前主题重解析（主题切换/工作室改色后，HSV 与预览立刻跟上）
    if (st.roleSel >= 0) {
        const Color rc = ColorItemValue(st.roleSel);
        picker::rgbToHSV(rc.r, rc.g, rc.b, st.h, st.s, st.v);
        st.alpha = (int)(clampf(rc.a, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
}

void CP::bakeGlyphs() {
    // 字形预热：页签名 + 55 个色项名 + 提示句（悬停才出现，事前不烘会缺字）
    if (!st.baked) {
        for (int i = 0; i < 3; i++)
            if (!g_uiCtx.font->hasAllGlyphs(picker::kTabNames[i]))
                g_uiCtx.font->ensureGlyphs(dev, picker::kTabNames[i]);
        for (int i = 0; i < ColorItemCount(); i++) {
            const char* nm = ColorItemName(i);
            if (nm && nm[0] && !g_uiCtx.font->hasAllGlyphs(nm)) g_uiCtx.font->ensureGlyphs(dev, nm);
        }
        const char* tip = u8"点选 = 存令牌（跟随主题）";
        if (!g_uiCtx.font->hasAllGlyphs(tip)) g_uiCtx.font->ensureGlyphs(dev, tip);
        // 底部令牌/裸色标记句：不预热会缺字（「跟随」字样现在画在色块中间）
        for (const char* mk : { u8"跟随", u8"自由颜色" }) {
            for (Font* f : { g_uiCtx.smallFont, g_uiCtx.font })
                if (f && !f->hasAllGlyphs(mk)) f->ensureGlyphs(dev, mk);
        }
        st.baked = true;
    }
}

void CP::paintTabs() {
    // ---- 页签（系统控件：选中 accent 底 / 悬停 tabBg 底）----
    // 先铺一条页签槽底：窗口是半透明的，不铺的话未选页签的字会直接浮在背后页面上
    drawRoundedRect(dev, L.tabRow, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 150.0f / 255.0f * a),
                    4.0f * s * g_uiCtx.radiusScale());
    for (int i = 0; i < 3; i++) {
        if (st.bareOnly && i == 2) continue;   // 只许裸色：不画「系统配色」页签
        wctl::drawWindowTabItem(dev, L.tabs[i], picker::kTabNames[i],
                                (i == st.tab) ? 2 : (i == st.hoverTab ? 1 : 0), a);
    }
}

void CP::computeCommon() {
    const float rad3 = 3.0f * s * g_uiCtx.radiusScale();
    const Color cBorder(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 180.0f / 255.0f * a);
    const Color cText(c.text.r, c.text.g, c.text.b, 200.0f / 255.0f * a);
    int r = 0, g = 0, b = 0;
    picker::currentRGB(st, r, g, b);
}

void CP::paintTabAdjust() {
    // ================= 页 0：自己调色 =================
    picker::drawColorSVArea(dev, L.sv, st.h, a);
    drawRoundedBorder(dev, L.sv, cBorder, 1.2f * s, 2.0f * s);
    {
        const float selR = 7.0f * s;
        const float selX = L.sv.pos.x + st.s * L.sv.size.x;
        const float selY = L.sv.pos.y + (1.0f - st.v) * L.sv.size.y;
        drawCircle(dev, selX, selY, selR, 2.0f * s, Color(1, 1, 1, a));
        drawCircle(dev, selX, selY, selR, 1.0f * s, Color(0, 0, 0, 180.0f / 255.0f * a));
    }
    picker::drawColorHueBar(dev, L.hue, a);
    drawRoundedBorder(dev, L.hue, cBorder, 1.2f * s, 2.0f * s);
    {
        const float hueY = L.hue.pos.y + (1.0f - st.h / 360.0f) * L.hue.size.y;
        Vec2 tl[] = { Vec2(L.hue.pos.x - 5.0f * s, hueY - 4.0f * s),
                      Vec2(L.hue.pos.x - 5.0f * s, hueY + 4.0f * s),
                      Vec2(L.hue.pos.x, hueY) };
        fillPolygon(dev, tl, 3, Color(1, 1, 1, a));
        Vec2 tr[] = { Vec2(L.hue.pos.x + L.hue.size.x + 5.0f * s, hueY - 4.0f * s),
                      Vec2(L.hue.pos.x + L.hue.size.x + 5.0f * s, hueY + 4.0f * s),
                      Vec2(L.hue.pos.x + L.hue.size.x, hueY) };
        fillPolygon(dev, tr, 3, Color(1, 1, 1, a));
    }

    // R/G/B（标签 + 可编辑值框，全部走 TextInputSystem）
    const char* rgbNames[] = { "R", "G", "B" };
    const int rgbVals[] = { r, g, b };
    for (int i = 0; i < 3; i++) {
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, rgbNames[i], L.rgbLbl[i].pos,
                             L.rgbLbl[i].size.y, cText);
        const bool focused = tis.focused(st.edits[i]);
        char buf[8];
        const char* shown = st.edits[i].buf.c_str();
        if (!focused) { snprintf(buf, sizeof(buf), "%d", rgbVals[i]); shown = buf; }
        wctl::drawInput(dev, L.rgbVal[i], shown, nullptr, focused, focused && tis.caretOn(),
                        a, 12.0f, focused ? st.edits[i].caret : -1);
    }

    // 透明度（滑条 + 值框）
    wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, u8"透明度", L.alphaLbl.pos,
                         L.alphaLbl.size.y, cText);
    wctl::drawSlider(dev, L.alphaSlider, st.alpha / 255.0f, st.hoverAlpha || st.drag == 3, a);
    {
        const bool focused = tis.focused(st.edits[3]);
        char aBuf[8];
        const char* shown = st.edits[3].buf.c_str();
        if (!focused) { snprintf(aBuf, sizeof(aBuf), "%d", st.alpha); shown = aBuf; }
        wctl::drawInput(dev, L.alphaVal, shown, nullptr, focused, focused && tis.caretOn(),
                        a, 12.0f, focused ? st.edits[3].caret : -1);
    }

    // Hex
    wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, "Hex", L.hexLbl.pos,
                         L.hexLbl.size.y, cText);
    {
        const bool focused = tis.focused(st.edits[4]);
        char hexBuf[10];
        const char* shown = st.edits[4].buf.c_str();
        if (!focused) { snprintf(hexBuf, sizeof(hexBuf), "#%02X%02X%02X", r, g, b); shown = hexBuf; }
        wctl::drawInput(dev, L.hexVal, shown, nullptr, focused, focused && tis.caretOn(),
                        a, 12.0f, focused ? st.edits[4].caret : -1);
    }

    // 明暗 / 饱和 步进
    {
        auto stepBtn = [&](const Rect& bx, const char* txt, bool hov) {
            const float br = 4.0f * s * g_uiCtx.radiusScale();
            drawRoundedRect(dev, bx, Color(c.btnBg2.r, c.btnBg2.g, c.btnBg2.b,
                                           220.0f / 255.0f * a), br);
            drawRoundedBorder(dev, bx,
                              hov ? Color(c.accent.r, c.accent.g, c.accent.b, a) : cBorder,
                              1.0f * s, br);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, txt, bx,
                                   hov ? Color(c.accent.r, c.accent.g, c.accent.b, a)
                                       : Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
        };
        auto stepLbl = [&](const Rect& lb, const char* name) {
            wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, name, lb.pos, lb.size.y, cText);
        };
        stepLbl(L.brightLbl, u8"明亮");
        stepBtn(L.brightMinus, "-", st.hoverStep[0]);
        stepBtn(L.brightPlus, "+", st.hoverStep[1]);
        stepLbl(L.satLbl, u8"饱和度");
        stepBtn(L.satMinus, "-", st.hoverStep[2]);
        stepBtn(L.satPlus, "+", st.hoverStep[3]);
    }
}

void CP::paintTabPresets() {
    // ================= 页 1：快捷颜色 =================
    for (int i = 0; i < L.presetCount; i++) {
        Color pc = Color::rgb((picker::kPresets[i] >> 16) & 0xFF,
                              (picker::kPresets[i] >> 8) & 0xFF,
                              picker::kPresets[i] & 0xFF);
        pc.a = a;
        drawRoundedRect(dev, L.presets[i], pc, rad3);
        if (st.hoverPreset == i)
            drawRoundedBorder(dev, L.presets[i],
                              Color(c.accent.r, c.accent.g, c.accent.b, a),
                              1.5f * s, rad3);
    }
}

void CP::paintTabRoles() {
    // ================= 页 2：系统配色（3 列卡片网格） =================
    // 顶部只留一行：悬停/选中项的「名称 + 精确色值」，卡里不再码字符
    const int showIdx = (st.hoverRole >= 0) ? st.hoverRole : st.roleSel;
    std::string tip = picker::kRoleHint;
    if (showIdx >= 0) {
        const Color cur = ColorItemValueAt(c, showIdx);
        tip = ui::fmt("%s  #%02X%02X%02X", ColorItemName(showIdx),
                      (int)(clampf(cur.r, 0.0f, 1.0f) * 255.0f + 0.5f),
                      (int)(clampf(cur.g, 0.0f, 1.0f) * 255.0f + 0.5f),
                      (int)(clampf(cur.b, 0.0f, 1.0f) * 255.0f + 0.5f));
    }
    wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, tip.c_str(), L.roleName.pos,
                         L.roleName.size.y,
                         (showIdx >= 0) ? Color(c.accent.r, c.accent.g, c.accent.b, a) : cText);

    // 卡片区走系统滚动容器（滚轮 / 拖动 / 自动轨道都是系统的）
    RegionHandle rh = g_regions.begin(dev, win, {
        L.roleArea.pos.x - win.x, L.roleArea.pos.y - win.y,
        L.roleArea.size.x, L.roleArea.size.y,
        0, "picker_roles" });
    const Color cardBg = surfaceCard(c);
    for (int ci = 0; ci < L.roleCardCount; ci++) {
        const Rect card = Rect(Vec2(L.roleCards[ci].pos.x,
                                    L.roleCards[ci].pos.y - rh.scrollY),
                               L.roleCards[ci].size);
        if (card.pos.y + card.size.y < rh.clipY - 1.0f || card.pos.y > rh.clipY + rh.clipH + 1.0f)
            continue;
        // 卡底 + 淡边（同主题工作室的卡片语义，底色走 surfaceCard 单一来源）
        drawRoundedRect(dev, card, Color(cardBg.r, cardBg.g, cardBg.b, 210.0f / 255.0f * a),
                        6.0f * s * g_uiCtx.radiusScale());
        drawRoundedBorder(dev, card,
                          Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b,
                                90.0f / 255.0f * a), 1.0f * s,
                          6.0f * s * g_uiCtx.radiusScale());
        // 组名（卡内左上）
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont,
                             ColorItemGroupName(L.roleCardGroup[ci]),
                             Vec2(card.pos.x + 6.0f * s, card.pos.y + 4.0f * s),
                             L.roleHeadH,
                             Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
    }
    // 卡内色块（每块就是一个令牌当前值；选中加 accent 环，悬停加淡环）
    for (int i = 0; i < L.roleSwatchCount; i++) {
        const Rect sw = picker::roleSwatchRect(L, i, rh.scrollY);
        if (sw.size.x <= 0.0f) continue;
        if (sw.pos.y + sw.size.y < rh.clipY || sw.pos.y > rh.clipY + rh.clipH) continue;
        const int item = L.roleSwatchItem[i];
        const Color raw = ColorItemValueAt(c, item);
        const Color rc(raw.r, raw.g, raw.b, a);
        const float rad = 4.0f * s * g_uiCtx.radiusScale();
        // 统一色块画法：普通项 = 整块铺满该令牌现在的颜色；
        // 当前生效的那一项 = 外圈跟随色 + 中间「跟随」（和底部当前色块同一套语义）
        wctl::drawColorSwatch(dev, sw, rc, a, item == st.roleSel, rad);
        if (item == st.roleSel)
            drawRoundedBorder(dev, sw, Color(c.accent.r, c.accent.g, c.accent.b, a),
                              1.2f * s, rad);
        else if (item == st.hoverRole)
            drawRoundedBorder(dev, sw,
                              Color(c.accent.r, c.accent.g, c.accent.b, 200.0f / 255.0f * a),
                              1.5f * s, rad);
    }
    g_regions.end(dev, rh, L.roleContentH);
    // 卡片区下边界：滚出去的内容截在线上，不留“字被切一半”的错觉
    drawRect(dev, Rect(Vec2(L.roleArea.pos.x, L.roleArea.pos.y + L.roleArea.size.y - 1.5f * s),
                       Vec2(L.roleArea.size.x - 18.0f * s, 1.5f * s)),
             Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b,
                   140.0f / 255.0f * a));
}

void CP::paintFooter() {
    // ---- 底部常驻：当前色 / 之前色（三页共用；之前色按下还原）----
    // 当前色走系统统一色块画法：自由色 = 整块铺满（含棋盘格看透明）；绑定系统配色 = 外圈跟随色 + 中间「跟随」
    wctl::drawColorSwatch(dev, L.preview, Color(r / 255.f, g / 255.f, b / 255.f,
                                                st.alpha / 255.0f),
                          a, st.roleSel >= 0, rad3);
    {
        int pr = r, pg = g, pb = b, pa = st.alpha;
        if (st.bindMode != 0 && st.hasPrev) { pr = st.prevR; pg = st.prevG; pb = st.prevB; pa = st.prevA; }
        picker::drawCheckerboard(dev, L.prevSwatch, a, rad3);
        drawRoundedRect(dev, L.prevSwatch, Color(pr / 255.f, pg / 255.f, pb / 255.f,
                                                 pa / 255.0f * a), rad3);
        drawRoundedBorder(dev, L.prevSwatch,
                          st.hoverPrev ? Color(c.accent.r, c.accent.g, c.accent.b, a) : cBorder,
                          (st.hoverPrev ? 1.5f : 1.0f) * s, rad3);
    }
    wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, u8"当前色", L.curLbl,
                           Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * a));
    wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, u8"之前色", L.prevLbl,
                           st.hoverPrev ? Color(c.accent.r, c.accent.g, c.accent.b, a)
                                        : Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * a));
    // 令牌态：底部右侧写「跟随 · 色项名」（块里已经有「跟随」字样，这里补上跟随的是哪一项）
    {
        const Vec2 tp(L.prevLbl.pos.x + L.prevLbl.size.x + 12.0f * s, L.prevSwatch.pos.y);
        if (st.roleSel >= 0) {
            const std::string nb = ui::fmt(u8"跟随 · %s", ColorItemName(st.roleSel));
            wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, nb.c_str(), tp, L.prevSwatch.size.y,
                                 Color(c.accent.r, c.accent.g, c.accent.b, a));
        } else {
            wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, u8"自由颜色", tp, L.prevSwatch.size.y,
                                 Color(c.text.r, c.text.g, c.text.b, 150.0f / 255.0f * a));
        }
    }
}

void renderColorPicker(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    picker::State& st = win.getState<picker::State>();
    picker::Layout L = picker::layout(win);
    const float a = alpha;
    const float s = g_uiCtx.scale;
    TextInputSystem& tis = g_winMgr.textInput();   // 焦点态/光标相位系统单源

    CP p(dev, win, st, c, L, a, s, tis);
    p.prepare();          // 只许裸色时强制回到页 0；令牌态每帧按主题重解析 HSV
    p.bakeGlyphs();       // 字集必须画之前补齐（画到一半换图集 = 访问违例）
    p.paintTabs();        // 三页签共用
    p.computeCommon();    // 圆角 / 边框色 / 文字色 / 当前 RGB：三页与底部共用

    if (st.tab == 0) p.paintTabAdjust();
    else if (st.tab == 1) p.paintTabPresets();
    else p.paintTabRoles();

    p.paintFooter();      // 当前色 / 之前色常驻
}

// ============================================================
// 点击：页签切换 / 各页内容 / 底部之前色还原
// ============================================================
bool clickColorPicker(WindowInstance& win, const Vec2& m) {
    picker::State& st = win.getState<picker::State>();
    picker::Layout L = picker::layout(win);

    // 页签（bareOnly 时第三页「系统配色」不响应，令牌不允许用在落盘颜色上）
    for (int i = 0; i < 3; i++) {
        if (st.bareOnly && i == 2) continue;
        if (L.tabs[i].contains(m)) {
            st.tab = i;
            st.hoverPreset = -1;
            st.hoverRole = -1;
            return true;
        }
    }
    // 之前色：按下还原（绑定模式 → 还原到绑定那刻的原色；独立模式 hasPrev 不参与 → 无还原）
    if (L.prevSwatch.contains(m)) {
        if (st.bindMode != 0 && st.hasPrev) {
            picker::setRGB(st, st.prevR, st.prevG, st.prevB);
            st.alpha = st.prevA;
        }
        return true;
    }

    if (st.tab == 0) {
        // 精确输入框：点击进入编辑（系统路由前已统一提交旧焦点；点击 x 定位光标）
        for (int i = 0; i < 3; i++) {
            if (L.rgbVal[i].contains(m)) {
                picker::beginEdit(win, st, i, &L.rgbVal[i], m.x);
                return true;
            }
        }
        if (L.alphaVal.contains(m)) {
            picker::beginEdit(win, st, 3, &L.alphaVal, m.x);
            return true;
        }
        if (L.hexVal.contains(m)) {
            picker::beginEdit(win, st, 4, &L.hexVal, m.x);
            return true;
        }
        // 明亮 / 饱和度 步进（每步 5%）
        {
            const float kStep = 0.05f;
            if (L.brightMinus.contains(m)) { st.v = clampf(st.v - kStep, 0.0f, 1.0f); picker::writeBack(st); return true; }
            if (L.brightPlus.contains(m))  { st.v = clampf(st.v + kStep, 0.0f, 1.0f); picker::writeBack(st); return true; }
            if (L.satMinus.contains(m))    { st.s = clampf(st.s - kStep, 0.0f, 1.0f); picker::writeBack(st); return true; }
            if (L.satPlus.contains(m))     { st.s = clampf(st.s + kStep, 0.0f, 1.0f); picker::writeBack(st); return true; }
        }
        if (L.sv.contains(m)) {
            st.drag = 1;
            st.s = wctl::sliderValueAt(Rect(L.sv.pos, Vec2(L.sv.size.x, 0)), m.x);
            st.v = 1.0f - clampf((m.y - L.sv.pos.y) / L.sv.size.y, 0.0f, 1.0f);
            picker::writeBack(st);
            return true;
        }
        if (L.hue.contains(m)) {
            st.drag = 2;
            st.h = (1.0f - clampf((m.y - L.hue.pos.y) / L.hue.size.y, 0.0f, 1.0f)) * 360.0f;
            picker::writeBack(st);
            return true;
        }
        Rect aHit(L.alphaSlider.pos.x - 8.0f, L.alphaSlider.pos.y - 10.0f,
                  L.alphaSlider.size.x + 16.0f, L.alphaSlider.size.y + 20.0f);
        if (aHit.contains(m)) {
            st.drag = 3;
            st.alpha = (int)(wctl::sliderValueAt(L.alphaSlider, m.x) * 255.0f + 0.5f);
            return true;
        }
    } else if (st.tab == 1) {
        for (int i = 0; i < L.presetCount; i++) {
            if (L.presets[i].contains(m)) {
                picker::setRGB(st, (int)((picker::kPresets[i] >> 16) & 0xFF),
                                    (int)((picker::kPresets[i] >> 8) & 0xFF),
                                    (int)(picker::kPresets[i] & 0xFF));
                return true;
            }
        }
    } else {
        // 主题色：只写令牌（int），颜色由消费方到系统现查
        if (L.roleArea.contains(m)) {
            const float scrollY = g_regions.getScroll(win.id, "picker_roles");
            for (int i = 0; i < L.roleSwatchCount; i++) {
                const Rect sw = picker::roleSwatchRect(L, i, scrollY);
                if (sw.size.x <= 0.0f) continue;
                if (sw.contains(m) &&
                    m.y >= L.roleArea.pos.y && m.y <= L.roleArea.pos.y + L.roleArea.size.y) {
                    picker::pickRole(st, L.roleSwatchItem[i]);
                    st.tab = 2;
                    return true;
                }
            }
        }
    }
    return false;
}

// ============================================================
// hover 态（页签 + 当前页内容；离开时全部清空）
// ============================================================
void hoverColorPicker(WindowInstance& win, const Vec2& m) {
    picker::State& st = win.getState<picker::State>();
    picker::Layout L = picker::layout(win);

    st.hoverTab = -1;
    for (int i = 0; i < 3; i++)
        if (L.tabs[i].contains(m)) { st.hoverTab = i; break; }

    st.hoverSV = st.hoverHue = st.hoverAlpha = false;
    st.hoverPreset = -1;
    st.hoverRole = -1;
    st.hoverStep[0] = st.hoverStep[1] = st.hoverStep[2] = st.hoverStep[3] = false;
    st.hoverPrev = L.prevSwatch.contains(m);

    if (st.tab == 0) {
        st.hoverSV = L.sv.contains(m);
        st.hoverHue = L.hue.contains(m);
        Rect aHit(L.alphaSlider.pos.x - 8.0f, L.alphaSlider.pos.y - 10.0f,
                  L.alphaSlider.size.x + 16.0f, L.alphaSlider.size.y + 20.0f);
        st.hoverAlpha = aHit.contains(m);
        st.hoverStep[0] = L.brightMinus.contains(m);
        st.hoverStep[1] = L.brightPlus.contains(m);
        st.hoverStep[2] = L.satMinus.contains(m);
        st.hoverStep[3] = L.satPlus.contains(m);
    } else if (st.tab == 1) {
        for (int i = 0; i < L.presetCount; i++)
            if (L.presets[i].contains(m)) { st.hoverPreset = i; break; }
    } else if (L.roleArea.contains(m)) {
        const float scrollY = g_regions.getScroll(win.id, "picker_roles");
        for (int i = 0; i < L.roleSwatchCount; i++) {
            const Rect sw = picker::roleSwatchRect(L, i, scrollY);
            if (sw.size.x > 0.0f && sw.contains(m) && m.y >= L.roleArea.pos.y &&
                m.y <= L.roleArea.pos.y + L.roleArea.size.y) {
                st.hoverRole = L.roleSwatchItem[i];
                break;
            }
        }
    }
}

// ============================================================
// 拖拽（WindowManager 转发）与释放
// ============================================================
void dragColorPicker(WindowInstance& win, const Vec2& m) {
    picker::State& st = win.getState<picker::State>();
    picker::Layout L = picker::layout(win);
    switch (st.drag) {
    case 1:
        st.s = wctl::sliderValueAt(Rect(L.sv.pos, Vec2(L.sv.size.x, 0)), m.x);
        st.v = 1.0f - clampf((m.y - L.sv.pos.y) / L.sv.size.y, 0.0f, 1.0f);
        picker::writeBack(st);
        break;
    case 2:
        st.h = (1.0f - clampf((m.y - L.hue.pos.y) / L.hue.size.y, 0.0f, 1.0f)) * 360.0f;
        picker::writeBack(st);
        break;
    case 3:
        st.alpha = (int)(wctl::sliderValueAt(L.alphaSlider, m.x) * 255.0f + 0.5f);
        break;
    default:
        break;
    }
}

void releaseColorPicker(WindowInstance& win, const Vec2&) {
    win.findState<picker::State>()->drag = 0;
}

// ============================================================

// 主题工作室 → 颜色选择器的目标注入（模块间参数传递）
//
// 流程：Bind*（记录待绑定参数）→ pendingOpen（帧末创建窗口）→
//       PollColorPickerBinding（每帧消费：写入 State + 同步 HSV + 停靠定位）
// 窗口尚未创建时参数保留，下一帧继续尝试（天然适配异步创建）。
// ============================================================
namespace picker {
// 待绑定参数（Bind* 写入，Poll 消费后清空）
// 待绑定参数（Bind* 写入，Poll 消费后清空）：跨窗绑定上下文——窗口创建前就要写，
// 挂不到窗口 State；收编为一个显式服务对象（替代原 9 个散落 static）。
struct PendingBind {
    int   mode = 0;          // 0=无 1=主题色项 2=背景槽位
    int   theme = -1;
    int   item = -1;
    Color ThemeColors::*field = nullptr;
    int   slot = -1;
    Color* custom = nullptr; // bindMode=3：自定义颜色目标
    int*  role = nullptr;    // 主题色令牌目标（可与上面任一模式并存）
    bool  bare = false;      // true = 本次「只能选裸色」：不显示「系统配色」页，禁止存令牌
    int   spawnNear = -1;    // 停靠参考窗口 id
    void resetBind() { mode = 0; theme = -1; item = -1; field = nullptr; slot = -1; custom = nullptr; role = nullptr; bare = false; }
};
PendingBind& pendingBind() { static PendingBind s; return s; }
} // namespace picker

void BindColorPickerThemeItem(int themeIndex, int itemIndex) {
    picker::pendingBind().bare = false;
    picker::pendingBind().role = nullptr;
    picker::pendingBind().mode = 1;
    picker::pendingBind().theme = themeIndex;
    picker::pendingBind().item = itemIndex;
    picker::pendingBind().field = ColorItemMember(itemIndex);   // 55 色项表查成员指针
    picker::pendingBind().slot = -1;
    picker::pendingBind().custom = nullptr;
}

void BindColorPickerBgSlot(int slot) {
    picker::pendingBind().bare = false;
    picker::pendingBind().role = nullptr;
    picker::pendingBind().mode = 2;
    picker::pendingBind().theme = -1;
    picker::pendingBind().item = -1;
    picker::pendingBind().field = nullptr;
    picker::pendingBind().slot = slot;
    picker::pendingBind().custom = nullptr;
}

void BindColorPickerCustom(Color* target) {
    picker::pendingBind().bare = false;
    picker::pendingBind().role = nullptr;          // 要并存令牌，就在这之后调 BindColorPickerRole
    picker::pendingBind().mode = 3;
    picker::pendingBind().theme = -1;
    picker::pendingBind().item = -1;
    picker::pendingBind().field = nullptr;
    picker::pendingBind().slot = -1;
    picker::pendingBind().custom = target;
}

// 只能选裸色（强制真实颜色）：用在「基本色 / 图标色」这类要写进文件的数据上。
// 与 Custom 版同样绑一个 Color*，但本次打开不出现「系统配色」页，也不接受令牌，
// 关掉窗口后保存的就是一个具体 RGB（不会变成跟主题走的令牌）。
void BindColorPickerCustomBare(Color* target) {
    BindColorPickerCustom(target);
    picker::pendingBind().bare = true;
    picker::pendingBind().role = nullptr;          // 明确不带令牌目标
}

// 主题色令牌目标（可在 Custom/ThemeItem/BgSlot 之后追加）：选择器点主题色块时
// 往这里写 int（0=非主题色，n=色项下标+1）。颜色不写死，消费方现查。
void BindColorPickerRole(int* roleTarget) {
    picker::pendingBind().role = roleTarget;
}

// 反查：调色板此刻是不是正绑着「这个颜色 + 这个令牌目标」。消费方写回前先问一句，
// 免得窗口没开、或已经改绑别的色块时，把过期缓冲搬回去。
bool ColorPickerBoundTo(const Color* target, const int* roleTarget) {
    if (!target) return false;
    WindowInstance* cp = g_layerStack.findWindowByConfig("color_picker");
    if (!cp) return false;
    picker::State& st = cp->getState<picker::State>();
    if (st.bindMode != 3) return false;
    return st.targetCustom == target && st.targetRole == roleTarget;
}

// 只按颜色缓冲反查（不管令牌目标）：面板/色块窗口关了要顺带关掉绑在它身上的调色板
bool ColorPickerBoundToTarget(const Color* target) {
    if (!target) return false;
    WindowInstance* cp = g_layerStack.findWindowByConfig("color_picker");
    if (!cp) return false;
    picker::State& st = cp->getState<picker::State>();
    return st.bindMode == 3 && st.targetCustom == target;
}

void SetColorPickerSpawnNear(int refWinId) {
    picker::pendingBind().spawnNear = refWinId;
}

void PollColorPickerBinding() {
    bool hasBind = picker::pendingBind().mode != 0 || picker::pendingBind().role != nullptr;
    bool hasSpawn = picker::pendingBind().spawnNear >= 0;
    if (!hasBind && !hasSpawn) return;
    WindowInstance* cp = g_layerStack.findWindowByConfig("color_picker");
    if (!cp) return;  // 窗口还没创建：参数保留，下帧再试

    // 1. 绑定参数 → State（每次绑定都重新同步一次 HSV，与参考一致）
    if (hasBind) {
        picker::State& st = cp->getState<picker::State>();
        st.bindMode = picker::pendingBind().mode;
        st.targetTheme = picker::pendingBind().theme;
        st.targetItemIndex = picker::pendingBind().item;
        st.targetField = picker::pendingBind().field;
        st.targetBgSlot = picker::pendingBind().slot;
        st.targetCustom = picker::pendingBind().custom;
        st.targetRole = picker::pendingBind().role;
        st.bareOnly = picker::pendingBind().bare;
        if (st.bareOnly) { st.targetRole = nullptr; st.roleSel = -1; st.tab = (st.tab == 2) ? 0 : st.tab; }
        picker::syncFromTarget(st);
        // 快照绑定那刻的目标原色 → 「之前色」色块（绑定模式）；按下可还原
        {
            int pr, pg, pb;
            picker::currentRGB(st, pr, pg, pb);
            st.prevR = pr; st.prevG = pg; st.prevB = pb; st.prevA = st.alpha;
            st.hasPrev = true;
        }
        picker::pendingBind().mode = 0;
        picker::pendingBind().theme = -1;
        picker::pendingBind().item = -1;
        picker::pendingBind().field = nullptr;
        picker::pendingBind().slot = -1;
        picker::pendingBind().custom = nullptr;
        picker::pendingBind().role = nullptr;
        picker::pendingBind().bare = false;
    }

    // 2. 停靠定位：参考窗口右侧（越屏翻左、再越屏水平居中；y 顶部对齐 + 底部 clamp）
    //    仅新建/淡入期生效——窗口已打开时用户点击其他色块不移动窗口（与参考一致）
    if (hasSpawn && cp->alpha < 0.5f) {
        WindowInstance* ref = g_layerStack.findWindow(picker::pendingBind().spawnNear);
        if (ref) {
            float gap = 8.0f * g_uiCtx.scale;
            cp->x = ref->x + ref->w + gap;
            if (cp->x + cp->w > (float)g_uiCtx.winW) {
                cp->x = ref->x - cp->w - gap;
                if (cp->x < 0) cp->x = ((float)g_uiCtx.winW - cp->w) * 0.5f;
            }
            cp->y = ref->y;
            if (cp->y + cp->h > (float)g_uiCtx.winH)
                cp->y = (float)g_uiCtx.winH - cp->h;
            if (cp->y < 0) cp->y = 0;
        }
        picker::pendingBind().spawnNear = -1;
    } else if (hasSpawn) {
        picker::pendingBind().spawnNear = -1;  // 窗口已打开：只消费停靠请求，不移动
    }
}

} // namespace ui