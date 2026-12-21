#include "WinHandlers.h"
#include "UiContext.h"
#include "WindowManager.h"      // g_winMgr.textInput()：设置页两个输入框的焦点/光标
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
// 设置窗口（settings / about 两变体，按配置 id 区分）
// 注：登录/注册已是独立模块 WinHandlers_Account.cpp（有自己的版式与交互）
// 对照参考 L1064-1165（无标题栏：系统画底板@230+边框@60，内容全在此）
// ============================================================
namespace settings {

// 模块共享值：音量滑条静态展示值（参考 g_sliderVal 默认语义）
static constexpr int VOLUME_VAL = 60;

struct Layout {
    Rect row1Lbl, row1Input;   // settings:名称 / login:用户名
    Rect row2Lbl, row2Input;   // settings:语言 / login:密码
    Rect sliderRowLbl;         // settings:音量 标签
    Rect sliderGroove;         // 音量滑条槽（水平渐变+手柄由 drawSlider 画）
    Rect sliderVal;            // 音量数值（右对齐 accent）
    Rect aboutTitle;           // about:大标题区
    Rect aboutLine1, aboutLine2;
    Rect saveBtn, cancelBtn;   // 底部按钮（80×28）
};
static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float cx = win.x + 20.0f * s, cw = win.w - 40.0f * s;
    float cy = win.y + 16.0f * s;               // 无标题栏：从 fy+16 起（参考 L1080）
    float rowH = 56.0f * s;                     // label(18) + 间隙(2) + input(28) + 行距(8)

    L.row1Lbl = Rect(Vec2(cx, cy), Vec2(cw, 18.0f * s));
    L.row1Input = Rect(Vec2(cx, cy + 20.0f * s), Vec2(cw, 28.0f * s));
    cy += rowH;
    L.row2Lbl = Rect(Vec2(cx, cy), Vec2(cw, 18.0f * s));
    L.row2Input = Rect(Vec2(cx, cy + 20.0f * s), Vec2(cw, 28.0f * s));
    cy += rowH;
    // 音量行（参考 L1101-1112）：标签 80 宽；槽 x+90 宽 cw-130；值右对齐 30 宽
    L.sliderRowLbl = Rect(Vec2(cx, cy), Vec2(80.0f * s, 18.0f * s));
    L.sliderGroove = Rect(Vec2(cx + 90.0f * s, cy + 6.0f * s),
                          Vec2(cw - 130.0f * s, 6.0f * s));
    L.sliderVal = Rect(Vec2(cx + cw - 30.0f * s, cy), Vec2(30.0f * s, 18.0f * s));
    // about 三行（参考 L1138-1143）
    L.aboutTitle = Rect(Vec2(cx, win.y + 16.0f * s), Vec2(cw, 30.0f * s));
    L.aboutLine1 = Rect(Vec2(cx, win.y + 16.0f * s + 40.0f * s), Vec2(cw, 20.0f * s));
    L.aboutLine2 = Rect(Vec2(cx, win.y + 16.0f * s + 70.0f * s), Vec2(cw, 18.0f * s));

    // 底部按钮（参考 L1146-1149）：btnY = fy+fh-44+8；save 右贴 16；cancel 左邻 28
    float btnY = win.y + win.h - 44.0f * s + 8.0f * s;
    float saveW = 80.0f * s;
    L.saveBtn = Rect(Vec2(win.x + win.w - saveW - 16.0f * s, btnY),
                     Vec2(saveW, 28.0f * s));
    L.cancelBtn = Rect(Vec2(win.x + win.w - saveW - 80.0f * s - 28.0f * s, btnY),
                       Vec2(80.0f * s, 28.0f * s));
    return L;
}
// 两个输入框的真编辑态（用户 2026-12-08 报「输入框点击没有进入输入状态」：
//   旧版把 buf 写成字面量、focused 恒 false，画了框却没人接点击 —— 现走 TextInputSystem）
struct State {
    bool hoverSave = false;
    bool hoverCancel = false;
    bool init = false;
    EditText name;   // 名称
    EditText lang;   // 语言
};

} // namespace settings

namespace settings {

// 变体由配置表 handlerName 分派，渲染函数内部不再读窗口 id
enum class Variant { Settings, About };

static void renderVariant(RenderDevice* dev, WindowInstance& win, float alpha, Variant v) {
    ThemeColors& c = currentColors();
    Layout L = layout(win);
    State& s = win.getState<State>();
    if (!s.init) {          // 首次绘制给默认值（之后一律以 buf 为准，系统唯一写入点）
        s.init = true;
        s.name.buf = "用户";  s.name.caret = (int)s.name.buf.size();  s.name.maxBytes = 32;
        s.lang.buf = "中文";  s.lang.caret = (int)s.lang.buf.size();  s.lang.maxBytes = 32;
    }
    const TextInputSystem& tis = g_winMgr.textInput();
    const bool f1 = tis.focused(s.name), f2 = tis.focused(s.lang);

    switch (v) {
    case Variant::Settings:
        // ---- 设置：名称 / 语言 / 音量（参考 L1084-1112） ----
        form::drawLabel(dev, L.row1Lbl.pos.x, L.row1Lbl.pos.y, L.row1Lbl.size.x,
                        "名称", alpha);
        wctl::drawInput(dev, L.row1Input, s.name.buf.c_str(), "请输入名称",
                        f1, f1 && tis.caretOn(), alpha, 12.0f, f1 ? s.name.caret : -1);
        form::drawLabel(dev, L.row2Lbl.pos.x, L.row2Lbl.pos.y, L.row2Lbl.size.x,
                        "语言", alpha);
        wctl::drawInput(dev, L.row2Input, s.lang.buf.c_str(), "请输入语言",
                        f2, f2 && tis.caretOn(), alpha, 12.0f, f2 ? s.lang.caret : -1);
        form::drawLabel(dev, L.sliderRowLbl.pos.x, L.sliderRowLbl.pos.y,
                        L.sliderRowLbl.size.x, "音量", alpha);
        wctl::drawSlider(dev, L.sliderGroove,
                         (float)VOLUME_VAL / 100.0f, false, alpha);
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", VOLUME_VAL);
            wctl::drawTextScaled(dev, g_uiCtx.font, buf, L.sliderVal,
                                 Color(c.accent.r, c.accent.g, c.accent.b, alpha), 11.0f, 2);
        }
        break;
    case Variant::About:
        // ---- 关于：大标题 + 两行说明（参考 L1137-1143） ----
        wctl::drawTextScaled(dev, g_uiCtx.font, "UI模板集合", L.aboutTitle,
                             Color(c.accent.r, c.accent.g, c.accent.b, alpha), 18.0f, 1);
        wctl::drawTextScaled(dev, g_uiCtx.font, "9种主题 · 纯C++ Win32 API + GDI+",
                             L.aboutLine1,
                             Color(c.text.r, c.text.g, c.text.b,
                                   160.0f / 255.0f * alpha), 12.0f, 1);
        wctl::drawTextScaled(dev, g_uiCtx.font, "F2调试设置  F4设置窗（风格在内）",
                             L.aboutLine2,
                             Color(c.text.r, c.text.g, c.text.b,
                                   140.0f / 255.0f * alpha), 11.0f, 1);
        break;
    }

    // 底部按钮（三变体共用，参考 L1146-1164）：确定=渐变主按钮 / 取消=次按钮
    wctl::drawBtn(dev, L.saveBtn, "确定", s.hoverSave, alpha, 12.0f);
    wctl::drawBtnSecondary(dev, L.cancelBtn, "取消", s.hoverCancel, alpha, 12.0f);
}

} // namespace settings

void renderSettings(RenderDevice* dev, WindowInstance& win, float alpha) {
    settings::renderVariant(dev, win, alpha, settings::Variant::Settings);
}

void renderAbout(RenderDevice* dev, WindowInstance& win, float alpha) {
    settings::renderVariant(dev, win, alpha, settings::Variant::About);
}

bool clickSettings(WindowInstance& win, const Vec2& m) {
    settings::Layout L = settings::layout(win);
    settings::State& s = win.getState<settings::State>();
    // 输入框：按下即进编辑态（光标按点击位置落点），不再只画不接
    if (L.row1Input.contains(m)) {
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, s.name);
        g_winMgr.textInput().placeCaret(s.name, L.row1Input, m.x);
        return true;
    }
    if (L.row2Input.contains(m)) {
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, s.lang);
        g_winMgr.textInput().placeCaret(s.lang, L.row2Input, m.x);
        return true;
    }
    if (L.saveBtn.contains(m)) {
        g_winMgr.textInput().blurAll();        // 确定：先提交编辑值再关
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (L.cancelBtn.contains(m)) {
        g_winMgr.textInput().cancelFocus();    // 取消：放弃本次编辑（回进入时快照）
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

void hoverSettings(WindowInstance& win, const Vec2& m) {
    settings::Layout L = settings::layout(win);
    settings::State& s = win.getState<settings::State>();
    s.hoverSave = L.saveBtn.contains(m);
    s.hoverCancel = L.cancelBtn.contains(m);
}
void dragSettings(WindowInstance&, const Vec2&) {}
void releaseSettings(WindowInstance&, const Vec2&) {}

} // namespace ui