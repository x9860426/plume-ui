// ModPage_Card.cpp：可视化编辑页（页面库 / 道具页）几何单源。
#include "WinHandlers_ModPage.h"
#include <algorithm>

namespace ui {
namespace modpage {

// 内容卡片右上角「⋯」更多钮：与【页面】卡片同一落点（右上 5 内边、22×22），
// 点它弹菜单（复制一份 / 复制 ID / 删除），点卡体才是进编辑页。
Rect itemCardMoreRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float d = 22.0f * s;
    return Rect(Vec2(card.pos.x + card.size.x - 5.0f * s - d, card.pos.y + 5.0f * s),
                Vec2(d, d));
}

// 内容卡片左上角勾选框：与【页面】卡片同一落点（5 内边、18×18），只在多选模式画
Rect itemCardChkRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float d = 18.0f * s;
    return Rect(Vec2(card.pos.x + 5.0f * s, card.pos.y + 5.0f * s), Vec2(d, d));
}

// ---- 道具/3D方块多选（按内容 id 记；切标签清空）----
bool baseSelHas(const State& st, const std::string& id) {
    return std::find(st.baseSel.begin(), st.baseSel.end(), id) != st.baseSel.end();
}

void baseSelToggle(State& st, const std::string& id) {
    if (id.empty()) return;
    auto it = std::find(st.baseSel.begin(), st.baseSel.end(), id);
    if (it == st.baseSel.end()) st.baseSel.push_back(id);
    else                        st.baseSel.erase(it);
}

void baseSelClear(State& st) {
    st.baseSel.clear();
    st.baseMulti = false;
}

int baseSelCount(const State& st) { return (int)st.baseSel.size(); }

std::vector<std::string> baseSelIds(const State& st) { return st.baseSel; }

bool baseBarVisible(const State& st) {
    return st.baseTab <= 2;
}

// 工具条已固定到左栏左下角（wiPageBarBox），标题行不再被占宽，这个预留量恒为 0；
// 保留函数是为了让「标题可用宽」那处调用点不改形状，将来若再挪回标题行只改这里。
float itemBarReservePx(const State&) { return 0.0f; }

WIPageBar itemBaseBarBox(const Rect& area, const State& st) {
    return wiPageBarBox(itemSideRect(area), baseSelCount(st), st.baseMulti);
}

Rect itemArea(const WindowInstance& win) {
    const float s = g_uiCtx.scale;
    const float left = win.x + bandWidth() + kBoxInsetX * s;
    return Rect(Vec2(left, win.y + kBoxInsetY * s),
                Vec2(std::max(0.0f, win.x + win.w - kBoxInsetX * s - left),
                     win.h - 2.0f * kBoxInsetY * s));
}

Rect itemSideRect(const Rect& a) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(a.pos.x + kItemPad * s, a.pos.y + kItemPad * s),
                Vec2(kItemSideW * s, std::max(0.0f, a.size.y - 2.0f * kItemPad * s)));
}

Rect itemTabRect(const Rect& a, int i) {
    const float s = g_uiCtx.scale;
    const Rect side = itemSideRect(a);
    const float top = side.pos.y + 6.0f * s;
    return Rect(Vec2(side.pos.x + 6.0f * s, top + (float)i * (kItemTabH + kItemTabGap) * s),
                Vec2(std::max(0.0f, side.size.x - 12.0f * s), kItemTabH * s));
}

// ---- 页签表（单源）：五个内容类目 ----
int baseTabCount(const State&) { return kItemTabs; }

int baseTabAt(const State&, int i) { return i; }

const char* baseTabLabel(const State&, int i) {
    static const char* kKern[kItemTabs] = {
        u8"标准方块", u8"道具", u8"3D方块", u8"特色方块", u8"生物"
    };
    return (i >= 0 && i < kItemTabs) ? kKern[i] : u8"";
}

Rect itemContRect(const Rect& a) {
    const float s = g_uiCtx.scale;
    const Rect side = itemSideRect(a);
    const float x = side.pos.x + side.size.x + kItemGap * s;
    return Rect(Vec2(x, side.pos.y),
                Vec2(std::max(0.0f, a.pos.x + a.size.x - kItemPad * s - x), side.size.y));
}

} // namespace modpage
} // namespace ui