// 元素属性面板：拖动 / 释放 / 滚轮（dragDrop / releaseDrop / wheelDrop）
// 从 ElemPropPanel.cpp 拆出（纯搬家，函数体逐字一致）。
#include "ElemPropPanel_Internal.h"

namespace ui {
namespace elemp {

bool dragDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m) {
    // 加减钮按住：位移→步数归系统（wctl::StepperDrag），这里只按「按的是哪颗钮」落地
    if (st.stepCtl) {
        const int n = wctl::stepperDragSteps(st.stepDrag, m.x);
        if (n != 0) {
            const int ctl = st.stepCtl;
            if (ctl >= kCtlParamBase && ctl < kCtlParamBase + 900) {
                // 专属参数行的数值钮：步长/值域/方向都取自参数表那一行
                const int rel = ctl - kCtlParamBase, rowIdx = rel / 10, part = rel % 10;
                const int nn = wctl::paramRowCount(st.v.tpl);
                const wctl::ParamRow* prs = wctl::paramRows(st.v.tpl);
                if (prs && rowIdx >= 0 && rowIdx < nn && prs[rowIdx].type == wctl::PR_NUM) {
                    const wctl::ParamRow& R = prs[rowIdx];
                    const float stp = (R.step > 0.0f ? R.step : 1.0f) * (float)n *
                                      ((part == 0) ? -1.0f : 1.0f);
                    paramNumWrite(st, R, paramNumClamp(st, R, paramNumValue(st, R) + stp));
                    st.dirty = true;
                }
            } else {
                stepAdd(st, stepFieldOf(ctl), n * stepDirOf(ctl));
            }
        }
        (void)pageRect;
        return true;
    }
    if (!st.open || !st.listDrag) return false;
    const float s = g_uiCtx.scale;
    if (!st.pressMoved && std::fabs(m.y - st.pressY) > 4.0f * s) st.pressMoved = true;
    const float dy = m.y - st.dragLastY;
    if (dy != 0.0f) {
        // 内容拖动 = 把位移交给区域系统（clamp 在系统里，业务不自己算上下限、不做惯性）
        g_regions.scrollBy(win.id, "elemp_body", 0.0f, -dy);
        st.dragLastY = m.y;
    }
    (void)pageRect;
    return true;
}

void releaseDrop(State& st) {
    st.listDrag = false;
    st.pressMoved = false;
    st.stepCtl = 0;                       // 加减钮拖动结束
    wctl::stepperDragEnd(st.stepDrag);    // 系统拖动状态一并收（下一次按下再申请）
}

bool wheelDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m, float delta) {
    if (!st.open || !panelCovers(pageRect, st, m)) return false;
    // 下拉弹层内的滚轮归 DropdownSystem（列表滚动 + 迷你滑轨都由系统）；
    // 面板主体返回 false，让模组页把滚轮交回系统区域滚动（RegionSystem）。
    return g_dropdowns.handleWheel(win, m, delta);
}

} // namespace elemp
} // namespace ui
