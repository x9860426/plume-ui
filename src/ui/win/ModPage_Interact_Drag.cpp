// ModPage_Interact_Drag.cpp：拖拽过程 / 松手 / 滚轮（只改拖动状态与区域比例）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "WinHandlers.h"                    // modcreate / pageops 的入口声明
#include "platform/iface/IFileDialog.hpp"   // 设置卡 16:9 预览图：系统选图

namespace ui {

// 供「详细编辑页」调用：编辑页盖在上面时，条上的按下交给模组页自己处理。
// 返回 true = 这一下点在本页左侧条上（编辑页不要吞、也不要当整窗拖动）。
// *closeEdit 回填「这一下要求离开详细编辑页」：关闭(0)、编写(3)、道具(4)；
// 【1】【2】只是区域显隐，编辑页继续开着。
// 供「详细编辑页」调用：把指针位置同步给模组页，条的悬浮高亮才会亮。
void dragModPage(WindowInstance& win, const Vec2& m) {
    using namespace modpage;
    State& st = win.getState<State>();

    // 【模组】占位页：条以外没有可拖的东西（否则会误触列宽/标签/分割线）
    if (st.itemMode == 3) return;

    // 层级面板：拉左边缘改宽 / 按住列表上下滑，优先吃拖动（面板压在最上面）
    if (st.layerDrop.open && (st.layerDrop.dragEdge || st.layerDrop.listDrag) &&
        st.itemMode == 2 && !st.wiEditId.empty()) {
        const Rect page = wiEditPageRect(win);
        const int layerBtn = wiEditBtnIndexByAction(kWIEditActLayerSet);
        const Rect btn = (layerBtn >= 0) ? wiEditBtnRect(page, layerBtn)
                                        : Rect(Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f));
        if (assetpick::dragDrop(win, wiEditPanelHost(win), st.assetDrop, m)) return;
        if (layerset::dragDrop(win, wiEditPanelHost(win), btn, st.layerDrop, m)) return;
    }

    // 编辑页开着：条以外的拖动交给编辑页
    if (st.editOpen && m.x >= bandWidth()) { dragModEdit(win, m); return; }

    // ---- 图片标签平移：正文按下即进入拖动，内容跟着光标走（放大的图能拖看完整）----
    if (fileDocImageDrag(win, m)) return;

    // ---- 布局页：调节模式拖动优先（拖元素/拉手柄/转圈），否则整页沙盘平移 ----
    if (st.itemMode == 2 && !st.wiEditId.empty()) {
        if (st.sbRatio == 1) {                    // 模拟演示档：元素不许拖（只能平移沙盘）
            if (elemp::dragDrop(win, wiEditPageRect(win), st.elemProp, m)) return;
            if (wiEditGizmoDrag(st, win, m)) return;
        }
        g_sandboxes.handleDrag(win, m);
        return;
    }

    // ---- 标签拖拽（长按后拖动）：移动超过阈值才进入；进入后只更新落点，不动列宽 ----
    if (st.chipPressR >= 0) {
        if (!st.chipDragging) {
            const float dx = std::fabs(m.x - st.chipPressAt.x);
            const float dy = std::fabs(m.y - st.chipPressAt.y);
            if (dx > kChipDragSlop * g_uiCtx.scale || dy > kChipDragSlop * g_uiCtx.scale)
                st.chipDragging = true;
        }
        if (st.chipDragging) {
            st.chipDragPos = m;
            resolveChipDrop(win, st, m, st.chipDropR, st.chipDropI);
        }
        return;   // 按着标签时别把微小位移当成拖分割线
    }

    // ---- 文件正文拖选（选中部分文本）：按下时落了锚点，这里只扩 caret ----
    for (int i = 0; i < kRegionCount; i++) {
        syncActive(st, i);
        const int ai = shownItem(st, i);
        if (ai < 0 || st.items[i][ai].id != 3) continue;
        Rect box;
        if (!regionBoxRect(win, st, i, box)) continue;
        const float inS = 6.0f * g_uiCtx.scale;
        const float headH = (kRegionHeadH - 6.0f) * g_uiCtx.scale;
        const Rect inner(Vec2(box.pos.x + inS, box.pos.y + headH),
                         Vec2(std::max(0.0f, box.size.x - 2.0f * inS),
                              std::max(0.0f, box.size.y - headH - inS)));
        // 注意：文件页的 slot 实参是「该列里的 item 下标」(ai)，不是列号 i
        //（renderFileDocPanel/clickFileDocPanel 同口径，regionId 也按 ai 生成），
        // 两边必须一致，否则 g_selSlot 校验永远不通过 → 拖选看着完全没反应。
        if (fileDocDragSelect(win, inner, m, st.items[i][ai], ai)) return;
    }

    // 设置页控件（透明度滑条）：按住移动交给系统跟随（鼠标移出槽也继续）
    if (g_sliders.handleDrag(win, m)) return;

    // ---- 详细页：拖分割线 / 拖滑块 / 拖预览区转立方体 ----

    if (st.drag < 0) return;

    const int idx = st.drag;
    const float left = regionLeft(win, st, idx);
    const float want = m.x - left;              // 目标宽度（屏幕像素）

    // 拖到最小 → 该列直接隐藏；列3 没有恢复钮，停在最小宽
    if (want < kMinRegionW * g_uiCtx.scale) {
        if (idx < 2) {
            static const char* kTip[2] = {
                u8"区域1 已隐藏（左侧【1】恢复）",
                u8"区域2 已隐藏（左侧【2】恢复）",
            };
            hideRegion(st, idx, kTip[idx]);
            st.drag = -1;
            return;
        }
        setFraction(st, idx, (kMinRegionW * g_uiCtx.scale) /
                             std::max(1.0f, win.x + win.w - contentLeft(win)));
        return;
    }

    setFraction(st, idx, want / std::max(1.0f, win.x + win.w - contentLeft(win)));
}

void releaseModPage(WindowInstance& win, const Vec2& m) {    using namespace modpage;
    State& stEdit = win.getState<State>();
    if (stEdit.editOpen) { releaseModEdit(win, m); return; }   // 编辑页开着：松手交给它
    g_sliders.handleRelease(win, m);   // 松手：系统清拖动（hover 保留到下次移动）
    // 多选：单击「已选中块」= 从多选里摘掉（按住拖动才是整组移动）
    //   用户口径 2026-12-07「多项情况下，再次点击选中选项无法取消」→ 这里按「有没有真拖动」判。
    if (stEdit.wiToggleOffId >= 0) {
        const bool dragged = stEdit.wiDragSnapDone || stEdit.wiGiz != 1;
        const int offId = stEdit.wiToggleOffId;
        stEdit.wiToggleOffId = -1;
        if (!dragged) {
            std::vector<int>& ids = stEdit.wiMultiIds;
            for (int k = 0; k < (int)ids.size();) {
                if (ids[(size_t)k] == offId) ids.erase(ids.begin() + k);
                else ++k;
            }
            if (ids.size() < 2) stEdit.wiGroupEditOpen = false;
            stEdit.wiGizSel = -1;
            for (int i = 0; i < (int)stEdit.wiLayers.size(); i++) {
                if (!ids.empty() && stEdit.wiLayers[(size_t)i].id == ids.back()) { stEdit.wiGizSel = i; break; }
            }
            stEdit.tip = ids.empty() ? u8"已移出多选（现在没有选中的块）" : u8"已移出多选";
        }
    }
    stEdit.wiGiz = 0;                  // 画板元素拖动（移动/拉伸/旋转）结束
    stEdit.wiDragSnapDone = false;     // 下一次拖动重新压「拖动前」快照
    elemp::releaseDrop(stEdit.elemProp);   // 属性面板：拖动滚动结束
    if (stEdit.layerDrop.dragEdge || stEdit.layerDrop.listDrag)
        layerset::releaseDrop(stEdit.layerDrop);   // 层级面板：拉宽 / 列表上下滑结束（惯性交给 update）
    if (stEdit.assetDrop.dragEdge || stEdit.assetDrop.listDrag)
        assetpick::releaseDrop(stEdit.assetDrop);  // 素材面板：同上
    // 松手时素材面板落了新选择 → 按「等选图」的口径落块（生成新块 / 填老占位块）
    wiEditConsumePick(stEdit);
    fileDocEndSelect();                // 正文拖选结束（选区留在文本上，不随松手消失）
    fileDocEndImageDrag();             // 图片平移结束
    State& st = win.getState<State>();
    // 布局页：松手结束沙盘平移（状态由系统收）
    if (st.itemMode == 2 && !st.wiEditId.empty()) g_sandboxes.endDrag();

    // ---- 标签拖拽落地：跨列搬移 / 同列改序 ----
    if (st.chipDragging && st.chipPressR >= 0 && st.chipDropR >= 0 && st.chipPressI >= 0) {
        const int srcR = st.chipPressR, srcI = st.chipPressI;
        const int dstR = st.chipDropR,  dstI = st.chipDropI;
        const bool cross = (srcR != dstR);
        moveChip(st, srcR, srcI, dstR, dstI);
        st.tip = cross ? (std::string(u8"已移动到区域 ") + std::to_string(dstR + 1))
                       : std::string(u8"已调整标签顺序");
        st.chipDragPos = m;
    }
    st.chipPressR = -1;
    st.chipPressI = -1;
    st.chipDragging = false;
    st.chipDropR = -1;
    st.chipDropI = -1;
    st.drag = -1;
}

// 滚轮：图片文件标签 → 缩放（吃掉）；其它一律交回系统（区域滚动）
bool wheelModPage(WindowInstance& win, const Vec2& m, float delta) {
    using namespace modpage;
    State& st = win.getState<State>();
    if (st.editOpen) return wheelModEdit(win, m, delta);   // 编辑页开着：滚轮交给它
    // 布局页：整页沙盘的滚轮/Shift+滚轮/Ctrl+滚轮全交系统
    if (st.itemMode == 2 && !st.wiEditId.empty()) {
        // 属性面板：只接管「下拉弹层内」的滚轮；面板主体交 RegionSystem 滚（之前这里 return false，
        // 但窗口层的 wheel 不再兜底，于是面板主体滚轮直接丢失 —— 这就是「只能按住拖」的根因）。
        if (st.elemProp.open) {
            if (elemp::wheelDrop(win, wiEditPageRect(win), st.elemProp, m, delta)) return true;
            if (elemp::panelCovers(wiEditPageRect(win), st.elemProp, m))
                return g_regions.handleWheel(win, m, delta);
        }
        // 层级下拉展开且光标在面板上：滚动给面板（行多了要滚），不进沙盘缩放
        if (st.assetDrop.open && assetpick::panelCovers(wiEditPanelHost(win), st.assetDrop, m))
            return assetpick::wheelDrop(win, m, delta);
        if (st.layerDrop.open) {
            const Rect page = wiEditPageRect(win);
            const int layerBtn = wiEditBtnIndexByAction(kWIEditActLayerSet);
            const Rect btn = (layerBtn >= 0) ? wiEditBtnRect(page, layerBtn)
                                            : Rect(Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f));
            if (layerset::dropRect(btn, wiEditPanelHost(win), st.layerDrop).contains(m))
                return layerset::wheelDrop(win, m, delta);
        }
        // 【文本】快捷面板的字体下拉开着且光标在弹层上：滚的是字体列表
        if (st.wiTextQuick && st.wiTqFontOpen && st.hits.wiTqFontPop.contains(m)) {
            const int total = (int)modpage::wiFontOptions().size();
            const int vis = std::max(1, st.wiTqFontVis);
            st.wiTqTop = std::min(std::max(st.wiTqTop - (int)std::lround(delta), 0),
                                  std::max(0, total - vis));
            return true;
        }
        // 区域容器（右栏属性/层级/元件列表等，超高才有滚动）先吃滚轮：
        // 之前这里直接把整页交给沙盘缩放，右栏就只能按住拖动、滚轮完全失效（历史问题）。
        if (g_regions.handleWheel(win, m, delta)) return true;
        // 画布缩放交回系统（WindowManager::onWheel → 沙盘默认光标缩放）：
        // 这里 return false 就不会双倍缩放；要改档/禁用请调 applyWheelZoom。
        return false;
    }
    // 模板编写页（itemMode = 2 但没有具体条目）：没有沙盘视图，右栏列表/面板一样要能滚轮上下。
    if (st.itemMode == 2) return g_regions.handleWheel(win, m, delta);
    if (st.itemMode == 3) return g_regions.handleWheel(win, m, delta);   // 【模组】页卡片网格
    if (st.itemMode != 0) return false;
    const float inS = 6.0f * g_uiCtx.scale;
    const float headH = (kRegionHeadH - 6.0f) * g_uiCtx.scale;
    for (int i = 0; i < kRegionCount; i++) {
        syncActive(st, i);
        const int ai = shownItem(st, i);
        if (ai < 0 || st.items[i][ai].id != 3) continue;
        Rect box;
        if (!regionBoxRect(win, st, i, box)) continue;
        const Rect inner(Vec2(box.pos.x + inS, box.pos.y + headH),
                         Vec2(std::max(0.0f, box.size.x - 2.0f * inS),
                              std::max(0.0f, box.size.y - headH - inS)));
        if (!inner.contains(m)) continue;
        if (fileDocImageWheelZoom(st.items[i][ai].docPath, delta)) return true;
    }
    return false;
}

} // namespace ui

