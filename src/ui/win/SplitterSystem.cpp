// ============================================================
// 分割器系统实现（系统派发：统一收编分割条的绘制与拖拽）
//
// 视觉：热区居中胶囊条（4×scale 厚）+ 三态边框（普通 inputBorder /
// hover accent / 拖拽中 accent 加深）。
// 交互：按下记录偏移 → 拖动 clamp 写值 → 释放复位；帧末未续期失活。
// ============================================================
#include "SplitterSystem.h"
#include "UiContext.h"
#include "../Element.h"
#include "../Theme.h"
#include <algorithm>

namespace ui {

// 分割条统一样式常量（逻辑像素，使用处乘 scale）
// 2026-12-22：分割线只做「中间一条细分割」——视觉厚度收窄到 2dp，不占版面；
// 热区仍由调用方 barRect 声明（Screen 24dp 触屏热区不变）。
static constexpr float kBarThickness = 2.0f;    // 视觉条厚度（细）
static constexpr float kBarEndInset  = 2.0f;    // 视觉条端部内缩（避热区边缘）
// 线型细节（都在 drawSplitterVisual 一处用）
static constexpr float kThinW      = 1.5f;      // 细线：线宽
static constexpr float kDoubleW    = 1.0f;      // 双线：每股线宽
static constexpr float kDoubleGap  = 4.0f;      // 双线：两股间距
static constexpr float kDotSeg     = 6.0f;      // 点状：实段长
static constexpr float kDotGap     = 4.0f;      // 点状：段间隔
static constexpr float kDotThick   = 2.0f;      // 点状：段粗
// 三态与填充的透明度（0..255，使用处乘 alpha）
static constexpr float kANorm      = 140.0f;    // 常态线色（inputBorder）
static constexpr float kAHover     = 180.0f;    // 停留（accent）
static constexpr float kADrag      = 220.0f;    // 拖拽中（accent）
static constexpr float kADragBg    =  90.0f;    // 拖拽中的胶囊底（accent）
static constexpr float kAPillBg    = 200.0f;    // 常态胶囊底（bg2）/ 渐变线色（accent→accent2）


SplitterState* SplitterSystem::findOrCreate(WindowInstance& win, const char* id) {
    for (auto& sp : items_) {
        if (sp.winId == win.id && sp.id == id) return &sp;
    }
    SplitterState sp;
    sp.winId = win.id;
    sp.id = id;
    items_.push_back(sp);
    return &items_.back();
}

// 热区 → 视觉条矩形（居中 + 端部内缩）
static Rect splitterVisualRect(const Rect& bar, bool vertical, float s) {
    if (vertical) {
        float x = bar.pos.x + (bar.size.x - kBarThickness * s) * 0.5f;
        return Rect(Vec2(x, bar.pos.y + kBarEndInset * s),
                    Vec2(kBarThickness * s, bar.size.y - kBarEndInset * 2.0f * s));
    }
    float y = bar.pos.y + (bar.size.y - kBarThickness * s) * 0.5f;
    return Rect(Vec2(bar.pos.x + kBarEndInset * s, y),
                Vec2(bar.size.x - kBarEndInset * 2.0f * s, kBarThickness * s));
}

// 一条分割线的唯一视觉实现（系统侧）：可拖条与画板「分割线」控件共用，禁止第二套。
// 样式编号 = 内核 splitterStyle（0 胶囊 / 1 细线 / 2 双线 / 3 点状 / 4 渐变），-1 = 跟随系统。
void drawSplitterVisual(RenderDevice* dev, const Rect& barRect, bool vertical,
                        int style, float pxScale, float alpha, int state) {
    if (!dev) return;
    if (barRect.size.x < 1.0f || barRect.size.y < 1.0f) return;
    const float s = (pxScale > 1e-4f) ? pxScale : 1.0f;
    ThemeColors& c = currentColors();
    const Rect vr = splitterVisualRect(barRect, vertical, s);
    const float thick = vertical ? vr.size.x : vr.size.y;
    const float radius = thick * 0.5f;                 // 胶囊圆角 = 厚度一半
    const int   sty = std::min(std::max((style < 0) ? g_uiCtx.splitterStyle : style, 0), 4);

    // 三态主色：常态 inputBorder@140 / 停留 accent@180 / 拖拽 accent@220
    const Color bc = (state >= 2) ?
        Color(c.accent.r, c.accent.g, c.accent.b, kADrag / 255.0f * alpha) :
        (state == 1 ?
            Color(c.accent.r, c.accent.g, c.accent.b, kAHover / 255.0f * alpha) :
            Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, kANorm / 255.0f * alpha));

    if (sty == 0) {
        // 胶囊：bg2 底 + 三态边框
        const Color bg = (state >= 2) ?
            Color(c.accent.r, c.accent.g, c.accent.b, kADragBg / 255.0f * alpha) :
            Color(c.bg2.r, c.bg2.g, c.bg2.b, kAPillBg / 255.0f * alpha);
        drawRoundedRect(dev, vr, bg, radius);
        drawRoundedBorder(dev, vr, bc, 1.0f * s, radius);
    } else if (sty == 1) {
        // 细线
        const float lw = kThinW * s;
        const Rect lr = vertical ?
            Rect(Vec2(vr.pos.x + (vr.size.x - lw) * 0.5f, vr.pos.y), Vec2(lw, vr.size.y)) :
            Rect(Vec2(vr.pos.x, vr.pos.y + (vr.size.y - lw) * 0.5f), Vec2(vr.size.x, lw));
        drawRect(dev, lr, bc);
    } else if (sty == 2) {
        // 双线：两条平行细线
        const float lw = kDoubleW * s, gap = kDoubleGap * s;
        for (int k = 0; k < 2; k++) {
            const float off = (k - 0.5f) * gap;
            const Rect lr = vertical ?
                Rect(Vec2(vr.pos.x + vr.size.x * 0.5f + off - lw * 0.5f, vr.pos.y), Vec2(lw, vr.size.y)) :
                Rect(Vec2(vr.pos.x, vr.pos.y + vr.size.y * 0.5f + off - lw * 0.5f), Vec2(vr.size.x, lw));
            drawRect(dev, lr, bc);
        }
    } else if (sty == 3) {
        // 点状：虚线段
        const float seg = kDotSeg * s, gap = kDotGap * s, lw = kDotThick * s;
        const float len = vertical ? vr.size.y : vr.size.x;
        for (float p = 0; p < len; p += seg + gap) {
            const float dl = (p + seg <= len) ? seg : (len - p);
            const Rect lr = vertical ?
                Rect(Vec2(vr.pos.x + (vr.size.x - lw) * 0.5f, vr.pos.y + p), Vec2(lw, dl)) :
                Rect(Vec2(vr.pos.x + p, vr.pos.y + (vr.size.y - lw) * 0.5f), Vec2(dl, lw));
            drawRect(dev, lr, bc);
        }
    } else {
        // 渐变：名实相符 —— 沿线的长边走 accent → accent2（竖线上下、横线左右）
        const Color c1(c.accent.r, c.accent.g, c.accent.b, kAPillBg / 255.0f * alpha);
        const Color c2(c.accent2.r, c.accent2.g, c.accent2.b, kAPillBg / 255.0f * alpha);
        if (vertical) drawRoundedGradientRect(dev, vr, c1, c2, radius);
        else          drawRoundedGradientRectH(dev, vr, c1, c2, radius);
        drawRoundedBorder(dev, vr, bc, 1.0f * s, radius);
    }
}

bool SplitterSystem::draw(RenderDevice* dev, WindowInstance& win,
                           const SplitterRequest& req, float alpha) {
    if (!dev) return false;
    SplitterState* st = findOrCreate(win, req.id);
    st->frameStamp = frame_;
    st->active = true;
    st->barRect = req.barRect;
    st->vertical = req.vertical;
    st->minPos = req.minPos;
    st->maxPos = req.maxPos;
    st->target = req.target;
    st->dirty = req.dirty;

    // 窗口移动同步：窗口位移 → target（屏幕绝对坐标）同步平移，分割线在
    // 悬浮窗内看起来保持原地（对照 SandboxSystem lastViewPos 同款设计）。
    // 注：不能用条中心检测——条位置本身就是 target 算出的（条=target+窗口
    // 偏移），窗口移动时条不动，检测不到位移；必须用窗口原点。
    // 首帧记录基准；拖拽中不平移（拖拽本身在写值）。
    {
        Vec2 winPos(win.x, win.y);
        if (st->winPosInited && !st->dragging && st->target) {
            float dx = winPos.x - st->lastWinPos.x;
            float dy = winPos.y - st->lastWinPos.y;
            if (st->vertical && dx != 0.0f) *st->target += dx;
            if (!st->vertical && dy != 0.0f) *st->target += dy;
        }
        st->lastWinPos = winPos;
        st->winPosInited = true;
    }

    // 视觉只走 drawSplitterVisual（唯一实现；画板上的「分割线」控件也调它）
    drawSplitterVisual(dev, req.barRect, req.vertical, -1, g_uiCtx.scale, alpha,
                       st->dragging ? 2 : (st->hover ? 1 : 0));

    return st->dragging;
}

SplitterHit SplitterSystem::handlePress(WindowInstance& win, const Vec2& m) {
    SplitterHit result;
    // 热区命中 → 进入拖拽（记录偏移，拖动保持不跳变）+ 吞点击防穿透
    for (int i = (int)items_.size() - 1; i >= 0; i--) {
        SplitterState& st = items_[i];
        if (st.winId != win.id || !st.active) continue;
        if (!st.barRect.contains(m)) continue;
        st.dragging = true;
        float center = st.vertical ?
            (st.barRect.pos.x + st.barRect.size.x * 0.5f) :
            (st.barRect.pos.y + st.barRect.size.y * 0.5f);
        st.dragOff = st.vertical ? (m.x - center) : (m.y - center);
        result.id = st.id.c_str();
        result.consumed = true;
        return result;
    }
    return result;
}

void SplitterSystem::handleDrag(WindowInstance& win, const Vec2& m) {
    for (auto& st : items_) {
        if (st.winId != win.id || !st.active || !st.dragging) continue;
        float pos = st.vertical ? (m.x - st.dragOff) : (m.y - st.dragOff);
        // 拖动范围 clamp（max<=min 视为未配置有效范围，不钳制）
        if (st.maxPos > st.minPos) {
            if (pos < st.minPos) pos = st.minPos;
            if (pos > st.maxPos) pos = st.maxPos;
        }
        if (st.target && *st.target != pos) {
            *st.target = pos;
            if (st.dirty) *st.dirty = true;
        }
    }
}

void SplitterSystem::endDrag() {
    for (auto& st : items_) st.dragging = false;
}

void SplitterSystem::updateHover(WindowInstance& win, const Vec2& m) {
    for (auto& st : items_) {
        if (st.winId != win.id || !st.active) continue;
        st.hover = st.barRect.contains(m);
    }
}

void SplitterSystem::endFrame() {
    // 本帧未续期（frameStamp 停在旧帧）→ 失活（切页/窗口隐藏/tab 切换；
    // 拖拽中失活同时复位 dragging，防止隐藏后残留拖拽态）
    for (auto& st : items_) {
        if (st.frameStamp != frame_) {
            st.active = false;
            st.dragging = false;
            st.hover = false;
        }
    }
    frame_++;
}

void SplitterSystem::removeWindow(int winId) {
    items_.erase(std::remove_if(items_.begin(), items_.end(),
        [winId](const SplitterState& sp) { return sp.winId == winId; }), items_.end());
}

} // namespace ui