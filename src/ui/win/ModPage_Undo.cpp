// ModPage_Undo.cpp：文档级撤销（唯一栈）。
// 用户口径 2026-12-05：撤销 / 取消不能退出任何编辑页面，页面上产生的任何数据都要能撤回
//   （移动 / 缩放 / 旋转 / 对齐分布 / 属性改动 / 新建 / 删除 / 复制 / 层级行操作）。
// 因此快照 = 元素数据 + 层级树（行/折叠/隐藏/勾选/选中行）一起存；
// 撤销后按 id 找回原来的选中与属性面板目标，编辑上下文不断。
#include "WinHandlers_ModPage.h"
#include "UiTime.h"   // 时间单源 ui::nowSec()
#include <chrono>

namespace ui {
namespace modpage {

namespace {
constexpr int    kDocUndoMax = 80;     // 最多回退步数（超出丢最旧）
constexpr double kMergeWin = 0.30;     // 同类操作合并窗口（秒）
}  // namespace

int wiLayerIndexById(const State& st, int id) {
    if (id < 0) return -1;
    for (int i = 0; i < (int)st.wiLayers.size(); i++)
        if (st.wiLayers[(size_t)i].id == id) return i;
    return -1;
}

static void snapDoc(const State& st, State::DocSnap& s) {
    s.layers = st.wiLayers;
    s.seq = st.wiLayerSeq;
    s.rows = st.layerDrop.rows;
    s.collapsed = st.layerDrop.collapsed;
    s.hidden = st.layerDrop.hidden;
    s.checked = st.layerDrop.checked;
    s.rowSel = st.layerDrop.sel;
}

void wiDocUndoPush(State& st) {
    const double t = nowSec();
    // 同一次动作里第二处再要求压栈（如「删元素」连带「删行」）：数据还没变，不重复记一步
    if (st.wiSnapTag == 0 && t - st.wiSnapT < 0.06) {
        st.wiSnapT = t;
        st.wiDragSnapDone = true;
        return;
    }
    st.wiSnapTag = 0;                      // 0 = 普通一次性操作
    st.wiSnapT = t;
    State::DocSnap s;
    snapDoc(st, s);
    st.docUndo.push_back(std::move(s));
    if ((int)st.docUndo.size() > kDocUndoMax) st.docUndo.erase(st.docUndo.begin());
    st.docRedo.clear();                    // 做新操作 = 原来的「取消」作废
    st.wiDragSnapDone = true;
}

// 同类连续操作（拖滑块 / 连点 ± 改数值）在 0.3s 窗口内只压第一份，
// 否则一帧一次会把历史冲满，撤销一下只退回一帧。
void wiDocUndoPushTag(State& st, int tag) {
    const double t = nowSec();
    if (tag != 0 && st.wiSnapTag == tag && t - st.wiSnapT < kMergeWin) {
        st.wiSnapT = t;
        st.wiDragSnapDone = true;
        return;
    }
    wiDocUndoPush(st);
    st.wiSnapTag = tag;
}

bool wiDocCanUndo(const State& st) { return !st.docUndo.empty(); }
bool wiDocCanRedo(const State& st) { return !st.docRedo.empty(); }

// 应用快照：数据整体换回，编辑上下文按 id 续上（不退出编辑页、不关属性面板）
static void applyDoc(State& st, const State::DocSnap& s) {
    const int selId  = (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size())
                       ? st.wiLayers[(size_t)st.wiGizSel].id : -1;
    const int propId = (st.elemProp.open && st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size())
                       ? st.wiLayers[(size_t)st.wiPropIdx].id : -1;
    std::vector<int> prevMulti = st.wiMultiIds;

    st.wiLayers   = s.layers;
    st.wiLayerSeq = s.seq;
    st.layerDrop.rows      = s.rows;
    st.layerDrop.collapsed = s.collapsed;
    st.layerDrop.hidden    = s.hidden;
    st.layerDrop.checked   = s.checked;
    st.layerDrop.sel       = s.rowSel;
    st.layerDrop.visDirty  = true;         // 隐藏标记变了 → 让元素 visible 跟行对齐
    st.wiGiz = 0;
    st.wiGizH = -1;
    st.wiDragSnapDone = false;             // 回退即结束当前拖动：下一次拖动重新压快照
    st.wiSnapTag = -1;
    st.wiSnapT = -1.0;

    // 选中 / 多选：只保留还存在的元素（撤销删掉的块不会再选中）
    st.wiMultiIds.clear();
    for (int id : prevMulti) if (wiLayerIndexById(st, id) >= 0) st.wiMultiIds.push_back(id);
    st.wiGizSel = wiLayerIndexById(st, selId);
    st.wiLayerPick = st.wiGizSel;
    // 集体编辑面板不因撤销而收起：多选还在就继续沉浸式编辑（只有选区真的不足 2 块时，
    // 绘制与点击入口自己会收）。用户口径 2026-12-05：撤销不能关任何编辑页面。

    // 属性面板：目标还在就重新装值（快照里的数据是新的，面板必须同步，否则下次提交写回旧值）
    if (propId >= 0) {
        const int idx = wiLayerIndexById(st, propId);
        if (idx >= 0) {
            st.wiGizSel = idx;
            wiEditOpenProp(st);            // 装值 + 设 wiPropIdx
        } else {
            st.wiPropIdx = -1;
            st.elemProp.open = false;
        }
    } else if (st.wiPropIdx >= 0) {
        st.wiPropIdx = -1;
    }
    wiLayoutResolve(st);
}

bool wiDocUndo(State& st) {
    if (st.docUndo.empty()) return false;
    State::DocSnap cur;
    snapDoc(st, cur);
    st.docRedo.push_back(std::move(cur));
    State::DocSnap s = std::move(st.docUndo.back());
    st.docUndo.pop_back();
    applyDoc(st, s);
    return true;
}

bool wiDocRedo(State& st) {
    if (st.docRedo.empty()) return false;
    State::DocSnap cur;
    snapDoc(st, cur);
    st.docUndo.push_back(std::move(cur));
    State::DocSnap s = std::move(st.docRedo.back());
    st.docRedo.pop_back();
    applyDoc(st, s);
    return true;
}

}  // namespace modpage
}  // namespace ui

