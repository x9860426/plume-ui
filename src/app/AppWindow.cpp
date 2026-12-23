// AI生成
#include "AppWindow.h"
#include "../ui/Theme.h"
#include "../ui/Element.h"
#include "../ui/page/PageControls.h"
#include "../ui/win/ImageSystem.h"
#include "../ui/win/WinControls.h"   // wctl::drawGlyphPng / drawTextLeftFit（顶栏按钮/名字绘制）
#include "../ui/win/TouchSystem.h"   // 触点绑定系统（多指归属单源）
#include "../ui/focus/FocusManager.h"   // P3.1 统一焦点管理器：焦点环绘制（④ HUD 之前）
#include "../ui/tip/TipSystem.h"        // P3.3 统一 tooltip + 光标形状（帧末判定/绘制/写光标）
#include "../ui/diag/ViolationSystem.h"  // 运行期违规自检：屏幕顶部红色违规条（HUD 最高层）
#include "../ui/win/WinHandlers.h"  // gset::persist::boot（设置持久化）
#include "../ui/win/UiHotkeys.h"   // UI 层键表（引擎不再自带热键）
#include "../ui/win/UiFonts.h"     // 全局字体单源（assets/fonts/system.txt）
#include "../render/gl/GLDevice.h"
#include "../render/vk/VKDevice.h"
#include "../render/ThreadScheduler.h"
#include "../core/Assets.h"
#include "../core/Log.h"
#include "config/FpsQualityApi.hpp"  // 画质单源（离屏光栅像素尺寸）
#include "app/AppContent.h"            // 全局 showToast（浮层提示-下 / -中）
#include "../ui/FloatText.h"         // 悬浮式文本（UI 引擎层，宿主只绘制）
#include "../ui/TextTag.h"            // 字体标记：带标签文字的量宽与绘制（浮层提示/悬浮式文本共用）

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace ui {

// ============================================================
// AppManager 静态状态
// ============================================================
std::vector<std::unique_ptr<AppWindow>> AppManager::apps_;
AppWindow* AppManager::current_ = nullptr;

// 键位唯一入口：AppWindow::buildKeyBindings() 的统一注册表（KeyRouter）。
// 页面/内容页/游戏内核都不持有键表——热键与游戏动作一律在注册表声明，
// 引擎侧只实现动作。位掩码 UiContext::hotkeyMask 已删除（无第二套开关位）。

// 三档字号公式（单源：initFonts 初次烘焙与 refreshFonts 动态重烘焙共用，
// 两处基准不一致会造成「窗口缩放重烘焙后布局/字号错位」）：
// 名义字号 = 基准px × 逻辑高/720 × UI缩放（画质档不改逻辑高，字号零感知）。
// 密度含 uiScale：UI 缩放后烘焙档位同步变，绘制侧不再顶点拉伸旧位图
static constexpr int kFontRebakeQuietMs = 100;   // Resize 停手后换清晰位图的静默阈值
static void fontPxFor(int logicH, float uiScale, int& pxNormal, int& pxBig, int& pxSmall) {
    float fontScale = logicH / 720.0f * (uiScale > 0.1f ? uiScale : 1.0f);
    if (fontScale < 0.25f) fontScale = 0.25f;
    pxNormal = (int)(28.f * fontScale + 0.5f);
    pxBig    = (int)(56.f * fontScale + 0.5f);
    pxSmall  = (int)(18.f * fontScale + 0.5f);
    if (pxNormal < 8)  pxNormal = 8;
    if (pxBig    < 16) pxBig = 16;
    if (pxSmall < 8)  pxSmall = 8;
}

// ============================================================
// 旧全局单例转发（AppFwd.h 声明的访问器）
// 语义：currentApp() 在应用栈帧内恒指向正在驱动/渲染的应用；
// 栈帧外调用属逻辑错误，以首应用兜底（不崩溃）
// ============================================================
AppWindow* currentApp() {
    AppWindow* a = AppManager::current();
    if (!a) a = AppManager::first();
    return a;
}
UiContext&     appCtx()        { return currentApp()->ctx; }
BusinessCtx&   appBusinessCtx() { return currentApp()->businessCtx; }
LayerStack&    appLayerStack() { return currentApp()->layerStack; }
WindowManager& appWinMgr()     { return currentApp()->winMgr; }
RegionSystem&  appRegions()    { return currentApp()->regions; }
DropdownSystem& appDropdowns() { return currentApp()->dropdowns; }
SplitterSystem& appSplitters() { return currentApp()->splitters; }
SandboxSystem& appSandboxes() { return currentApp()->sandboxes; }

// 当前底页名（窗口「打开时在哪个底」的记录来源；单源，别在各处读 app->content）
const char* currentContentName() {
    AppWindow* a = currentApp();
    if (a && a->content() && a->content()->name) return a->content()->name;
    return "unknown";
}

bool appSuspendWindows() {
    AppWindow* a = AppManager::current();
    if (!a) a = AppManager::first();
    return a ? !a->allowSuspendWindows() : false;
}

// 当前应用是否嵌入子窗口（分割区「模拟底」，AppWindow::createEmbedded）：
// 供 UI 引擎层（WindowManager 等）判断「虚拟屏不是边界限制」——不按 Area 尺寸 clamp 窗口
bool appEmbedded() {
    AppWindow* a = AppManager::current();
    if (!a) a = AppManager::first();
    return a && a->isEmbedded();
}

// 嵌入子窗（模拟底）里 openWindow：直接转给宿主窗口那套悬浮窗层 —— 不搞嵌套，
// 开出来就是真悬浮窗（全窗居中 / 最上层 / 自由拖动 / 宿主输入路由）。
// 返回 -1 = 非嵌入子窗 / 无宿主（调用方回落自己的 layerStack）。
int appEmbeddedOpenWindow(const char* configId) {
    AppWindow* a = AppManager::current();
    if (!a || !a->isEmbedded() || !a->embedHost()) return -1;
    AppWindow* host = a->embedHost();
    AppManager::setCurrent(host);
    const int id = host->winMgr.openWindow(configId);
    AppManager::setCurrent(a);
    return id;
}

int appEmbeddedOpenWarning(const char* title, const char* msg) {
    AppWindow* a = AppManager::current();
    if (!a || !a->isEmbedded() || !a->embedHost()) return -1;
    AppWindow* host = a->embedHost();
    AppManager::setCurrent(host);
    const int id = host->winMgr.openWarning(title, msg);
    AppManager::setCurrent(a);
    return id;
}

bool appBackendIsVulkan() {
    AppWindow* a = AppManager::current();
    if (!a) a = AppManager::first();
    return a ? (a->backend() == Backend::Vulkan) : false;
}

// Vulkan 后端可用性（编译期 UI_VK_ON 单源；见 VKDevice.h）：
// 未装 Vulkan SDK 时后端为 stub，init 必失败 → 判为不可用。
bool appVulkanAvailable() {
    return UI_VK_ON != 0;
}

// ============================================================
// AppManager
// ============================================================
AppWindow* AppManager::createApp(int w, int h, const char* title, Backend backend,
                                 AppSnapshot* snap, const char* content,
                                 int parentId, bool allowSuspendWindows, int frameMode) {
    AppWindow* app = AppWindow::createApp(w, h, title, backend, snap, content,
                                          parentId, allowSuspendWindows, frameMode);
    if (app) apps_.push_back(std::unique_ptr<AppWindow>(app));
    return app;
}

void AppManager::destroyApp(AppWindow* app) {
    if (!app) return;
    // 先按指针定位（不解引用）：父级联销毁时子可能已在同帧先被销毁，
    // 宿主 toClose 列表里残留悬空指针——仅 == 比较安全，命中才继续
    bool alive = false;
    for (auto& up : apps_)
        if (up.get() == app) { alive = true; break; }
    if (!alive) return;

    int pid = app->id();
    // 父级关闭 → 级联关闭所有子窗口（递归：子窗口也可能有子）。
    // 先删子再删父（避免父销毁后子仍引用 parentId 悬空）。
    // parentId=-1（无父）不参与匹配——否则所有独立窗口会互相误判为父子。
    size_t before = apps_.size();
    for (;;) {
        AppWindow* child = nullptr;
        for (auto& up : apps_)
            if (up.get() != app && up.get()->parentId() == pid) { child = up.get(); break; }
        if (!child) break;
        destroyApp(child);   // 递归（child 可能在遍历中被 erase，故外层每轮重扫）
    }
    bool hadChildren = apps_.size() < before;
    for (auto it = apps_.begin(); it != apps_.end(); ++it) {
        if (it->get() == app) {
            if (current_ == app) current_ = nullptr;
            UI_LOG_INFO("app %d destroyed%s", app->id(), hadChildren ? " (with children)" : "");
            apps_.erase(it);   // unique_ptr 析构：应用子系统随之物理回收
            return;
        }
    }
}

AppWindow* AppManager::findById(int id) {
    for (auto& up : apps_)
        if (up.get()->id() == id) return up.get();
    return nullptr;
}

void AppManager::destroyAll() {
    current_ = nullptr;
    apps_.clear();
}

const std::vector<std::unique_ptr<AppWindow>>& AppManager::apps() { return apps_; }
AppWindow* AppManager::first() { return apps_.empty() ? nullptr : apps_.front().get(); }
int  AppManager::count() { return (int)apps_.size(); }
// 现存最大 id + 1（不能用 size()+1：中途销毁后重建会与现存 id 冲突，
// 冲突 id 会使父子绑定 findById 误命中 → 级联销毁错窗口）
int  AppManager::nextAppId() {
    int mx = 0;
    for (auto& up : apps_) mx = std::max(mx, up->id());
    return mx + 1;
}

// ============================================================
// 应用级自绘标题栏（"完全自己画 UI"）
//
// 无边框窗口（GLFW_DECORATED=0）后系统不再提供 - 口 X，全部由这里画：
//   - 位置/顺序/文案/尺寸 全在下面这张配置表里（单源，改这里即改外观）
//   - 拖动标题栏空白处 = 移动窗口；双击 = 最大化 ⇄ 还原
//   - 只走 RenderDevice 图元 + 平台窗口动作 → GL/VK 双后端零差异
//   - 内容让位：ctx.appTitleBarH 由 appBarH() 写入，MainUI 布局整体下移
// ============================================================
namespace appbar {

// ---- 布局配置（逻辑像素；标题栏外观的唯一入口）----
// 左侧 = 图标 + 引擎名字；右侧 = 三个 png 图标按钮（min / max / close，空文案 = 画图标）。
struct BarLayout {
    const char* minText;     // 最小化按钮文字（空 = 画 png 图标）
    const char* maxText;     // 最大化/还原按钮文字（空 = 画 png 图标）
    const char* closeText;   // 关闭按钮文字（空 = 画 png 图标）
    float barH      = 26.0f; // 标题栏高
    float btnH      = 18.0f; // 按钮高
    float btnW      = 26.0f; // 按钮宽（三个图标按钮同宽）
    float btnGap    = 2.0f;  // 按钮间距
    float rightPad  = 6.0f;  // 按钮组距右边缘
    float leftPad   = 10.0f; // 左侧图标距左边缘（也是拖动区起点）
    float iconSize  = 14.0f; // 左侧图标边长
};
static const BarLayout kLayout = {
    "", "", "",
    26.0f, 18.0f, 26.0f, 2.0f, 6.0f, 10.0f, 14.0f
};

// 标题栏几何（绘制/命中唯一计算点：三处调用共享同一结果，防错位）
//   bar 整条；iconR 左侧图标；minR/maxR/closeR 靠右图标按钮；dragR 拖动区
struct Geom {
    Rect bar, iconR, minR, maxR, closeR, dragR;
};
static Geom geom(float w, float s) {
    Geom g;
    const BarLayout& L = kLayout;
    float h  = L.barH * s;
    float bh = L.btnH * s;
    float bw = L.btnW * s;
    float by = (h - bh) * 0.5f;
    g.bar = Rect(0.0f, 0.0f, w, h);
    // 右侧按钮组：自右向左 = 关闭 → 窗口化 → -
    float x = w - L.rightPad * s;
    g.closeR = Rect(x - bw, by, bw, bh); x -= bw + L.btnGap * s;
    g.maxR   = Rect(x - bw, by, bw, bh); x -= bw + L.btnGap * s;
    g.minR   = Rect(x - bw, by, bw, bh);
    // 左侧：图标（名字在 drawAppTitleBar 里排在图标右侧）
    float ix = L.leftPad * s;
    float isz = L.iconSize * s;
    g.iconR = Rect(ix, (h - isz) * 0.5f, isz, isz);
    g.dragR = Rect(L.leftPad * s, 0.0f, w - L.leftPad * s, h);
    return g;
}

// ---- 矢量图标（png 读不到时的兜底；不依赖字体字形） ----
// 全部走 SDF 软边图元（fillRectAA / drawRoundedBorder / drawLine）：与系统其余控件同一条
// 「矢量图抗锯齿」管线（uAAOn），不用 drawRect 硬边四边形。
static void glyphMin(RenderDevice* dev, const Rect& r, const Color& c) {
    float cx = r.pos.x + r.size.x * 0.5f, cy = r.pos.y + r.size.y * 0.5f;
    float w = r.size.x * 0.34f;
    fillRectAA(dev, Rect(cx - w * 0.5f, cy - 1.0f, w, 2.0f), c);
}
static void glyphMax(RenderDevice* dev, const Rect& r, const Color& c) {
    float cx = r.pos.x + r.size.x * 0.5f, cy = r.pos.y + r.size.y * 0.5f;
    float s = r.size.y * 0.40f;
    drawRoundedBorder(dev, Rect(cx - s * 0.5f, cy - s * 0.5f, s, s), c, 1.4f, 1.0f);
}
static void glyphClose(RenderDevice* dev, const Rect& r, const Color& c) {
    float cx = r.pos.x + r.size.x * 0.5f, cy = r.pos.y + r.size.y * 0.5f;
    float half = r.size.y * 0.17f;
    float th   = r.size.y * 0.09f;   // 线宽 = 原方块点边长（dot*2），观感等宽
    // 两条 SDF 线段（平端点、软边 AA）拼 X：替代原来 7×2 个 drawRect 硬边方块点
    drawLine(dev, cx - half, cy - half, cx + half, cy + half, th, c);
    drawLine(dev, cx - half, cy + half, cx + half, cy - half, th, c);
}

// 单个按钮：hover 底色 + png 图标（wctl::drawGlyphPng：assets/images/ui/ui_window/min|max|close.png）
// png 读不到才退回矢量 glyph，保证按钮永远可见。text 非空则画文字。
static void drawButton(RenderDevice* dev, Font* f, const Rect& r, const char* text,
                       int kind, bool hover, bool danger) {
    ThemeColors& c = currentColors();
    float rad = c.btnRadius * (r.size.y / 22.0f);
    if (rad < 1.0f) rad = 1.0f;
    if (hover)
        drawRoundedRect(dev, r, danger ? Color(c.danger.r, c.danger.g, c.danger.b, 70.0f / 255.0f)
                                       : Color(c.accent.r, c.accent.g, c.accent.b, 46.0f / 255.0f), rad);
    Color col = hover ? (danger ? (Color)c.danger : (Color)c.accent) : (Color)c.text;
    if (text && text[0]) {
        pctl::drawTextCentered(dev, f, text, r, col);
        return;
    }
    const char* key = (kind == 0) ? "min" : (kind == 1) ? "max" : "close";
    const float target = (kind == 2) ? 0.46f : 0.50f;
    if (wctl::drawGlyphPng(dev, key, r, 1.0f, col, target)) return;
    if (kind == 0)      glyphMin(dev, r, col);
    else if (kind == 1) glyphMax(dev, r, col);
    else                glyphClose(dev, r, col);
}

// ---- 贴边缩放命中（8 向；逻辑坐标）----
// 返回位掩码 1左 2右 4上 8下（0=无）。band 随 scale 缩放（下限 4px 保证小窗也好抓）；
// 命中 - □ X 按钮时不抢，保证按钮点击优先级高于顶边缩放。
static int resizeDirAt(const Vec2& m, float s, int lw, int lh, const Geom& g) {
    float band = 6.0f * s;
    if (band < 4.0f) band = 4.0f;
    const float W = (float)lw, H = (float)lh;
    int dir = 0;
    if (m.x <= band)      dir |= 1;
    if (m.x >= W - band)  dir |= 2;
    if (m.y <= band)      dir |= 4;
    if (m.y >= H - band)  dir |= 8;
    if (dir && (g.minR.contains(m) || g.maxR.contains(m) || g.closeR.contains(m))) return 0;
    return dir;
}

} // namespace appbar

// ---- AppWindow：标题栏高 / 绘制 / 命中 ----

float AppWindow::appChromeScale() const {
    // 顶栏布局缩放单源（与 MainUI pageScale 同基准：逻辑高/600 × 生效缩放）。
    // 顶栏高度、绘制、命中与贴边缩放带全部从这里取，避免四处各算一份。
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    float base = lh / 600.0f;
    if (base < 0.5f) base = 0.5f;
    return base * (ctx.uiScaleEff() > 0.1f ? ctx.uiScaleEff() : 1.0f);
}

float AppWindow::appBarH() const {
    if (!window_ || !window_->valid()) return 0.0f;
    // 顶栏是否占位只看声明形态（唯一状态源 ctx.frameMode），不看平台已落地装饰：
    //  0 系统边框 → 无自绘顶栏；1 完全无边框 → 不画顶栏；2 引擎边框 → 画顶栏并占位。
    // 中途切形态当帧内容就按新占位重排，平台装饰由 syncWindowFrame 帧边界落地。
    if (ctx.frameMode() != 2) return 0.0f;
    // 全屏隐藏开关：F11 全屏且开关开启时，自绘标题栏让位为 0（内容铺满整屏）
    if (ctx.fullscreenHideBar && window_->isFullscreen()) return 0.0f;
    return appbar::kLayout.barH * appChromeScale();
}

void AppWindow::drawAppTitleBar(RenderDevice* dev) {
    if (!appBarH()) return;
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    float s = appChromeScale();
    appbar::Geom g = appbar::geom((float)lw, s);
    ThemeColors& c = currentColors();

    // 底板 + 底边分隔线（主题色派生，零裸色）
    // 部分主题 bg1==bg2（默认回退主题）→ 标题条与背景同色看不出边界，
    // 此处以 8% 压暗兜底，保证任何主题下标题条都可见
    float dr = c.bg2.r, dg = c.bg2.g, db = c.bg2.b;
    if (std::fabs(dr - c.bg1.r) + std::fabs(dg - c.bg1.g) + std::fabs(db - c.bg1.b) < 18.0f) {
        dr *= 0.92f; dg *= 0.92f; db *= 0.92f;
    }
    // 引擎边框的底板 / 底边线走 SDF 软边（fillRectAA = SDF 模式 1 半径 0）：
    // 按「矢量图抗锯齿」开关（uAAOn）出边，不再用 drawRect 纯四边形硬边。
    fillRectAA(dev, g.bar, Color(dr, dg, db, 1.0f));   // 完全不透明：顶栏占空间
    fillRectAA(dev, Rect(0.0f, g.bar.size.y - 1.0f, (float)lw, 1.0f),
               Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 170.0f / 255.0f));

    // 顶栏内容：左 = 软件图标（assets/images/ui/app_icon.png，与 exe 图标 res/app.ico 同一张：tools/folder_icons/out/b/plume-ui）
    // + 引擎名字；右 = 三个 png 图标按钮（min / max / close）。图读不到才回退主题色圆角方块，保证顶栏永远不空。
    // （minixlu 的双模式标记判断不移植：这里始终显示名字）
    {
        const float isz = g.iconR.size.x;
        const ImageTex& appIcon = g_images.load(dev, "assets/images/ui/app_icon.png", (int)(isz * 3.0f));
        if (appIcon.ok()) {
            g_images.draw(dev, appIcon, g.iconR, 1.0f);
        } else {
            drawRoundedRect(dev, g.iconR, Color(c.accent.r, c.accent.g, c.accent.b, 235.0f / 255.0f),
                            isz * 0.18f);
        }
    }
    if (!title_.empty() && font_) {
        const float tx = g.iconR.pos.x + g.iconR.size.x + 8.0f * s;
        const float tw = g.minR.pos.x - 12.0f * s - tx;
        if (tw > 8.0f * s) {
            const float th = 22.0f * s;
            Rect tr(Vec2(tx, g.bar.pos.y + (g.bar.size.y - th) * 0.5f), Vec2(tw, th));
            wctl::drawTextLeftFit(dev, font_.get(), title_.c_str(), tr, c.title);
        }
    }

    Vec2 m = input_.mouse();
    appbar::drawButton(dev, smallFont_.get(), g.minR, appbar::kLayout.minText, 0, g.minR.contains(m), false);
    appbar::drawButton(dev, smallFont_.get(), g.maxR, appbar::kLayout.maxText, 1, g.maxR.contains(m), false);
    appbar::drawButton(dev, smallFont_.get(), g.closeR, appbar::kLayout.closeText, 2, g.closeR.contains(m), true);
}

// 自绘标题栏原生命中裁定（挂到 Window::setHitTest，经 WM_NCHITTEST 生效）：
// 客户端像素坐标 → HT 码。命中 - □ X 按钮 / 贴边缩放带 → HTCLIENT（交引擎
// 自绘处理，保留按钮点击与精准缩放）；栏内其余空白 → HTCAPTION（交系统
// 原生拖动，跟随 Windows）。栏不可见（系统边框 / 全屏隐藏）→ 0 不干预。
int AppWindow::appChromeHitTest(int cx, int cy) const {
    float barH = appBarH();
    if (barH <= 0.5f) return 0;
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    float s = appChromeScale();
    // 物理像素 → 逻辑坐标（与自绘命中/布局同一坐标系）
    float lx = devSx_ > 0.001f ? (float)cx / devSx_ : (float)cx;
    float ly = devSy_ > 0.001f ? (float)cy / devSy_ : (float)cy;
    if (ly < 0.0f || ly >= barH) return 0;                 // 不在自绘栏内：不干预
    appbar::Geom g = appbar::geom((float)lw, s);
    const Vec2 m(lx, ly);
    // 悬浮窗层在顶栏层之上：光标下有悬浮窗/悬浮球（可覆盖顶栏区域）→ 交引擎客户端处理点击，
    // 不让系统按 HTCAPTION 把点击拿去拖整个窗口
    if (layerStack.hitTest(m) || layerStack.hitTestBall(m)) return 1;
    // - □ X 按钮：HTCLIENT → 自绘点击（与拖动分离，互不抢）
    if (g.minR.contains(m) || g.maxR.contains(m) || g.closeR.contains(m)) return 1;
    // 贴边缩放带（含顶边）：HTCLIENT → 引擎自绘 8 向缩放（保持「精准」手感）
    float band = 6.0f * s;
    if (band < 4.0f) band = 4.0f;
    if (m.x <= band || m.x >= (float)lw - band || m.y <= band) return 1;
    return 2;   // HTCAPTION → 系统原生拖动（Follow Windows）
}

bool AppWindow::handleAppChrome() {
    if (!appBarH()) return false;
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    float s = appChromeScale();
    appbar::Geom g = appbar::geom((float)lw, s);

    const Vec2 m = input_.mouse();
    const bool pressed  = input_.mousePressed(0);
    const bool released = input_.mouseReleased(0);

    // 悬浮窗层在顶栏层之上：光标下的悬浮窗/悬浮球先吃输入，顶栏层让位
    // （悬浮窗可停在顶栏区域；它没被点到/没处理时顶栏才响应）
    if (barResizeDir_ == 0 &&
        (winMgr.consumedThisFrame() || layerStack.hitTest(m) || layerStack.hitTestBall(m))) {
        window_->setResizeCursor(0);
        return g.bar.contains(m);
    }

    // ---- 贴边缩放命中（自绘模式：无系统边框后由引擎接管 8 向缩放）----
    const int rz = appbar::resizeDirAt(m, s, lw, lh, g);

    // 缩放进行中：绝对屏坐标锚定（同拖动，防自激振荡）→ setPos + setSize
    if (barResizeDir_ != 0) {
        if (released) { barResizeDir_ = 0; barResizeValid_ = false; return true; }
        int wx = 0, wy = 0;
        windowPos(wx, wy);
        int ww = window_->width(), wh = window_->height();
        // 目标矩形按「按下时刻」锚定 + 绝对屏位移（窗口自身移动被抵消）
        float dx = (wx + m.x * barResizeDevX_) - (barResizeWinX_ + barResizeMouseX_ * barResizeDevX_);
        float dy = (wy + m.y * barResizeDevY_) - (barResizeWinY_ + barResizeMouseY_ * barResizeDevY_);
        int nx = barResizeWinX_, ny = barResizeWinY_, nw = barResizeWinW_, nh = barResizeWinH_;
        int adx = (int)std::lround(dx), ady = (int)std::lround(dy);
        if (barResizeDir_ & 1) { nx = barResizeWinX_ + adx; nw = barResizeWinW_ - adx; }
        if (barResizeDir_ & 2) { nw = barResizeWinW_ + adx; }
        if (barResizeDir_ & 4) { ny = barResizeWinY_ + ady; nh = barResizeWinH_ - ady; }
        if (barResizeDir_ & 8) { nh = barResizeWinH_ + ady; }
        // 最小尺寸钳制（按住的对边保持不动）
        int minW = (int)std::lround(480.0f * barResizeDevX_);
        int minH = (int)std::lround(300.0f * barResizeDevY_);
        if (nw < minW) { if (barResizeDir_ & 1) nx = barResizeWinX_ + (barResizeWinW_ - minW); nw = minW; }
        if (nh < minH) { if (barResizeDir_ & 4) ny = barResizeWinY_ + (barResizeWinH_ - minH); nh = minH; }
        // 1px 死区：无实质变化不下发（避免每帧触发 Resize 重排）
        if (!barResizeValid_ || nx != barResizeLastX_ || ny != barResizeLastY_ ||
            nw != barResizeLastW_ || nh != barResizeLastH_) {
            barResizeLastX_ = nx; barResizeLastY_ = ny;
            barResizeLastW_ = nw; barResizeLastH_ = nh; barResizeValid_ = true;
            window_->setPos(nx, ny);
            if (nw != ww || nh != wh) window_->setSize(nw, nh);
        }
        return true;
    }

    if (pressed) {
        // 贴边优先于按钮/拖动：四角四边可缩放（命中按钮时 resizeDirAt 已让位）
        if (rz != 0) {
            barResizeDir_    = rz;
            barResizeMouseX_ = m.x;  barResizeMouseY_ = m.y;
            windowPos(barResizeWinX_, barResizeWinY_);
            barResizeWinW_   = window_->width();
            barResizeWinH_   = window_->height();
            barResizeDevX_   = devSx_; barResizeDevY_ = devSy_;
            barResizeValid_  = false;
            return true;
        }
        if (g.closeR.contains(m)) { requestExitOrClose();  return true; }
        if (g.minR.contains(m))   { window_->minimize();       return true; }
        if (g.maxR.contains(m))   { window_->toggleMaximize(); return true; }
        }
    // 拖动 / 双击最大化：已改由 Windows 系统原生接管（Window::setHitTest →
    // WM_NCHITTEST 返 HTCAPTION，系统走原生移动循环，自带 Aero 贴靠与
    // 拖到顶最大化）——不再自写一套拖动状态机。
    // hover 光标反馈：贴边/贴角显示缩放光标（精准手感，双后端一致）
    window_->setResizeCursor(rz);
    return g.bar.contains(m) || rz != 0;   // 标题栏/贴边点击不落到内容层
}

// ============================================================
// AppWindow 生命周期
// ============================================================
AppWindow::AppWindow(int id, int w, int h, const char* title, Backend backend,
                     int parentId, bool allowSuspendWindows, int frameMode)
    : id_(id), backend_(backend), title_(title ? title : ""),
      parentId_(parentId), allowSuspendWindows_(allowSuspendWindows) {
    appStartTime_ = std::chrono::steady_clock::now();
    // 建窗初始形态：frameMode=0 → win边框；1 → 引擎边框（三档见 UiContext）。
    // 运行期三档互切由 syncWindowFrame 调 Window::setDecorated 落地，
    // 窗口句柄与 GL 上下文始终不换，嵌入式世界不会持有悬空句柄。
    ctx.setFrameMode(frameMode == 0 ? 0 : 2);
    window_ = std::make_unique<Window>(w, h, title_.c_str(),
                                       backend_ == Backend::Vulkan,
                                       ctx.windowFrame != 0);
    appliedFrameMode_ = ctx.frameMode();
    // 自绘标题栏「原生拖动」：把 WM_NCHITTEST 裁定挂到平台窗口——命中标题栏
    // 空白返回 HTCAPTION，交 Windows 走原生移动循环（跟随系统：Aero 贴靠、
    // 拖到顶最大化）；按钮/贴边仍返 HTCLIENT 由引擎自绘处理。
    window_->setHitTest([this](int cx, int cy) { return appChromeHitTest(cx, cy); });
}

// ============================================================
// 嵌入子窗口（「模拟底」：分割区 Space 里跑一份独立 AppContent）
// 见 AppWindow.h 注释 / ui/screen/SpaceAppContent.cpp
// ============================================================
AppWindow::AppWindow(int embedId, int w, int h)
    : id_(embedId), backend_(Backend::OpenGL), embedded_(true),
      logicW_(w > 0 ? w : 1), logicH_(h > 0 ? h : 1) {
    appStartTime_ = std::chrono::steady_clock::now();
    ctx.winW = logicW_;
    ctx.winH = logicH_;
}

AppWindow* AppWindow::createEmbedded(AppWindow* host, const char* contentName, int w, int h) {
    if (!host || !contentName || !*contentName) return nullptr;
    registerBuiltinAppContents();
    const AppContentHandler* hd = findAppContent(contentName);
    if (!hd || !hd->init) {
        UI_LOG_WARN("[embed] content '%s' not registered", contentName);
        return nullptr;
    }
    AppWindow* app = new AppWindow(0, w, h);
    app->backend_ = host->backend_;
    app->embedHost_ = host;   // 宿主：子窗里 openWindow 直接开在宿主那层（真悬浮窗，不嵌套）
    // 视觉参数 / 字体指针（ctx.font 等）/ 缩放等级照宿主（同一份 UI 观感）；
    // 画布逻辑尺寸 = 区域大小；顶栏占位与安全区归零（区域里没有宿主窗框，整块都是内容区）。
    app->ctx = host->ctx;
    app->ctx.winW = app->logicW_;
    app->ctx.winH = app->logicH_;
    app->ctx.appTitleBarH = 0.0f;
    app->ctx.safeL = app->ctx.safeT = app->ctx.safeR = app->ctx.safeB = 0.0f;
    app->ctx.clampWindows = false;   // 虚拟屏不是边界限制：WindowManager/LayerStack 不按 Area 尺寸夹窗/缩窗
    app->content_ = hd;
    app->contentData_ = nullptr;
    app->winMgr.init();
    // 内容 init 期间 currentApp 指向子窗（g_uiCtx / g_layerStack 等宏走子窗自己的那套）
    AppWindow* prev = AppManager::current();
    AppManager::setCurrent(app);
    hd->init(app);
    AppManager::setCurrent(prev);
    UI_LOG_INFO("[embed] content '%s' embedded window created (%dx%d)",
                contentName, app->logicW_, app->logicH_);
    return app;
}

void AppWindow::destroyEmbedded(AppWindow* app) {
    if (!app || !app->embedded_) return;
    AppWindow* prev = AppManager::current();
    AppManager::setCurrent(app);
    if (app->content_ && app->content_->shutdown && app->contentData_) app->content_->shutdown(app);
    app->contentData_ = nullptr;
    AppManager::setCurrent(prev);
    delete app;   // embedded_ 分支析构只做收尾，不碰设备 / 平台窗口
}

void AppWindow::setEmbeddedSize(int w, int h) {
    if (!embedded_) return;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w == logicW_ && h == logicH_) return;
    logicW_ = w;
    logicH_ = h;
    ctx.winW = w;
    ctx.winH = h;
    if (content_ && content_->resize) content_->resize(this, w, h);
}

void AppWindow::requestExitOrClose() {
    // X按钮关闭：1次打开退出确认窗，2次强制关闭
    // 自绘标题栏X和GLFW窗口X共用此逻辑（参考 UI参考 main.cpp L674-712）
    bool confirmOpen = (layerStack.findWindowByConfig("exit_confirm") != nullptr);
    if (exitXCount_ == 0 || !confirmOpen) {
        // 第1次 或 确认窗已关闭（重新计数）→ 打开退出确认窗
        winMgr.openWindow("exit_confirm");
        exitXCount_ = 1;
    } else {
        // 第2次（确认窗还开着）→ 强制关闭
        closeRequested_ = true;
    }
}

AppWindow::~AppWindow() {
    // 有序析构（与声明序无关，显式控制）：
    // 内容视图先死（不再产生绘制）→ 字体图集（GL 纹理，析构会调
    // dev_->destroyTexture，设备必须存活且上下文 current——旧序
    // device 先死导致 Font 持悬空 dev_ 虚调用，堆布局变化后崩溃）
    // → 设备释放（GL 资源归属本应用上下文）→ 平台窗口（上下文载体最后死）
    // 嵌入子窗口（embedded_）：无平台窗口/设备/字体，只剩内容视图要 shutdown。
    if (content_ && content_->shutdown && contentData_) content_->shutdown(this);
    contentData_ = nullptr;
    if (embedded_) return;
    if (backend_ == Backend::OpenGL && window_ && window_->valid())
        glfwMakeContextCurrent(window_->handle());
    font_.reset(); smallFont_.reset(); bigFont_.reset();
    fallbackFont_.reset();   // P3.5 回退字体同样是图集纹理持有者：必须与三档字体同序先于设备释放（否则 dev_ 悬空 → 切后端重建时 Font::~Font 崩溃）
    if (device_) {
        device_->shutdown();
        // 释放该设备的帧包池（前提：宿主结构段 pause 内销毁——无
        // in-flight 包且渲染线程不持 GL 上下文，纯 map erase 安全；
        // 不释放则设备指针作 key 悬挂，后续同地址新设备会误用旧池）
        ThreadScheduler::get().releasePool(device_.get());
        device_.reset();
    }
    window_.reset();
    glfwMakeContextCurrent(nullptr);
}

void AppWindow::logicSize(int& lw, int& lh) const {
    // 画质只改「光栅像素尺寸」，不改布局逻辑坐标系：UI 元素位置、字号、
    // 命中测试、游戏底图铺满的画布尺寸全部恒定，选档前后视觉尺寸不变。
    // 嵌入子窗口：逻辑尺寸 = 区域给的 w×h（无平台窗口可读）。
    if (embedded_) {
        lw = (logicW_ > 0) ? logicW_ : 1;
        lh = (logicH_ > 0) ? logicH_ : 1;
        return;
    }
    lw = window_->width();
    lh = window_->height();
}

// 世界页多指：把平台层触点表换算到逻辑坐标（与 Input::mouse 同一口径）。
// 只给世界页用；UI 层仍只吃「合成鼠标」（多指不驱动控件）。
int AppWindow::touchContacts(Vec2* pos, unsigned long long* ids, int cap) const {
    if (!window_ || cap <= 0) return 0;
    const float sx = (devSx_ > 0.001f) ? devSx_ : 1.0f;
    const float sy = (devSy_ > 0.001f) ? devSy_ : 1.0f;
    const int total = window_->touchCount();
    int n = 0;
    for (int i = 0; i < total && n < cap; i++) {
        unsigned long long id = 0;
        float x = 0.0f, y = 0.0f;
        if (!window_->touchPoint(i, id, x, y)) continue;
        if (pos)  pos[n] = Vec2(x / sx, y / sy);
        // 触点 id 入账前统一偏移：系统用 0 表示「没绑定」（TouchSystem.h 的契约），
        // 而平台 id 可以是 0（安卓 pointerId 从 0 起），不偏移就会被当成空闲触点。
        if (ids)  ids[n] = id + ui::kTouchIdOffset;
        n++;
    }
    return n;
}

void AppWindow::syncQuality() {
    // 画质档只作用于 3D 场景底图那层（世界内核已剥离；此处保留画质档设置接口），
    // UI 引擎固定按窗口像素渲染 —— 不超采样、不压缩，界面文字始终 1:1 清晰。
    if (!window_ || !window_->valid() || !device_) return;
    wx::shared::quality::setHostSize(window_->width(), window_->height());
    int uiW = 0, uiH = 0;
    wx::shared::quality::resolve(uiW, uiH);
    if (uiW <= 0 || uiH <= 0 || (uiW == appliedPixelW_ && uiH == appliedPixelH_)) return;
    appliedPixelW_ = uiW;
    appliedPixelH_ = uiH;
    device_->setPixelSize(uiW, uiH);
    UI_LOG_INFO("app %d: ui render -> %dx%d px (layout %dx%d；游戏画面档另算)",
                id_, uiW, uiH, window_->width(), window_->height());
}

void AppWindow::syncWindowFrame() {
    // 外壳形态帧边界同步（唯一消费点）：业务只声明「要哪一档」
    // （ctx.setFrameMode），平台落地与占位派生全在这里，页面零参与。
    // 关键：不销毁 GLFW 窗口、不重建设备与字体图集——嵌入式 3D 世界
    // 借宿主窗口渲染，持有旧窗口句柄/旧上下文 GL 资源，重建即悬空。
    if (!window_ || !window_->valid()) return;
    const int want = ctx.frameMode();

    // 1) 平台装饰落地：0 系统边框 / 1 无边框 / 2 引擎边框（后两者无系统装饰）
    // 全屏态下 GLFW 跳过平台装饰设置（monitor 非空）：保持 applied 不变，
    // 退出全屏后下一帧自动续上，不丢用户选择、也不改窗口尺寸。
    if (want != appliedFrameMode_ && !window_->isFullscreen()) {
        window_->setDecorated(want == 0);
        if (want == 0 && device_) device_->setWindowCornerMask(0.0f, 0.0f, 0.0f);   // 回系统边框：撤圆角遮罩
        appliedFrameMode_ = want;
        // 形态变了：圆角区域与自绘标题栏占位按新形态重算
        lastRoundPx_ = -1; lastRoundW_ = -1; lastRoundH_ = -1; lastRoundSdf_ = false;
        UI_LOG_INFO("app %d: frame mode -> %d (decorated=%d, noBar=%d)",
                    id_, want, want == 0 ? 1 : 0, ctx.windowNoBar ? 1 : 0);
    }

    // 2) 顶栏占位高单源同步：形态/全屏隐藏/标题栏缩放任一变化都在此归一。
    // 占位变了必须通知内容层按新视口重排——不能靠平台 Resize（引擎边框 ⇄
    // 无边框不改装饰，不会来 Resize）；内容页只认 ctx.appTitleBarH 算布局。
    const float newBarH = appBarH();
    if (std::fabs(newBarH - ctx.appTitleBarH) > 0.01f) {
        ctx.appTitleBarH = newBarH;
        if (content_ && content_->resize) {
            int lw = 0, lh = 0;
            logicSize(lw, lh);
            content_->resize(this, lw, lh);
        }
    }
}

void AppWindow::initDevice() {
    // 设备重建（切后端/分辨率重启/新应用窗口）：旧设备上的纹理句柄全部失效，
    // 图片缓存必须清空 —— 否则拿旧 tex id 画在新设备上 = 乱码/方块。
    g_images.releaseAll();
    if (backend_ == Backend::Vulkan) {
        auto vk = std::make_unique<VKDevice>();
        if (vk->init(window_->nativeHandle(), window_->width(), window_->height())) {
            device_ = std::move(vk);
            return;
        }
        UI_LOG_WARN("Vulkan init failed, falling back to OpenGL");
        backend_ = Backend::OpenGL;
    }
    auto gl = std::make_unique<GLDevice>();
    if (!gl->init(window_->nativeHandle(), window_->width(), window_->height())) {
        UI_LOG_ERROR("app %d: device init failed", id_);
        return;
    }
    device_ = std::move(gl);
}

void AppWindow::initFonts() {
    // 字号等比系数：按窗口逻辑高/720 基准。
    // 布局随 scale=h/600 展开，字号须同比例烘焙，否则文字相对控件失调。
    // 画质档只改离屏光栅像素，逻辑高恒定 → 字号零感知。
    // （公式抽 fontPxFor 单源：窗口缩放后 refreshFonts 用同一公式重烘焙）
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    int pxNormal = 0, pxBig = 0, pxSmall = 0;
    fontPxFor(lh, ctx.uiScaleEff(), pxNormal, pxBig, pxSmall);

    font_ = std::make_unique<Font>();
    // 全局字体默认 = SourceHanSansSC-Bold（2026-11-28 用户口径：「设置全局字体为
    // SourceHanSansSC-Bold」）。三档字号（正文/大标题/小字）全部用同一字体文件，
    // 只按各自 px 重烘；Regular 仅作缺失回退。换字体只需改这一处，
    // 字号口径由 Font 的 em 归一保证（换文件不会变巨无霸）。
    // 全局字体：以 system.txt 为唯一真源（F4「默认字体」下拉写的就是它），
    // 没设过时 uifont 的兜底就是 SourceHanSansSC-Bold（2026-11-28 用户口径）。
    // 旧实现把文件名硬写在这里 → 下拉显示 A、实际加载 B，重启后「不知道是哪个」。
    std::string fontRel = ui::uifont::systemRel();
    if (fontRel.empty()) fontRel = "assets/fonts/SourceHanSansSC-Bold.otf";
    const std::string fontRelFB = "assets/fonts/SourceHanSansSC-Regular.otf";   // 加载失败的回退档
    if (font_->loadFromFile(assetPath(fontRel.c_str()).c_str(), (float)pxNormal)) {
        if (!font_->init(device_.get()))
            UI_LOG_WARN("app %d: default font init failed; text invisible", id_);
    } else {
        font_->loadFromFile(assetPath(fontRelFB.c_str()).c_str(), (float)pxNormal);
        font_->init(device_.get());
        UI_LOG_WARN("app %d: global font missing, fell back to regular", id_);
    }

    bigFont_ = std::make_unique<Font>();
    if (!bigFont_->loadFromFile(assetPath(fontRel.c_str()).c_str(), (float)pxBig) ||
        !bigFont_->init(device_.get())) {
        UI_LOG_WARN("app %d: big font load failed; fall back to regular %dpx", id_, pxBig);
        bigFont_->loadFromFile(assetPath(fontRelFB.c_str()).c_str(), (float)pxBig);
        bigFont_->init(device_.get());
    }

    smallFont_ = std::make_unique<Font>();
    if (!smallFont_->loadFromFile(assetPath(fontRel.c_str()).c_str(), (float)pxSmall)) {
        smallFont_->loadFromFile(assetPath(fontRelFB.c_str()).c_str(), (float)pxSmall);
    }
    if (!smallFont_->init(device_.get()))
        UI_LOG_WARN("app %d: small font init failed; text invisible", id_);
    // P3.5 回退字体（主字体缺字形 → 回退链兜底）：用体积小的「得意黑」按同档 px 烘焙。
    // 覆盖差集（实测）：得意黑比 SourceHanSansSC-Bold 多 159 个码点（如 U+0400 Ѐ / U+0218 Ș）。
    fallbackFont_ = std::make_unique<Font>();
    if (fallbackFont_->loadFromFile(assetPath("assets/fonts/得意黑.ttf").c_str(), (float)pxNormal) &&
        fallbackFont_->init(device_.get())) {
        font_->addFallback(fallbackFont_.get());
        UI_LOG_INFO("app %d: font fallback chain ready (main -> 得意黑 px=%d)", id_, pxNormal);
    } else {
        fallbackFont_.reset();
        UI_LOG_WARN("app %d: fallback font missing, chain disabled", id_);
    }
    // 烘焙密度已含当前 UI 缩放：对齐检测基准（否则快照恢复 uiScale≠1 时
    // 首帧误判变化触发一次多余重烘焙）
    lastUiScaleApp_ = ctx.uiScaleEff();
}

void AppWindow::refreshFonts(bool force) {
    // 窗口缩放 / UI 缩放变化后重烘焙三档字体（修「放大模糊」根因）：
    // 字号只按创建时逻辑高烘焙一次 → 放大后顶点拉伸旧小位图 → 糊
    // （典型：480x320 子窗只烘 12px，拉大到 720 高 = 2.25 倍拉伸）。
    // 重烘焙 = 新密度 repack + 重上传，字集保留（含动态预热的中文字符）；
    // 布局零适配：名义 px 与布局 scale_ 同比增长，measureText 自动跟随，
    // 悬浮窗 drawTextScaled 期望高度恒定（分母 pixelHeight 同步补偿）。
    // rebake 后 renderScale 复位 1：Resize 期间的顶点补偿态交还烘焙密度。
    if (!device_) return;
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    int pxN = 0, pxB = 0, pxS = 0;
    fontPxFor(lh, ctx.uiScaleEff(), pxN, pxB, pxS);
    // 逐档重建（差值阈值 ≥2px 防抖：1px 级窗口抖动不触发 pack+上传开销；
    // force 绕防抖——UI 缩放离散提交单次调用，微小档位差也须烘焙到位）
    struct { std::unique_ptr<Font>* f; int px; const char* tag; } tiers[3] = {
        { &font_, pxN, "normal" }, { &bigFont_, pxB, "big" }, { &smallFont_, pxS, "small" }
    };
    if (fallbackFont_ && fallbackFont_->isReady()) {
        int oldPx = (int)fallbackFont_->pixelHeight();
        if (force || std::abs(pxN - oldPx) >= 2) {
            if (fallbackFont_->rebake(device_.get(), (float)pxN)) {
                fallbackFont_->setRenderScale(1.0f);
                UI_LOG_INFO("app %d: font fallback rebaked %dpx -> %dpx", id_, oldPx, pxN);
            }
        }
    }
    for (auto& t : tiers) {
        if (!t.f || !*t.f || !(*t.f)->isReady()) continue;
        int oldPx = (int)(*t.f)->pixelHeight();
        if (!force && std::abs(t.px - oldPx) < 2) continue;
        if ((*t.f)->rebake(device_.get(), (float)t.px)) {
            (*t.f)->setRenderScale(1.0f);
            UI_LOG_INFO("app %d: font %s rebaked %dpx -> %dpx (logic h=%d)",
                        id_, t.tag, oldPx, t.px, lh);
        }
    }
}

void AppWindow::reloadFontsFrom(const std::string& absPath) {
    if (!device_ || absPath.empty()) return;
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    int pxN = 0, pxB = 0, pxS = 0;
    fontPxFor(lh, ctx.uiScaleEff(), pxN, pxB, pxS);
    // 三档字体的字号不同，同一字体文件各按自己的 px 重烘：
    // 就地 reload（地址不变）→ g_uiCtx.font / 页面缓存的 font_ 全部继续有效。
    if (font_)     font_->reloadFile(absPath.c_str(), (float)pxN);
    if (bigFont_)  bigFont_->reloadFile(absPath.c_str(), (float)pxB);
    if (smallFont_) smallFont_->reloadFile(absPath.c_str(), (float)pxS);
    lastUiScaleApp_ = ctx.uiScaleEff();
    UI_LOG_INFO("app %d: global font -> %s", id_, absPath.c_str());
}

bool applyGlobalFont(const std::string& rel) {
    if (rel.empty()) return false;
    const std::string abs = assetPath(rel.c_str());
    bool any = false;
    for (const std::unique_ptr<AppWindow>& a : AppManager::apps()) {
        if (!a) continue;
        a->reloadFontsFrom(abs);
        any = true;
    }
    return any;
}


AppWindow* AppWindow::createApp(int w, int h, const char* title, Backend backend,
                                AppSnapshot* snap, const char* content,
                                int parentId, bool allowSuspendWindows, int frameMode) {
    InitThemes();   // 幂等：主题全局一次（重复调用安全）

    auto app = std::unique_ptr<AppWindow>(
        new AppWindow(AppManager::nextAppId(), w, h, title, backend,
                      parentId, allowSuspendWindows, frameMode));
    if (!app->window_ || !app->window_->valid()) {
        UI_LOG_ERROR("app: window creation failed");
        return nullptr;
    }
    AppManager::setCurrent(app.get());   // 创建期栈帧：单例宏指向本应用

    app->initDevice();
    if (!app->device_) return nullptr;

    // 内容处理器注册表（按名分发；空名/未注册 = 空白内容，不报错）
    registerBuiltinAppContents();
    app->content_ = findAppContent(content);
    if (app->content_ && !app->content_->init) {
        UI_LOG_ERROR("app %d: content handler '%s' has no init", app->id_,
                     content ? content : "");
        return nullptr;
    }
    if (!app->content_)
        UI_LOG_INFO("app %d: content '%s' not registered -> blank page",
                    app->id_, content ? content : "");

    // 快照恢复（内容 init 前：ctx.winW/winH 旧值用作 rescale 基准）
    if (snap && snap->valid) app->applySnapshot(std::move(*snap));

    // 布局逻辑尺寸 → 设备 NDC 基准；画质单源另给离屏光栅像素尺寸。
    // 两者分离：选 720p/1080p/2K/4K 改的是真实渲染像素数，布局/字号不变。
    int lw = 0, lh = 0;
    app->logicSize(lw, lh);
    app->devSx_ = app->window_->width() / (float)lw;
    app->devSy_ = app->window_->height() / (float)lh;
    app->device_->setTargetSize(lw, lh);
    app->syncQuality();

    app->initFonts();
    ui::gset::persist::boot();   // 设置读回（字体已就绪才建行表；只读一次）

    // 统一键注册表建表一次（作用域三档，见 buildKeyBindings）
    app->buildKeyBindings();

    // 自绘标题栏占位高：必须在内容 init 之前写入——MainUI 布局按
    // ctx.appTitleBarH 整体下移让位（系统边框模式下为 0，行为不变）
    app->ctx.appTitleBarH = app->appBarH();

    // 内容处理器初始化（"main"=创建 MainUI：内部注入 ctx/注册处理器/rescale）
    // 渲染档位从 assets/config/render.txt 读回：设置过就导入（界面档 / 游戏画面档），
    // 文件缺失 = 代码默认（界面跟随窗口、游戏画面 720p）。多应用重复调用幂等。
    wx::shared::quality::loadFromDisk();
    if (app->content_) app->content_->init(app.get());
    // 悬浮窗缩放的旧尺寸基准：内容 init 按当前逻辑尺寸建窗，此处落基准
    app->contentLw_ = lw;
    app->contentLh_ = lh;

    // 窗口处理器注册单源：放在内容 init 之后（MainUI::init 内 syncToPage
    // 依赖快照里「上一轮 ctx.winW/winH」作 rescale 基准，宿主不提前覆盖）。
    // RegisterAllWindowHandlers 幂等：内容页历史 init 里的同款调用无副作用，
    // 未自行接入的内容页（3D 世界页/将来的新页）也一定有完整注册表。
    app->winMgr.init();

    // 布局记忆：默认关闭（rememberLayout=false）；仅首应用且无快照时恢复
    // （F2/分辨率重启路径 layerStack 已从快照恢复，跳过避免重复创建）
    if (app->id_ == 1 && app->ctx.rememberLayout && app->layerStack.allWindows().empty()) {
        int restored = app->layerStack.loadLayout("layout.json", (float)lw, (float)lh);
        if (restored > 0) UI_LOG_INFO("app %d: layout restored %d windows", app->id_, restored);
    }

    UI_LOG_INFO("app %d ready: content=%s, backend=%s, size=%dx%d (logic %dx%d)",
                app->id_, content ? content : "main",
                app->backend_ == Backend::Vulkan ? "Vulkan" : "OpenGL",
                app->window_->width(), app->window_->height(), lw, lh);
    return app.release();   // AppManager::createApp 接管（push_back）
}

// 统一键注册表（唯一键表）：每行 = 一个键 + 作用域 + 动作。
// 作用域三档都是同一字段，白名单长度决定 1 底 / N 底：
//   A 全局      KSCOPE_ALL                            → 所有内容页
//   B 指定 1 底 KSCOPE_ONLY, {"game"}                 → 只 game
//   C 限制 N 底 KSCOPE_ONLY, {"start","game","base"}  → 只这 3 个
// 换作用域 = 改这一行数据，不改判定代码、不往各内容页抄表。
//
// 【2026-11-19 用户拍板】引擎侧不再自带任何快捷键：F2/F3/F4/F11/Esc 全部搬到
// UI 层键表（ui/win/UiHotkeys.cpp）。引擎只保留 KeyRouter 机制与本调用点，
// 键位归 UI 管；这里再出现硬编码键就是回退。
void AppWindow::buildKeyBindings() {
    keyBindings_ = buildUiKeyTable(this);
    auto biz = buildBusinessKeyTable(this);
    keyBindings_.insert(keyBindings_.end(), biz.begin(), biz.end());
    KeyRouter::audit(&keyBindings_);
}

void AppWindow::applySnapshot(AppSnapshot&& s) {
    if (!s.valid) return;
    ctx        = s.ctx;                     // 视觉参数 + 旧尺寸（rescale 基准）
    layerStack = std::move(s.layerStack);   // 悬浮窗栈整体迁移
    regions    = std::move(s.regions);      // 区域滚动状态迁移
    dropdowns  = std::move(s.dropdowns);    // 下拉展开/滚动状态迁移
    splitters  = std::move(s.splitters);    // 分割条 hover/拖拽状态迁移
    sandboxes  = std::move(s.sandboxes);    // 沙盘 zoom/pan 状态迁移
    s.valid = false;
}

AppSnapshot AppWindow::takeSnapshot() {
    AppSnapshot s;
    s.valid = true;
    s.layerStack = std::move(layerStack);   // 移空（本应用随即销毁）
    s.regions    = std::move(regions);
    s.dropdowns  = std::move(dropdowns);
    s.splitters  = std::move(splitters);
    s.sandboxes  = std::move(sandboxes);
    s.ctx        = ctx;
    if (window_) { s.winW = window_->width(); s.winH = window_->height(); }
    // 主子级属性迁移：内容处理器名 / 悬浮窗许可 / 标题（重启保持同语义）
    s.content             = content_ ? content_->name : "main";
    s.allowSuspendWindows = allowSuspendWindows_;
    s.title               = title_;
    // s.parentIdx 由宿主打快照时填（需容器下标，本类不知自身在容器中的位置）
    return s;
}

void AppWindow::setWindowPos(int x, int y) {
    if (window_ && window_->valid()) glfwSetWindowPos(window_->handle(), x, y);
}

void AppWindow::windowPos(int& x, int& y) const {
    x = 0; y = 0;
    if (window_ && window_->valid()) glfwGetWindowPos(window_->handle(), &x, &y);
}

// ============================================================
// 帧驱动（单线程逐应用；currentApp 在本栈帧内恒为本应用）
// ============================================================
void AppWindow::relayoutOverlays(int lw, int lh) {
    const int oldW = contentLw_, oldH = contentLh_;
    contentLw_ = lw;          // 先落基准：早退路径也必须更新，否则下次基准错
    contentLh_ = lh;

    // 页面缩放单源：与各内容页 computeLayout 里 scale_ 的算法同一个函数，
    // 故基准/目标两边都不会与页面自身布局错位。
    // 本函数有两个调用来源：①窗口 resize（lw/lh 变）；②UI 缩放提交
    //（lw/lh 不变、pageScale 变）。旧实现两边都拿「当前 lh」算 pageScale，
    // 第②类新旧值恒等 → 直接早退，悬浮窗永远不跟缩放（用户报「只有文字变大、
    // 松开悬浮窗没变化」的根因）。旧值必须取上一次真正生效的 lastPageScale_。
    const float newScale = ctx.pageScale(lh);
    const float oldScale = (lastPageScale_ > 0.0f) ? lastPageScale_ : ctx.pageScale(oldH);
    ctx.scale = newScale;
    ctx.winW  = lw;
    ctx.winH  = lh;

    if (oldW <= 0 || oldH <= 0) {   // 首次：无旧基准（内容 init 已按当前尺寸建窗）
        lastPageScale_ = newScale;
        return;
    }

    // 逻辑尺寸与缩放都没变：无需重排（画质档改光栅像素，不触发布局）
    if (oldW == lw && oldH == lh && std::abs(oldScale - newScale) < 1e-4f) {
        lastPageScale_ = newScale;
        return;
    }

    // 尺寸按 scale 比例、位置按新旧窗口尺寸比例映射（唯一实现见 LayerStack::rescale）
    layerStack.rescale(oldScale, newScale, (float)oldW, (float)oldH, (float)lw, (float)lh);
    lastPageScale_ = newScale;
    UI_LOG_INFO("app %d: overlays rescaled %dx%d -> %dx%d (scale %.3f -> %.3f)",
                id_, oldW, oldH, lw, lh, oldScale, newScale);
}

void AppWindow::frameBegin() {
    auto frameStart = std::chrono::steady_clock::now();

    // ---- 0. 帧步长单源 + 悬浮窗帧边界 ----
    // dt 取真实帧间隔并钳制 0~0.1s：帧尾悬浮窗帧时序用这一个值，动画速度
    // 与帧率解耦；内容页可经 frameDt() 读同一值，不在 update 链二次累计。
    if (hasLastFrameT_) {
        std::chrono::duration<float> d = frameStart - lastFrameT_;
        frameDt_ = d.count();
        if (frameDt_ > 0.1f) frameDt_ = 0.1f;
        if (frameDt_ < 0.0f) frameDt_ = 0.0f;
    } else {
        frameDt_ = 0.0f;            // 首帧无前值（动画停一帧，无碍）
    }
    lastFrameT_ = frameStart;
    hasLastFrameT_ = true;

    // 全局 UI 上下文的画布尺寸由宿主逐帧归一（内容页 init/resize 写同值，
    // 此覆盖不改变其语义）：3D 世界页没有页面布局，窗口缩放后新开的悬浮窗
    // 仍按当前画布居中（模态窗由配置表 ANCHOR_CENTER 声明、
    // LayerStack 统一实现）。
    // 放在内容 init 之后，不干扰 MainUI::init 里 syncToPage 依赖的快照旧尺寸基准。
    int frameLw = 0, frameLh = 0;
    logicSize(frameLw, frameLh);
    ctx.winW = frameLw;
    ctx.winH = frameLh;
    // P3.6 高 DPI 与安全区：每帧从平台窗口同步（dpiScale 参与 uiScaleEff；safe* 供宿主内容区避让）
    ctx.dpiScale = window_->dpiScale();
    window_->safeArea(ctx.safeL, ctx.safeT, ctx.safeR, ctx.safeB);

    // 字体指针单源：每帧按「本应用的字体」钉一次。
    // 根因（2026-11-27 崩溃 0xC0000005 @ Font::measureText）：g_uiCtx 是进程级全局，
    // 切后端重建应用后它仍指向上一个应用已析构的 Font；以前只靠「内容页 init 时写一次」补，
    // 而 sandbox 这类不建页面布局的内容页根本不写 → 重建到世界页后第一帧画字就踩悬空
    // Font（查字形表时读到 0xFFFF...F）。放这里 = 谁重建都不会留旧指针。
    g_uiCtx.font      = font_.get();
    g_uiCtx.smallFont = smallFont_.get();
    g_uiCtx.bigFont   = bigFont_.get();

    // UI 缩放提交：画布尺寸不变、pageScale 变。**每帧无条件调**——不能靠
    // lastUiScaleApp_ 在帧首判断：滑条提交发生在帧中，帧尾 bakeFonts 先把
    // 它更新成新值，下一帧帧首比较就相等 → 悬浮窗永远不重排（用户报
    // 「只有重新打开窗口才变大」）。relayoutOverlays 内部自带幂等早退
    //（尺寸与 lastPageScale_ 都没变直接返回），每帧调用零成本。
    relayoutOverlays(frameLw, frameLh);

    // 每帧可见性兜底（系统唯一入口）：尺寸不超屏、位置至少留边可见。
    // 兜住「历史几何 / 缩放提交 / 拖窗到屏外 / 极小屏」全部路径——
    // 业务处理器不写任何 clamp，窗口不会凭空消失到视口外。
    layerStack.clampAllVisible((float)frameLw, (float)frameLh);

    // 悬浮窗帧驱动边界：复位「本帧已驱动」标记。内容页历史接缝仍可自行
    // 驱动；宿主在内容页之后补调时由 WindowManager 系统幂等跳过。
    winMgr.beginHostFrame();

    // 请求标记帧首复位（电平语义只保证「本帧内设置→本帧帧末被宿主处理」；
    // 不复位的话 requestNewApp 这类电平请求会每帧恒 true → 无限新建窗口 bug）
    newAppReq_.valid = false;
    // 切后端请求：上一帧置的「待生效」位在本帧转为可消费电平（宿主在 frame() 之后读）
    backendSwitch_ = backendSwitchPending_;
    backendSwitchPending_ = false;
}

void AppWindow::pumpEvents() {
    // ---- 1. 事件泵 + 输入状态机 ----
    // 注：glfwPollEvents 全局泵已由宿主主循环统一调用（Window::pollAll），
    // 每窗口这里只取走自己的队列（drainEvents），避免 N 窗口 N 次空泵。
    // 性能优化：事件缓冲成员复用（events_ 声明见 AppWindow.h，
    // clear() 保容量，每帧零堆分配）
    events_.clear();
    window_->drainEvents(events_);
    input_.beginFrame();
    for (auto& e : events_) {
        if (e.kind == EventKind::Resize) {
            // 无效几何短路（0×0 只来自最小化，平台层已丢弃，此处兜底）
            if (e.width <= 0 || e.height <= 0) continue;
            applyResize(e.width, e.height, lastFrameT_);
        } else if (e.kind == EventKind::MouseMove ||
                   e.kind == EventKind::MouseDown ||
                   e.kind == EventKind::MouseUp ||
                   e.kind == EventKind::MouseWheel) {
            // 鼠标实际像素 → 逻辑坐标（UI 布局/命中测试均在逻辑坐标系）
            e.mouse.x /= devSx_;
            e.mouse.y /= devSy_;
        } else if (e.kind == EventKind::TouchPan) {
            // 双指手势：质心与位移同一口径（像素 → 逻辑），不换算就会在大屏上
            // 出现「手指走 1 厘米、窗口走 2 倍距离」
            e.mouse.x /= devSx_;
            e.mouse.y /= devSy_;
            e.pan.x /= devSx_;
            e.pan.y /= devSy_;
        } else if (e.kind == EventKind::DpiChange) {
            // P3.6 高 DPI：倍率进 ctx（uiScaleEff 单一来源）→ 字体/内容重排（下一帧起按新倍率）
            ctx.dpiScale = (e.dpiScale > 0.1f) ? e.dpiScale : 1.0f;
            fontsDirty_ = true;
            UI_LOG_INFO("[dpi] change -> scale=%.2f (uiScaleEff=%.2f)", ctx.dpiScale, ctx.uiScaleEff());
            if (content_) {
                int lw = 0, lh = 0;
                logicSize(lw, lh);
                if (content_->resize) content_->resize(this, lw, lh);
            }
        } else if (e.kind == EventKind::Lifecycle) {
            // P3.7 生命周期：收集到帧内统一处理（帧首 pollLifecycle 之后 handleLifecycle）
            pendingLifecycle_.push_back(e.life);
        }
        input_.apply(e);
    }
}

void AppWindow::applyResize(int wpx, int hpx,
                                std::chrono::steady_clock::time_point now) {
    if (wpx <= 0 || hpx <= 0) return;   // 0×0 只来自最小化
    device_->resize(wpx, hpx);
    // 布局逻辑尺寸随窗口变；光栅像素尺寸由画质单源按新宿主尺寸重算
    int nlw = 0, nlh = 0;
    logicSize(nlw, nlh);
    devSx_ = wpx / (float)nlw;
    devSy_ = hpx / (float)nlh;
    device_->setTargetSize(nlw, nlh);
    syncQuality();
    // 自绘标题栏占位高随逻辑高重算：必须在内容 resize 之前写入，
    // 否则 MainUI 按旧占位布局（自绘模式下顶栏与内容会错位）
    ctx.appTitleBarH = appBarH();
    // 字号即时顶点补偿（修「resize 文字延迟放大」）：重烘焙有 250ms
    // 去抖，期间主界面文字 = pixelHeight × renderScale —— renderScale
    // 不补偿则文字保持旧大小、布局已变大，松手重烘焙后才突然放大。
    // 现按新逻辑高即时算目标档位/当前档位比例写入 renderScale：
    // 文字大小立刻正确（位图密度暂糊），静止后 refreshFonts 换高清
    // 位图并复位 renderScale=1（大小连续无跳变）。悬浮窗文字
    // drawTextScaled 分母含 renderScale 自动约掉，不受影响。
    {
        int pxN = 0, pxB = 0, pxS = 0;
        fontPxFor(nlh, ctx.uiScaleEff(), pxN, pxB, pxS);
        if (font_ && font_->isReady() && font_->pixelHeight() > 0.f)
            font_->setRenderScale(pxN / font_->pixelHeight());
        if (bigFont_ && bigFont_->isReady() && bigFont_->pixelHeight() > 0.f)
            bigFont_->setRenderScale(pxB / bigFont_->pixelHeight());
        if (smallFont_ && smallFont_->isReady() && smallFont_->pixelHeight() > 0.f)
            smallFont_->setRenderScale(pxS / smallFont_->pixelHeight());
        // P3.5 复检：回退字体同步 renderScale 补偿（与主字体三档一致，Resize 过渡期尺寸不跳）
        if (fallbackFont_ && fallbackFont_->isReady() && fallbackFont_->pixelHeight() > 0.f)
            fallbackFont_->setRenderScale(pxN / fallbackFont_->pixelHeight());
    }
    // 字体待重烘焙（跟随窗口模式逻辑高变化 → 字号密度需跟上；
    // 不即时重建：拖拽边缘 Resize 每帧触发，去抖见渲染前统一处理）
    fontsDirty_ = true;
    lastResizeT_ = now;
    // 悬浮窗随窗口缩放：宿主统一接缝（内容页只做自己的页面布局）。
    // 必须在 content_->resize 之前：内容页读到的 ctx.scale 已是新档位。
    relayoutOverlays(nlw, nlh);
    if (content_ && content_->resize) content_->resize(this, nlw, nlh);
}

void AppWindow::syncTouchContacts() {
    // ---- 1.5 触点表入账（系统派发：多指归属只由 ui::g_touch 判一次） ----
    // 真实手指优先；桌面上没有触摸设备时把鼠标当「一根伪触点」，同一套逻辑验收。
    // 业务侧（世界页，将来的滚轮容器/沙盘）只 declare 区域 + 读指针，不碰触点表。
    {
        Vec2 tpos[kTouchMaxContacts];
        unsigned long long tid[kTouchMaxContacts];
        int tn = touchContacts(tpos, tid, kTouchMaxContacts);
        if (tn == 0 && input_.mouseDown(0)) {
            tpos[0] = input_.mouse();
            tid[0]  = kPseudoTouchId;
            tn      = 1;
        }
        TouchContact list[kTouchMaxContacts];
        for (int i = 0; i < tn; ++i) {
            list[i].id  = tid[i];
            list[i].pos = tpos[i];
        }
        g_touch.beginFrame(list, tn);
    }
}

bool AppWindow::pollLifecycle() {
    // ---- 2. 生命周期请求检测（帧末由宿主统一处理） ----
    // 应用窗口X：1次打开提示，2次强制关闭（参考 UI参考 main.cpp L674-712）
    if (window_->shouldClose() || input_.closeRequested()) {
        glfwSetWindowShouldClose(window_->handle(), GLFW_FALSE);
        input_.setCloseRequested(false);
        requestExitOrClose();
        if (closeRequested_) return false;  // 强制关闭时跳过后续渲染
    }
    // ---- 画质帧边界同步：档位/宿主尺寸变化 → 只改离屏光栅像素尺寸 ----
    // 旧链路把画质变更做成 dirty 标记 → 快照重启窗口（进世界时与嵌入式
    // 3D 的宿主窗口/GL 资源冲突）。现在不销毁任何东西，纯设备侧重建 FBO。
    syncQuality();
    // 键路由收编完成（见 KeyRouter.h）：一张统一注册表，每行带作用域。
    // A 全局 F4 开设置 / A 全局 F2 开调试设置、仅 game 底 Esc 退出存档页 /
    // C 限 3 底 F3 主题循环。
    // 此处不再有任何散写热键判定；键盘只用于文本输入与焦点内的光标/删除键。
    // 能力入口对照：设置＝主页右上角圆钮 + 全局 F4、调试设置＝全局 F2、
    // 开窗＝「其他」页按钮墙、主题循环 = ui::cycleTheme。

    // 顶部让位高单源即时同步（边框模式 / 全屏隐藏开关 / 缩放变化 都在此归一）：
    // MainUI 检测到 appTitleBarH 变化自行重排，保证开关一开一关立即生效
    ctx.appTitleBarH = appBarH();
    return true;
}

void AppWindow::applyRoundCorner() {
    // ---- 3.5 应用窗口圆角（自绘模式）：Unicode「圆润值」落地 ----
    // 圆润值 → 窗口外角半径 rpx（逻辑像素 × 物理/逻辑比；上限 128px，再夹窗口半高）。
    // 值/宽高/最大化/后端任一变化才重下发；最大化与全屏时取消圆角（贴屏幕边不裁圆角）。
    // 两套落地：
    //   GL 后端：引擎 SDF 圆角遮罩（device->setWindowCornerMask：present 时整帧乘
    //           圆角矩形覆盖率并预乘 alpha，窗口走 DWM 逐像素透明合成）→ 任意半径都是
    //           矢量抗锯齿边，不受系统固定圆角半径限制；
    //   VK 后端：暂走平台层窗圆角兜底（Window::setRoundCorner：Win11 DWM 圆角偏好 / Win10 区域）。
    if (!window_ || !window_->customFrame()) return;
    int wpx = window_->width(), hpx = window_->height();
    int rpx = 0;
    if (!window_->isMaximized() && !window_->isFullscreen()) {
        rpx = (int)std::lround(UiContext::WINDOW_ROUND_BASE * ctx.windowRound * devSx_);
        if (rpx < 0) rpx = 0;
        if (rpx > hpx / 2) rpx = hpx / 2;
    }
    const bool sdfMask = device_ && device_->type() == BackendType::OpenGL;
    if (rpx != lastRoundPx_ || wpx != lastRoundW_ || hpx != lastRoundH_ || sdfMask != lastRoundSdf_) {
        lastRoundPx_ = rpx; lastRoundW_ = wpx; lastRoundH_ = hpx; lastRoundSdf_ = sdfMask;
        if (sdfMask) {
            device_->setWindowCornerMask((float)rpx, (float)wpx, (float)hpx);
            window_->setTranslucent(rpx > 0);   // 圆角遮罩要 alpha 合成才透得出桌面
            window_->setRoundCorner(0);         // 平台层不再硬裁/系统圆角（避免与 SDF 遮罩叠两层）
        } else {
            device_->setWindowCornerMask(0.0f, 0.0f, 0.0f);
            window_->setTranslucent(false);
            window_->setRoundCorner(rpx);
        }
    }
}

void AppWindow::routeKeys() {
    // ---- 2.9 键路由（热键收编的唯一判定点，见 KeyRouter.h）----
    // 声明：统一注册表每行带作用域（全局 / 指定 1 底 / 限制 N 底），
    //       当前内容页名传给系统，由系统比对白名单——换页自动换作用域。
    // 系统：文本输入有焦点 → 整条链让位；注册表按序匹配 → 未命中即丢弃。
    // 页面/视图侧只提供动作，禁止再散写 if (in.keyPressed(...))。
    keys.setBindings(&keyBindings_);
    keys.route(input_, winMgr.textInput().hasFocus(),
               content_ && content_->name ? content_->name : "");

    // 悬浮窗帧首：统一输入路由。放在内容页 update 之前，保证各内容页读到的
    // consumedThisFrame() 都是本帧值；内容页若已自行驱动，系统幂等跳过，
    // 未接入的内容页（3D 世界页）由宿主在此补齐，F4 等全局入口才收得到点击。
    winMgr.handleInput(input_);
    // P3.2 IME：文本焦点/光标位置同步到平台窗口（组合窗/候选窗定位 + 无焦点摘 IME 上下文）
    syncImeFocus();
}

// P3.2：把当前文本焦点状态与光标几何同步给平台窗口（每帧调、平台层幂等）。
// 光标几何来自 drawInput 的回报（屏幕逻辑坐标）→ 按设备缩放换成客户区像素；
// 无文本焦点/本帧还没画焦点框 → 传 -1（平台用默认位置且不参与定位）。
void AppWindow::syncImeFocus() {
    TextInputSystem& ti = winMgr.textInput();
    window_->setImeFocus(ti.hasFocus());
    float x = 0.0f, y = 0.0f, h = 0.0f;
    if (ti.hasFocus() && ti.caretPos(x, y, h)) {
        window_->setImeCaretPos((int)std::lround(x * devSx_),
                                (int)std::lround(y * devSy_),
                                (int)std::lround(h * devSy_));
    } else {
        window_->setImeCaretPos(-1, -1, 0);
    }
}

void AppWindow::applyContentSwitch() {
    // ---- 3.6 内容处理器切换（同窗口换页，update 之后统一生效） ----
    if (contentSwitchPending_) {
        contentSwitchPending_ = false;
        const AppContentHandler* next = findAppContent(pendingContent_.c_str());
        pendingContent_.clear();
        // 未注册/空名 = 切到空白页（content_ = nullptr），同样放行
        if (content_ && content_->shutdown && contentData_) content_->shutdown(this);
        contentData_ = nullptr;
        content_ = next;
        if (content_ && content_->init) content_->init(this);
        int nlw = 0, nlh = 0;
        logicSize(nlw, nlh);
        // 换页后新页按当前尺寸建窗：基准同步，无需 rescale
        contentLw_ = nlw;
        contentLh_ = nlh;
        if (content_ && content_->resize) content_->resize(this, nlw, nlh);
        fontsDirty_ = true;   // 新页面文字重新预热
    }
}

FramePacket* AppWindow::beginRecording() {
    ThreadScheduler& rt = ThreadScheduler::get();
    FramePacket* pkt = nullptr;
    if (rt.multithread()) {
        pkt = rt.acquire(device_.get());     // 双缓冲全忙阻塞 = 自然反压（流水线 ≤2 帧）
        device_->setRecording(pkt);          // 进入录制模式（后续接口只写包）
    } else if (backend_ == Backend::OpenGL) {
        glfwMakeContextCurrent(window_->handle());
    }
    return pkt;
}

void AppWindow::bakeFontsIfNeeded() {
    // 字体重烘焙去抖：拖边 resize 中不重建（每帧重建会卡），停手后换清晰位图。
    // 静默阈值 250ms 实测能看出「先糊一下」（用户报约 0.1s 的清晰度延迟），
    // 收到 100ms；并且指针一松开就立即烘焙，不用再等静默窗口。
    // 多线程录制模式下 rebake 的纹理创建/销毁走设备录制分支，主线程零 GL/VK 调用。
    // UI 缩放提交 → 立即 force 重烘焙：字号密度含 uiScale（fontPxFor 单源），
    // 松手提交当帧烘焙到位，不走去抖。
    if (lastUiScaleApp_ != ctx.uiScaleEff()) {
        lastUiScaleApp_ = ctx.uiScaleEff();
        refreshFonts(true);
        fontsDirty_ = false;   // 已按最新 lh+uiScale 烘焙，Resize 待办作废
    }
    if (fontsDirty_) {
        const auto quiet = std::chrono::milliseconds(kFontRebakeQuietMs);
        const bool settled    = std::chrono::steady_clock::now() - lastResizeT_ >= quiet;
        const bool justReleased = input_.mouseReleased(0);   // 拖边松手当帧
        if (settled || justReleased) {
            refreshFonts();
            fontsDirty_ = false;
        }
    }
}

void AppWindow::prepareFrame() {
    // 全屏抗锯齿（FSAA）逐帧下发：范围「全部界面」= 整帧后处理（present 前压边）；
    // 范围「仅 3D 场景底图」= 不压整帧，只在底图那一层做，
    // 这样 UI 文字/控件永不参与。开关与强度随 Present 命令快照进帧包（录制/回放一致）。
    device_->setFSAA(ctx.fsaa && ctx.fsaaScope == 0, ctx.fsaaStrength);
    device_->beginFrame();
    device_->clear(currentColors().bg1);

    // 字体图集预热（collectText 拼接当帧全部文案 → ensureGlyphs 按需烘焙）。
    // 性能优化：allText_ 成员复用（clear 保容量），每帧零堆分配——
    // 旧实现每帧局部构造 string，拼接增长多次 realloc
    allText_.clear();
    if (content_ && content_->collectText) content_->collectText(this, allText_);
    // 自绘标题文字同帧预热（否则首帧标题缺字）
    if (appBarH() > 0.0f && !title_.empty()) allText_ += title_;
    if (!allText_.empty()) {
        if (font_ && font_->isReady()) font_->ensureGlyphs(device_.get(), allText_.c_str());
        if (smallFont_ && smallFont_->isReady()) smallFont_->ensureGlyphs(device_.get(), allText_.c_str());
        if (bigFont_ && bigFont_->isReady()) bigFont_->ensureGlyphs(device_.get(), allText_.c_str());
    }
}

void AppWindow::drawToastOverlay() {
    // ---- 全局浮层提示（toast，任意模块可触发） ----
    // 形态：主题反色胶囊，限时淡出（全工程唯一一份提示，页面不再自画）。
    // 落位：toastAnchor() 决定「浮层提示-下（贴底 64）」还是「浮层提示-中（屏幕正中）」——同一份状态、同一处画。
    if (toastT() > 0.0f && toastMsg() && *toastMsg()) {
        auto& c = currentColors();
        float s = g_uiCtx.scale;
        int lw = 0, lh = 0;
        logicSize(lw, lh);
        const float a = toastT() > 0.35f ? 1.0f : toastT() / 0.35f;
        // 量宽走字体标记（标签本身不占宽），画也走它：提示里可以写 [R][b] 这类标签
        const float tw = markMeasure(font_.get(), toastMsg(), 12.5f) + 40.0f * s;
        // 胶囊高度跟着「行里最大的字号」走：正文 12.5 时仍是原来的 34，写了 [f+6] 才会长高，
        // 不会把大字顶出胶囊（比例与悬浮式文本同一套 2.4）。
        const float th = s * std::max(34.0f, markMaxPx(toastMsg(), 12.5f) * 2.4f);
        const float ty = (toastAnchor() == ToastAnchorCenter)
                             ? ((float)lh - th) * 0.5f      // 正中：上下居中
                             : (float)lh - 64.0f * s;       // 默认：贴底 64
        const Rect tr((lw - tw) * 0.5f, ty, tw, th);
        drawRoundedRect(device_.get(), tr, Color(c.text.r, c.text.g, c.text.b, a), tr.size.y * 0.5f);
        markText(device_.get(), font_.get(), toastMsg(), tr, 12.5f,
                 Color(c.bg1.r, c.bg1.g, c.bg1.b, 1.0f), 1, a);
    }
}

void AppWindow::drawFloatTextOverlay() {
    // ---- 悬浮式文本（多条并发，任意模块可触发；状态与时间线在 app/FloatText.cpp） ----
    // 落位：文本胶囊中心线压屏幕高度 25%；每条按自己的时间线上移（-dy）并淡出（alpha）。
    // 绘制顺序 = 出现顺序（新条目后画 → 压在上面），条数不限制。
    // 视觉与「浮层提示」同一套：主题反色胶囊 + 同字号，不再另配颜色。
    // 尺寸口径：全部从「实际字高」派生（字高 = fontPx × scale × kWinFontScale），
    // 改字号 / 改界面缩放 / 窗口大小变化时胶囊跟着等比走，不再有任何写死尺寸。
    // 比例（用户 2026-12-14 三轮收紧）：胶囊高 = 字高 × 1.15（上下各 0.075 字高），
    //   左右内边 = 字高 × 0.4（每边）。2.4/1.6 → 1.5/0.7 → 这一档，只因「太胖」。
    constexpr float kCapRatio = 1.15f;  // 胶囊高 ÷ 字高
    constexpr float kPadRatio = 0.40f;  // 左右内边 ÷ 字高（每边）
    std::vector<FloatTextItem> items;
    floatTextCollect(items);
    if (items.empty()) return;

    auto& c = currentColors();
    const float s = g_uiCtx.scale;
    // 字号 → 屏幕像素的唯一换算（与 drawTextScaled 内部同一口径：scale × kWinFontScale）。
    // 以前这里只拿 px×常数 算胶囊，既没乘 1.2 的窗口字号基准、也没乘界面缩放，
    // 所以字看着正常、胶囊却像「写死的固定大小」——现在两者用同一个 k。
    const float k = s * wctl::kWinFontScale;
    int lw = 0, lh = 0;
    logicSize(lw, lh);
    const float baseY = (float)lh * 0.25f;   // 25% 线（上 25% / 下 75%）
    for (const FloatTextItem& it : items) {
        const float a = it.alpha;
        if (a <= 0.001f) continue;
        // 字号由每条自己的 fontPx 派生胶囊高与左右内边（页面/调用方不许再写死像素）
        const float px = it.fontPx;
        // 行里最大字号（写了 [f+6] 就取大的那个）→ 字高 → 胶囊高，字不会被顶出去
        const float textH = std::max(px, markMaxPx(it.msg.c_str(), px)) * k;
        const float th = textH * kCapRatio;                  // 上下各留 0.075 个字高
        const float padX = textH * kPadRatio;                // 左右内边（按实际字高，不再单独乘 px）
        const float tw = markMeasure(font_.get(), it.msg.c_str(), px) + padX * 2.0f;
        // 上移距离：给了屏高比例就按屏高换算，否则用绝对像素（两种口径由 spec 决定，不在这里猜）
        const float rise = (it.risePct > 0.0f) ? it.risePct * (float)lh : it.riseDist;
        const Rect r((lw - tw) * 0.5f, baseY - it.dy01 * rise - th * 0.5f, tw, th);
        drawRoundedRect(device_.get(), r, Color(c.text.r, c.text.g, c.text.b, a), th * 0.5f);
        // 文案走字体标记：脚本/业务写的 [R][s] 标签在这里解析（量宽已按纯文字算，胶囊宽度不变）
        markText(device_.get(), font_.get(), it.msg.c_str(),
                 Rect(r.pos.x + padX, r.pos.y, tw - padX * 2.0f, th), px,
                 Color(c.bg1.r, c.bg1.g, c.bg1.b, 1.0f), 1, a);
    }
}

void AppWindow::endRecording(FramePacket* pkt) {
    if (pkt) {
        device_->setRecording(nullptr);      // 结束录制（设备恢复直通态）
        ThreadScheduler::get().submit(device_.get(), pkt);       // 渲染线程按提交序回放（多窗口串行）
    }
}

// P3.7 生命周期对齐（Android Activity 生命周期 → 引擎统一钩子；PC 用 --lifetest / postLifecycleForTest 模拟）
//   1 Pause：提交文本焦点 + 暂存悬浮窗布局 + 置 renderPaused（frame 跳过录制/present）
//   2 Resume：恢复渲染 + 字体重烘焙标记
//   3 LowMemory：释放图片纹理缓存（g_images.releaseAll）
//   4 ConfigChanged：字体/内容按新窗口尺寸重排
//   5 Back：文本焦点 → 失焦；有顶层悬浮窗 → 关它；在子页面 → 回 main
void AppWindow::handleLifecycle() {
    if (pendingLifecycle_.empty()) return;
    std::vector<int> evs;
    evs.swap(pendingLifecycle_);
    for (int k : evs) {
        switch (k) {
            case LifecycleKind::Pause: {
                winMgr.textInput().blurAll();
                const bool saved = layerStack.saveLayout("layout.json");
                ctx.renderPaused = true;
                UI_LOG_INFO("[lifecycle] pause -> blurAll + saveLayout(%s) + render paused",
                            saved ? "ok" : "skip/failed");
                break;
            }
            case LifecycleKind::Resume:
                ctx.renderPaused = false;
                fontsDirty_ = true;
                UI_LOG_INFO("[lifecycle] resume -> render restored + fonts dirty");
                break;
            case LifecycleKind::LowMemory:
                g_images.releaseAll();
                UI_LOG_INFO("[lifecycle] low memory -> image texture cache released");
                break;
            case LifecycleKind::ConfigChanged: {
                fontsDirty_ = true;
                int lw = 0, lh = 0;
                logicSize(lw, lh);
                if (content_ && content_->resize) content_->resize(this, lw, lh);
                UI_LOG_INFO("[lifecycle] config changed -> relayout %dx%d + fonts dirty", lw, lh);
                break;
            }
            case LifecycleKind::Back: {
                if (winMgr.textInput().hasFocus()) {
                    winMgr.textInput().blurAll();
                    UI_LOG_INFO("[lifecycle] back -> blur text focus");
                } else if (WindowInstance* top = layerStack.topWindow()) {
                    const int wid = top->id;
                    layerStack.closeWindow(wid);
                    UI_LOG_INFO("[lifecycle] back -> close top window %d", wid);
                } else if (content_ && content_->name && std::strcmp(content_->name, "main") != 0) {
                    UI_LOG_INFO("[lifecycle] back -> switch content main (from %s)", content_->name);
                    requestContentSwitch("main");
                } else {
                    UI_LOG_INFO("[lifecycle] back -> at main, nothing to do");
                }
                break;
            }
            default:
                UI_LOG_INFO("[lifecycle] unknown kind=%d ignored", k);
                break;
        }
    }
}

void AppWindow::samplePerf(std::chrono::steady_clock::time_point frameStart) {
    // ---- 5. FPS / 帧耗时统计（写入本应用 ctx，调试窗读取展示） ----
    // 帧率统一由 src/core 帧率单源实测（右下角运行状态角标与调试窗读同一份），
    // 本处只负责把它们同步进本应用 ctx + 周期性日志，不再自建计数窗口。
    // 旧实现每 20 秒才刷新一次 ctx.fps，卡顿时显示的仍是旧的秒值。
    wx::shared::fps::sampleFrame(frameStart);
    ctx.fps = wx::shared::fps::measuredFps();
    auto nowT = std::chrono::steady_clock::now();
    if (nowT - lastFpsTime_ >= std::chrono::seconds(20)) {
        // 每 20 秒分布一行日志（avg/min/max）：波动尖峰（字体图集重烘焙/
        // 窗口事件/DWM 合成抖动）靠 max 帧定位，avg 判稳态负载
        if (secN_ > 0)
            UI_LOG_INFO("perf: app %d fps=%d avg=%.2fms min=%.2fms max=%.2fms",
                        id_, ctx.fps, secSumMs_ / secN_, secMinMs_, secMaxMs_);
        secMinMs_ = 1e9f; secMaxMs_ = 0.f; secSumMs_ = 0.f; secN_ = 0;
        lastFpsTime_ = nowT;
    }
    std::chrono::duration<float, std::milli> fms = nowT - frameStart;
    ctx.frameMs = fms.count();
    // 尖峰帧（>100ms：烘焙/切换/驱动抖动）单独成行，且不计入每秒 avg
    // ——旧口径 avg 混入跨秒长帧后与 fps 自相矛盾（fps=60 但 avg=43ms）
    if (ctx.frameMs > 100.f)
        UI_LOG_WARN("perf spike: %.1fms (app %d)", ctx.frameMs, id_);
    else {
        secSumMs_ += ctx.frameMs;
        secN_++;
    }
    if (ctx.frameMs < secMinMs_) secMinMs_ = ctx.frameMs;
    if (ctx.frameMs > secMaxMs_) secMaxMs_ = ctx.frameMs;
    ctx.frameMsHist[ctx.frameMsHead] = ctx.frameMs;
    ctx.frameMsHead = (ctx.frameMsHead + 1) % 64;
    if (ctx.frameMsCount < 64) ctx.frameMsCount++;
    // ---- P3.8 帧预算与超预算分项告警 ----
    // 预算单源：wx::shared::fps::uiFrameBudgetMs()（按目标帧率派生；无上限/垂直同步 = 0 不告警）；
    // ctx.frameBudgetForceMs > 0 为自测强制预算（--perftest）。未超支零日志零噪声。
    const float derivedBudget = wx::shared::fps::uiFrameBudgetMs();
    const float budget = ctx.frameBudgetForceMs > 0.0f ? ctx.frameBudgetForceMs : derivedBudget;
    ctx.frameBudgetMs = budget;
    if (budget > 0.0f && ctx.frameMs > budget) {
        ctx.frameOverrunCount++;
        const float seg[6] = { 0.0f, ctx.segContentMs, ctx.segFloatMs, ctx.segHudMs, ctx.segFontMs, ctx.segPresentMs };
        static const char* const kItemName[6] = { "none", "content", "float", "hud", "font", "present" };
        int worst = 1;
        for (int i = 2; i <= 5; ++i) if (seg[i] > seg[worst]) worst = i;
        ctx.frameOverrunItem = worst;
        const bool due = !hasPerfWarnT_ || (nowT - lastPerfWarnT_) >= std::chrono::seconds(2);
        if (due) {
            lastPerfWarnT_ = nowT;
            hasPerfWarnT_ = true;
            UI_LOG_INFO("[perf] over budget: frame=%.1fms > budget=%.1fms (content=%.1f float=%.1f hud=%.1f font=%.1f present=%.1f) worst=%s (#%d)",
                        ctx.frameMs, budget, ctx.segContentMs, ctx.segFloatMs, ctx.segHudMs,
                        ctx.segFontMs, ctx.segPresentMs, kItemName[worst], ctx.frameOverrunCount);
        }
    } else {
        ctx.frameOverrunItem = 0;   // 未超支：清超支项（不打印 → 零噪声）
    }
    // 层叠（overdraw 粗估）：内容 1 + 顶栏（若占高）+ 当前全部悬浮窗实例数
    ctx.overdrawLayers = 1 + (appBarH() > 0.5f ? 1 : 0) + (int)layerStack.allWindows().size();
    // 鼠标位置镜像：单源在 WindowManager::handleInput 帧首（g_uiCtx.mouseX/Y），
    // 此处不再双写（旧双写两处值恒等，属冗余）
}

void AppWindow::frame() {
    // 空白内容（未注册内容名）也照常渲染：清屏 + 顶栏 + 悬浮窗 + HUD，只是内容层为空
    if (closeRequested_) return;
    AppManager::setCurrent(this);

    // 全局 toast 倒计时 + 悬浮式文本过期回收（两者都只在这里推进一次）
    tickToast(frameDt_);
    floatTextTick();
    // 帧边界外壳形态同步：上一帧业务写的 frameMode 在此落地（不重启窗口）
    syncWindowFrame();
    auto frameStart = std::chrono::steady_clock::now();

    frameBegin();          // 帧步长 / 画布尺寸 / 字体指针 / 悬浮窗帧首 / 请求复位
    pumpEvents();          // 事件泵（Resize 细节见 applyResize）
    syncTouchContacts();   // 触点表入账（多指归属只由 ui::g_touch 判一次）
    if (!pollLifecycle()) return;   // 关闭请求：强制关闭时跳过后续渲染
    handleLifecycle();              // P3.7 生命周期事件（Pause/Resume/LowMemory/ConfigChanged/Back）

    handleAppChrome();     // 自绘标题栏先消费（它压在内容区上方）
    applyRoundCorner();    // 自绘模式圆角（值/宽高/最大化任一变化才重下发）
    routeKeys();           // 键路由 + 悬浮窗帧首输入（内容页 update 之前）
    if (content_ && content_->update) content_->update(this, input_);
    applyContentSwitch();  // 同窗口换页（update 之后统一生效）

    // P3.7 Pause 暂停渲染：事件泵/输入/逻辑仍在跑（等 Resume 事件唤醒），跳过录制与 present
    if (ctx.renderPaused) { samplePerf(frameStart); return; }

    FramePacket* pkt = beginRecording();   // 多线程：取包进录制；单线程：直通
    auto tp0 = std::chrono::steady_clock::now();
    bakeFontsIfNeeded();   // 字体重烘焙（Resize 停手 100ms / 松手当帧 / UI 缩放立即）
    auto tp1 = std::chrono::steady_clock::now();
    ctx.segFontMs = std::chrono::duration<float, std::milli>(tp1 - tp0).count();   // P3.8 分项计时
    prepareFrame();        // FSAA + beginFrame + 清屏 + 字体图集预热
    // 顶栏「占空间」：内容只能画在顶栏下方（scissor 裁剪），顶栏不是盖在画面上的浮层
    const float barClipH = appBarH();
    int clipW = 0, clipH = 0;
    logicSize(clipW, clipH);
    const int clipTop = (int)std::lround(barClipH);
    const bool clipOn = (clipTop > 0 && clipTop < clipH);
    // 渲染层表（自下而上唯一顺序，单一真源）：
    //   ① 内容层（content_->render，裁到顶栏下方视口 —— 顶栏「占空间」只作用于这一层）
    //   ② 顶栏层（drawAppTitleBar 引擎标题栏）
    //   ③ 悬浮窗层 + 悬浮球（winMgr.frame：LAYER_SCENE→PLAYER→DEV→GLOBAL；不裁剪渲染）
    //   ④ 全局 HUD 层（toast / 悬浮文本）
    // 层级靠层序表达：悬浮窗层排在顶栏层之上 → 悬浮窗可显示在顶栏上面，不靠裁剪限制渲染。
    auto tc0 = std::chrono::steady_clock::now();
    if (clipOn) device_->setScissorRect(0, clipTop, clipW, clipH - clipTop);
    if (content_ && content_->render) content_->render(this, device_.get());  // ① 内容层：只画自己的内容（顶栏下方视口）
    if (clipOn) device_->resetScissorRect();
    drawAppTitleBar(device_.get());         // ② 顶栏层
    auto tc1 = std::chrono::steady_clock::now();
    ctx.segContentMs = std::chrono::duration<float, std::milli>(tc1 - tc0).count();
    winMgr.frame(device_.get(), frameDt_);  // ③ 悬浮窗层（压顶栏）+ 悬浮球
    auto tf1 = std::chrono::steady_clock::now();
    ctx.segFloatMs = std::chrono::duration<float, std::milli>(tf1 - tc1).count();
    focus::render(device_.get(), ctx.scale > 0.0001f ? ctx.scale : 1.0f);   // ③+ P3.1 焦点环（压所有宿主之上，toast 之下）
    tip::frame(device_.get(), ctx.scale > 0.0001f ? ctx.scale : 1.0f);      // ③+ P3.3 tooltip 延时显示 + 光标形状判定
    window_->setCursorShape(tip::cursorShape());                             // P3.3 光标形状唯一落点
    drawToastOverlay();    // ④ 全局 HUD：toast 压在所有浮窗之上：提示不该被参数页/数据窗盖住
    drawFloatTextOverlay(); // ④ 悬浮式文本：同一层（压浮窗），与 toast 各自一份绘制
    violation::renderOverlay(device_.get(), ctx.scale > 0.0001f ? ctx.scale : 1.0f); // ④+ 运行期违规红条（HUD 最高层，压 toast/浮字；无违规不画）
    g_touch.endFrame();    // 触点收帧：本帧未 declare 的区域失活
    auto th1 = std::chrono::steady_clock::now();
    ctx.segHudMs = std::chrono::duration<float, std::milli>(th1 - tf1).count();
    device_->endFrame();
    device_->present();
    endRecording(pkt);
    auto tpr1 = std::chrono::steady_clock::now();
    ctx.segPresentMs = std::chrono::duration<float, std::milli>(tpr1 - th1).count();

    samplePerf(frameStart);   // FPS / 帧耗时写入本应用 ctx（含 P3.8 预算/超支判定）
}


} // namespace ui
