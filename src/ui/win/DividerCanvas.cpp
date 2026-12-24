// 分割线（CTL_DIVIDER，二分容器）单独编辑画布 —— 独立模块
//   （2026-12-25 从 ScrollContainerCanvas.cpp 拆出：滚轮容器模块只留滚轮容器自己的画布规则）。
// 取景框 = 分割线自身那块矩形（世界坐标不重定原点，与 resolveSplitContainerChild 同源）。
// 不裁剪子级（口径：分割线不做裁剪，子级超出容器边不会被切）。
#include "EditCanvases.h"
#include <algorithm>

namespace ui::modpage {

CanvasFrame makeDividerFrame(const State& st, const State::WILayer& root) {
    (void)st;
    CanvasFrame f;
    if (!root.res.ok || root.res.w <= 2.0f || root.res.h <= 2.0f) return f;
    f.valid = true;
    f.center = Vec2(root.res.cx, root.res.cy);
    f.size = Vec2(root.res.w, root.res.h);
    return f;
}

} // namespace ui::modpage