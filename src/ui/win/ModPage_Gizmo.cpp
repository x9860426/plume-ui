// ModPage_Gizmo.cpp：编辑手势的几何与落地——四角/八手柄/组框、Giz 条与放置条矩形、
//   拖动开始（wiGizBegin / wiDivSeamBegin）、复制删除、进/出容器、安全区与合成辅助线。
#include "WinHandlers_ModPage.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "EditCanvases.h"
#include <cstdio>       // std::snprintf（取景框档名标签）
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace modpage {

// 四角世界坐标（按世界角度绕中心旋转），顺序 左上/右上/右下/左下
void wiLayerCornersW(const State::WILayer& L, Vec2 q[4]) {
    const float a = wiLayerAngW(L) * kPi / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    const Vec2 c = wiLayerCtr(L);
    const Vec2 sz = wiLayerSizeNow(L);            // 当前画幅下的世界尺寸（不是设计像素）
    const float hw = sz.x * 0.5f, hh = sz.y * 0.5f;
    const Vec2 loc[4] = { Vec2(-hw, -hh), Vec2(hw, -hh), Vec2(hw, hh), Vec2(-hw, hh) };
    for (int i = 0; i < 4; i++) {
        q[i] = Vec2(c.x + loc[i].x * ca - loc[i].y * sa,
                    c.y + loc[i].x * sa + loc[i].y * ca);
    }
}

// 手柄方向表：0..3 四角，4..7 四边中点（上/右/下/左）
void wiGizDir(int i, float& fx, float& fy) {
    static const float d[8][2] = { {-1,-1},{1,-1},{1,1},{-1,1},{0,-1},{1,0},{0,1},{-1,0} };
    fx = d[i & 7][0];
    fy = d[i & 7][1];
}

// 八个手柄的世界坐标
void wiGizHandlesW(const State::WILayer& L, Vec2 out[8]) {
    const float a = wiLayerAngW(L) * kPi / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    const Vec2 c = wiLayerCtr(L);
    const Vec2 sz = wiLayerSizeNow(L);
    for (int i = 0; i < 8; i++) {
        float fx = 0.0f, fy = 0.0f;
        wiGizDir(i, fx, fy);
        const float lx = fx * sz.x * 0.5f, ly = fy * sz.y * 0.5f;
        out[i] = Vec2(c.x + lx * ca - ly * sa, c.y + lx * sa + ly * ca);
    }
}

// 多选整组外框：2 块及以上选中时，取所有可见成员的世界包围盒（含各自旋转角，再用 AABB 包住）。
// 组框不带旋转：集体缩放/旋转都以这块 AABB 为基准，转完下一帧重算，视觉上始终贴住整组。
bool wiGroupFrameGet(const State& st, Vec2& mn, Vec2& mx) {
    if (!st.wiMulti || st.wiMultiIds.size() < 2) return false;
    bool any = false;
    for (const State::WILayer& L : st.wiLayers) {
        if (!L.visible) continue;
        if (!wiEditIsMulti(st, L.id)) continue;
        if (!wiEditInScope(st, L, false)) continue;      // 作用域外的块不算进组（与命中口径一致）
        Vec2 q[4];
        wiLayerCornersW(L, q);
        for (int i = 0; i < 4; i++) {
            if (!any) { mn = mx = q[i]; any = true; }
            else {
                mn.x = std::min(mn.x, q[i].x); mn.y = std::min(mn.y, q[i].y);
                mx.x = std::max(mx.x, q[i].x); mx.y = std::max(mx.y, q[i].y);
            }
        }
    }
    return any;
}

// 组外框的 8 个手柄（AABB 四角 + 四边中点，顺序与 wiGizDir 一致）
void wiGroupHandlesW(const Vec2& mn, const Vec2& mx, Vec2 out[8]) {
    const Vec2 c((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
    const float hw = (mx.x - mn.x) * 0.5f, hh = (mx.y - mn.y) * 0.5f;
    for (int i = 0; i < 8; i++) {
        float fx = 0.0f, fy = 0.0f;
        wiGizDir(i, fx, fy);
        out[i] = Vec2(c.x + fx * hw, c.y + fy * hh);
    }
}

// 组旋转柄：组框上边中点，屏幕空间再往上 30*scale 像素（与缩放手柄拉开距离，别抢热区）
Vec2 wiGroupRotScreen(const SandboxHandle& h, const Vec2& mn, const Vec2& mx, float sc) {
    const Vec2 top = g_sandboxes.worldToScreen(h, Vec2((mn.x + mx.x) * 0.5f, mn.y));
    return Vec2(top.x, top.y - 30.0f * sc);
}

// 画板沙盘的运行时句柄（渲染期用 begin 的，命中/拖拽期从系统状态重建）
SandboxHandle wiEditHandle(const WindowInstance& win) {
    SandboxHandle h;
    if (const SandboxState* sb = g_sandboxes.find(win.id, kWIEditRegionId)) {
        h.valid    = true;
        h.viewRect = sb->viewRect;
        h.zoom     = sb->zoom;
        h.pan      = sb->pan;
        h.worldW   = sb->worldW;
        h.worldH   = sb->worldH;
    }
    return h;
}

// 任意四边形填充（贴图/纯色共用；旋转后的框线、占位块都走它）
void wiFillQuad(RenderDevice* dev, const Vec2 q[4], const Color& col,
                       uint32_t tex) {
    Vertex v[4] = {
        { q[0], Vec2(0, 0), col }, { q[1], Vec2(1, 0), col },
        { q[2], Vec2(1, 1), col }, { q[3], Vec2(0, 1), col },
    };
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, tex, tex != 0);
}

// 正多边形/三角形填充（矢量图形用）：中心 + n 圈点做三角扇
// 顶点先按单位圆取，再把包围盒归一化到 ±1 后乘元素框半宽高 —— 图形正好铺满元素框，
// 三角形是尖朝上 + 底边贴底的三顶点，三角形/多边形都能被拉伸成任意宽高比
// （rx/ry = 元素框半宽高，ang = 元素旋转角，startDeg = 首个顶点的角度，-90 = 尖朝上）


// 元素颜色单源：有主题色令牌（tintRole>0）就到系统现查 55 色项表，
// 否则用裸色 tint。所有「拿元素颜色去画」的地方都过这里，
// 这样主题一换元素立刻跟着变，不会把当时解析出的色值拷死在元素里。
Color wiLayerTint(const State::WILayer& L, float ea) {
    Color c = (L.tintRole > 0) ? ColorItemValue(L.tintRole - 1) : L.tint;
    c.a = ea;
    return c;
}

// 任意方向线段（厚度 = 屏幕像素）：旋转后的蓝框靠它画
// 一律走系统 SDF 线段（ui::drawLine）——软边抗锯齿、平端点，与其它 SDF 图元同一口径；
// 不再自拼四边形（顶点四边形边缘是硬阶梯，选中蓝框/辅助线会露出锯齿）。
void wiStrokeSeg(RenderDevice* dev, const Vec2& a, const Vec2& b,
                        float thick, const Color& col) {
    if (!dev || thick <= 0.0f) return;
    drawLine(dev, a.x, a.y, b.x, b.y, thick, col);
}

// 一点到线段的距离（手柄命中用）

// 调节模式按钮条的外观表：图标一律 PNG（禁止代码画的十字/箭头），文字在右
//   ico 用老路径写就行 —— ImageSystem 读不到会按文件名在 assets/images 里兜底
const WIGizBtnDef* wiGizBtnDefs() {
    static const WIGizBtnDef kDefs[8] = {
        { UI_ICON("copy.png"),   u8"复制" },
        { UI_ICON("delete.png"), u8"删除" },
        { UI_ICON("edit.png"),   u8"编辑" },
        { UI_ICON("multi.png"),  u8"多选" },
        { UI_ICON("move.png"),   u8"移动" },
        { UI_ICON("rotate.png"), u8"旋转" },
        { UI_ICON("indent_in.png"), u8"进入" },  // 进容器内部精确编辑
        { UI_ICON("锁.png"), u8"锁" },           // 只有沙盘有：开 = 拖本体正常移动沙盘；关 = 拖本体移沙盘里面画面
    };
    return kDefs;
}

// 统一 PNG 图标绘制（工具栏 / 按钮条 / 属性面板共用一个口径）：
// 按 alpha 实测墨迹占比反折算，让「图形可见边长」恒定占 box 的 target，
// 不随图包留白变化而忽大忽小；也不许超 box。
void wiDrawIconPng(RenderDevice* dev, const char* png, const Rect& box,
                          float alpha, const Color& tint, float target) {
    if (!dev || !png || !png[0] || box.size.x < 1.0f) return;
    const ImageTex& tex = g_images.load(dev, png, (int)(box.size.x * 3.0f));
    if (!tex.ok()) return;
    float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
    float frac = 0.88f;
    if (g_images.probeAlphaBox(png, x0, y0, x1, y1)) {
        const float f = std::max(x1 - x0, y1 - y0);
        if (f > 0.05f) frac = f;
    }
    const float lim  = std::min(box.size.x, box.size.y);
    const float side = std::min(lim * target / frac, lim);
    const Rect dst(Vec2(box.pos.x + (box.size.x - side) * 0.5f,
                        box.pos.y + (box.size.y - side) * 0.5f), Vec2(side, side));
    g_images.draw(dev, tex, dst, alpha, tint);
}

// 调节模式的按钮条（屏幕坐标，跟着元素包围盒居中）：
//   上面一排 4 枚：复制 / 删除 / 编辑 / 多选
//   下面一排 2 枚：移动 / 旋转
// 两排**一律夹进沙盘视口**（2026-11-27 用户报「按钮跑到窗口外」）：
//   视口外会被 scissor 裁掉，画了也点不到 —— 元素贴顶/贴底/贴边时必须翻到另一边，
//   实在放不下就贴视口边。渲染与命中共用这一份矩形（单源）。
// 按钮条的锚块：多选 ≥2 = 组（返回 -1，锚框另走组外框）；否则主选中块；
// 主选中被清掉（点空白）但多选还开着 → 退到多选里第一块，条子不跟着消失。
int wiBarAnchorIdx(const State& st) {
    if (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size() &&
        st.wiLayers[(size_t)st.wiGizSel].visible)
        return st.wiGizSel;
    for (int id : st.wiMultiIds) {
        for (int i = 0; i < (int)st.wiLayers.size(); i++)
            if (st.wiLayers[(size_t)i].id == id && st.wiLayers[(size_t)i].visible) return i;
    }
    return -1;
}

// 按钮条锚框（世界 AABB）：多选 ≥2 = 整组外框；否则 = 锚块自己的包围盒
bool wiBarAnchorBox(const State& st, Vec2& mn, Vec2& mx) {
    if (st.wiMulti && st.wiMultiIds.size() >= 2 && wiGroupFrameGet(st, mn, mx)) return true;
    const int idx = wiBarAnchorIdx(st);
    if (idx < 0) return false;
    Vec2 q[4];
    wiLayerCornersW(st.wiLayers[(size_t)idx], q);
    mn = mx = q[0];
    for (int i = 1; i < 4; i++) {
        mn.x = std::min(mn.x, q[i].x); mn.y = std::min(mn.y, q[i].y);
        mx.x = std::max(mx.x, q[i].x); mx.y = std::max(mx.y, q[i].y);
    }
    return true;
}

// 按钮条几何的真身：给世界 AABB，出 8 个按钮矩形（渲染与命中共用这一份）。
//   withLock=true（选中的是沙盘）：下排 4 枚 移动 · 锁 · 旋转 · 进入（锁挨着移动）；其它元素下排 3 枚，out[7] 给零矩形。
void wiGizBarRectsBox(const SandboxHandle& h, Vec2 wmn, Vec2 wmx, float s, Rect out[8], bool withLock) {
    constexpr float kGizBarTopSafe = 58.0f;   // 顶部工具按钮带高（×scale）：调节条从这里往下让
    const Vec2 pmin = g_sandboxes.worldToScreen(h, Vec2(wmn.x, wmn.y));
    const Vec2 pmax = g_sandboxes.worldToScreen(h, Vec2(wmx.x, wmx.y));
    const float bw = 70.0f * s, bh = 28.0f * s, gap = 6.0f * s;
    const float cx = (pmin.x + pmax.x) * 0.5f;
    const float topW = bw * 4.0f + gap * 3.0f;   // 上排总宽
    const int   botN = withLock ? 4 : 3;         // 下排枚数（沙盘多一枚「锁」）
    const float botW = bw * (float)botN + gap * (float)(botN - 1);   // 下排总宽

    // 视口（屏幕绝对）与可用区间：按钮整块必须落在里面
    const Rect vf = h.viewRect;
    const float mg   = 4.0f * s;                 // 与视口边的留白
    const float vTop = vf.pos.y + mg;
    const float vBot = vf.pos.y + vf.size.y - mg - bh;
    const float vL   = vf.pos.x + mg;
    const float vR   = vf.pos.x + vf.size.x - mg;
    // 顶部工具按钮带（返回/设置/撤销…）：调节条不许压上去，否则看着像「压住工具栏」
    const float vSafe = vf.pos.y + kGizBarTopSafe * s;

    // 上排：首选元素上方；上方被工具带占住或放不下 → 翻到元素下方；再夹进视口
    float ty = pmin.y - 10.0f * s - bh;
    if (ty < vSafe) ty = pmax.y + 10.0f * s;
    if (ty > vBot) ty = vBot;
    if (ty < vTop) ty = vTop;

    // 下排：首选元素下方；下方放不下 → 翻到上方；再夹进视口
    float by = pmax.y + 10.0f * s;
    if (by > vBot) by = pmin.y - 10.0f * s - bh;
    if (by > vBot) by = vBot;
    if (by < vTop) by = vTop;

    // 两排不相压：下排贴着上排下方；若因此出视口，就反过来把上排抬到下排上方
    if (by < ty + bh + gap) {
        by = ty + bh + gap;
        if (by > vBot) {
            by = vBot;
            ty = std::max(vTop, by - bh - gap);
        }
    }

    // 横向：整排居中于元素；贴左右边时整体平移进视口（视口比排宽还窄则贴左）
    auto clampX = [&](float x0, float w) {
        if (vR - w < vL) return vL;
        return std::min(std::max(x0, vL), vR - w);
    };
    const float tx = clampX(cx - topW * 0.5f, topW);
    const float bx = clampX(cx - botW * 0.5f, botW);

    for (int i = 0; i < 4; i++)
        out[i] = Rect(Vec2(tx + (float)i * (bw + gap), ty), Vec2(bw, bh));
    // 下排：沙盘 = 移动(4) · 锁(7) · 旋转(5) · 进入(6)；其它元素 = 移动(4) · 旋转(5) · 进入(6)
    static const int kBotOrder[4] = { 4, 7, 5, 6 };
    for (int k = 0; k < botN; k++) {
        const int idx = withLock ? kBotOrder[k]
                                 : (k == 0 ? 4 : (k == 1 ? 5 : 6));
        out[idx] = Rect(Vec2(bx + (float)k * (bw + gap), by), Vec2(bw, bh));
    }
    if (!withLock) out[7] = Rect(Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f));   // 不是沙盘：没有「锁」钮
}

void wiGizBarRects(const SandboxHandle& h, const State::WILayer& L, float s, Rect out[8]) {
    Vec2 q[4];
    wiLayerCornersW(L, q);
    Vec2 mn = q[0], mx = q[0];
    for (int i = 1; i < 4; i++) {
        mn.x = std::min(mn.x, q[i].x); mn.y = std::min(mn.y, q[i].y);
        mx.x = std::max(mx.x, q[i].x); mx.y = std::max(mx.y, q[i].y);
    }
    wiGizBarRectsBox(h, mn, mx, s, out, L.kind == 3 && L.tpl == wctl::CTL_SANDBOX);
}

// 待定放置按钮条（确定 / 取消）：两根，贴在根层下方；几何与 wiGizBarRects 同款约束
void wiPlaceBarRects(const SandboxHandle& h, const State::WILayer& L, float s, Rect out[2]) {
    Vec2 q[4];
    wiLayerCornersW(L, q);
    float minx = q[0].x, maxx = q[0].x, miny = q[0].y, maxy = q[0].y;
    for (int i = 1; i < 4; i++) {
        minx = std::min(minx, q[i].x);
        maxx = std::max(maxx, q[i].x);
        miny = std::min(miny, q[i].y);
        maxy = std::max(maxy, q[i].y);
    }
    const Vec2 pmin = g_sandboxes.worldToScreen(h, Vec2(minx, miny));
    const Vec2 pmax = g_sandboxes.worldToScreen(h, Vec2(maxx, maxy));
    const float bw = 92.0f * s, bh = 30.0f * s, gap = 8.0f * s;
    const float cx = (pmin.x + pmax.x) * 0.5f;
    const float totW = bw * 2.0f + gap;
    const Rect vf = h.viewRect;
    const float mg = 4.0f * s;
    const float vTop = vf.pos.y + mg;
    const float vBot = vf.pos.y + vf.size.y - mg - bh;
    const float vL = vf.pos.x + mg;
    const float vR = vf.pos.x + vf.size.x - mg;
    float by = pmax.y + 12.0f * s;                      // 首选下方
    if (by > vBot) by = pmin.y - 12.0f * s - bh;        // 下方放不下 → 上方
    if (by > vBot) by = vBot;
    if (by < vTop) by = vTop;
    float bx = cx - totW * 0.5f;
    if (vR - totW < vL) bx = vL;
    else bx = std::min(std::max(bx, vL), vR - totW);
    out[0] = Rect(Vec2(bx, by), Vec2(bw, bh));
    out[1] = Rect(Vec2(bx + bw + gap, by), Vec2(bw, bh));
}
int wiPlaceBarHit(const SandboxHandle& h, const State& st, const Vec2& m) {
    if (!st.wiPlacePending) return -1;
    if (st.wiPlaceRootIdx < 0 || st.wiPlaceRootIdx >= (int)st.wiLayers.size()) return -1;
    Rect bar[2];
    wiPlaceBarRects(h, st.wiLayers[(size_t)st.wiPlaceRootIdx], g_uiCtx.scale, bar);
    for (int i = 0; i < 2; i++) if (bar[i].contains(m)) return i;
    return -1;
}

// 屏幕点 → 世界（世界→屏幕的唯一实现反过来解）
Vec2 wiScreenToWorld(const SandboxHandle& h, const Vec2& m) {
    const float sc = h.zoom * g_uiCtx.scale;
    return Vec2((m.x - h.pan.x) / sc, (m.y - h.pan.y) / sc);
}

// 点是否落在元素框内：先反转到元素自身坐标再比半宽高（带旋转也准）
bool wiLayerHitWorld(const State::WILayer& L, const Vec2& w) {
    const float a = -wiLayerAngW(L) * kPi / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    const Vec2 c = wiLayerCtr(L);
    const Vec2 sz = wiLayerSizeNow(L);          // 命中与绘制同一份尺寸（缩放后依旧贴框）
    const Vec2 d(w.x - c.x, w.y - c.y);
    const Vec2 loc(d.x * ca - d.y * sa, d.x * sa + d.y * ca);
    return fabsf(loc.x) <= sz.x * 0.5f && fabsf(loc.y) <= sz.y * 0.5f;
}

// 进入拖拽：记下按下瞬间的元素快照（拖动期间都拿它算，避免累积漂移）
void wiGizBegin(State& st, const SandboxHandle& h, const Vec2& m,
                       int sel, int kind, int handle) {
    wiLayoutResolve(st);                       // 快照前先解算：res 里的参考框/比例必须是本帧的
    // 兜底：只有「进入内部编辑的根容器」本体锁死（移动/拉伸/旋转都不开放）；
    // 主页面的容器本体与普通元素一致，三种操作都放开（上一轮的旋转/手柄限制属过度收口，2026-11-29 撤销）。
    if (sel >= 0 && sel < (int)st.wiLayers.size()) {
        const State::WILayer& G = st.wiLayers[(size_t)sel];
        if (wiLayerIsContainer(G) && wiIsEditRoot(st, G.id)) {
            if (kind == 1 || kind == 2 || kind == 3)
                kind = 0;
        }
        // 容器一律禁止旋转（滚轮容器/沙盘/分割线/折叠，单源见下；用户口径 2026-12-25）
        if (kind == 3 && wiLayerNoRotate(st, G)) {
            st.tip = wiNoRotateTip(G);
            kind = 0;
        }
    }
    st.wiGizSel = sel;
    st.wiGiz  = kind;
    st.wiGizH = handle;
    st.wiLayerPick = sel;                      // 选的这张图给「当前调节中的这块」
    st.wiGizPress  = m;
    st.wiGizPressW = wiScreenToWorld(h, m);
    const State::WILayer& L = st.wiLayers[(size_t)sel];
    const Vec2 sz = wiLayerSizeNow(L);
    st.wiGizW   = sz.x;                         // 快照一律存当前画幅下的世界尺寸
    st.wiGizH_  = sz.y;
    {   // 快照存按下瞬间的 dx/dy（拖动期间按参考框比例反算，父子层级都同一套）
        st.wiGizDx  = L.dx;
        st.wiGizDy  = L.dy;
    }
    st.wiGizAng = L.ang;
    const Vec2 c = wiLayerCtr(L);
    st.wiGizCx = c.x;                       // 中心快照：拉伸/旋转都拿它当固定基准
    st.wiGizCy = c.y;
    st.wiGizA0 = 0.0f;
    {   // 旋转轴心快照（rotPivot 九点，默认中心）：转的时候这一点钉住不动
        const Vec2 pv = wiLayerPivotW(L);
        st.wiGizPvx = pv.x;
        st.wiGizPvy = pv.y;
        st.wiGizA0 = atan2f(st.wiGizPressW.y - pv.y, st.wiGizPressW.x - pv.x);
    }
    // 多选 + 按在「已选中」的那一块上 → 整组一起移动（不被父子跟随二次位移）
    st.wiGroupMove = false;
    st.wiGroupIds.clear();
    st.wiGroupBase.clear();
    if (kind == 1 && st.wiMulti) {
        bool member = false;
        for (int v : st.wiMultiIds) if (v == L.id) { member = true; break; }
        if (member) {
            for (int vid : st.wiMultiIds) {
                for (const State::WILayer& X : st.wiLayers) {
                    if (X.id != vid || !X.visible) continue;
                    st.wiGroupIds.push_back(X.id);
                    st.wiGroupBase.push_back(Vec2(X.dx, X.dy));
                    break;
                }
            }
            if (!st.wiGroupIds.empty()) st.wiGroupMove = true;
        }
    }
}

// 分割线（二分容器）拖缝命中：把世界鼠标点转到分割线自身坐标系，判「到缝的垂直距离」。
// 命中 → 进入 wiGiz=4（拖缝），返回 true；sel 不是分割线 / 没在缝上 → false。
bool wiDivSeamBegin(State& st, const SandboxHandle& h, const Vec2& m, int sel) {
    if (sel < 0 || sel >= (int)st.wiLayers.size()) return false;
    const State::WILayer& L = st.wiLayers[(size_t)sel];
    if (!wiIsSplitContainer(L)) return false;         // 只有分割线有缝
    wiLayoutResolve(st);                              // 命中前解算：拿本帧几何
    const Vec2 wp = wiScreenToWorld(h, m);
    const Vec2 c  = wiLayerCtr(L);
    const Vec2 sz = wiLayerSizeNow(L);
    const float a = wiLayerAngW(L) * kPi / 180.0f;
    const bool vertical = ((int)L.ctlParams.num(wctl::P_DIV_DIR, 0.0f) == 0); // 0 左右（竖线）
    const float ratio = std::min(0.95f, std::max(0.05f, L.splitRatio));
    // 世界点 → 分割线自身坐标（逆旋转）
    const float dx = wp.x - c.x, dy = wp.y - c.y;
    const float ca = cosf(a), sa = sinf(a);
    const float lx =  dx * ca + dy * sa;
    const float ly = -dx * sa + dy * ca;
    // 缝在自身坐标的偏移（与布局解算同一份：两片 = (整块-缝) 按比例分，缝落在两片之间）
    const float seam = wctl::kSplitSeamDesign * (sz.x / std::max(1.0f, L.w));
    const float off  = vertical ? ((sz.x - seam) * ratio + seam * 0.5f - sz.x * 0.5f)
                                : ((sz.y - seam) * ratio + seam * 0.5f - sz.y * 0.5f);
    const float dist = vertical ? fabsf(lx - off) : fabsf(ly - off);
    // 还要落在框内（跨轴方向别跑到分割线外面去）
    const bool inSpan = vertical ? (fabsf(ly) <= sz.y * 0.5f) : (fabsf(lx) <= sz.x * 0.5f);
    // 热区：缝宽一半（世界），至少 6 世界单位好抓
    const float thresh = std::max(6.0f, seam * 0.5f + 2.0f);
    if (!inSpan || dist > thresh) return false;
    st.wiGizSel = sel;
    st.wiGiz    = 4;                                   // 拖缝
    st.wiGizPress  = m;
    st.wiGizPressW = wp;
    st.wiLayerPick = sel;
    return true;
}

// 找块对应的层级行号（按 id；行顺序可能已被移动过，不能拿下标当对应）
int wiEditRowOf(const State& st, int id) {
    for (int i = 0; i < (int)st.layerDrop.rows.size(); i++)
        if (st.layerDrop.rows[(size_t)i].id == id) return i;
    return -1;
}

// 「删除」按钮：删行 → 每帧对齐把块摘掉（并进回收表，撤销删行能拿回来）
void wiEditDeleteSel(State& st) {
    wiDocUndoPush(st);                     // 删除前压一份（撤销能整块拿回来）
    if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) return;
    const int id  = st.wiLayers[(size_t)st.wiGizSel].id;
    const int row = wiEditRowOf(st, id);
    if (row >= 0) layerset::deleteRow(st.layerDrop, row);
    st.wiGizSel = -1;
    st.wiGiz = 0;
    for (size_t i = 0; i < st.wiMultiIds.size(); ) {
        if (st.wiMultiIds[i] == id) st.wiMultiIds.erase(st.wiMultiIds.begin() + i);
        else ++i;
    }
}

// 层级行「复制」：把这一行的整棵子树（元素 + 行）一起复制，插在子树后面。
// 元素归画板、行归层级面板 —— 这里是两边唯一的汇合点（面板只发请求）。
void wiEditCopyLayerRow(State& st, int row) {
    wiDocUndoPush(st);                     // 复制整块前压一份
    auto& rows = st.layerDrop.rows;
    if (row < 0 || row >= (int)rows.size()) return;
    const int d0 = rows[(size_t)row].depth;
    int end = row + 1;
    while (end < (int)rows.size() && rows[(size_t)end].depth > d0) end++;
    std::vector<layerset::Row> add;
    for (int i = row; i < end; i++) {
        const int oid = rows[(size_t)i].id;
        const State::WILayer* src = nullptr;
        for (const State::WILayer& X : st.wiLayers) if (X.id == oid) { src = &X; break; }
        if (!src) continue;
        State::WILayer C = *src;
        C.id = ++st.wiLayerSeq;                 // 新稳定 id，层级行按它找回这一块
        C.dx += 24.0f;                          // 错开一点，免得完全盖住原件
        C.dy += 24.0f;
        C.parentId = -1;                        // 父级由行的 depth 重新推导
        st.wiLayers.push_back(C);
        add.push_back(layerset::Row{ rows[(size_t)i].name + u8"_1",
                                     rows[(size_t)i].depth, C.id });
    }
    if (add.empty()) return;
    rows.insert(rows.begin() + end, add.begin(), add.end());
    auto grow = [&](std::vector<char>& v) {
        if ((int)v.size() != (int)rows.size()) v.resize(rows.size(), 0);
    };
    grow(st.layerDrop.collapsed);
    grow(st.layerDrop.hidden);                  // 复制的行默认可见（与元素 visible 一致）
    grow(st.layerDrop.checked);
}

// 「复制」按钮：同图同尺寸复制一块，往右下错开一点，层级加一行
void wiEditDuplicateSel(State& st) {
    wiDocUndoPush(st);                     // 复制前压一份
    if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) return;
    State::WILayer L = st.wiLayers[(size_t)st.wiGizSel];
    L.id = ++st.wiLayerSeq;
    L.name += u8"_1";
    L.dx += 24.0f;
    L.dy += 24.0f;
    st.wiLayers.push_back(L);
    st.wiGizSel = (int)st.wiLayers.size() - 1;
    st.wiGiz = 0;
    layerset::addRow(st.layerDrop, L.name, 0, L.id);
}

// ============================================================
// 沙盘画幅（「沙盘设置」窗：红线 关闭/十字/井字 + 比例 六档）
//   设置值挂在 modpage::State（一扇窗一个 State），本段只做「档 → 几何」的换算，
//   白板尺寸/红线绘制/设置窗文案三处都读这里，禁止各写一遍。
// ============================================================
const char* wiSbGuideName(int i) {
    static const char* const kNames[kSbGuideN] = { u8"关闭", u8"十字", u8"3×3", u8"5×5" };
    return kNames[(i >= 0 && i < kSbGuideN) ? i : 0];
}

const char* wiSbGuideTopName(int i) {
    static const char* const kNames[kSbGuideTopN] = { u8"最后面", u8"最前面" };
    return kNames[(i >= 0 && i < kSbGuideTopN) ? i : 0];
}


// 16:9 安全区（绿线）：画布不是 16:9 时，标出**最大的 16:9 区域**——这片里摆的东西
// 在任何比例的窗口里都 100% 不会被裁/不会被贴边重排挤到画布外（等比留白就是按它缩的）。
// 画布本身是 16:9（差 <0.5%）就不画，免得看着多一条线。
void wiDrawSafeRatio(RenderDevice* dev, const Rect& art, float alpha, float scale) {
    if (!dev || art.size.x < 8.0f || art.size.y < 8.0f) return;
    const float k = std::min(art.size.x / kWIEditArtW, art.size.y / kWIEditArtH);
    const float sw = kWIEditArtW * k, sh = kWIEditArtH * k;
    if (std::fabs(art.size.x - sw) < 2.0f && std::fabs(art.size.y - sh) < 2.0f) return;  // 本来就是 16:9
    const Vec2 c(art.pos.x + art.size.x * 0.5f, art.pos.y + art.size.y * 0.5f);
    const Rect safe(Vec2(c.x - sw * 0.5f, c.y - sh * 0.5f), Vec2(sw, sh));
    const Color green(0.24f, 0.86f, 0.45f, 0.90f * alpha);
    const float lw = std::max(1.0f, 1.5f * scale);
    // 四条边（AA 细线）
    fillRectAA(dev, Rect(Vec2(safe.pos.x, safe.pos.y), Vec2(safe.size.x, lw)), green);
    fillRectAA(dev, Rect(Vec2(safe.pos.x, safe.pos.y + safe.size.y - lw), Vec2(safe.size.x, lw)), green);
    fillRectAA(dev, Rect(Vec2(safe.pos.x, safe.pos.y), Vec2(lw, safe.size.y)), green);
    fillRectAA(dev, Rect(Vec2(safe.pos.x + safe.size.x - lw, safe.pos.y), Vec2(lw, safe.size.y)), green);
    // 左上角一句说明（缩到线框里放得下才画）
    const Rect tag(Vec2(safe.pos.x + 6.0f * scale, safe.pos.y + 2.0f * scale),
                   Vec2(std::max(1.0f, safe.size.x - 12.0f * scale), 16.0f * scale));
    if (tag.size.y > 4.0f && safe.size.x > 120.0f * scale)
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, u8"16:9 安全区", tag,
                             Color(0.24f, 0.86f, 0.45f, 0.85f * alpha), 13.0f * scale, 0);
}

// 沙盘辅助线：全在画布矩形内画（平移/缩放时与画布同进同退）
//   十字 = 两条中线；3×3 = 1/3、2/3（构图三分，也是 3×3 绑定格的分位）；
//   5×5 = 1/5..4/5（与 5×5 绑定格同一套分位，贴 25%/75% 对位用）
void wiDrawComposeGuides(RenderDevice* dev, const Rect& art, int guide,
                         float alpha, float scale) {
    if (guide <= 0 || art.size.x < 4.0f || art.size.y < 4.0f) return;   // 0 = 关闭
    const Color red(kWIEditRedR, kWIEditRedG, kWIEditRedB, alpha);
    const float lw = kWIEditCrossW * scale;
    const float x0 = art.pos.x, y0 = art.pos.y;
    const float w = art.size.x, h = art.size.y;
    if (guide == 1) {
        const float cx = x0 + w * 0.5f, cy = y0 + h * 0.5f;
        fillRectAA(dev, Rect(Vec2(x0, cy - lw * 0.5f), Vec2(w, lw)), red);
        fillRectAA(dev, Rect(Vec2(cx - lw * 0.5f, y0), Vec2(lw, h)), red);
        return;
    }
    const int parts = (guide == 3) ? 5 : 3;     // 3×3 三分 / 5×5 五等分；只画内线，不画边框
    for (int i = 1; i < parts; i++) {
        const float y = y0 + h * (float)i / (float)parts;
        const float x = x0 + w * (float)i / (float)parts;
        fillRectAA(dev, Rect(Vec2(x0, y - lw * 0.5f), Vec2(w, lw)), red);
        fillRectAA(dev, Rect(Vec2(x - lw * 0.5f, y0), Vec2(lw, h)), red);
    }
}

// ============================================================
// 滚轮容器「内嵌编辑」上下文（用户口径 2026-11-29）
//   选中容器 → 按【进入】→ 沙盘画幅变成这一块容器，只在它里面精确摆 UI；
//   左上【返回】= 退一层（再退才回卡片列表），进入/退出都把容器重新铺满视口。
//   元素仍只有一份 wiLayers，父子关系就是 parentId —— 不存在「预览坐标」和「真实坐标」两套。
// ============================================================
int wiEditRootId(const State& st) {
    for (int i = (int)st.wiEditRoots.size() - 1; i >= 0; i--) {
        const int id = st.wiEditRoots[(size_t)i];
        for (const State::WILayer& L : st.wiLayers) if (L.id == id) return id;
    }
    return -1;
}

// 祖先链上有没有“尚未进入”的容器：主页面点不到它的后代；必须先【进入】那一层。
// 例外：分割线 / 折叠框架是「透明」容器（不可进入），它们的子级在主页面就能直接
// 选中/编辑（位置尺寸仍由它们接管）——「像分割一样，外围编辑框架、内编辑子折叠」。
static bool wiLockedByAncestorContainer(const State& st, const State::WILayer& L) {
    int pid = L.parentId;
    for (int guard = 0; pid >= 0 && guard < 32; guard++) {
        const State::WILayer* P = nullptr;
        for (const State::WILayer& X : st.wiLayers) if (X.id == pid) { P = &X; break; }
        if (!P) break;
        if (wiLayerIsContainer(*P) && !wiIsSplitContainer(*P) &&
            !wiIsFoldFrameContainer(*P) && !wiIsEditRoot(st, P->id)) return true;
        int next = P->parentId;
        if (next == pid) break;
        pid = next;
    }
    return false;
}

// 该元素在不在当前作用域：没进容器 = 全画板；进了 = 当前容器本身 + 它的全部后代
bool wiEditInScope(const State& st, const State::WILayer& L, bool includeRoot) {
    const int root = wiEditRootId(st);
    if (root < 0) return !wiLockedByAncestorContainer(st, L);
    if (L.id == root) return includeRoot;
    // 已进入某层后，再遇到未进入的嵌套容器，它的后代同样锁在里面。
    if (wiLockedByAncestorContainer(st, L)) return false;
    int pid = L.parentId;
    for (int guard = 0; pid >= 0 && guard < 32; guard++) {
        if (pid == root) return true;
        int next = -1;
        for (const State::WILayer& X : st.wiLayers) if (X.id == pid) { next = X.parentId; break; }
        if (next == pid) break;
        pid = next;
    }
    return false;
}

// 渲染口径与命中口径分开（用户口径 2026-11-29：锁定后代「还显示，但主编辑层级无法选中」）：
//   命中 / 选中 / 多选 / 层级行 = 只认 wiEditInScope，作用域外一律不响应；
//   主画板渲染：主页面（root < 0）下未进入容器的后代照样原样画出，超出祖先容器由裁剪框切掉，
//   看得见、点不中；进入容器内部后只画当前作用域，
//   但**当前根里面的嵌套容器后代照样显示、点不中**（用户口径 2026-12-25：只能编辑一层，
//   嵌套的滚轮容器要把里面的 UI 画出来 —— 以前整棵不画，进去后嵌套容器是空的）。
bool wiEditRenderable(const State& st, const State::WILayer& L) {
    if (wiEditInScope(st, L, true)) return true;
    if (!wiLockedByAncestorContainer(st, L)) return false;
    const int root = wiEditRootId(st);
    if (root < 0) return true;                  // 主页面：所有被锁后代都显示
    int pid = L.parentId;                       // 已进入容器：当前根的后代（被嵌套容器锁住的）也显示
    for (int g = 0; pid >= 0 && g < 32; g++) {
        if (pid == root) return true;
        int next = -1;
        for (const State::WILayer& X : st.wiLayers) if (X.id == pid) { next = X.parentId; break; }
        if (next == pid || next < 0) break;
        pid = next;
    }
    return false;
}

// 容器**一律**禁止旋转（用户口径 2026-12-25：「滚轮容器禁止旋转」「折叠和沙盘相关的…都不可以旋转」）：
//   单源 = wiIsContainerLayer（滚轮容器 / 沙盘 / 分割线 / 折叠卡 / 折叠框架）。
//   容器的内部排版（滚动方向/圆角、槽位二分、折叠堆叠、沙盘世界）全按容器自身正向算 —— 一转全带偏，
//   所以不管嵌不嵌套、在主画板还是容器内，只要是容器就不给转。
//   单块旋转（wiGizBegin）、集体旋转（wiGroupGizBegin）、属性面板改角度（wiApplyGeometry）、
//   拖动兜底（wiEditGizmoDrag）四处共用这一份。
bool wiLayerNoRotate(const State& st, const State::WILayer& L) {
    (void)st;
    return wiIsContainerLayer(L);
}

// 禁转提示文案（按容器类型叫名字；未知类型回落「容器」）
const char* wiNoRotateTip(const State::WILayer& L) {
    if (L.kind == 3) {
        if (L.tpl == wctl::CTL_SCROLLBOX)  return u8"滚轮容器禁止旋转";
        if (L.tpl == wctl::CTL_SANDBOX)    return u8"沙盘禁止旋转";
        if (L.tpl == wctl::CTL_DIVIDER)    return u8"分割线禁止旋转";
        if (L.tpl == wctl::CTL_FOLD)       return u8"折叠卡片禁止旋转";
        if (L.tpl == wctl::CTL_FOLD_FRAME) return u8"折叠框架禁止旋转";
    }
    return u8"容器禁止旋转";
}

// 容器内编辑是**强制**的：进门之后只能碰当前容器内部（用户口径 2026-11-29「强制只能仅编辑容器内」）
void wiEditEnterContainer(State& st) {
    if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) return;
    const State::WILayer& L = st.wiLayers[(size_t)st.wiGizSel];
    if (!st.wiEditRoots.empty() && st.wiEditRoots.back() == L.id) return;   // 已经在这一层里了，不重复进
    if (!wiLayerCanEnter(st, L)) return;                                    // 叶子元素没有内部可进（唯一判定在这）
    st.wiEditRoots.push_back(L.id);
    st.wiGizSel = -1;
    st.wiGiz = 0;
    // 层级面板的选中也要清：不然每帧「行选中 ↔ 画板选中」双向同步会把容器又选回来，
    // 进去之后那个大蓝框 + 按钮条就永远挂在那儿（用户截图里压着退出条的那坨）
    st.layerDrop.sel = -1;
    st.wiSelSyncId = -1;
    st.wiPropIdx = -1;
    st.elemProp.open = false;
    st.wiEditRootFit = true;
    st.assetDrop.open = false;
    st.layerDrop.open = false;
}

void wiEditExitContainer(State& st) {
    if (!st.wiEditRoots.empty()) st.wiEditRoots.pop_back();
    st.wiGizSel = -1;
    st.wiGiz = 0;
    st.layerDrop.sel = -1;
    st.wiSelSyncId = -1;
    st.wiPropIdx = -1;
    st.elemProp.open = false;
    st.hits.wiRootExitRect = Rect(Vec2(0, 0), Vec2(0, 0));
    st.hits.wiRootPropRect = Rect(Vec2(0, 0), Vec2(0, 0));
    st.wiEditRootFit = true;
}

} // namespace modpage
} // namespace ui
