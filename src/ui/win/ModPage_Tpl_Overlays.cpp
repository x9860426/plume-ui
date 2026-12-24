// ModPage_Tpl_Overlays.cpp：ModPage_Tpl.cpp 按功能区拆分（2026-12-03）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Diag.h"
#include "core/Num.h"
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）

namespace ui {
namespace modpage {

// 布局页浮层：层级/素材下拉、交互/模板面板、模板预览、属性面板、提示胶囊
//（从 renderWIEditPage 尾部整段搬出，行为零变化；仍按原顺序最后画，盖在沙盘与工具栏之上）
void wiEditOverlays(RenderDevice* dev, WindowInstance& win, const Rect& page, State& st, float alpha) {
// 层级设置下拉：**不是窗**，就贴着右上【层级】钮往右下拉出来（用户口径）
if (st.layerDrop.open) {
    const int layerBtn = wiEditBtnIndexByAction(kWIEditActLayerSet);
    if (layerBtn >= 0) {
        const Rect btn = wiEditBtnRect(page, layerBtn);
        layerset::renderDrop(dev, win, wiEditPanelHost(win), btn, st.layerDrop, alpha);
    }
}

// 素材选择下拉：与层级面板同款（不是窗），右中【图片】/【按钮】拉出
if (st.assetDrop.open) {
    assetpick::renderDrop(dev, win, wiEditPanelHost(win), st.assetDrop, alpha);
}

// 交互模板面板：右中【交互】拉出（4 列卡片，预览就是真控件）
if (st.wiIntOpen) {
    const int ib = wiEditBtnIndexByAction(kWIEditActInteract);
    if (ib >= 0) wiRenderTplPicker(dev, page, wiEditBtnRect(page, ib), st, alpha);
    else         st.wiIntOpen = false;
}
// 窗口模板面板：右中【模板】拉出（点卡片先开预览）
if (st.wiWinTplOpen) {
    const int tb = wiEditBtnIndexByAction(kWIEditActTpl);
    if (tb >= 0) wiRenderWinTplPicker(dev, page, wiEditBtnRect(page, tb), st, alpha);
    else         st.wiWinTplOpen = false;
}
// 模板预览面板：点卡片后先定尺寸，预览整套 UI 再创建
if (st.wiWTPreviewOpen) wiRenderWTPreview(dev, page, st, alpha);

// 属性面板（「编辑」打开）：画在最上层，白卡盖住右侧（含工具栏那几枚）
if (st.elemProp.open) {
    elemp::renderDrop(dev, win, page, st.elemProp, alpha);
}

// 集体编辑面板（多选 ≥2 点【编辑】）：对齐 / 等间距，画在属性面板之上
if (st.wiGroupEditOpen) wiGroupPanelRender(dev, win, page, st, alpha);

// 提示胶囊：布局页也要有（灰按钮/撤销/取消按下的说明都靠它显示）
}

// 布局页临时诊断：VX_SBLAYER / VX_SBNEST / VX_SBROT / VX_SBDIV / VX_SBPANEL（只造数据与打日志，不参与渲染）
// 布局页工具栏：六锚点按钮（尺寸/命中/图标/文字全读同一张按钮表，画在沙盘之上不随平移缩放）
void wiEditToolbar(RenderDevice* dev, const Rect& page, State& st, float alpha) {
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
{
    const WIEditBtnDef* t = wiEditBtnDefs();
    const int n = wiEditBtnCount();
    for (int i = 0; i < n; i++) {
        const Rect r = wiEditBtnRect(page, i);
        if (r.size.x < 12.0f * s) continue;
        const WIEditAnchorStyle sty = wiEditAnchorStyle(t[i].anchor);
        const float rad = r.size.x * sty.cornerFrac;   // 0.5 = 正圆，24% = 圆角方块
        const bool  en  = wiEditBtnEnabled(st, t[i]);  // 可用 = 亮，不可用 = 灰（用户口径）
        const bool  hov = en && (st.wiEditBtnHover == i);
        const bool  prs = (st.wiEditBtnPress == i) && st.wiEditPressT > 0.0f;   // 按下那一下
        const float tone = en ? 1.0f : kWIEditDisabledTone;
        // 底 = 黑透明（用户口径），白描边；悬停实一档，按下再实一档
        drawRoundedRect(dev, r,
                        Color(0.0f, 0.0f, 0.0f,
                              (prs ? kWIEditBtnBgPress : (hov ? kWIEditBtnBgHov : kWIEditBtnBg)) * alpha), rad);
        drawRoundedBorder(dev, r, Color(c.text.r, c.text.g, c.text.b, (en ? 0.28f : 0.16f) * alpha),
                          g_uiCtx.borderWidth(), rad);

        if (sty.labelInside) {
            // 方块：图标在上、文字在下，都被钮包住（用户口径）
            const float padIn  = kWIEditInsidePad * s;
            const float textH  = kWIEditLabelH * s;
            const Rect  iconArea(Vec2(r.pos.x + padIn, r.pos.y + padIn),
                                 Vec2(r.size.x - padIn * 2.0f,
                                      std::max(1.0f, r.size.y - textH - padIn * 2.0f)));
            // 图形可见边长 = 方块边长 × kWIEditBoxGlyphFrac（不许超过图标区）；
            // 统一走 PNG 图标口径（按实测墨迹占比反折算），底对齐贴近下方文字
            const float glyph = std::min(r.size.x * kWIEditBoxGlyphFrac,
                                         std::min(iconArea.size.x, iconArea.size.y));
            const Rect  glyphBox(Vec2(iconArea.pos.x + (iconArea.size.x - glyph) * 0.5f,
                                      iconArea.pos.y + iconArea.size.y - glyph +
                                          kWIEditBoxIconNudge * s),
                                 Vec2(glyph, glyph));
            wiDrawIconPng(dev, t[i].icon, glyphBox, 0.96f * tone * alpha,
                          Color(1, 1, 1, 1), 0.92f);
            if (t[i].label && t[i].label[0]) {
                const Rect lr(Vec2(r.pos.x + padIn, iconArea.pos.y + iconArea.size.y + padIn),
                              Vec2(r.size.x - padIn * 2.0f, textH));
                drawWIEditLabel(dev, t[i].label, lr, alpha * tone, kWIEditLabelPx);
            }
        } else {
            // 圆钮：PNG 图标居中（视觉占比 0.58 × 光学放大），名字排在钮下方
            wiDrawIconPng(dev, t[i].icon, r, 0.96f * tone * alpha, Color(1, 1, 1, 1),
                          std::min(0.86f, kWIEditBtnGlyphFrac * t[i].glyphScale));
            if (t[i].label && t[i].label[0]) {
                const float w = std::max(kWIEditLabelW * s, r.size.x);
                const Rect lr(Vec2(r.pos.x - (w - r.size.x) * 0.5f,
                                   r.pos.y + r.size.y + kWIEditLabelGap * s),
                              Vec2(w, kWIEditLabelH * s));
                drawWIEditLabel(dev, t[i].label, lr, alpha * tone, kWIEditLabelPx);
            }
        }
    }
    }
}

// 容器内编辑：顶部「内嵌编辑 · 容器名 | ✕ 退出 | 编辑这个容器」按钮条（只写矩形与命中区）
void wiEditRootChips(RenderDevice* dev, const Rect& page, State& st, float alpha) {
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
// 容器内编辑 → 顶部一条**可点的退出按钮**：`内嵌编辑 · 容器名`，按它 = 退一层。
// 画在沙盘之外、工具栏之前，钉在页面上沿居中（不再压在元素按钮条上）。
st.hits.wiRootExitRect = Rect(Vec2(0, 0), Vec2(0, 0));
st.hits.wiRootPropRect = Rect(Vec2(0, 0), Vec2(0, 0));
const int exitRootId = wiEditRootId(st);
if (exitRootId >= 0) {
    const State::WILayer* rootL = nullptr;
    for (const State::WILayer& X : st.wiLayers) if (X.id == exitRootId) { rootL = &X; break; }
    const std::string name = (rootL ? rootL->name : std::string(u8"容器"));
    const float px = 13.0f;
    const float th = 28.0f * s;
    const float gap = 8.0f * s;
    const float padX = 15.0f * s;
    // 内容：我在哪一层 | 退出 | 编辑这个容器（没有「编辑范围」开关了，容器内编辑是强制的）
    const std::string sTitle = std::string(u8"内嵌编辑 · ") + name;
    const std::string sExit  = std::string(u8"✕ 退出");
    const std::string sEdit  = std::string(u8"编辑这个容器");
    auto wOf = [&](const std::string& t) { return wctl::measureTextScaled(g_uiCtx.font, t.c_str(), px) + padX * 2.0f; };
    const float w1 = wOf(sTitle), w3 = wOf(sExit), w4 = wOf(sEdit);
    const float total = w1 + w3 + w4 + gap * 2.0f;
    float x = page.pos.x + (page.size.x - total) * 0.5f;
    const float y = page.pos.y + 8.0f * s;
    auto chip = [&](float cw, const std::string& t, bool hot, bool active, bool btn) {
        const Rect r(Vec2(x, y), Vec2(cw, th));
        x += cw + gap;
        const float bg = !btn ? 0.62f : (active ? 0.92f : (hot ? 0.86f : 0.74f));
        drawRoundedRect(dev, r, Color(0.06f, 0.08f, 0.12f, bg * alpha), th * 0.5f);
        drawRoundedBorder(dev, r,
                          active ? Color(c.accent.r, c.accent.g, c.accent.b, 0.95f * alpha)
                                 : Color(1.0f, 1.0f, 1.0f, (btn ? (hot ? 0.45f : 0.28f) : 0.16f) * alpha),
                          g_uiCtx.borderWidth(), th * 0.5f);
        wctl::drawTextScaled(dev, g_uiCtx.font, t.c_str(), r,
                             Color(1.0f, 1.0f, 1.0f, (btn ? 0.96f : 0.82f) * alpha), px, 1);
        return r;
    };
    chip(w1, sTitle, false, false, false);                       // 只显示，不可点
    st.hits.wiRootExitRect = chip(w3, sExit, false, false, true);
    st.hits.wiRootPropRect = chip(w4, sEdit, false, false, true);
}
}

void wiEditDiagnostics(State& st) {
// 临时诊断（VX_SBLAYER=1）：造三块元素核对换画幅/换窗口时的行为 ——
//   两块按「中」锚点（老口径），一块按「右下角」锚点（九宫格），
//   看得见的是：右下那块永远贴右下角，另外两块按百分比留在白底内。
//   诊断口：VX_SBLAYER=1 造元素并在换画幅时打印每块的世界矩形/是否越界；
//          再加 VX_SBPANEL=1 会选中最后一块并打开属性面板（核对九宫格绑定行）。
if (st.wiLayers.empty() && ui::diag().sbLayer) {
    struct { float dx, dy, w, h; int anch; } kPos[3] = {
        { -600.f, -380.f, 360.f, 240.f, 4 },      // 左上角那块（中锚点）
        {  560.f,  320.f, 640.f, 360.f, 4 },      // 右下角那块（中锚点）
        {  900.f,  500.f, 160.f,  90.f, 8 } };    // 贴右下角（右下角锚点）
    for (int i = 0; i < 3; i++) {
        wiEditCreateLayer(st, 1, std::string(), std::string("sbdiag"),
                          kPos[i].w, kPos[i].h);
        State::WILayer& L = st.wiLayers.back();
        L.dx = kPos[i].dx; L.dy = kPos[i].dy;
        L.anch = kPos[i].anch;
        L.shape = 1;
        L.tint = (i == 2) ? Color(0.10f, 0.45f, 0.95f, 1.0f)
                          : Color(0.90f, 0.22f, 0.10f, 1.0f);
    }
    if (ui::diag().sbNest) {         // 诊断：造「父级 → 子级」，核对子级是否跟着父级走
        wiEditCreateLayer(st, 1, std::string(), std::string("sbparent"), 900.0f, 500.0f);
        State::WILayer& P = st.wiLayers.back();
        P.dx = -300.0f; P.dy = -200.0f; P.anch = 4;
        P.shape = 0; P.tint = Color(0.20f, 0.20f, 0.20f, 1.0f);
        const int pid = P.id;
        if (ui::diag().hasSbRot) P.ang = ui::diag().sbRot;   // 诊断：父级朝向（VX_SBROT）
        wiEditCreateLayer(st, 1, std::string(), std::string("sbchild"), 200.0f, 120.0f);
        State::WILayer& C = st.wiLayers.back();
        C.parentId = pid;                       // 子级：父级中心偏 (300,150)
        C.dx = P.dx + 300.0f; C.dy = P.dy + 150.0f;
        C.anch = 0;                             // 左上锚点：子级左上角钉在父级那一点
        C.shape = 1; C.tint = Color(0.10f, 0.75f, 0.30f, 1.0f);
    }
    if (!ui::diag().sbDiv.empty()) {   // 诊断：一条分割线（二分容器）+ 两块子级，核对解算与缝位
        State::WILayer& A = st.wiLayers[0];
        State::WILayer& B = st.wiLayers[1];
        const int vv = ui::parseIntOr(ui::diag().sbDiv);
        const bool vertical = (vv == 1);              // 1 = 竖线分左右；缺省 = 横线分上下
        wiEditCreateLayer(st, 3, std::string(), std::string("sbdiv"),
                          vertical ? 900.0f : 900.0f, vertical ? 500.0f : 500.0f);
        State::WILayer& D = st.wiLayers.back();
        D.tpl = wctl::CTL_DIVIDER;
        D.dx = 0.0f; D.dy = 0.0f; D.anch = 4;
        D.ctlParams.setNum(wctl::P_DIV_STYLE, 1.0f);
        D.ctlParams.setNum(wctl::P_DIV_DIR, vertical ? 0.0f : 1.0f);   // 0 左右 / 1 上下
        D.splitRatio = 0.5f;
        // 绑定 = 层级从属：A、B 挂成分割线的子级（槽 0 = 左/上、槽 1 = 右/下）
        const int did = D.id;
        A.parentId = did; A.anch = 0; A.dx = 0.0f; A.dy = 0.0f; A.w = 0.0f; A.h = 0.0f;
        B.parentId = did; B.anch = 0; B.dx = 0.0f; B.dy = 0.0f; B.w = 0.0f; B.h = 0.0f;
        st.wiGizSel = (int)st.wiLayers.size() - 1;
        wiEditOpenProp(st);
        st.elemProp.tab = 0;
    }
    if (ui::diag().sbPanel) {          // 诊断：选中最后一块并打开属性面板（看九宫格绑定行）
        st.wiGizSel = (int)st.wiLayers.size() - 1;
        wiEditOpenProp(st);
        st.elemProp.tab = 0;
    }
}
// 诊断：画幅一变就把每块的世界矩形与画板比一次（越界/锚点错位在控制台一眼能看到）
if (ui::diag().sbLayer) {
    static Vec2 seenArt(0.0f, 0.0f);
    const Vec2 aSz = wiArtSizeNow();
    if (aSz.x != seenArt.x || aSz.y != seenArt.y) {
        seenArt = aSz;
        const Rect art(Vec2(kWIEditArtCenter.x - aSz.x * 0.5f, kWIEditArtCenter.y - aSz.y * 0.5f),
                       Vec2(aSz.x, aSz.y));
        for (const State::WILayer& L : st.wiLayers) {
            const Vec2 c = wiLayerCtr(L);
            const Vec2 sz = wiLayerSizeNow(L);
            const bool inside = (c.x - sz.x * 0.5f >= art.pos.x &&
                                 c.x + sz.x * 0.5f <= art.pos.x + art.size.x &&
                                 c.y - sz.y * 0.5f >= art.pos.y &&
                                 c.y + sz.y * 0.5f <= art.pos.y + art.size.y);
            UI_LOG_INFO("[sbanch] art=%.0fx%.0f id=%d pid=%d mode=%d grid=%d anch=%d ang=%.1f ctr=%.1f,%.1f sz=%.0fx%.0f inside=%d",
                        aSz.x, aSz.y, L.id, L.parentId, L.posMode, L.grid, L.anch,
                        wiLayerAngW(L), c.x, c.y, sz.x, sz.y, (int)inside);
        }
    }
}
}

} // namespace modpage
} // namespace ui

