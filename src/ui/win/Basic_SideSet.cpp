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
#include "WinHandlers_Basic_Internal.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui {

// ============================================================
// 侧边设置（对照参考 L1167-1325：左侧标签栏 + 右侧内容 + 底部按钮）
// 系统画整体底板@230/外框@60；侧栏底板/标签/内容由本模块绘制
// ============================================================
namespace sideset {

static const char* ITEMS[] = {"常规", "显示", "音频", "网络", "高级"};
static constexpr int ITEM_COUNT = 5;
// 内容页静态展示值（参考视觉默认）
static constexpr int BRIGHTNESS = 65;
static constexpr int VOLUME = 50;

struct Layout {
    Rect sidePanel;          // 侧栏底板（bg3@240 左圆角10）
    Rect items[ITEM_COUNT];  // 标签项（itemH32，圆角6）
    float contentX, contentW;// 内容区起点/宽（不含具体控件）
    Rect saveBtn, cancelBtn; // 底部按钮（同设置窗）
};
static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float sideW = 100.0f * s;
    L.sidePanel = Rect(Vec2(win.x, win.y), Vec2(sideW, win.h));
    float itemH = 32.0f * s, startY = win.y + 16.0f * s;
    for (int i = 0; i < ITEM_COUNT; i++)
        L.items[i] = Rect(Vec2(win.x + 8.0f * s, startY + i * itemH),
                          Vec2(sideW - 16.0f * s, itemH - 4.0f * s));
    L.contentX = win.x + sideW + 12.0f * s;
    L.contentW = win.w - sideW - 24.0f * s;

    float sc2 = s;
    float btnY = win.y + win.h - 44.0f * sc2 + 8.0f * sc2;
    float saveW = 80.0f * sc2;
    L.saveBtn = Rect(Vec2(win.x + win.w - saveW - 16.0f * sc2, btnY),
                     Vec2(saveW, 28.0f * sc2));
    L.cancelBtn = Rect(Vec2(win.x + win.w - saveW - 80.0f * sc2 - 28.0f * sc2, btnY),
                       Vec2(80.0f * sc2, 28.0f * sc2));
    return L;
}
struct State { int hoverItem = -1; bool hoverSave = false; bool hoverCancel = false; };

// 侧栏标签项绘制（对照参考 L1196-1214：选中=垂直渐变accent→accent2/纯accent
// +btnText；hover=tabBg@200+text@220；普通=text@160）
static void drawSideItem(RenderDevice* dev, const Rect& r, const char* text,
                         bool selected, bool hovered, float alpha) {
    ThemeColors& c = currentColors();
    float rad = 6.0f * g_uiCtx.scale * g_uiCtx.radiusScale();
    if (selected) {
        if (c.antialias) {
            drawRoundedGradientRect(dev, r,
                Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                Color(c.accent2.r, c.accent2.g, c.accent2.b, alpha), rad);
        } else {
            drawRoundedRect(dev, r,
                Color(c.accent.r, c.accent.g, c.accent.b, alpha), rad);
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.btnText.r, c.btnText.g, c.btnText.b, alpha), 12.0f, 1);
    } else if (hovered) {
        drawRoundedRect(dev, r, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b,
                                      200.0f / 255.0f * alpha), rad);
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.text.r, c.text.g, c.text.b,
                                   220.0f / 255.0f * alpha), 12.0f, 1);
    } else {
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.text.r, c.text.g, c.text.b,
                                   160.0f / 255.0f * alpha), 12.0f, 1);
    }
}

// 内容页绘制（对照参考 L1223-1304 五页表单；cy 从 fy+16 起逐行推进）
static void drawContentPage(RenderDevice* dev, const WindowInstance& win,
                            const Layout& L, int page, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float x = L.contentX, w = L.contentW;
    float cy = win.y + 16.0f * s;
    float rowH = 56.0f * s;

    if (page == 0) {
        // 常规：名称 + 语言（参考 L1223-1237）
        form::drawLabel(dev, x, cy, w, "名称", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "用户", nullptr, false, false, alpha);
        cy += rowH;
        form::drawLabel(dev, x, cy, w, "语言", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "中文", nullptr, false, false, alpha);
    } else if (page == 1) {
        // 显示：分辨率 + 亮度滑条（参考 L1238-1256）
        form::drawLabel(dev, x, cy, w, "分辨率", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "1920×1080", nullptr, false, false, alpha);
        cy += rowH;
        form::drawLabel(dev, x, cy, 80.0f * s, "亮度", alpha);
        wctl::drawSlider(dev, Rect(Vec2(x + 90.0f * s, cy + 6.0f * s),
                                   Vec2(w - 130.0f * s, 6.0f * s)),
                         (float)BRIGHTNESS / 100.0f, false, alpha);
    } else if (page == 2) {
        // 音频：主音量滑条 + 音效（参考 L1257-1275）
        form::drawLabel(dev, x, cy, 80.0f * s, "主音量", alpha);
        wctl::drawSlider(dev, Rect(Vec2(x + 90.0f * s, cy + 6.0f * s),
                                   Vec2(w - 130.0f * s, 6.0f * s)),
                         (float)VOLUME / 100.0f, false, alpha);
        cy += 40.0f * s;
        form::drawLabel(dev, x, cy, w, "音效", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "环绕声", nullptr, false, false, alpha);
    } else if (page == 3) {
        // 网络：连接 + 延迟（参考 L1276-1286；延迟值用 accent 色）
        form::drawLabel(dev, x, cy, w, "连接", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "WiFi已连接", nullptr, false, false, alpha);
        cy += rowH;
        form::drawLabel(dev, x, cy, w, "延迟", alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, "12ms",
                             Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                             Color(c.accent.r, c.accent.g, c.accent.b, alpha), 12.0f, 0);
    } else {
        // 高级：调试模式勾选 + 日志级别（参考 L1287-1303）
        form::drawLabel(dev, x, cy, w, "调试模式", alpha);
        wctl::drawCheck(dev, Rect(Vec2(x, cy + 4.0f * s), Vec2(16.0f * s, 16.0f * s)),
                        true, false, alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, "启用",
                             Rect(Vec2(x + 16.0f * s + 8.0f * s, cy),
                                  Vec2(w - 24.0f * s, 24.0f * s)),
                             Color(c.text.r, c.text.g, c.text.b, alpha), 12.0f, 0);
        cy += 40.0f * s;
        form::drawLabel(dev, x, cy, w, "日志级别", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "详细", nullptr, false, false, alpha);
    }
}

} // namespace sideset

void renderSideSettings(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    sideset::Layout L = sideset::layout(win);
    sideset::State& s = win.getState<sideset::State>();
    float sc = g_uiCtx.scale;

    // 侧栏底板：surfaceAlt@240 左圆角10 + accent@80 边框（参考 L1181-1185）
    // 底色调 surfaceAlt（主题基础面低一档）：bg3 在部分主题是背景高光/输入悬停色，偏亮
    float sideRadius = 10.0f * sc * g_uiCtx.radiusScale();
    {
        const Color alt = surfaceAlt(c);
        drawLeftRoundedRect(dev, L.sidePanel, Color(alt.r, alt.g, alt.b,
                                                    240.0f / 255.0f * alpha), sideRadius);
    }
    drawLeftRoundedBorder(dev, L.sidePanel,
                          Color(c.accent.r, c.accent.g, c.accent.b,
                                80.0f / 255.0f * alpha),
                          g_uiCtx.borderWidth(), sideRadius);

    // 5 个标签项（选中页 = win.tabSel，RegionSystem 语义单源）
    for (int i = 0; i < sideset::ITEM_COUNT; i++)
        sideset::drawSideItem(dev, L.items[i], sideset::ITEMS[i],
                              win.tabSel == i, s.hoverItem == i, alpha);

    // 内容页（0-4）
    sideset::drawContentPage(dev, win, L, win.tabSel, alpha);

    // 底部按钮（参考 L1306-1324）
    wctl::drawBtn(dev, L.saveBtn, "确定", s.hoverSave, alpha, 12.0f);
    wctl::drawBtnSecondary(dev, L.cancelBtn, "取消", s.hoverCancel, alpha, 12.0f);
}

bool clickSideSettings(WindowInstance& win, const Vec2& m) {
    sideset::Layout L = sideset::layout(win);
    for (int i = 0; i < sideset::ITEM_COUNT; i++) {
        if (L.items[i].contains(m)) { win.tabSel = i; return true; }
    }
    if (L.saveBtn.contains(m) || L.cancelBtn.contains(m)) {
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

void hoverSideSettings(WindowInstance& win, const Vec2& m) {
    sideset::Layout L = sideset::layout(win);
    sideset::State& s = win.getState<sideset::State>();
    s.hoverItem = -1;
    for (int i = 0; i < sideset::ITEM_COUNT; i++)
        if (L.items[i].contains(m)) { s.hoverItem = i; break; }
    s.hoverSave = L.saveBtn.contains(m);
    s.hoverCancel = L.cancelBtn.contains(m);
}

} // namespace ui