// Screen 骨架 · 内置 Space：3D 视口（"view.3d"）
// 一个 Space = 一个文件：写回调 + 在 SpaceRegistry.cpp 里 REGISTER_SPACE 一行。
// 约定：只画 area.content 内（裁剪由 ScreenSystem 设好）；状态挂本 Space 私有结构，不写 static 全局。
#include "BuiltinSpaces.h"
#include "Screen.h"
#include "../Element.h"
#include "../Theme.h"
#include "../win/WinControls.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../win/WindowManager.h"   // 主 Screen 测试入口：打开共享悬浮窗 openWindow("screen_float")
#include "../tip/TipSystem.h"       // P3.3 统一 tooltip / 光标形状（视口拖拽 + 测试按钮）
#include "../i18n/I18n.h"           // P3.5 多语言（测试按钮文案 tr）
#include "../undo/UndoStack.h"      // P3.4 视角复位入命令栈（Ctrl+Z / Ctrl+Y）
#include "../../app/AppWindow.h"    // 主 Screen 测试入口：返回主页 requestContentSwitch("main")
#include "../../render/RenderDevice.h"
#include "../../core/Log.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace ui {
namespace screen {
namespace {

// 尺寸 / 字号 / 几何比例（收口裸值；字号为逻辑像素，wctl 内部 ×scale）
constexpr Dp    kViewPadDp{ 12.0f };        // 文字距内容区边
constexpr Dp    kViewTitleHDp{ 22.0f };     // 标题行高
constexpr Dp    kViewHintHDp{ 20.0f };      // 提示行 / 状态行高
constexpr Dp    kViewInfoTopDp{ 30.0f };    // 状态行距顶
constexpr Dp    kViewHintBottomDp{ 30.0f }; // 提示行距底
constexpr float kViewTitlePx = 15.0f;
constexpr float kViewHintPx = 11.5f;
constexpr float kCubeHalf = 0.7f;           // 立方体半边长（世界单位）
constexpr float kCubeLift = 0.15f;          // 立方体离地间隙
constexpr float kGridHalf = 2.0f;           // 地面网格半边长
constexpr float kGridStep = 0.5f;           // 网格间距
constexpr float kPerspDist = 3.4f;          // 透视距离
constexpr float kPerspK = 0.55f;            // 透视系数
constexpr float kDragYawPerPx = 0.012f;     // 拖动灵敏度（弧度/逻辑像素）
constexpr float kDragPitchPerPx = 0.010f;
constexpr float kZoomPerScroll = 0.10f;
constexpr float kZoomMin = 0.45f, kZoomMax = 3.0f;
constexpr float kPitchMin = -0.40f, kPitchMax = 1.35f;
constexpr float kViewDefaultYaw = 0.65f;    // 初始/复位视角（Focus 激活回默认）
constexpr float kViewDefaultPitch = 0.42f;
constexpr float kViewDefaultZoom = 1.0f;
// P2/P3.1 手工测试入口按钮（仅主 Screen 宿主渲染/命中；悬浮窗宿主不显示）
constexpr Dp    kViewBtnWDp{ 104.0f };
constexpr Dp    kViewBtnHDp{ 26.0f };
constexpr Dp    kViewBtnGapDp{ 6.0f };
constexpr int   kViewBtnCount = 3;          // 0=← 返回主页 1=打开共享悬浮窗 2=共享模式 开/关

struct View3dState {
    float yaw = kViewDefaultYaw;
    float pitch = kViewDefaultPitch;
    float zoom = kViewDefaultZoom;
    bool  dragging = false;
    Vec2  last{ 0.0f, 0.0f };
    int   dragMoves = 0;      // 本次拖拽收到的 drag 帧数（诊断用）
    int   hoverBtn = -1;      // 主 Screen 测试按钮 hover（-1 = 无）
};

// 当前 Area 是否属于主 Screen（底内容层）——只有主页面（screen_demo）显示测试入口按钮，
// 共享出来的悬浮窗宿主（屏幕外的 Screen）不重复显示。
bool inPrimaryScreen(const Area& a) {
    Screen* ps = primaryScreen();
    if (!ps) return false;
    for (const Area& ca : ps->areas)
        if (&ca == &a) return true;
    return false;
}

// 测试按钮矩形：右上角从右往左排（i=0 最右）。渲染与命中共用同一函数（几何单源）。
Rect view3dBtnRect(const Area& a, int i) {
    const float pad = toPx(kViewPadDp, a.scale).v;
    const float w = toPx(kViewBtnWDp, a.scale).v;
    const float h = toPx(kViewBtnHDp, a.scale).v;
    const float gap = toPx(kViewBtnGapDp, a.scale).v;
    const float right = a.content.pos.x + a.content.size.x - pad;
    return Rect(Vec2(right - (float)(i + 1) * w - (float)i * gap, a.content.pos.y + pad),
                Vec2(w, h));
}

void* view3dInit(Area& a) {
    (void)a;
    return new View3dState();
}

void view3dShutdown(Area& a, void* s) {
    (void)a;
    delete static_cast<View3dState*>(s);
}

// P3.4 视角复位命令：记录复位前视角；undo 恢复旧视角、redo 回默认（state 指针校验防悬垂）
class View3dResetCmd : public undo::Command {
public:
    View3dResetCmd(Screen* scr, AreaId areaId, void* state,
                   float oy, float op, float oz)
        : scr_(scr), areaId_(areaId), state_(state), oy_(oy), op_(op), oz_(oz) {}
    void undo() override { apply(oy_, op_, oz_); }
    void redo() override { apply(kViewDefaultYaw, kViewDefaultPitch, kViewDefaultZoom); }
    const char* name() const override { return "view3d.reset"; }
private:
    void apply(float yaw, float pitch, float zoom) {
        Area* a = scr_ ? findArea(*scr_, areaId_) : nullptr;
        if (!a || a->state != state_) {
            UI_LOG_INFO("[undo] cmd stale (view3d state gone), skipped");
            return;
        }
        View3dState* st = static_cast<View3dState*>(state_);
        st->yaw = yaw; st->pitch = pitch; st->zoom = zoom;
        UI_LOG_INFO("[view3d] undo/redo view -> yaw=%.2f pitch=%.2f zoom=%.2f", yaw, pitch, zoom);
    }
    Screen* scr_;
    AreaId  areaId_;
    void*   state_;
    float   oy_, op_, oz_;
};

// 透视投影：世界坐标（x 右 / y 下 / z 进屏）→ 内容区逻辑坐标
struct Projector {
    float cx = 0.0f, cy = 0.0f, unit = 1.0f;
    float cyw = 1.0f, syw = 0.0f, cp = 1.0f, sp = 0.0f;
    Vec2 operator()(float x, float y, float z) const {
        const float x1 = x * cyw - z * syw;
        const float z1 = x * syw + z * cyw;
        const float y1 = y * cp - z1 * sp;
        const float z2 = y * sp + z1 * cp;
        const float persp = kPerspDist / (kPerspDist + z2 * kPerspK);
        return Vec2(cx + x1 * unit * persp, cy + y1 * unit * persp);
    }
};

void view3dRender(Area& a, void* s, RenderDevice* dev) {
    View3dState* st = static_cast<View3dState*>(s);
    if (!st || !dev) return;
    const Rect r = a.content;
    if (r.size.x <= 1.0f || r.size.y <= 1.0f) return;
    const ThemeColors& tc = currentColors();

    // 视口底色：由主题 bg3 压暗派生（不写裸色）
    const Color bg = tc.bg3;
    drawRect(dev, r, Color(bg.r * 0.42f, bg.g * 0.44f, bg.b * 0.50f, 1.0f));

    Projector pr;
    pr.cx = r.pos.x + r.size.x * 0.5f;
    pr.cy = r.pos.y + r.size.y * 0.52f;
    pr.unit = std::min(r.size.x, r.size.y) * 0.17f * st->zoom;
    pr.cyw = std::cos(st->yaw);
    pr.syw = std::sin(st->yaw);
    pr.cp = std::cos(st->pitch);
    pr.sp = std::sin(st->pitch);

    // 地面网格（y = +1 平面：x/z ∈ [-2, 2]，每 0.5 一条）
    const Color gc(tc.text.r, tc.text.g, tc.text.b, 0.16f);
    const int gridN = (int)(kGridHalf / kGridStep);
    for (int i = -gridN; i <= gridN; ++i) {
        const float t = (float)i * kGridStep;
        const Vec2 p0 = pr(t, 1.0f, -kGridHalf), p1 = pr(t, 1.0f, kGridHalf);
        drawLine(dev, p0.x, p0.y, p1.x, p1.y, 1.0f, gc);
        const Vec2 q0 = pr(-kGridHalf, 1.0f, t), q1 = pr(kGridHalf, 1.0f, t);
        drawLine(dev, q0.x, q0.y, q1.x, q1.y, 1.0f, gc);
    }

    // 立方体线框（8 顶点 / 12 棱，半边长 0.7，浮在地面上方）
    const float h = kCubeHalf;
    const float y0 = -kCubeHalf - kCubeLift;   // 中心抬高一点，底棱在网格上方
    const float y1 = y0 + 2.0f * h;
    Vec2 v[8];
    for (int i = 0; i < 8; ++i) {
        const float x = (i & 1) ? h : -h;
        const float y = (i & 2) ? y1 : y0;
        const float z = (i & 4) ? h : -h;
        v[i] = pr(x, y, z);
    }
    static constexpr int kEdges[12][2] = {
        {0,1},{0,2},{0,4},{1,3},{1,5},{2,3},{2,6},{3,7},{4,5},{4,6},{5,7},{6,7}
    };
    const float lw = std::max(1.0f, 1.6f * a.scale);
    const Color ec(tc.accent.r, tc.accent.g, tc.accent.b, 0.95f);
    for (const auto& e : kEdges) {
        drawLine(dev, v[e[0]].x, v[e[0]].y, v[e[1]].x, v[e[1]].y, lw, ec);
    }

    // 标题 / 操作提示 / 状态读数
    const float pad = toPx(kViewPadDp, a.scale).v;
    const bool primary = inPrimaryScreen(a);
    const Rect tr(r.pos.x + pad, r.pos.y + pad, std::max(0.0f, r.size.x - pad * 2.0f), toPx(kViewTitleHDp, a.scale).v);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"3D 视口", tr, tc.title, kViewTitlePx, 0);
    // P3.3：视口整体声明拖拽光标（按钮在下方再声明 → 后声明覆盖，按钮优先）
    tip::declare("view3d.viewport", r, u8"拖动旋转视角 · 滚轮缩放", tip::ShapeDrag);
    // P2/P3.1 手工测试入口按钮（仅主 Screen 宿主：← 返回主页 / 打开共享悬浮窗 / 共享模式 开·关）
    if (primary) {
        const char* labels[kViewBtnCount] = {
            i18n::tr("demo.back"), i18n::tr("demo.open_float"),
            screen::sharedMode() ? i18n::tr("demo.shared_on") : i18n::tr("demo.shared_off")
        };
        const char* tips[kViewBtnCount] = {
            i18n::tr("demo.tip.back"), i18n::tr("demo.tip.open_float"), i18n::tr("demo.tip.shared")
        };
        for (int i = 0; i < kViewBtnCount; ++i) {
            const Rect br = view3dBtnRect(a, i);
            wctl::drawBtnSecondary(dev, br, labels[i], st->hoverBtn == i, 1.0f);
            char tid[24];
            std::snprintf(tid, sizeof(tid), "view3d.btn.%d", i);
            tip::declare(tid, br, tips[i], tip::ShapeHand);
        }
    }
    const Rect hr(r.pos.x + pad, r.pos.y + r.size.y - toPx(kViewHintBottomDp, a.scale).v, std::max(0.0f, r.size.x - pad * 2.0f), toPx(kViewHintHDp, a.scale).v);
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         primary ? u8"拖动旋转 · 滚轮缩放 · Tab/Shift+Tab 焦点环 · Enter/Space 激活 · 右上按钮：返回主页 / 共享悬浮窗 / 共享模式"
                                 : u8"拖动旋转 · 滚轮缩放",
                         hr, Color(tc.text.r, tc.text.g, tc.text.b, 0.72f), kViewHintPx, 0);
    const Rect sr(r.pos.x + pad, r.pos.y + toPx(kViewInfoTopDp, a.scale).v, std::max(0.0f, r.size.x - pad * 2.0f), toPx(kViewHintHDp, a.scale).v);
    char info[96];
    std::snprintf(info, sizeof(info), "yaw %.0f°  pitch %.0f°  zoom %.2f",
                  st->yaw * 57.2958f, st->pitch * 57.2958f, st->zoom);
    wctl::drawTextScaled(dev, g_uiCtx.font, info, sr,
                         Color(tc.text.r, tc.text.g, tc.text.b, 0.60f), kViewHintPx, 0);
}

bool view3dClick(Area& a, void* s, const PointerEvent& ev) {
    View3dState* st = static_cast<View3dState*>(s);
    if (!st || !a.content.contains(ev.pos)) return false;
    // P2/P3.1 测试入口按钮（仅主 Screen 宿主）优先于拖拽旋转
    if (inPrimaryScreen(a)) {
        for (int i = 0; i < kViewBtnCount; ++i) {
            if (!view3dBtnRect(a, i).contains(ev.pos)) continue;
            if (i == 0) {
                UI_LOG_INFO("[demo] click back -> content main");
                if (AppWindow* app = currentApp()) app->requestContentSwitch("main");
            } else if (i == 1) {
                UI_LOG_INFO("[demo] click open screen_float");
                g_winMgr.openWindow("screen_float");
            } else {
                const bool on = !sharedMode();
                setSharedMode(on);
                UI_LOG_INFO("[demo] click shared mode -> %s", on ? "on" : "off");
            }
            return true;
        }
    }
    st->dragging = true;
    st->last = ev.pos;
    st->dragMoves = 0;
    return true;
}

void view3dHover(Area& a, void* s, const PointerEvent& ev) {
    View3dState* st = static_cast<View3dState*>(s);
    if (!st) return;
    st->hoverBtn = -1;
    if (!inPrimaryScreen(a) || !a.content.contains(ev.pos)) return;
    for (int i = 0; i < kViewBtnCount; ++i)
        if (view3dBtnRect(a, i).contains(ev.pos)) { st->hoverBtn = i; break; }
}

bool view3dWheel(Area& a, void* s, const PointerEvent& ev) {
    View3dState* st = static_cast<View3dState*>(s);
    if (!st || !a.content.contains(ev.pos)) return false;
    st->zoom = clampf(st->zoom * (1.0f + ev.scroll * kZoomPerScroll), kZoomMin, kZoomMax);
    return true;
}

void view3dDrag(Area& a, void* s, const PointerEvent& ev) {
    (void)a;
    View3dState* st = static_cast<View3dState*>(s);
    if (!st || !st->dragging) return;
    const float dx = ev.pos.x - st->last.x;
    const float dy = ev.pos.y - st->last.y;
    st->yaw += dx * kDragYawPerPx;
    st->pitch = clampf(st->pitch + dy * kDragPitchPerPx, kPitchMin, kPitchMax);
    st->last = ev.pos;
    st->dragMoves++;
}

void view3dRelease(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)ev;
    View3dState* st = static_cast<View3dState*>(s);
    if (st) st->dragging = false;
}

void view3dCollect(Area& a, void* s, std::string& out) {
    (void)a; (void)s;
    out += u8"3D 视口 拖动旋转 滚轮缩放 关闭 返回主页 打开共享悬浮窗 共享模式：开 关 ";
}

// P3.1 键盘焦点链：视口整体是一个可聚焦控件；Enter/Space 激活 = 视角复位（yaw/pitch/zoom 回默认）
void view3dCollectFocus(Area& a, void* s, std::vector<FocusEntry>& out) {
    (void)s;
    FocusEntry e;
    e.id = "view3d";
    e.label = u8"3D 视口";
    e.rect = a.content;
    out.push_back(e);
}

bool view3dFocusActivate(Area& a, void* s, const char* id) {
    View3dState* st = static_cast<View3dState*>(s);
    if (!st || !id || std::strcmp(id, "view3d") != 0) return false;
    if (Screen* ps = primaryScreen()) {
        Area* ar = findArea(*ps, a.id);
        if (ar && ar->state == static_cast<void*>(s)) {
            undo::svc().push(std::make_unique<View3dResetCmd>(
                ps, a.id, s, st->yaw, st->pitch, st->zoom));
        }
    }
    st->yaw = kViewDefaultYaw;
    st->pitch = kViewDefaultPitch;
    st->zoom = kViewDefaultZoom;
    UI_LOG_INFO("[view3d] focus activate -> view reset (yaw=%.2f pitch=%.2f zoom=%.2f)", st->yaw, st->pitch, st->zoom);
    return true;
}

} // namespace

const SpaceType kSpaceView3d = {
    "view.3d", u8"3D 视口",
    view3dInit, view3dShutdown, view3dRender,
    view3dClick, view3dHover, view3dWheel, view3dDrag, view3dRelease, view3dCollect,
    nullptr, view3dCollectFocus, view3dFocusActivate
};

} // namespace screen
} // namespace ui