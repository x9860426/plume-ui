// ModPage_TextPanel.cpp：WinHandlers_ModPage.cpp 按功能区拆分（2026-11-27）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Text.h"
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace modpage {

// 属性面板「颜色」的取色槽：系统调色板持有的是这个变量的地址（进程级稳定），
// 取到色后由本页每帧搬进面板值 —— 不让引擎指针指向随窗口生灭的 State。
Color g_wiPropPickColor{1, 1, 1, 1};
Color g_wiTqPickColor{0.08f, 0.08f, 0.08f, 1.0f};   // 【文本】快捷面板的取色槽



// ============================================================
// 【文本】快捷面板：先选字体 / 字号 / 颜色，再按「创建」落块。
// 用户口径 2026-11-25「按文字不该直接创建，先给快捷选项」
// ============================================================
// 按可用宽反算字号：长字体名（SourceHanSansSC-Bold 之类）不撑出控件。
// drawTextScaled / drawTextLeftFit 都不裁宽，超了就是直接压到邻居上。
float wiFitPx(const char* utf8, float px, float maxW) {
    if (!g_uiCtx.font || !g_uiCtx.font->isReady() || !utf8 || !utf8[0]) return px;
    const float s = g_uiCtx.scale;
    const float w = g_uiCtx.font->measureText(utf8) * (px * s) /
                    std::max(1.0f, g_uiCtx.font->pixelHeight());
    if (w <= maxW || w <= 0.0f) return px;
    return std::max(7.0f, px * maxW / w);
}


WITqLayout wiTqLayout(const Rect& q) {
    const float s = g_uiCtx.scale;
    WITqLayout l = WITqLayout();
    l.card = q;
    l.closeBtn = Rect(Vec2(q.pos.x + q.size.x - 36.0f * s, q.pos.y + 9.0f * s),
                      Vec2(26.0f * s, 26.0f * s));
    const float pad = 12.0f * s;
    float y = q.pos.y + 46.0f * s;
    l.hasFonts = !wiFontOptions().empty();
    l.fontBtn = Rect(Vec2(q.pos.x + pad, y), Vec2(q.size.x - pad * 2.0f, 32.0f * s));
    y += 38.0f * s;
    l.sizeMinus = Rect(Vec2(q.pos.x + q.size.x - pad - 118.0f * s, y), Vec2(36.0f * s, 32.0f * s));
    l.sizeVal   = Rect(Vec2(l.sizeMinus.pos.x + 40.0f * s, y), Vec2(34.0f * s, 32.0f * s));
    l.sizePlus  = Rect(Vec2(l.sizeVal.pos.x + 40.0f * s, y), Vec2(34.0f * s, 32.0f * s));
    y += 38.0f * s;
    l.colorRow = Rect(Vec2(q.pos.x + pad, y), Vec2(q.size.x - pad * 2.0f, 32.0f * s));
    y += 40.0f * s;
    l.create = Rect(Vec2(q.pos.x + pad, y), Vec2(q.size.x - pad * 2.0f, 40.0f * s));
    return l;
}

// 面板固定高度（字体改成一行下拉后不再随档数长高；列表改由弹层滚）
float wiTqHeight() {
    const float s = g_uiCtx.scale;
    return (46.0f + 38.0f + 38.0f + 40.0f + 40.0f + 12.0f) * s;
}

// 字体下拉弹层几何（渲染 / 点击 / 滚轮共用一份，禁止各算一遍）：
// 贴 fontBtn 下方展开，页面下沿放不下就往上弹；可见行数受页面高约束，
// 多出来的部分靠滚轮滚动（右侧一根迷你滑轨指示位置）。
void wiTqFontPopup(const Rect& btn, const Rect& page, int n, int& vis, Rect& pop) {
    const float s = g_uiCtx.scale;
    const float rh = 30.0f * s;
    const int maxRows = std::max(3, (int)((page.size.y - 16.0f * s) / rh));
    vis = std::min(n, maxRows);
    if (vis < 1) vis = n;
    const float h = rh * (float)vis;
    float py = btn.pos.y + btn.size.y + 3.0f * s;
    if (py + h > page.pos.y + page.size.y - 8.0f * s) py = btn.pos.y - 3.0f * s - h;
    py = std::max(page.pos.y + 8.0f * s, py);
    pop = Rect(Vec2(btn.pos.x, py), Vec2(btn.size.x, h));
}

void wiRenderTextQuick(RenderDevice* dev, WindowInstance& win, State& st, float alpha) {
    if (!st.wiTextQuick) { st.hits.wiTqRect = Rect{}; st.wiTqFontOpen = false; return; }
    const float s = g_uiCtx.scale;
    const Rect page = wiEditPageRect(win);
    const int ti = wiEditBtnIndexByAction(kWIEditActText);
    const Rect br = (ti >= 0) ? wiEditBtnRect(page, ti)
                              : Rect(Vec2(page.pos.x + page.size.x - 70.0f * s,
                                          page.pos.y + page.size.y * 0.5f), Vec2(56.0f * s, 56.0f * s));
    const float wq = 262.0f * s;
    const float hq = wiTqHeight();
    float qx = br.pos.x - wq - 10.0f * s;
    if (qx < page.pos.x + 8.0f * s) qx = page.pos.x + 8.0f * s;
    float qy = std::min(br.pos.y - 40.0f * s, page.pos.y + page.size.y - hq - 8.0f * s);
    qy = std::max(page.pos.y + 8.0f * s, qy);
    st.hits.wiTqRect = Rect(Vec2(qx, qy), Vec2(wq, hq));

    const ThemeColors& c = currentColors();
    drawRoundedRect(dev, Rect(Vec2(qx + 2.0f * s, qy + 4.0f * s), Vec2(wq, hq)),
                    Color(0.0f, 0.0f, 0.0f, 0.22f * alpha), 12.0f * s);
    drawRoundedRect(dev, st.hits.wiTqRect, Color(1.0f, 1.0f, 1.0f, alpha), 12.0f * s);
    drawRoundedBorder(dev, st.hits.wiTqRect, Color(c.text.r, c.text.g, c.text.b, 0.10f * alpha),
                      g_uiCtx.borderWidth(), 12.0f * s);

    const WITqLayout l = wiTqLayout(st.hits.wiTqRect);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"文本",
                         Rect(Vec2(st.hits.wiTqRect.pos.x + 14.0f * s, st.hits.wiTqRect.pos.y + 10.0f * s),
                              Vec2(wq - 60.0f * s, 30.0f * s)),
                         Color(0.10f, 0.10f, 0.10f, alpha), 18.0f, 0);
    wiDrawIconPng(dev, UI_ICON("close.png"), l.closeBtn, alpha,
                  Color(0.35f, 0.35f, 0.35f, 1.0f), 0.6f);

    // 字体：一行真下拉（当前字体名 + ▾）。档位再多也只占一行，列表走弹层。
    const auto opts = wiFontOptions();
    {
        drawRoundedRect(dev, l.fontBtn,
                        st.wiTqFontOpen ? Color(0.90f, 0.95f, 1.0f, alpha)
                                        : Color(0.93f, 0.93f, 0.93f, alpha), 8.0f * s);
        if (st.wiTqFontOpen)
            drawRoundedBorder(dev, l.fontBtn, Color(0.10f, 0.46f, 0.88f, alpha),
                              g_uiCtx.borderWidth(), 8.0f * s);
        const char* nm = (st.wiTqFont >= 0 && st.wiTqFont < (int)opts.size())
                       ? opts[(size_t)st.wiTqFont].name.c_str() : u8"默认字体";
        const std::string b = ui::fmt(u8"字体：%s", nm);
        // 长文件名不能撑出卡片：按可用宽反算字号（字体换大后名字会更长）
        const float namePx = wiFitPx(b.c_str(), 14.0f, l.fontBtn.size.x - 46.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, b.c_str(),
                             Rect(Vec2(l.fontBtn.pos.x + 10.0f * s, l.fontBtn.pos.y),
                                  Vec2(l.fontBtn.size.x - 40.0f * s, l.fontBtn.size.y)),
                             Color(0.10f, 0.10f, 0.10f, alpha), namePx, 0);
        // 三角用 ▼/▲（U+25BC/25B2）：字体里有；▾(U+25BE) 会变问号（用户报过）
        wctl::drawTextScaled(dev, g_uiCtx.font,
                             st.wiTqFontOpen ? u8"▲" : u8"▼",
                             Rect(Vec2(l.fontBtn.pos.x + l.fontBtn.size.x - 30.0f * s,
                                       l.fontBtn.pos.y),
                                  Vec2(24.0f * s, l.fontBtn.size.y)),
                             Color(0.10f, 0.46f, 0.88f, alpha), 12.0f, 1);
    }

    // 字号
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"字号",
                         Rect(Vec2(st.hits.wiTqRect.pos.x + 12.0f * s, l.sizeMinus.pos.y),
                              Vec2(80.0f * s, l.sizeMinus.size.y)),
                         Color(0.10f, 0.10f, 0.10f, alpha), 14.0f, 0);
    wiDrawIconPng(dev, UI_ICON("minus.png"), l.sizeMinus, alpha, Color(0.2f,0.2f,0.2f,1.0f), 0.55f);
    wiDrawIconPng(dev, UI_ICON("add.png"), l.sizePlus, alpha, Color(0.2f,0.2f,0.2f,1.0f), 0.55f);
    drawRoundedRect(dev, l.sizeVal, Color(0.86f, 0.86f, 0.86f, alpha), 6.0f * s);
    {
        const std::string sz = std::to_string((int)std::round(st.wiTqSize));
        wctl::drawTextScaled(dev, g_uiCtx.font, sz.c_str(), l.sizeVal,
                             Color(0.10f, 0.10f, 0.10f, alpha), 14.0f, 1);
    }

    // 颜色
    drawRoundedRect(dev, l.colorRow, Color(0.93f, 0.93f, 0.93f, alpha), 8.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"颜色",
                         Rect(Vec2(l.colorRow.pos.x + 10.0f * s, l.colorRow.pos.y),
                              Vec2(80.0f * s, l.colorRow.size.y)),
                         Color(0.10f, 0.10f, 0.10f, alpha), 14.0f, 0);
    {
        const Rect sw(Vec2(l.colorRow.pos.x + l.colorRow.size.x - 74.0f * s,
                           l.colorRow.pos.y + 5.0f * s), Vec2(64.0f * s, 22.0f * s));
        drawRoundedRect(dev, sw, Color(st.wiTqColor.r, st.wiTqColor.g, st.wiTqColor.b, alpha), 4.0f * s);
        drawRoundedBorder(dev, sw, Color(0.72f, 0.72f, 0.72f, alpha), g_uiCtx.borderWidth(), 4.0f * s);
    }

    // 创建
    drawRoundedRect(dev, l.create, Color(0.10f, 0.46f, 0.88f, alpha), 9.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"创建",
                         l.create, Color(1.0f, 1.0f, 1.0f, alpha), 16.0f, 1);

    // ---- 字体弹层（最后画，压在面板上；可能超出卡片，所以保存矩形给点击/滚轮）----
    if (st.wiTqFontOpen && l.hasFonts) {
        int vis = 0;
        wiTqFontPopup(l.fontBtn, page, (int)opts.size(), vis, st.hits.wiTqFontPop);
        st.wiTqFontVis = vis;
        st.wiTqTop = std::min(std::max(st.wiTqTop, 0), std::max(0, (int)opts.size() - vis));
        const float rh = 30.0f * s;
        const Rect pop = st.hits.wiTqFontPop;
        drawRoundedRect(dev, Rect(Vec2(pop.pos.x + 2.0f * s, pop.pos.y + 3.0f * s), pop.size),
                        Color(0.0f, 0.0f, 0.0f, 0.20f * alpha), 10.0f * s);
        drawRoundedRect(dev, pop, Color(1.0f, 1.0f, 1.0f, alpha), 10.0f * s);
        drawRoundedBorder(dev, pop, Color(0.10f, 0.46f, 0.88f, 0.55f * alpha),
                          g_uiCtx.borderWidth(), 10.0f * s);
        for (int i = 0; i < vis; i++) {
            const int oi = st.wiTqTop + i;
            if (oi >= (int)opts.size()) break;
            const Rect ir(Vec2(pop.pos.x, pop.pos.y + rh * (float)i), Vec2(pop.size.x, rh));
            const bool on = (oi == st.wiTqFont);
            if (on)
                drawRoundedRect(dev, Rect(Vec2(ir.pos.x + 3.0f * s, ir.pos.y + 2.0f * s),
                                          Vec2(ir.size.x - 6.0f * s, ir.size.y - 4.0f * s)),
                                Color(0.90f, 0.95f, 1.0f, alpha), 7.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, opts[(size_t)oi].name.c_str(),
                                 Rect(Vec2(ir.pos.x + 12.0f * s, ir.pos.y),
                                      Vec2(ir.size.x - 20.0f * s, ir.size.y)),
                                 Color(on ? 0.10f : 0.10f, on ? 0.46f : 0.10f,
                                       on ? 0.88f : 0.10f, alpha), 14.0f, 0);
        }
        if ((int)opts.size() > vis) {   // 迷你滑轨：长列表位置指示
            const float trackH = pop.size.y - 8.0f * s;
            const float thumbH = std::max(18.0f * s,
                                          trackH * (float)vis / (float)opts.size());
            const float t = (float)st.wiTqTop / (float)std::max(1, (int)opts.size() - vis);
            drawRoundedRect(dev, Rect(Vec2(pop.pos.x + pop.size.x - 6.0f * s,
                                           pop.pos.y + 4.0f * s + (trackH - thumbH) * t),
                                     Vec2(2.5f * s, thumbH)),
                            Color(0.10f, 0.46f, 0.88f, 0.55f * alpha), 2.0f * s);
        }
    }
}

// 点面板：字体下拉（弹层可滚）/ 字号 ± / 颜色 / 创建 / 关闭；
// 点外面（含弹层外）收起来（并吃掉这一下）
bool wiTqClick(State& st, WindowInstance& win, const Vec2& m) {
    ui::crashBreadcrumb("click-text-quick");
    if (!st.wiTextQuick) return false;
    const float s = g_uiCtx.scale;
    const Rect q = st.hits.wiTqRect;
    const bool inCard = q.contains(m);
    const bool inPop  = st.wiTqFontOpen && st.hits.wiTqFontPop.contains(m);
    if (!inCard && !inPop) { st.wiTextQuick = false; st.wiTqFontOpen = false; return true; }

    // 字体弹层先判：点选项 = 选它并收起
    if (inPop) {
        const auto opts = wiFontOptions();
        const float rh = 30.0f * s;
        int idx = st.wiTqTop + (int)((m.y - st.hits.wiTqFontPop.pos.y) / rh);
        idx = std::min(std::max(idx, 0), (int)opts.size() - 1);
        st.wiTqFont = idx;
        st.wiTqFontOpen = false;
        return true;
    }
    if (!inCard) return true;        // 落在弹层外但仍在旧弹层矩形里：只收起这一下

    const WITqLayout l = wiTqLayout(q);
    if (l.fontBtn.contains(m)) {     // 字体行：开 / 收下拉（开时把当前项滚进可见区）
        st.wiTqFontOpen = !st.wiTqFontOpen;
        if (st.wiTqFontOpen) {
            int vis = 0;
            Rect pop;
            const Rect page = wiEditPageRect(win);
            wiTqFontPopup(l.fontBtn, page, (int)wiFontOptions().size(), vis, pop);
            st.wiTqTop = std::min(std::max(st.wiTqFont, 0),
                                  std::max(0, (int)wiFontOptions().size() - vis));
        }
        return true;
    }
    st.wiTqFontOpen = false;         // 点别的行：下拉先收起，这一下照常处理
    if (l.closeBtn.contains(m)) { st.wiTextQuick = false; return true; }
    if (l.sizeMinus.contains(m)) { st.wiTqSize = std::max(6.0f, st.wiTqSize - 2.0f); return true; }
    if (l.sizePlus.contains(m))  { st.wiTqSize = std::min(400.0f, st.wiTqSize + 2.0f); return true; }
    if (l.colorRow.contains(m))  { st.wiTqWantColor = true; return true; }
    if (l.create.contains(m)) {
        const auto opts = wiFontOptions();
        wiEditCreateLayer(st, 2, std::string(), std::string(), 0.0f, 0.0f);
        if (!st.wiLayers.empty()) {
            State::WILayer& L = st.wiLayers.back();
            if (st.wiTqFont >= 0 && st.wiTqFont < (int)opts.size())
                L.fontPath = opts[(size_t)st.wiTqFont].rel;   // 空 = 跟随系统
            L.fontSize = std::min(400.0f, std::max(6.0f, st.wiTqSize));
            L.textColor = st.wiTqColor;
        }
        st.wiTextQuick = false;
        st.wiTqFontOpen = false;
        st.tip = u8"文本：已新建（右侧「编辑」改样式）";
        return true;
    }
    return true;      // 面板内空白：吃掉
}


} // namespace modpage
} // namespace ui

