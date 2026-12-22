// ModPage_Geom.cpp：模组设置页的几何 + 标签模型（计数 / 归一 / 标签↔分割区）。
//   几何单源：渲染、命中、悬停三处都调这里，禁止在绘制里就地算。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// 模组内容网格（modIdsFor / kernCount / modSelfCount / cardsForTab / isoThumbForBlock / drawBlockItemIcon）
// 随 ContentRegistry / IsoIcon / 模组清单 删除（2026-12-22 清理模组残留）。

float visSum(const State& st) {
    float s = 0.0f;
    for (int i = 0; i < kRegionCount; i++) if (st.vis[i]) s += st.w[i];
    return (s > 1e-4f) ? s : 1.0f;
}

void normalize(State& st) {
    const float s = visSum(st);
    for (int i = 0; i < kRegionCount; i++)
        st.w[i] = st.vis[i] ? (st.w[i] / s) : 0.0f;
}

// ---- 标签 ↔ 分割区（单源）：分割只决定「显示哪块」，内容状态全在标签自己身上 ----
bool itemHasPage(int itemId) { return itemId == 0 || itemId == 2 || itemId == 3; }
                                              // 设置 / 文件管理编辑 / 文件内容

// 该列「带页面」的标签个数：<=1 表示没有可切换对象，点它只能开/关
int pageItemCount(const State& st, int r) {
    int n = 0;
    for (const auto& it : st.items[r]) if (itemHasPage(it.id)) n++;
    return n;
}

// activeItem 越界/被删 → 退化到该列第一个带页面的标签（一个都没有则 -1）
int syncActive(State& st, int r) {
    const int n = (int)st.items[r].size();
    int& a = st.activeItem[r];
    if (a >= 0 && a < n) return a;
    a = -1;
    for (int k = 0; k < n; k++) if (itemHasPage(st.items[r][k].id)) { a = k; break; }
    return a;
}

// 该列此刻「确实在显示页面」的标签下标（active 且 open 且带页面），否则 -1 = 该区域无 UI
int shownItem(const State& st, int r) {
    const int a = st.activeItem[r];
    if (a < 0 || a >= (int)st.items[r].size()) return -1;
    const ModItem& it = st.items[r][a];
    return (it.open && itemHasPage(it.id)) ? a : -1;
}

// 打开一份文件内容标签：同一列已开过同一路径 → 直接切过去（不重复开）
void openDocTab(State& st, int i, const std::string& path) {
    if (i < 0 || i >= kRegionCount || path.empty()) return;
    for (int k = 0; k < (int)st.items[i].size(); k++) {
        if (st.items[i][k].id == 3 && st.items[i][k].docPath == path) {
            st.activeItem[i] = k;
            st.items[i][k].open = true;
            return;
        }
    }
    ModItem ni;
    ni.id      = 3;
    ni.page    = 0;
    ni.hover   = -1;
    ni.open    = true;
    ni.docPath = path;
    st.items[i].push_back(ni);
    st.activeItem[i] = (int)st.items[i].size() - 1;
}

// 删除某列第 k 枚标签（活动指针与悬停止标一起收尾，然后按规则重选显示对象）
void removeItemAt(State& st, int i, int k) {
    if (i < 0 || i >= kRegionCount) return;
    if (k < 0 || k >= (int)st.items[i].size()) return;
    const int a = st.activeItem[i];
    st.items[i].erase(st.items[i].begin() + k);
    if (a > k) st.activeItem[i] = a - 1;        // 后面的下标整体前移
    else if (a == k) st.activeItem[i] = -1;     // 删的正是显示的那枚 → 交给 syncActive 重选
    st.chipHoverR = -1;
    st.chipHoverI = -1;
    st.chipHoverOnX = false;
    syncActive(st, i);
}

} // namespace modpage
} // namespace ui