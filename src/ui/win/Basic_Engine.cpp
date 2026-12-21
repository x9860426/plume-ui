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
// UI 引擎设置（handler_ui_engine，底页「更多」的引擎设置按钮打开）
// 窗口 chrome（标题栏 + 带底色/悬停的矢量 X）全部交引擎统一系统（WindowConfig 配 WIN_HAS_CLOSE）
// 内容四行，全部系统控件：窗口模式（下拉）/ 分辨率（下拉）/ 圆润值（滑条）/ 全屏（开关）
// 画质 = src/core 单源的渲染档位，引擎没有「应用窗口大小」语义；
// 下拉交互/展开/翻转/裁剪滚动由 DropdownSystem 接管；开关绘制由 wctl::drawToggle 单源
// ============================================================
namespace ui_engine {

// 窗口模式（配置表驱动）：
// 0 = 系统应用窗口（系统边框）  1 = 无边框（自绘且不画标题栏）  2 = 引擎边框（自绘+引擎标题栏）
static const char* const ENGINE_MODE_LABELS[] = {
    u8"系统应用窗口", u8"无边框", u8"引擎边框"
};
static const int ENGINE_MODE_COUNT =
    (int)(sizeof(ENGINE_MODE_LABELS) / sizeof(ENGINE_MODE_LABELS[0]));

// 分辨率下拉（配置表驱动：选项表与 src/core 分辨率单源一一对应）
// 选中即写运行时单源，帧边界由 AppWindow 下发设备离屏光栅像素尺寸，
// 不重启窗口、不改布局；与 F4「基础 → 分辨率」下拉共用同一档位状态。
static const char* const* RENDER_RES_LABELS = wx::shared::quality::kUiOptionLabel;
static const int RENDER_RES_COUNT = wx::shared::quality::kUiOptionCount;

// 外壳形态读写全项目唯一实现在 UiContext::frameMode()/setFrameMode()：
// 下拉只声明档位，AppWindow 帧边界运行期改装饰（窗口/GL 上下文不重建），
// 与设置窗「窗口」卡复选框、其他页开关走同一条链路，零第二份映射。

// 下拉索引 → 写分辨率单源（唯一状态；选项表在 src/core）
static void applyRes(int idx) {
    wx::shared::quality::setUiLevel(wx::shared::quality::uiLevelOfOption(idx));
}

struct Layout {
    Rect modeLabel; Rect modeBtn;       // 窗口模式：标签 + 下拉
    Rect resLabel; Rect resBtn;         // 分辨率：标签 + 下拉
    Rect roundLabel; Rect roundGroove;  // 圆润值：标签 + 滑条
    Rect roundValue;                    // 圆润值数值（右对齐）
    Rect roundHit;                      // 圆润值命中区（滑条左右外扩、纵向整行）
    Rect fullLabel; Rect fullToggle;    // 全屏：标签 + 开关
    float contentTop = 0;               // 下拉弹出约束区顶（屏幕绝对，标题栏以下）
    float contentBottom = 0;            // 下拉弹出约束区底
};

struct State {
    int mode = -1;          // 当前模式索引（-1 = 尚未从引擎读取）
    bool modeDirty = false; // 模式下拉写值标记，本模块消费后复位
    int res = -1;           // 当前画质档位索引（每帧从画质单源同步）
    bool resDirty = false;  // 分辨率下拉写值标记
    bool roundDrag = false; // 圆润值滑条拖拽中
    bool hoverRound = false;// 圆润值滑条悬停
};

static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float padX = 24.0f * s;
    float titleH = wbtn::titleBarHeight(win);
    float cw = win.w - padX * 2.0f;
    float rowH = 36.0f * s;
    float gap = 16.0f * s;
    float ctrlW = 220.0f * s;
    float labelW = cw - ctrlW - 12.0f * s;
    float ctrlX = win.x + padX + labelW + 12.0f * s;
    float y = win.y + titleH + 18.0f * s;

    L.modeLabel = Rect(Vec2(win.x + padX, y), Vec2(labelW, rowH));
    L.modeBtn   = Rect(Vec2(ctrlX, y), Vec2(ctrlW, rowH));
    y += rowH + gap;
    L.resLabel  = Rect(Vec2(win.x + padX, y), Vec2(labelW, rowH));
    L.resBtn    = Rect(Vec2(ctrlX, y), Vec2(ctrlW, rowH));
    y += rowH + gap;

    // 圆润值行：标签 + 滑条（右侧留 44 给 px 数值）；命中区纵向占整行、横向含手柄外扩
    float valW = 44.0f * s;
    float grooveH = 8.0f * s;
    L.roundLabel  = Rect(Vec2(win.x + padX, y), Vec2(labelW, rowH));
    L.roundGroove = Rect(Vec2(ctrlX, y + (rowH - grooveH) * 0.5f),
                         Vec2(ctrlW - valW, grooveH));
    L.roundValue  = Rect(Vec2(ctrlX + ctrlW - valW, y), Vec2(valW, rowH));
    L.roundHit    = Rect(Vec2(ctrlX - 8.0f * s, y),
                         Vec2(ctrlW - valW + 16.0f * s, rowH));
    y += rowH + gap;

    float togW = 56.0f * s, togH = 28.0f * s;
    L.fullLabel  = Rect(Vec2(win.x + padX, y), Vec2(labelW, rowH));
    L.fullToggle = Rect(Vec2(ctrlX, y + (rowH - togH) * 0.5f), Vec2(togW, togH));

    L.contentTop = win.y + titleH;
    L.contentBottom = win.y + win.h - 12.0f * s;
    return L;
}

static void render(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    State& st = win.getState<State>();
    Layout L = layout(win);

    // 控件都以引擎真实状态为单源，外部入口改动自动同步
    st.mode = g_uiCtx.frameMode();
    st.res = wx::shared::quality::uiOptionOfLevel(wx::shared::quality::state().uiLevel);

    Color lbl(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * alpha);
    wctl::drawTextLeftAt(dev, g_uiCtx.font, u8"窗口模式",
                         L.modeLabel.pos, L.modeLabel.size.y, lbl);
    wctl::drawTextLeftAt(dev, g_uiCtx.font, u8"分辨率",
                         L.resLabel.pos, L.resLabel.size.y, lbl);
    wctl::drawTextLeftAt(dev, g_uiCtx.font, u8"圆润值",
                         L.roundLabel.pos, L.roundLabel.size.y, lbl);
    wctl::drawTextLeftAt(dev, g_uiCtx.font, u8"全屏",
                         L.fullLabel.pos, L.fullLabel.size.y, lbl);

    // 下拉（按钮三态/展开/翻转/裁剪滚动/选中写值全部由 DropdownSystem 接管）
    // 不传 fontSize：按钮/列表文字按控件矩形自动取全高字号（系统垂直居中）
    DropdownRequest req;
    req.itemH = 30.0f * g_uiCtx.scale;
    req.font = g_uiCtx.font;
    req.upBound = L.contentTop;
    req.downBound = L.contentBottom;

    req.btnRect = L.modeBtn;
    req.items = ENGINE_MODE_LABELS;
    req.itemCount = ENGINE_MODE_COUNT;
    req.selected = st.mode;
    req.target = &st.mode;
    req.dirty = &st.modeDirty;
    req.id = "ui_engine_mode";
    g_dropdowns.draw(dev, win, req, alpha);

    req.btnRect = L.resBtn;
    req.items = RENDER_RES_LABELS;
    req.itemCount = RENDER_RES_COUNT;
    req.selected = st.res;
    req.target = &st.res;
    req.dirty = &st.resDirty;
    req.id = "ui_engine_res";
    g_dropdowns.draw(dev, win, req, alpha);

    // 圆润值：滑条 0..2 → 行程 0..1；数值以「基准×值」显示实际像素
    //（与「其他页 → 应用窗口」圆润值同一状态源 g_uiCtx.windowRound）
    wctl::drawSlider(dev, L.roundGroove, g_uiCtx.windowRound * 0.5f,
                     st.hoverRound || st.roundDrag, alpha);
    {
        char vb[16];
        snprintf(vb, sizeof(vb), "%dpx",
                 (int)(UiContext::WINDOW_ROUND_BASE * g_uiCtx.windowRound + 0.5f));
        wctl::drawTextScaled(dev, g_uiCtx.font, vb, L.roundValue, lbl, 12.0f, 2);
    }

    // 全屏开关：直接读引擎真实全屏态（与 F11 同一状态源）
    bool fs = currentApp() && currentApp()->window().isFullscreen();
    wctl::drawToggle(dev, L.fullToggle, fs, alpha);

    // 展开浮层最后画（覆盖本窗其它内容）
    g_dropdowns.renderPopups(dev, win, alpha);
}

static bool click(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    Layout L = layout(win);
    DropdownHit hit = g_dropdowns.handlePress(win, m);
    if (hit.consumed) {
        // 值变化 → 写引擎设置（系统只负责写值标记）
        if (st.modeDirty) {
            st.modeDirty = false;
            g_uiCtx.setFrameMode(st.mode);
        }
        if (st.resDirty) {
            st.resDirty = false;
            applyRes(st.res);
        }
        return true;
    }
    // 圆润值滑条：按下即定位取值，后续移动由 drag 续拖
    if (L.roundHit.contains(m)) {
        g_uiCtx.windowRound = wctl::sliderValueAt(L.roundGroove, m.x) * 2.0f;
        st.roundDrag = true;
        return true;
    }
    if (L.fullToggle.contains(m)) {
        AppWindow* app = currentApp();
        if (app) app->window().toggleFullscreen();
        return true;
    }
    return false;
}

static void hover(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    Layout L = layout(win);
    st.hoverRound = L.roundHit.contains(m);
    g_dropdowns.updateHover(win, m);
}

static void drag(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    if (!st.roundDrag) return;
    Layout L = layout(win);
    g_uiCtx.windowRound = wctl::sliderValueAt(L.roundGroove, m.x) * 2.0f;
}

static void release(WindowInstance& win, const Vec2&) {
    win.getState<State>().roundDrag = false;
}

static bool wheel(WindowInstance& win, const Vec2& m, float delta) {
    return g_dropdowns.handleWheel(win, m, delta);
}

} // namespace ui_engine

void renderUiEngineSettings(RenderDevice* dev, WindowInstance& win, float alpha) {
    ui_engine::render(dev, win, alpha);
}

bool clickUiEngineSettings(WindowInstance& win, const Vec2& m) {
    return ui_engine::click(win, m);
}

void hoverUiEngineSettings(WindowInstance& win, const Vec2& m) {
    ui_engine::hover(win, m);
}

void dragUiEngineSettings(WindowInstance& win, const Vec2& m) {
    ui_engine::drag(win, m);
}

void releaseUiEngineSettings(WindowInstance& win, const Vec2& m) {
    ui_engine::release(win, m);
}

bool wheelUiEngineSettings(WindowInstance& win, const Vec2& m, float delta) {
    return ui_engine::wheel(win, m, delta);
}

} // namespace ui