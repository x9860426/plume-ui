// AI生成
// ============================================================
// 宽屏首次提示（handler_wide_hint）
// 用途：设备比例超出 16:9（17:9 ~ 21:9 及以上）时，UI 按高度缩放会显得偏小。
// 首次进游戏自动把界面缩放提到 120%，弹本窗告知；用户不同意可一键改回。
// 只在首次提示一次：assets/config/wide_hint.txt 落盘标记（保存到本地）。
// ============================================================
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "UiEngineContext.h"
#include "../Element.h"
#include "../Theme.h"
#include "core/Assets.h"
#include "platform/iface/IFileSystem.hpp"
#include <cmath>
#include <cstdio>
#include <string>

namespace ui {
namespace widehint {

// 触发线：16:9(1.778) 不触发；17:9(1.889) 起触发。
// 取 1.85（≈16.65:9）留一点余量，16:9 / 16:10 不误判。
static constexpr float kWideAspect = 1.85f;
// 宽屏自动缩放档（用户口径 2026-12-12：宽屏为保证正常体验给 120%）
static constexpr float kWideScale = 1.2f;
// 已提示标记（保存到本地；只在首次进入游戏时提示一次）
static constexpr const char* kMarkFile = "assets/config/wide_hint.txt";

struct State {
    float origScale = 1.0f;   // 自动改动前的缩放（点「不同意」改回这个值）
    int   ratio9    = 16;     // 设备「宽:9」的宽值（如 21，即 21:9）
    bool  hoverOk   = false;
    bool  hoverNo   = false;
};

struct Layout {
    Rect title, line1, line2, line3, okBtn, noBtn;
};

static Layout layout(const WindowInstance& win) {
    const float s = g_uiCtx.scale;
    Layout L;
    const float padX = 24.0f * s;
    const float w = win.w - padX * 2.0f;
    const float x = win.x + padX;
    const float y = win.y + 18.0f * s;
    L.title = Rect(Vec2(x, y), Vec2(w, 28.0f * s));
    L.line1 = Rect(Vec2(x, y + 38.0f * s), Vec2(w, 26.0f * s));
    L.line2 = Rect(Vec2(x, y + 70.0f * s), Vec2(w, 22.0f * s));
    L.line3 = Rect(Vec2(x, y + 96.0f * s), Vec2(w, 34.0f * s));
    const float btnW = 140.0f * s, btnH = 40.0f * s, gap = 20.0f * s;
    const float total = btnW * 2.0f + gap;
    const float bx = win.x + (win.w - total) * 0.5f;
    const float by = win.y + win.h - 56.0f * s;
    L.okBtn = Rect(Vec2(bx, by), Vec2(btnW, btnH));
    L.noBtn = Rect(Vec2(bx + btnW + gap, by), Vec2(btnW, btnH));
    return L;
}

static bool alreadyHinted() {
    std::string txt;
    return readFileUtf8(assetPath(kMarkFile).c_str(), txt);
}

static void writeMark() {
    if (plat::IFileSystem* fs = plat::createFileSystem())
        fs->ensureDir(assetPath("assets/config"));
    writeFileUtf8(assetPath(kMarkFile).c_str(), "1\n");
}

// 每帧调用（宿主 frameBegin）。内部进程内只探测一次，之后零开销。
void maybePrompt(int screenW, int screenH) {
    static bool checked = false;
    if (checked) return;
    checked = true;
    if (screenW <= 0 || screenH <= 0) return;
    if (alreadyHinted()) return;

    const float aspect = (float)screenW / (float)screenH;
    if (aspect < kWideAspect) return;   // 16:9 及更方：比例正常，不提示

    const float orig = g_uiCtx.uiScaleUser;
    g_uiCtx.uiScaleUser = kWideScale;   // 生效倍率每帧派生，下一帧全 UI 跟随
    gset::persist::flush();             // 立即落盘：重启后仍是 120%（提示只出一次）

    const int wid = g_layerStack.createWindow("wide_hint");
    if (WindowInstance* w = g_layerStack.findWindow(wid)) {
        State& st = w->getState<State>();
        st.origScale = orig;
        st.ratio9    = (int)(aspect * 9.0f + 0.5f);   // 四舍五入成「?:9」
    }
    writeMark();   // 只提示一次（首次进入游戏，保存到本地）
}

void renderWideHint(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    const Layout L = layout(win);
    State& st = win.getState<State>();
    const float s = g_uiCtx.scale;

    // 标题
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"屏幕比例提示", L.title,
                         Color(c.accent.r, c.accent.g, c.accent.b, alpha), 17.0f, 1);

    // 行1：设备比例
    char ratioBuf[32];
    std::snprintf(ratioBuf, sizeof(ratioBuf), u8"你设备是 %d:9", st.ratio9);
    wctl::drawTextScaled(dev, g_uiCtx.font, ratioBuf, L.line1,
                         Color(c.text.r, c.text.g, c.text.b, alpha), 15.0f, 1);

    // 行2：已做的修改
    char scaleBuf[96];
    std::snprintf(scaleBuf, sizeof(scaleBuf),
                  u8"为保证正常体验，界面缩放已设为 %.0f%%。", (double)(kWideScale * 100.0f));
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, scaleBuf, L.line2,
                         Color(c.text.r, c.text.g, c.text.b, alpha), 13.0f, 1);

    // 行3：不同意的后续路径
    wctl::drawTextScaled(dev, g_uiCtx.smallFont,
                         u8"不同意请点「不同意」改回；之后可在 设置 → 窗口 里调整。",
                         L.line3, Color(c.text.r, c.text.g, c.text.b, alpha * 0.75f), 12.0f, 1);

    // 按钮：同意（主色） / 不同意（次色）
    const Color accent(c.accent.r, c.accent.g, c.accent.b, alpha);
    const Color accentHover(c.accent.r * 1.1f > 1.0f ? 1.0f : c.accent.r * 1.1f,
                            c.accent.g * 1.1f > 1.0f ? 1.0f : c.accent.g * 1.1f,
                            c.accent.b * 1.1f > 1.0f ? 1.0f : c.accent.b * 1.1f, alpha);
    const Color card = surfaceCard(c);
    const Color cardHover = surfaceCardHover(c);
    const Color cardA(card.r, card.g, card.b, alpha);
    const Color cardHoverA(cardHover.r, cardHover.g, cardHover.b, alpha);
    drawRoundedRect(dev, L.okBtn, st.hoverOk ? accentHover : accent, 6.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"同意", L.okBtn, uiInverseColor(alpha), 14.0f, 1);
    drawRoundedRect(dev, L.noBtn, st.hoverNo ? cardHoverA : cardA, 6.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"不同意", L.noBtn,
                         Color(c.text.r, c.text.g, c.text.b, alpha), 14.0f, 1);
}

bool clickWideHint(WindowInstance& win, const Vec2& m) {
    const Layout L = layout(win);
    State& st = win.getState<State>();
    if (L.okBtn.contains(m)) {
        // 同意：保留 120%，关窗
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (L.noBtn.contains(m)) {
        // 不同意：改回自动调整前的缩放档（之后用户可在设置里再改），并写盘
        g_uiCtx.uiScaleUser = (st.origScale > 0.1f) ? st.origScale : 1.0f;
        gset::persist::flush();
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

void hoverWideHint(WindowInstance& win, const Vec2& m) {
    const Layout L = layout(win);
    State& st = win.getState<State>();
    st.hoverOk = L.okBtn.contains(m);
    st.hoverNo = L.noBtn.contains(m);
}

} // namespace widehint
} // namespace ui
