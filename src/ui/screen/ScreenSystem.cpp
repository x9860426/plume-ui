// Screen 骨架 · 统一指针路由 + 逐 Area 裁剪渲染 + 分割线交互（P2.1 / P2.2 / P2.3）
//
// 路由顺序：《UI骨架规范》§7.2 —— 自绘悬浮窗层（WindowManager/LayerStack 先判，入口 floatOnTop）
//   → Screen 分割线热区（≥24dp）→ Area 右上角按钮（最大化 / 拆分）→ Area 的 Strip → Space 内容
// 手势（§7.1 阈值单源，见 ScreenTypes.h）：
//   鼠标：按下分割线立即拖；拖线只画虚线预览，松手才落比例；拖到边（≤4% / ≥96%）松手 = 合并；
//         双击分割线 = 收拢（合并 second 侧到 first 侧）。
//   触屏：按在分割线热区先挂起，长按 ≥ kLongPressSec 才起拖；移动超容差取消挂起。
// 捕获（§7.3）：按下命中谁，后续 Move/Up 就送回谁（drag + release 成对）；Cancel 只清捕获不落比例。
// hover：进入 / 离开成对（PointerEnter / PointerLeave）；多指各自独立 track。
#include "Screen.h"
#include "ScreenUndo.h"              // P3.4 布局操作撤销包装（拖比例 / 拆分 / 合并 / 最大化入栈）
#include "../focus/FocusManager.h"   // P3.1 统一焦点管理器：鼠标焦点跟随点击
#include "../Element.h"
#include "../Theme.h"
#include "../win/WinControls.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../win/WindowManager.h"
#include "../win/LayerStack.h"
#include "../../core/Input.h"
#include "../../core/Log.h"
#include "../../render/RenderDevice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace screen {
namespace {

SplitNode* splitById(Screen& scr, int id) {
    for (SplitNode& n : scr.nodes) {
        if (n.area < 0 && n.id == id) return &n;
    }
    return nullptr;
}

bool hitSplit(const Screen& scr, const Vec2& p, int* outId) {
    if (scr.maximized != kAreaNone) return false;      // 单区最大化时分割线隐藏
    for (int i = (int)scr.nodes.size() - 1; i >= 0; --i) {
        const SplitNode& n = scr.nodes[(size_t)i];
        if (n.area >= 0) continue;
        if (n.bar.size.x > 0.0f && n.bar.size.y > 0.0f && n.bar.contains(p)) {
            if (outId) *outId = n.id;
            return true;
        }
    }
    return false;
}

Area* areaAt(Screen& scr, const Vec2& p) {
    for (Area& a : scr.areas) {
        if (a.visible && a.rect.contains(p)) return &a;
    }
    return nullptr;
}

void* areaState(Area& a) { return a.inst ? a.inst->state : a.state; }

// Area 右上角两枚按钮：1 = 最大化 / 还原，2 = 拆分（拆出新区，同类型各占一半）
void areaButtons(const Screen& scr, const Area& a, float scale, Rect* maxR, Rect* splitR) {
    const float sz = toPx(kAreaBtnDp, scale).v;
    const float gap = toPx(kAreaBtnGapDp, scale).v;
    const float mg = toPx(kAreaBtnMarginDp, scale).v;
    Rect m(0, 0, 0, 0), s(0, 0, 0, 0);
    if (scr.maximized != kAreaNone) {
        m = Rect(a.rect.pos.x + a.rect.size.x - mg - sz, a.rect.pos.y + mg, sz, sz);
        if (maxR) *maxR = m;
        if (splitR) *splitR = s;
        return;
    }
    m = Rect(a.rect.pos.x + a.rect.size.x - mg - sz, a.rect.pos.y + mg, sz, sz);
    s = Rect(m.pos.x - gap - sz, m.pos.y, sz, sz);
    if (maxR) *maxR = m;
    if (splitR) *splitR = s;
}

bool hitAreaButton(Screen& scr, const Vec2& p, float scale, Area** outArea, int* outKind) {
    if (scr.maximized != kAreaNone) {
        Area* a = findArea(scr, scr.maximized);
        if (!a) return false;
        Rect m(0, 0, 0, 0), s(0, 0, 0, 0);
        areaButtons(scr, *a, scale, &m, &s);
        if (m.contains(p)) { if (outArea) *outArea = a; if (outKind) *outKind = 1; return true; }
        return false;
    }
    for (int i = (int)scr.areas.size() - 1; i >= 0; --i) {
        Area& a = scr.areas[(size_t)i];
        if (!a.visible) continue;
        Rect m(0, 0, 0, 0), s(0, 0, 0, 0);
        areaButtons(scr, a, scale, &m, &s);
        if (m.contains(p)) { if (outArea) *outArea = &a; if (outKind) *outKind = 1; return true; }
        if (s.contains(p)) { if (outArea) *outArea = &a; if (outKind) *outKind = 2; return true; }
    }
    return false;
}

int trackIndex(Screen& scr, int id, int pointerType) {
    for (int i = 0; i < (int)scr.tracks.size(); ++i) {
        if (scr.tracks[(size_t)i].id == id) {
            scr.tracks[(size_t)i].pointerType = pointerType;   // 已有 track 随最新事件更新类型（鼠标 hover 过再触屏不沿用旧类型）
            return i;
        }
    }
    PointerTrack tr;
    tr.id = id;
    tr.pointerType = pointerType;
    tr.present = false;          // 触摸触点进来时才置 present=true（首帧算 Down）
    scr.tracks.push_back(tr);
    return (int)scr.tracks.size() - 1;
}

void notifyFocus(Area* a, bool focused) {
    if (!a) return;
    if (a->space && a->space->focus) a->space->focus(*a, areaState(*a), focused);
}

void fillLocal(Area& a, PointerEvent& ev) {
    ev.local = Vec2(ev.pos.x - a.content.pos.x, ev.pos.y - a.content.pos.y);
}

// ---- 分割线拖拽（预览 / 结束）----
void startSplitDrag(Screen& scr, PointerTrack& tr, int sid, const Vec2& m) {
    SplitNode* n = splitById(scr, sid);
    if (!n) return;
    tr.captureSplit = sid;
    tr.pendingSplit = -1;
    tr.longPressed = true;
    const float center = (n->dir == DIR_VERTICAL)
        ? n->rect.pos.x + n->rect.size.x * n->ratio
        : n->rect.pos.y + n->rect.size.y * n->ratio;
    tr.grab = ((n->dir == DIR_VERTICAL) ? m.x : m.y) - center;
    scr.dragSplit = sid;
    scr.hoverSplit = sid;
    if (tr.id == 0) scr.dragGrab = tr.grab;
}

void updateSplitPreview(Screen& scr, PointerTrack& tr, const Vec2& m) {
    SplitNode* n = splitById(scr, tr.captureSplit);
    if (!n) { tr.captureSplit = -1; scr.dragSplit = -1; scr.previewSplit = -1; return; }
    const float span = (n->dir == DIR_VERTICAL) ? n->rect.size.x : n->rect.size.y;
    const float base = (n->dir == DIR_VERTICAL) ? n->rect.pos.x : n->rect.pos.y;
    const float cur = (n->dir == DIR_VERTICAL) ? m.x : m.y;
    const float raw = (cur - tr.grab - base) / ((span > 1.0f) ? span : 1.0f);
    scr.previewSplit = n->id;
    const SplitDef* sd = findSplitDef(scr, n->id);
    if (raw < kMergeCollapseRatio) {                 // 拖到第一侧边 → 合并 second
        scr.previewMerge = true;
        scr.previewMergeArea = sd ? sd->secondArea : kAreaNone;
        scr.previewRatio = 0.0f;
    } else if (raw > 1.0f - kMergeCollapseRatio) {   // 拖到第二侧边 → 合并 first
        scr.previewMerge = true;
        scr.previewMergeArea = sd ? sd->firstArea : kAreaNone;
        scr.previewRatio = 1.0f;
    } else {
        scr.previewMerge = false;
        scr.previewMergeArea = kAreaNone;
        scr.previewRatio = raw;
    }
}

void clearPreview(Screen& scr) {
    scr.previewSplit = -1;
    scr.previewMerge = false;
    scr.previewMergeArea = kAreaNone;
}

void finishSplitDrag(Screen& scr, PointerTrack& tr) {
    const int sid = tr.captureSplit;
    tr.captureSplit = -1;
    scr.dragSplit = -1;
    if (scr.previewMerge && scr.previewMergeArea != kAreaNone) {
        const AreaId absorb = scr.previewMergeArea;
        clearPreview(scr);
        if (undoMerge(scr, absorb)) {
            scr.layoutDirty = true;
            UI_LOG_INFO("[screen] drag-to-edge merge: area %d absorbed (split %d removed)", absorb, sid);
        }
        return;
    }
    if (scr.previewSplit >= 0) {
        const float r = scr.previewRatio;
        clearPreview(scr);
        if (undoSetSplitRatio(scr, sid, r)) {
            scr.layoutDirty = true;
            if (const SplitNode* n = findSplit(scr, sid)) {
                UI_LOG_INFO("[screen] split %d ratio=%.3f", sid, n->ratio);
            }
        }
    } else {
        clearPreview(scr);
    }
}

// ---- hover：Enter / Move / Leave 成对 ----
void hoverPointer(Screen& scr, PointerEvent& ev, float scale) {
    int hs = -1;
    scr.hoverSplit = hitSplit(scr, ev.pos, &hs) ? hs : -1;
    Area* a = areaAt(scr, ev.pos);
    const int newId = a ? a->id : kAreaNone;
    if (newId == scr.hoverArea) {
        if (a) {
            ev.areaId = a->id;
            ev.phase = PointerMove;
            fillLocal(*a, ev);
            if (a->space && a->space->hover) a->space->hover(*a, areaState(*a), ev);
        }
        return;
    }
    if (scr.hoverArea != kAreaNone) {                 // 离开旧的（成对 Leave）
        if (Area* old = findArea(scr, scr.hoverArea)) {
            PointerEvent lv = ev;
            lv.areaId = old->id;
            lv.phase = PointerLeave;
            fillLocal(*old, lv);
            if (old->space && old->space->hover) old->space->hover(*old, areaState(*old), lv);
        }
    }
    scr.hoverArea = newId;
    if (a) {                                          // 进入新的（成对 Enter）
        ev.areaId = a->id;
        ev.phase = PointerEnter;
        fillLocal(*a, ev);
        if (a->space && a->space->hover) a->space->hover(*a, areaState(*a), ev);
    }
    (void)scale;
}

bool processDown(Screen& scr, PointerTrack& tr, PointerEvent& ev, float scale) {
    const Vec2 m = ev.pos;
    tr.down = true;
    tr.downPos = m;
    tr.pos = m;
    tr.downTime = scr.timeSec;
    tr.longPressed = false;
    tr.pendingSplit = -1;
    const bool touch = (tr.pointerType == 1);

    // (1) Area 右上角按钮：最大化 / 还原、拆分（拆出新区）
    Area* ba = nullptr;
    int bk = 0;
    if (hitAreaButton(scr, m, scale, &ba, &bk) && ba) {
        if (bk == 1) {
            undoMaximize(scr, ba->id);
            UI_LOG_INFO("[screen] button maximize toggle: area %d maximized=%d", ba->id, scr.maximized);
        } else if (bk == 2) {
            const std::string type = ba->spaceType;
            const AreaId nid = undoSplit(scr, ba->id, DIR_VERTICAL, 0.5f, type.c_str());
            if (nid != kAreaNone) scr.layoutDirty = true;
            UI_LOG_INFO("[screen] button split: area %d -> created area %d (%s)", ba->id, nid, type.c_str());
        }
        return true;
    }

    // (2) 分割线热区（≥24dp）
    int sid = -1;
    if (hitSplit(scr, m, &sid)) {
        const float slop = toPx(kGestureSlopDp, scale).v;
        if (!touch && tr.lastSplit == sid && (scr.timeSec - tr.lastSplitTime) <= kDoubleClickSec &&
            std::fabs(m.x - tr.lastSplitPos.x) <= slop && std::fabs(m.y - tr.lastSplitPos.y) <= slop) {
            const SplitDef* sd = findSplitDef(scr, sid);     // 双击线收拢 = 合并 second 侧
            if (sd) {
                const AreaId second = sd->secondArea;
                tr.lastSplit = -1;
                tr.captureSplit = -1;
                scr.dragSplit = -1;
                clearPreview(scr);
                if (undoMerge(scr, second)) scr.layoutDirty = true;
                UI_LOG_INFO("[screen] double-click split %d collapse -> merge area %d", sid, second);
            }
            return true;
        }
        if (touch) { tr.pendingSplit = sid; return true; }    // 触屏：等长按才起拖
        tr.lastSplit = sid;
        tr.lastSplitTime = scr.timeSec;
        tr.lastSplitPos = m;
        startSplitDrag(scr, tr, sid, m);
        updateSplitPreview(scr, tr, m);
        return true;
    }

    // (3) Area：点击归宿主 Area（键盘焦点链先归位），捕获 drag/release
    Area* a = areaAt(scr, m);
    if (!a) return false;
    if (scr.focusArea != a->id) {
        if (Area* old = findArea(scr, scr.focusArea)) notifyFocus(old, false);
        scr.focusArea = a->id;
        notifyFocus(a, true);
    }
    tr.captureArea = a->id;
    if (tr.id == 0) scr.captureArea = a->id;
    ev.areaId = a->id;
    ev.phase = PointerDown;
    fillLocal(*a, ev);
    ev.areaId = a->id;
    if (a->space && a->space->click) a->space->click(*a, areaState(*a), ev);
    focus::focusAtPointer(scr.myHostId, *a, m);   // P3.1：点中可聚焦控件 → 焦点跟随点击
    return true;
}

bool processMove(Screen& scr, PointerTrack& tr, PointerEvent& ev, float scale) {
    const Vec2 m = ev.pos;
    tr.pos = m;
    if (tr.captureSplit >= 0) { updateSplitPreview(scr, tr, m); return true; }
    if (tr.pointerType == 1 && tr.pendingSplit >= 0 && !tr.longPressed) {
        const float slop = toPx(kGestureSlopDp, scale).v;
        if (std::fabs(m.x - tr.downPos.x) > slop || std::fabs(m.y - tr.downPos.y) > slop) tr.pendingSplit = -1;
        return true;
    }
    if (tr.down && tr.captureArea != kAreaNone) {
        if (Area* a = findArea(scr, tr.captureArea)) {
            ev.areaId = a->id;
            ev.phase = PointerMove;
            fillLocal(*a, ev);
            if (a->space && a->space->drag) a->space->drag(*a, areaState(*a), ev);
        }
        return true;
    }
    if (!tr.down) hoverPointer(scr, ev, scale);
    return false;
}

bool processUp(Screen& scr, PointerTrack& tr, PointerEvent& ev, float scale) {
    (void)scale;
    const Vec2 m = ev.pos;
    tr.pos = m;
    tr.down = false;
    if (tr.captureSplit >= 0) { finishSplitDrag(scr, tr); tr.longPressed = false; return true; }
    if (tr.pendingSplit >= 0) { tr.pendingSplit = -1; tr.longPressed = false; return true; }
    if (tr.captureArea != kAreaNone) {
        if (Area* a = findArea(scr, tr.captureArea)) {
            ev.areaId = a->id;
            ev.phase = PointerUp;
            fillLocal(*a, ev);
            if (a->space && a->space->release) a->space->release(*a, areaState(*a), ev);
        }
        tr.captureArea = kAreaNone;
        if (tr.id == 0) scr.captureArea = kAreaNone;
        tr.longPressed = false;
        return true;
    }
    tr.longPressed = false;
    return false;
}

bool processCancel(Screen& scr, PointerTrack& tr, PointerEvent& ev, float scale) {
    (void)ev; (void)scale;
    tr.down = false;
    tr.pendingSplit = -1;
    tr.longPressed = false;
    if (tr.captureSplit >= 0) { tr.captureSplit = -1; scr.dragSplit = -1; clearPreview(scr); }
    if (tr.captureArea != kAreaNone) {
        tr.captureArea = kAreaNone;
        if (tr.id == 0) scr.captureArea = kAreaNone;
    }
    return true;
}

// ---- 绘制辅助 ----
void drawDashedLine(RenderDevice* dev, bool vertical, float pos, float from, float to, float thick, const Color& c, float scale) {
    const float dash = toPx(kPreviewDashDp, scale).v;
    const float gap = toPx(kPreviewGapDp, scale).v;
    const float step = std::max(2.0f, dash + gap);
    for (float t = from; t < to; t += step) {
        const float e = std::min(to, t + dash);
        if (vertical) drawRect(dev, Rect(pos - thick * 0.5f, t, thick, e - t), c);
        else drawRect(dev, Rect(t, pos - thick * 0.5f, e - t, thick), c);
    }
}

void drawDashedRect(RenderDevice* dev, const Rect& r, float thick, const Color& c, float scale) {
    const float dash = toPx(kPreviewDashDp, scale).v;
    const float gap = toPx(kPreviewGapDp, scale).v;
    const float step = std::max(2.0f, dash + gap);
    for (float x = r.pos.x; x < r.pos.x + r.size.x; x += step) {
        const float e = std::min(r.pos.x + r.size.x, x + dash);
        drawRect(dev, Rect(x, r.pos.y, e - x, thick), c);
        drawRect(dev, Rect(x, r.pos.y + r.size.y - thick, e - x, thick), c);
    }
    for (float y = r.pos.y; y < r.pos.y + r.size.y; y += step) {
        const float e = std::min(r.pos.y + r.size.y, y + dash);
        drawRect(dev, Rect(r.pos.x, y, thick, e - y), c);
        drawRect(dev, Rect(r.pos.x + r.size.x - thick, y, thick, e - y), c);
    }
}

void drawStrips(RenderDevice* dev, const Area& a, float scale, const ThemeColors& tc) {
    for (const StripDef& s : a.strips) {
        if (!s.visible || s.size <= 0.0f) continue;
        const Rect r = screenStripRect(a, s, scale);
        drawRect(dev, r, surfaceAlt(tc));
        if (!s.title.empty()) {
            const float pad = toPx(kStripPadDp, scale).v;
            const Rect tr(r.pos.x + pad, r.pos.y, std::max(0.0f, r.size.x - pad * 2.0f), r.size.y);
            wctl::drawTextScaled(dev, g_uiCtx.font, s.title.c_str(), tr, tc.title, kStripTitlePx, 0);
        }
    }
}

void drawAreaButtons(RenderDevice* dev, const Screen& scr, const Area& a, const ThemeColors& tc, float scale) {
    Rect m(0, 0, 0, 0), s(0, 0, 0, 0);
    areaButtons(scr, a, scale, &m, &s);
    const float th = std::max(1.0f, toPx(Dp{ 1.4f }, scale).v);
    auto drawBtnBg = [&](const Rect& r) {
        drawRoundedRect(dev, r, Color(tc.bg2.r, tc.bg2.g, tc.bg2.b, 0.62f), toPx(Dp{ 5.0f }, scale).v);
        drawRoundedBorder(dev, r, Color(tc.text.r, tc.text.g, tc.text.b, 0.22f), 1.0f, toPx(Dp{ 5.0f }, scale).v);
    };
    // [最大化 / 还原]：两个叠放小方框（最大化 = 单框；还原 = 双框）
    drawBtnBg(m);
    const float inset = m.size.x * 0.26f;
    const Color ic(tc.text.r, tc.text.g, tc.text.b, 0.90f);
    drawBorder(dev, Rect(m.pos.x + inset, m.pos.y + inset * 0.7f, m.size.x - inset * 1.7f, m.size.y - inset * 1.4f), ic, th);
    if (scr.maximized != kAreaNone) drawBorder(dev, Rect(m.pos.x + inset * 1.5f, m.pos.y + inset * 1.2f, m.size.x - inset * 1.7f, m.size.y - inset * 1.4f), ic, th);
    // [拆分]：方框中间一条竖线（仅非最大化时显示）
    if (scr.maximized == kAreaNone) {
        drawBtnBg(s);
        drawBorder(dev, Rect(s.pos.x + inset, s.pos.y + inset, s.size.x - inset * 2.0f, s.size.y - inset * 2.0f), ic, th);
        const float cx = s.pos.x + s.size.x * 0.5f;
        drawRect(dev, Rect(cx - th * 0.5f, s.pos.y + inset, th, s.size.y - inset * 2.0f), ic);
    }
}

} // namespace

Rect screenStripRect(const Area& a, const StripDef& s, float scale) {
    const float th = toPx(Dp{ s.size }, scale).v;
    const Rect& r = a.rect;
    switch (s.align) {
        case 0: return Rect(r.pos.x, r.pos.y, r.size.x, th);
        case 1: return Rect(r.pos.x, r.pos.y + r.size.y - th, r.size.x, th);
        case 2: return Rect(r.pos.x, r.pos.y, th, r.size.y);
        case 3: return Rect(r.pos.x + r.size.x - th, r.pos.y, th, r.size.y);
        default: return Rect(r.pos.x, r.pos.y, r.size.x, th);
    }
}

void screenTick(Screen& scr, float dt) {
    if (!(dt > 0.0f)) return;
    if (dt > 0.1f) dt = 0.1f;
    scr.timeSec += dt;
    // 触屏长按：按在分割线热区不动 ≥ kLongPressSec → 起拖（鼠标不需要长按）
    const float slop = toPx(kGestureSlopDp, scr.scale).v;
    for (int i = 0; i < (int)scr.tracks.size(); ++i) {
        PointerTrack& tr = scr.tracks[(size_t)i];
        if (!tr.down || tr.longPressed || tr.captureSplit >= 0 || tr.pendingSplit < 0) continue;
        if (std::fabs(tr.pos.x - tr.downPos.x) > slop || std::fabs(tr.pos.y - tr.downPos.y) > slop) { tr.pendingSplit = -1; continue; }
        if (scr.timeSec - tr.downTime >= kLongPressSec) {
            const int sid = tr.pendingSplit;
            startSplitDrag(scr, tr, sid, tr.pos);
            updateSplitPreview(scr, tr, tr.pos);
            UI_LOG_INFO("[screen] long-press split %d armed after %.2fs (touch drag)", sid, scr.timeSec - tr.downTime);
        }
    }
}

bool screenPointerEvent(Screen& scr, PointerEvent ev, float scale, float dt) {
    scr.scale = (scale > 0.0001f) ? scale : 1.0f;
    for (Area& a : scr.areas) a.scale = scr.scale;
    if (dt > 0.0f) screenTick(scr, dt);
    ev.time = scr.timeSec;
    if (scr.bounds.size.x <= 0.0f || scr.bounds.size.y <= 0.0f) return false;
    if (ev.scroll != 0.0f) {                         // 滚轮：命中 Area 的 Space
        Area* a = areaAt(scr, ev.pos);
        if (!a) return false;
        ev.areaId = a->id;
        ev.phase = PointerMove;
        fillLocal(*a, ev);
        if (a->space && a->space->wheel) return a->space->wheel(*a, areaState(*a), ev);
        return false;
    }
    const int ti = trackIndex(scr, ev.id, ev.pointerType);
    switch (ev.phase) {
        case PointerDown:   return processDown(scr, scr.tracks[(size_t)ti], ev, scr.scale);
        case PointerMove:   return processMove(scr, scr.tracks[(size_t)ti], ev, scr.scale);
        case PointerUp:     return processUp(scr, scr.tracks[(size_t)ti], ev, scr.scale);
        case PointerCancel: return processCancel(scr, scr.tracks[(size_t)ti], ev, scr.scale);
        default: return false;
    }
}

bool screenUpdate(Screen& scr, Input& in, float scale, float dt,
                  const Vec2* touchPos, const unsigned long long* touchIds, int touchCount) {
    scr.scale = (scale > 0.0001f) ? scale : 1.0f;
    for (Area& a : scr.areas) a.scale = scr.scale;
    if (dt > 0.0f) screenTick(scr, dt);
    if (scr.bounds.size.x <= 0.0f || scr.bounds.size.y <= 0.0f) return false;

    const Vec2 m = in.mouse();
    const bool hasTouch = (touchCount > 0 && touchPos && touchIds);
    // 入口先判悬浮窗（层序：悬浮窗层在内容层之上）：按下已被悬浮窗消费 / 指针命中悬浮窗 → 底层 Screen 不接
    const bool floatOnTop = g_winMgr.consumedThisFrame() || (g_layerStack.hitTest(m) != nullptr);
    const bool wheelTaken = g_winMgr.wheelConsumed();

    // 1) 鼠标 / 平台合成主指针（id = 0）
    //    防双派发：触点表非空时本帧由真实触点（id = touchId+1）主导，跳过 id=0 的合成鼠标指针
    //    （平台会把首触点折算成 MouseMove+MouseDown，若两路都派 → 一次触摸两次 click/双倍位移/两条 pendingSplit）
    if (floatOnTop || hasTouch) {
        if (scr.hoverArea != kAreaNone || scr.hoverSplit >= 0) {
            PointerEvent lv;
            lv.id = 0;
            lv.pos = Vec2(-1.0e6f, -1.0e6f);
            lv.phase = PointerMove;
            lv.host = scr.myHostId;
            hoverPointer(scr, lv, scr.scale);
        }
    } else {
        PointerEvent ev;
        ev.id = 0;
        ev.button = 0;
        ev.pointerType = in.lastPointerWasTouch() ? 1 : 0;
        ev.fingerCount = 1;
        ev.host = scr.myHostId;
        ev.pos = m;
        if (in.mousePressed(0)) { ev.phase = PointerDown; screenPointerEvent(scr, ev, scr.scale, 0.0f); }
        else if (in.mouseReleased(0)) { ev.phase = PointerUp; screenPointerEvent(scr, ev, scr.scale, 0.0f); }
        else if (in.mouseDown(0)) { ev.phase = PointerMove; screenPointerEvent(scr, ev, scr.scale, 0.0f); }
        else { ev.phase = PointerMove; screenPointerEvent(scr, ev, scr.scale, 0.0f); }
        if (!wheelTaken && in.wheelDelta() != 0.0f) {
            PointerEvent wv = ev;
            wv.scroll = in.wheelDelta();
            screenPointerEvent(scr, wv, scr.scale, 0.0f);
        }
    }
    // 2) 触摸触点表（多指并发：每根触点独立 PointerEvent，按 id 跟踪 Down/Move/Up，捕获互不干扰）
    if (hasTouch && !floatOnTop) {
        for (int i = 0; i < touchCount; ++i) {
            const int pid = (int)touchIds[i] + 1;   // 触点 id 偏移：避开鼠标 id 0
            const int ti = trackIndex(scr, pid, 1);
            const bool fresh = !scr.tracks[(size_t)ti].present;
            scr.tracks[(size_t)ti].present = true;
            PointerEvent ev;
            ev.id = pid;
            ev.pos = touchPos[i];
            ev.phase = fresh ? PointerDown : PointerMove;
            ev.pointerType = 1;
            ev.fingerCount = touchCount;
            ev.host = scr.myHostId;
            screenPointerEvent(scr, ev, scr.scale, 0.0f);
        }
        for (int ti = 0; ti < (int)scr.tracks.size(); ++ti) {
            PointerTrack& tr = scr.tracks[(size_t)ti];
            if (tr.pointerType != 1 || !tr.present) continue;
            bool still = false;
            for (int i = 0; i < touchCount; ++i) {
                if ((int)touchIds[i] + 1 == tr.id) { still = true; break; }
            }
            if (still) continue;
            tr.present = false;
            PointerEvent ev;
            ev.id = tr.id;
            ev.pos = tr.pos;
            ev.phase = PointerUp;
            ev.pointerType = 1;
            ev.host = scr.myHostId;
            screenPointerEvent(scr, ev, scr.scale, 0.0f);
        }
    }
    return scr.layoutDirty;
}

void screenRender(Screen& scr, RenderDevice* dev, float scale) {
    if (!dev) return;
    // 渲染期护栏 RAII：期间任何布局修改 API 都会报 [VIOLATION][SCREEN_MUTATE_IN_RENDER] 并拒绝
    struct RenderPhaseGuard {
        RenderPhaseGuard() { screenSetRendering(true); }
        ~RenderPhaseGuard() { screenSetRendering(false); }
    } phaseGuard;
    scr.scale = (scale > 0.0001f) ? scale : 1.0f;
    scr.drawCount++;
    const ThemeColors& tc = currentColors();

    for (Area& a : scr.areas) {
        if (!a.visible) continue;
        a.scale = scr.scale;
        const int x = (int)std::lround(a.rect.pos.x);
        const int y = (int)std::lround(a.rect.pos.y);
        const int w = (int)std::lround(a.rect.size.x);
        const int h = (int)std::lround(a.rect.size.y);
        if (w <= 0 || h <= 0) continue;
        dev->setScissorRect(x, y, w, h);        // 系统逐 Area 裁剪：Space 内不写裁剪
        drawRect(dev, a.rect, tc.bg1);
        drawStrips(dev, a, scr.scale, tc);
        if (a.space && a.space->render) {
            a.space->render(a, areaState(a), dev);
        } else {
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"空区域（未注册 Space）", a.content, tc.text, kEmptyTextPx, 1);
        }

        drawAreaButtons(dev, scr, a, tc, scr.scale);
    }
    dev->resetScissorRect();

    // 分割线（编辑态）：真实线 + 中间抓手
    if (scr.maximized == kAreaNone) {
        const Color base = tc.text;
        const Color accent = tc.accent;
        for (const SplitNode& n : scr.nodes) {
            if (n.area >= 0) continue;
            const bool hot = (n.id == scr.hoverSplit || n.id == scr.dragSplit);
            const bool previewing = (n.id == scr.previewSplit);
            if (previewing) continue;               // 预览时真实线让位给虚线预览
            const float t = toPx(hot ? kSplitHotLineDp : kSplitLineDp, scr.scale).v;
            const Color lc(base.r, base.g, base.b, hot ? 0.80f : 0.22f);
            const float grabW = toPx(kSplitGrabWDp, scr.scale).v;
            const float grabL = toPx(kSplitGrabLDp, scr.scale).v;
            if (n.dir == DIR_VERTICAL) {
                const float cx = n.rect.pos.x + n.rect.size.x * n.ratio;
                drawRect(dev, Rect(cx - t * 0.5f, n.rect.pos.y, t, n.rect.size.y), lc);
                const float cy = n.rect.pos.y + n.rect.size.y * 0.5f;
                drawRoundedRect(dev, Rect(cx - grabW * 0.5f, cy - grabL * 0.5f, grabW, grabL),
                                Color(accent.r, accent.g, accent.b, hot ? 0.90f : 0.45f), grabW * 0.5f);
            } else {
                const float cy = n.rect.pos.y + n.rect.size.y * n.ratio;
                drawRect(dev, Rect(n.rect.pos.x, cy - t * 0.5f, n.rect.size.x, t), lc);
                const float cx = n.rect.pos.x + n.rect.size.x * 0.5f;
                drawRoundedRect(dev, Rect(cx - grabL * 0.5f, cy - grabW * 0.5f, grabL, grabW),
                                Color(accent.r, accent.g, accent.b, hot ? 0.90f : 0.45f), grabW * 0.5f);
            }
        }
        // 拖线预览：虚线 + 合并预览（虚线框住将被吸收的 Area + 提示文字）
        if (scr.previewSplit >= 0) {
            if (const SplitNode* n = findSplit(scr, scr.previewSplit)) {
                const float lw = toPx(kPreviewLineDp, scr.scale).v;
                const Color pc = accent;
                if (scr.previewMerge) {
                    const Color mc = tc.danger;
                    if (const Area* ma = findArea(scr, scr.previewMergeArea)) {
                        drawDashedRect(dev, ma->rect, lw, Color(mc.r, mc.g, mc.b, 0.95f), scr.scale);
                        const Rect hint(ma->rect.pos.x + 12.0f, ma->rect.pos.y + ma->rect.size.y * 0.5f - 12.0f,
                                        std::max(0.0f, ma->rect.size.x - 24.0f), 24.0f);
                        wctl::drawTextScaled(dev, g_uiCtx.font, u8"松开合并", hint, mc, kMergeHintPx, 1);
                    }
                    if (n->dir == DIR_VERTICAL) {
                        const float px = n->rect.pos.x + n->rect.size.x * scr.previewRatio;
                        drawDashedLine(dev, true, px, n->rect.pos.y, n->rect.pos.y + n->rect.size.y, lw, Color(mc.r, mc.g, mc.b, 0.95f), scr.scale);
                    } else {
                        const float py = n->rect.pos.y + n->rect.size.y * scr.previewRatio;
                        drawDashedLine(dev, false, py, n->rect.pos.x, n->rect.pos.x + n->rect.size.x, lw, Color(mc.r, mc.g, mc.b, 0.95f), scr.scale);
                    }
                } else if (n->dir == DIR_VERTICAL) {
                    const float px = n->rect.pos.x + n->rect.size.x * scr.previewRatio;
                    drawDashedLine(dev, true, px, n->rect.pos.y, n->rect.pos.y + n->rect.size.y, lw, Color(pc.r, pc.g, pc.b, 0.95f), scr.scale);
                } else {
                    const float py = n->rect.pos.y + n->rect.size.y * scr.previewRatio;
                    drawDashedLine(dev, false, py, n->rect.pos.x, n->rect.pos.x + n->rect.size.x, lw, Color(pc.r, pc.g, pc.b, 0.95f), scr.scale);
                }
                if (!scr.previewMerge) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "%.0f%%", scr.previewRatio * 100.0f);
                    const float px = (n->dir == DIR_VERTICAL) ? n->rect.pos.x + n->rect.size.x * scr.previewRatio
                                                               : n->rect.pos.x + n->rect.size.x * 0.5f;
                    const float py = (n->dir == DIR_VERTICAL) ? n->rect.pos.y + n->rect.size.y * 0.5f - 24.0f
                                                               : n->rect.pos.y + n->rect.size.y * scr.previewRatio - 24.0f;
                    wctl::drawTextScaled(dev, g_uiCtx.font, buf, Rect(px - 40.0f, py, 80.0f, 22.0f), tc.title, kMergeHintPx, 1);
                }
            }
        }
    }
}

void screenCollectText(Screen& scr, std::string& out) {
    for (Area& a : scr.areas) {
        for (const StripDef& s : a.strips) {
            if (!s.title.empty()) { out += s.title; out += " "; }
        }
        if (a.space && a.space->collectText) a.space->collectText(a, areaState(a), out);
    }
    out += u8"松开合并 拆分 最大化 还原 ";
}

} // namespace screen
} // namespace ui