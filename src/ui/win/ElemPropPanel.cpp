// 元素属性面板实现（框架部分：面板矩形 / 覆盖判定 / 渲染入口 / 专属参数值域收敛）
// 三页签内容渲染与点击/拖动交互拆在 ElemPropPanel_Body/_Click/_Drag.cpp（纯搬家，函数体逐字一致）
#include "ElemPropPanel_Internal.h"

namespace ui {
namespace elemp {

Rect dropRect(const Rect& pageRect, int cols) {
    const float s = g_uiCtx.scale;
    const int n = std::min(3, std::max(1, cols));
    // 每多一列 = 多一整列属性行的宽度（列宽与单列时的内容宽一致），列间留 10 逻辑像素
    const float want = kPanelW + (float)(n - 1) * (kPanelW - kRailW - 32.0f);
    const float w = std::min(want * s, std::max(120.0f * s, pageRect.size.x - 2.0f * kPad * s));
    const float h = std::max(120.0f * s, pageRect.size.y - 2.0f * kPad * s);
    return Rect(Vec2(pageRect.pos.x + pageRect.size.x - w - kPad * s,
                     pageRect.pos.y + kPad * s),
                Vec2(w, h));
}

bool panelCovers(const Rect& pageRect, const State& st, const Vec2& m) {
    return st.open && dropRect(pageRect, st.cols).contains(m);
}

void renderDrop(RenderDevice* dev, WindowInstance& win, const Rect& pageRect,
                State& st, float alpha) {
    if (!dev || !st.open) return;
    st.winId = win.id;
    st.hitN = 0;
    if (st.tab < 0 || st.tab > 2) st.tab = 0;
    // 下拉 hover（按钮/选项高亮）由系统按当前鼠标更新；面板自己不存 hover 下拉态
    g_dropdowns.updateHover(win, Vec2((float)g_uiCtx.mouseX, (float)g_uiCtx.mouseY));
    const float s = g_uiCtx.scale;

    const Rect panel = dropRect(pageRect, st.cols);
    if (panel.size.x < 100.0f * s) return;

    // 卡片底
    drawRoundedRect(dev, panel, withA(pCard(), alpha), 14.0f * s);
    drawRoundedBorder(dev, panel, withA(pLine(), alpha), g_uiCtx.borderWidth(), 14.0f * s);

    // 标题栏：三页签（通用 / 专属 / 其他）
    const char* titles[3] = { u8"元素通用", u8"专属参数", u8"其他" };
    const Rect head(Vec2(panel.pos.x, panel.pos.y), Vec2(panel.size.x, kHeadH * s));
    wctl::drawTextScaled(dev, g_uiCtx.font, titles[st.tab == 1 ? 1 : (st.tab == 2 ? 2 : 0)], head,
                         withA(pInk(), alpha), 19.0f, 1);
    // 关闭 = PNG（close.png），不再用「×」字形
    const Rect xr(Vec2(panel.pos.x + panel.size.x - 40.0f * s, panel.pos.y + 8.0f * s),
                  Vec2(28.0f * s, 28.0f * s));
    iconPng(dev, "close", xr, alpha, Color(0.55f, 0.55f, 0.55f, 1.0f), 0.52f);
    pushHit(st, panel, xr, kCtlClose);

    // 左侧竖排标签栏
    const Rect rail(Vec2(panel.pos.x + 10.0f * s, panel.pos.y + kHeadH * s + 6.0f * s),
                    Vec2(kRailW * s, 3.0f * 66.0f * s));
    static const char* kTabs[3] = { u8"通用", u8"专属", u8"其他" };
    for (int i = 0; i < 3; i++) {
        const Rect r(Vec2(rail.pos.x, rail.pos.y + (float)i * 66.0f * s),
                     Vec2(rail.size.x, 60.0f * s));
        const bool on = (st.tab == i);
        const bool hov = (st.hoverTab == i);
        if (on) drawRoundedRect(dev, r, withA(pBlue(), alpha), 10.0f * s);
        else if (hov) drawRoundedRect(dev, r, withA(pRow(), alpha), 10.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, kTabs[i], r,
                             on ? withA(Color(1.0f, 1.0f, 1.0f, 1.0f), alpha)
                                : withA(pInk(), 0.86f * alpha), 15.0f, 1);
        pushHit(st, panel, r, kCtlTab0 + i);
    }

    // 左侧栏：三页签下面的版式快钮（用户口径 2026-12-07 晚）：
    //   「紧凑」= 整体缩一档；「参数」= 开居中半透明参数卡（行高/行距/字号/行名栏各一条）。
    {
        const float y0 = rail.pos.y + 3.0f * 66.0f * s + 6.0f * s;
        const Rect bc(Vec2(rail.pos.x, y0), Vec2(rail.size.x, 40.0f * s));
        const Rect bt(Vec2(rail.pos.x, y0 + 46.0f * s), Vec2(rail.size.x, 40.0f * s));
        auto railBtn = [&](const Rect& r, const char* txt, bool on) {
            drawRoundedRect(dev, r, withA(on ? pBlue() : pRow(), alpha), 9.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, txt, r,
                                 on ? withA(Color(1.0f, 1.0f, 1.0f, 1.0f), alpha)
                                    : withA(pInk(), 0.86f * alpha), 13.0f, 1);
        };
        railBtn(bc, u8"紧凑", st.compact);
        railBtn(bt, u8"布局", st.uiTune);
        pushHit(st, panel, bc, kCtlCompact);
        pushHit(st, panel, bt, kCtlTuneOpen);
    }

    // （系统唯一实现）。行宽取 contentW（系统已扣掉滚动条宽），
    // 坐标基准 = 相对窗口左上角的屏幕像素（系统内部再加 win.x/win.y、不乘 scale）。
    const Rect body(Vec2(rail.pos.x + rail.size.x + 8.0f * s,
                         panel.pos.y + kHeadH * s + 4.0f * s),
                    Vec2(panel.pos.x + panel.size.x - (rail.pos.x + rail.size.x + 8.0f * s) - 14.0f * s,
                         panel.size.y - kHeadH * s - 18.0f * s));
    st.bodyH = body.size.y;
    // 区域系统的「标签激活」判定读 win.tabSel：面板当前页签（通用/专属/逻辑）就是它的激活标签，
    // 不同步的话 tab 1/2 上申请的区域永远被判「未激活」，滚轮/滚动条都不响应（只剩拖动）。
    win.tabSel = st.tab;
    RegionHandle h = g_regions.begin(dev, win,
        { body.pos.x - win.x, body.pos.y - win.y, body.size.x, body.size.y, st.tab, "elemp_body" });
    if (!h.valid) return;
    const float cw = h.contentW;      // 行宽 = 可用内容宽（不用视口宽，否则右侧控件压住滚动条）

    drawElemPropBody(dev, win, st, panel, body, cw, h.clipY - h.scrollY, alpha);
    g_regions.end(dev, h, st.contentH);   // 交内容总高；超高系统自动生成滚动条

    // 下拉弹层：画在内容区之外（不受裁剪），选项登记成命中（点外收起）。
    // 长列表（字体 9+ 档）按「能在面板里放下的行数」开窗，滚动见 wheelDrop；
    // 右侧一根迷你滑轨指示位置（不占文字宽）。
    // 系统统一画本窗口的下拉弹层（内容画完调一次，覆盖在面板之上）
    g_dropdowns.renderPopups(dev, win, alpha);

    // ---- 居中半透明「布局」卡（用户口径 2026-12-07 晚：「我要的是刚好编辑的目标，一次显示多选项，
    //      而不是调整按钮，而是改布局」）----
    //   左侧栏【布局】开关。这里改的是**属性行怎么摆**：
    //     · 列数 1 / 2 / 3 —— 面板同时摆几列属性行（面板跟着变宽），一屏看到更多可编辑项；
    //     · 行名栏 —— 每格里行名占多宽，剩下的全给控件。
    //   命中登记顺序：遮罩（点卡片外关闭）先、卡内控件后 → 倒序命中时控件优先。
    if (st.uiTune) {
        pushHit(st, panel, panel, kCtlTuneClose);
        const float cwid = std::min(panel.size.x - 56.0f * s, 300.0f * s);
        const float rowH = 36.0f * s;
        const float gap = 8.0f * s;
        const float cardH = 44.0f * s + 2.0f * (rowH + gap) + 20.0f * s;
        const Rect card(Vec2(panel.pos.x + (panel.size.x - cwid) * 0.5f,
                             panel.pos.y + (panel.size.y - cardH) * 0.5f),
                        Vec2(cwid, cardH));
        drawRect(dev, panel, withA(Color(0.0f, 0.0f, 0.0f, 1.0f), 0.30f * alpha));
        drawRoundedRect(dev, card, withA(Color(0.15f, 0.17f, 0.21f, 1.0f), 0.88f * alpha), 12.0f * s);
        drawRoundedBorder(dev, card, withA(pLine(), 0.9f * alpha), g_uiCtx.borderWidth(), 12.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"面板布局",
                             Rect(Vec2(card.pos.x, card.pos.y + 2.0f * s),
                                  Vec2(card.size.x, 34.0f * s)),
                             withA(pInk(), alpha), 15.0f, 1);
        auto cardRow = [&](float yy, const char* txt) {
            const Rect r(Vec2(card.pos.x + 12.0f * s, yy), Vec2(card.size.x - 24.0f * s, rowH));
            drawRoundedRect(dev, r, withA(Color(1.0f, 1.0f, 1.0f, 1.0f), 0.07f * alpha), 8.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, txt,
                                 Rect(Vec2(r.pos.x + 8.0f * s, r.pos.y),
                                      Vec2(r.size.x * 0.34f, r.size.y)),
                                 withA(pInk(), 0.92f * alpha), 13.0f, 0);
            return r;
        };
        auto pb = [&](const Rect& br, const char* t, bool on) {
            drawRoundedRect(dev, br, on ? withA(pBlue(), alpha)
                                        : withA(Color(1.0f, 1.0f, 1.0f, 1.0f), 0.12f * alpha), 6.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, t, br,
                                 on ? withA(Color(1, 1, 1, 1), alpha) : withA(pInk(), alpha), 13.0f, 1);
        };
        // 第一行：列数 1 / 2 / 3（选中亮蓝）
        float yy = card.pos.y + 44.0f * s;
        {
            const Rect r = cardRow(yy, u8"列数");
            const float x0 = r.pos.x + r.size.x * 0.38f;
            const float bw = (r.pos.x + r.size.x - 8.0f * s - x0 - 12.0f * s) / 3.0f;
            const char* lbl[3] = { u8"1", u8"2", u8"3" };
            for (int k = 0; k < 3; k++) {
                const Rect b(Vec2(x0 + (bw + 6.0f * s) * (float)k, r.pos.y + 5.0f * s),
                             Vec2(bw, r.size.y - 10.0f * s));
                pb(b, lbl[k], st.cols == k + 1);
                pushHit(st, panel, b, kCtlTuneCols1 + k);
            }
            yy += rowH + gap;
        }
        // 第二行：行名栏占比 − n% +
        {
            const Rect r = cardRow(yy, u8"行名栏");
            const float bw = 30.0f * s;
            const Rect bm(Vec2(r.pos.x + r.size.x * 0.42f, r.pos.y + 5.0f * s),
                          Vec2(bw, r.size.y - 10.0f * s));
            const Rect bp(Vec2(r.pos.x + r.size.x - 8.0f * s - bw, bm.pos.y), Vec2(bw, bm.size.y));
            const Rect vt(Vec2(bm.pos.x + bw, bm.pos.y),
                          Vec2(std::max(20.0f * s, bp.pos.x - bm.pos.x - bw), bm.size.y));
            pb(bm, u8"−", false);
            pb(bp, u8"+", false);
            char b4[16];
            std::snprintf(b4, sizeof b4, "%d%%", (int)(st.colW * 100.0f + 0.5f));
            wctl::drawTextScaled(dev, g_uiCtx.font, b4, vt, withA(pBlue(), alpha), 13.0f, 1);
            pushHit(st, panel, bm, kCtlTuneColMinus);
            pushHit(st, panel, bp, kCtlTuneColPlus);
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"点卡片外关闭",
                             Rect(Vec2(card.pos.x, card.pos.y + cardH - 20.0f * s),
                                  Vec2(card.size.x, 18.0f * s)),
                             withA(pSub(), 0.75f * alpha), 11.0f, 1);
    }
}

// 专属参数数值行的值域收敛（唯一实现：点击步进、拖动步进、输入提交三条路都走这里）：
//   上限除了表里的 mx 之外，「选中段 / 显示段数」跟**段数（格子空间）**走 ——
//   段数就是摆出来的格子数（空格子也是格子），不再按「各段文字条数」收窄（用户口径 2026-12-05）。
// 选项切换器的「默认选中」在面板上按人话从 1 起显示（存盘仍是 0 基 P_IDX）
bool paramIsOptionIdx(const State& st, const wctl::ParamRow& R) {
    return R.id == wctl::P_IDX && st.v.tpl == wctl::CTL_OPTION_SWITCH;
}
float paramNumValue(const State& st, const wctl::ParamRow& R) {
    if (paramIsOptionIdx(st, R))
        return st.v.params.num(R.id, 0.0f) + 1.0f;   // 存盘 0 基，面板显示 1 起
    return st.v.params.num(R.id, R.def);
}
void paramNumWrite(State& st, const wctl::ParamRow& R, float shown) {
    if (paramIsOptionIdx(st, R)) shown -= 1.0f;
    st.v.params.setNum(R.id, shown);
}
// 专属参数数值行的值域收敛（唯一实现：点击步进、拖动步进、输入提交三条路都走这里）。
// 入参/返回都按「面板显示域」：选项切换器的默认选中是 1..选项数，其他控件同旧口径。
float paramNumClamp(const State& st, const wctl::ParamRow& R, float v) {
    if (paramIsOptionIdx(st, R)) {
        std::vector<std::string> opts;
        if (const std::string* op = st.v.params.str(wctl::P_OPTS)) wctl::splitList(*op, opts, false);
        const float hi = opts.empty() ? 1.0f : (float)opts.size();
        return std::min(hi, std::max(1.0f, v));
    }
    float mx = R.mx;
    if (R.id == wctl::P_IDX || R.id == wctl::P_SEG_VIS) {
        int segs = (int)st.v.params.num(wctl::P_SEGS, 3.0f);
        segs = std::min(32, std::max(2, segs));
        const float lim = (R.id == wctl::P_IDX) ? (float)(segs - 1) : (float)segs;
        if (mx > lim) mx = lim;
    }
    return std::min(mx, std::max(R.mn, v));
}
// 方形逐角控件 id → 角序号：四角各一 triplet（- / 值 / +）连号，角序 = 右上 右下 左下 左上。
// 面板（画行、命中断言）与编辑侧（按角落地数值）共用这一个换算，禁止各写一套。
int cornerOf(int ctl) {
    if (ctl < kCtlC0Minus || ctl > kCtlC3Val) return -1;
    return (ctl - kCtlC0Minus) / 3;
}

// 窗口按钮第 k 颗的图标写回：值存进 wb 串的 png 段。
// 「形状」也走这一段（前缀 shape:），绘制侧先认 shape 再认 png —— 一个字段两种值，
// 不再为「矢量图」另开参数（用户口径：图标窗里挑什么就写什么，不新增一列）。
void wbWriteIcon(State& st, int k, const std::string& icon) {
    if (k < 0 || icon.empty()) return;
    const int nn = wctl::paramRowCount(st.v.tpl);
    const wctl::ParamRow* pr = wctl::paramRows(st.v.tpl);
    if (!pr) return;
    bool hasWb = false;
    for (int r = 0; r < nn; r++)
        if (pr[r].id == wctl::P_WB_BTNS) { hasWb = true; break; }
    if (!hasWb) return;
    std::vector<std::string> its;
    if (const std::string* pv = st.v.params.str(wctl::P_WB_BTNS))
        wctl::splitList(*pv, its, false);
    while ((int)its.size() <= k) its.push_back(std::string());
    WbF f;
    wbParse(its[(size_t)k], f);
    f.png = icon;
    its[(size_t)k] = wbJoin(f);
    st.v.params.setStr(wctl::P_WB_BTNS, wctl::joinList(its));
    st.dirty = true;
}

} // namespace elemp
} // namespace ui
