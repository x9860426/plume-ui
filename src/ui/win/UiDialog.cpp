#include "UiDialog.h"
#include "WinControls.h"
#include "UiContext.h"
#include <algorithm>

namespace ui {
namespace uidlg {

Layout layout(const WindowInstance& win, int btnCount, float bodyH, float btnW) {
    Layout L;
    const float s = g_uiCtx.scale;
    const float padX = 24.0f * s;
    const float cx = win.x + padX;
    const float cw = std::max(1.0f, win.w - padX * 2.0f);

    L.title = Rect(Vec2(cx, win.y + 16.0f * s), Vec2(cw, 26.0f * s));
    L.sep   = Rect(Vec2(cx, win.y + 44.0f * s), Vec2(cw, 1.0f * s));
    L.body  = Rect(Vec2(cx, win.y + 66.0f * s),
                   Vec2(cw, std::max(1.0f, bodyH * s)));

    L.btnCount = std::clamp(btnCount, 0, kMaxBtn);
    const float bw = btnW * s;
    const float bh = 36.0f * s;
    const float gap = 12.0f * s;
    const float total = bw * (float)L.btnCount + gap * (float)(L.btnCount > 0 ? L.btnCount - 1 : 0);
    const float bx = win.x + (win.w - total) * 0.5f;
    const float by = win.y + win.h - 56.0f * s;
    for (int i = 0; i < L.btnCount; i++)
        L.btn[i] = Rect(Vec2(bx + (bw + gap) * (float)i, by), Vec2(bw, bh));
    return L;
}

void drawTitle(RenderDevice* dev, const WindowInstance& win, const Layout& L,
               const char* title, float alpha) {
    (void)win;
    const ThemeColors& c = currentColors();
    wctl::drawTextScaled(dev, g_uiCtx.font, title, L.title,
                         Color(c.text.r, c.text.g, c.text.b, alpha), 16.0f, 0);
    drawRect(dev, L.sep, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, alpha));
}

void drawAction(RenderDevice* dev, const Rect& r, const char* label,
                int kind, bool hover, float alpha) {
    if (kind <= 1) {
        if (kind == 0) wctl::drawBtnAccent(dev, r, label, hover, alpha, 14.0f);
        else           wctl::drawBtnSecondary(dev, r, label, hover, alpha, 14.0f);
        return;
    }
    // 危险按钮：主题 danger 单源，不另写 RGB；武装态更亮 + 亮描边，提示「已经点过一次」
    const ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const float rad = 6.0f * s;
    const float fill = (kind == 3) ? (hover ? 1.0f : 0.92f)
                                   : (hover ? 0.85f : 0.72f);
    drawRoundedRect(dev, r, Color(c.danger.r, c.danger.g, c.danger.b, fill * alpha), rad);
    drawRoundedBorder(dev, r,
                      Color(1.0f, 1.0f, 1.0f, ((kind == 3) ? 0.75f : 0.25f) * alpha),
                      1.0f * s, rad);
    wctl::drawTextScaled(dev, g_uiCtx.font, label, r,
                         Color(1.0f, 1.0f, 1.0f, alpha), 14.0f, 1);
}

}   // namespace uidlg
}   // namespace ui
