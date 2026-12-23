// Screen 骨架 · 统一指针路由 + 逐 Area 裁剪渲染 + 分割线交互（P2.1 / P2.2 / P2.3）
//
// 路由顺序：《UI骨架规范》§7.2 —— 自绘悬浮窗层（WindowManager/LayerStack 先判，入口 floatOnTop）
//   → Screen 分割线热区（≥24dp）→ Area 的 Strip → Space 内容
//   （Area 右上角最大化/拆分按钮已按用户要求删除，不参与路由/绘制）
// 手势（§7.1 阈值单源，见 ScreenTypes.h）：
//   鼠标：按下分割线立即拖；拖线只画虚线预览，松手才落比例；拖到边（≤4% / ≥96%）松手 = 合并；
//         双击分割线 = 收拢（合并 second 侧到 first 侧）。
//   触屏：与鼠标同口径——按在分割线热区即刻起拖（不再等长按）；拖动实时预览，松手落比例。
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
#include "../win/SplitterSystem.h"   // 分割线视觉唯一实现（drawSplitterVisual）：Screen 分割线调用系统，不自画
#include "../win/CtxMenu.h"          // 通用上下文菜单（全项目唯一菜单实现）：分割线右键菜单转发
#include "../win/WindowConfig.h"     // screen_menu 配置表索引（FindWindowConfigIndex）
#include "../FloatText.h"            // 悬浮式文本（屏幕高度 25% 线提示）：选区域态进入时给一句提示
#include "../win/WindowInstance.h"   // screenMenu 处理器签名（WindowInstance）
#include "../../core/Input.h"
#include "../../core/Log.h"
#include "../../render/RenderDevice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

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

    // (1) 分割线热区（≥24dp）（Area 右上角最大化/拆分两按钮已按用户要求删除）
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
        // 触屏与鼠标同口径：按在分割线热区即刻起拖（不等长按；拖动实时预览，松手才落布局）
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

// ---- 分割线操作菜单（系统派发；菜单项选中即直接触发，无预览态；页面零代码）----
bool isSplitOp(int op) { return op == kScreenOpSplitVertical || op == kScreenOpSplitHorizontal; }
bool isMergeOp(int op) { return op == kScreenOpMergeSecond || op == kScreenOpMergeFirst; }

// 分割线新模式：右键落在屏幕外缘留白带（单区域时即四周边缘）→ 返回命中的 Area（「新建分割」目标）
Area* edgeAreaAt(Screen& scr, const Vec2& m) {
    const Rect& b = scr.bounds;
    if (m.x < b.pos.x || m.y < b.pos.y || m.x > b.pos.x + b.size.x || m.y > b.pos.y + b.size.y) return nullptr;
    const float band = toPx(kEdgeNewSplitDp, scr.scale).v;
    const bool inBand = (m.x - b.pos.x <= band) || (b.pos.x + b.size.x - m.x <= band) ||
                        (m.y - b.pos.y <= band) || (b.pos.y + b.size.y - m.y <= band);
    if (!inBand) return nullptr;
    return areaAt(scr, m);
}

// ---- 分割选区域态（垂直/水平分割 选中后进入）：取消按钮矩形 / 清态 / 高亮与取消按钮绘制（系统派发；页面零代码）----
// 触屏取消按钮：屏幕底部中间圆圈 ×（仅触屏模式绘制；光标模式右键取消）
Rect splitPlaceCloseRect(const Screen& scr) {
    const float d = toPx(kPlaceCloseDp, scr.scale).v;
    const float pad = toPx(kPlaceCancelBottomDp, scr.scale).v;
    return Rect(Vec2(scr.bounds.pos.x + (scr.bounds.size.x - d) * 0.5f,
                     scr.bounds.pos.y + scr.bounds.size.y - pad - d), Vec2(d, d));
}

void clearSplitPlace(Screen& scr) {
    scr.placeOp = kScreenOpNone;
    scr.placeArea = kAreaNone;
    scr.placeTouch = false;
    scr.placeBlock = false;
    scr.placeTouchMode = false;
}

// 选区域态绘制（screenRender 末尾调）：指针所在区域 accent 高亮；触屏模式再画底部中间圆圈 × 取消按钮（光标模式右键取消，不画）
void drawSplitPlace(const Screen& scr, RenderDevice* dev) {
    if (scr.placeOp == 0 || !dev) return;
    const ThemeColors& tc = currentColors();
    const float s = scr.scale;
    if (scr.placeArea != kAreaNone) {
        const Area* a = findArea(scr, scr.placeArea);
        if (a) {
            const Rect pr = screenPanelRect(*a, s);
            drawRoundedRect(dev, pr, Color(tc.accent.r, tc.accent.g, tc.accent.b, kPlaceAreaAlpha), toPx(kAreaRadiusDp, s).v);
            drawBorder(dev, pr, Color(tc.accent.r, tc.accent.g, tc.accent.b, kPlaceEdgeAlpha), toPx(kPlaceBorderDp, s).v);
        }
    }
    if (!scr.placeTouchMode) return;
    // 取消按钮：系统主题色实心圆 + 圆心 ×（无线框、不用蓝色）；先画系统阴影（Element::drawShadow，圆角=半径 → 圆形 SDF 阴影）托出轮廓
    const Rect cb = splitPlaceCloseRect(scr);
    const float d = cb.size.x;
    const float rad = d * 0.5f;
    const float blurPx = g_uiCtx.shadowBlur() * 2.0f * s;       // 系统阴影模糊（UiContext 单源）
    const Color shCol = uiShadowColor(g_uiCtx.shadowAlpha() * 2.0f);   // 系统阴影色（UiContext shadowAlpha 单源）
    drawShadow(dev, cb, blurPx, 2.0f * s, shCol, rad);
    drawRoundedRect(dev, cb, surfaceAlt(tc), rad);
    // 按钮轮廓：线宽走系统单源 g_uiCtx.borderWidth()（thicknessUser × scale），颜色用主题中性色（不用蓝/accent）
    drawRoundedBorder(dev, cb, Color(tc.title.r, tc.title.g, tc.title.b, 0.45f), g_uiCtx.borderWidth(), rad);
    const float cw = kPlaceCrossW * s;
    drawLine(dev, cb.pos.x + d * 0.30f, cb.pos.y + d * 0.30f, cb.pos.x + d * 0.70f, cb.pos.y + d * 0.70f, cw, tc.title);
    drawLine(dev, cb.pos.x + d * 0.70f, cb.pos.y + d * 0.30f, cb.pos.x + d * 0.30f, cb.pos.y + d * 0.70f, cw, tc.title);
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

// 分割线新模式：Area 面板矩形（四边内缩 kAreaGapDp；面板间露出白底 gap；渲染/裁剪用同一口径）
Rect screenPanelRect(const Area& a, float scale) {
    const float g = toPx(kAreaGapDp, scale).v;
    Rect r = a.rect;
    r.pos.x += g;
    r.pos.y += g;
    r.size.x = std::max(0.0f, r.size.x - g * 2.0f);
    r.size.y = std::max(0.0f, r.size.y - g * 2.0f);
    return r;
}

void screenTick(Screen& scr, float dt) {
    if (!(dt > 0.0f)) return;
    if (dt > 0.1f) dt = 0.1f;
    scr.timeSec += dt;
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

// ============================================================
// 分割线操作菜单（系统派发；ScreenMenuOp）
//   光标停在分割线上右键 → 弹通用 ctxmenu 窗 "screen_menu"（5 项）；
//   外缘留白右键 → "screen_edge_menu"（2 项：垂直/水平分割）。
//   合并 / 互换：选中即直接触发；
//   垂直/水平分割：选中进入「分割选区域态」——移动/按住高亮指针所在区域，点击/抬指直接对半 50% 拆该区；
//     取消 = 触屏模式按住屏幕底部中间绘制的圆圈 × 按钮；光标模式 = 鼠标右键（不画按钮）。
// ============================================================

void screenPlaceCancel(Screen& scr) { clearSplitPlace(scr); }

void screenMenuPick(int op) {
    Screen* scr = screenMenuTargetScreen();
    const int sid = screenMenuTargetSplit();
    screenMenuSetTarget(nullptr, -1, kAreaNone);
    if (!scr) return;
    if (isSplitOp(op)) {
        // 选区域态：进入后指针/触点经过哪个区域就高亮哪个，点击/抬指直接对半 50% 拆该区
        const bool keepTouchMode = scr->placeTouchMode || scr->touchDevice;   // 触屏标记跨进入保留（菜单是触摸点出来的/触屏设备）
        clearSplitPlace(*scr);
        scr->placeOp = op;
        scr->placeArea = kAreaNone;
        scr->placeTouch = false;
        scr->placeBlock = true;                          // 等菜单那一下松开后再接输入
        scr->placeTouchMode = keepTouchMode;
        // 提示（系统悬浮式文本，默认参数：25% 线起、上移 20%、3 秒走完、字号 20）：告诉用户点区域分割 / 怎么取消
        floatText(scr->placeTouchMode ? u8"点一个区域直接对半分割（底部 × 取消）"
                                      : u8"点一个区域直接对半分割（右键取消）");
        UI_LOG_INFO("[screen] menu split pick-area: op=%d mode=%s (click/tap an area to split 50%%; touch=bottom circle-x cancel, mouse=right-click cancel)",
                    op, scr->placeTouchMode ? "touch" : "mouse");
        return;
    }
    if (!findSplitDef(*scr, sid)) return;
    if (isMergeOp(op)) {
        // 直接触发：只并线两侧贴线的两个区域（不是整侧子树）
        if (undoMergeSide(*scr, sid, op == kScreenOpMergeSecond)) {
            scr->layoutDirty = true;
            UI_LOG_INFO("[screen] menu merge pair (direct): split=%d absorb=%s ok",
                        sid, op == kScreenOpMergeSecond ? "second" : "first");
        }
        return;
    }
    if (op == kScreenOpSwap) {
        if (undoSwapSplitSides(*scr, sid)) {
            scr->layoutDirty = true;
            UI_LOG_INFO("[screen] menu swap (direct): split=%d ok", sid);
        }
    }
}

void screenMenuOpen(Screen& scr, int splitId, const Vec2& at) {
    const SplitDef* sd = findSplitDef(scr, splitId);
    if (!sd) return;
    const int ci = FindWindowConfigIndex("screen_menu");
    const WindowConfig* cfg = FindWindowConfigByIndex(ci);
    if (ci < 0 || !cfg) return;
    // 同刻只留一枚上下文菜单（ctxmenu 进程唯一一份项表：先收掉可能开着的菜单窗）
    if (WindowInstance* old = g_layerStack.findWindowByConfig("screen_menu")) g_layerStack.closeWindow(old->id);
    if (WindowInstance* old = g_layerStack.findWindowByConfig("screen_edge_menu")) g_layerStack.closeWindow(old->id);
    if (WindowInstance* old = g_layerStack.findWindowByConfig("page_menu")) g_layerStack.closeWindow(old->id);

    const bool vertical = (sd->dir == DIR_VERTICAL);
    std::vector<ctxmenu::Item> items;
    items.push_back({ u8"垂直分割", kScreenOpSplitVertical, true, false });
    items.push_back({ u8"水平分割", kScreenOpSplitHorizontal, true, false });
    items.push_back({ vertical ? u8"向右合并" : u8"向下合并", kScreenOpMergeSecond, true, true });
    items.push_back({ vertical ? u8"向左合并" : u8"向上合并", kScreenOpMergeFirst, true, false });
    items.push_back({ u8"互换区域", kScreenOpSwap, true, false });
    screenMenuSetTarget(&scr, splitId, sd->firstArea);   // 分割目标 = 第一侧（左/上）区域
    ctxmenu::setItems(std::move(items), [](int op) { screenMenuPick(op); });

    // 落点钉死（靠右向左翻、靠下向上翻，clamp 视口内；与 page_menu 同一口径）
    const float mw = cfg->defaultW * g_uiCtx.scale;
    const float mh = cfg->defaultH * g_uiCtx.scale;
    const float sw = (float)g_uiCtx.winW, sh = (float)g_uiCtx.winH;
    float px = at.x, py = at.y;
    if (px + mw > sw) px = at.x - mw;
    if (py + mh > sh) py = at.y - mh;
    px = std::min(std::max(px, 0.0f), std::max(0.0f, sw - mw));
    py = std::min(std::max(py, 0.0f), std::max(0.0f, sh - mh));
    g_layerStack.pendingOpenAt(ci, px, py);
    UI_LOG_INFO("[screen] ctx menu open: split=%d dir=%s at=(%.0f,%.0f)",
                splitId, vertical ? "V" : "H", (double)at.x, (double)at.y);
}
// 分割线新模式：外缘留白右键 → 「新建分割」菜单（垂直分割 / 水平分割；单区域时没有线可点，只能从边缘新建）
void screenEdgeMenuOpen(Screen& scr, AreaId areaId, const Vec2& at) {
    if (!findArea(scr, areaId)) return;
    const int ci = FindWindowConfigIndex("screen_edge_menu");
    const WindowConfig* cfg = FindWindowConfigByIndex(ci);
    if (ci < 0 || !cfg) return;
    if (WindowInstance* old = g_layerStack.findWindowByConfig("screen_menu")) g_layerStack.closeWindow(old->id);
    if (WindowInstance* old = g_layerStack.findWindowByConfig("screen_edge_menu")) g_layerStack.closeWindow(old->id);
    if (WindowInstance* old = g_layerStack.findWindowByConfig("page_menu")) g_layerStack.closeWindow(old->id);

    std::vector<ctxmenu::Item> items;
    items.push_back({ u8"垂直分割", kScreenOpSplitVertical, true, false });
    items.push_back({ u8"水平分割", kScreenOpSplitHorizontal, true, false });
    screenMenuSetTarget(&scr, -1, areaId);   // 无分割线：目标 = 边缘右键命中的那个区域
    ctxmenu::setItems(std::move(items), [](int op) { screenMenuPick(op); });

    // 落点钉死（靠右向左翻、靠下向上翻，clamp 视口内；与 page_menu 同一口径）
    const float mw = cfg->defaultW * g_uiCtx.scale;
    const float mh = cfg->defaultH * g_uiCtx.scale;
    const float sw = (float)g_uiCtx.winW, sh = (float)g_uiCtx.winH;
    float px = at.x, py = at.y;
    if (px + mw > sw) px = at.x - mw;
    if (py + mh > sh) py = at.y - mh;
    px = std::min(std::max(px, 0.0f), std::max(0.0f, sw - mw));
    py = std::min(std::max(py, 0.0f), std::max(0.0f, sh - mh));
    g_layerStack.pendingOpenAt(ci, px, py);
    UI_LOG_INFO("[screen] edge menu open (create split): area=%d at=(%.0f,%.0f)", areaId, (double)at.x, (double)at.y);
}

void screenMenuForget(Screen& scr) {
    const bool mine = (screenMenuTargetScreen() == &scr);
    if (mine) {
        screenMenuSetTarget(nullptr, -1, kAreaNone);
        // 退出析构期间当前 App 上下文已被摘除（currentApp()==nullptr）：g_layerStack 宏经 currentApp() 取栈，
        // 此时再访问会空指针（崩溃日志 rva 指向 LayerStack::findWindowByConfig，READ 0x250）→ 跳过收窗
        if (currentApp()) {
            if (WindowInstance* w = g_layerStack.findWindowByConfig("screen_menu")) g_layerStack.closeWindow(w->id);
            if (WindowInstance* w = g_layerStack.findWindowByConfig("screen_edge_menu")) g_layerStack.closeWindow(w->id);
        }
    }
    screenPlaceCancel(scr);
}

void screenMenuRender(RenderDevice* dev, WindowInstance& win, float alpha) {
    ctxmenu::render(dev, win, alpha);
}

bool screenMenuClick(WindowInstance& win, const Vec2& m) {
    return ctxmenu::click(win, m);
}

void screenMenuHover(WindowInstance& win, const Vec2& m) {
    ctxmenu::hover(win, m);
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
    // 触屏设备记忆：只要见过触摸输入（触点表非空 / 指针来自触摸）就一直是触屏设备（松手后也保留）
    if (hasTouch || in.lastPointerWasTouch()) scr.touchDevice = true;
    // 输入模式记忆：选区域态期间，触屏设备 → 触屏模式（底部中间圆圈×）；否则光标模式（右键取消）
    if (scr.placeOp != 0 && (scr.touchDevice || hasTouch || scr.placeTouch || in.lastPointerWasTouch())) scr.placeTouchMode = true;

    // ---- 分割选区域态（系统派发）：指针/触点所在区域高亮，点击/抬指直接对半 50% 拆该区；触屏=底部圆圈×取消，光标=右键取消 ----
    if (scr.placeOp != 0) {
        const bool vertical = (scr.placeOp == kScreenOpSplitVertical);
        if (hasTouch || scr.placeTouch || in.lastPointerWasTouch() || scr.touchDevice) scr.placeTouchMode = true;   // 触屏模式画底部中间圆圈×；否则光标模式只认右键
        const Rect closeRc = splitPlaceCloseRect(scr);
        // 取消按钮是圆形：按圆判定命中（圆心距 ≤ 半径），不是外接方框
        const float closeCx = closeRc.pos.x + closeRc.size.x * 0.5f;
        const float closeCy = closeRc.pos.y + closeRc.size.y * 0.5f;
        const float closeR2 = (closeRc.size.x * 0.5f) * (closeRc.size.x * 0.5f);
        const auto inClose = [closeCx, closeCy, closeR2](const Vec2& q) -> bool {
            const float dx = q.x - closeCx;
            const float dy = q.y - closeCy;
            return dx * dx + dy * dy <= closeR2;
        };
        const auto cancel = [&](const char* why) {
            clearSplitPlace(scr);
            UI_LOG_INFO("[screen] split pick cancel: %s", why);
        };
        const auto confirm = [&](AreaId target) {
            Area* ta = (target != kAreaNone) ? findArea(scr, target) : nullptr;
            if (!ta) return;
            const int dir = vertical ? DIR_VERTICAL : DIR_HORIZONTAL;
            const std::string ty = ta->spaceType;
            clearSplitPlace(scr);
            const AreaId created = undoSplit(scr, target, dir, kSplitDefaultRatio, ty.c_str());
            if (created != kAreaNone) {
                scr.layoutDirty = true;
                UI_LOG_INFO("[screen] split pick confirm: area=%d dir=%s ratio=%.2f -> area=%d",
                            target, vertical ? "V" : "H", (double)kSplitDefaultRatio, created);
            }
        };
        // 进入首帧：菜单/按钮那一下还按着 → 先等它松开，避免顺手确认
        if (scr.placeBlock) {
            if (!hasTouch && !in.mouseDown(0) && !in.mouseDown(1)) scr.placeBlock = false;
            return scr.layoutDirty;
        }
        if (hasTouch) {
            const Vec2 tp = touchPos[0];
            if (!scr.placeTouch) {
                scr.placeTouch = true;
                if (inClose(tp)) { cancel("close button (touch)"); return scr.layoutDirty; }
            }
            Area* hit = areaAt(scr, tp);
            scr.placeArea = hit ? hit->id : kAreaNone;
            return scr.layoutDirty;
        }
        if (scr.placeTouch) {                 // 触点刚抬起 = 确认高亮区（直接对半拆）
            scr.placeTouch = false;
            if (scr.placeArea != kAreaNone) confirm(scr.placeArea);
            return scr.layoutDirty;
        }
        if (!floatOnTop && in.mousePressed(1)) { cancel("right-click"); return scr.layoutDirty; }
        // 取消按钮可见时（触屏模式），光标左键点到圆圈×里同样取消（系统派发按钮，点击即生效）
        if (!floatOnTop && scr.placeTouchMode && in.mousePressed(0) && inClose(m)) { cancel("cancel button"); return scr.layoutDirty; }
        // 光标模式：左键点区域 = 直接对半拆（不画按钮时底部没有取消区）
        Area* hit = !floatOnTop ? areaAt(scr, m) : nullptr;
        scr.placeArea = hit ? hit->id : kAreaNone;
        if (!floatOnTop && in.mousePressed(0)) {
            if (hit) confirm(hit->id);        // 点击所在区域 = 直接对半 50% 拆
            return scr.layoutDirty;
        }
        return scr.layoutDirty;
    }

    // ---- 分割线新模式（splitEditMode 开启才生效）：右键命中分割线 → 菜单；命中屏幕外缘留白 → 新建分割菜单 ----
    if (!hasTouch && !floatOnTop && in.mousePressed(1) && scr.splitEditMode) {
        int sid = -1;
        if (hitSplit(scr, m, &sid)) {
            scr.placeTouchMode = (hasTouch || in.lastPointerWasTouch());   // 记住菜单是触摸还是鼠标点开的 → 决定选区域态取消方式
            screenMenuOpen(scr, sid, m);
        } else if (Area* ea = edgeAreaAt(scr, m)) {
            scr.placeTouchMode = (hasTouch || in.lastPointerWasTouch());
            screenEdgeMenuOpen(scr, ea->id, m);
        }
    }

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
    }
    // 2b) 触点离场补 Up：最后一根手指抬起那一帧 hasTouch 已经是 false（触点表空了），
    //     若不在这里单独补 PointerUp，触屏拖分割线的捕获永远收不了尾（预览线跟着走、松手不落布局，
    //     必须再用鼠标点/拖才生效）。所以离场检测不受 hasTouch 限制，只受 floatOnTop 限制。
    if (!floatOnTop) {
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
    // 3) 每帧 Space 更新（末尾追加的 SpaceType::tick）：内嵌 AppContent 底页这类需要每帧 update 的 Space。
    //    放在指针派发之后：同帧 click/release/wheel 已写进各自 Space 状态；blocked = 悬浮窗层盖住 → 不投指针。
    for (Area& a : scr.areas) {
        if (!a.visible || !a.space || !a.space->tick) continue;
        a.space->tick(a, areaState(a), in, dt, floatOnTop);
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

    // 分割线新模式（开发/工作用，默认关，需申请开启）：整页白底 → 上面画留白圆角面板；普通模式保持原 bg1 满铺
    if (scr.splitEditMode) drawRect(dev, scr.bounds, Color(1.0f, 1.0f, 1.0f, 1.0f));

    for (Area& a : scr.areas) {
        if (!a.visible) continue;
        a.scale = scr.scale;
        // 面板矩形：新模式 = Area 四边内缩 kAreaGapDp（panel 之间露出白底 gap）；普通模式 = Area 满铺
        const Rect panel = scr.splitEditMode ? screenPanelRect(a, scr.scale) : a.rect;
        const int x = (int)std::lround(panel.pos.x);
        const int y = (int)std::lround(panel.pos.y);
        const int w = (int)std::lround(panel.size.x);
        const int h = (int)std::lround(panel.size.y);
        if (w <= 0 || h <= 0) continue;
        dev->setScissorRect(x, y, w, h);        // 系统逐 Area 裁剪：Space 内不写裁剪（新模式裁到留白面板内）
        if (scr.splitEditMode) {
            // 留白面板：surfaceAlt 派生灰 + 圆角（白底衬出鲜明区域边界）
            drawRoundedRect(dev, panel, surfaceAlt(tc), toPx(kAreaRadiusDp, scr.scale).v);
        } else {
            drawRect(dev, a.rect, tc.bg1);
        }
        drawStrips(dev, a, scr.scale, tc);
        if (a.space && a.space->render) {
            a.space->render(a, areaState(a), dev);
        } else if (!a.spaceType.empty()) {
            // 空页（spaceType 留空）不画任何占位文字；只有填了未注册类型才提示
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"空区域（未注册 Space）", a.content, tc.text, kEmptyTextPx, 1);
        }

        }
    dev->resetScissorRect();

    // 分割线（编辑态）：全部走系统分割器 drawSplitterVisual（唯一视觉），Screen 不自画任何线/预览文字
    if (scr.maximized == kAreaNone) {
        const float hit = toPx(kSplitHitDp, scr.scale).v;
        for (const SplitNode& n : scr.nodes) {
            if (n.area >= 0) continue;
            const bool previewing = (n.id == scr.previewSplit);
            const float ratio = previewing ? scr.previewRatio : n.ratio;
            int state = (n.id == scr.dragSplit) ? 2 : (n.id == scr.hoverSplit ? 1 : 0);
            if (previewing) state = 2;
            Rect bar = n.bar;
            if (n.dir == DIR_VERTICAL) {
                const float cx = n.rect.pos.x + n.rect.size.x * ratio;
                bar = Rect(cx - hit * 0.5f, n.rect.pos.y, hit, n.rect.size.y);
            } else {
                const float cy = n.rect.pos.y + n.rect.size.y * ratio;
                bar = Rect(n.rect.pos.x, cy - hit * 0.5f, n.rect.size.x, hit);
            }
            drawSplitterVisual(dev, bar, n.dir == DIR_VERTICAL, -1, scr.scale, 1.0f, state);
        }
    }

    // 分割选区域态绘制（垂直/水平分割 选中后）：指针所在区域高亮；触屏模式再画底部中间圆圈 × 取消按钮
    drawSplitPlace(scr, dev);
}

void screenCollectText(Screen& scr, std::string& out) {
    for (Area& a : scr.areas) {
        for (const StripDef& s : a.strips) {
            if (!s.title.empty()) { out += s.title; out += " "; }
        }
        if (a.space && a.space->collectText) a.space->collectText(a, areaState(a), out);
    }
    out += u8"松开合并 ";
}

} // namespace screen
} // namespace ui