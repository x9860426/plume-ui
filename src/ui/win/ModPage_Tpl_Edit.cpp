// ModPage_Tpl_Edit.cpp：ModPage_Tpl.cpp 按功能区拆分（2026-12-03）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "core/Num.h"    // parseFloat：输入框数值解析单源
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）
#include <cstring>        // memcmp：四角圆润是否被改过

namespace ui {
namespace modpage {

// ================== 交互模板（kind 3）==================
// 模板表（名字 / 默认尺寸 / 默认文字 / 分段数 / 属性面板出哪些行）与绘制实现
// 都在系统控件库 wctl（`wctl::ctlDef` / `wctl::drawCtl`），本页只留「游戏内 ID」
// 别名 + 只读转发，禁止在这里再抄一份表或自己拼图元。
const wctl::CtlDef& wiTplDef(int tpl) { return wctl::ctlDef(tpl); }

// 这块的父级也在「多选组」里吗？在 → 它的位置由父级解算带出来（相对父级），
//   集体缩放/旋转/移动**不能再单独搬它**，否则就是搬两遍（坐标成倍跳）。
static bool wiParentInGroup(const State& st, const State::WILayer& L) {
    if (L.parentId < 0) return false;
    for (int id : st.wiGroupIds) if (id == L.parentId) return true;
    return false;
}

void wiEditEditSel(State& st) {
    if (st.wiMulti && st.wiMultiIds.size() >= 2) {
        st.wiGroupEditOpen = true;
        st.elemProp.open = false;              // 单块属性面板让位
        st.wiGiz = 0;
        st.tip = u8"集体编辑：对齐 / 等间距（点面板外收起）";
        return;
    }
    wiEditOpenProp(st);
}

// 「多选」按钮：开/关多选；开着时点元素 = 加入/移出选择，不再拖动
void wiEditToggleMulti(State& st) {
    st.wiMulti = !st.wiMulti;
    st.wiMultiIds.clear();
    st.wiGroupEditOpen = false;               // 切换多选：集体编辑面板收起
    if (st.wiMulti && st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size())
        st.wiMultiIds.push_back(st.wiLayers[(size_t)st.wiGizSel].id);
}

bool wiEditIsMulti(const State& st, int id) {
    for (int v : st.wiMultiIds) if (v == id) return true;
    return false;
}

// 按钮条命中：唯一入口（渲染/点击都读 wiGizBarRects 这一份矩形），返回 0..7，没中 = -1
//   锚 = 多选组外框 / 主选中块（主选中被点空白清掉时退到多选里第一块）→ 多选期间条子常在
//   7 = 沙盘的「锁」钮（只有锚元素是沙盘才有）
int wiEditBarHit(const SandboxHandle& h, const State& st, const Vec2& m) {
    const int anchorIdx = wiBarAnchorIdx(st);
    if (anchorIdx < 0) return -1;
    Vec2 amn, amx;
    if (!wiBarAnchorBox(st, amn, amx)) return -1;
    const State::WILayer& S = st.wiLayers[(size_t)anchorIdx];
    const bool canEnter = wiLayerCanEnter(st, S) && S.id != wiEditRootId(st);
    const bool isSandbox = (S.kind == 3 && S.tpl == wctl::CTL_SANDBOX);
    Rect bar[8];
    wiGizBarRectsBox(h, amn, amx, g_uiCtx.scale, bar, isSandbox);
    for (int i = 0; i < 8; i++) {
        if (i == 6 && !canEnter) continue;   // 进不去 → 「进入」钮不可点
        if (i == 7 && !isSandbox) continue;  // 只有沙盘有「锁」钮
        if (bar[i].contains(m)) return i;
    }
    return -1;
}

// 按钮条动作派发：唯一入口（改行为只改这里，渲染和命中都不认识动作）
static int  wiGroupHandleHit(const State& st, const SandboxHandle& h, const Vec2& m);
static bool wiGroupGizBegin(State& st, const SandboxHandle& h, const Vec2& m, int handle);
bool wiEditBarDispatch(State& st, WindowInstance& win, const SandboxHandle& h,
                              int idx, const Vec2& m) {
    if (idx < 0 || idx >= 8) return false;
    // 被分割线接管的子级：位置尺寸由分割线算，移动/旋转都不开放（复制/删除/编辑/多选/进入照常）。
    if (idx == 4 || idx == 5) {
        if (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size() &&
            wiLayerBoundToSplit(st, st.wiLayers[(size_t)st.wiGizSel])) {
            st.tip = u8"这个子级的位置和大小由分割线接管（拖动分割线的缝来改）";
            return true;
        }
    }
    // 主页面容器本体与普通元素一致：移动/拉伸/旋转都开放；只有内部编辑根由 wiGizBegin 兜底锁死。
    switch (idx) {
    case 0: wiEditDuplicateSel(st);                     break;  // 复
    case 1: wiEditDeleteSel(st);                        break;  // 删
    case 2: wiEditEditSel(st);                          break;  // 编辑 → 属性面板
    case 3: wiEditToggleMulti(st);                      break;  // 多选开关
    case 4: wiGizBegin(st, h, m, st.wiGizSel, 1, -1);   break;  // 移动（多选 = 整组一起走）
    case 5:                                             // 旋转：多选 ≥2 = 整组绕组中心转
        if (st.wiMulti && st.wiMultiIds.size() >= 2) {
            Vec2 gmn, gmx;
            if (wiGroupFrameGet(st, gmn, gmx)) { wiGroupGizBegin(st, h, m, 8); break; }
        }
        wiGizBegin(st, h, m, st.wiGizSel, 3, -1);
        break;
    case 6: {                                            // 进入：只对「容器 / 有子元素」的元素开放
        if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) break;
        const State::WILayer& L = st.wiLayers[(size_t)st.wiGizSel];
        if (!st.wiEditRoots.empty() && st.wiEditRoots.back() == L.id) {
            st.tip = u8"已经在这一层里了";
            break;
        }
        if (!wiLayerCanEnter(st, L)) {                   // 叶子元素没有内部可编辑
            st.tip = u8"「" + L.name + u8"」没有内部内容可编辑";
            break;
        }
        wiEditEnterContainer(st);
        st.tip = std::string(u8"已进入「") + L.name + u8"」单独编辑 · 顶部【✕ 退出】返回";
        break;
    }
    case 7: {                                            // 锁（只有沙盘有）：开 = 拖沙盘本体正常移动元素；关 = 拖沙盘本体移里面画面
        if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) break;
        const State::WILayer& L = st.wiLayers[(size_t)st.wiGizSel];
        if (!(L.kind == 3 && L.tpl == wctl::CTL_SANDBOX)) break;
        st.wiSandboxLock = !st.wiSandboxLock;
        st.tip = st.wiSandboxLock ? u8"沙盘已锁定画面：直接拖动 = 正常移动沙盘元素"
                                  : u8"沙盘已解锁：直接拖动 = 移沙盘里面的画面（用下方【移动】钮移元素）";
        break;
    }
    default: return false;
    }
    return true;
}

// 多选 ≥2：组手柄命中（0..7 = 缩放八手柄，8 = 上方旋转柄，-1 = 没中）
static int wiGroupHandleHit(const State& st, const SandboxHandle& h, const Vec2& m) {
    Vec2 mn, mx;
    if (!wiGroupFrameGet(st, mn, mx)) return -1;
    const float sc = g_uiCtx.scale;
    Vec2 hw[8];
    wiGroupHandlesW(mn, mx, hw);
    const float hit = 9.0f * sc;
    for (int i = 0; i < 8; i++) {
        const Vec2 p = g_sandboxes.worldToScreen(h, hw[i]);
        if (fabsf(m.x - p.x) <= hit && fabsf(m.y - p.y) <= hit) return i;
    }
    const Vec2 rp = wiGroupRotScreen(h, mn, mx, sc);
    if (fabsf(m.x - rp.x) <= 11.0f * sc && fabsf(m.y - rp.y) <= 11.0f * sc) return 8;
    return -1;
}

// 组手柄按下 → 集体缩放(5) / 集体旋转(6)：整组成员一次性快照（中心 / 世界尺寸 / 角度）
static bool wiGroupGizBegin(State& st, const SandboxHandle& h, const Vec2& m, int handle) {
    Vec2 mn, mx;
    if (!wiGroupFrameGet(st, mn, mx)) return false;
    // 集体旋转：任一组员是容器 → 整组禁转（与单块同一份单源 wiLayerNoRotate）
    if (handle == 8) {
        for (const State::WILayer& X : st.wiLayers) {
            if (!X.visible || !wiEditIsMulti(st, X.id)) continue;
            if (wiLayerNoRotate(st, X)) {
                st.tip = wiNoRotateTip(X);
                return false;
            }
        }
    }
    st.wiGiz       = (handle == 8) ? 6 : 5;
    st.wiGizH      = (handle == 8) ? -1 : handle;
    st.wiGizPress  = m;
    st.wiGizPressW = wiScreenToWorld(h, m);
    st.wiGroupC0 = mn;
    st.wiGroupC1 = mx;
    // 缩放锚点 = 手柄对面那条边；边手柄只有一轴参与，另一轴锚在组框中点
    float sx = 0.0f, sy = 0.0f;
    if (handle != 8) wiGizDir(handle, sx, sy);
    st.wiGroupAnchor = Vec2((fabsf(sx) > 0.01f) ? (sx > 0.0f ? mn.x : mx.x) : (mn.x + mx.x) * 0.5f,
                            (fabsf(sy) > 0.01f) ? (sy > 0.0f ? mn.y : mx.y) : (mn.y + mx.y) * 0.5f);
    st.wiGroupIds.clear();
    st.wiGroupCtr.clear();
    st.wiGroupSz.clear();
    st.wiGroupAng.clear();
    st.wiGroupBase.clear();
    st.wiGroupMove = false;
    for (const State::WILayer& X : st.wiLayers) {
        if (!X.visible || !wiEditIsMulti(st, X.id)) continue;
        if (!wiEditInScope(st, X, false)) continue;
        st.wiGroupIds.push_back(X.id);
        st.wiGroupCtr.push_back(wiLayerCtr(X));
        st.wiGroupSz.push_back(wiLayerSizeNow(X));
        st.wiGroupAng.push_back(X.ang);
    }
    if (st.wiGroupIds.empty()) { st.wiGiz = 0; return false; }
    const Vec2 gc((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
    st.wiGroupAng0 = atan2f(st.wiGizPressW.y - gc.y, st.wiGizPressW.x - gc.x);
    return true;
}

// 沙盘元素（CTL_SANDBOX）：按下本体 = 开始「画面平移」（wiGiz = 7）—— 移的是沙盘里面的画面（网格+子元素），
//   不动元素位置（用户口径 2026-12-25：这个状态滑动应该移动沙盘里面画面，不是移动位置）。
//   元素位置走下方【移动】钮（wiEditBarDispatch case 4 → wiGizBegin kind=1，照旧）。
static void wiSandboxPanBegin(State& st, const SandboxHandle& h, const Vec2& m, int sel) {
    if (sel < 0 || sel >= (int)st.wiLayers.size()) return;
    wiLayoutResolve(st);
    const State::WILayer& S = st.wiLayers[(size_t)sel];
    WiSandboxView* v = wiSandboxViewOf(st, S.id);
    if (!v) { st.wiSandboxViews.push_back(WiSandboxView{ S.id, 0.0f, 0.0f }); v = &st.wiSandboxViews.back(); }
    st.wiGizSel = sel;
    st.wiLayerPick = sel;
    st.wiGiz = 7;
    st.wiGizH = -1;
    st.wiGizPress = m;
    st.wiGizPressW = wiScreenToWorld(h, m);
    st.wiGizDx = v->ox;                // 复用快照字段：记按下瞬间的画面偏移（世界单位）
    st.wiGizDy = v->oy;
}

// 手柄优先按下（**只判手柄**，不判本体 / 按钮条）：布局页按下时先于滚动条调用 ——
//   选中的滚轮容器，右中（横向容器的下中）手柄正压在滚动条轨道上，之前被滚动条先吃走 →
//   拖「调大小」变成了拖条（用户口径 2026-12-25「右边上下中间调整大小成滑动滚轮」）。
//   这里命中 = 拉伸（多选 ≥2 = 组缩放 / 组旋转）；没命中什么都不改，交回上层继续判滚动条 / 本体。
bool wiEditHandlePress(State& st, WindowInstance& win, const Vec2& m) {
    const int sel = st.wiGizSel;
    if (sel < 0 || sel >= (int)st.wiLayers.size()) return false;
    wiLayoutResolve(st);                     // 手柄位置与渲染同源
    const State::WILayer& S = st.wiLayers[(size_t)sel];
    if (!S.visible) return false;
    const SandboxHandle h = wiEditHandle(win);
    if (!h.valid) return false;
    const float sc = g_uiCtx.scale;
    const bool groupMode = st.wiMulti && st.wiMultiIds.size() >= 2;
    if (groupMode) {
        const int gh = wiGroupHandleHit(st, h, m);
        if (gh >= 0) return wiGroupGizBegin(st, h, m, gh);
        return false;
    }
    const bool bound = wiLayerBoundToSplit(st, S);
    const bool inFrame = wiLayerInFoldFrame(st, S);
    Vec2 hw[8];
    wiGizHandlesW(S, hw);
    const float hit = 8.0f * sc;
    for (int i = 0; i < 8; i++) {
        const Vec2 p = g_sandboxes.worldToScreen(h, hw[i]);
        if (fabsf(m.x - p.x) <= hit && fabsf(m.y - p.y) <= hit) {
            if (bound) { st.tip = u8"这个子级的位置和大小由分割线接管（拖动分割线的缝来改）"; return true; }
            if (inFrame) { st.tip = u8"这个折叠卡片由折叠框架自动排序，不能拉伸"; return true; }
            wiGizBegin(st, h, m, sel, 2, i);
            if (st.wiPlacePending) st.wiPlaceBaseScale = st.wiPlaceScale;
            return true;
        }
    }
    return false;
}

// 已选中块「优先」按下：只看当前这一块的手柄 / 按钮条 / 本体。
// 用户口径 2026-11-25：编辑模式下选中后拖动，不能被压在它上面的面板抢走 ——
// 选中的意思就是要动它，所以这一下先给元素，面板让一次。
bool wiEditSelectedPress(State& st, WindowInstance& win, const Vec2& m) {
    if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) return false;
    wiLayoutResolve(st);                     // 入场先解算（手柄/按钮条都用本帧几何）
    const State::WILayer& S = st.wiLayers[(size_t)st.wiGizSel];
    if (!S.visible) return false;
    const SandboxHandle h = wiEditHandle(win);
    if (!h.valid) return false;
    const float sc = g_uiCtx.scale;

    // 待定放置：优先命中「确定 / 取消」按钮条（替代原 7 按钮条）
    if (st.wiPlacePending) {
        const int pb = wiPlaceBarHit(h, st, m);
        if (pb == 0) { wiPlaceCommit(st); return true; }
        if (pb == 1) { wiPlaceCancel(st);  return true; }
    }
    const int bhit = wiEditBarHit(h, st, m);          // 按钮条
    if (bhit >= 0) return wiEditBarDispatch(st, win, h, bhit, m);

    // 多选 ≥2 = 集体编辑：先判整组外框手柄（集体缩放 / 集体旋转），单块手柄不再出场
    const bool groupMode = st.wiMulti && st.wiMultiIds.size() >= 2;
    if (groupMode) {
        const int gh = wiGroupHandleHit(st, h, m);
        if (gh >= 0) return wiGroupGizBegin(st, h, m, gh);
    }

    // 被分割线接管的子级：位置尺寸由分割线算，点它只提示，不进入移动/拉伸。
    // 注意：只有真的点到它本体/手柄才拦；点空白必须放行（否则层级面板关不掉、也退不出选中）。
    const bool bound = wiLayerBoundToSplit(st, S);
    // 八手柄拉伸；内部编辑根由 wiGizBegin 兜底锁死。（集体编辑时单块手柄不出场）
    if (!groupMode) {
        Vec2 hw[8];
        wiGizHandlesW(S, hw);
        const float hit = 8.0f * sc;
        for (int i = 0; i < 8; i++) {
            const Vec2 p = g_sandboxes.worldToScreen(h, hw[i]);
            if (fabsf(m.x - p.x) <= hit && fabsf(m.y - p.y) <= hit) {
                if (bound) { st.tip = u8"这个子级的位置和大小由分割线接管（拖动分割线的缝来改）"; return true; }
                wiGizBegin(st, h, m, st.wiGizSel, 2, i);
                if (st.wiPlacePending) {          // 待定拉伸：记下按下瞬间的整套倍率当基准
                    st.wiPlaceBaseScale = st.wiPlaceScale;
                }
                return true;
            }
        }
    }
    // 分割线：先判缝（拖缝），别把缝当成本体移动。
    if (wiDivSeamBegin(st, h, m, st.wiGizSel)) return true;
    // 本体按下：进入移动。
    if (wiLayerHitWorld(S, wiScreenToWorld(h, m))) {
        if (bound) { st.tip = u8"这个子级的位置和大小由分割线接管（拖动分割线的缝来改）"; return true; }
        // 沙盘元素：本体按下/滑动 = 移沙盘里面的画面（不是移动元素位置；位置走下方【移动】钮）
        //   按钮条【锁】开启（wiSandboxLock）时不再平移画面 → 走普通移动（wiGizBegin kind=1）
        if (S.kind == 3 && S.tpl == wctl::CTL_SANDBOX && !st.wiSandboxLock) {
            wiSandboxPanBegin(st, h, m, st.wiGizSel);
            return true;
        }
        // 多选里点「已选中」的这块：按住拖 = 整组移动；没拖就松手 = 从多选摘掉（见 releaseModPage）
        if (st.wiMulti && wiEditIsMulti(st, S.id)) st.wiToggleOffId = S.id;
        wiGizBegin(st, h, m, st.wiGizSel, 1, -1);
        return true;
    }
    return false;
}

// 按下：手柄 → 拉伸；上面 4 枚（复制/删除/编辑/多选）、下面 2 枚（移动/删除）；
// 元素本体 → 选中并移动（多选模式下 = 加入/移出选择）。返回 true = 这一下归画板
bool wiEditGizmoPress(State& st, WindowInstance& win, const Vec2& m) {
    const SandboxHandle h = wiEditHandle(win);
    if (!h.valid) return false;
    wiLayoutResolve(st);                   // 命中前解算（手柄位置与渲染同源）
    const float sc = g_uiCtx.scale;
    st.wiToggleOffId = -1;                 // 新的一下按下：上一枚「单击摘多选」作废

    // 按钮条先判：多选期间条子挂在组外框 / 多选第一块上，主选中被清掉也照样能点
    {
        const int bhit = wiEditBarHit(h, st, m);
        if (bhit >= 0) {
            if (st.wiGizSel < 0) st.wiGizSel = wiBarAnchorIdx(st);
            return wiEditBarDispatch(st, win, h, bhit, m);
        }
    }

    if (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size() &&
        st.wiLayers[(size_t)st.wiGizSel].visible) {
        const State::WILayer& L = st.wiLayers[(size_t)st.wiGizSel];
        const bool bound = wiLayerBoundToSplit(st, L);
        const bool inFrame = wiLayerInFoldFrame(st, L);
        // 多选 ≥2 = 集体编辑：整组外框手柄优先（缩放 / 旋转），单块手柄让位
        const bool groupMode = st.wiMulti && st.wiMultiIds.size() >= 2;
        if (groupMode) {
            const int gh = wiGroupHandleHit(st, h, m);
            if (gh >= 0) return wiGroupGizBegin(st, h, m, gh);
        }
        if (!groupMode) {
            Vec2 hw[8];
            wiGizHandlesW(L, hw);
            const float hit = 8.0f * sc;
            for (int i = 0; i < 8; i++) {
                const Vec2 p = g_sandboxes.worldToScreen(h, hw[i]);
                if (fabsf(m.x - p.x) <= hit && fabsf(m.y - p.y) <= hit) {
                    if (bound) { st.tip = u8"这个子级的位置和大小由分割线接管（拖动分割线的缝来改）"; return true; }
                    if (inFrame) { st.tip = u8"这个折叠卡片由折叠框架自动排序，不能拉伸"; return true; }
                    wiGizBegin(st, h, m, st.wiGizSel, 2, i);
                    return true;
                }
            }
        }
    }
    // 元素本体：从最上层（后加的在上）往下找
    const Vec2 wp = wiScreenToWorld(h, m);
    for (int i = (int)st.wiLayers.size() - 1; i >= 0; i--) {
        const State::WILayer& Lh = st.wiLayers[(size_t)i];
        if (!Lh.visible) continue;             // 隐藏元素不参与命中（彻底不可交互）
        if (!wiEditInScope(st, Lh, false)) continue;   // 作用域外的元素不参与命中
        if (wiLayerFoldedAway(st, Lh)) continue;        // 被折叠卡片收起的后代：不参与命中
        if (!wiLayerHitWorld(Lh, wp)) continue;
        // 待定放置：整套是一个「虚拟区域」——点到任何一块（底板或控件）都归并到区域本体（底板），
        // 不单独选中控件（避免「不知道绑定什么」的散乱选中 + 复制乱七八糟）。
        if (st.wiPlacePending && st.wiPlaceRootIdx >= 0 && st.wiPlaceRootIdx < (int)st.wiLayers.size()) {
            bool inGroup = false;
            for (int gid : st.wiPlaceIds) if (gid == Lh.id) { inGroup = true; break; }
            if (inGroup) {
                st.wiGizSel = st.wiPlaceRootIdx;
                st.wiLayerPick = st.wiPlaceRootIdx;
                wiGizBegin(st, h, m, st.wiPlaceRootIdx, 1, -1);
                return true;
            }
        }
        // 分割线：先判缝（拖缝）——被外层分割线接管的嵌套分割线，也优先允许拖它自己的缝。
        if (wiDivSeamBegin(st, h, m, i)) return true;
        // 被分割线接管的子级：仍可选中（改色/改名/进属性面板），但不进入移动（位置尺寸由分割线算）。
        if (wiLayerBoundToSplit(st, Lh)) {
            st.wiGizSel = i;
            st.wiLayerPick = i;
            st.tip = u8"这个子级的位置和大小由分割线接管（拖动分割线的缝来改）";
            return true;
        }
        // 折叠框架：透明命中——点击若落在某个子折叠卡片上 → 透传给子级；否则才选中框架本体。
        if (Lh.kind == 3 && Lh.tpl == wctl::CTL_FOLD_FRAME) {
            bool overChild = false;
            for (const State::WILayer& C : st.wiLayers) {
                if (C.parentId != Lh.id || !C.visible) continue;
                if (wiLayerHitWorld(C, wp)) { overChild = true; break; }
            }
            if (overChild) continue;             // 透传给子级（循环继续往下命中它）
            st.wiGizSel = i;
            st.wiLayerPick = i;
            wiGizBegin(st, h, m, i, 1, -1);
            return true;
        }
        // 折叠卡：点标题条 = 切换展开/折叠（有交互效果），不进入选中/移动。
        if (Lh.kind == 3 && Lh.tpl == wctl::CTL_FOLD && wiFoldHeadHit(Lh, wp)) {
            State::WILayer& F = st.wiLayers[(size_t)i];
            const bool open = F.ctlParams.num(wctl::P_FOLD_OPEN, 1.0f) > 0.5f;
            F.ctlParams.setNum(wctl::P_FOLD_OPEN, open ? 0.0f : 1.0f);
            st.wiGizSel = i;
            st.wiLayerPick = i;
            st.wiGiz = 0;
            st.tip = open ? u8"已折叠 · 点标题条展开" : u8"已展开 · 点标题条折叠";
            wiLayoutResolve(st);
            return true;
        }
        // 折叠框架子级（折叠卡片）：位置/宽度由框架自动排序接管，只选中、不移动/拉伸。
        if (wiLayerInFoldFrame(st, Lh)) {
            st.wiGizSel = i;
            st.wiLayerPick = i;
            st.wiGiz = 0;
            st.tip = u8"这个折叠卡片由折叠框架自动排序（点标题条折叠/展开）";
            return true;
        }
        // 沙盘元素：拖本体 = 平移沙盘里面的画面（模拟沙盘操作），不是移动元素位置（位置走下方【移动】钮）。
        //   按钮条【锁】开启（wiSandboxLock）时不再平移画面 → 落到下面容器分支走普通移动
        if (Lh.kind == 3 && Lh.tpl == wctl::CTL_SANDBOX && !st.wiSandboxLock) {
            wiSandboxPanBegin(st, h, m, i);
            return true;
        }
        if (wiLayerIsContainer(Lh)) {
            // 主页面：容器本体可选中并拖动；八手柄拉伸/旋转走上面的选中路径，与普通元素一致。
            // 进入内部后根容器已被 wiEditInScope 排除，兜底在 wiGizBegin。
            st.wiGizSel = i;
            st.wiLayerPick = i;
            wiGizBegin(st, h, m, i, 1, -1);
            return true;
        }
        if (st.wiMulti) {                      // 多选：没选中的点一下 = 加入；已选中的按住 = 整组拖
            const int id = st.wiLayers[(size_t)i].id;
            bool found = false;
            for (int v : st.wiMultiIds) if (v == id) { found = true; break; }
            if (!found) {
                st.wiMultiIds.push_back(id);
                st.wiGizSel = i;
                return true;
            }
            // 已经在组里：按住它就是「整组统一移动」，父子跟随不再额外叠加；
            // 没拖就松手 = 从多选摘掉（用户口径 2026-12-07「再次点击选中选项无法取消」）
            st.wiToggleOffId = id;
            wiGizBegin(st, h, m, i, 1, -1);
            return true;
        }
        wiGizBegin(st, h, m, i, 1, -1);
        return true;
    }
    return false;
}

// 拖动：移动 / 拉伸 / 旋转（都基于按下瞬间的快照算，不做增量累加）
bool wiEditGizmoDrag(State& st, WindowInstance& win, const Vec2& m) {
    if (st.wiGiz == 0) return false;
    const bool groupGiz = (st.wiGiz == 5 || st.wiGiz == 6);   // 集体缩放 / 集体旋转
    if (!groupGiz && (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size())) { st.wiGiz = 0; return false; }
    const SandboxHandle h = wiEditHandle(win);
    if (!h.valid) { st.wiGiz = 0; return false; }
    if (groupGiz && st.wiGroupIds.empty()) { st.wiGiz = 0; return false; }
    // 一次拖动只压一份「拖动前」快照：撤销 = 退回这次拖动之前（拖拽全程不重复入栈）。
    // 鼠标还没动就不压：点一下手柄再松手不该在历史里留一步空操作。
    if (!st.wiDragSnapDone &&
        (fabsf(m.x - st.wiGizPress.x) > 0.5f || fabsf(m.y - st.wiGizPress.y) > 0.5f))
        wiDocUndoPush(st);
    State::WILayer& L = st.wiLayers[(size_t)std::max(0, std::min(st.wiGizSel, (int)st.wiLayers.size() - 1))];
    const Vec2 w = wiScreenToWorld(h, m);

    if (st.wiGiz == 7) {                       // 沙盘画面平移：改沙盘视图偏移（元素 dx/dy 不动）
        WiSandboxView* v = wiSandboxViewOf(st, L.id);
        if (!v) { st.wiGiz = 0; return true; }
        v->ox = st.wiGizDx + (w.x - st.wiGizPressW.x);
        v->oy = st.wiGizDy + (w.y - st.wiGizPressW.y);
        wiLayoutResolve(st);                   // wiSandboxViewSync 把偏移施到沙盘后代（子元素跟着画面走）
        return true;
    }
    if (st.wiGiz == 5) {                       // 集体缩放：整组按锚点（手柄对面）等比/自由缩放
        const Vec2 mn = st.wiGroupC0, mx = st.wiGroupC1;
        const Vec2 anchor = st.wiGroupAnchor;
        float sx = 0.0f, sy = 0.0f;
        wiGizDir(st.wiGizH, sx, sy);
        const float startX = (sx > 0.0f) ? mx.x : mn.x;
        const float startY = (sy > 0.0f) ? mx.y : mn.y;
        const float kx = (fabsf(sx) > 0.01f)
            ? std::max(0.05f, (w.x - anchor.x) / ((fabsf(startX - anchor.x) > 1e-3f) ? (startX - anchor.x) : 1e-3f))
            : 1.0f;
        const float ky = (fabsf(sy) > 0.01f)
            ? std::max(0.05f, (w.y - anchor.y) / ((fabsf(startY - anchor.y) > 1e-3f) ? (startY - anchor.y) : 1e-3f))
            : 1.0f;
        // ① 先改尺寸（res 还是旧解算值，尺寸统一用快照反算，不依赖中间态）
        for (size_t k = 0; k < st.wiGroupIds.size(); k++) {
            for (State::WILayer& G : st.wiLayers) {
                if (G.id != st.wiGroupIds[k]) continue;
                const float ks = wiLayerScaleNow(G);   // 该块「设计 → 世界」比例（容器内跟容器走）
                G.w = std::max(16.0f, st.wiGroupSz[k].x * kx / std::max(1e-4f, ks));
                G.h = std::max(16.0f, st.wiGroupSz[k].y * ky / std::max(1e-4f, ks));
                break;
            }
        }
        wiLayoutResolve(st);                       // 尺寸落定 → 解算给出新的世界尺寸，供中心反算
        // ② 再摆中心：组内相对锚点的偏移按 kx/ky 放大
        for (size_t k = 0; k < st.wiGroupIds.size(); k++) {
            for (State::WILayer& G : st.wiLayers) {
                if (G.id != st.wiGroupIds[k]) continue;
                if (wiParentInGroup(st, G)) break;         // 父级在组里：交给父级带走，不重复搬
                const Vec2 c0 = st.wiGroupCtr[k];
                const Vec2 nc(anchor.x + (c0.x - anchor.x) * kx,
                              anchor.y + (c0.y - anchor.y) * ky);
                wiLayerSetCenter(G, nc);
                if (G.parentId >= 0) G.pInit = false;   // 父子都在组里：别让跟随再补一次
                break;
            }
        }
        wiLayoutResolve(st);
        return true;
    }
    if (st.wiGiz == 6) {                       // 集体旋转：整组绕「组外框中心」一起转
        const Vec2 gc((st.wiGroupC0.x + st.wiGroupC1.x) * 0.5f,
                      (st.wiGroupC0.y + st.wiGroupC1.y) * 0.5f);
        const float a1 = atan2f(w.y - gc.y, w.x - gc.x);
        float delta = (a1 - st.wiGroupAng0) * 180.0f / kPi;
        const float ca = cosf(delta * kPi / 180.0f), sa = sinf(delta * kPi / 180.0f);
        for (size_t k = 0; k < st.wiGroupIds.size(); k++) {
            for (State::WILayer& G : st.wiLayers) {
                if (G.id != st.wiGroupIds[k]) continue;
                if (wiParentInGroup(st, G)) break;         // 父级在组里：跟着父级转，不重复搬
                if (wiLayerNoRotate(st, G)) break;   // 滚轮容器禁转（兜底：不写它的角度）
                float ang = st.wiGroupAng[k] + delta;
                while (ang < 0.0f) ang += 360.0f;
                while (ang >= 360.0f) ang -= 360.0f;
                G.ang = ang;                                   // 先定角，中心反算要用新角度做锚点补偿
                const Vec2 d(st.wiGroupCtr[k].x - gc.x, st.wiGroupCtr[k].y - gc.y);
                const Vec2 nc(gc.x + d.x * ca - d.y * sa,
                              gc.y + d.x * sa + d.y * ca);
                wiLayerSetCenter(G, nc);
                if (G.parentId >= 0) G.pInit = false;
                break;
            }
        }
        wiLayoutResolve(st);
        return true;
    }

    if (st.wiGiz == 1) {                       // 移动
        wiLayoutResolve(st);                   // 先解算：拿本帧参考框比例反算
        const float ddx = w.x - st.wiGizPressW.x;
        const float ddy = w.y - st.wiGizPressW.y;
        if (st.wiGroupMove && !st.wiGroupIds.empty()) {
            // 整组统一移动：每块都 = 按下时的自己 + 同一个 delta（各按自己的参考框比例反算）
            for (size_t k = 0; k < st.wiGroupIds.size(); k++) {
                for (State::WILayer& G : st.wiLayers) {
                    if (G.id != st.wiGroupIds[k]) continue;
                    if (wiParentInGroup(st, G)) break;     // 父级也在组里：只搬父级，子级由解算跟随
                    const float gkx = G.res.ok ? G.res.rsx
                                               : (G.posMode == 0 ? wiArtKx() : 1.0f);
                    const float gky = G.res.ok ? G.res.rsy
                                               : (G.posMode == 0 ? wiArtKy() : 1.0f);
                    G.dx = st.wiGroupBase[k].x + ddx / std::max(1e-4f, gkx);
                    G.dy = st.wiGroupBase[k].y + ddy / std::max(1e-4f, gky);
                    // 整组里「父 + 子」都在：子级已按同一 delta 走过，重置基准，
                    // 下一帧父子跟随不会补第二次（会双倍位移）
                    if (G.parentId >= 0) G.pInit = false;
                    break;
                }
            }
            wiLayoutResolve(st);
            return true;
        }
        {   // 拖动结果反算：世界位移 ÷ 这根轴的比例（居中 = k；非中心贴边 = 画布/设计）
            const float kx = L.res.nested ? (L.res.ok ? L.res.rsx : std::max(1e-4f, wiArtKx()))
                                          : wiAxisStepK(L, false);
            const float ky = L.res.nested ? (L.res.ok ? L.res.rsy : std::max(1e-4f, wiArtKy()))
                                          : wiAxisStepK(L, true);
            L.dx = st.wiGizDx + ddx / std::max(1e-4f, kx);
            L.dy = st.wiGizDy + ddy / std::max(1e-4f, ky);
            // 待定放置：拖底板 = 移动整套（虚拟区域中心跟着走，控件按中心重算；无父子绑定）
            if (st.wiPlacePending && st.wiGizSel == st.wiPlaceRootIdx) {
                st.wiPlaceCX = L.dx;
                st.wiPlaceCY = L.dy;
                wiPlaceApply(st);
                return true;
            }
        }
        wiLayoutResolve(st);
        return true;
    }
    if (st.wiGiz == 4) {                       // 拖缝：改 splitRatio（0.05..0.95）
        wiLayoutResolve(st);                   // 先解算：拿本帧分割线框几何
        const Vec2 c  = wiLayerCtr(L);
        const Vec2 sz = wiLayerSizeNow(L);
        const float a = wiLayerAngW(L) * kPi / 180.0f;
        const bool vertical = ((int)L.ctlParams.num(wctl::P_DIV_DIR, 0.0f) == 0);
        const float dx = w.x - c.x, dy = w.y - c.y;
        const float ca = cosf(a), sa = sinf(a);
        const float lx =  dx * ca + dy * sa;
        // 与布局解算同一份：两片 = (整块-缝) 按比例分，鼠标沿轴向反解比例（缝宽不占比例）
        const float seam = wctl::kSplitSeamDesign * (sz.x / std::max(1.0f, L.w));
        float frac;
        if (vertical) {
            frac = (lx + sz.x * 0.5f - seam * 0.5f) / std::max(1.0f, sz.x - seam);
        } else {
            const float ly = -dx * sa + dy * ca;
            frac = (ly + sz.y * 0.5f - seam * 0.5f) / std::max(1.0f, sz.y - seam);
        }
        L.splitRatio = std::min(0.95f, std::max(0.05f, frac));
        wiLayoutResolve(st);                   // 比例变了 → 子级两片重新解算
        return true;
    }
    if (st.wiGiz == 3) {                       // 旋转：绕旋转轴心（九点，默认中心）转
        if (wiLayerNoRotate(st, L)) { st.wiGiz = 0; return true; }   // 滚轮容器禁转（兜底）
        const Vec2 pv(st.wiGizPvx, st.wiGizPvy);  // 快照轴心
        const float a1 = atan2f(w.y - pv.y, w.x - pv.x);
        float deg = st.wiGizAng + (a1 - st.wiGizA0) * 180.0f / kPi;
        while (deg < 0.0f) deg += 360.0f;
        while (deg >= 360.0f) deg -= 360.0f;
        wiLayerSetAngleKeepPivot(L, deg);         // 轴心那一点不跑，只有角度变
        return true;
    }
    // 拉伸：锚点 = 手柄对面那条边（角手柄就是对角），只动被拖的那几轴
    float sx = 0.0f, sy = 0.0f;
    wiGizDir(st.wiGizH, sx, sy);
    const float a = wiLayerAngW(L) * kPi / 180.0f;   // 世界角度（父级朝向已叠加）
    const float ca = cosf(a), sa = sinf(a);
    const Vec2 c0(st.wiGizCx, st.wiGizCy);      // 按下时的中心（固定基准：尺寸变了也不跟着漂）
    const float ax = -sx * st.wiGizW * 0.5f, ay = -sy * st.wiGizH_ * 0.5f;
    const Vec2 anchor(c0.x + ax * ca - ay * sa, c0.y + ax * sa + ay * ca);
    const Vec2 d(w.x - anchor.x, w.y - anchor.y);
    const Vec2 dl(d.x * ca + d.y * sa, -d.x * sa + d.y * ca);   // 转回元素自身坐标
    const float minW = 40.0f, minH = 40.0f;                     // 世界单位：别缩到看不见
    float nw = (fabsf(sx) > 0.01f) ? std::max(minW, dl.x * sx) : st.wiGizW;
    float nh = (fabsf(sy) > 0.01f) ? std::max(minH, dl.y * sy) : st.wiGizH_;
    // 待定放置：拉伸根层 = 等比缩放整套（保持模板比例不变形，多次拖动按绝对倍率累计）
    if (st.wiPlacePending && st.wiGizSel == st.wiPlaceRootIdx) {
        float ratio = 1.0f;
        if (fabsf(sx) > 0.01f && st.wiGizW > 1.0f) ratio = nw / st.wiGizW;
        else if (fabsf(sy) > 0.01f && st.wiGizH_ > 1.0f) ratio = nh / st.wiGizH_;
        // 绝对倍率 = 按下瞬间的倍率 × 本次拖动比例（不重算、不丢已放大过的尺度）
        wiPlaceScaleBy(st, st.wiPlaceBaseScale * ratio);
        return true;
    }
    // 拉伸还原：手柄自由拉伸（角手柄两轴一起、边手柄只动被拖的那一轴），不锁比例
    // 世界尺寸 → 设计像素（同一个整体因子反算）：元素「设计尺寸」是唯一的存档真值，
    // 换个画幅再拉一次手柄，写回的仍是同一把尺子
    const float ks = wiLayerScaleNow(L);   // 容器内元素跟容器走，顶层跟画板走（同一个口径）
    L.w = std::max(16.0f, nw / ks);
    L.h = std::max(16.0f, nh / ks);
    const float bx = sx * nw * 0.5f, by = sy * nh * 0.5f;
    const Vec2 nc(anchor.x + bx * ca - by * sa, anchor.y + bx * sa + by * ca);
    wiLayerSetCenter(L, nc);           // 统一反算口（九宫格锚点也走这一处，不另抄公式）
    wiLayoutResolve(st);               // 尺寸变了 → 刷新解算（父子参考框也一起更新）
    return true;
}

// 真正落一块新元素（用户口径：**选好图之后**才生成，按下按钮只开面板不占位）。
// path 非空 = 带图；宽高由调用方按图片真实像素给（再拉框就是直接拉伸图片）
// 前置声明：UTF-8 单字结束时序（真实现见下方 wiUtf8End，单源不复制）

// 新建一块交互模板：kind 3 + tpl，尺寸/文字/状态全部按模板表来
void wiEditCreateWidget(State& st, int tpl) {
    wiDocUndoPush(st);                     // 新建控件前压一份
    const wctl::CtlDef& d = wiTplDef(tpl);
    State::WILayer L;
    L.kind  = 3;
    L.tpl   = tpl;
    L.text  = d.text;
    L.fontPath.clear();                    // 空 = 跟随系统默认字体（F4 里那档）
    L.w = d.w;  L.h = d.h;
    L.wVal = (tpl == kTplSlider || tpl == kTplProgress || tpl == kTplRing) ? 60.0f : 1.0f;
    if (tpl == kTplPalette) L.tint = Color(0.12f, 0.47f, 0.86f, L.tint.a);   // 色块初始蓝（不是白）
    L.name = d.name;
        // 名字后的序号：用 std::to_string，不再走 8 字节缓冲（序号到 7 位就会被截断成怪名字）
        L.name += " " + std::to_string(st.wiLayerSeq + 1);
    L.id = ++st.wiLayerSeq;
    // 选项切换器：新建即带三格默认选项（属性面板「选项（逗号分隔）」可改成任意多格）
    if (tpl == wctl::CTL_OPTION_SWITCH) {
        L.ctlParams.setStr(wctl::P_OPTS, u8"选项一,选项二,选项三");
        L.ctlParams.setNum(wctl::P_IDX, 0.0f);
        L.wIdx = 0;
    }
    // 超级按钮新建即成品（快捷按钮）：底层半透明黑圆 + 上层白色图标 + 下方文字「测试」。
    // 三层都写进参数袋（与面板同一份数据），所以新建完立刻能改任何一层，不是画上去的假预览。
    if (tpl == wctl::CTL_SUPER_BTN) {
        L.ctlParams.setStr(wctl::P_SUP_IMG, "shape:circle");                       // 底层：矢量圆
        L.ctlParams.setStr(wctl::P_SUP_TINT, wctl::colorParamWrite(Color(0.0f, 0.0f, 0.0f, 1.0f), 0));
        L.ctlParams.setNum(wctl::P_SUP_ALPHA, 40.0f);                               // 黑 40%
        L.ctlParams.setNum(wctl::P_SUP_ANCH, 4.0f);
        L.ctlParams.setNum(wctl::P_SUP_SIZE, 100.0f);
        L.ctlParams.setStr(wctl::P_SUP2_IMG, "shape:star");                         // 上层：图标图元（白 100%）
        L.ctlParams.setStr(wctl::P_SUP2_TINT, wctl::colorParamWrite(Color(1.0f, 1.0f, 1.0f, 1.0f), 0));
        L.ctlParams.setNum(wctl::P_SUP2_ALPHA, 100.0f);
        L.ctlParams.setNum(wctl::P_SUP2_ANCH, 4.0f);
        L.ctlParams.setNum(wctl::P_SUP2_SIZE, 45.0f);
        L.ctlParams.setStr(wctl::P_SUP_TEXT, u8"测试");                             // 下方文字
        L.ctlParams.setStr(wctl::P_SUP_TCOLOR, wctl::colorParamWrite(Color(1.0f, 1.0f, 1.0f, 1.0f), 0));
        L.ctlParams.setNum(wctl::P_SUP_TANCH, 7.0f);
        L.ctlParams.setNum(wctl::P_SUP_TSIZE, 16.0f);
        L.ctlParams.setNum(wctl::P_SUP_TDY, 12.0f);
        L.w = 160.0f; L.h = 160.0f;                                                 // 圆形按钮的方形框
    }
    const int n = (int)st.wiLayers.size();
    L.dx = ((float)(n % 3) - 1.0f) * 24.0f;
    L.dy = ((float)((n / 3) % 3) - 1.0f) * 24.0f;
    if (tpl == wctl::CTL_FOLD) {
        L.anch = 1;               // 顶部中间锚：标题条钉在顶部，折叠/展开/自动加高都不跳
        L.dy += L.h * 0.5f;       // 锚点从中心改顶部，补偿半高让视觉中心仍落在错开位
    }
    // 在容器内部编辑 → 新块直接成为这一层容器的子元素（层级里就显示在它下面），
    // 并且默认尺寸不超过容器的一半、摆回容器中心进去，免得一放就撑满/出框
    const int rootId = wiEditRootId(st);
    if (rootId >= 0) {
        L.parentId = rootId;
        for (const State::WILayer& X : st.wiLayers) if (X.id == rootId) {
            L.w = std::min(L.w, std::max(60.0f,  X.w * 0.55f));
            L.h = std::min(L.h, std::max(40.0f,  X.h * 0.55f));
            break;
        }
    }
    st.wiLayers.push_back(L);
    st.wiGizSel = (int)st.wiLayers.size() - 1;
    st.wiGiz = 0;
    st.wiLayerPick = st.wiGizSel;
    if (rootId >= 0) layerset::addRowUnder(st.layerDrop, L.name, rootId, L.id);
    else             layerset::addRow(st.layerDrop, L.name, 0, L.id);
    // 分割线 = 二分容器：落完自动建两个矢量子级占位并绑定（挂到分割线下 + 参数袋点明槽 0/槽 1），
    // 层级同时出行；子级的位置尺寸由分割线算，这里只给一个初始尺寸当占位。
    if (tpl == wctl::CTL_DIVIDER) {
        const int didx = st.wiGizSel;          // 分割线本体在 vector 里的下标（已 push 完）
        for (int k = 0; k < 2; k++) {
            State::WILayer kid;
            kid.kind = 1;                      // 矢量图（占位方块）
            kid.shape = 1;
            kid.tint = Color(0.12f, 0.47f, 0.86f, 0.22f);
            char nm[32];
            std::snprintf(nm, sizeof(nm), u8"子级 %d", k + 1);
            kid.name = nm;
            kid.id = ++st.wiLayerSeq;
            kid.parentId = L.id;               // 绑定 = 层级从属（挂在分割线下）
            kid.w = L.w * 0.45f; kid.h = L.h * 0.45f;   // 占位尺寸（解算时会被分割线覆盖）
            kid.dx = 0.0f; kid.dy = 0.0f;
            st.wiLayers.push_back(kid);
            layerset::addRowUnder(st.layerDrop, kid.name, L.id, kid.id);
            // 注意：必须写回 vector 里的分割线（局部 L 已经 push 成副本，改局部变量不生效）
            st.wiLayers[(size_t)didx].ctlParams.setNum(
                (k == 0) ? wctl::P_DIV_BIND : wctl::P_DIV_BIND2, (float)kid.id);
        }
    }
}

} // namespace modpage
} // namespace ui



