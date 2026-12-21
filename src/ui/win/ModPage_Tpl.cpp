// ModPage_Tpl.cpp：WinHandlers_ModPage.cpp 按功能区拆分（2026-11-27）；
// 2026-12-03 二次拆分：按功能区再分成 Edit/WinTpl/Layers/Overlays/Draw 五件，
// 本文件只留【页面】页标签与卡片条目渲染；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）

namespace ui {
namespace modpage {

// 【页面】页左栏按钮文案（渲染 / 点击 / 悬停 / 标题共用这一处；加选项只改这里）
// 口径（2026-11-23 用户）：「背包」本身就是一个悬浮窗，属于【悬浮窗】这个分类里的一枚，
// 不能和「悬浮窗」并列成第三个分类 —— 所以左栏只有两档，背包走 cardsForWiTab。
int wiTabCount() { return 2; }
const char* wiTabLabel(int i) {
    static const char* kL[2] = { u8"底", u8"悬浮窗" };
    return (i >= 0 && i < wiTabCount()) ? kL[i] : u8"";
}

// 【页面】页右栏卡片：0 底 = 空（只留【+新建】）；1 悬浮窗 = 用户页面条目（背包 + 新建的页面）
// 数据源 = State::wiPageList（可新建/重命名/删除）；渲染与点击都读这一份，不许两处各写一遍。
std::vector<CardItem> cardsForWiTab(const State& st) {
    std::vector<CardItem> out;
    if (st.wiSel != 1) return out;
    for (const State::WIPageEntry& p : st.wiPageList) {
        CardItem c;
        c.kind  = 3;                                   // 3 = 页面条目（与 0方块/1道具/2 3D方块 区分）
        c.id    = p.id;
        c.label = p.name;
        c.icon  = p.icon;
        out.push_back(std::move(c));
    }
    return out;
}

// 每列横栏最前面的【+】：玻璃方块 + 描边 + 十字（编写模式与设置模式共用）
void drawAddButtons(RenderDevice* dev, const WindowInstance& win, const State& st,
                           float alpha, const Color& fg) {
    const float s = g_uiCtx.scale;
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        const Rect r = addRect(win, st, i);
        const bool hov = (st.hoverAdd == i);
        drawRoundedRect(dev, r,
                        Color(fg.r, fg.g, fg.b,
                              (hov ? kAddFillHotA : kAddFillA) * alpha), 5.0f * s);
        drawRoundedBorder(dev, r,
                          Color(fg.r, fg.g, fg.b,
                                (hov ? kAddEdgeHotA : kAddEdgeA) * alpha),
                          1.0f * s, 5.0f * s);
        const float th = kAddThick * s;
        const float arm = r.size.x * 0.52f;
        const Color pc(fg.r, fg.g, fg.b, kAddPlusAlpha * alpha);
        drawRect(dev, Rect(Vec2(r.pos.x + (r.size.x - arm) * 0.5f,
                                r.pos.y + (r.size.y - th) * 0.5f),
                           Vec2(arm, th)), pc);
        drawRect(dev, Rect(Vec2(r.pos.x + (r.size.x - th) * 0.5f,
                                r.pos.y + (r.size.y - arm) * 0.5f),
                           Vec2(th, arm)), pc);
    }
}

// 某一列的标签条：【文本 | X】块横向排开（编写模式与设置模式共用）
// offsetX = 横向滚轮容器当前偏移；容器外的块照画，由系统裁剪掉
void drawChips(RenderDevice* dev, const WindowInstance& win, const State& st,
                      int i, float alpha, const Color& fg, float offsetX = 0.0f) {
    const float s = g_uiCtx.scale;
    if (!st.vis[i]) return;
    for (int k = 0; k < (int)st.items[i].size(); k++) {
        Rect cr, xr;
        if (!chipRect(win, st, i, k, cr, xr, offsetX)) continue;

            const bool hot = (st.chipHoverR == i && st.chipHoverI == k);
            const bool xHot = hot && st.chipHoverOnX;
            // 活动标签（该列正在显示它的页面）= 常亮一档，让「谁在显示」一眼可读
            const bool act = (st.activeItem[i] == k) && itemHasPage(st.items[i][k].id);
            const bool lit = hot || (act && st.items[i][k].open);
            drawRoundedRect(dev, cr,
                            Color(fg.r, fg.g, fg.b,
                                  (lit ? kChipActiveAlpha : kChipAlpha) * alpha),
                            6.0f * s);
            drawRoundedBorder(dev, cr,
                              Color(fg.r, fg.g, fg.b, (act ? kChipActiveBorderA : kChipBorderA) * alpha),
                              1.0f * s, 6.0f * s);

            // 左侧类型竖条（表示「这枚条目属于这一类」）
            drawRect(dev, Rect(Vec2(cr.pos.x + kChipPadX * s, cr.pos.y + 4.5f * s),
                               Vec2(kChipDotW * s, cr.size.y - 9.0f * s)),
                     Color(fg.r, fg.g, fg.b, (hot ? kChipXHotAlpha : kChipDotA) * alpha));

            // 文本（字面视觉重心比框中心偏低，往上提 2.5×scale 才是真居中）
            const float tx = cr.pos.x + kChipPadX * s + kChipDotW * s + kChipDotGap * s;
            const float tw = xr.pos.x - kChipPadX * s - kChipSepW * s - tx;
            const std::string lbl = chipLabel(st.items[i][k]);
            wctl::drawTextScaled(dev, g_uiCtx.font, lbl.c_str(),
                                 Rect(Vec2(tx, cr.pos.y - 2.5f * s), Vec2(std::max(0.0f, tw), cr.size.y)),
                                 Color(fg.r, fg.g, fg.b, kChipTextAlpha * alpha),
                                 kChipPx * s, 0);

            // 文本与 X 之间的竖分隔线：落在 X 区左侧留白中间
            const float sx = xr.pos.x - kChipSepW * s - kChipXInset * s;
            drawRect(dev, Rect(Vec2(sx, cr.pos.y + 5.0f * s),
                               Vec2(kChipSepW * s, cr.size.y - 10.0f * s)),
                     Color(fg.r, fg.g, fg.b, kChipSepA * alpha));

            // 右侧 X（两条斜线拼，不用字形）
            const Color xc(fg.r, fg.g, fg.b, (xHot ? kChipXHotAlpha : kChipXAlpha) * alpha);
            const float cx = xr.pos.x + xr.size.x * 0.5f;
            const float cyc = xr.pos.y + xr.size.y * 0.5f;
            const float arm = kChipXArm * s;
            const float th = kAddThick * s * 0.7f;
            drawLine(dev, cx - arm, cyc - arm, cx + arm, cyc + arm, th, xc);
            drawLine(dev, cx - arm, cyc + arm, cx + arm, cyc - arm, th, xc);
    }
}


} // namespace modpage
} // namespace ui
