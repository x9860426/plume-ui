// 沙盘式单独编辑：只负责声明世界尺寸与子元素设计坐标。
// 灰边、网格、世界底、边界、原点、fit、zoom/pan 全部归 SandboxSystem。
#include "EditCanvases.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include <algorithm>
#include <cmath>

namespace ui::modpage {

// ============================================================
// 沙盘元素（CTL_SANDBOX）主画板预览「画面平移」
//   拖动沙盘 = 移沙盘里面的画面（网格 + 子元素整体平移），不动元素位置（位置走下方【移动】钮）。
//   偏移存 State（编辑器视图状态）：不写存档、不进页面数据；进沙盘内部编辑时按 0 处理（那层画布另有自己的视图）。
// ============================================================
WiSandboxView* wiSandboxViewOf(State& st, int layerId) {
    for (WiSandboxView& v : st.wiSandboxViews) if (v.id == layerId) return &v;
    return nullptr;
}
const WiSandboxView* wiSandboxViewOf(const State& st, int layerId) {
    for (const WiSandboxView& v : st.wiSandboxViews) if (v.id == layerId) return &v;
    return nullptr;
}
void wiSandboxViewReset(State& st) { st.wiSandboxViews.clear(); }

static bool sbxDescendantOf(const State& st, const State::WILayer& D, int ancId) {
    int pid = D.parentId;
    for (int g = 0; pid >= 0 && g < 32; g++) {
        if (pid == ancId) return true;
        int next = -1;
        for (const State::WILayer& X : st.wiLayers) if (X.id == pid) { next = X.parentId; break; }
        if (next == pid || next < 0) break;
        pid = next;
    }
    return false;
}

void wiSandboxViewSync(State& st) {
    if (st.wiSandboxViews.empty()) return;
    // 沙盘已删 / 不再是沙盘 → 偏移一起扔掉（防 id 复用串到别的元素上）
    st.wiSandboxViews.erase(std::remove_if(st.wiSandboxViews.begin(), st.wiSandboxViews.end(),
        [&](const WiSandboxView& v) {
            for (const State::WILayer& L : st.wiLayers)
                if (L.id == v.id) return !(L.kind == 3 && L.tpl == wctl::CTL_SANDBOX);
            return true;
        }), st.wiSandboxViews.end());
    for (const WiSandboxView& v : st.wiSandboxViews) {
        if (v.ox == 0.0f && v.oy == 0.0f) continue;
        if (wiIsEditRoot(st, v.id)) continue;    // 正在【进入】这块沙盘编辑：那层画布另有视图，不叠这份偏移
        for (State::WILayer& D : st.wiLayers) {
            if (D.id == v.id || !D.res.ok) continue;
            if (!sbxDescendantOf(st, D, v.id)) continue;
            D.res.cx -= v.ox;
            D.res.cy -= v.oy;
        }
    }
}

CanvasFrame makeSoloSandboxFrame(const State& st, const State::WILayer& root) {
    (void)st;
    CanvasFrame f;
    const float worldW = std::max(0.0f, root.ctlParams.num(wctl::P_SB_W, 0.0f));
    const float worldH = std::max(0.0f, root.ctlParams.num(wctl::P_SB_H, 0.0f));
    f.valid = true;
    f.center = Vec2(0.0f, 0.0f);             // 进入内部后，世界中心永远是 (0,0)
    f.finiteW = worldW > 1.0f;
    f.finiteH = worldH > 1.0f;
    // 无限轴只提供一个进入时的内容取景尺寸，不生成第二条世界边。
    f.size = Vec2(f.finiteW ? worldW : std::max(root.w, 120.0f) * 1.6f,
                  f.finiteH ? worldH : std::max(root.h, 90.0f) * 1.6f);
    f.visibleWorld = Rect(Vec2(-f.size.x * 0.5f, -f.size.y * 0.5f), f.size);
    return f;
}

bool resolveSoloSandboxChild(const State::WILayer& parent, State::WILayer& child,
                             float anchorX, float anchorY, bool editRoot) {
    if (!parent.res.ok || parent.res.w <= 1.0f || parent.res.h <= 1.0f) return false;
    // 进入根沙盘：1 设计像素 = 1 世界单位，dx/dy 就是相对 (0,0) 的偏移。
    // 主画板内嵌显示：保留容器整体等比缩放；两种用途共用同一反算字段，不另造坐标系。
    const float k = editRoot ? 1.0f
                            : std::min(parent.res.w / std::max(4.0f, parent.w),
                                       parent.res.h / std::max(4.0f, parent.h));
    const Vec2 origin = editRoot ? Vec2(0.0f, 0.0f) : Vec2(parent.res.cx, parent.res.cy);
    child.res.nested = true;
    child.res.w = child.w * k;
    child.res.h = child.h * k;
    child.res.rsx = k;
    child.res.rsy = k;
    child.res.rcx = origin.x; child.res.rcy = origin.y;
    child.res.rw = parent.res.w; child.res.rh = parent.res.h;
    child.res.pcx = origin.x; child.res.pcy = origin.y;
    child.res.pang = parent.res.angW;

    const float pa = parent.res.angW * kPi / 180.0f;
    const float pc = cosf(pa), ps = sinf(pa);
    const Vec2 local(child.dx * k, child.dy * k);
    const Vec2 anchor(origin.x + local.x * pc - local.y * ps,
                      origin.y + local.x * ps + local.y * pc);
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
