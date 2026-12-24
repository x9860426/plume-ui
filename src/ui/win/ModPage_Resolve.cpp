// ModPage_Resolve.cpp：画幅与解算——画板画幅真值（含演示比例）、整体等比 k、锚点正反算、
//   页级适配、图层解算（分割/折叠/滚动容器）与子层跟随。
//   口径：整块界面只乘一个等比 k；锚点位置只在这里正算/反算，别处不许再写一遍。
#include "WinHandlers_ModPage.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "EditCanvases.h"
#include <cstdio>       // std::snprintf（取景框档名标签）
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace modpage {

// ============================================================
// 画板元素的「调节模式」几何（渲染与命中同源，禁止两处各算一遍）
//   蓝框围住元素真实大小；八个 + 手柄（四角 ±1,±1 与四边中点）可拉伸放大；
//   元素下方两枚小钮：移动 / 旋转。
// ============================================================
// ---- 画板画幅当前真值 + 元素几何换算 ----
// 口径（2026-11-27 用户）：**整体缩放 = 一个因子**，不是每个元素各算一套。
// 白板 = 一张 1920×1080 的界面（模拟应用窗口）；换画幅 / 跟随窗口时，整块界面
// 按同一个倍数等比缩进白板里 —— 取宽、高两个比值中更小的那个：
//   · 绝不拉扁（x/y 两个因子会让按钮变扁、字号与框各算一套 → 互相压住）；
//   · 永远装得下（不会跑出白底，不需要再做夹边补偿）；
//   · 位置、尺寸、字号、行距、字距、描边、控件，全乘这一个 k，缩放后相对关系不变。
//   posMode == 0（相对坐标，默认）：乘 k；
//   posMode == 1（绝对位置）：不缩放（屏幕固定 UI 用，允许超出画板）。
static Vec2 g_wiArtSize(kWIEditArtW, kWIEditArtH);   // 随 wiEditArtSizeNow 每帧刷新
// 画板「世界 / 设计」比例（**唯一口径**）：
//   尺度 = min(画布宽/1920, 画布高/1080) —— 两个轴用同一个值，元素与字号等比，永不拉扁。
//   位置不靠这个比例（见 wiResolveLayer：位置走「画布百分比 + 绑定锚点」）。
//   这样 4:3 / 10:7 / 竖屏 这些非 16:9 画布只会「多出留白」，绝不会把 UI 压扁或挤到一起。
float wiArtKx() { return std::min(g_wiArtSize.x / (float)kWIEditArtW,
                                  g_wiArtSize.y / (float)kWIEditArtH); }
float wiArtKy() { return wiArtKx(); }
float wiArtScale(int posMode) {
    if (posMode != 0) return 1.0f;
    return wiArtKx();                        // 两轴同值：整块界面等比装进画布
}
Vec2 wiArtSizeNow() { return g_wiArtSize; }
// 布局适配档（页级）：0 等比留白 / 1 贴边重排。解算里只看这一个开关，
//   编辑器每帧按当前页写、运行时按页面存档写 —— 同一页在两边用同一套算法。
static int g_wiArtFit = 0;
int  wiPageFitNow() { return g_wiArtFit; }
void wiSetPageFit(int fit) { g_wiArtFit = (fit == 1) ? 1 : 0; }
// 运行时页面窗：页面的设计画幅就是画板口径（1920×1080 或页面表 size），
// 解算前把它写进同一个真值，布局/相对坐标换算与编辑器完全同源。
void wiSetArtSize(const Vec2& sz) { g_wiArtSize = sz; }
void wiResolveAllLayers(State& st);   // 定义在解算函数可见之后（见本文件下方）

// 锚点 → 元素自身的比例点（grid 3×3 或 5×5；实现在下方 wiAncFrac）
static void wiAncFrac(int grid, int anch, float& ax, float& ay);
static void wiResolveLayer(State& st, State::WILayer& L, int depth);   // 定义在后，前面解算入口要用
Vec2 wiLayerCtr(const State::WILayer& L);
void wiLayerSetCenter(State::WILayer& L, const Vec2& c);
void wiResolveAllLayers(State& st) {
    for (auto& L : st.wiLayers) wiResolveLayer(st, L, 0);
}

// 元素当前世界尺寸：顶层跟画板整体因子 k 走；容器内部的元素跟父容器走（见 wiResolveLayer）
Vec2 wiLayerSizeNow(const State::WILayer& L) {
    if (L.res.ok) return Vec2(L.res.w, L.res.h);
    const float k = wiLayerScaleNow(L);
    return Vec2(L.w * k, L.h * k);
}

// 元素实际「设计像素 → 世界」比例（文字/行距/拉伸全用它，禁止各自再乘画板 k）
float wiLayerScaleNow(const State::WILayer& L) {
    if (L.res.ok) {
        // 容器内元素（滚轮/沙盘/折叠卡内容/折叠框架子级）：缩放由容器解算给 rsx。
        // 折叠框架子级宽度撑满框架（res.w = 框架宽），res.w / L.w 会失真，必须用 rsx。
        if (L.res.nested && L.res.rsx > 0.0f) return L.res.rsx;
        if (L.w > 0.5f) return L.res.w / L.w;
    }
    return wiArtScale(L.posMode);
}

float wiLayerAngW(const State::WILayer& L) {
    return L.res.ok ? L.res.angW : L.ang;
}

// 旋转轴心：元素框内的九点（0 左上 … 4 中 … 8 右下），按世界角度转出来的那个世界点。
//   默认 4 = 正中，就是老行为（绕自身中心转）。
Vec2 wiLayerPivotW(const State::WILayer& L) {
    float px = 0.5f, py = 0.5f;
    wiAncFrac(3, L.rotPivot, px, py);
    const Vec2 sz = wiLayerSizeNow(L);
    const Vec2 c  = wiLayerCtr(L);
    const float a = wiLayerAngW(L) * kPi / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    const float lx = (px - 0.5f) * sz.x, ly = (py - 0.5f) * sz.y;
    return Vec2(c.x + lx * ca - ly * sa, c.y + lx * sa + ly * ca);
}

// 改角度：轴心那一点在世界里钉死，元素绕它转（默认轴心 = 中心，等于老行为）
void wiLayerSetAngleKeepPivot(State::WILayer& L, float newAng) {
    if (L.rotPivot == 4) { L.ang = newAng; return; }     // 中心轴心：中心不动，直接改角
    const Vec2 pv = wiLayerPivotW(L);
    const float angW0 = wiLayerAngW(L);
    const float parentAng = angW0 - L.ang;               // 父级（含祖先）的世界角度
    L.ang = newAng;
    float px = 0.5f, py = 0.5f;
    wiAncFrac(3, L.rotPivot, px, py);
    const Vec2 sz = wiLayerSizeNow(L);
    const float a = (parentAng + newAng) * kPi / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    const float lx = (px - 0.5f) * sz.x, ly = (py - 0.5f) * sz.y;
    wiLayerSetCenter(L, Vec2(pv.x - (lx * ca - ly * sa), pv.y - (lx * sa + ly * ca)));
}

// 锚点相对画板中心的偏移（世界）：位置 = 参考框百分比
//   参考框 = 有父级 ? 父级矩形 : 画板矩形（见 wiLayoutResolve）
Vec2 wiLayerOffPx(const State::WILayer& L) {
    const Vec2 ctr = wiLayerCtr(L);
    float ax = 0.5f, ay = 0.5f;
    wiAncFrac(L.grid, L.anch, ax, ay);
    const Vec2 sz = wiLayerSizeNow(L);
    return Vec2(ctr.x - (0.5f - ax) * sz.x - kWIEditArtCenter.x,
                ctr.y - (0.5f - ay) * sz.y - kWIEditArtCenter.y);
}

// 锚点 → 元素自身的比例点：grid = 3 时 0/0.5/1，grid = 5 时 0/0.25/0.5/0.75/1
//   下标 = row * grid + col（0 = 左上）
static void wiAncFrac(int grid, int anch, float& ax, float& ay) {
    const int n = (grid == 5) ? 5 : 3;
    int a = anch;
    if (a < 0 || a >= n * n) a = (n == 5) ? 12 : 4;   // 默认 = 中
    ax = (float)(a % n) / (float)(n - 1);
    ay = (float)(a / n) / (float)(n - 1);
}

// 对外：某元素绑定格的锚点比例（拖动反算 / 面板判断「这根轴是不是贴边」共用）

// 对外：这根轴上「世界像素 → 设计像素」的除数（拖动反算用）
//   居中：k（等比）；非中心：画布该轴长 / 设计该轴长（贴真实边，百分比按画布算）
float wiAxisStepK(const State::WILayer& L, bool vertical) {
    if (L.posMode != 0) return 1.0f;                    // 绝对坐标：世界像素就是设计像素
    // 子级（相对父级口径）：偏移整体等比 k，与绑定在不在中心无关（解算只乘这一个 k）
    if (L.res.childRel) return std::max(1e-4f, wiArtKx());
    const Vec2 aSz = wiArtSizeNow();
    const float k = wiLayerScaleNow(L);
    float ax = 0.5f, ay = 0.5f;
    wiAncFrac(L.grid, L.anch, ax, ay);
    const float a = vertical ? ay : ax;
    if (a > 0.001f && a < 0.999f) return std::max(1e-4f, k);
    const float canvasLen = vertical ? aSz.y : aSz.x;
    const float designLen = vertical ? (float)kWIEditArtH : (float)kWIEditArtW;
    return std::max(1e-4f, canvasLen / std::max(1.0f, designLen));
}

// ---- 页级布局适配：单轴「锚点位置」正/反算（解算 / 兜底 / 拖动反算 三处共用，禁止各写一遍）----
//   口径（用户 2026-12-06 定稿）：
//     居中绑定（a = 0.5）：位置 = d × k（整块等比居中，与以前逐像素一致）；
//     非中心绑定：**贴真实画布边** —— 设计里「绑定边 → 锚点」的距离折成比例，落到当前画布边上，
//       再加「绝对距离」absPx（px，不缩放；正 = 往里，负 = 朝边外，默认 0 = 纯贴边）。
//       于是「绑定下方」在 4:3 / 10:7 / 21:9 都真的贴住窗口底边，不再跑到中间；
//       16:9 时 canvasLen == designLen，整套公式退化成 d，老工程一个像素都不动。
//   最后夹边兜底：元素不允许整体跑到画布外。
static float wiAxisPos(float d, float a, float canvasLen, float designLen,
                       float k, float absPx, float width) {
    if (a > 0.001f && a < 0.999f) return d * k;                 // 居中：等比留白，原样
    const float half = canvasLen * 0.5f;
    const float dHalf = designLen * 0.5f;
    const float scale = canvasLen / std::max(1.0f, designLen);  // 设计 → 画布 的比例（同轴）
    if (a <= 0.001f) {                                          // 贴上/左：量上/左边缘
        const float dist = (dHalf + d) * scale + absPx;
        const float v = -half + dist;
        return std::min(std::max(v, -half), half - width);
    }
    const float dist = (dHalf - d) * scale + absPx;              // 贴下/右：量下/右边缘
    const float v = half - dist;
    return std::min(std::max(v, -half + width), half);
}

static float wiAxisPosInv(float ap, float a, float canvasLen, float designLen,
                          float k, float absPx, float width) {
    (void)width;
    if (a > 0.001f && a < 0.999f) return ap / std::max(1e-4f, k);
    const float half = canvasLen * 0.5f;
    const float dHalf = designLen * 0.5f;
    const float scale = std::max(1e-6f, canvasLen / std::max(1.0f, designLen));
    if (a <= 0.001f) return (ap + half - absPx) / scale - dHalf;
    return dHalf - (half - ap - absPx) / scale;
}

Vec2 wiLayerCtr(const State::WILayer& L) {
    if (L.res.ok) return Vec2(L.res.cx, L.res.cy);
    // 兜底（还没解算过）：按画板口径算一遍，语义与解算一致（锚点 + 适配档）
    const Vec2 aSz = wiArtSizeNow();
    const float k = wiLayerScaleNow(L);
    float ax = 0.5f, ay = 0.5f;
    wiAncFrac(L.grid, L.anch, ax, ay);
    Vec2 ap;
    if (L.posMode == 1) {
        ap = Vec2(L.dx, L.dy);
    } else {
        const float bw = L.w * k, bh = L.h * k;
        ap = Vec2(kWIEditArtCenter.x + wiAxisPos(L.dx, ax, aSz.x, (float)kWIEditArtW, k, L.absDx, bw),
                  kWIEditArtCenter.y + wiAxisPos(L.dy, ay, aSz.y, (float)kWIEditArtH, k, L.absDy, bh));
    }
    return Vec2(ap.x + (0.5f - ax) * L.w * k,
                ap.y + (0.5f - ay) * L.h * k);
}

// 反算：给定元素世界中心，求存档用的 dx/dy（拖动 / 拉伸 / 改锚点共用唯一入口）
//   正向（见 wiResolveOne）：中心 = 画板中心 + 位置偏移 + R(世界角度)·锚点补偿
//   位置一律是**画板绝对坐标**（相对坐标 = 百分比落在画板上），所以反算只看画板，
//   父子跟随不在这里做 —— 父级动的时候统一由 wiChildrenFollow 把子级搬过去
Vec2 wiLayerOffForCenter(const State::WILayer& L, const Vec2& c) {
    const Vec2 sz = wiLayerSizeNow(L);
    float ax = 0.5f, ay = 0.5f;
    wiAncFrac(L.grid, L.anch, ax, ay);
    const float angW = wiLayerAngW(L) * kPi / 180.0f;
    const float ca = cosf(angW), sa = sinf(angW);
    const float lx = (0.5f - ax) * sz.x, ly = (0.5f - ay) * sz.y;
    const Vec2 ap(c.x - (lx * ca - ly * sa), c.y - (lx * sa + ly * ca));   // 锚点的世界坐标
    // 容器内部：位置是相对父容器中心的「容器设计像素」偏移 → 反算要先把父级的世界变换剥掉
    if (L.res.nested) {
        const float pa = -L.res.pang * kPi / 180.0f;
        const float pca = cosf(pa), psa = sinf(pa);
        const Vec2 d(ap.x - L.res.pcx, ap.y - L.res.pcy);
        const Vec2 loc(d.x * pca - d.y * psa, d.x * psa + d.y * pca);
        const float nk = std::max(1e-4f, L.res.rsx);
        return Vec2(loc.x / nk, loc.y / nk);
    }
    if (L.posMode == 1)
        return Vec2(ap.x - kWIEditArtCenter.x, ap.y - kWIEditArtCenter.y);
    // 子级（有父级、相对坐标、不在容器内）：与 wiResolveLayer 子级分支严格互逆 ——
    //   目标中心 → 转回父级坐标系 → 设计偏移 → dx/dy。少这一条，拖子级 / 反向搬运
    //   就会把「父级那段位移」算成两遍（用户报的「坐标跳、成倍变化」）。
    if (L.res.childRel && L.res.ok) {
        const float kk = std::max(1e-4f, wiArtKx());   // 与解算同一个整体等比 k（两轴同值）
        const float pa2 = -L.res.pang * kPi / 180.0f;
        const float pca = cosf(pa2), psa = sinf(pa2);
        const float wx = (c.x - L.res.pcx) / kk;
        const float wy = (c.y - L.res.pcy) / kk;
        const float ox = wx * pca - wy * psa;
        const float oy = wx * psa + wy * pca;
        return Vec2(L.res.pgx + ox - (0.5f - ax) * L.w,
                    L.res.pgy + oy - (0.5f - ay) * L.h);
    }
    // 反算：世界锚点 → 设计偏移（与 wiAxisPos 严格互逆，拖动/拉伸/改锚点共用这一条）
    const Vec2 aSz = wiArtSizeNow();
    const float k2 = std::max(1e-4f, wiArtKx());
    return Vec2(wiAxisPosInv(ap.x - kWIEditArtCenter.x, ax, aSz.x, (float)kWIEditArtW, k2, L.absDx, sz.x),
                wiAxisPosInv(ap.y - kWIEditArtCenter.y, ay, aSz.y, (float)kWIEditArtH, k2, L.absDy, sz.y));
}

void wiLayerSetCenter(State::WILayer& L, const Vec2& c) {
    const Vec2 off = wiLayerOffForCenter(L, c);
    L.dx = off.x;
    L.dy = off.y;
}

// ============ 布局解算：白色模拟窗口 → 父级 → N 级子级 ============
//   位置、尺寸都按**画板绝对坐标**存（和「移动正常」那版一致），只有两件事跟父级有关：
//     ① 世界角度 = 父级世界角度 + 自己的 ang（朝向继承，画的时候才叠加）
//     ② 父级姿态一变（移动 / 改尺寸 / 转向），wiChildrenFollow 把子级的 dx/dy/w/h
//        一次性搬到「相对父级不变」的位置 —— 所以父级移动时子级跟着走，用户看到的就是跟随
//   锚点（grid 3×3 / 5×5）只决定「元素身上哪一点钉在画板的那个百分比位置上」
static State::WILayer* wiFindParent(State& st, const State::WILayer& L) {
    if (L.parentId < 0) return nullptr;
    for (auto& X : st.wiLayers)
        if (X.id == L.parentId && &X != &L) return &X;
    return nullptr;
}

// 朝向的继承口径（唯一实现）：自己的 ang + 所有祖先的 ang。
//   锚点/绘制只用这个值；父子跟随也用同一口径比较「父级朝向变了多少」。
static float wiAngChain(const State& st, int fromId) {
    float a = 0.0f;
    int id = fromId;
    for (int guard = 0; id >= 0 && guard < 32; guard++) {
        const State::WILayer* L = nullptr;
        for (const State::WILayer& X : st.wiLayers) if (X.id == id) { L = &X; break; }
        if (!L) break;
        a += L->ang;
        id = L->parentId;
    }
    return a;
}

// 容器 = 能承载子元素的元素：滚轮容器（CTL_SCROLLBOX）/ 沙盘（CTL_SANDBOX）/ 分割线（CTL_DIVIDER）。
// 「能装 UI」这一点相同，所以它们内部的元素都按**容器内口径**排版，而不是画板绝对口径；
// 但坐标模型不同（滚轮容器 = 可视区装得下的等比；沙盘 = 世界原点为中心；分割线 = 两片 + 缝），
// 解算各走各的模块，这里只判定「是不是容器」。
bool wiIsContainerLayer(const State::WILayer& L) {
    if (L.kind != 3) return false;
    return L.tpl == wctl::CTL_SCROLLBOX || L.tpl == wctl::CTL_SANDBOX ||
           L.tpl == wctl::CTL_DIVIDER || L.tpl == wctl::CTL_FOLD ||
           L.tpl == wctl::CTL_FOLD_FRAME;
}

// 分割线单独判定（它的子级解算/接管只属于它，滚轮容器/沙盘不共用）
bool wiIsSplitContainer(const State::WILayer& L) {
    return L.kind == 3 && L.tpl == wctl::CTL_DIVIDER;
}

// 滚轮容器单独判定（子元素解算/滚动语义只属于它，沙盘不共用）
bool wiIsScrollContainer(const State::WILayer& L) {
    return L.kind == 3 && L.tpl == wctl::CTL_SCROLLBOX;
}

// 折叠卡片单独判定（子级排在内容区、折叠时子级隐藏）。
bool wiIsFoldContainer(const State::WILayer& L) {
    return L.kind == 3 && L.tpl == wctl::CTL_FOLD;
}

// 折叠框架（自动布局容器）：管理一排子折叠卡片，折叠/展开后自动向上排序。
bool wiIsFoldFrameContainer(const State::WILayer& L) {
    return L.kind == 3 && L.tpl == wctl::CTL_FOLD_FRAME;
}

// 【进入】的唯一判定：容器型（滚轮容器 / 沙盘）或已经有子元素的元素（组）。
// 文本 / 元件 / 矢量图这些是叶子，没有内部内容可摆，进去只能摆一块空地——不给进。
// 分割线不是「可进内嵌编辑」的容器：它只是把一块区域切成两片（子级位置尺寸由它接管），
// 没有可自由摆放的内部 —— 不进。但它的子级（比如被绑定的沙盘）照常可进：
// 「被拦截」的只是位置/尺寸，不拦「进去编辑它自己的内容」。
bool wiLayerCanEnter(const State& st, const State::WILayer& L) {
    if (wiIsSplitContainer(L)) return false;
    if (wiIsFoldFrameContainer(L)) return false;   // 折叠框架：自动排序，不可进入编辑
    if (wiIsContainerLayer(L)) return true;
    for (const State::WILayer& X : st.wiLayers)
        if (X.parentId == L.id) return true;
    return false;
}

// 对外一问：这块是不是容器（裁剪/绑定/排版都读它，避免各处再写一遍 kind==3 && tpl==...）
bool wiLayerIsContainer(const State::WILayer& L) { return wiIsContainerLayer(L); }

// 对外一问：这块是不是「被分割线接管的子级」——父级是分割线、且被点名为槽 0/槽 1。
// 这种子级的位置尺寸由分割线算（resolveSplitContainerChild 拦截），编辑页禁止直接移动/拉伸/旋转。
bool wiLayerBoundToSplit(const State& st, const State::WILayer& L) {
    if (L.parentId < 0) return false;
    const State::WILayer* P = nullptr;
    for (const State::WILayer& X : st.wiLayers) { if (X.id == L.parentId) { P = &X; break; } }
    if (!P || !wiIsSplitContainer(*P)) return false;
    const int b1 = (int)P->ctlParams.num(wctl::P_DIV_BIND, 0.0f);
    const int b2 = (int)P->ctlParams.num(wctl::P_DIV_BIND2, 0.0f);
    if (L.id == b1 || L.id == b2) return true;
    // 旧档没设过绑定（b1/b2 都是 0）→ 退回「前两个子级」按顺序算（兼容）
    if (b1 <= 0 && b2 <= 0) {
        int seen = 0;
        for (const State::WILayer& X : st.wiLayers) {
            if (X.parentId != P->id) continue;
            if (X.id == L.id) return (seen < 2);
            ++seen;
        }
    }
    return false;
}

// 这块是不是「折叠框架的子级」——父级是折叠框架：位置/宽度由框架自动排序接管，
// 编辑页据此禁止直接移动/拉伸（点标题条仍可折叠/展开，仍可进入内部编辑内容）。
bool wiLayerInFoldFrame(const State& st, const State::WILayer& L) {
    if (L.parentId < 0) return false;
    const State::WILayer* P = nullptr;
    for (const State::WILayer& X : st.wiLayers) { if (X.id == L.parentId) { P = &X; break; } }
    return P && wiIsFoldFrameContainer(*P);
}

// 这块当前是否作为「内嵌编辑根」：根 = 容器，根里的元素按容器口径排版（与滚轮容器一致）
bool wiIsEditRoot(const State& st, int id) {
    for (int x : st.wiEditRoots) if (x == id) return true;
    return false;
}

// 祖先链上有没有「折叠态」的折叠卡片：折叠时它的后代（内容区）不画也不可点，
// 只在主画板里「收起」——进入折叠卡内部编辑时仍照常显示，编辑它的内容。
bool wiLayerFoldedAway(const State& st, const State::WILayer& L) {
    int pid = L.parentId;
    for (int guard = 0; pid >= 0 && guard < 32; guard++) {
        const State::WILayer* P = nullptr;
        for (const State::WILayer& X : st.wiLayers) if (X.id == pid) { P = &X; break; }
        if (!P) break;
        if (wiIsFoldContainer(*P) && wiIsEditRoot(st, P->id)) return false;   // 进去编辑就展开显示
        if (wiIsFoldContainer(*P) &&
            P->ctlParams.num(wctl::P_FOLD_OPEN, 1.0f) <= 0.5f) return true;
        int next = P->parentId;
        if (next == pid) break;
        pid = next;
    }
    return false;
}

// 折叠卡标题条世界高：标题条随卡片整体缩放（世界宽/设计宽 = 缩放）。折叠/展开态共用。
static float wiFoldHeadWorldH(const State::WILayer& L) {
    const float headHd = L.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f);
    const float k = L.res.w / std::max(1.0f, L.w);
    return headHd * k;
}

// 世界点是否落在折叠卡标题条内（考虑旋转）：点标题条 = 切换展开/折叠。
bool wiFoldHeadHit(const State::WILayer& L, const Vec2& wp) {
    if (!L.res.ok || L.res.w <= 1.0f || L.res.h <= 1.0f) return false;
    const float a = L.res.angW * kPi / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    const float dx = wp.x - L.res.cx, dy = wp.y - L.res.cy;
    const float lx = dx * ca + dy * sa;         // 本地 x（右为正）
    const float ly = -dx * sa + dy * ca;        // 本地 y（下为正）
    const float hw = L.res.w * 0.5f;
    const float hh = L.res.h * 0.5f;
    const float headH = wiFoldHeadWorldH(L);
    if (lx < -hw || lx > hw) return false;
    if (ly < -hh || ly > -hh + headH) return false;   // 标题条 = 顶部一条
    return true;
}

// 分割线（二分容器）子级解算：把父矩形按方向 + 比例切成两片，中间让一条缝。
// slot = 0 左/上片、1 右/下片；子级自己的 dx/dy/w/h 作废（位置尺寸由分割线拦截）。
// slot 无效（没找到 / 超出前两个槽）返回 false，调用方退回普通画板口径。
static constexpr float kSplitSeamDesign = wctl::kSplitSeamDesign;   // 缝宽（设计像素，单源在 WinControls.h）
static bool resolveSplitContainerChild(const State::WILayer& parent, State::WILayer& child,
                                       int slot, float anchorX, float anchorY) {
    (void)anchorX; (void)anchorY;                 // 分割线子级位置全由分割线算，锚点不参与
    if (!parent.res.ok || parent.res.w <= 1.0f || parent.res.h <= 1.0f) return false;
    if (slot < 0 || slot > 1) return false;        // 只有前两个槽被接管
    const bool vertical = ((int)parent.ctlParams.num(wctl::P_DIV_DIR, 0.0f) == 0); // 0 左右（竖线）
    const float ratio = std::min(0.95f, std::max(0.05f, parent.splitRatio));
    const float k = parent.res.w / std::max(4.0f, parent.w);   // 分割线自身缩放（设计→世界）
    const float seam = kSplitSeamDesign * k;

    child.res.nested = true;
    child.res.pcx = parent.res.cx; child.res.pcy = parent.res.cy;
    child.res.pang = parent.res.angW;
    child.res.rcx = parent.res.cx; child.res.rcy = parent.res.cy;
    child.res.rw = parent.res.w; child.res.rh = parent.res.h;
    child.res.rsx = k; child.res.rsy = k;

    if (vertical) {                                // 左右：竖线，左片 | 缝 | 右片
        const float avail = std::max(4.0f, parent.res.w - seam);
        const float w0 = avail * ratio, w1 = avail * (1.0f - ratio);
        const float left  = parent.res.cx - parent.res.w * 0.5f;
        const float right = parent.res.cx + parent.res.w * 0.5f;
        if (slot == 0) { child.res.w = w0; child.res.cx = left  + w0 * 0.5f; }
        else           { child.res.w = w1; child.res.cx = right - w1 * 0.5f; }
        child.res.h  = parent.res.h;
        child.res.cy = parent.res.cy;
    } else {                                       // 上下：横线，上片 / 缝 / 下片
        const float avail = std::max(4.0f, parent.res.h - seam);
        const float h0 = avail * ratio, h1 = avail * (1.0f - ratio);
        const float top    = parent.res.cy - parent.res.h * 0.5f;
        const float bottom = parent.res.cy + parent.res.h * 0.5f;
        if (slot == 0) { child.res.h = h0; child.res.cy = top    + h0 * 0.5f; }
        else           { child.res.h = h1; child.res.cy = bottom - h1 * 0.5f; }
        child.res.w  = parent.res.w;
        child.res.cx = parent.res.cx;
    }
    child.res.ok = true;
    child.res.busy = false;
    return true;
}

// 折叠卡片（CTL_FOLD）子级解算：子元素排进内容区（标题条下方），等比跟随卡片整体。
// 复用沙盘式「相对原点 + 等比」口径，只是原点 = 内容区中心（卡片中心向下偏移标题条半高）。
// 子级自己的 dx/dy/w/h 仍是「内容区设计像素」偏移；卡片被拖动/拉伸/旋转时内部整体跟着走。
static bool resolveFoldChild(const State::WILayer& parent, State::WILayer& child,
                             float anchorX, float anchorY) {
    if (!parent.res.ok || parent.res.w <= 1.0f || parent.res.h <= 1.0f) return false;
    const float k = std::min(parent.res.w / std::max(4.0f, parent.w),
                             parent.res.h / std::max(4.0f, parent.h));
    // 标题条高（世界）：内容区 = 卡片高度 − 标题条；原点 = 内容区中心
    const float headH = parent.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f) * k;
    // 子级限制在内容区（白色区域）内：中心锚近似，把 dx/dy 当子级中心相对内容区中心的偏移。
    //   纵向：上沿不低于内容区顶部（标题条下沿，禁入标题区）；下沿超出由自动加高处理（白区随之下扩）。
    //   横向：左右沿不超出内容区左右边界（子级比内容区宽时中心对齐）。
    const float headHd = parent.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f);
    const float contentHalfD = (parent.h - headHd) * 0.5f;   // 内容区半高（设计像素）
    const float contentHalfW = parent.w * 0.5f;              // 内容区半宽（设计像素）
    const float minDy = child.h * 0.5f - contentHalfD;       // dy 下限（设计像素）
    const float maxAx = std::max(0.0f, contentHalfW - child.w * 0.5f); // |dx| 上限
    if (child.dy < minDy) child.dy = minDy;
    if (child.dx < -maxAx) child.dx = -maxAx;
    else if (child.dx > maxAx) child.dx = maxAx;
    const float pa = parent.res.angW * kPi / 180.0f;
    const float pc = cosf(pa), ps = sinf(pa);
    // 内容区中心 = 卡片中心沿卡片本地 +Y 向下偏移 headH/2（本地 +Y 世界方向 = (−sin, cos)）
    const Vec2 origin(parent.res.cx - ps * headH * 0.5f,
                      parent.res.cy + pc * headH * 0.5f);
    child.res.nested = true;
    child.res.w = child.w * k;
    child.res.h = child.h * k;
    child.res.rsx = k; child.res.rsy = k;
    child.res.rcx = origin.x; child.res.rcy = origin.y;
    child.res.rw = parent.res.w; child.res.rh = parent.res.h;
    child.res.pcx = origin.x; child.res.pcy = origin.y;
    child.res.pang = parent.res.angW;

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

// 折叠框架子级（折叠卡片）当前设计高：展开 = 数据高（含自动加高写回），折叠 = 标题条高。
static float wiFoldChildDesignH(const State::WILayer& L) {
    const bool open = L.ctlParams.num(wctl::P_FOLD_OPEN, 1.0f) > 0.5f;
    if (!open) return L.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f);
    return std::max(4.0f, L.h);
}

// 折叠框架子级解算：子折叠卡片在框架内垂直堆叠（自上而下）、宽度撑满框架，
// 高度 = 各自的展开/折叠高；任一卡片折叠/展开，下面所有卡片自动上移/下移（向上排序）。
// 子级自己的 dx/dy/w 作废（位置和宽度由框架接管），只有高度（展开/折叠）自己决定。
static bool resolveFoldFrameChild(const State& st, const State::WILayer& parent,
                                  State::WILayer& child, float anchorX, float anchorY) {
    (void)anchorX; (void)anchorY;
    if (!parent.res.ok || parent.res.w <= 1.0f || parent.res.h <= 1.0f) return false;
    const float k = parent.res.w / std::max(4.0f, parent.w);   // 框架缩放（设计→世界）
    // child 前面所有可见兄弟折叠卡片的高度累加（含间距）= child 顶部相对框架顶部的偏移
    float above = 0.0f;
    for (const State::WILayer& Y : st.wiLayers) {
        if (Y.parentId != parent.id || !Y.visible) continue;
        if (Y.id == child.id) break;
        above += wiFoldChildDesignH(Y) + wctl::kFoldFrameGap;
    }
    const float ch = wiFoldChildDesignH(child);                 // 子折叠卡片当前设计高
    // 框架顶部中心（本地 -Y 方向偏移 h/2），再沿本地 +Y（向下）摆到 child 中心
    const float pa = parent.res.angW * kPi / 180.0f;
    const float pc = cosf(pa), ps = sinf(pa);
    const float topCx = parent.res.cx + ps * parent.res.h * 0.5f;
    const float topCy = parent.res.cy - pc * parent.res.h * 0.5f;
    const float off = (above + ch * 0.5f) * k;
    child.res.nested = true;
    child.res.w  = parent.res.w;                                // 撑满框架宽（位置/宽度由框架接管）
    child.res.h  = ch * k;
    child.res.cx = topCx - ps * off;
    child.res.cy = topCy + pc * off;
    child.res.rsx = k; child.res.rsy = k;
    child.res.rcx = parent.res.cx; child.res.rcy = parent.res.cy;
    child.res.rw = parent.res.w; child.res.rh = parent.res.h;
    child.res.pcx = parent.res.cx; child.res.pcy = parent.res.cy;
    child.res.pang = parent.res.angW;
    child.res.angW = parent.res.angW;
    child.res.ok = true;
    child.res.busy = false;
    return true;
}
//   容器内：位置 = 相对容器中心的「容器设计像素」偏移，尺寸/偏移共用同一个 nk（等比，装得下），
//   朝向 = 容器世界角度 + 自己的 ang。容器被拖动/拉伸/旋转时，内部 UI 整体跟着走，无需另一套补偿。
static void wiResolveLayer(State& st, State::WILayer& L, int depth) {
    if (L.res.ok || L.res.busy || depth > 24) return;
    L.res.busy = true;
    State::WILayer* P = wiFindParent(st, L);
    if (P) wiResolveLayer(st, *P, depth + 1);      // 父级先解算（容器内可以再套容器）
    const Vec2 aSz = wiArtSizeNow();
    const bool absMode = (L.posMode == 1);
    const float k = absMode ? 1.0f : wiArtScale(0);   // 绝对坐标不缩放
    float ax = 0.5f, ay = 0.5f;
    wiAncFrac(L.grid, L.anch, ax, ay);

    L.res.nested = false;
    L.res.childRel = false;
    L.res.rcx = kWIEditArtCenter.x; L.res.rcy = kWIEditArtCenter.y;
    L.res.rw  = aSz.x;              L.res.rh  = aSz.y;
    L.res.rsx = absMode ? 1.0f : wiArtKx();
    L.res.rsy = absMode ? 1.0f : wiArtKy();

    if (P && P->res.ok) {
        // 分割线（二分容器）：槽由「绑定」参数点明（P_DIV_BIND/BIND2 存元素 id）；
        // 没设过绑定（旧档）退回「前两个子级」按顺序算；其余子级退回默认画板口径。
        if (wiIsSplitContainer(*P)) {
            const int b1 = (int)P->ctlParams.num(wctl::P_DIV_BIND, 0.0f);
            const int b2 = (int)P->ctlParams.num(wctl::P_DIV_BIND2, 0.0f);
            int slot = -1;
            if (L.id == b1) slot = 0;
            else if (L.id == b2) slot = 1;
            else if (b1 <= 0 && b2 <= 0) {   // 旧档：没设过绑定 → 前两个子级按顺序
                int seen = 0;
                for (const State::WILayer& X : st.wiLayers) {
                    if (X.parentId != P->id) continue;
                    if (X.id == L.id) { slot = seen; break; }
                    ++seen;
                }
            }
            if (slot >= 0 && resolveSplitContainerChild(*P, L, slot, ax, ay)) return;
        } else if (wiIsFoldFrameContainer(*P)) {
            // 折叠框架：子折叠卡片垂直堆叠、折叠/展开后自动向上排序。
            if (resolveFoldFrameChild(st, *P, L, ax, ay)) return;
        } else if (wiIsFoldContainer(*P)) {
            // 折叠卡：子级排进内容区（标题条下方），等比跟随卡片整体。
            // 进入内部（Fold 画布）与主画板内嵌同一套内容区中心原点，进出不跳。
            if (resolveFoldChild(*P, L, ax, ay)) return;
        } else {
            // 两个编辑器各自解算自己的子元素；这里只负责路由，不承载任何一套布局公式。
            //   滚轮容器 → 容器内等比口径（装得进可视区）；沙盘 / 被【进入】的普通元素 → 世界原点口径。
            if (wiIsScrollContainer(*P) && resolveScrollContainerChild(*P, L, ax, ay)) return;
            const bool editRoot = wiIsEditRoot(st, P->id);
            if ((wiIsContainerLayer(*P) || editRoot) &&
                resolveSoloSandboxChild(*P, L, ax, ay, editRoot)) return;
        }
    }

    L.res.w = L.w * k;
    L.res.h = L.h * k;
    // 格子控件设了「格子数量」→ 高度自动调整，完整显示 N 个格子（宽不变，每行数由宽定）。
    // 拖动（拉伸）中不覆盖，松开后才重新计算 —— 手动拉值能改变、松开计算。
    if (L.kind == 3 && L.tpl == wctl::CTL_CELLS && st.wiGiz == 0) {
        const int count = (int)L.ctlParams.num(wctl::P_CELL_COUNT, 0.0f);
        if (count > 0) {
            const float gap = L.ctlParams.num(wctl::P_CELL_GAP, 4.0f) * k;    // 设计像素 → 世界
            const float cw  = L.ctlParams.num(wctl::P_CELL_SIZE, 100.0f) * k; // 格子宽（世界）
            const float ch  = L.ctlParams.num(wctl::P_CELL_H, 100.0f) * k;    // 格子高（世界）
            int cols = (int)((L.res.w + gap) / (cw + gap)); if (cols < 1) cols = 1;
            const int rows = (count + cols - 1) / cols;
            L.res.h = (float)rows * ch + (float)(rows - 1) * gap;
            // 左上角锚定：高度向下扩展（顶部不动、底部下移），不是中心对称上下各扩一半
            ax = 0.0f; ay = 0.0f;
        }
    }
    // 折叠卡片：始终顶部锚定（ay=0）——标题条钉在顶部，折叠/展开/自动加高都不跳。
    //   折叠态整卡收成标题条高（命中/选中框随之收缩）；展开态子级下沿超出内容区 → 自动加高。
    //   拖动（拉伸/移动）中不覆盖，松开后重算。
    if (L.kind == 3 && L.tpl == wctl::CTL_FOLD) {
        ay = 0.0f;                       // 顶部钉住（标题条不动，底部上下收放）
        const float headHd = L.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f);  // 标题条设计高
        // 正在【进入】这张卡编辑 → 一律按展开态算（wiLayerFoldedAway 也是进去就显示子级）：
        //   否则收起的卡进来后 res.h 只有标题条高 → makeFoldFrame 内容区高度 = 2px → 画布被压成一条线。
        const bool open = L.ctlParams.num(wctl::P_FOLD_OPEN, 1.0f) > 0.5f || wiIsEditRoot(st, L.id);
        if (!open && st.wiGiz == 0) {
            // 折叠态：整卡收成一条标题条（底部上移、顶部不动）
            L.res.h = headHd * k;
        } else if (open && st.wiGiz == 0) {
            const float pad = 8.0f;                                      // 底部留白
            float needBottom = 0.0f;
            for (const State::WILayer& X : st.wiLayers) {
                if (X.parentId != L.id || !X.visible) continue;
                // 子级在内容区的设计坐标（相对内容区中心，中心锚近似）：下沿
                const float b = X.dy + X.h * 0.5f;
                if (b > needBottom) needBottom = b;
            }
            const float contentHalf = (L.h - headHd) * 0.5f;   // 内容区半高（设计像素）
            if (needBottom > contentHalf + 0.5f) {
                const float reqH = headHd + needBottom * 2.0f + pad;
                if (reqH > L.h + 0.5f) {
                    L.h    = reqH;       // 写回数据高：属性面板/存档一致，不再被「编辑UI」重置
                    L.res.h = reqH * k;  // 高度向下扩（不是中心对称上下各扩）
                }
            }
        }
    }
    // 折叠框架（自动布局）：高度 = 所有可见子折叠卡片高度之和 + 间距，顶部锚定、往下扩。
    //   任一子折叠卡片折叠/展开 → 框架高度自动重算，子级位置由 resolveFoldFrameChild 向上排序。
    if (L.kind == 3 && L.tpl == wctl::CTL_FOLD_FRAME) {
        ay = 0.0f;                       // 顶部钉住（框架高度只往下收放）
        if (st.wiGiz == 0) {
            float totalH = 0.0f;
            int n = 0;
            for (const State::WILayer& X : st.wiLayers) {
                if (X.parentId != L.id || !X.visible) continue;
                totalH += wiFoldChildDesignH(X);
                n++;
            }
            if (n > 0) totalH += (float)(n - 1) * wctl::kFoldFrameGap;
            L.h     = std::max(40.0f, totalH);   // 写回数据高：至少一块可选中
            L.res.h = L.h * k;
        }
    }
    // 圆角随放大 = 关：必须在解算这一帧就保证「固化半径」存在。
    //   以前只在「建元素 / 点开关 / 读档」三处补，任一没走到就回落成按比例算 ——
    //   表现就是开关关了、拉大仍然越拉越圆（关了没反应）。这里补最后一道。
    if (L.kind == 1 && L.shape != 0 && !L.vradFollow) wiVecRadiusFix(L);
    // 位置：两种适配档，尺寸永远走同一个等比 k（两轴同值，绝不拉扁）。
    //   0 等比留白（默认）：锚点 = 画布中心 + 偏移 × k —— 整块 UI 等比缩放后居中，
    //     比例不符时四周留白，元素之间的距离与设计稿逐像素一致，结构上不会越界。
    //   1 贴边重排（真重排）：绑定格贴哪条边，就把那条边钉到画布边（边距按 k 缩放），
    //     居中的保持设计位置，多出来的空间全给空隙，最后夹边兜底 —— 只平移不缩放。
    const float wa = L.res.angW * kPi / 180.0f;
    const float ca = cosf(wa), sa = sinf(wa);
    const float lx = (0.5f - ax) * L.res.w, ly = (0.5f - ay) * L.res.h;
    if (absMode) {
        const Vec2 ap(L.dx, L.dy);             // 绝对坐标（老档）：世界坐标直给
        L.res.cx = ap.x + lx * ca - ly * sa;
        L.res.cy = ap.y + lx * sa + ly * ca;
    } else if (P && P->res.ok) {
        // ★子级（有父级、又不归容器解算）：位置 = 父级世界中心 + 「子级 − 父级」设计稿像素差 × **整体等比 k**，
        //   整体再绕父级中心按「父级世界角度」转一下（父级转了，子级跟着绕过去，不是原地自转）。
        //   · k = min(画布宽/1920, 画布高/1080) —— 和解算尺寸用的是**同一个** k。
        //     子级偏移跟着父级框一起等比缩，绝不按轴拉：4:3 用分轴比例会把子级在竖向撑开
        //     （父级没变、子级间距变大 = 用户报的「子级缩放问题」）。
        //   · 父级走到哪它就跟到哪 —— 非居中绑定也跟（这才是「子级跟随父级」）。
        //   · 16:9 时 k = 1，公式退化成「画板中心 + 自己的偏移」，与改造前逐像素一致，老档不动。
        float qax = 0.5f, qay = 0.5f;
        wiAncFrac(P->grid, P->anch, qax, qay);
        const float gx = L.dx + (0.5f - ax) * L.w;       // 子级中心：设计稿像素（相对画板中心）
        const float gy = L.dy + (0.5f - ay) * L.h;
        const float hx = P->dx + (0.5f - qax) * P->w;    // 父级中心：同一口径
        const float hy = P->dy + (0.5f - qay) * P->h;
        const float pa = P->res.angW * kPi / 180.0f;
        const float pca = cosf(pa), psa = sinf(pa);
        const float ox = (gx - hx) * k, oy = (gy - hy) * k;
        L.res.cx = P->res.cx + ox * pca - oy * psa;
        L.res.cy = P->res.cy + ox * psa + oy * pca;
        // 反算（拖动/跟随）要用的父级坐标系：父级中心与世界角度，父级中心的设计值也留一份
        L.res.pcx = P->res.cx;  L.res.pcy = P->res.cy;
        L.res.pang = P->res.angW;
        L.res.pgx = hx;         L.res.pgy = hy;
        L.res.childRel = true;
    } else {
        // 顶层：居中 = 等比留白（d×k）；非中心 = 贴真实画布边 + 绝对距离（见 wiAxisPos）
        const Vec2 ap(kWIEditArtCenter.x + wiAxisPos(L.dx, ax, aSz.x, (float)kWIEditArtW, k, L.absDx, L.res.w),
                      kWIEditArtCenter.y + wiAxisPos(L.dy, ay, aSz.y, (float)kWIEditArtH, k, L.absDy, L.res.h));
        L.res.cx = ap.x + lx * ca - ly * sa;
        L.res.cy = ap.y + lx * sa + ly * ca;
    }
    L.res.ok = true;
    L.res.busy = false;
}

// 子级跟随（唯一实现）：父级移动时，把子级的 dx/dy 按父级「设计位移」同步搬过去。
//   子级 dx/dy 存的是**画板绝对设计坐标**（相对画板中心），与父级同一坐标系 ——
//   要保持「子级相对父级的设计偏移」不变，父级 dx/dy 变多少，子级 dx/dy 就得跟多少。
//   否则解算 childRel 分支里的 (子级设计中心 − 父级设计中心) 会互相抵消，子级原地不动。
//   · 只搬位置（dx/dy），不碰尺寸（父级拉伸不碰子级，用户口径 2026-11-28）。
//   · 转向不用搬：解算 childRel 分支已按父级世界角度把「子级−父级」偏移绕父级转过去。
//   · 容器子级（滚轮/沙盘/分割线/折叠卡/折叠框架）的 dx/dy 是容器内局部坐标，
//     位置由容器解算自带跟随，这里一律不碰（否则会被父级世界位移误搬）。
//   · 按「父在前、子在后」顺序一趟传到底（N 级）：父级刚搬完，子级立刻读到新基准。
//   换父级时由 wiEditSyncLayers 清 pInit —— 第一帧只记基准、不搬，避免「刚挂上去就跳」。
void wiChildrenFollow(State& st) {
    for (auto& L : st.wiLayers) {
        if (L.parentId < 0) { L.pInit = false; continue; }
        State::WILayer* P = wiFindParent(st, L);
        if (!P) { L.pInit = false; continue; }
        if (wiLayerIsContainer(*P)) { L.pInit = false; continue; }   // 容器内局部坐标，解算自带跟随
        if (!L.pInit) {                       // 第一帧 / 换父级后：只记基准，不搬
            L.pwx = P->dx;
            L.pwy = P->dy;
            L.pInit = true;
            continue;
        }
        const float ddx = P->dx - L.pwx;
        const float ddy = P->dy - L.pwy;
        if (fabsf(ddx) > 1e-3f || fabsf(ddy) > 1e-3f)
            { L.dx += ddx; L.dy += ddy; }
        L.pwx = P->dx;
        L.pwy = P->dy;
    }
}

// 每帧（以及每次输入前）重算一遍；O(n)，元素数量在几十个量级
void wiLayoutResolve(State& st) {
    for (auto& L : st.wiLayers) {
        L.res.ok = false;
        L.res.busy = false;
        L.res.nested = false;
        L.res.angW = wiAngChain(st, L.id);   // 朝向：自己 + 所有祖先（唯一口径）
    }
    for (auto& L : st.wiLayers) wiResolveLayer(st, L, 0);
    // 滚轮容器：内容范围 / 夹模拟偏移 / 把偏移施加到后代 res（「滚后」几何，绘制+命中+拖拽共用）。
    // 必须放在全部解算之后：内容要用未滚动的 res 量；之后所有读取 res 的地方拿到的就是滚后位置。
    wiScrollSync(st);
    // 沙盘元素（主画板预览）：画面平移偏移同样施到后代 res（拖动沙盘 = 移画面，不动元素位置）。
    wiSandboxViewSync(st);
}

// 换网格（3×3 ↔ 5×5）时锚点就近换算：按原「上/左 比例」落最近的点，元素不跳格
int wiAncRemap(int fromGrid, int anch, int toGrid) {
    float ax = 0.5f, ay = 0.5f;
    wiAncFrac(fromGrid, anch, ax, ay);
    const int n = (toGrid == 5) ? 5 : 3;
    const int col = (int)(ax * (float)(n - 1) + 0.5f);   // 0..1 → 最近格（ax 恒 ≥ 0）
    const int row = (int)(ay * (float)(n - 1) + 0.5f);
    return std::min(n - 1, std::max(0, row)) * n + std::min(n - 1, std::max(0, col));
}

// 「演示窗口比例」的档名与尺寸：**只给【演示】预览用**，编辑画布永远是 1920×1080。
//   用户口径 2026-12-06：删掉「改画布比例」那套（它会把整页布局带偏），但演示要看得到别比例。
const char* wiSbRatioName(int i) {
    static const char* const kNames[kSbRatioN] = {
        u8"跟随当前窗口", u8"16:9", u8"16:10", u8"4:3", u8"21:9" };
    return kNames[(i >= 0 && i < kSbRatioN) ? i : 0];
}

// 该比例的演示画布尺寸（0 档只是占位，真值在 wiDemoArtSize 里按显示区算）。
//   基准只是设计像素的尺子，不代表最终分辨率：同比例下 1280×720 与 2560×1440 排出来一模一样。
Vec2 wiSbRatioSize(int i) {
    static const Vec2 kSize[kSbRatioN] = {
        Vec2(1920.0f, 1080.0f),    // 0 跟随当前窗口（占位）
        Vec2(1920.0f, 1080.0f),    // 16:9
        Vec2(1920.0f, 1200.0f),    // 16:10
        Vec2(1920.0f, 1440.0f),    // 4:3
        Vec2(1920.0f, 823.0f) };   // 21:9
    return kSize[(i >= 0 && i < kSbRatioN) ? i : 0];
}

// 【演示】画布 = 「这一页存档的画布」（size 行）按「演示窗口比例」换算的模拟窗口画布：
//   16:9 档 = 画布原样（页就是 16:9 存的，演示 = 页本来的样子）；
//   别的档 = 在 16:9 画布上按那一档比例算出的模拟窗口画布（4:3 → 1920×1440……），
//   贴边的元素按非中心绑定的公式真的贴到那块画布的边上 —— 演示的就是模拟窗口。
//   0「跟随当前窗口」= 当前程序窗口本身的比例（winW×winH）。
Vec2 wiDemoArtSize(WindowInstance& win) {
    State* st = win.findState<State>();
    const int ratio = st ? st->sbRatio : 1;
    if (ratio == 1) return wiEditArtSizeNow(win);            // 16:9 档 = 编辑画布原样
    const float bw = (float)kWIEditArtW, bh = (float)kWIEditArtH;
    float a = bw / bh;
    if (ratio == 0) {
        const float ww = (float)g_uiCtx.winW, wh = (float)g_uiCtx.winH;
        if (ww > 32.0f && wh > 32.0f) a = ww / wh;           // 跟随程序窗口
    } else {
        const Vec2 base = wiSbRatioSize(ratio);
        if (base.x > 1.0f && base.y > 1.0f) a = base.x / base.y;
    }
    if (a < 0.2f || a > 5.0f) a = bw / bh;
    if (a >= bw / bh) return Vec2(bw, bw / a);               // 更宽（含 21:9）：画布高不变
    return Vec2(bh * a, bh);                                 // 更方（4:3/16:10）：画布宽不变
}

// 这一帧的布局页画幅：
//   · 非 16:9 档（模拟演示）= wiDemoArtSize（模拟窗口画布）：贴边元素按绑定公式摆到
//     模拟窗口的边上 —— 这是「预测这个比例下按钮会显示在哪」的唯一来源；
//   · 16:9 档 / 单独编辑容器内部 = 编辑画布（恒 1920×1080 / 容器自己的取景框）。
//   演示档不许改布局：画布尺寸只能在这里读，别处不许用演示尺寸反算 dx/dy。
Vec2 wiEditArtSizeNow(WindowInstance& win) {
    State* st = win.findState<State>();
    wiSetPageFit(st ? st->pageFit : 0);      // 适配档跟着页走（解算唯一入口）
    if (st && st->sbRatio != 1 && st->wiEditRoots.empty()) {
        g_wiArtSize = wiDemoArtSize(win);    // 模拟窗口画布
        return g_wiArtSize;
    }
    g_wiArtSize = Vec2(kWIEditArtW, kWIEditArtH);
    return g_wiArtSize;
}

} // namespace modpage
} // namespace ui
