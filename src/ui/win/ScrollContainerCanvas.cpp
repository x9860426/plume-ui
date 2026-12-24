// 滚轮容器（CTL_SCROLLBOX）单独编辑画布 —— 2026-12-25 整体重写。
//
// 本文件是滚轮容器在**编辑器里**的唯一实现：内容模型 / 模拟滚动 / 真实滚动条 / 圆角裁剪 / 画布取景。
// 不再有「固定 42% 贴顶的演示滚动条」，也不再有「把圆角拆成矩形条」的阶梯裁剪。
//
// 口径（一套，全模块共用）：
//   · 可视框 box = 容器自身的世界矩形（圆润）；内容 content = box ∪ 所有可见后代包围（沿滚动方向单向：
//     竖向只向下 / 横向只向右 / 双向右下），后代包围外扩 16×容器缩放的内边距。
//   · 模拟滚动：每个容器在 WiScrollSim 存一份偏移（世界单位）。wiScrollSync 在布局解算末尾
//     把偏移从后代 res 上减掉 → res 就是「滚后」几何，绘制 / 命中 / 拖拽全部照旧读 res，
//     所以滚内容 = 只改这一份偏移，元素数据（dx/dy）与画布视图纹丝不动。
//   · 滚动条：滑块长/位置由 (视口/内容, 偏移/可滚量) 实算，绘制时把轨道+滑块矩形发布进
//     wctl::scrollboxBarPublish；命中/拖动读同一份几何（不另算），拖它 = 改模拟偏移（内容真的滚）。
//     b17 模板不再画滚动条（那是静态「演示条」），编辑器由本模块画，运行时页窗由 RegionSystem 画。
//   · 圆角裁剪：半径单源 wctl::scrollboxCornerRadius（与 b17 描边同一份）；绘制侧用
//     RenderDevice::setRoundClip（片元 SDF 覆盖率，弧线抗锯齿）把子元素裁在容器圆角内。
//
// 限制（已修，2026-12-25）：嵌套滚轮容器的条曾按「未滚」的 geo.box 定位，外层滚动 / 沙盘画面平移后条不跟着走；
//       现在一律取容器**当前**的 L.res（已被外层滚动偏移与沙盘画面平移挪过）定位。
#include "EditCanvases.h"
#include "StyleTpl.h"        // 滚动条模板单源（tpl::scrollbar::geomOf）
#include "core/Math.h"       // kPi 等数学常数单源
#include "WinControls.h"
#include <algorithm>
#include <cmath>

namespace ui::modpage {

// ============================================================
// 一、画布种类 / 取景框（只负责路由与几何外壳）
// ============================================================
CanvasKind canvasKindOf(const State::WILayer* root) {
    if (!root) return CanvasKind::None;
    if (root->kind == 3 && root->tpl == wctl::CTL_SCROLLBOX) return CanvasKind::ScrollContainer;
    if (root->kind == 3 && root->tpl == wctl::CTL_DIVIDER)   return CanvasKind::Divider;
    if (root->kind == 3 && root->tpl == wctl::CTL_FOLD)      return CanvasKind::Fold;
    if (root->kind == 3 && root->tpl == wctl::CTL_FOLD_FRAME) return CanvasKind::Fold;
    return CanvasKind::SoloSandbox;
}

// 当前编辑画布种类（输入/命中侧与渲染同源读这一份，不再各自找 root 再判模板）
CanvasKind wiEditCanvasKind(const State& st) {
    const int rid = wiEditRootId(st);
    if (rid < 0) return CanvasKind::None;
    for (const State::WILayer& L : st.wiLayers) if (L.id == rid) return canvasKindOf(&L);
    return CanvasKind::None;
}

// 分割线 / 折叠卡 / 折叠框架的取景框已拆到各自模块：DividerCanvas.cpp / FoldCanvas.cpp。
// 本文件只留滚轮容器自己的画布规则（可视区 + 单向扩展区 + 内容模型 + 模拟滚动 + 滚动条）。

// 滚轮容器画布取景框：可视区（容器自身圆角框）+ 单向扩展区（内容超出可视的部分，向右 / 向下）。
// 扩展量取自 wiScrollSync 算好的 WiScrollGeo（内容模型单源），不再从已滚动的 res 现推。
CanvasFrame makeScrollContainerFrame(const State& st, const State::WILayer& root) {
    CanvasFrame f;
    if (!root.res.ok || root.res.w <= 2.0f || root.res.h <= 2.0f) return f;
    f.valid = true;
    f.center = Vec2(root.res.cx, root.res.cy);
    f.size = Vec2(root.res.w, root.res.h);
    f.visibleWorld = Rect(Vec2(root.res.cx - root.res.w * 0.5f, root.res.cy - root.res.h * 0.5f),
                          Vec2(root.res.w, root.res.h));
    // 旋转容器只显示真实可视区，不伪造一块会错位的内容区。
    if (std::fabs(root.res.angW) >= 0.6f) return f;
    const WiScrollGeo* g = wiScrollGeoOf(st, root.id);
    if (!g) return f;
    const float ex = std::max(0.0f, g->content.size.x - g->box.size.x);
    const float ey = std::max(0.0f, g->content.size.y - g->box.size.y);
    f.extensionW = ex;
    f.extensionH = ey;
    f.size = Vec2(root.res.w + ex, root.res.h + ey);
    f.center = Vec2(root.res.cx + ex * 0.5f, root.res.cy + ey * 0.5f);
    return f;
}

// ============================================================
// 二、内容模型 + 模拟滚动（布局解算末尾由 wiLayoutResolve 调用）
// ============================================================
namespace {
State::WILayer* sbFind(State& st, int id) {
    for (State::WILayer& X : st.wiLayers) if (X.id == id) return &X;
    return nullptr;
}
const State::WILayer* sbFind(const State& st, int id) {
    for (const State::WILayer& X : st.wiLayers) if (X.id == id) return &X;
    return nullptr;
}
bool sbDescendantOf(const State& st, const State::WILayer& D, int ancId) {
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
WiScrollSim* sbSimOf(State& st, int id) {
    for (WiScrollSim& s : st.wiScrollSim) if (s.id == id) return &s;
    return nullptr;
}
} // namespace

void wiScrollResetSim(State& st) {
    st.wiScrollSim.clear();
    st.wiSbDrag = 0;
    st.wiSbOwnerId = -1;
}

const WiScrollGeo* wiScrollGeoOf(const State& st, int containerId) {
    for (const WiScrollGeo& g : st.wiScrollGeos) if (g.id == containerId) return &g;
    return nullptr;
}

// 布局解算末尾一步（唯一入口）：
//   ① 每个滚轮容器：算 box / content（未滚动几何）/ 夹偏移 / 记 geo 并剪掉已不存在的容器偏移
//   ② 把偏移从后代 res 上减掉（嵌套容器按各自偏移叠加，后代 res 自然得到总和）
void wiScrollSync(State& st) {
    st.wiScrollGeos.clear();
    if (st.wiScrollSim.size() > 64) st.wiScrollSim.resize(64);
    // ① 逐容器算几何
    for (const State::WILayer& C : st.wiLayers) {
        if (!(C.kind == 3 && C.tpl == wctl::CTL_SCROLLBOX) || !C.res.ok) continue;
        WiScrollGeo g;
        g.id = C.id;
        g.dir = std::min(2, std::max(0, (int)C.ctlParams.num(wctl::P_SB_DIR, 0.0f)));
        g.box = Rect(Vec2(C.res.cx - C.res.w * 0.5f, C.res.cy - C.res.h * 0.5f),
                     Vec2(C.res.w, C.res.h));
        const float k = C.res.h / std::max(1.0f, C.h);
        const float pad = 16.0f * k;
        float maxRight  = g.box.pos.x + g.box.size.x;
        float maxBottom = g.box.pos.y + g.box.size.y;
        for (const State::WILayer& D : st.wiLayers) {
            if (!D.visible || !D.res.ok || D.id == C.id) continue;
            if (!sbDescendantOf(st, D, C.id)) continue;
            maxRight  = std::max(maxRight,  D.res.cx + D.res.w * 0.5f + pad);
            maxBottom = std::max(maxBottom, D.res.cy + D.res.h * 0.5f + pad);
        }
        g.content = g.box;
        if (g.dir == 1 || g.dir == 2) g.content.size.x = std::max(g.content.size.x, maxRight - g.content.pos.x);
        if (g.dir == 0 || g.dir == 2) g.content.size.y = std::max(g.content.size.y, maxBottom - g.content.pos.y);
        g.maxOx = std::max(0.0f, g.content.size.x - g.box.size.x);
        g.maxOy = std::max(0.0f, g.content.size.y - g.box.size.y);
        WiScrollSim* sim = sbSimOf(st, C.id);
        if (!sim) { st.wiScrollSim.push_back(WiScrollSim{ C.id, 0.0f, 0.0f }); sim = &st.wiScrollSim.back(); }
        sim->ox = std::min(g.maxOx, std::max(0.0f, sim->ox));
        sim->oy = std::min(g.maxOy, std::max(0.0f, sim->oy));
        g.ox = sim->ox;
        g.oy = sim->oy;
        st.wiScrollGeos.push_back(g);
    }
    // 清掉已不存在的容器偏移
    st.wiScrollSim.erase(std::remove_if(st.wiScrollSim.begin(), st.wiScrollSim.end(),
        [&](const WiScrollSim& s) {
            for (const WiScrollGeo& g : st.wiScrollGeos) if (g.id == s.id) return false;
            return true;
        }), st.wiScrollSim.end());
    // ② 施加偏移：后代 res 平移到「滚后」位置（绘制 / 命中 / 拖拽共用）
    for (const WiScrollGeo& g : st.wiScrollGeos) {
        if (g.ox == 0.0f && g.oy == 0.0f) continue;
        for (State::WILayer& D : st.wiLayers) {
            if (D.id == g.id || !D.res.ok) continue;
            if (!sbDescendantOf(st, D, g.id)) continue;
            D.res.cx -= g.ox;
            D.res.cy -= g.oy;
        }
    }
}

// ============================================================
// 三、容器画布底纸（圆角白可视区 + 灰扩展区 + 单向基准线）
// ============================================================
namespace {
const Color kPaperWhite(1.0f, 1.0f, 1.0f, 1.0f);          // 可编辑白区
const Color kPaperMargin(0.905f, 0.910f, 0.918f, 1.0f);    // 屏外余量（灰纸）
const Color kPaperGuide(0.18f, 0.49f, 0.96f, 0.85f);       // 可滚动方向基准线
} // namespace

void drawScrollContainerCanvas(RenderDevice* dev, const SandboxHandle& h,
                               const CanvasFrame& f, float alpha, float uiScale, float cornerRadius) {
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
    // 可视区白纸按容器自己的圆角画（与描边同一份半径）
    const Color paper(kPaperWhite.r, kPaperWhite.g, kPaperWhite.b, alpha);
    if (cornerRadius > 0.5f) drawRoundedRect(dev, visible, paper, cornerRadius);
    else                    drawRect(dev, visible, paper);
    // 基准线只画在有扩展的那一侧：下扩画容器下沿一条，右扩画容器右沿一条（扩展单向）
    const Color baseline(kPaperGuide.r, kPaperGuide.g, kPaperGuide.b, kPaperGuide.a * alpha);
    const float thickness = std::max(1.0f, 1.4f * uiScale);
    if (f.extensionH > 0.0f) {
        wiStrokeSeg(dev, Vec2(visible.pos.x, visible.pos.y + visible.size.y),
                    Vec2(visible.pos.x + visible.size.x, visible.pos.y + visible.size.y),
                    thickness, baseline);
    }
    if (f.extensionW > 0.0f) {
        wiStrokeSeg(dev, Vec2(visible.pos.x + visible.size.x, visible.pos.y),
                    Vec2(visible.pos.x + visible.size.x, visible.pos.y + visible.size.y),
                    thickness, baseline);
    }
}

// ============================================================
// 四、子级解算（容器内 = 相对容器中心的等比口径）
// ============================================================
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

// ============================================================
// 五、真实滚动条：几何 + 绘制（发布命中矩形）
// ============================================================
namespace {
// 滑块最小长（逻辑像素，乘 scale）——与 RegionSystem 同一口径
constexpr float kBarThumbMin = 10.0f;
constexpr float kBarHorizThick = 3.5f;   // 横向轨道厚（逻辑像素；与 RegionSystem 横向主轴同口径）
constexpr float kBarHorizPad   = 1.0f;

struct BarGeom {
    bool vBar = false, hBar = false;
    Rect vTrack, vThumb, hTrack, hThumb;
    float rad = 2.0f;
};

BarGeom scrollBarGeomOf(const WiScrollGeo& g, const Rect& boxScr, float radiusPx) {
    BarGeom B;
    const float s = std::max(0.01f, g_uiCtx.scale);
    const tpl::scrollbar::Geom gm = tpl::scrollbar::geomOf(g_uiCtx.scrollbarStyle);
    const float barT = std::max(2.0f, gm.trackW * s);
    const float pad  = std::max(1.0f, gm.pad * s);
    const float hThick = std::max(2.0f, kBarHorizThick * s);
    const float hPad   = kBarHorizPad * s;
    const float inset = std::min(radiusPx * 0.35f, std::min(boxScr.size.x, boxScr.size.y) * 0.2f);
    // 方向：0 竖条 / 1 横条 / 2 两条都画
    B.vBar = (g.dir == 0 || g.dir == 2);
    B.hBar = (g.dir == 1 || g.dir == 2);
    const float laneH = B.hBar ? (hThick + hPad * 2.0f) : 0.0f;   // 竖条给底条让路
    // 比例 = 视口 / 内容（内容放不下才有偏移；放得下 = 滑块占满整条轨道）
    const float vLen = std::max(1.0f, g.box.size.y);
    const float hLen = std::max(1.0f, g.box.size.x);
    const float vRatio = std::min(1.0f, vLen / std::max(1.0f, g.content.size.y));
    const float hRatio = std::min(1.0f, hLen / std::max(1.0f, g.content.size.x));
    if (B.vBar) {
        const float x = boxScr.pos.x + boxScr.size.x - barT - pad - inset;
        const float top = boxScr.pos.y + pad + inset;
        const float hgt = std::max(barT * 1.6f, boxScr.size.y - (pad + inset) * 2.0f - laneH);
        B.vTrack = Rect(Vec2(x, top), Vec2(barT, hgt));
        const float th = std::min(B.vTrack.size.y, std::max(kBarThumbMin * s, B.vTrack.size.y * vRatio));
        const float pos = (g.maxOy > 1e-3f) ? std::min(1.0f, std::max(0.0f, g.oy / g.maxOy)) : 0.0f;
        B.vThumb = Rect(Vec2(B.vTrack.pos.x, B.vTrack.pos.y + (B.vTrack.size.y - th) * pos),
                        Vec2(barT, th));
        B.rad = barT * 0.5f;
    }
    if (B.hBar) {
        const float x0 = boxScr.pos.x + hPad + inset;
        const float wid = std::max(hThick * 1.6f, boxScr.size.x - (hPad + inset) * 2.0f);
        const float y = boxScr.pos.y + boxScr.size.y - hThick - hPad - inset;
        B.hTrack = Rect(Vec2(x0, y), Vec2(wid, hThick));
        const float tw = std::min(B.hTrack.size.x, std::max(kBarThumbMin * s, B.hTrack.size.x * hRatio));
        const float pos = (g.maxOx > 1e-3f) ? std::min(1.0f, std::max(0.0f, g.ox / g.maxOx)) : 0.0f;
        B.hThumb = Rect(Vec2(B.hTrack.pos.x + (B.hTrack.size.x - tw) * pos, y),
                        Vec2(tw, hThick));
        B.rad = hThick * 0.5f;
    }
    return B;
}
} // namespace

void wiScrollDrawBar(RenderDevice* dev, const State::WILayer& L, const WiScrollGeo& g,
                     const SandboxHandle& h, float alpha, bool active) {
    if (!dev || !h.valid) return;
    // 先发一份空几何：本帧不画（隐藏 / 没渲染）时命中侧拿不到上一帧的旧矩形
    {
        wctl::ScrollBarHit empty;
        empty.ownerId = g.id;
        wctl::scrollboxBarPublish(empty);
    }
    const int barStyle = (int)L.ctlParams.num(wctl::P_SB_BAR, 0.0f);
    if (barStyle == 4) return;                        // 隐藏：一条都不画
    // 画面位置取容器**当前**的 res（已滚 / 已被外层滚轮容器偏移或沙盘画面平移挪过），
    //   不能用 g.box（那是算内容时记的「未滚」位置）—— 否则嵌套容器 / 沙盘里的条不跟着画面走。
    Vec2 wc(g.box.pos.x + g.box.size.x * 0.5f, g.box.pos.y + g.box.size.y * 0.5f);
    Vec2 wsz = g.box.size;
    if (L.res.ok && L.res.w > 2.0f && L.res.h > 2.0f) {
        wc = Vec2(L.res.cx, L.res.cy);
        wsz = Vec2(L.res.w, L.res.h);
    }
    const Rect boxScr = g_sandboxes.worldToScreenRect(h, wc, wsz);
    if (boxScr.size.x < 4.0f || boxScr.size.y < 4.0f) return;
    const float radiusPx = wctl::scrollboxCornerRadius(boxScr,
        (int)L.ctlParams.num(wctl::P_ROUND_MODE, 0.0f),
        L.ctlParams.num(wctl::P_ROUND, 0.0f), wiLayerScaleNow(L));
    const BarGeom B = scrollBarGeomOf(g, boxScr, radiusPx);
    const ThemeColors& c = currentColors();
    const Color trackCol(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 70.0f / 255.0f * alpha);
    // 拖拽中 → 主题强调色（与运行时 RegionSystem 的 hover/drag 态同观感）
    const Color thumbCol = active
        ? Color(c.accent.r, c.accent.g, c.accent.b, 205.0f / 255.0f * alpha)
        : Color(c.tabText.r, c.tabText.g, c.tabText.b, 150.0f / 255.0f * alpha);
    if (B.vBar) {
        drawRoundedRect(dev, B.vTrack, trackCol, B.rad);
        drawRoundedRect(dev, B.vThumb, thumbCol, B.rad);
    }
    if (B.hBar) {
        drawRoundedRect(dev, B.hTrack, trackCol, B.rad);
        drawRoundedRect(dev, B.hThumb, thumbCol, B.rad);
    }
    wctl::ScrollBarHit hit;
    hit.ownerId = g.id;
    hit.vBar = B.vBar; hit.vTrack = B.vTrack; hit.vThumb = B.vThumb;
    hit.hBar = B.hBar; hit.hTrack = B.hTrack; hit.hThumb = B.hThumb;
    wctl::scrollboxBarPublish(hit);
}

// ============================================================
// 六、滚动条交互：按下（命中）/ 拖动（改模拟偏移）/ 松手
// ============================================================
// 命中几何读绘制发布的那一份（wctl::scrollboxBarLast），不重算。
// 触摸友好（2026-12-25：用户报「触摸不能精确调节」）：
//   · 抓取热区比轨道本身宽（横/纵各 ±12×scale，粗条 4px 手指/鼠标也好抓）；
//   · 纵向落在滑块范围内（±3px 容差）→ 抓滑块（记住抓点偏移，按下不跳，之后 1:1 跟手）；
//   · 落在轨道其他位置 → 滑块中心跳到按下点（点击定位），然后照常跟手拖。
// 拖动 = 改 WiScrollSim 的偏移 → wiLayoutResolve → wiScrollSync 把后代 res 平移（内容真的滚）。
bool wiScrollBarPress(State& st, WindowInstance& win, const Vec2& m) {
    (void)win;
    const float s = std::max(0.01f, g_uiCtx.scale);
    const float slopLoosen = 12.0f * s;          // 热区放宽（粗条 4px，手指/鼠标都要好抓）
    const float thumbSlop  = 3.0f * s;           // 抓滑块时上下多给一点余量，避免擦边变「点轨道跳动」
    const int rootId = wiEditRootId(st);
    for (const WiScrollGeo& g : st.wiScrollGeos) {
        const State::WILayer* C = sbFind(st, g.id);
        if (!C || !C->visible || !C->res.ok) continue;
        // 作用域：进入滚轮容器内部 = 只拖当前容器；进入别的容器 = 只拖它里面的滚动容器的条
        if (rootId >= 0) { if (g.id != rootId && !sbDescendantOf(st, *C, rootId)) continue; }
        else if (!wiEditRenderable(st, *C)) continue;
        wctl::ScrollBarHit hit;
        if (!wctl::scrollboxBarLast(g.id, hit)) continue;
        if (hit.vBar && hit.vTrack.size.y > 0.0f) {
            const Rect zone(Vec2(hit.vTrack.pos.x - slopLoosen, hit.vTrack.pos.y - slopLoosen),
                            Vec2(hit.vTrack.size.x + slopLoosen * 2.0f, hit.vTrack.size.y + slopLoosen * 2.0f));
            if (zone.contains(m)) {
                const float th = hit.vThumb.size.y;
                const bool onThumb = (m.y >= hit.vThumb.pos.y - thumbSlop &&
                                      m.y <= hit.vThumb.pos.y + th + thumbSlop);
                st.wiSbDrag = 1;
                st.wiSbOwnerId = g.id;
                st.wiSbGrab = onThumb
                    ? std::min(th, std::max(0.0f, m.y - hit.vThumb.pos.y))   // 抓滑块：按下不跳
                    : th * 0.5f;                                              // 点轨道：滑块中心到按下点
                st.wiSbTrack = hit.vTrack;
                st.wiSbThumbSz = hit.vThumb.size;
                return true;
            }
        }
        if (hit.hBar && hit.hTrack.size.x > 0.0f) {
            const Rect zone(Vec2(hit.hTrack.pos.x - slopLoosen, hit.hTrack.pos.y - slopLoosen),
                            Vec2(hit.hTrack.size.x + slopLoosen * 2.0f, hit.hTrack.size.y + slopLoosen * 2.0f));
            if (zone.contains(m)) {
                const float tw = hit.hThumb.size.x;
                const bool onThumb = (m.x >= hit.hThumb.pos.x - thumbSlop &&
                                      m.x <= hit.hThumb.pos.x + tw + thumbSlop);
                st.wiSbDrag = 2;
                st.wiSbOwnerId = g.id;
                st.wiSbGrab = onThumb
                    ? std::min(tw, std::max(0.0f, m.x - hit.hThumb.pos.x))
                    : tw * 0.5f;
                st.wiSbTrack = hit.hTrack;
                st.wiSbThumbSz = hit.hThumb.size;
                return true;
            }
        }
    }
    return false;
}

bool wiScrollBarDrag(State& st, WindowInstance& win, const Vec2& m) {
    (void)win;
    if (st.wiSbDrag == 0) return false;
    const WiScrollGeo* g = wiScrollGeoOf(st, st.wiSbOwnerId);
    if (!g) { wiScrollBarRelease(st); return false; }
    WiScrollSim* sim = sbSimOf(st, st.wiSbOwnerId);
    if (!sim) return true;
    if (st.wiSbDrag == 1) {
        const float travel = std::max(1.0f, st.wiSbTrack.size.y - st.wiSbThumbSz.y);
        float t = (m.y - st.wiSbGrab - st.wiSbTrack.pos.y) / travel;
        t = std::min(1.0f, std::max(0.0f, t));
        sim->oy = t * g->maxOy;
    } else {
        const float travel = std::max(1.0f, st.wiSbTrack.size.x - st.wiSbThumbSz.x);
        float t = (m.x - st.wiSbGrab - st.wiSbTrack.pos.x) / travel;
        t = std::min(1.0f, std::max(0.0f, t));
        sim->ox = t * g->maxOx;
    }
    wiLayoutResolve(st);       // 立刻重算：wiScrollSync 把新偏移施加到后代 res（内容跟着滚）
    return true;
}

void wiScrollBarRelease(State& st) {
    st.wiSbDrag = 0;
    st.wiSbOwnerId = -1;
}

} // namespace ui::modpage