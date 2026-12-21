// AI生成
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "../Element.h"
#include "../Theme.h"
#include "UiEngineContext.h"
#include "app/AppWindow.h"
#include <chrono>
#include <cstdio>

namespace ui {

// ============================================================
// 退出确认窗口（handler_exit_confirm）
// 对照参考 UIManagerOverlays.inl L199-287 renderExitConfirmPanel
//   面板 440×280 圆角12 + 全屏遮罩140
//   标题"是否退出游戏"（青色）+ 分隔线
//   "感谢你的游玩"（居中）+ "本次游玩时间：HH:MM:SS"（居中灰色）
//   "确认退出"（红色按钮）+ "取消"（灰色按钮）
// ============================================================
namespace exit_confirm {

struct Layout {
    Rect titleRect;       // 标题"是否退出游戏"
    Rect sepRect;         // 分隔线
    Rect thanksRect;      // "感谢你的游玩"
    Rect timeRect;        // "本次游玩时间：HH:MM:SS"
    Rect okBtn;           // 确认退出（红色 120×40）
    Rect cancelBtn;       // 取消（灰色 120×40）
};

static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float padX = 24.0f * s;
    float cx = win.x + padX, cw = win.w - padX * 2.0f;
    // 标题（y 偏移 18）
    float y = win.y + 18.0f * s;
    L.titleRect = Rect(Vec2(cx, y), Vec2(cw, 28.0f * s));
    // 分隔线（y 偏移 46）
    L.sepRect = Rect(Vec2(cx, win.y + 46.0f * s), Vec2(cw, 1.0f * s));
    // 感谢语（y 偏移 70，居中）
    L.thanksRect = Rect(Vec2(win.x, win.y + 70.0f * s), Vec2(win.w, 24.0f * s));
    // 游玩时长（y 偏移 110，居中）
    L.timeRect = Rect(Vec2(win.x, win.y + 110.0f * s), Vec2(win.w, 24.0f * s));
    // 按钮（底部 -56 偏移，120×40，间距 24）
    float btnW = 120.0f * s, btnH = 40.0f * s, gap = 24.0f * s;
    float totalBtnW = btnW * 2.0f + gap;
    float btnY = win.y + win.h - 56.0f * s;
    float okX = win.x + (win.w - totalBtnW) * 0.5f;
    L.okBtn = Rect(Vec2(okX, btnY), Vec2(btnW, btnH));
    L.cancelBtn = Rect(Vec2(okX + btnW + gap, btnY), Vec2(btnW, btnH));
    return L;
}

struct State { bool hoverOk = false; bool hoverCancel = false; };

} // namespace exit_confirm

void renderExitConfirm(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    exit_confirm::Layout L = exit_confirm::layout(win);
    exit_confirm::State& s = win.getState<exit_confirm::State>();
    float sc = g_uiCtx.scale;

    // 标题"是否退出游戏"（青色，参考 IM_COL32(0,130,160,255)）
    Color titleColor(0.0f, 130.0f / 255.0f, 160.0f / 255.0f, alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"是否退出游戏", L.titleRect, titleColor, 16.0f, 0);
    // 分隔线
    drawRect(dev, L.sepRect, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, alpha));
    // "感谢你的游玩"（居中，深灰）
    Color thanksColor(0.2f, 0.2f, 0.25f, alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"感谢你的游玩", L.thanksRect, thanksColor, 15.0f, 1);
    // 游玩时长（居中，灰色）
    double elapsed = 0.0;
    if (AppWindow* app = currentApp()) elapsed = app->appElapsedSec();
    if (elapsed < 0) elapsed = 0;
    int totalSec = (int)elapsed;
    int hh = totalSec / 3600;
    int mm = (totalSec % 3600) / 60;
    int ss = totalSec % 60;
    char timeBuf[64];
    snprintf(timeBuf, sizeof(timeBuf), u8"本次游玩时间：%02d:%02d:%02d", hh, mm, ss);
    Color timeColor(0.4f, 0.4f, 0.45f, alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font, timeBuf, L.timeRect, timeColor, 14.0f, 1);

    // 确认退出（红色按钮：底 0.85/0.25/0.25，hover 0.90/0.35/0.35，文字白色）
    Color okBg = s.hoverOk ? Color(0.90f, 0.35f, 0.35f, alpha) : Color(0.85f, 0.25f, 0.25f, alpha);
    drawRoundedRect(dev, L.okBtn, okBg, 6.0f * sc);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"确认退出", L.okBtn,
                         Color(1.0f, 1.0f, 1.0f, alpha), 14.0f, 1);
    // 取消（灰色按钮：底 0.90/0.90/0.93，hover 0.83/0.83/0.88，文字 0.35/0.35/0.40）
    Color cancelBg = s.hoverCancel ? Color(0.83f, 0.83f, 0.88f, alpha) : Color(0.90f, 0.90f, 0.93f, alpha);
    Color cancelTx(0.35f, 0.35f, 0.40f, alpha);
    drawRoundedRect(dev, L.cancelBtn, cancelBg, 6.0f * sc);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"取消", L.cancelBtn, cancelTx, 14.0f, 1);
}

bool clickExitConfirm(WindowInstance& win, const Vec2& m) {
    exit_confirm::Layout L = exit_confirm::layout(win);
    if (L.okBtn.contains(m)) {
        // 确认退出 → 直接关闭应用窗口（X 为全局行为，任何页面一致）
        if (AppWindow* app = currentApp()) app->requestClose();
        return true;
    }
    if (L.cancelBtn.contains(m)) {
        // 取消 → 关闭退出确认窗
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

void hoverExitConfirm(WindowInstance& win, const Vec2& m) {
    exit_confirm::Layout L = exit_confirm::layout(win);
    exit_confirm::State& s = win.getState<exit_confirm::State>();
    s.hoverOk = L.okBtn.contains(m);
    s.hoverCancel = L.cancelBtn.contains(m);
}

} // namespace ui