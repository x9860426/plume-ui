// AI生成
// ============================================================
// 区域申请系统实现（规范核心：系统统一派发滚动/裁剪/滚动条）
// ============================================================
#include "RegionSystem.h"
#include "UiTime.h"   // 时间单源 ui::nowSec()
#include "../Element.h"
#include "../Theme.h"
#include "StyleTpl.h"
#include "UiContext.h"      // 完整 UiContext（读 scrollbarStyle/scale）
#include <algorithm>
#include <chrono>

namespace ui {

// 旧全局单例 g_regions 已删除：多应用架构后每应用独立
// （AppFwd.h 宏转发到 AppManager 当前应用的 regions 成员）

// ---- 滚动条系统统一样式常量（逻辑像素，使用处乘 scale）----
static constexpr float kSliderMinH = 10.0f;   // 滑块最小高度（逻辑）
static constexpr float kWheelStep  = 40.0f;   // 滚轮/箭头按钮单步滚动（逻辑）
static constexpr float kHoldDelay  = 0.35f;   // 箭头按钮长按首次连滚延迟（秒）
static constexpr float kHoldRepeat = 0.05f;   // 箭头按钮连滚间隔（秒）
// 横向主轴的极细轨厚度（逻辑）：竖模板描述的是「侧边一列轨道宽」，横向容器没有侧边轨道，
// 所以厚度单独一个单源，不套竖模板；带按钮的竖模板在这里退化为无按钮（横栏高度装不下按钮）
static constexpr float kHorizBarThick = 3.5f;
static constexpr float kHorizBarPad   = 1.0f;  // 细轨与视口底边的最小留白（逻辑）

// ---- 滚动条模板单一取值（系统层唯一读取点，全项目仅此处算滚动条几何）----
// 存储字段 g_uiCtx.scrollbarStyle = 内部 0 基渲染值（见 StyleTpl.h scrollbar）
static tpl::scrollbar::Geom scrollbarGeom() {
    return tpl::scrollbar::geomOf(g_uiCtx.scrollbarStyle);
}
// 轨道整段占宽（含内边距，屏幕像素）= "全局规划"给内容让位的依据；
// 换模板（细轨↔粗胶囊）即自动改变让位量，扩展代码零改动。
// （下面 barTrackW/barLaneW 是"区域感知"版本：区域可自带更细的厚度，其余仍看模板）

// ---- 区域级轨道覆盖：`RegionRequest::barThick > 0` 时该区域用自己的厚度（逻辑像素），
//      否则一律跟随滚动条模板单源。让位量、几何、命中宽容全部从这里推，不存在第二份。
static float barTrackW(const RegionState& r) {
    if (r.barThick > 0.0f) return r.barThick * g_uiCtx.scale;
    return scrollbarGeom().trackW * g_uiCtx.scale;
}
static float barLaneW(const RegionState& r) {
    return barTrackW(r) + scrollbarGeom().pad * g_uiCtx.scale * 2.0f;
}
static float barTrackH(const RegionState& r) {
    if (r.barThick > 0.0f) return r.barThick * g_uiCtx.scale;
    return kHorizBarThick * g_uiCtx.scale;
}
static float barLaneH(const RegionState& r) {
    return barTrackH(r) + kHorizBarPad * 2.0f * g_uiCtx.scale;
}
// 竖向可滚量（带底部横条时扣掉横条高：可视高变小，滑到底要能滚到真正的最后一行）
static float maxScrollY(const RegionState& r) {
    const float xLaneH = r.hasXBar ? barLaneH(r) : 0.0f;
    return std::max(0.0f, r.contentH - (r.view.size.y - xLaneH));
}

// 真实时间秒（steady_clock）：改用引擎时间单源 ui::nowSec()（本文件不再自带一份实现）

RegionState* RegionSystem::findOrCreate(WindowInstance& win, const char* id) {
    for (auto& r : regions_) {
        if (r.winId == win.id && r.id == id) return &r;
    }
    RegionState r;
    r.winId = win.id;
    r.id = id;
    r.seq = nextSeq_++;
    regions_.push_back(r);
    return &regions_.back();
}

RegionHandle RegionSystem::begin(RenderDevice* dev, WindowInstance& win, const RegionRequest& req) {
    RegionHandle h;
    h.valid = false;
    if (req.w <= 0 || req.h <= 0 || !dev) {
        // 窗口缩到布局临界（resize 拖动中）→ 立即失活已有区域：
        // 否则保留上帧 active/hasScrollbar/旧矩形，同帧 renderScrollbars
        // 会按旧窗口尺寸位置画滚动条（错位/超出底板），命中/滚轮也响应旧区域
        for (auto& r : regions_) {
            if (r.winId == win.id && r.id == req.id) {
                r.active = false;
                r.hasScrollbar = false;
                r.draggingScrollbar = false;
                r.hoverScrollbar = false;
                break;
            }
        }
        return h;
    }

    RegionState* r = findOrCreate(win, req.id);
    r->tabId = req.tabId;
    r->axis = req.axis;
    r->barThick = req.barThick;      // 区域级厚度覆盖（0 = 跟随模板）
    r->hideBar = req.hideBar;        // 不画条（仍可滚；不留轨，内容区不被裁窄）
    r->noInput = req.noInput;        // 只做裁剪的辅助区域：不参与触摸区域拦截
    r->frameStamp = frame_;
    r->active = true;
    // 视口 = 窗口位置 + 相对偏移（屏幕绝对坐标）
    r->view = Rect(Vec2(win.x + req.x, win.y + req.y), Vec2(req.w, req.h));

    // 内容让位（两条轨道互相扣减）：
    //   竖向主轴 axis=0 → 右侧留一列轨道宽；附加横条 → 底部留一条细轨高；
    //   横向主轴 axis=1 → 只有底部细轨。
    // 主轴条按「上一帧 hasScrollbar / 本帧 reserveTrack」预留，避免内容跳动；
    // 横条用调用方给的 contentW 当场判定（不需要上一帧，首帧就不会压字）。
    const float laneW = barLaneW(*r);
    const float laneH = barLaneH(*r);
    float yLane = 0.0f, xLane = 0.0f;
    if (req.hideBar) {
        // 不画条：一律不留轨（否则内容区被裁窄，边缘的圆钮/格子会被切掉一条）
        yLane = 0.0f;
        xLane = 0.0f;
    } else if (r->axis == 1) {
        if (r->hasScrollbar) xLane = laneH;            // 横向主轴：底边一条细轨
    } else {
        if (r->hasScrollbar || req.reserveTrack) yLane = laneW;
        if (req.contentW > 0.0f && req.contentW > r->view.size.x - yLane + 0.5f) xLane = laneH;
    }
    r->wantContentW = (r->axis == 0) ? req.contentW : 0.0f;

    h.valid = true;
    h.winId = win.id;
    h.regionSeq = r->seq;
    h.clipX = r->view.pos.x;
    h.clipY = r->view.pos.y;
    h.clipW = r->view.size.x;
    h.clipH = r->view.size.y;
    h.scrollY = r->scrollY;
    h.axis = r->axis;
    h.scrollX = r->scrollX;
    h.contentW = r->view.size.x - yLane;
    r->contentW = h.contentW;           // 供交互期 getContentW 读（与绘制几何一致）
    h.contentH = r->view.size.y - xLane;
    h.hasXBar = (r->axis == 0) && (xLane > 0.0f);
    h.hasScrollbar = req.hideBar ? false : r->hasScrollbar;

    // 系统统一设置裁剪（规范：扩展代码不写裁剪）
    // 全局规划自动适配：轨道独占各自的边，即使扩展代码按全尺寸绘制也绝不与滚动条重叠；无滚动条时不裁。
    {
        float clipW = h.clipW - yLane;
        float clipH = h.clipH - xLane;
        if (clipW < 1.0f) clipW = 1.0f;
        if (clipH < 1.0f) clipH = 1.0f;
        dev->pushScissorRect((int)h.clipX, (int)h.clipY, (int)clipW, (int)clipH);
    }
    // 嵌套区域：记下 begin 时正开着的上一层区域（外层滚轮容器）→ 滚动条 / 命中都裁在祖先可视区里
    r->parentSeq = openSeq_.empty() ? -1 : openSeq_.back();
    openSeq_.push_back(r->seq);
    return h;
}

void RegionSystem::end(RenderDevice* dev, const RegionHandle& h, float contentMain) {
    if (!h.valid || !dev) return;
    // 系统恢复裁剪（恢复到外层窗口级，而非完全禁用）
    dev->popScissorRect();
    // 嵌套：begin/end 配对弹出（容错：不是栈顶也按值删，防中间某层早退把栈搞歪）
    if (!openSeq_.empty() && openSeq_.back() == h.regionSeq) openSeq_.pop_back();
    else openSeq_.erase(std::remove(openSeq_.begin(), openSeq_.end(), h.regionSeq), openSeq_.end());

    RegionState* r = nullptr;
    for (auto& reg : regions_) {
        if (reg.winId == h.winId && reg.seq == h.regionSeq) { r = &reg; break; }
    }
    if (!r) return;

    r->contentH = contentMain;   // 主轴内容尺寸：纵向=总高，横向=总宽
    if (r->hideBar) {
        // 不画条的容器：只是不出条、不重排滚动条，滚动能力（滚轮 / scrollBy）照旧。
        // 内容高仍要记下来，否则 scrollBy 的 maxY 会算成 0（拖不动）。
        r->hasScrollbar = false;
        r->hasXBar = false;
        r->trackX = Rect();
        r->sliderX = Rect();
        r->scrollbarTrack = Rect();
        r->scrollbarSlider = Rect();
        const float maxMain = (r->axis == 1) ? (contentMain - r->view.size.x)
                                             : (contentMain - r->view.size.y);
        if (r->axis == 1) {
            if (r->scrollX > maxMain) r->scrollX = maxMain;
            if (r->scrollX < 0.0f) r->scrollX = 0.0f;
        } else {
            if (r->scrollY > maxMain) r->scrollY = maxMain;
            if (r->scrollY < 0.0f) r->scrollY = 0.0f;
            r->scrollX = 0.0f;
        }
        return;
    }
    if (r->axis == 1) {
        // 横向：超出视口宽 → 生成细轨
        r->hasScrollbar = contentMain > r->view.size.x + 0.5f;
        if (r->hasScrollbar) layoutScrollbar(*r);
        float maxScroll = contentMain - r->view.size.x;
        if (maxScroll < 0) maxScroll = 0;
        if (r->scrollX > maxScroll) r->scrollX = maxScroll;
        if (r->scrollX < 0) r->scrollX = 0;
    } else {
        // 纵向：自动滚动容器判定，内容超出视口 → 生成滚动条；
        // 带附加横条时，两轴互相扣减一轮（先竖、再横、回判竖）
        const float laneW = barLaneW(*r);
        const float laneH = barLaneH(*r);
        r->hasScrollbar = contentMain > r->view.size.y - (r->hasXBar ? laneH : 0.0f) + 0.5f;
        if (r->wantContentW > 0.0f) {
            const float availW = r->view.size.x - (r->hasScrollbar ? laneW : 0.0f);
            r->hasXBar = r->wantContentW > availW + 0.5f;
        } else {
            r->hasXBar = false;
        }
        r->hasScrollbar = contentMain > r->view.size.y - (r->hasXBar ? laneH : 0.0f) + 0.5f;
        if (r->hasScrollbar || r->hasXBar) layoutScrollbar(*r);
        // scrollY clamp（窗口缩放后自动适配）
        float maxScroll = contentMain - (r->view.size.y - (r->hasXBar ? laneH : 0.0f));
        if (maxScroll < 0) maxScroll = 0;
        if (r->scrollY > maxScroll) r->scrollY = maxScroll;
        if (r->scrollY < 0) r->scrollY = 0;
        // scrollX clamp（横条）
        if (r->hasXBar) {
            const float availW = r->view.size.x - (r->hasScrollbar ? laneW : 0.0f);
            float maxX = r->wantContentW - availW;
            if (maxX < 0) maxX = 0;
            if (r->scrollX > maxX) r->scrollX = maxX;
            if (r->scrollX < 0) r->scrollX = 0;
        } else {
            r->scrollX = 0;
        }
    }
}

void RegionSystem::layoutScrollbar(RegionState& r) {
    float s = g_uiCtx.scale;

    // ---- 横向主轴：贴底一条极细轨，滑块按可视宽/内容宽比例 ----
    if (r.axis == 1) {
        float th  = barTrackH(r);
        float pad = std::min(kHorizBarPad * s, std::max(0.0f, (r.view.size.y - th) * 0.5f));
        float x0 = r.view.pos.x + pad;
        float y  = r.view.pos.y + r.view.size.y - pad - th;
        float trackW = r.view.size.x - pad * 2.0f;
        if (trackW < th) trackW = th;
        r.btnUp = Rect();
        r.btnDown = Rect();
        r.scrollbarTrack = Rect(Vec2(x0, y), Vec2(trackW, th));
        float sliderW = (r.view.size.x / r.contentH) * trackW;
        if (sliderW < kSliderMinH * s) sliderW = kSliderMinH * s;
        if (sliderW > trackW) sliderW = trackW;
        float maxScroll = r.contentH - r.view.size.x;
        float sx = x0 + (maxScroll > 0 ? (r.scrollX / maxScroll) * (trackW - sliderW) : 0);
        r.scrollbarSlider = Rect(Vec2(sx, y), Vec2(sliderW, th));
        return;
    }

    tpl::scrollbar::Geom g = scrollbarGeom();
    float tw  = barTrackW(r);                     // 轨道宽（区域覆盖优先，否则模板单源）
    float pad = g.pad * s;
    float btnH = (r.barThick > 0.0f) ? 0.0f : g.btnH * s;   // 覆盖厚度时不要两端箭头（细轨装不下）
    float x = r.view.pos.x + r.view.size.x - tw - pad;   // 轨道左缘（屏幕绝对）
    float top = r.view.pos.y + pad;
    // 有底部横条时，竖轨到底要让出一条细轨高，避免两轨交叉盖住滑块端点
    float xLaneH = r.hasXBar ? barLaneH(r) : 0.0f;
    float bottom = r.view.pos.y + r.view.size.y - pad - xLaneH;

    // 两端箭头按钮（模板带按钮时占两端；无按钮=零矩形，命中/绘制自动跳过）
    if (btnH > 0.0f) {
        r.btnUp   = Rect(Vec2(x, top), Vec2(tw, btnH));
        r.btnDown = Rect(Vec2(x, bottom - btnH), Vec2(tw, btnH));
    } else {
        r.btnUp = Rect();
        r.btnDown = Rect();
    }

    // 中间轨道段（按钮之间）
    float trackTop = top + btnH;
    float trackH   = (bottom - btnH) - trackTop;
    if (trackH < tw) trackH = tw;                // 退化保护（区域过矮）
    r.scrollbarTrack = Rect(Vec2(x, trackTop), Vec2(tw, trackH));

    float sliderH = ((r.view.size.y - xLaneH) / r.contentH) * trackH;
    if (sliderH < kSliderMinH * s) sliderH = kSliderMinH * s;
    if (sliderH > trackH) sliderH = trackH;
    float maxScroll = maxScrollY(r);
    float sliderY = trackTop + (maxScroll > 0 ? (r.scrollY / maxScroll) * (trackH - sliderH) : 0);
    r.scrollbarSlider = Rect(Vec2(x, sliderY), Vec2(tw, sliderH));

    // ---- 附加底部横条（axis=0）：贴底一条细轨，右端让开竖轨 ----
    if (r.hasXBar) {
        float th  = barTrackH(r);
        float padH = kHorizBarPad * s;
        float y = r.view.pos.y + r.view.size.y - padH - th;
        float trackX0 = r.view.pos.x + padH;
        float trackW = r.view.size.x - padH * 2.0f - (r.hasScrollbar ? barLaneW(r) : 0.0f);
        if (trackW < th) trackW = th;
        r.trackX = Rect(Vec2(trackX0, y), Vec2(trackW, th));
        const float availW = r.view.size.x - (r.hasScrollbar ? barLaneW(r) : 0.0f);
        float sliderW = (r.wantContentW > 0.0f) ? (availW / r.wantContentW) * trackW : trackW;
        if (sliderW < kSliderMinH * s) sliderW = kSliderMinH * s;
        if (sliderW > trackW) sliderW = trackW;
        float maxX = std::max(0.0f, r.wantContentW - availW);
        float sx = trackX0 + (maxX > 0 ? (r.scrollX / maxX) * (trackW - sliderW) : 0);
        r.sliderX = Rect(Vec2(sx, y), Vec2(sliderW, th));
    } else {
        r.trackX = Rect();
        r.sliderX = Rect();
    }
}

// 箭头按钮/滚轮单步滚动（系统统一，clamp 后重排布局）
void RegionSystem::stepScroll(RegionState& r, int dir) {
    if (r.axis == 1) {
        float maxScroll = r.contentH - r.view.size.x;
        if (maxScroll <= 0.0f) return;
        r.scrollX += dir * kWheelStep;
        if (r.scrollX < 0.0f) r.scrollX = 0.0f;
        if (r.scrollX > maxScroll) r.scrollX = maxScroll;
        layoutScrollbar(r);
        return;
    }
    float maxScroll = maxScrollY(r);
    if (maxScroll <= 0.0f) return;
    r.scrollY += dir * kWheelStep;
    if (r.scrollY < 0.0f) r.scrollY = 0.0f;
    if (r.scrollY > maxScroll) r.scrollY = maxScroll;
    layoutScrollbar(r);
}

bool RegionSystem::handleWheel(WindowInstance& win, const Vec2& m, float delta, bool horizHint) {
    // 自后向前找第一个命中的激活区域（后申请的区域在上层）
    for (int i = (int)regions_.size() - 1; i >= 0; i--) {
        RegionState& r = regions_[i];
        if (r.winId != win.id || !r.active) continue;
        if (r.tabId != win.tabSel) continue;      // 标签未激活 → 整组不响应（规范3.5）
        if (!pointInRegionView(r, m)) continue;   // 嵌套区域：要落在外层可视区里才算（外层滚出去的隐藏部分不吃滚轮）
        if (r.axis == 1) {
            float maxScroll = r.contentH - r.view.size.x;
            if (maxScroll <= 0) continue;         // 无滚动容器 → 不消费，允许穿透
            r.scrollX += delta * kWheelStep;      // 滚轮下滚 = 看右边
            if (r.scrollX < 0) r.scrollX = 0;
            if (r.scrollX > maxScroll) r.scrollX = maxScroll;
            if (r.hasScrollbar) layoutScrollbar(r);
            return true;
        }
        // 竖向主轴：Shift + 滚轮 = 横向（有横条时）；没有竖条只有横条时也走横向
        const float laneW = barLaneW(r);
        const float availW = r.view.size.x - (r.hasScrollbar ? laneW : 0.0f);
        const float maxX = r.hasXBar ? std::max(0.0f, r.wantContentW - availW) : 0.0f;
        if (r.hasXBar && (horizHint || r.contentH <= r.view.size.y)) {
            if (maxX <= 0) continue;
            r.scrollX += delta * kWheelStep;
            if (r.scrollX < 0) r.scrollX = 0;
            if (r.scrollX > maxX) r.scrollX = maxX;
            layoutScrollbar(r);
            return true;
        }
        float maxScroll = maxScrollY(r);
        if (maxScroll <= 0) continue;             // 无滚动容器 → 不消费，允许穿透
        r.scrollY -= delta * kWheelStep;
        if (r.scrollY < 0) r.scrollY = 0;
        if (r.scrollY > maxScroll) r.scrollY = maxScroll;
        if (r.hasScrollbar || r.hasXBar) layoutScrollbar(r);
        return true;
    }
    return false;
}

bool RegionSystem::handlePress(WindowInstance& win, const Vec2& m) {
    for (int i = (int)regions_.size() - 1; i >= 0; i--) {
        RegionState& r = regions_[i];
        if (r.winId != win.id || !r.active) continue;
        if (!r.hasScrollbar && !r.hasXBar) continue;
        if (r.tabId != win.tabSel) continue;
        if (!pointInRegionView(r, m)) continue;   // 嵌套区域：被外层滚出可视区的条不接按下

        // 主轴纵向但带底部横条：先判横条（贴底，带上下宽容度）
        if (r.axis == 0 && r.hasXBar) {
            float pad = kHorizBarPad * g_uiCtx.scale;
            Rect hit = Rect(Vec2(r.trackX.pos.x, r.trackX.pos.y - pad * 2.0f),
                            Vec2(r.trackX.size.x, r.trackX.size.y + pad * 4.0f));
            if (hit.contains(m)) {
                r.draggingScrollbarX = true;
                r.scrollbarDragOffX = m.x - r.sliderX.pos.x;
                if (!r.sliderX.contains(m)) {
                    const float laneW = barLaneW(r);
                    const float availW = r.view.size.x - (r.hasScrollbar ? laneW : 0.0f);
                    float maxX = std::max(0.0f, r.wantContentW - availW);
                    float trackW = r.trackX.size.x;
                    float sliderW = r.sliderX.size.x;
                    float newX = m.x - sliderW * 0.5f - r.trackX.pos.x;
                    if (newX < 0) newX = 0;
                    if (newX > trackW - sliderW) newX = trackW - sliderW;
                    r.scrollX = (trackW - sliderW) > 0 ? (newX / (trackW - sliderW)) * maxX : 0;
                    layoutScrollbar(r);
                }
                return true;
            }
        }
        if (!r.hasScrollbar) continue;

        // 横向主轴：没有两端按钮，只有「细轨 + 滑块」；命中带少量上下宽容度
        if (r.axis == 1) {
            float pad = kHorizBarPad * g_uiCtx.scale;
            Rect hit = Rect(Vec2(r.scrollbarTrack.pos.x,
                                 r.scrollbarTrack.pos.y - pad * 2.0f),
                            Vec2(r.scrollbarTrack.size.x,
                                 r.scrollbarTrack.size.y + pad * 4.0f));
            if (!hit.contains(m)) continue;
            r.draggingScrollbar = true;
            r.scrollbarDragOffX = m.x - r.scrollbarSlider.pos.x;
            if (!r.scrollbarSlider.contains(m)) {
                float trackW = r.scrollbarTrack.size.x;
                float sliderW = r.scrollbarSlider.size.x;
                float newX = m.x - sliderW * 0.5f - r.scrollbarTrack.pos.x;
                if (newX < 0) newX = 0;
                if (newX > trackW - sliderW) newX = trackW - sliderW;
                float maxScroll = r.contentH - r.view.size.x;
                r.scrollX = (trackW - sliderW) > 0 ? (newX / (trackW - sliderW)) * maxScroll : 0;
                layoutScrollbar(r);
            }
            return true;
        }

        // ① 两端箭头按钮（模板带按钮）：单击步进 + 进入长按连滚
        if (r.btnUp.size.y > 0.0f && r.btnUp.contains(m)) {
            stepScroll(r, -1);
            r.holdDir = -1;
            r.holdNext = nowSec() + kHoldDelay;
            return true;
        }
        if (r.btnDown.size.y > 0.0f && r.btnDown.contains(m)) {
            stepScroll(r, +1);
            r.holdDir = +1;
            r.holdNext = nowSec() + kHoldDelay;
            return true;
        }

        // ② 滑块 / 轨道（含少量宽容度）→ 系统接管拖拽
        float pad = scrollbarGeom().pad * g_uiCtx.scale;
        Rect hit = Rect(Vec2(r.scrollbarTrack.pos.x - pad, r.scrollbarTrack.pos.y),
                        Vec2(r.scrollbarTrack.size.x + pad * 2.0f, r.scrollbarTrack.size.y));
        if (!hit.contains(m)) continue;
        r.draggingScrollbar = true;
        r.scrollbarDragOffY = m.y - r.scrollbarSlider.pos.y;
        // 点击轨道空白处 → 跳到对应位置
        if (!r.scrollbarSlider.contains(m)) {
            float trackH = r.scrollbarTrack.size.y;
            float sliderH = r.scrollbarSlider.size.y;
            float newY = m.y - sliderH * 0.5f - r.scrollbarTrack.pos.y;
            if (newY < 0) newY = 0;
            if (newY > trackH - sliderH) newY = trackH - sliderH;
            float maxScroll = maxScrollY(r);
            r.scrollY = (trackH - sliderH) > 0 ? (newY / (trackH - sliderH)) * maxScroll : 0;
            layoutScrollbar(r);
        }
        return true;
    }
    return false;
}

void RegionSystem::handleDrag(WindowInstance& win, const Vec2& m) {
    float now = nowSec();
    for (auto& r : regions_) {
        if (r.winId != win.id) continue;
        // 箭头按钮长按连滚（按住不放按固定间隔持续步进；steady_clock 计时，与帧率无关）
        if (r.holdDir != 0 && now >= r.holdNext) {
            stepScroll(r, r.holdDir);
            r.holdNext = now + kHoldRepeat;
        }
        if (!r.draggingScrollbar && !r.draggingScrollbarX) continue;
        // 先处理附加横条（axis=0）
        if (r.draggingScrollbarX && r.axis == 0) {
            const float laneW = barLaneW(r);
            const float availW = r.view.size.x - (r.hasScrollbar ? laneW : 0.0f);
            float maxX = std::max(0.0f, r.wantContentW - availW);
            float trackW = r.trackX.size.x;
            float sliderW = r.sliderX.size.x;
            float newX = m.x - r.scrollbarDragOffX - r.trackX.pos.x;
            if (newX < 0) newX = 0;
            if (newX > trackW - sliderW) newX = trackW - sliderW;
            r.scrollX = (trackW - sliderW) > 0 ? (newX / (trackW - sliderW)) * maxX : 0;
            if (r.scrollX < 0) r.scrollX = 0;
            if (r.scrollX > maxX) r.scrollX = maxX;
            layoutScrollbar(r);
            continue;
        }
        if (!r.draggingScrollbar) continue;
        if (r.axis == 1) {
            float trackW = r.scrollbarTrack.size.x;
            float sliderW = r.scrollbarSlider.size.x;
            float newX = m.x - r.scrollbarDragOffX - r.scrollbarTrack.pos.x;
            if (newX < 0) newX = 0;
            if (newX > trackW - sliderW) newX = trackW - sliderW;
            float maxScroll = r.contentH - r.view.size.x;
            r.scrollX = (trackW - sliderW) > 0 ? (newX / (trackW - sliderW)) * maxScroll : 0;
            if (r.scrollX < 0) r.scrollX = 0;
            if (r.scrollX > maxScroll) r.scrollX = maxScroll;
            layoutScrollbar(r);
            continue;
        }
        float trackH = r.scrollbarTrack.size.y;
        float sliderH = r.scrollbarSlider.size.y;
        float newY = m.y - r.scrollbarDragOffY - r.scrollbarTrack.pos.y;
        if (newY < 0) newY = 0;
        if (newY > trackH - sliderH) newY = trackH - sliderH;
        float maxScroll = maxScrollY(r);
        r.scrollY = (trackH - sliderH) > 0 ? (newY / (trackH - sliderH)) * maxScroll : 0;
        if (r.scrollY < 0) r.scrollY = 0;
        if (r.scrollY > maxScroll) r.scrollY = maxScroll;
        layoutScrollbar(r);
    }
}

void RegionSystem::updateHover(WindowInstance& win, const Vec2& m) {
    for (auto& r : regions_) {
        if (r.winId != win.id || !r.active || (!r.hasScrollbar && !r.hasXBar)) {
            if (r.winId == win.id) { r.hoverScrollbar = false; r.hoverScrollbarX = false; r.hoverBtn = 0; }
            continue;
        }
        if (r.tabId != win.tabSel) { r.hoverScrollbar = false; r.hoverScrollbarX = false; r.hoverBtn = 0; continue; }
        // 嵌套区域：被外层滚出可视区的那部分条不 hover（看起来没画就不该亮）
        if (!pointInRegionView(r, m)) { r.hoverScrollbar = false; r.hoverScrollbarX = false; r.hoverBtn = 0; continue; }
        // 附加底部横条（axis=0）
        if (r.axis == 0 && r.hasXBar) {
            float pad = kHorizBarPad * g_uiCtx.scale;
            Rect hit = Rect(Vec2(r.trackX.pos.x, r.trackX.pos.y - pad * 2.0f),
                            Vec2(r.trackX.size.x, r.trackX.size.y + pad * 4.0f));
            r.hoverScrollbarX = hit.contains(m);
        } else {
            r.hoverScrollbarX = false;
        }
        if (!r.hasScrollbar) { r.hoverScrollbar = false; r.hoverBtn = 0; continue; }
        if (r.axis == 1) {   // 横向主轴没有箭头按钮，只判细轨
            r.hoverBtn = 0;
            float pad = kHorizBarPad * g_uiCtx.scale;
            Rect hit = Rect(Vec2(r.scrollbarTrack.pos.x, r.scrollbarTrack.pos.y - pad * 2.0f),
                            Vec2(r.scrollbarTrack.size.x, r.scrollbarTrack.size.y + pad * 4.0f));
            r.hoverScrollbar = hit.contains(m);
            continue;
        }
        // 箭头按钮 hover（0=无 1=上 2=下）
        r.hoverBtn = (r.btnUp.size.y > 0.0f && r.btnUp.contains(m)) ? 1
                   : ((r.btnDown.size.y > 0.0f && r.btnDown.contains(m)) ? 2 : 0);
        float pad = scrollbarGeom().pad * g_uiCtx.scale;
        Rect hit = Rect(Vec2(r.scrollbarTrack.pos.x - pad, r.scrollbarTrack.pos.y),
                        Vec2(r.scrollbarTrack.size.x + pad * 2.0f, r.scrollbarTrack.size.y));
        r.hoverScrollbar = hit.contains(m);
    }
}

const RegionState* RegionSystem::findRegion(int winId, const char* id) const {
    for (auto& r : regions_) {
        if (r.winId == winId && r.id == id) return &r;
    }
    return nullptr;
}

float RegionSystem::getScroll(int winId, const char* id) const {
    const RegionState* r = findRegion(winId, id);
    return r ? r->scrollY : 0.0f;
}

float RegionSystem::getScrollX(int winId, const char* id) const {
    const RegionState* r = findRegion(winId, id);
    if (!r) return 0.0f;
    return (r->axis == 1 || r->hasXBar) ? r->scrollX : 0.0f;
}

float RegionSystem::getContentW(int winId, const char* id) const {
    const RegionState* r = findRegion(winId, id);
    return r ? r->contentW : 0.0f;
}

// 嵌套区域的可见范围 = r.view ∩ 祖先链每一层的 view（外层滚出可视区 → 内层这部分不算「看得见」）
Rect RegionSystem::nestedVisibleClip(const RegionState& r) const {
    Rect c = r.view;
    int ps = r.parentSeq;
    for (int g = 0; ps >= 0 && g < 16; g++) {
        const RegionState* o = nullptr;
        for (const auto& x : regions_) if (x.winId == r.winId && x.seq == ps) { o = &x; break; }
        if (!o) break;
        const float x0 = std::max(c.pos.x, o->view.pos.x);
        const float y0 = std::max(c.pos.y, o->view.pos.y);
        const float x1 = std::min(c.pos.x + c.size.x, o->view.pos.x + o->view.size.x);
        const float y1 = std::min(c.pos.y + c.size.y, o->view.pos.y + o->view.size.y);
        c = Rect(Vec2(x0, y0), Vec2(std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)));
        ps = o->parentSeq;
    }
    return c;
}

bool RegionSystem::pointInRegionView(const RegionState& r, const Vec2& m) const {
    if (!r.view.contains(m)) return false;
    const Rect c = nestedVisibleClip(r);
    return c.size.x > 0.0f && c.size.y > 0.0f && c.contains(m);
}

// 点落在哪个激活区域内（系统派发的「容器内部 / 外围空白」唯一判据）
//   从后往前找（后申请的区域在上层 = 嵌套容器内层先命中）；嵌套区域要落在外层可视区里才算
const char* RegionSystem::regionIdAt(int winId, const Vec2& m) const {
    for (int i = (int)regions_.size() - 1; i >= 0; i--) {
        const RegionState& r = regions_[(size_t)i];
        if (r.winId != winId || !r.active) continue;
        if (r.noInput) continue;                 // 只做裁剪的辅助区域不接触摸（否则编辑器里按下被当成滚内容）
        if (r.view.size.x <= 0.0f || r.view.size.y <= 0.0f) continue;
        if (pointInRegionView(r, m)) return r.id.c_str();
    }
    return nullptr;
}

void RegionSystem::scrollBy(int winId, const char* id, float dx, float dy) {
    RegionState* r = const_cast<RegionState*>(findRegion(winId, id));
    if (!r || !r->active) return;
    // 纵向：内容总高 - 视口高（主界面，axis=0 的竖滚）
    if (r->axis == 0) {
        const float maxY = std::max(0.0f, r->contentH - r->view.size.y);
        r->scrollY += dy;
        if (r->scrollY < 0.0f) r->scrollY = 0.0f;
        if (r->scrollY > maxY) r->scrollY = maxY;
        // 附加底部横条（代码块/看图这类双轴容器）
        if (r->wantContentW > 0.0f) {
            const float avail = (r->contentW > 1.0f) ? r->contentW : r->view.size.x;
            const float maxX = std::max(0.0f, r->wantContentW - avail);
            r->scrollX += dx;
            if (r->scrollX < 0.0f) r->scrollX = 0.0f;
            if (r->scrollX > maxX) r->scrollX = maxX;
        }
    } else {
        // 横向主轴容器
        const float avail = (r->contentW > 1.0f) ? r->contentW : r->view.size.x;
        const float maxX = std::max(0.0f, r->contentH - avail);
        r->scrollX += dx;
        if (r->scrollX < 0.0f) r->scrollX = 0.0f;
        if (r->scrollX > maxX) r->scrollX = maxX;
    }
}

// 箭头按钮（上/下）：圆角底 + 三角箭头（fillTriangle，无需字体图集）
static void drawScrollArrowBtn(RenderDevice* dev, const Rect& r, bool up, bool hov,
                               const ThemeColors& c, float alpha, float radius) {
    if (r.size.y <= 0.0f) return;
    Color bg = hov ? Color(c.accent.r, c.accent.g, c.accent.b, 70.0f / 255.0f * alpha)
                   : Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 55.0f / 255.0f * alpha);
    drawRoundedRect(dev, r, bg, radius);
    float cx = r.pos.x + r.size.x * 0.5f;
    float cy = r.pos.y + r.size.y * 0.5f;
    float hw = r.size.x * 0.22f;   // 箭头半宽
    float hh = r.size.y * 0.20f;   // 箭头半高
    Color ac = hov ? Color(c.accent.r, c.accent.g, c.accent.b, 240.0f / 255.0f * alpha)
                   : Color(c.text.r, c.text.g, c.text.b, 175.0f / 255.0f * alpha);
    if (up) fillTriangle(dev, cx, cy - hh, cx - hw, cy + hh, cx + hw, cy + hh, ac);
    else    fillTriangle(dev, cx, cy + hh, cx - hw, cy - hh, cx + hw, cy - hh, ac);
}

void RegionSystem::renderScrollbars(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    // 轨道粗细按区域取（区域可覆盖成更细的轨；默认模板单源），故不能提到循环外
    // 系统级裁剪：滚动条几何统一裁到窗口（内容区/悬浮窗）之内。
    // 背景——内嵌滚动容器滚出可视区时，其滚动条（区域系统在页渲染之后统一补绘、
    // 此时页面裁剪已出栈）会溢出到窗口之外（表现为"超出底/超边"）。此处按
    // 当前滚动条所属区域 view ∩ 窗口矩形 重新入栈裁剪，属系统统一规划，非页面补丁。
    Rect winRect(Vec2(win.x, win.y), Vec2(win.w, win.h));
    for (auto& r : regions_) {
        if (r.winId != win.id || !r.active || (!r.hasScrollbar && !r.hasXBar)) continue;
        if (r.tabId != win.tabSel) continue;
        // 裁剪矩形 = r.view ∩ 祖先区域可视区（嵌套容器：内层条不溢出外层容器）∩ winRect（无重叠则跳过，绝不越窗）
        float cx0 = std::max(r.view.pos.x, winRect.pos.x);
        float cy0 = std::max(r.view.pos.y, winRect.pos.y);
        float cx1 = std::min(r.view.pos.x + r.view.size.x, winRect.pos.x + winRect.size.x);
        float cy1 = std::min(r.view.pos.y + r.view.size.y, winRect.pos.y + winRect.size.y);
        if (r.parentSeq >= 0) {
            const Rect nv = nestedVisibleClip(r);
            cx0 = std::max(cx0, nv.pos.x); cy0 = std::max(cy0, nv.pos.y);
            cx1 = std::min(cx1, nv.pos.x + nv.size.x); cy1 = std::min(cy1, nv.pos.y + nv.size.y);
        }
        if (cx1 <= cx0 || cy1 <= cy0) continue;
        dev->pushScissorRect((int)cx0, (int)cy0, (int)(cx1 - cx0), (int)(cy1 - cy0));
        // 附加底部横条（axis=0）：与横向主轴同一套「细轨 + 滑块」画法
        if (r.axis == 0 && r.hasXBar) {
            const float radX = r.trackX.size.y * 0.5f;
            drawRoundedRect(dev, r.trackX,
                            Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, 90.0f / 255.0f * alpha), radX);
            Color sxCol = (r.hoverScrollbarX || r.draggingScrollbarX) ?
                Color(c.accent.r, c.accent.g, c.accent.b, 215.0f / 255.0f * alpha) :
                Color(c.tabText.r, c.tabText.g, c.tabText.b, 160.0f / 255.0f * alpha);
            drawRoundedRect(dev, r.sliderX, sxCol, radX);
        }
        // 横向主轴：细轨 + 滑块（无箭头按钮），圆角 = 轨道厚的一半
        if (r.axis == 1) {
            const float rad = r.scrollbarTrack.size.y * 0.5f;
            float trackA = 90.0f / 255.0f * alpha;
            drawRoundedRect(dev, r.scrollbarTrack,
                            Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, trackA), rad);
            Color sliderCol = (r.hoverScrollbar || r.draggingScrollbar) ?
                Color(c.accent.r, c.accent.g, c.accent.b, 215.0f / 255.0f * alpha) :
                Color(c.tabText.r, c.tabText.g, c.tabText.b, 160.0f / 255.0f * alpha);
            drawRoundedRect(dev, r.scrollbarSlider, sliderCol, rad);
            dev->popScissorRect();
            continue;
        }
        // 竖向主轴但本帧没有竖条（只有横条）→ 不画零矩形
        if (!r.hasScrollbar) {
            dev->popScissorRect();
            continue;
        }
        // 轨道（细轨=淡；粗胶囊模板略提亮，保证可见性）
        const float tw = barTrackW(r);
        const float rad = tw * 0.5f;              // 胶囊/细轨统一半宽圆角
        float trackA = (tw > 6.0f * g_uiCtx.scale ? 90.0f : 60.0f) / 255.0f * alpha;
        Color trackCol = Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, trackA);
        drawRoundedRect(dev, r.scrollbarTrack, trackCol, rad);
        // 滑块（hover/拖拽 → accent；否则 tabText）
        Color sliderCol = (r.hoverScrollbar || r.draggingScrollbar) ?
            Color(c.accent.r, c.accent.g, c.accent.b, 205.0f / 255.0f * alpha) :
            Color(c.tabText.r, c.tabText.g, c.tabText.b, 150.0f / 255.0f * alpha);
        drawRoundedRect(dev, r.scrollbarSlider, sliderCol, rad);
        // 两端箭头按钮（模板带按钮；区域覆盖厚度时 btnH 已置 0，自动跳过）
        if (r.btnUp.size.y > 0.0f || r.btnDown.size.y > 0.0f) {
            drawScrollArrowBtn(dev, r.btnUp,   true,  r.hoverBtn == 1, c, alpha, rad);
            drawScrollArrowBtn(dev, r.btnDown, false, r.hoverBtn == 2, c, alpha, rad);
        }
        dev->popScissorRect();   // 与上方 push 配对（每区域独立裁剪）
    }
}

void RegionSystem::endFrame() {
    // 本帧未续期（frameStamp 停留在旧帧）→ 失活（标签切换整组隐藏 / 窗口隐藏）
    for (auto& r : regions_) {
        if (r.frameStamp != frame_) r.active = false;
        if (!r.active) r.hoverScrollbar = false;
    }
    openSeq_.clear();   // 帧级防御：begin/end 没配平也不能把「当前开着谁」带到下一帧
    frame_++;
}

void RegionSystem::removeWindow(int winId) {
    regions_.erase(std::remove_if(regions_.begin(), regions_.end(),
        [winId](const RegionState& r) { return r.winId == winId; }), regions_.end());
}

} // namespace ui