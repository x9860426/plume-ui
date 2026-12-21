// 层级设置下拉面板（实现）—— 布局页右上【层级】按一下拉出，不是窗口
//
// 2026-11-24 用户口径（按时间排）：
//   「按一下层级打开，给几个选项测试」→「参考布局」
//   →「不创建悬浮窗显示右边，类似下拉按钮打开的选项」
//   →「应该铺满上下」
//   →「算了我自己规划，里面选项和按钮计划全部删除，就保留层级设置文本」
//   →「不固定大小可以可以向左拉距离」→「最小宽是当前的2倍」→「当前值减少20%框」
//   →「下面添加层级：测试1 / -测试11 / --测试111 / ---测试1111 …」
//   →「文本按钮图片：昵称_测试_编号」→「可以折叠层级」
//
// 所以这块**不是窗口**：布局页右上【层级】按一下，就贴着那枚钮拉出一块面板，
// 再按一下 / 点面板外 = 收起。状态挂在模组页的 State 里（一扇窗一个 State 的红线）。
//
// 现在面板内容：标题「层级设置」 + 下面一棵可折叠层级（缩进表示父子），
// 每行 = 三角(仅父行) + 图片(类型图标) + 文本(`昵称_测试_编号`) + 按钮(⋯)。
#include "LayerSetPanel.h"
#include "WinControls.h"
#include "RegionSystem.h"
#include "ImageSystem.h"
#include "WindowInstance.h"
#include "UiContext.h"
#include "../Theme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "core/Assets.h"   // UI_ICON 图标目录单源
#include "LayerSetPanel_Internal.h"

namespace ui {
namespace layerset {

// ====== 初始数据 = 空（用户口径「层级清空，按下图片或按钮沙盘生成，层级有数据」）======
// 层级不再塞测试树：画板上有什么元素，层级才有对应行（由 addRow 逐行追加）
void resetRows(State& st) {
    st.rows.clear();
    st.collapsed.assign(st.rows.size(), 0);   // 默认全展开（截图口径：三角朝下）
    st.checked.assign(st.rows.size(), 0);     // 多选勾选全清
    st.hidden.assign(st.rows.size(), 0);       // 隐藏标记全清
    st.menuRow = -1;                           // 行菜单收起
    st.menuHover = -1;
    st.menuConfirmDel = false;
    st.moveMode = false;                       // 移动模式退出
    st.moveRow = -1;
    st.moveTarget = -1;
    st.movePickHover = -1;
    st.hoverCancel = false;
    st.moveInT = 0.0f;                          // 动画进度清零
    st.flashStart = -1;
    st.flashCount = 0;
    st.flashT = 0.0f;
    st.multi = false;                         // 默认单选
    st.hoverRow = -1;
    st.hoverTri = -1;
    st.sel = -1;
    st.listDrag = false;
    st.flingV = 0.0f;
    st.pressRow = -1;
    st.pressMoved = false;
    st.inited = true;
}

// 行文本：就显示元素自己的名字（用户口径 2026-12-05：「层级怎么显示一堆_测试编号，我就设置了左底」）。
// 没名字的行给一个可读的占位（「图层 05」），不再往每行后缀 `_测试_编号`，
// 否则命名过的行看着像被系统改过名字。
std::string rowLabel(const State& st, int i) {
    const std::string& nm = st.rows[(size_t)i].name;
    if (!nm.empty()) return nm;
    char num[16];
    snprintf(num, sizeof(num), u8"图层 %02d", i + 1);
    return num;
}

// 追加一行（画板上新增元素时由模组页调用）：编号按当前位置自动生成，可撤销
void addRow(State& st, const std::string& name, int depth, int id) {
    st.inited = true;      // 已经有过真实行，别再被「首次展开」的复位清空
    pushUndo(st);
    st.rows.push_back(Row{ name, depth, id });
    st.collapsed.resize(st.rows.size(), 0);
    st.checked.resize(st.rows.size(), 0);
    st.hidden.resize(st.rows.size(), 0);
    st.sel = (int)st.rows.size() - 1;
    st.menuRow = -1;
    st.moveMode = false;
    st.moveRow = -1;
    st.moveTarget = -1;
    st.menuConfirmDel = false;
}

// 容器内嵌编辑新增：插在该容器子树末尾（depth = 父行 +1），层级面板里立刻显示成子级
void addRowUnder(State& st, const std::string& name, int parentId, int id) {
    int p = -1;
    for (int i = 0; i < (int)st.rows.size(); i++)
        if (st.rows[(size_t)i].id == parentId) { p = i; break; }
    if (p < 0) { addRow(st, name, 0, id); return; }
    const int d0 = st.rows[(size_t)p].depth;
    int at = p + 1;
    while (at < (int)st.rows.size() && st.rows[(size_t)at].depth > d0) at++;
    st.inited = true;
    pushUndo(st);
    st.rows.insert(st.rows.begin() + at, Row{ name, d0 + 1, id });
    st.collapsed.insert(st.collapsed.begin() + at, 0);
    st.checked.insert(st.checked.begin() + at, 0);
    st.hidden.insert(st.hidden.begin() + at, 0);
    st.sel = at;
    st.menuRow = -1;
    st.moveMode = false;
    st.moveRow = -1;
    st.moveTarget = -1;
    st.menuConfirmDel = false;
}

// 把一行（连带子树）搬到一个父行下面（成为子级）：分割线「绑定」时由模组页调用。
// 父行必须在 rows 里；找不到 / 目标已经是父行的直接子级 / 会把父行搬进它自己子树（成环）→ 不动。
void moveRowUnder(State& st, int rowIdx, int parentId) {
    if (rowIdx < 0 || rowIdx >= (int)st.rows.size()) return;
    int p = -1;
    for (int i = 0; i < (int)st.rows.size(); i++)
        if (st.rows[(size_t)i].id == parentId) { p = i; break; }
    if (p < 0 || p == rowIdx) return;
    // 已经是父行的直接子级（向上最近更浅行就是父行）→ 不动
    int pp = -1;
    for (int k = rowIdx - 1; k >= 0; k--)
        if (st.rows[(size_t)k].depth < st.rows[(size_t)rowIdx].depth) { pp = k; break; }
    if (pp == p) return;
    // 父行落在目标子树内 → 成环，拒绝
    int end = rowIdx + 1;
    subtreeRange(st, rowIdx, end);
    if (p >= rowIdx && p < end) return;
    const int d0 = st.rows[(size_t)p].depth;
    int endT = p + 1;
    subtreeRange(st, p, endT);
    pushUndo(st);
    moveSubtreeTo(st, rowIdx, endT, d0 + 1);
}

// 删一行（连带子树），可撤销：画板「删除」按钮与层级行删除走同一段删除逻辑
void deleteRow(State& st, int i) {
    if (i < 0 || i >= (int)st.rows.size()) return;
    pushUndo(st);
    deleteSubtree(st, i);
}

// 改行的显示名（画板元素换了图 → 层级名跟着换）
void setRowName(State& st, int i, const std::string& name) {
    if (i < 0 || i >= (int)st.rows.size()) return;
    pushUndo(st);
    st.rows[(size_t)i].name = name;
}

Rect dropRect(const Rect& btnRect, const Rect& pageRect, const State& st) {
    (void)btnRect;                                        // 右边缘不再跟钮走，直接贴页右边缘
    const float s = g_uiCtx.scale;
    const float pad = kPadX * s;
    const float w = panelWidthPx(pageRect, st);
    const float top = pageRect.pos.y + pad;
    // 下方也贴死页下边缘（用户口径「下方也修复」）；上边仍留 pad 给【层级】钮那一排
    const float h = std::max(1.0f, pageRect.pos.y + pageRect.size.y - top);
    float x = panelRightPx(pageRect) - w;
    x = std::max(pageRect.pos.x + pad, x);
    return Rect(Vec2(x, top), Vec2(std::min(w, pageRect.pos.x + pageRect.size.x - x), h));
}

bool panelCovers(const Rect& btnRect, const Rect& pageRect, const State& st, const Vec2& m) {
    if (!st.open) return false;
    const float s = g_uiCtx.scale;
    const Rect p = dropRect(btnRect, pageRect, st);
    // 左边多让出 kEdgeHit 一条：那是拉宽的握把，也算面板的
    const Rect hit(Vec2(p.pos.x - kEdgeHit * s, p.pos.y), Vec2(p.size.x + kEdgeHit * s, p.size.y));
    return hit.contains(m);
}


}  // namespace layerset
}  // namespace ui
