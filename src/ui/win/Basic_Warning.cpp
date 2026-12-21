#include "WinHandlers.h"
#include "UiContext.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "app/AppWindow.h"
#include "ImageSystem.h"
#include "config/FpsQualityApi.hpp"
#include "../Element.h"
#include "../Theme.h"
#include "core/Assets.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui {

// ============================================================
// 警告窗口（对照参考 L998-1062：⚠图标 + 消息 + 确定/取消按钮）
// ============================================================
namespace warning {

struct Layout {
    Rect iconRect;    // ⚠ 图标区（28px Bold 橙色居中）
    Rect msgRect;     // 消息正文（13px 居中）
    Rect okBtn;       // 确定按钮（渐变主按钮 90×30）
    Rect cancelBtn;   // 取消按钮（次按钮 90×30）
};
static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float top = win.y + (win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f);
    float cx = win.x + 20.0f * s, cw = win.w - 40.0f * s;
    float cy = top + 16.0f * s;
    L.iconRect = Rect(Vec2(cx, cy), Vec2(cw, 40.0f * s));
    cy += 44.0f * s;
    L.msgRect = Rect(Vec2(cx, cy), Vec2(cw, 40.0f * s));
    // 按钮行：btnY = fy + fh - bottomH(48) + 10（参考 L1041）
    float btnY = win.y + win.h - 48.0f * s + 10.0f * s;
    float btnW = 90.0f * s, gap = 16.0f * s;
    float okX = win.x + (win.w - btnW * 2.0f - gap) * 0.5f;
    L.okBtn = Rect(Vec2(okX, btnY), Vec2(btnW, 30.0f * s));
    L.cancelBtn = Rect(Vec2(okX + btnW + gap, btnY), Vec2(btnW, 30.0f * s));
    return L;
}
struct State { bool hoverOk = false; bool hoverCancel = false; };

} // namespace warning

void renderWarning(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    warning::Layout L = warning::layout(win);
    warning::State& s = win.getState<warning::State>();

    // ⚠ 图标：28px Bold 警告色居中（颜色单源：ThemeColors::danger）
    wctl::drawTextScaled(dev, g_uiCtx.font, "⚠", L.iconRect,
                         Color(c.danger.r, c.danger.g, c.danger.b, alpha), 28.0f, 1);
    // 消息：13px text@200 居中（参考 L1038-1039）
    wctl::drawTextScaled(dev, g_uiCtx.font, win.warningMsg.c_str(), L.msgRect,
                         Color(c.text.r, c.text.g, c.text.b,
                               200.0f / 255.0f * alpha), 13.0f, 1);
    // 确定 = 渐变主按钮；取消 = inputBg@220 次按钮（参考 L1048-1061）
    wctl::drawBtn(dev, L.okBtn, "确定", s.hoverOk, alpha, 13.0f);
    wctl::drawBtnSecondary(dev, L.cancelBtn, "取消", s.hoverCancel, alpha, 13.0f);
}

bool clickWarning(WindowInstance& win, const Vec2& m) {
    warning::Layout L = warning::layout(win);
    if (L.okBtn.contains(m) || L.cancelBtn.contains(m)) {
        g_layerStack.closeWindow(win.id);  // 两个按钮都关闭警告
        return true;
    }
    return false;
}

void hoverWarning(WindowInstance& win, const Vec2& m) {
    warning::Layout L = warning::layout(win);
    warning::State& s = win.getState<warning::State>();
    s.hoverOk = L.okBtn.contains(m);
    s.hoverCancel = L.cancelBtn.contains(m);
}

} // namespace ui