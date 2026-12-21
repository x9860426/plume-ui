#include "CtxMenu.h"
#include "WinControls.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "WinHandlers.h"     // modPageBgColor / modPageReadableFg / modPageBoxAlpha 单源
#include <algorithm>
#include <utility>

namespace ui {
namespace ctxmenu {

namespace {

constexpr float kRowH = 26.0f;      // 行高（逻辑像素，×scale）

std::vector<Item>        g_items;
std::function<void(int)> g_pick;

struct MenuState {
    int hover = -1;
};

// 渲染 / 命中 / 悬停三处共用同一份行矩形（单源，禁止各算一套）
Rect rowRect(const WindowInstance& win, int i, int n) {
    const float itemH = win.h / (float)std::max(1, n);
    return Rect(Vec2(win.x, win.y + (float)i * itemH), Vec2(win.w, itemH));
}

}   // namespace

void setItems(std::vector<Item> items, std::function<void(int op)> onPick) {
    g_items = std::move(items);
    g_pick = std::move(onPick);
}

void render(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    MenuState& s = win.getState<MenuState>();
    const int n = (int)g_items.size();
    if (n == 0) return;

    // 底 / 字取模组页那两个可调单源（用户把底色调白时菜单就是白底黑字）
    const Color bg = modPageBgColor();
    const Color fg = modPageReadableFg();
    const float sc = g_uiCtx.scale;

    // WIN_TRANSPARENT：系统不画底板，这里自绘整窗底（圆角与配置表 cornerRadii 对齐）
    const float bgA = std::max(modPageBoxAlpha(), 0.45f);
    drawRoundedRect(dev, Rect(Vec2(win.x, win.y), Vec2(win.w, win.h)),
                    Color(bg.r, bg.g, bg.b, bgA * alpha), 8.0f * sc);

    for (int i = 0; i < n; i++) {
        const Item& e = g_items[(size_t)i];
        const Rect row = rowRect(win, i, n);
        if (i == s.hover && e.enabled)
            drawRoundedRect(dev, Rect(Vec2(row.pos.x + 4.0f * sc, row.pos.y),
                                      Vec2(std::max(0.0f, row.size.x - 8.0f * sc), row.size.y)),
                            Color(fg.r, fg.g, fg.b, 0.12f * alpha), 4.0f * sc);
        if (e.separatorAbove)
            drawRect(dev, Rect(Vec2(row.pos.x + 8.0f * sc, row.pos.y),
                               Vec2(std::max(0.0f, row.size.x - 16.0f * sc), 1.0f * sc)),
                     Color(fg.r, fg.g, fg.b, 0.10f * alpha));

        const float ta = e.enabled ? (i == s.hover ? 1.0f : 0.86f) : 0.30f;
        wctl::drawTextScaled(dev, g_uiCtx.font, e.label.c_str(),
                             Rect(Vec2(row.pos.x + 14.0f * sc, row.pos.y - 1.0f * sc),
                                  Vec2(std::max(0.0f, row.size.x - 22.0f * sc), row.size.y)),
                             Color(fg.r, fg.g, fg.b, ta * alpha), 12.0f, 0);
    }
}

bool click(WindowInstance& win, const Vec2& m) {
    const int n = (int)g_items.size();
    for (int i = 0; i < n; i++) {
        if (!rowRect(win, i, n).contains(m)) continue;
        const Item& e = g_items[(size_t)i];
        // 灰项点了也收起（不执行）；执行放在收起前，回调里可能再开别的窗
        if (e.enabled && g_pick) g_pick(e.op);
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return true;   // 菜单自己吃掉所有点击（不穿透）
}

void hover(WindowInstance& win, const Vec2& m) {
    MenuState& s = win.getState<MenuState>();
    const int n = (int)g_items.size();
    s.hover = -1;
    for (int i = 0; i < n; i++) {
        if (rowRect(win, i, n).contains(m)) { s.hover = i; return; }
    }
}

}   // namespace ctxmenu
}   // namespace ui
