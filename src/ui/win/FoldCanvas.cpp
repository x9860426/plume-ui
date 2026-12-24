// 折叠卡（CTL_FOLD）/ 折叠框架（CTL_FOLD_FRAME）单独编辑画布 —— 独立模块
//   （2026-12-25 从 ScrollContainerCanvas.cpp 拆出：滚轮容器模块只留滚轮容器自己的画布规则）。
// 取景框 = 内容区：折叠卡去掉标题条；折叠框架没有标题条，整块就是内容区。
// 无网格 / 轴线 / 沙盘世界 —— 世界坐标不重定原点，与 resolveFoldChild / resolveFoldFrameChild 同源，进出不跳。
#include "EditCanvases.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include <algorithm>
#include <cmath>

namespace ui::modpage {

CanvasFrame makeFoldFrame(const State& st, const State::WILayer& root) {
    (void)st;
    CanvasFrame f;
    if (!root.res.ok || root.res.w <= 2.0f || root.res.h <= 2.0f) return f;
    // 与 resolveFoldChild 同一套 k（等比缩放），保证内容区中心/尺寸进出不跳。
    const float k = std::min(root.res.w / std::max(4.0f, root.w),
                             root.res.h / std::max(4.0f, root.h));
    const float headH = (root.tpl == wctl::CTL_FOLD_FRAME)
        ? 0.0f : root.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f) * k;
    const float pa = root.res.angW * kPi / 180.0f;
    const float pc = cosf(pa), ps = sinf(pa);
    f.valid = true;
    f.center = Vec2(root.res.cx - ps * headH * 0.5f, root.res.cy + pc * headH * 0.5f);
    f.size = Vec2(root.res.w, std::max(2.0f, root.res.h - headH));
    return f;
}

} // namespace ui::modpage