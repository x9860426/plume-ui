// Screen 骨架 · BSP 分割树 / 共享边拓扑 / 布局与焦点 API 实现
//
// 规则：矩形全为逻辑像素（dp 口径，随 bounds 伸缩）；分割比例 0..1 存 def.splits。
// 运行时节点树由 def 推导（rebuildFromDef）；Area 的 Space 实例引用计数挂在 SpaceInstance 上，
// 共享模式下多宿主 Area 指向同一实例（见 ScreenShare.cpp），树重建不丢实例。
#include "Screen.h"
#include "../diag/ViolationSystem.h"
#include "../../core/Log.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace ui {
namespace screen {
namespace {

float clampRatio(float r) {
    if (!(r > 0.0f)) return kSplitMinRatio;              // 顺带挡 NaN
    if (r < kSplitMinRatio) return kSplitMinRatio;
    if (r > 1.0f - kSplitMinRatio) return 1.0f - kSplitMinRatio;
    return r;
}

int nextAreaId(const Screen& scr) {
    int m = -1;
    for (const AreaDef& a : scr.def.areas) m = std::max(m, a.id);
    return m + 1;
}

int nextSplitId(const Screen& scr) {
    int m = -1;
    for (const SplitDef& s : scr.def.splits) m = std::max(m, s.id);
    return m + 1;
}

int leafOf(const Screen& scr, int areaId) {
    for (int i = 0; i < (int)scr.nodes.size(); ++i) {
        if (scr.nodes[(size_t)i].area == areaId) return i;
    }
    return -1;
}

// 取子树里第一个叶的 Area id（共享边用它标两侧 Area）
int firstLeafArea(const Screen& scr, int idx) {
    if (idx < 0 || idx >= (int)scr.nodes.size()) return kAreaNone;
    const SplitNode& n = scr.nodes[(size_t)idx];
    if (n.area >= 0) return n.area;
    const int a = firstLeafArea(scr, n.first);
    return (a >= 0) ? a : firstLeafArea(scr, n.second);
}

void trimStrip(Rect& content, const StripDef& s, float scale) {
    if (!s.visible || s.size <= 0.0f) return;
    const float th = toPx(Dp{ s.size }, scale).v;
    switch (s.align) {
        case 0: content.pos.y += th; content.size.y -= th; break;   // 上
        case 1: content.size.y -= th; break;                        // 下
        case 2: content.pos.x += th; content.size.x -= th; break;   // 左
        case 3: content.size.x -= th; break;                        // 右
        default: break;
    }
    if (content.size.x < 0.0f) content.size.x = 0.0f;
    if (content.size.y < 0.0f) content.size.y = 0.0f;
}

void computeAreaContent(Area& a) {
    Rect c = a.rect;
    for (const StripDef& s : a.strips) trimStrip(c, s, a.scale);
    a.content = c;
}

// 递归：按 BSP 节点算矩形（先给子节点写 rect 再递归）
void computeNodeRects(Screen& scr, int idx) {
    if (idx < 0 || idx >= (int)scr.nodes.size()) return;
    SplitNode& n = scr.nodes[(size_t)idx];
    if (n.area >= 0) {
        Area* a = findArea(scr, n.area);
        if (a) {
            a->rect = n.rect;
            a->scale = scr.scale;
            computeAreaContent(*a);
        }
        return;
    }
    const float r = clampRatio(n.ratio);
    Rect r1, r2;
    if (n.dir == DIR_VERTICAL) {
        const float w1 = n.rect.size.x * r;
        r1 = Rect(n.rect.pos.x, n.rect.pos.y, w1, n.rect.size.y);
        r2 = Rect(n.rect.pos.x + w1, n.rect.pos.y, n.rect.size.x - w1, n.rect.size.y);
    } else {
        const float h1 = n.rect.size.y * r;
        r1 = Rect(n.rect.pos.x, n.rect.pos.y, n.rect.size.x, h1);
        r2 = Rect(n.rect.pos.x, n.rect.pos.y + h1, n.rect.size.x, n.rect.size.y - h1);
    }
    if (n.first >= 0 && n.first < (int)scr.nodes.size()) scr.nodes[(size_t)n.first].rect = r1;
    if (n.second >= 0 && n.second < (int)scr.nodes.size()) scr.nodes[(size_t)n.second].rect = r2;
    // 分割线命中带：以线为中心，厚度 = kSplitHitDp × scale（触屏热区 ≥ 24dp 常量单源）
    const float hit = toPx(kSplitHitDp, scr.scale).v;
    if (n.dir == DIR_VERTICAL) {
        const float cx = r1.pos.x + r1.size.x;
        n.bar = Rect(cx - hit * 0.5f, n.rect.pos.y, hit, n.rect.size.y);
    } else {
        const float cy = r1.pos.y + r1.size.y;
        n.bar = Rect(n.rect.pos.x, cy - hit * 0.5f, n.rect.size.x, hit);
    }
    computeNodeRects(scr, n.first);
    computeNodeRects(scr, n.second);
}

int addOrFindVertex(Screen& scr, float x, float y) {
    for (int i = 0; i < (int)scr.verts.size(); ++i) {
        if (std::fabs(scr.verts[(size_t)i].x - x) < 0.01f && std::fabs(scr.verts[(size_t)i].y - y) < 0.01f) return i;
    }
    SharedVertex v;
    v.x = x;
    v.y = y;
    scr.verts.push_back(v);
    return (int)scr.verts.size() - 1;
}

void appendEdgeForNode(Screen& scr, const SplitNode& n) {
    const int a = firstLeafArea(scr, n.first);
    const int b = firstLeafArea(scr, n.second);
    if (a < 0 || b < 0) return;
    const float r = clampRatio(n.ratio);
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    if (n.dir == DIR_VERTICAL) {
        const float cx = n.rect.pos.x + n.rect.size.x * r;
        x0 = cx; y0 = n.rect.pos.y;
        x1 = cx; y1 = n.rect.pos.y + n.rect.size.y;
    } else {
        const float cy = n.rect.pos.y + n.rect.size.y * r;
        x0 = n.rect.pos.x; y0 = cy;
        x1 = n.rect.pos.x + n.rect.size.x; y1 = cy;
    }
    SharedEdge e;
    e.id = n.id;
    e.areaA = a;
    e.areaB = b;
    e.dir = n.dir;
    e.ratio = r;
    e.v0 = addOrFindVertex(scr, x0, y0);
    e.v1 = addOrFindVertex(scr, x1, y1);
    scr.edges.push_back(e);
}

// ---- 树 → def 序列化（右键菜单「合并一侧 / 互换两侧」改树后重写 def 用）----
// rebuildFromDef 的编码契约：areas 前序（首块 = 根叶）；splits 前序（firstArea = 当前已存在的叶，secondArea = 新叶）。
// 返回该子树入口叶 AreaId；outAreas 追加子树全部叶（前序），outSplits 追加子树全部 SplitDef（父在前）。
AreaId serSubtree(const Screen& scr, int idx, std::vector<AreaId>& outAreas, std::vector<SplitDef>& outSplits) {
    if (idx < 0 || idx >= (int)scr.nodes.size()) return kAreaNone;
    const SplitNode& n = scr.nodes[(size_t)idx];
    if (n.area >= 0) { outAreas.push_back(n.area); return n.area; }
    std::vector<AreaId> aL, aR;
    std::vector<SplitDef> sL, sR;
    const AreaId rootL = serSubtree(scr, n.first, aL, sL);
    const AreaId rootR = serSubtree(scr, n.second, aR, sR);
    SplitDef sd;
    sd.id = n.id;
    sd.dir = n.dir;
    sd.ratio = clampRatio(n.ratio);
    sd.firstArea = rootL;
    sd.secondArea = rootR;
    outSplits.push_back(sd);
    outSplits.insert(outSplits.end(), sL.begin(), sL.end());
    outSplits.insert(outSplits.end(), sR.begin(), sR.end());
    outAreas.insert(outAreas.end(), aL.begin(), aL.end());
    outAreas.insert(outAreas.end(), aR.begin(), aR.end());
    return rootL;
}

int findSplitNodeIdx(const Screen& scr, int splitId) {
    for (int i = 0; i < (int)scr.nodes.size(); ++i) {
        if (scr.nodes[(size_t)i].area < 0 && scr.nodes[(size_t)i].id == splitId) return i;
    }
    return -1;
}

// 用「树序（order + splits）」重写 def 并重建运行时：不在 order 的 Area 释放引用并移除（同 mergeArea 口径）
void rewriteScreenFromSerialized(Screen& scr, const std::vector<AreaId>& order, const std::vector<SplitDef>& splits) {
    std::vector<AreaId> removed;
    for (const Area& a : scr.areas) {
        if (std::find(order.begin(), order.end(), a.id) == order.end()) removed.push_back(a.id);
    }
    for (AreaId id : removed) {
        std::string ty;
        for (const Area& a : scr.areas) {
            if (a.id == id) { ty = a.spaceType; break; }
        }
        screenNotifyAreaRemoved(scr, id, ty.c_str());
    }
    std::vector<AreaDef> newAreas;
    newAreas.reserve(order.size());
    for (AreaId id : order) {
        for (const AreaDef& d : scr.def.areas) {
            if (d.id == id) { newAreas.push_back(d); break; }
        }
    }
    scr.def.areas = newAreas;
    scr.def.splits = splits;
    for (int i = (int)scr.areas.size() - 1; i >= 0; --i) {
        const AreaId id = scr.areas[(size_t)i].id;
        if (std::find(order.begin(), order.end(), id) != order.end()) continue;
        releaseAreaInstance(scr.areas[(size_t)i]);
        scr.areas.erase(scr.areas.begin() + i);
        if (scr.focusArea == id) scr.focusArea = kAreaNone;
        if (scr.hoverArea == id) scr.hoverArea = kAreaNone;
        if (scr.captureArea == id) scr.captureArea = kAreaNone;
    }
    std::vector<Area> ordered;
    ordered.reserve(order.size());
    for (AreaId id : order) {
        for (const Area& a : scr.areas) {
            if (a.id == id) { ordered.push_back(a); break; }
        }
    }
    scr.areas = ordered;
    rebuildFromDef(scr);
    layoutScreen(scr, scr.bounds, scr.scale);
    scr.layoutDirty = true;
    if (scr.hoverSplit >= 0 && !findSplit(scr, scr.hoverSplit)) scr.hoverSplit = -1;
    if (scr.dragSplit >= 0 && !findSplit(scr, scr.dragSplit)) scr.dragSplit = -1;
    if (scr.previewSplit >= 0 && !findSplit(scr, scr.previewSplit)) scr.previewSplit = -1;
}

} // namespace

void screenRebuildTopology(Screen& scr) {
    scr.verts.clear();
    scr.edges.clear();
    for (const SplitNode& n : scr.nodes) {
        if (n.area < 0) appendEdgeForNode(scr, n);
    }
}

void rebuildFromDef(Screen& scr) {
    scr.nodes.clear();
    scr.root = -1;
    if (scr.def.areas.empty()) return;
    // 根叶 = def.areas 的第一块（splitArea 只会在现有叶上继续拆，树序由 splits 顺序唯一决定）
    SplitNode leaf;
    leaf.area = scr.def.areas.front().id;
    scr.nodes.push_back(leaf);
    scr.root = 0;
    for (const SplitDef& sp : scr.def.splits) {
        const int li = leafOf(scr, sp.firstArea);
        if (li < 0) continue;                       // 脏数据：跳过这条分割
        if (leafOf(scr, sp.secondArea) >= 0) continue;
        SplitNode in;
        in.id = sp.id;
        in.area = -1;
        in.dir = sp.dir;
        in.ratio = clampRatio(sp.ratio);
        SplitNode la; la.area = sp.firstArea;
        SplitNode lb; lb.area = sp.secondArea;
        const int ia = (int)scr.nodes.size(); scr.nodes.push_back(la);
        const int ib = (int)scr.nodes.size(); scr.nodes.push_back(lb);
        scr.nodes[(size_t)li] = in;
        scr.nodes[(size_t)li].first = ia;
        scr.nodes[(size_t)li].second = ib;
    }
}

Area* findArea(Screen& scr, AreaId id) {
    for (Area& a : scr.areas) if (a.id == id) return &a;
    return nullptr;
}

const Area* findArea(const Screen& scr, AreaId id) {
    for (const Area& a : scr.areas) if (a.id == id) return &a;
    return nullptr;
}

const SplitNode* findSplit(const Screen& scr, int splitId) {
    for (const SplitNode& n : scr.nodes) {
        if (n.area < 0 && n.id == splitId) return &n;
    }
    return nullptr;
}

const SplitDef* findSplitDef(const Screen& scr, int splitId) {
    for (const SplitDef& s : scr.def.splits) {
        if (s.id == splitId) return &s;
    }
    return nullptr;
}

AreaId addArea(Screen& scr, float x, float y, float w, float h, const char* spaceType) {
    if (screenIsRendering()) {   // 运行期护栏：渲染回调里改布局会让本帧正在遍历的 areas/nodes 失效
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"addArea 在 screenRender 期间被调用：布局修改只能放事件/更新回调（Space::click/wheel/update），渲染回调只画不改");
        return kAreaNone;
    }
    if (w <= 0.0f || h <= 0.0f) {
        UI_VIOLATION("SCREEN_BAD_ARG", u8"addArea 宽高非法 (w=%.1f h=%.1f)：宽高必须 > 0", (double)w, (double)h);
    }
    AreaDef d;
    d.id = nextAreaId(scr);
    d.spaceType = spaceType ? spaceType : "";
    d.name = d.spaceType;
    scr.def.areas.push_back(d);
    Area a;
    a.id = d.id;
    a.name = d.name;
    a.spaceType = d.spaceType;
    a.rect = Rect(x, y, w, h);
    a.scale = scr.scale;
    scr.areas.push_back(a);
    initAreaSpace(scr.areas.back());    // 查注册表建 Space 实例（refs=1）
    rebuildFromDef(scr);
    return d.id;
}

AreaId splitArea(Screen& scr, AreaId target, int dir, float ratio, const char* spaceType) {
    if (screenIsRendering()) {
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"splitArea 在 screenRender 期间被调用：布局修改只能放事件/更新回调，渲染回调只画不改");
        return kAreaNone;
    }
    const Area* old = findArea(scr, target);
    if (!old) {
        UI_VIOLATION("SCREEN_UNKNOWN_AREA", u8"splitArea 目标 AreaId=%d 不存在：先 findArea / 用有效 AreaId（合并/关闭后的旧 id 不能再用）", (int)target);
        return kAreaNone;
    }
    if (!(ratio > 0.0f && ratio < 1.0f)) {   // 含 NaN：!(...)：比例必须在 (0,1)，越界会夹但调用本身说明算错了
        UI_VIOLATION("SCREEN_BAD_RATIO", u8"splitArea ratio=%.3f 越界：必须在 (0,1) 之间（如 0.5；越界会被夹到最小 0.12）", (double)ratio);
    }
    const Rect oldRect = old->rect;

    AreaDef d;
    d.id = nextAreaId(scr);
    d.spaceType = spaceType ? spaceType : "";
    d.name = d.spaceType;
    scr.def.areas.push_back(d);

    SplitDef sp;
    sp.id = nextSplitId(scr);
    sp.dir = (dir == DIR_HORIZONTAL) ? DIR_HORIZONTAL : DIR_VERTICAL;
    sp.ratio = clampRatio(ratio);
    sp.firstArea = target;
    sp.secondArea = d.id;
    scr.def.splits.push_back(sp);

    Area a;
    a.id = d.id;
    a.name = d.name;
    a.spaceType = d.spaceType;
    a.rect = oldRect;                  // 临时；随后 layoutScreen 按 BSP 重算
    a.scale = scr.scale;
    scr.areas.push_back(a);
    initAreaSpace(scr.areas.back());

    rebuildFromDef(scr);
    layoutScreen(scr, scr.bounds, scr.scale);
    screenNotifyAreaCreated(scr, d.id);   // 共享模式开：新分支自动接入同类型共享实例并登记宿主（底分支 / 悬浮窗分支）
    return d.id;
}

bool setSplitRatio(Screen& scr, int splitId, float ratio) {
    if (screenIsRendering()) {
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"setSplitRatio 在 screenRender 期间被调用：布局修改只能放事件/更新回调，渲染回调只画不改");
        return false;
    }
    if (!(ratio > 0.0f && ratio < 1.0f)) {
        UI_VIOLATION("SCREEN_BAD_RATIO", u8"setSplitRatio split=%d ratio=%.3f 越界：必须在 (0,1) 之间", splitId, (double)ratio);
    }
    bool found = false;
    for (SplitDef& s : scr.def.splits) {
        if (s.id != splitId) continue;
        found = true;
        const float r = clampRatio(ratio);
        if (std::fabs(r - s.ratio) < 0.0005f) { s.ratio = r; return false; }
        s.ratio = r;
        rebuildFromDef(scr);
        layoutScreen(scr, scr.bounds, scr.scale);
        return true;
    }
    if (!found) {
        UI_VIOLATION("SCREEN_UNKNOWN_SPLIT", u8"setSplitRatio splitId=%d 不存在：splitId 从 Screen.def.splits 或 SplitNode.id 取，别填 AreaId", splitId);
    }
    return false;
}

void addStrip(Screen& scr, AreaId areaId, const StripDef& strip) {
    for (AreaDef& d : scr.def.areas) {
        if (d.id == areaId) { d.strips.push_back(strip); break; }
    }
    if (Area* a = findArea(scr, areaId)) {
        a->strips.push_back(strip);
        computeAreaContent(*a);
    }
}

bool mergeArea(Screen& scr, AreaId id) {
    if (screenIsRendering()) {
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"mergeArea 在 screenRender 期间被调用：布局修改只能放事件/更新回调，渲染回调只画不改");
        return false;
    }
    if (id == kAreaNone || scr.def.areas.empty()) {
        UI_VIOLATION("SCREEN_UNKNOWN_AREA", u8"mergeArea 传了 kAreaNone/空 Screen：传有效 AreaId");
        return false;
    }
    if (!findArea(scr, id)) {
        UI_VIOLATION("SCREEN_UNKNOWN_AREA", u8"mergeArea AreaId=%d 不存在：可能已被合并/关闭，用 findArea 确认后再调", (int)id);
        return false;
    }
    if (scr.def.areas.front().id == id) return false;      // 根 Area 不参与合并
    int si = -1;
    int other = kAreaNone;
    for (int i = 0; i < (int)scr.def.splits.size(); ++i) {
        const SplitDef& s = scr.def.splits[(size_t)i];
        if (s.firstArea == id) { si = i; other = s.secondArea; break; }
        if (s.secondArea == id) { si = i; other = s.firstArea; break; }
    }
    if (si < 0 || other == kAreaNone) return false;
    // 共享窗口：先摘宿主登记 / 让曾绑这个 Area 的宿主改绑其它同类型 Area（在 Area 真正移除前做，才能排除被移除的 id）
    {
        std::string removedType;
        for (const Area& a : scr.areas) {
            if (a.id == id) { removedType = a.spaceType; break; }
        }
        screenNotifyAreaRemoved(scr, id, removedType.c_str());
    }
    // 引用该 Area 的外层分割改指向「幸存」的相邻 Area
    for (SplitDef& s : scr.def.splits) {
        if (s.firstArea == id) s.firstArea = other;
        if (s.secondArea == id) s.secondArea = other;
    }
    scr.def.splits.erase(scr.def.splits.begin() + si);
    for (int i = 0; i < (int)scr.def.areas.size(); ++i) {
        if (scr.def.areas[(size_t)i].id == id) { scr.def.areas.erase(scr.def.areas.begin() + i); break; }
    }
    for (int i = 0; i < (int)scr.areas.size(); ++i) {
        if (scr.areas[(size_t)i].id == id) {
            releaseAreaInstance(scr.areas[(size_t)i]);     // 引用计数 -1（共享实例只减计数）
            scr.areas.erase(scr.areas.begin() + i);
            break;
        }
    }
    if (scr.focusArea == id) scr.focusArea = kAreaNone;
    if (scr.hoverArea == id) scr.hoverArea = kAreaNone;
    if (scr.captureArea == id) scr.captureArea = kAreaNone;
    rebuildFromDef(scr);
    layoutScreen(scr, scr.bounds, scr.scale);
    UI_LOG_INFO("[screen] merge area %d into %d (areas=%d splits=%d)",
                id, other, (int)scr.def.areas.size(), (int)scr.def.splits.size());
    return true;
}

// ---- 分割线操作菜单原语（系统派发；ScreenTypes.h ScreenMenuOp；菜单项直接触发）----

// 合并 = 只并线两侧「贴线」的两个区域（不整侧吞并）：在 nodes 副本上做树手术，失败返回 false 不动原布局。
//   eatXxxLeaf：从节点某侧去掉最边上那一个满跨叶（「吃」）；keep = 剩余占原节点矩形比例；newRoot=-1 表示吃空。
//   growXxxLeaf：把节点最边上那个叶往一侧加宽 grow（占该节点当前矩形比例）。
bool eatLeftmostLeaf(std::vector<SplitNode>& ns, int idx, int dir, float& keep, AreaId& eaten, int& newRoot) {
    SplitNode& n = ns[(size_t)idx];
    if (n.area >= 0) { keep = 0.0f; eaten = n.area; newRoot = -1; return true; }
    if (n.dir != dir) return false;              // 方向不齐：贴线侧是多个叶（非单列）→ 不做成对合并
    if (ns[(size_t)n.first].area >= 0) {         // 左/上孩子就是叶：吃掉它
        keep = 1.0f - n.ratio;
        eaten = ns[(size_t)n.first].area;
        newRoot = n.second;
        return true;
    }
    float keep1 = 1.0f; AreaId e1 = kAreaNone; int newFirst = -1;
    if (!eatLeftmostLeaf(ns, n.first, dir, keep1, e1, newFirst)) return false;
    eaten = e1;
    if (newFirst < 0) {                          // 第一子树被吃空 → 剩第二子树
        keep = 1.0f - n.ratio;
        newRoot = n.second;
        return true;
    }
    const float r = n.ratio;
    keep = r * keep1 + (1.0f - r);
    n.first = newFirst;
    n.ratio = (r * keep1) / std::max(keep, 1e-4f);
    newRoot = idx;
    return true;
}

bool eatRightmostLeaf(std::vector<SplitNode>& ns, int idx, int dir, float& keep, AreaId& eaten, int& newRoot) {
    SplitNode& n = ns[(size_t)idx];
    if (n.area >= 0) { keep = 0.0f; eaten = n.area; newRoot = -1; return true; }
    if (n.dir != dir) return false;
    if (ns[(size_t)n.second].area >= 0) {
        keep = n.ratio;
        eaten = ns[(size_t)n.second].area;
        newRoot = n.first;
        return true;
    }
    float keep2 = 1.0f; AreaId e2 = kAreaNone; int newSecond = -1;
    if (!eatRightmostLeaf(ns, n.second, dir, keep2, e2, newSecond)) return false;
    eaten = e2;
    if (newSecond < 0) {
        keep = n.ratio;
        newRoot = n.first;
        return true;
    }
    const float r = n.ratio;
    keep = r + (1.0f - r) * keep2;
    n.second = newSecond;
    n.ratio = r / std::max(keep, 1e-4f);
    newRoot = idx;
    return true;
}

bool growRightmostLeaf(std::vector<SplitNode>& ns, int idx, int dir, float grow) {
    SplitNode& n = ns[(size_t)idx];
    if (n.area >= 0) return true;                // 叶：随外框变宽自动长宽
    if (n.dir != dir) return false;
    const float r = n.ratio;
    const float sw = std::max(1.0f - r, 1e-4f);
    if (ns[(size_t)n.second].area >= 0) {
        n.ratio = r / (1.0f + grow);
        return true;
    }
    if (!growRightmostLeaf(ns, n.second, dir, grow / sw)) return false;
    n.ratio = r / (1.0f + grow);
    return true;
}

bool growLeftmostLeaf(std::vector<SplitNode>& ns, int idx, int dir, float grow) {
    SplitNode& n = ns[(size_t)idx];
    if (n.area >= 0) return true;
    if (n.dir != dir) return false;
    const float r = n.ratio;
    const float fw = std::max(r, 1e-4f);
    if (ns[(size_t)n.first].area >= 0) {
        n.ratio = (r + grow) / (1.0f + grow);
        return true;
    }
    if (!growLeftmostLeaf(ns, n.first, dir, grow / fw)) return false;
    n.ratio = (r + grow) / (1.0f + grow);
    return true;
}

// 整棵树里把 cur 子树更新为「nodeIdx 被替换成 repl」后的新根（-1 = 没找到）
int replaceNodeInTree(std::vector<SplitNode>& ns, int cur, int nodeIdx, int repl) {
    if (cur < 0 || cur >= (int)ns.size()) return -1;
    if (cur == nodeIdx) return repl;
    SplitNode& n = ns[(size_t)cur];
    if (n.area >= 0) return -1;
    const int r1 = replaceNodeInTree(ns, n.first, nodeIdx, repl);
    if (r1 >= 0) { n.first = r1; return cur; }
    const int r2 = replaceNodeInTree(ns, n.second, nodeIdx, repl);
    if (r2 >= 0) { n.second = r2; return cur; }
    return -1;
}

// 合并贴线两区域：absorbSecond=true 第二侧（右/下）贴线叶并入第一侧贴线叶（向右/向下合并）；
// false 第一侧（左/上）贴线叶并入第二侧贴线叶（向左/向上合并）。不整侧吞并；结构不齐返回 false 不动布局。
bool screenMergeSide(Screen& scr, int splitId, bool absorbSecond) {
    if (screenIsRendering()) {
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"screenMergeSide 在 screenRender 期间被调用：布局修改只能放事件/更新回调，渲染回调只画不改");
        return false;
    }
    if (scr.maximized != kAreaNone) return false;
    const int ni = findSplitNodeIdx(scr, splitId);
    if (ni < 0) return false;
    std::vector<SplitNode> ns = scr.nodes;       // 副本上做树手术，失败可整体放弃
    const int dir = ns[(size_t)ni].dir;
    const float rN = ns[(size_t)ni].ratio;
    const int fIdx = ns[(size_t)ni].first;
    const int sIdx = ns[(size_t)ni].second;
    AreaId eaten = kAreaNone;
    int res = -1;
    if (absorbSecond) {
        float keepS = 1.0f; AreaId e = kAreaNone; int newS = -1;
        if (!eatLeftmostLeaf(ns, sIdx, dir, keepS, e, newS)) return false;
        eaten = e;
        const float delta = (1.0f - rN) * (1.0f - keepS);     // 被并宽度占本分割矩形比例
        if (keepS <= 1e-4f) {                                // 第二侧就是一个叶：第一侧整棵占满
            if (!growRightmostLeaf(ns, fIdx, dir, (1.0f - rN) / std::max(rN, 1e-4f))) return false;
            res = fIdx;
        } else {
            if (!growRightmostLeaf(ns, fIdx, dir, delta / std::max(rN, 1e-4f))) return false;
            ns[(size_t)ni].ratio = rN + delta;
            ns[(size_t)ni].second = newS;
            res = ni;
        }
    } else {
        float keepF = 1.0f; AreaId e = kAreaNone; int newF = -1;
        if (!eatRightmostLeaf(ns, fIdx, dir, keepF, e, newF)) return false;
        eaten = e;
        const float delta = rN * (1.0f - keepF);
        if (keepF <= 1e-4f) {                                // 第一侧就是一个叶：第二侧整棵占满
            if (!growLeftmostLeaf(ns, sIdx, dir, rN / std::max(1.0f - rN, 1e-4f))) return false;
            res = sIdx;
        } else {
            if (!growLeftmostLeaf(ns, sIdx, dir, delta / std::max(1.0f - rN, 1e-4f))) return false;
            ns[(size_t)ni].ratio = rN * keepF;
            ns[(size_t)ni].first = newF;
            res = ni;
        }
    }
    if (res < 0) return false;
    const int newRoot = replaceNodeInTree(ns, scr.root, ni, res);
    if (newRoot < 0) return false;
    scr.nodes = ns;
    std::vector<AreaId> order;
    std::vector<SplitDef> splits;
    if (serSubtree(scr, newRoot, order, splits) == kAreaNone || order.empty()) return false;
    UI_LOG_INFO("[screen] merge pair: split=%d dir=%s absorb=%s keepAreas=%d eatenArea=%d",
                splitId, dir == DIR_VERTICAL ? "V" : "H", absorbSecond ? "second" : "first",
                (int)order.size(), (int)eaten);
    rewriteScreenFromSerialized(scr, order, splits);
    return true;
}

// 互换分割线两侧：两棵子树对调位置 + 比例取补（1-r，两侧几何尺寸跟着换位）
bool screenSwapSplitSides(Screen& scr, int splitId) {
    if (screenIsRendering()) {
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"screenSwapSplitSides 在 screenRender 期间被调用：布局修改只能放事件/更新回调，渲染回调只画不改");
        return false;
    }
    if (scr.maximized != kAreaNone) return false;
    const int ni = findSplitNodeIdx(scr, splitId);
    if (ni < 0) return false;
    SplitNode& n = scr.nodes[(size_t)ni];
    std::swap(n.first, n.second);
    n.ratio = clampRatio(1.0f - n.ratio);
    std::vector<AreaId> order;
    std::vector<SplitDef> splits;
    if (serSubtree(scr, scr.root, order, splits) == kAreaNone || order.empty()) return false;
    UI_LOG_INFO("[screen] swap sides: split=%d -> ratio=%.3f", splitId, (double)n.ratio);
    rewriteScreenFromSerialized(scr, order, splits);
    return true;
}

void maximizeArea(Screen& scr, AreaId id) {
    if (screenIsRendering()) {
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"maximizeArea 在 screenRender 期间被调用：布局修改只能放事件/更新回调，渲染回调只画不改");
        return;
    }
    if (scr.maximized == id) { restoreMaximized(scr); return; }
    if (!findArea(scr, id)) {
        UI_VIOLATION("SCREEN_UNKNOWN_AREA", u8"maximizeArea AreaId=%d 不存在：用 findArea 确认有效 id", (int)id);
        return;
    }
    if (scr.maximized == kAreaNone) {
        scr.savedRects.clear();
        for (const Area& a : scr.areas) scr.savedRects.push_back(a.rect);   // 存还原矩形
    }
    scr.maximized = id;
    layoutScreen(scr, scr.bounds, scr.scale);
}

void restoreMaximized(Screen& scr) {
    if (scr.maximized == kAreaNone) return;
    scr.maximized = kAreaNone;
    layoutScreen(scr, scr.bounds, scr.scale);   // 由 BSP 树重算还原（savedRects 留作快照）
}

void layoutScreen(Screen& scr, const Rect& bounds, float scale) {
    scr.bounds = bounds;
    scr.scale = (scale > 0.0001f) ? scale : 1.0f;
    for (Area& a : scr.areas) { a.visible = true; a.scale = scr.scale; }
    if (scr.root >= 0 && !scr.nodes.empty()) {
        scr.nodes[(size_t)scr.root].rect = bounds;
        computeNodeRects(scr, scr.root);
        if (scr.maximized != kAreaNone) {
            if (!findArea(scr, scr.maximized)) {
                scr.maximized = kAreaNone;
            } else {
                for (Area& a : scr.areas) {
                    if (a.id == scr.maximized) {
                        a.visible = true;
                        a.rect = bounds;
                        a.scale = scr.scale;
                        computeAreaContent(a);
                    } else {
                        a.visible = false;
                    }
                }
            }
        }
    }
    screenRebuildTopology(scr);   // 共享边 / 顶点随矩形同步
}

bool focusStep(Screen& scr, int delta) {
    std::vector<AreaId> ids;
    for (const Area& a : scr.areas) {
        if (a.visible) ids.push_back(a.id);
    }
    if (ids.empty()) return false;
    std::sort(ids.begin(), ids.end());
    int idx = -1;
    for (int i = 0; i < (int)ids.size(); ++i) {
        if (ids[(size_t)i] == scr.focusArea) { idx = i; break; }
    }
    int ni = (idx < 0) ? ((delta >= 0) ? 0 : (int)ids.size() - 1)
                       : ((idx + delta) % (int)ids.size() + (int)ids.size()) % (int)ids.size();
    const AreaId next = ids[(size_t)ni];
    if (next == scr.focusArea) return false;
    if (Area* old = findArea(scr, scr.focusArea)) {
        if (old->space && old->space->focus) old->space->focus(*old, old->state, false);
    }
    scr.focusArea = next;
    if (Area* cur = findArea(scr, next)) {
        if (cur->space && cur->space->focus) cur->space->focus(*cur, cur->state, true);
    }
    UI_LOG_INFO("[screen] focus -> area %d (%s)", next, findArea(scr, next) ? findArea(scr, next)->spaceType.c_str() : "?");
    return true;
}

void screenShutdown(Screen& scr) {
    if (screenIsRendering()) {   // 渲染中拆宿主：本帧后续 visitor 会摸到已释放 Area
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"screenShutdown 在 screenRender 期间被调用：关宿主/切内容请在事件或内容切换阶段做，不在渲染回调里");
        return;
    }
    screenForgetSharedHost(scr);   // 先把自己从共享宿主表摘掉（不改引用计数）
    screenPrimaryGone(scr);        // 若自己是主 Screen：宿主 boundArea 复位（引用随下面 releaseAreaInstance 递减）
    screenMenuForget(scr);         // 右键菜单目标 / 预览态 / 菜单窗收尾（防悬垂 Screen 指针）
    for (Area& a : scr.areas) releaseAreaInstance(a);   // 引用计数 -1；最后一个宿主才 shutdown
    scr.areas.clear();
    scr.nodes.clear();
    scr.def.areas.clear();
    scr.def.splits.clear();
    scr.def.edges.clear();
    scr.def.id.clear();
    scr.root = -1;
    scr.maximized = kAreaNone;
    scr.savedRects.clear();
    scr.dragSplit = -1;
    scr.hoverSplit = -1;
    scr.captureArea = kAreaNone;
    scr.layoutDirty = false;
    scr.verts.clear();
    scr.edges.clear();
    scr.tracks.clear();
    scr.hoverArea = kAreaNone;
    scr.focusArea = kAreaNone;
    scr.previewSplit = -1;
    scr.previewMerge = false;
    scr.previewMergeArea = kAreaNone;
    scr.placeOp = kScreenOpNone;
    scr.placeArea = kAreaNone;
    scr.placeTouch = false;
    scr.placeBlock = false;
    scr.placeTouchMode = false;
    scr.touchDevice = false;
}

} // namespace screen
} // namespace ui