// ModPage_GroupEdit.cpp：多选 ≥2 的「集体编辑」面板（对齐 / 等间距）。
// 与集体移动/缩放/旋转同一套口径：组 = 多选里所有可见、同作用域的块；
// 位置一律走 wiLayerSetCenter（唯一反算口），父子都在组里时清 pInit 防跟随二次位移。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <vector>

namespace ui {
namespace modpage {

namespace {

constexpr int   kGBtnN = 8;
const char* const kGBtnLabel[kGBtnN] = {
    u8"左对齐", u8"水平居中", u8"右对齐",
    u8"上对齐", u8"垂直居中", u8"下对齐",
    u8"横向等距", u8"纵向等距",
};

struct GroupPanelRect {
    Rect panel;
    Rect btn[kGBtnN];
    Rect close;
};

// 面板几何：编辑页顶部居中，一行 8 枚按钮（宽 80×scale，间隔 6×scale）
void groupPanelLayout(const Rect& page, GroupPanelRect& p, float sc) {
    const float bw = 80.0f * sc, bh = 34.0f * sc, gap = 6.0f * sc, pad = 12.0f * sc;
    const float rowW = kGBtnN * bw + (kGBtnN - 1) * gap;
    const float w = rowW + pad * 2.0f;
    const float h = 26.0f * sc + bh + pad * 2.0f;       // 标题行 + 按钮行
    const float x = page.pos.x + (page.size.x - w) * 0.5f;
    const float y = page.pos.y + 12.0f * sc;
    p.panel = Rect(Vec2(x, y), Vec2(w, h));
    for (int i = 0; i < kGBtnN; i++)
        p.btn[i] = Rect(Vec2(x + pad + (float)i * (bw + gap), y + pad + 26.0f * sc), Vec2(bw, bh));
    p.close = Rect(Vec2(x + w - pad - 18.0f * sc, y + pad - 2.0f * sc), Vec2(18.0f * sc, 18.0f * sc));
}

// 成员的世界 AABB（含旋转角）
void layerAabb(const State::WILayer& L, Vec2& mn, Vec2& mx) {
    Vec2 q[4];
    wiLayerCornersW(L, q);
    mn = mx = q[0];
    for (int i = 1; i < 4; i++) {
        mn.x = std::min(mn.x, q[i].x); mn.y = std::min(mn.y, q[i].y);
        mx.x = std::max(mx.x, q[i].x); mx.y = std::max(mx.y, q[i].y);
    }
}

// 收集组内成员（可见 + 同作用域）；返回 false = 不足 2 块
bool collectMembers(State& st, std::vector<State::WILayer*>& out) {
    out.clear();
    if (!st.wiMulti || st.wiMultiIds.size() < 2) return false;
    for (State::WILayer& L : st.wiLayers) {
        if (!L.visible || !wiEditIsMulti(st, L.id)) continue;
        if (!wiEditInScope(st, L, false)) continue;
        out.push_back(&L);
    }
    return out.size() >= 2;
}

}  // namespace

// 对齐 / 分布：一次性按「按下瞬间」的组框算，执行后统一 resolve
void wiGroupApply(State& st, int idx) {
    wiDocUndoPush(st);                     // 对齐/分布前压一份
    std::vector<State::WILayer*> ms;
    if (!collectMembers(st, ms)) return;

    // 组整体 AABB
    Vec2 gmn, gmx;
    {
        Vec2 mn, mx;
        layerAabb(*ms[0], gmn, gmx);
        for (size_t i = 1; i < ms.size(); i++) {
            layerAabb(*ms[i], mn, mx);
            gmn.x = std::min(gmn.x, mn.x); gmn.y = std::min(gmn.y, mn.y);
            gmx.x = std::max(gmx.x, mx.x); gmx.y = std::max(gmx.y, mx.y);
        }
    }
    const float gcx = (gmn.x + gmx.x) * 0.5f, gcy = (gmn.y + gmx.y) * 0.5f;

    // 组里「子 + 父」同时被选中时：子级位置是由父级解算出来的（相对父级），
    //   再单独搬它一次就是搬两遍（用户报的「成倍变化」）→ 父级在组里，子级交给父级带走。
    auto parentInSet = [&](const State::WILayer& L) {
        if (L.parentId < 0) return false;
        for (const State::WILayer* p : ms) if (p->id == L.parentId) return true;
        return false;
    };

    if (idx >= 0 && idx <= 5) {                 // 六种对齐
        for (State::WILayer* L : ms) {
            if (parentInSet(*L)) continue;
            Vec2 mn, mx;
            layerAabb(*L, mn, mx);
            const Vec2 c = wiLayerCtr(*L);
            Vec2 nc = c;
            switch (idx) {
            case 0: nc.x += gmn.x - mn.x; break;            // 左：左边缘贴组左
            case 1: nc.x = gcx;           break;            // 水平居中：中心对组中心
            case 2: nc.x += gmx.x - mx.x; break;            // 右：右边缘贴组右
            case 3: nc.y += gmn.y - mn.y; break;            // 上
            case 4: nc.y = gcy;           break;            // 垂直居中
            case 5: nc.y += gmx.y - mx.y; break;            // 下（y 轴 max = 下边）
            default: break;
            }
            wiLayerSetCenter(*L, nc);
            if (L->parentId >= 0) L->pInit = false;
        }
    } else if (idx == 6 || idx == 7) {          // 等间距（间隙相等，首尾不动）
        const bool horiz = (idx == 6);
        std::vector<State::WILayer*> order = ms;
        std::sort(order.begin(), order.end(), [&](const State::WILayer* a, const State::WILayer* b) {
            Vec2 amn, amx, bmn, bmx;
            layerAabb(*a, amn, amx);
            layerAabb(*b, bmn, bmx);
            const float ca = horiz ? (amn.x + amx.x) : (amn.y + amx.y);
            const float cb = horiz ? (bmn.x + bmx.x) : (bmn.y + bmx.y);
            return ca < cb;
        });
        if (order.size() >= 3) {
            Vec2 mn0, mx0, mn1, mx1;
            layerAabb(*order.front(), mn0, mx0);
            layerAabb(*order.back(),  mn1, mx1);
            const float start = horiz ? mn0.x : mn0.y;
            const float end   = horiz ? mx1.x : mx1.y;
            std::vector<float> size(order.size());
            float sumW = 0.0f;
            for (size_t i = 0; i < order.size(); i++) {
                Vec2 mn, mx;
                layerAabb(*order[i], mn, mx);
                size[i] = horiz ? (mx.x - mn.x) : (mx.y - mn.y);
                sumW += size[i];
            }
            float gap = (end - start - sumW) / (float)(order.size() - 1);
            if (gap < 0.0f) gap = 0.0f;         // 挤不下：间隙按 0 排，后面自然按顺序接上
            float cursor = start;
            for (size_t i = 0; i < order.size(); i++) {
                if (parentInSet(*order[i])) continue;      // 父级在组里：子级由解算跟随，不重复搬
                Vec2 mn, mx;
                layerAabb(*order[i], mn, mx);
                const float curMin = horiz ? mn.x : mn.y;
                const Vec2 c = wiLayerCtr(*order[i]);
                Vec2 nc = c;
                if (horiz) nc.x += cursor - curMin;
                else       nc.y += cursor - curMin;
                wiLayerSetCenter(*order[i], nc);
                if (order[i]->parentId >= 0) order[i]->pInit = false;
                cursor += size[i] + gap;
            }
        }
    }

    wiLayoutResolve(st);
}

// 面板绘制：主题菜单底 + 强调色描边 + 8 枚次按钮（全部取主题，禁止裸色）
void wiGroupPanelRender(RenderDevice* dev, WindowInstance& win, const Rect& page, State& st, float alpha) {
    if (!st.wiGroupEditOpen) return;
    if (!(st.wiMulti && st.wiMultiIds.size() >= 2)) { st.wiGroupEditOpen = false; return; }
    const float sc = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    GroupPanelRect p;
    groupPanelLayout(page, p, sc);
    Color card = c.menuBg;        card.a = 0.96f * alpha;
    Color edge = c.accent;        edge.a = 0.95f * alpha;
    drawRoundedRect(dev, p.panel, card, 8.0f * sc);
    drawRoundedBorder(dev, p.panel, edge, g_uiCtx.borderWidth(), 8.0f * sc);
    // 标题
    Color title = c.menuText;     title.a = 0.92f * alpha;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"集体编辑 · 对齐与分布",
                         Rect(Vec2(p.panel.pos.x + 12.0f * sc, p.panel.pos.y + 4.0f * sc),
                              Vec2(p.panel.size.x - 56.0f * sc, 22.0f * sc)),
                         title, 13.0f * sc, 0);
    // 关闭 ✕：菜单悬停底 + 菜单文字色
    Color closeBg = c.menuSelBg;  closeBg.a = 0.90f * alpha;
    Color closeTx = c.menuSelText; closeTx.a = 0.92f * alpha;
    drawRoundedRect(dev, p.close, closeBg, 4.0f * sc);
    wctl::drawTextCenterAt(dev, g_uiCtx.font, "x", p.close, closeTx);
    // 8 枚按钮：次按钮统一入口（主题底/边/字，圆角与线宽跟系统单源）
    for (int i = 0; i < kGBtnN; i++) wctl::drawBtnSecondary(dev, p.btn[i], kGBtnLabel[i], false, alpha, 0.0f);
    // 对齐组 / 分布组之间一条竖分隔（用菜单描边色，不写死白）
    {
        const float xsep = p.btn[6].pos.x - 3.0f * sc;
        Color sep = c.menuText;   sep.a = 0.22f * alpha;
        drawRect(dev, Rect(Vec2(xsep, p.btn[0].pos.y + 4.0f * sc),
                           Vec2(std::max(1.0f, g_uiCtx.borderWidth()), p.btn[0].size.y - 8.0f * sc)),
                 sep);
    }
}

// 面板点击：面板外 / ✕ = 收起；按钮 = 执行
bool wiGroupPanelClick(State& st, WindowInstance& win, const Rect& page, const Vec2& m) {
    if (!st.wiGroupEditOpen) return false;
    if (!(st.wiMulti && st.wiMultiIds.size() >= 2)) { st.wiGroupEditOpen = false; return false; }
    const float sc = g_uiCtx.scale;
    GroupPanelRect p;
    groupPanelLayout(page, p, sc);
    // 面板外不作收起：工具栏的撤销/取消、画板上的块、手柄都还要能点（用户口径 2026-12-05
    // 「按撤回把多项编辑页面关了」）。收起只走 ✕、退出多选、或选区真的不足 2 块。
    if (!p.panel.contains(m)) return false;
    if (p.close.contains(m))  { st.wiGroupEditOpen = false; return true; }
    for (int i = 0; i < kGBtnN; i++) {
        if (!p.btn[i].contains(m)) continue;
        wiGroupApply(st, i);
        st.tip = std::string(u8"已应用：") + kGBtnLabel[i];
        return true;
    }
    return true;   // 点在面板空白处也吃掉，别让画板接走
}

}  // namespace modpage
}  // namespace ui


