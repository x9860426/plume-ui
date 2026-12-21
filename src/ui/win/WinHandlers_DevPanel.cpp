// 开发工具条（handler_dev_panel）——只做圆钮 + 标签，不做窗体
//
// 左上角一排 7 枚圆形按钮：折叠 | 模组 | 资源 | 基础 | 帮助 | 调试 | 查看
// 2026-11-20 用户口径重绘：
//   ① 图标统一白色调（不再跟主题强调色，hover 也不变色）
//   ② 按钮底 = 纯黑、40% 不透明度（要能看见背景，只压暗不糊死）
//   ③ 每枚按钮下方显示中文标签，不再"只有图标、猜不出功能"
//   ④ 关闭钮已删除（工具条不再自带关闭，关它走 ESC / 主界面入口）
//   ⑤ 除「折叠」外，其余 5 枚图标全部换造型：模组=拼图块、资源=文件夹、
//      基础=三条滑杆、帮助=问号、查看=眼睛（折叠 chevron 按用户要求保留原样）
// 图标仍全部矢量自绘（不加载 PNG）：统一粗线宽 + 圆头端点。
// 折叠 = 窗口宽度 6 钮 ↔ 1 钮切换，只画第一枚（标签保留）。
// 「查看」= 开/关 view_panel（40% 透明黑 + 左选项/右内容，见 WinHandlers_ViewPanel.cpp）；
// 「模组」= 开/关 mod_page（全屏三栏骨架，见 WinHandlers_ModPage.cpp；打开期间
//   本工具条(#1) 与游戏 HUD 快捷栏由 WindowManager 每帧隐藏，不在这里自己关自己）；
// 「调试」= 分类钮（与模组/资源/基础/帮助 同款，暂只消费点击；**不**打开 F2 调试设置窗，
//   F2 是开发者热键入口，工具条不越权 —— 用户口径 2026-11-21）；
// 其余分类钮暂只消费点击。
// 透明窗 + overlayAlpha=0：直接叠在游戏画面上，与其它悬浮窗可同时交互。
//
// 几何单源：所有尺寸由窗口高 h 派生（h = 配置表 defaultH × scale）；
// 宽度派生公式同时供配置表/宿主建窗使用（WinHandlers.h 的 dev_bar 声明）。
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "WindowButtons.h"
#include "ImageSystem.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "../Element.h"
#include "../Theme.h"
#include "../../core/Log.h"
#include "UiEngineContext.h"

#include <cmath>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {

namespace dev_bar {

constexpr int kBtnCount = 7;
enum Btn { BtnCollapse = 0, BtnMod, BtnAsset, BtnBase, BtnHelp, BtnDebug, BtnView };

inline const char* label(int i) {
    static const char* kNames[kBtnCount] = {
        u8"折叠", u8"开发引擎", u8"资源", u8"基础", u8"帮助", u8"调试", u8"查看"
    };
    return (i >= 0 && i < kBtnCount) ? kNames[i] : "";
}

// ============================================================
// 几何比例（相对窗口高 h）——改按钮大小只改 WindowConfig 的 defaultH
// ============================================================
constexpr float kPadX    = 0.060f;   // 左/右内边距
constexpr float kDia     = 0.620f;   // 圆钮直径
constexpr float kGapX    = 0.100f;   // 钮间距
constexpr float kTop     = 0.055f;   // 圆钮上边距
constexpr float kGapY    = 0.025f;   // 圆钮 → 标签 间距
constexpr float kLabelH  = 0.240f;   // 标签行高
constexpr float kLabelPx = 0.170f;   // 标签逻辑字号（drawTextScaled 内部再乘 scale）
constexpr float kLabelPadX = 0.030f; // 标签比圆钮每边宽一点，两个字不挤

// ============================================================
// 视觉常量（用户 2026-11-20 口径：白图标 + 黑色 40% 底）
//   RGB 取主题字段 devOverlayBg / devOverlayText（颜色进主题，模块不自存裸色）；
//   下面的 alpha 是「叠加强度」，不是颜色，按口径固定：先「80% 灰」→ 更正
//   「黑 60%」→ 最终「40%」，要透出 60% 画面。
// ============================================================
constexpr float kBgAlpha   = 0.40f;   // 黑 40%：露出 60% 画面
constexpr float kHoverLift = 0.070f;  // hover 同色相提亮（黑 → 深灰）
constexpr float kIconAlpha = 0.96f;   // 图标白
constexpr float kTextAlpha = 0.90f;   // 标签白
constexpr float kShadowOff = 0.015f;  // 标签暗影偏移（叠亮场景可读）

struct Layout {
    Rect chip[kBtnCount];   // 圆钮（正方形外接框，屏幕像素）
    Rect text[kBtnCount];   // 标签（圆钮下方，略宽于圆钮）
};

inline Layout layout(const WindowInstance& win) {
    Layout L;
    const float h = win.h;
    const float d = h * kDia;
    const float gapX = h * kGapX;
    const float pad = h * kPadX;
    const float top = h * kTop;
    const float gapY = h * kGapY;
    const float labelH = h * kLabelH;
    const float labelPadX = h * kLabelPadX;

    for (int i = 0; i < kBtnCount; i++) {
        const float x = win.x + pad + (float)i * (d + gapX);
        L.chip[i] = Rect(Vec2(x, win.y + top), Vec2(d, d));
        L.text[i] = Rect(Vec2(x - labelPadX, L.chip[i].pos.y + d + gapY),
                         Vec2(d + labelPadX * 2.0f, labelH));
    }
    return L;
}

// 圆钮 + 标签都算命中（点文字也能触发，不用瞄圆钮）
inline bool hitBtn(const Layout& L, int i, const Vec2& m) {
    return L.chip[i].contains(m) || L.text[i].contains(m);
}

struct State {
    bool hover[kBtnCount] = {};
};

// ============================================================
// 图标（PNG 单源 · assets/images/icons/white/*.png）
//   白色线稿 + 透明底，绘制时用 vColor 乘算上色（主题 devOverlayText 同色）；
//   缩放抗锯齿交给 ImageSystem 的面积平均重采样，不再逐条画线拼形状。
//   用户口径（2026-11-22）：「代码画的太丑」→ 图标一律走图片，禁止再自绘。
// ============================================================
constexpr float kGlyphVisual = 0.60f;  // 新口径：**图标墨迹**边长 ÷ 圆钮直径（换图包后留白变小，按实测反折算）
constexpr int   kGlyphBake  = 128;     // 烘焙边长（显示约 24px，取 128 足够；缓存按 16 量化）

inline const char* glyphPath(int i, bool collapsed) {
    switch (i) {
    case BtnCollapse: return collapsed ? UI_ICON("chevrons_right.png")
                                       : UI_ICON("chevrons_left.png");
    case BtnMod:      return UI_ICON("mod.png");
    case BtnAsset:    return UI_ICON("asset.png");
    case BtnBase:     return UI_ICON("base.png");
    case BtnHelp:     return UI_ICON("help.png");
    case BtnDebug:    return UI_ICON("debug.png");
    case BtnView:     return UI_ICON("view.png");
    default:          return nullptr;
    }
}

// 图标墨迹占比：按 alpha 实测（同 ImageSystem::probeAlphaBox，内部已缓存）。
// 写死的比例只对旧图包有效，换图后留白一变，图标就会顶到圆钮边上。
inline float glyphFracOf(const char* p) {
    float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
    if (g_images.probeAlphaBox(p, x0, y0, x1, y1)) {
        const float f = std::max(x1 - x0, y1 - y0);
        if (f > 0.05f) return f;
    }
    return 0.88f;
}

inline void drawIcon(RenderDevice* dev, int i, const Rect& b, bool collapsed, const Color& col) {
    const char* p = glyphPath(i, collapsed);
    if (!p) return;
    const ImageTex& tex = g_images.load(dev, p, kGlyphBake);
    if (!tex.ok()) return;
    const float frac = glyphFracOf(p);      // 换图标包后四周留白会变，按 alpha 实测反折算
    const float side = std::min(b.size.x * kGlyphVisual / frac, b.size.x * 0.80f);
    const Rect dst(Vec2(b.pos.x + (b.size.x - side) * 0.5f,
                        b.pos.y + (b.size.y - side) * 0.5f), Vec2(side, side));
    g_images.draw(dev, tex, dst, col.a, Color(col.r, col.g, col.b, 1.0f));
}

}  // namespace dev_bar

// ============================================================
// 几何派生（头文件声明，宿主建窗与配置表共用）
// ============================================================
float dev_bar::barWidth(float h) {
    return h * (2.0f * dev_bar::kPadX +
                dev_bar::kDia * (float)dev_bar::kBtnCount +
                dev_bar::kGapX * (float)(dev_bar::kBtnCount - 1));
}
float dev_bar::collapsedWidth(float h) {
    return h * (2.0f * dev_bar::kPadX + dev_bar::kDia);
}
float dev_bar::padX(float h) { return h * dev_bar::kPadX; }

// 把「完整一套」工具条画到任意区域（模组页【道具】里复用同一份绘制与图标）
// x,y = 左上角；h = 行高（按钮直径/标签/字号全部按 h 派生，与宿主窗口同源）
void renderDevPanel(RenderDevice* dev, WindowInstance& win, float alpha) {
    dev_bar::Layout L = dev_bar::layout(win);
    dev_bar::State& st = win.getState<dev_bar::State>();
    const float h = win.h;
    const float labelPx = h * dev_bar::kLabelPx;

    // 颜色单源：开发叠加层配色从主题读（默认黑白，任何主题都一致）
    const ThemeColors& c = currentColors();
    const Color bg = c.devOverlayBg;
    const Color fg = c.devOverlayText;

    for (int i = 0; i < dev_bar::kBtnCount; i++) {
        if (win.collapsed && i > 0) break;   // 折叠：只留第一枚

        const Rect& b = L.chip[i];
        const bool hv = st.hover[i];
        const float r = b.size.x * 0.5f;
        const float cx = b.pos.x + r, cy = b.pos.y + r;

        // 圆钮底：主题 devOverlayBg（默认纯黑）+ 40% 叠加强度；hover 只提亮同色相
        const float lift = hv ? dev_bar::kHoverLift : 0.0f;
        fillCircle(dev, cx, cy, r,
                   Color(bg.r + lift, bg.g + lift, bg.b + lift,
                         dev_bar::kBgAlpha * alpha));
        // 常态不描边：半透黑圆叠在浅色天空上，白描边会变成一圈「灰白光晕」。
        // hover 才给一条极淡的同色轮廓做反馈。
        if (hv) {
            drawCircle(dev, cx, cy, r, g_uiCtx.borderWidth(),
                       Color(fg.r, fg.g, fg.b, 0.22f * alpha));
        }

        // 图标：主题 devOverlayText（默认纯白），不随主题强调色/悬停变色
        dev_bar::drawIcon(dev, i, b, win.collapsed,
                          Color(fg.r, fg.g, fg.b, dev_bar::kIconAlpha * alpha));

        // 标签：同色白字 + 暗影（工具条常叠在亮天空上，纯白字容易糊）
        const char* txt = dev_bar::label(i);
        Rect shadowR = L.text[i];
        shadowR.pos.x += h * dev_bar::kShadowOff;
        shadowR.pos.y += h * dev_bar::kShadowOff;
        wctl::drawTextScaled(dev, g_uiCtx.font, txt, shadowR,
                             Color(bg.r, bg.g, bg.b, 0.55f * alpha), labelPx, 1);
        wctl::drawTextScaled(dev, g_uiCtx.font, txt, L.text[i],
                             Color(fg.r, fg.g, fg.b, dev_bar::kTextAlpha * alpha),
                             labelPx, 1);
    }

    static bool logged = false;
    if (!logged) {
        logged = true;
        UI_LOG_INFO("[dev_bar] win=%.0f,%.0f %.0fx%.0f btn0=%.0f,%.0f %.0fx%.0f btn%d=%.0f,%.0f %.0fx%.0f collapsed=%d",
                    win.x, win.y, win.w, win.h,
                    L.chip[0].pos.x, L.chip[0].pos.y, L.chip[0].size.x, L.chip[0].size.y,
                    dev_bar::kBtnCount - 1,
                    L.chip[dev_bar::kBtnCount - 1].pos.x, L.chip[dev_bar::kBtnCount - 1].pos.y,
                    L.chip[dev_bar::kBtnCount - 1].size.x, L.chip[dev_bar::kBtnCount - 1].size.y,
                    (int)win.collapsed);
    }
}

bool clickDevPanel(WindowInstance& win, const Vec2& m) {
    dev_bar::Layout L = dev_bar::layout(win);
    const int last = win.collapsed ? 0 : (dev_bar::kBtnCount - 1);
    for (int i = 0; i <= last; i++) {
        if (!dev_bar::hitBtn(L, i, m)) continue;

        if (i == dev_bar::BtnCollapse) {
            win.collapsed = !win.collapsed;
            win.w = win.collapsed ? dev_bar::collapsedWidth(win.h) : dev_bar::barWidth(win.h);
            UI_LOG_INFO("[dev_bar] %s (w=%.0f)", win.collapsed ? "collapse" : "expand", win.w);
            return true;
        }
        if (i == dev_bar::BtnMod) {
            // 「模组」= 模组页开/关（单例）。打开期间 dev_panel(#1) 与 hud:hotbar
            // 由 WindowManager 每帧隐藏，这里不碰别的窗口，只管开关本页。
            if (auto* mp = g_layerStack.findWindowByConfig("mod_page")) {
                g_layerStack.closeWindow(mp->id);
                UI_LOG_INFO("[dev_bar] mod_page closed");
            } else {
                const int idx = FindWindowConfigIndex("mod_page");
                if (idx >= 0) g_layerStack.pendingOpen(idx);
                UI_LOG_INFO("[dev_bar] mod_page opened");
            }
            return true;
        }
        if (i == dev_bar::BtnView) {
            // 「查看」= 层级面板开关（单例：已开则关，未开则帧末统一创建）
            if (auto* vp = g_layerStack.findWindowByConfig("view_panel")) {
                g_layerStack.closeWindow(vp->id);
                UI_LOG_INFO("[dev_bar] view_panel closed");
            } else {
                const int idx = FindWindowConfigIndex("view_panel");
                if (idx >= 0) g_layerStack.pendingOpen(idx);
                UI_LOG_INFO("[dev_bar] view_panel opened");
            }
            return true;
        }
        UI_LOG_INFO("[dev_bar] tab click: %s", dev_bar::label(i));
        return true;   // 其它分类按钮：先消费点击，内容后续接
    }
    // 钮与钮之间的空白不消费：系统按「无标题栏可拖窗」把这一下转成整条拖动
    return false;
}

void hoverDevPanel(WindowInstance& win, const Vec2& m) {
    dev_bar::Layout L = dev_bar::layout(win);
    dev_bar::State& st = win.getState<dev_bar::State>();
    const int last = win.collapsed ? 0 : (dev_bar::kBtnCount - 1);
    for (int i = 0; i < dev_bar::kBtnCount; i++) {
        st.hover[i] = (i <= last) && dev_bar::hitBtn(L, i, m);
    }
}

}  // namespace ui
