// 滚轮容器内嵌编辑器：只负责滚轮容器的画布与子元素解算。
// 不包含沙盘式网格/无限画布逻辑，也不调用 SoloSandboxCanvas。
#include "EditCanvases.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "WinControls.h"
#include <algorithm>
#include <cmath>

namespace ui::modpage {

CanvasKind canvasKindOf(const State::WILayer* root) {
    if (!root) return CanvasKind::None;
    if (root->kind == 3 && root->tpl == wctl::CTL_SCROLLBOX) return CanvasKind::ScrollContainer;
    if (root->kind == 3 && root->tpl == wctl::CTL_DIVIDER)   return CanvasKind::Divider;
    if (root->kind == 3 && root->tpl == wctl::CTL_FOLD)      return CanvasKind::Fold;
    if (root->kind == 3 && root->tpl == wctl::CTL_FOLD_FRAME) return CanvasKind::Fold;
    return CanvasKind::SoloSandbox;
}

// 分割线（二分容器）取景框：就是分割线自身那块矩形（世界坐标不重定原点，与子级解算同源）。
CanvasFrame makeDividerFrame(const State& st, const State::WILayer& root) {
    (void)st;
    CanvasFrame f;
    if (!root.res.ok || root.res.w <= 2.0f || root.res.h <= 2.0f) return f;
    f.valid = true;
    f.center = Vec2(root.res.cx, root.res.cy);
    f.size = Vec2(root.res.w, root.res.h);
    return f;
}

// 折叠卡片取景框：内容区 = 卡片去掉标题条（世界坐标不重定原点，与 resolveFoldChild 同源）。
CanvasFrame makeFoldFrame(const State& st, const State::WILayer& root) {
    (void)st;
    CanvasFrame f;
    if (!root.res.ok || root.res.w <= 2.0f || root.res.h <= 2.0f) return f;
    // 与 resolveFoldChild 同一套 k（等比缩放），保证内容区中心/尺寸进出不跳。
    const float k = std::min(root.res.w / std::max(4.0f, root.w),
                             root.res.h / std::max(4.0f, root.h));
    // 折叠框架没有标题条（内容区 = 整块），headH=0；折叠卡才减标题条。
    const float headH = (root.tpl == wctl::CTL_FOLD_FRAME)
        ? 0.0f : root.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f) * k;
    // 内容区中心 = 卡片中心沿本地 +Y 向下偏移标题条半高（本地 +Y 世界方向 = (−sin, cos)）
    const float pa = root.res.angW * kPi / 180.0f;
    const float pc = cosf(pa), ps = sinf(pa);
    f.valid = true;
    f.center = Vec2(root.res.cx - ps * headH * 0.5f, root.res.cy + pc * headH * 0.5f);
    f.size = Vec2(root.res.w, std::max(2.0f, root.res.h - headH));
    return f;
}

CanvasFrame makeScrollContainerFrame(const State& st, const State::WILayer& root) {
    CanvasFrame f;
    if (!root.res.ok || root.res.w <= 2.0f || root.res.h <= 2.0f) return f;
    f.center = Vec2(root.res.cx, root.res.cy);
    f.size = Vec2(root.res.w, root.res.h);
    f.valid = true;
    // 扩展区采用世界轴对齐矩形；旋转容器只显示真实可视区，不伪造一块会错位的内容区。
    if (std::fabs(root.res.angW) >= 0.6f) return f;

    const float top = root.res.cy - root.res.h * 0.5f;
    const float bottom = root.res.cy + root.res.h * 0.5f;
    const float left = root.res.cx - root.res.w * 0.5f;
    const float right = root.res.cx + root.res.w * 0.5f;
    const float scale = root.res.h / std::max(1.0f, root.h);
    float contentTop = top, contentBottom = bottom, contentLeft = left, contentRight = right;
    for (const State::WILayer& child : st.wiLayers) {
        if (child.parentId != root.id || !child.res.ok || !child.visible) continue;
        contentTop    = std::min(contentTop,    child.res.cy - child.res.h * 0.5f - 16.0f * scale);
        contentBottom = std::max(contentBottom, child.res.cy + child.res.h * 0.5f + 16.0f * scale);
        contentLeft   = std::min(contentLeft,   child.res.cx - child.res.w * 0.5f - 16.0f * scale);
        contentRight  = std::max(contentRight,  child.res.cx + child.res.w * 0.5f + 16.0f * scale);
    }

    // 以容器中心为世界原点：扩展量按「两个方向里更远的那个」取一份，两侧等量外扩，
    // 整块（白可视区 + 浅灰扩展）中心恒等于容器中心，缩放/取景/最小缩放都绕这一点，不向右下偏。
    int direction = (int)root.ctlParams.num(wctl::P_SB_DIR, 0.0f);
    direction = (direction >= 0 && direction <= 2) ? direction : 0;
    if (direction == 0 || direction == 2) {
        const float over = std::max(top - contentTop, contentBottom - bottom);
        f.extensionH = std::max(root.res.h * 0.35f, std::max(0.0f, over));
    }
    if (direction == 1 || direction == 2) {
        const float over = std::max(left - contentLeft, contentRight - right);
        f.extensionW = std::max(root.res.w * 0.35f, std::max(0.0f, over));
    }
    f.visibleWorld = Rect(Vec2(left, top), Vec2(root.res.w, root.res.h));
    f.size = Vec2(root.res.w + f.extensionW * 2.0f, root.res.h + f.extensionH * 2.0f);
    f.center = Vec2(root.res.cx, root.res.cy);
    return f;
}

// ---- 「画布纸」配色（单源）----
// 这三色是画布局部的语义色，不是界面主题色：白纸必须在浅色/深色主题下都是白的，
// 否则深色主题下编辑区会变成黑纸、设计内容看不见。所以刻意不跟 ThemeColors 走，
// 但也不允许散在函数体里（原来 4 处裸 RGB，改一处就得全文搜）。
namespace {
const Color kPaperWhite(1.0f, 1.0f, 1.0f, 1.0f);          // 可编辑白区
const Color kPaperMargin(0.905f, 0.910f, 0.918f, 1.0f);    // 屏外余量（灰纸）
const Color kPaperGuide(0.18f, 0.49f, 0.96f, 0.85f);       // 可滚动方向基准线
} // namespace

void drawScrollContainerCanvas(RenderDevice* dev, const SandboxHandle& h,
                               const CanvasFrame& f, float alpha, float uiScale) {
    if (!f.valid) return;
    const Rect whole = g_sandboxes.worldToScreenRect(h, f.center, f.size);
    if (f.visibleWorld.size.x <= 0.0f) {
        drawRect(dev, whole, Color(kPaperWhite.r, kPaperWhite.g, kPaperWhite.b, alpha));
        return;
    }
    drawRect(dev, whole, Color(kPaperMargin.r, kPaperMargin.g, kPaperMargin.b, alpha));
    const Rect visible = g_sandboxes.worldToScreenRect(h,
        Vec2(f.visibleWorld.pos.x + f.visibleWorld.size.x * 0.5f,
             f.visibleWorld.pos.y + f.visibleWorld.size.y * 0.5f), f.visibleWorld.size);
    drawRect(dev, visible, Color(kPaperWhite.r, kPaperWhite.g, kPaperWhite.b, alpha));
    // 基准线只画在有扩展的那一侧（四条都画会压住白区里的设计内容）
    const Color baseline(kPaperGuide.r, kPaperGuide.g, kPaperGuide.b, kPaperGuide.a * alpha);
    const float thickness = std::max(1.0f, 1.4f * uiScale);
    if (f.extensionH > 0.0f) {
        wiStrokeSeg(dev, Vec2(visible.pos.x, visible.pos.y),
                    Vec2(visible.pos.x + visible.size.x, visible.pos.y), thickness, baseline);
        wiStrokeSeg(dev, Vec2(visible.pos.x, visible.pos.y + visible.size.y),
                    Vec2(visible.pos.x + visible.size.x, visible.pos.y + visible.size.y),
                    thickness, baseline);
    }
    if (f.extensionW > 0.0f) {
        wiStrokeSeg(dev, Vec2(visible.pos.x, visible.pos.y),
                    Vec2(visible.pos.x, visible.pos.y + visible.size.y), thickness, baseline);
        wiStrokeSeg(dev, Vec2(visible.pos.x + visible.size.x, visible.pos.y),
                    Vec2(visible.pos.x + visible.size.x, visible.pos.y + visible.size.y),
                    thickness, baseline);
    }
}

bool resolveScrollContainerChild(const State::WILayer& parent, State::WILayer& child,
                                 float anchorX, float anchorY) {
    if (!parent.res.ok || parent.res.w <= 1.0f || parent.res.h <= 1.0f) return false;
    const float k = std::min(parent.res.w / std::max(4.0f, parent.w),
                             parent.res.h / std::max(4.0f, parent.h));
    child.res.nested = true;
    child.res.w = child.w * k;
    child.res.h = child.h * k;
    child.res.rsx = k; child.res.rsy = k;
    child.res.rcx = parent.res.cx; child.res.rcy = parent.res.cy;
    child.res.rw = parent.res.w; child.res.rh = parent.res.h;
    child.res.pcx = parent.res.cx; child.res.pcy = parent.res.cy;
    child.res.pang = parent.res.angW;
    const float pa = parent.res.angW * kPi / 180.0f;
    const float pc = cosf(pa), ps = sinf(pa);
    const Vec2 offset(child.dx * k, child.dy * k);
    const Vec2 anchor(parent.res.cx + offset.x * pc - offset.y * ps,
                      parent.res.cy + offset.x * ps + offset.y * pc);
    const float wa = child.res.angW * kPi / 180.0f;
    const float wc = cosf(wa), ws = sinf(wa);
    const float lx = (0.5f - anchorX) * child.res.w;
    const float ly = (0.5f - anchorY) * child.res.h;
    child.res.cx = anchor.x + lx * wc - ly * ws;
    child.res.cy = anchor.y + lx * ws + ly * wc;
    child.res.ok = true;
    child.res.busy = false;
    return true;
}

} // namespace ui::modpage
