// ModPage_Interact_Hover.cpp
// 模组页与布局页的悬停判定（只读指针位置、只写 hover 字段）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "WinHandlers.h"                    // modcreate / pageops 的入口声明
#include "platform/iface/IFileDialog.hpp"   // 设置卡 16:9 预览图：系统选图

namespace ui {

static void hoverModMode(WindowInstance& win, const Vec2& m) {
    using namespace modpage;
    State& st = win.getState<State>();
    st.modHover = -1;
    st.modHoverPart = -1;
    st.modBarHover = -1;
    const Rect area = itemArea(win);
    const int nb = modBarCount(st);
    for (int i = 0; i < nb; i++)
        if (modBarBtnRect(area, st, i).contains(m)) { st.modBarHover = i; return; }
    int part = 0;
    const int idx = modCardHit(st, m, part);
    if (idx >= 0) { st.modHover = idx; st.modHoverPart = part; }
}

void hoverModPage(WindowInstance& win, const Vec2& m) {
    using namespace modpage;
    State& st = win.getState<State>();

    // 【模组】页的悬停每帧先清：鼠标移到条上时卡片高亮要跟着灭（下面条内命中会 early return）
    st.modHover = -1;
    st.modHoverPart = -1;
    st.modBarHover = -1;

    // 编辑页开着：条以外的悬停交给编辑页（条上的悬停仍走本页通用逻辑）
    if (st.editOpen && m.x >= bandWidth()) { hoverModEdit(win, m); return; }

    // 「正在显示的标签页面」：只更新它自己的导航悬停（横栏照旧由后面的通用逻辑处理）
    if (st.itemMode == 0) {
        // 滑条 hover 归系统（整窗一次；m 无效时系统会自己全清）
        g_sliders.updateHover(win, m);
        const float inS = 6.0f * g_uiCtx.scale;
        const float headH = (kRegionHeadH - 6.0f) * g_uiCtx.scale;
        for (int i = 0; i < kRegionCount; i++) {
            syncActive(st, i);
            const int ai = shownItem(st, i);
            if (ai < 0) {                                  // 该区域没在显示页面 → 清掉自己的悬停行
                for (auto& it : st.items[i]) { it.hover = -1; it.fileHover.clear(); }
                continue;
            }
            Rect box;
            if (!regionBoxRect(win, st, i, box)) { st.items[i][ai].hover = -1; continue; }
            const Rect inner(Vec2(box.pos.x + inS, box.pos.y + headH),
                             Vec2(std::max(0.0f, box.size.x - 2.0f * inS),
                                  std::max(0.0f, box.size.y - headH - inS)));
            ModItem& it = st.items[i][ai];
            if (it.id == 0) hoverDevSettingPanel(inner, m, it.hover);
            else if (it.id == 2) hoverModFilePanel(win, inner, m, it, ai);
            else if (it.id == 3) hoverFileDocPanel(win, inner, m, it, ai);
        }
    }

    st.hoverBand = -1;
    st.hoverAdd = -1;
    st.hover = -1;
    st.chipHoverR = -1;
    st.chipHoverI = -1;
    st.chipHoverOnX = false;

    for (int i = 0; i < kBandCount; i++) {
        Rect r;
        bandBtnRect(win, i, r);
        if (r.contains(m)) { st.hoverBand = i; return; }
    }
    // 【模组】页：只更新卡片 / 工具条悬停
    if (st.itemMode == 3) { hoverModMode(win, m); return; }

    if (st.itemMode == 1 || st.itemMode == 2) {   // 道具 / 页面：工作区下拉 + 类型标签悬停
        const bool asWrite = (st.itemMode == 2);
        const Rect area = itemArea(win);
        // 布局页：工具栏悬停，其余位置把 hover 喂给沙盘
        if (asWrite && !st.wiEditId.empty()) {
            const Rect page = wiEditPageRect(win);
            if (st.assetDrop.open) {               // 素材下拉开着：先吃悬停
                assetpick::hoverDrop(win, wiEditPanelHost(win), st.assetDrop, m);
                if (assetpick::dropRect(wiEditPanelHost(win), st.assetDrop).contains(m)) {
                    st.wiEditBtnHover = -1;
                    return;
                }
            }
            if (st.layerDrop.open) {               // 下拉开着：面板先吃悬停，其余不喂沙盘
                const int layerBtn = wiEditBtnIndexByAction(kWIEditActLayerSet);
                const Rect btn = (layerBtn >= 0) ? wiEditBtnRect(page, layerBtn)
                                                : Rect(Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f));
                layerset::hoverDrop(win, wiEditPanelHost(win), btn, st.layerDrop, m);
                if (layerset::dropRect(btn, wiEditPanelHost(win), st.layerDrop).contains(m)) { st.wiEditBtnHover = -1; return; }
            }
            st.wiEditBtnHover = wiEditBtnHitAny(page, m);
            if (st.wiEditBtnHover < 0) g_sandboxes.updateHover(win, m);
            return;
        }
        // 工作区下拉的悬停：展开时先判列表项，否则只判按钮
        st.hoverWSBtn = false;
        st.hoverWS = -1;
        if (st.wsDropOpen) {
            const int n = asWrite ? 1 : 1 + (int)st.wsMods.size();
            for (int i = 0; i < n; i++)
                if (itemWSItemRect(area, i).contains(m)) { st.hoverWS = i; return; }
            return;
        }
        st.hoverWSBtn = !asWrite && itemWSDropRect(area).contains(m);
        st.hoverBaseGroup = -1;
        if (!asWrite && st.baseWS > 0 && !st.baseModPage) {
            for (int i = 0; i < 2; i++)
                if (itemGroupBtnRect(area, i).contains(m)) { st.hoverBaseGroup = i; return; }
        }
        // 道具工具条的悬停（多选 / 删除选中 / 完成）
        st.baseBarHover = -1;
        if (!asWrite && baseBarVisible(st)) {
            const WIPageBar bar = itemBaseBarBox(area, st);
            if (bar.hasMulti && bar.multi.contains(m))  { st.baseBarHover = 0; return; }
            if (bar.hasDel   && bar.del.contains(m))    { st.baseBarHover = 1; return; }
            if (bar.hasDone  && bar.done.contains(m))   { st.baseBarHover = 2; return; }
        }
        // 模组设置页按钮的悬停（启用 / 改名 / 简介；几何在内容区）
        st.modInfoHover = -1;
        if (!asWrite && st.baseWS > 0 && st.baseModPage) {
            const Rect cont = itemContRect(area);
            const Rect en = modEnableBtnRect(cont);
            if (en.size.x > 1.0f && en.contains(m)) { st.modInfoHover = 0; return; }
            for (int i = 0; i < 2; i++) {
                const Rect b = modEditBtnRect(cont, i);
                if (b.size.x > 1.0f && b.contains(m)) { st.modInfoHover = 1 + i; return; }
            }
            const Rect cv = modCoverRect(cont);
            st.modCoverHover = (cv.size.x > 1.0f && cv.contains(m));
        }
        st.hoverBaseTab = -1;
        st.hoverWiSel = -1;
        st.wiPageBarHover = -1;
        st.wiPageHover = -1;
        st.wiPageHoverPart = 0;
        const int nTab = asWrite ? wiTabCount() : baseTabCount(st);
        for (int i = 0; i < nTab; i++) {
            if (!itemTabRect(area, i).contains(m)) continue;
            if (asWrite) st.hoverWiSel = i;
            else         st.hoverBaseTab = i;
            return;
        }
        // 【页面】页：工具条 + 卡片内部三块（勾选框 / 更多钮 / 卡体）的悬停。
        // 几何与渲染、命中三处同源（wiPageBarBox / wiPageCardBox）。
        if (asWrite && st.wiSel == 1 && st.wiEditId.empty()) {
            const WIPageBar bar = wiPageBarBox(itemSideRect(area), wiPageSelCount(st), st.wiPageMulti);
            if (bar.hasMulti && bar.multi.contains(m)) { st.wiPageBarHover = 0; return; }
            if (bar.hasDel && bar.del.contains(m)) { st.wiPageBarHover = 1; return; }
            if (bar.hasDone && bar.done.contains(m)) { st.wiPageBarHover = 2; return; }
            for (size_t k = 0; k < st.hits.itemCardRects.size(); k++) {
                const WIPageCardBox box = wiPageCardBox(st.hits.itemCardRects[k]);
                if (st.wiPageMulti && box.chk.contains(m)) { st.wiPageHover = (int)k; st.wiPageHoverPart = 1; return; }
                if (box.more.contains(m)) { st.wiPageHover = (int)k; st.wiPageHoverPart = 2; return; }
                if (st.hits.itemCardRects[k].contains(m)) { st.wiPageHover = (int)k; st.wiPageHoverPart = 0; return; }
            }
        }
        return;
    }
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        if (!chipsViewport(win, st, i).contains(m)) continue;   // 滚出视口的块不参与悬停
        const float off = chipsOffset(win, i);
        for (int k = 0; k < (int)st.items[i].size(); k++) {
            Rect cr, xr;
            if (!chipRect(win, st, i, k, cr, xr, off)) continue;
            if (!cr.contains(m)) continue;
            st.chipHoverR = i;
            st.chipHoverI = k;
            st.chipHoverOnX = xr.contains(m);
            return;
        }
    }
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        if (addRect(win, st, i).contains(m)) { st.hoverAdd = i; return; }
    }
    for (int i = 0; i < kRegionCount - 1; i++) {
        if (!st.vis[i]) continue;
        int nxt = -1;
        for (int j = i + 1; j < kRegionCount; j++) if (st.vis[j]) { nxt = j; break; }
        if (nxt < 0) continue;
        const float x = regionRight(win, st, i);
        if (m.x >= x - kHitPad * g_uiCtx.scale &&
            m.x <= x + kHitPad * g_uiCtx.scale) { st.hover = i; return; }
    }
}

} // namespace ui
