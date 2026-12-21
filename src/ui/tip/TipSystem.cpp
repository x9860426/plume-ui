// AI生成
// ============================================================
// 统一 Tooltip + 光标形状系统实现（P3.3）
// 状态全部收在显式 service tip::svc()（进程唯一；不新增全局散变量）。
// ============================================================
#include "TipSystem.h"
#include "../diag/ViolationSystem.h"
#include "../Units.h"
#include "../Element.h"
#include "../Theme.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../win/WinControls.h"
#include "../../core/Log.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace ui {
namespace tip {
namespace {

// 尺寸 / 字号单源（逻辑像素；wctl 内部 ×scale）
constexpr Dp    kTipPadXDp{ 8.0f };      // 提示框左右内边距
constexpr Dp    kTipPadYDp{ 4.0f };      // 提示框上下内边距
constexpr Dp    kTipGapDp{ 6.0f };       // 提示框与目标矩形的间隔
constexpr Dp    kTipEdgeDp{ 4.0f };      // 距窗口边缘最小留白
constexpr float kTipTextPx = 11.0f;      // 提示文字字号（逻辑像素）
constexpr float kTipRadiusPx = 4.0f;     // 提示框圆角（逻辑像素基准）

struct Decl {
    std::string id;
    Rect rect;
    std::string text;
    int shape = ShapeArrow;
};

struct Service {
    std::vector<Decl> decls;        // 本帧声明（frame 开头由上一帧清空后 accumulation）
    std::string curId;              // 当前鼠标命中的声明 id（空 = 无）
    std::string curText;            // 当前命中声明的提示文本
    int         curShape = ShapeArrow;
    bool        curHit = false;
    double      hoverStart = 0.0;   // 当前目标开始悬停时刻（steady_clock 秒）
    bool        showing = false;    // 提示显示中
    bool        pendingShowLog = false; // 首帧绘制算完最终框后打一条含 box/flipUp/clampX 的 show 日志
    int         cursor = ShapeArrow;// 当前光标形状
    // 自测覆盖（--tiptest S）：非空时用注入的声明与指针
    bool        testOn = false;
    Decl        testDecl;
    float       testX = 0.0f, testY = 0.0f;
};

Service& svc() {
    static Service s;
    return s;
}

double nowSec() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

const char* shapeName(int shape) {
    switch (shape) {
        case ShapeText: return "text";
        case ShapeHand: return "hand";
        case ShapeDrag: return "drag";
        default:        return "arrow";
    }
}

} // namespace

void declare(const char* id, const Rect& rect, const char* text, int shape) {
    if (!id || !id[0]) {
        UI_VIOLATION("TIP_BAD_ID", u8"tip::declare 传了空 id：每帧声明必须带稳定唯一 id（如 \"props.grid\"），否则悬停计时/去重失效");
        return;
    }
    if (shape < ShapeArrow || shape > ShapeDrag) {
        UI_VIOLATION("TIP_BAD_SHAPE", u8"tip::declare id=\"%s\" 形状=%d 非法：只用 tip::ShapeArrow/ShapeText/ShapeHand/ShapeDrag（0~3）", id, shape);
        shape = ShapeArrow;
    }
    Service& s = svc();
    if (s.testOn) return;                    // 自测注入期间忽略真实声明
    Decl d;
    d.id = id;
    d.rect = rect;
    d.text = text ? text : "";
    d.shape = shape;
    s.decls.push_back(std::move(d));
}

bool frame(RenderDevice* dev, float scale) {
    Service& s = svc();
    // 指针位置：自测覆盖优先，否则读全局鼠标镜像（WindowManager 帧首单源）
    const float mx = s.testOn ? s.testX : g_uiCtx.mouseX;
    const float my = s.testOn ? s.testY : g_uiCtx.mouseY;

    // 找命中的声明（后声明 = 顶层优先，从后往前扫）
    const Decl* hit = nullptr;
    if (s.testOn) {
        if (!s.testDecl.id.empty() && s.testDecl.rect.contains(Vec2(mx, my))) hit = &s.testDecl;
    } else {
        for (int i = (int)s.decls.size() - 1; i >= 0; --i) {
            if (s.decls[(size_t)i].rect.contains(Vec2(mx, my))) { hit = &s.decls[(size_t)i]; break; }
        }
    }

    const double now = nowSec();
    if (!hit) {
        if (s.showing) {
            UI_LOG_INFO("[tip] hide id=\"%s\"", s.curId.c_str());
        }
        s.showing = false;
        s.pendingShowLog = false;
        s.curHit = false;
        s.curId.clear();
        s.curText.clear();
        s.curShape = ShapeArrow;
        if (s.cursor != ShapeArrow) {
            s.cursor = ShapeArrow;
            UI_LOG_INFO("[tip] cursor -> arrow (no hit)");
        }
        if (!s.testOn) s.decls.clear();
        return false;
    }

    const bool changed = !s.curHit || s.curId != hit->id;
    if (changed) {
        s.curHit = true;
        s.curId = hit->id;
        s.curText = hit->text;
        s.curShape = hit->shape;
        s.hoverStart = now;
        s.showing = false;
        s.pendingShowLog = false;
        if (s.cursor != hit->shape) {
            s.cursor = hit->shape;
            UI_LOG_INFO("[tip] cursor -> %s (%d) id=%s", shapeName(s.cursor), s.cursor, hit->id.c_str());
        }
    } else {
        // 同一目标：rect/text 可能随布局动/形状可能变，跟随刷新（id 仍是主键）
        s.curText = hit->text;
        s.curShape = hit->shape;
        // P3.3 复检：同 id 形状变化也要刷新光标与日志（不重置悬停计时）
        if (s.cursor != hit->shape) {
            s.cursor = hit->shape;
            UI_LOG_INFO("[tip] cursor -> %s (%d) id=%s (shape changed)", shapeName(s.cursor), s.cursor, hit->id.c_str());
        }
    }

    const double held = now - s.hoverStart;
    if (!s.showing && !s.curText.empty() && held >= (double)kTipDelaySec) {
        s.showing = true;
        s.pendingShowLog = true;   // 真正 show 日志在下面算完最终提示框后打（含 box/flipUp/clampX）
    }

    // 绘制：目标下方；贴底 → 翻到上方；左右夹在窗口内（边界翻转）
    if (s.showing && dev && g_uiCtx.font) {
        Font* f = g_uiCtx.font;
        const float padX = toPx(kTipPadXDp, scale).v;
        const float padY = toPx(kTipPadYDp, scale).v;
        const float gap = toPx(kTipGapDp, scale).v;
        const float edge = toPx(kTipEdgeDp, scale).v;
        const float tw = wctl::measureTextScaled(f, s.curText.c_str(), kTipTextPx);
        const float lineH = kTipTextPx * 1.45f * scale;      // 与 drawTextScaled 行盒同量级
        const float bw = tw + padX * 2.0f;
        const float bh = lineH + padY * 2.0f;
        const float winW = (float)g_uiCtx.winW, winH = (float)g_uiCtx.winH;
        float bx = hit->rect.pos.x;
        float by = hit->rect.pos.y + hit->rect.size.y + gap;
        bool flipUp = false, clampX = false;
        if (by + bh > winH - edge) { by = hit->rect.pos.y - gap - bh; flipUp = true; }   // 底部放不下 → 翻到上方
        if (by < edge) by = edge;
        if (bx + bw > winW - edge) { bx = winW - edge - bw; clampX = true; }
        if (bx < edge) { bx = edge; clampX = true; }
        // P3.3 复检：show 日志带最终提示框 + 翻转/夹边标记（边界翻转有日志实证，不只靠代码）
        if (s.pendingShowLog) {
            s.pendingShowLog = false;
            UI_LOG_INFO("[tip] show id=\"%s\" text=\"%s\" target=(%.0f,%.0f,%.0f,%.0f) box=(%.0f,%.0f,%.0f,%.0f) flipUp=%d clampX=%d",
                        s.curId.c_str(), s.curText.c_str(),
                        hit->rect.pos.x, hit->rect.pos.y, hit->rect.size.x, hit->rect.size.y,
                        bx, by, bw, bh, flipUp ? 1 : 0, clampX ? 1 : 0);
        }
        const Rect tr(Vec2(bx, by), Vec2(bw, bh));
        const ThemeColors& tc = currentColors();
        const float rad = kTipRadiusPx * scale * g_uiCtx.radiusScale();
        drawRoundedRect(dev, tr, Color(tc.inputBg.r, tc.inputBg.g, tc.inputBg.b, 245.0f / 255.0f), rad);
        drawRoundedBorder(dev, tr, Color(tc.inputBorder.r, tc.inputBorder.g, tc.inputBorder.b, 180.0f / 255.0f),
                          g_uiCtx.borderWidth(), rad);
        const Rect ir(bx + padX, by + padY, std::max(1.0f, bw - padX * 2.0f), lineH);
        wctl::drawTextScaled(dev, f, s.curText.c_str(), ir, tc.inputText, kTipTextPx, 0);
    }
    if (s.pendingShowLog) {          // 无 dev 的兜底（正常帧都有 dev，走不到这里）
        s.pendingShowLog = false;
        UI_LOG_INFO("[tip] show id=\"%s\" text=\"%s\" target=(%.0f,%.0f,%.0f,%.0f) box=(no-dev)",
                    s.curId.c_str(), s.curText.c_str(),
                    hit->rect.pos.x, hit->rect.pos.y, hit->rect.size.x, hit->rect.size.y);
    }

    if (!s.testOn) s.decls.clear();
    return s.showing;
}

int cursorShape() { return svc().cursor; }
const char* activeId() { return svc().curId.c_str(); }
float hoverSec() {
    Service& s = svc();
    if (!s.curHit) return 0.0f;
    return (float)(nowSec() - s.hoverStart);
}

void testInject(const char* id, const Rect& rect, const char* text, int shape,
                float pointerX, float pointerY) {
    Service& s = svc();
    s.testOn = true;
    s.testDecl.id = id ? id : "";
    s.testDecl.rect = rect;
    s.testDecl.text = text ? text : "";
    s.testDecl.shape = shape;
    s.testX = pointerX;
    s.testY = pointerY;
}

void testClear() {
    Service& s = svc();
    s.testOn = false;
    s.testDecl = Decl();
}

void logState(const char* tag) {
    Service& s = svc();
    UI_LOG_INFO("[tip] state %s: hit=%s id=\"%s\" showing=%d hover=%.2fs cursor=%s(%d)",
                tag ? tag : "", s.curHit ? "1" : "0", s.curId.c_str(),
                s.showing ? 1 : 0, hoverSec(), shapeName(s.cursor), s.cursor);
}

} // namespace tip
} // namespace ui