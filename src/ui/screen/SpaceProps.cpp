// Screen 骨架 · 内置 Space：属性面板（"props"）
// 一个 Space = 一个文件；私有状态挂 PropsState，不写 static 全局。
// 演示：列表行渲染 + hover 高亮 + 点击切换开关行（click 由 ScreenSystem 路由，裁剪系统已设好）。
#include "BuiltinSpaces.h"
#include "Screen.h"
#include "../Element.h"
#include "../Theme.h"
#include "../win/WinControls.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../tip/TipSystem.h"     // P3.3 统一 tooltip / 光标形状：逐行声明悬停提示
#include "../undo/UndoStack.h"    // P3.4 属性开关切换入命令栈（Ctrl+Z / Ctrl+Y）
#include "../i18n/I18n.h"         // P3.5 行标签/提示走 tr（运行时切语言生效）
#include "../../render/RenderDevice.h"
#include "../../core/Log.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

namespace ui {
namespace screen {
namespace {

// 尺寸 / 字号（收口裸值；字号为逻辑像素，wctl 内部 ×scale）
constexpr Dp    kPropsPadDp{ 12.0f };        // 面板内边距 / 行距边
constexpr Dp    kPropsRowHDp{ 30.0f };       // 行高
constexpr Dp    kPropsTextPadDp{ 8.0f };     // 行内文字左右内边距
constexpr Dp    kPropsHintHDp{ 20.0f };      // 底部提示行高
constexpr Dp    kPropsHintBottomDp{ 30.0f }; // 底部提示距底
constexpr float kPropsTextPx = 12.5f;
constexpr float kPropsHintPx = 11.0f;
constexpr float kPropsDividerPx = 1.0f;      // 行分隔线粗

constexpr int kRowCount = 6;
constexpr int kRowGrid = 2;      // 「显示网格」开关行
constexpr int kRowSnap = 3;      // 「吸附对齐」开关行

struct PropsState {
    bool toggle[kRowCount] = { false, false, true, false, false, false };  // 仅开关行有意义
    int  hoverRow = -1;
    int  clicks = 0;
};

void* propsInit(Area& a) {
    (void)a;
    return new PropsState();
}

void propsShutdown(Area& a, void* s) {
    (void)a;
    delete static_cast<PropsState*>(s);
}

// P3.4 属性开关命令：校验主 Screen 对应 Area 的 state 指针未换（拆分重做/重建后旧命令安全跳过）
class PropsToggleCmd : public undo::Command {
public:
    PropsToggleCmd(Screen* scr, AreaId areaId, void* state, int row, bool after)
        : scr_(scr), areaId_(areaId), state_(state), row_(row), after_(after) {}
    void undo() override { apply(!after_); }
    void redo() override { apply(after_); }
    const char* name() const override { return "props.toggle"; }
private:
    void apply(bool v) {
        Area* a = scr_ ? findArea(*scr_, areaId_) : nullptr;
        if (!a || a->state != state_) {
            UI_LOG_INFO("[undo] cmd stale (props state gone), skipped");
            return;
        }
        static_cast<PropsState*>(state_)->toggle[row_] = v;
        UI_LOG_INFO("[props] undo/redo toggle row=%d -> %s", row_, v ? u8"开" : u8"关");
    }
    Screen* scr_;
    AreaId  areaId_;
    void*   state_;
    int     row_;
    bool    after_;
};

void pushPropsToggle(Area& a, PropsState* st, int row, bool after) {
    Screen* ps = primaryScreen();
    if (!ps || !st) return;
    // 只对主 Screen 上的属性面板入栈（悬浮窗等独立 Screen 的实例不入全局栈，避免误指）
    Area* ar = findArea(*ps, a.id);
    if (!ar || ar->state != static_cast<void*>(st)) return;
    undo::svc().push(std::make_unique<PropsToggleCmd>(ps, a.id, static_cast<void*>(st), row, after));
}

Rect rowRect(const Rect& content, int row, float scale) {
    const float pad = toPx(kPropsPadDp, scale).v;
    const float rowH = toPx(kPropsRowHDp, scale).v;
    return Rect(content.pos.x + pad, content.pos.y + pad + rowH * (float)row,
                std::max(0.0f, content.size.x - pad * 2.0f), rowH);
}

void propsRender(Area& a, void* s, RenderDevice* dev) {
    PropsState* st = static_cast<PropsState*>(s);
    if (!st || !dev) return;
    const Rect r = a.content;
    if (r.size.x <= 1.0f || r.size.y <= 1.0f) return;
    const ThemeColors& tc = currentColors();
    drawRect(dev, r, surfaceAlt(tc));

    const char* labels[kRowCount] = {
        u8"名称", u8"渲染视口", i18n::tr("props.grid"), i18n::tr("props.snap"), u8"单位", u8"布局版本"
    };
    const char* values[kRowCount] = {
        "screen_demo", u8"3D 视口（左 Area）", nullptr, nullptr, u8"逻辑像素 dp", "v1"
    };
    const float rowH = toPx(kPropsRowHDp, a.scale).v;
    const float padX = toPx(kPropsTextPadDp, a.scale).v;
    for (int i = 0; i < kRowCount; ++i) {
        const Rect rr = rowRect(r, i, a.scale);
        const bool hov = (i == st->hoverRow);
        const float yTop = rr.pos.y + rr.size.y;
        if (hov) drawRect(dev, rr, Color(tc.accent.r, tc.accent.g, tc.accent.b, 0.12f));
        drawRect(dev, Rect(rr.pos.x, yTop - kPropsDividerPx, rr.size.x, kPropsDividerPx),
                 Color(tc.text.r, tc.text.g, tc.text.b, 0.08f));
        const Rect lr(rr.pos.x + padX, rr.pos.y, rr.size.x * 0.5f, rowH);
        const Rect vr(rr.pos.x + rr.size.x * 0.5f, rr.pos.y, rr.size.x * 0.5f - padX, rowH);
        wctl::drawTextScaled(dev, g_uiCtx.font, labels[i], lr, tc.text, kPropsTextPx, 0);
        if (i == kRowGrid || i == kRowSnap) {
            const bool on = st->toggle[i];
            const Color vc = on ? tc.accent : Color(tc.text.r, tc.text.g, tc.text.b, 0.55f);
            wctl::drawTextScaled(dev, g_uiCtx.font, on ? u8"开" : u8"关", vr, vc, kPropsTextPx, 2);
        } else {
            wctl::drawTextScaled(dev, g_uiCtx.font, values[i], vr,
                                 Color(tc.text.r, tc.text.g, tc.text.b, 0.80f), kPropsTextPx, 2);
        }
        // P3.3：逐行声明 tooltip + 光标（开关行手型、信息行箭头）
        const bool toggleRow = (i == kRowGrid || i == kRowSnap);
        char tipId[32];
        std::snprintf(tipId, sizeof(tipId), "props.row.%d", i);
        tip::declare(tipId, rr, labels[i], toggleRow ? tip::ShapeHand : tip::ShapeArrow);
    }
    const float pad = toPx(kPropsPadDp, a.scale).v;
    const Rect fr(r.pos.x + pad, r.pos.y + r.size.y - toPx(kPropsHintBottomDp, a.scale).v, std::max(0.0f, r.size.x - pad * 2.0f), toPx(kPropsHintHDp, a.scale).v);
    wctl::drawTextScaled(dev, g_uiCtx.font, i18n::tr("props.hint"), fr,
                         Color(tc.text.r, tc.text.g, tc.text.b, 0.55f), kPropsHintPx, 0);
}

int rowAt(const Area& a, const Vec2& p) {
    for (int i = 0; i < kRowCount; ++i) {
        const Rect rr = rowRect(a.content, i, a.scale);
        if (rr.contains(p)) return i;
    }
    return -1;
}

bool propsClick(Area& a, void* s, const PointerEvent& ev) {
    PropsState* st = static_cast<PropsState*>(s);
    if (!st || !a.content.contains(ev.pos)) return false;
    const int row = rowAt(a, ev.pos);
    if (row < 0) return false;
    st->clicks++;
    if (row == kRowGrid || row == kRowSnap) {
        st->toggle[row] = !st->toggle[row];
        pushPropsToggle(a, st, row, st->toggle[row]);
    }
    return true;
}

void propsHover(Area& a, void* s, const PointerEvent& ev) {
    PropsState* st = static_cast<PropsState*>(s);
    if (!st) return;
    st->hoverRow = a.content.contains(ev.pos) ? rowAt(a, ev.pos) : -1;
}

bool propsWheel(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)s; (void)ev;
    return false;
}

void propsDrag(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)s; (void)ev;
}

void propsRelease(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)s; (void)ev;
}

void propsCollect(Area& a, void* s, std::string& out) {
    (void)a; (void)s;
    out += u8"属性 名称 显示网格 开 关 吸附对齐 逻辑像素 ";
}

// P3.1 键盘焦点链：两枚可切换控件（显示网格 / 吸附对齐）可聚焦；Enter/Space 激活 = 切换
void propsCollectFocus(Area& a, void* s, std::vector<FocusEntry>& out) {
    if (!s) return;
    {
        FocusEntry e;
        e.id = "props.grid";
        e.label = u8"显示网格";
        e.rect = rowRect(a.content, kRowGrid, a.scale);
        out.push_back(e);
    }
    {
        FocusEntry e;
        e.id = "props.snap";
        e.label = u8"吸附对齐";
        e.rect = rowRect(a.content, kRowSnap, a.scale);
        out.push_back(e);
    }
}

bool propsFocusActivate(Area& a, void* s, const char* id) {
    (void)a;
    PropsState* st = static_cast<PropsState*>(s);
    if (!st || !id) return false;
    int row = -1;
    if (std::strcmp(id, "props.grid") == 0) row = kRowGrid;
    else if (std::strcmp(id, "props.snap") == 0) row = kRowSnap;
    if (row < 0) return false;
    st->toggle[row] = !st->toggle[row];
    pushPropsToggle(a, st, row, st->toggle[row]);
    UI_LOG_INFO("[props] toggle %s -> %s", id, st->toggle[row] ? u8"开" : u8"关");
    return true;
}

} // namespace

const SpaceType kSpaceProps = {
    "props", u8"属性面板",
    propsInit, propsShutdown, propsRender,
    propsClick, propsHover, propsWheel, propsDrag, propsRelease, propsCollect,
    nullptr, propsCollectFocus, propsFocusActivate
};

} // namespace screen
} // namespace ui