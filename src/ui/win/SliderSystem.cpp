// AI生成
//= 滑动条系统的唯一实现（见 SliderSystem.h 的收编说明）
#include "SliderSystem.h"
#include "WinControls.h"
#include "UiContext.h"
#include <algorithm>

namespace ui {

SliderSystem g_sliders;

namespace {
constexpr float kHitPadY = 6.0f;   // 命中带在槽上下各放宽（×scale），行内空白也能按
}

SliderSystem::Entry* SliderSystem::findOrCreate(WindowInstance& win, const char* id) {
    const std::string key = id ? id : "";
    for (auto& e : items_) {
        if (e.winId == win.id && e.id == key) return &e;
    }
    Entry e;
    e.winId = win.id;
    e.id = key;
    items_.push_back(e);
    return &items_.back();
}

void SliderSystem::writeValue(Entry& e, const Vec2& m) {
    if (!e.target) return;
    *e.target = wctl::sliderValueAt(e.groove, m.x);
}

SliderHandle SliderSystem::draw(RenderDevice* dev, WindowInstance& win,
                                const SliderRequest& req, float alpha) {
    SliderHandle h;
    if (!dev) return h;
    Entry* e = findOrCreate(win, req.id);
    // 本帧声明：几何/落点/缩放取最新，跨帧只留 hover/dragging
    const bool wasDragging = e->dragging && e->active;
    if (!wasDragging) e->dragging = false;   // 上帧断了就复位
    e->groove = req.groove;
    e->target = req.target;
    e->zoom = req.zoom;
    e->disabled = req.disabled;
    e->frameStamp = frame_;
    e->active = true;

    float t = req.value;
    if (e->target) t = *e->target;           // 拖动中业务传的是旧值，真值在 target
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    // 绘制风格：request 指定则临时覆盖全局（画完立刻还原，不污染其它滑条）
    const int prevStyle = g_uiCtx.sliderStyle;
    if (req.style >= 0) g_uiCtx.sliderStyle = req.style;
    wctl::drawSlider(dev, req.groove, t, (e->hover || e->dragging) && !req.disabled,
                     alpha, req.zoom);
    g_uiCtx.sliderStyle = prevStyle;

    h.valid = true;
    h.hover = e->hover;
    h.dragging = e->dragging;
    h.t = t;
    return h;
}

bool SliderSystem::handlePress(WindowInstance& win, const Vec2& m) {
    const float pad = kHitPadY * g_uiCtx.scale;
    Entry* hitE = nullptr;
    // 两遍命中：先按精确槽矩形，再退一步用上下放宽带。
    //   命中的那一条独占本次按下，相邻两条谁也别抢。
    for (int pass = 0; pass < 2 && hitE == nullptr; ++pass) {
        for (auto& e : items_) {
            if (e.winId != win.id || !e.active || e.disabled || !e.target) continue;
            if (e.groove.size.x <= 0.0f || e.groove.size.y <= 0.0f) continue;
            Rect hit = e.groove;
            if (pass == 1) {
                hit.pos.y -= pad;
                hit.size.y += pad * 2.0f;
            }
            if (!hit.contains(m)) continue;
            hitE = &e;
            break;
        }
    }
    if (!hitE) return false;

    // 同一时刻只允许一条在拖：先把本窗口所有残留拖动态清掉。
    //   以前漏掉 release（鼠标在窗外松开 / 窗口切页）会留下僵尸 dragging，
    //   而 handleDrag 又是「翻到第一条 dragging 就写」，结果拖 A 却改了 B。
    for (auto& e : items_) {
        if (e.winId == win.id) e.dragging = false;
    }
    hitE->dragging = true;
    hitE->hover = true;
    activeWin_ = win.id;
    activeKey_ = hitE->id;
    writeValue(*hitE, m);
    return true;
}

bool SliderSystem::handleDrag(WindowInstance& win, const Vec2& m) {
    // 只跟随「按下时抓住的那一条」，不再靠「第一条 dragging」猜
    if (activeKey_.empty() || activeWin_ != win.id) return false;
    for (auto& e : items_) {
        if (e.winId != win.id || e.id != activeKey_) continue;
        if (!e.active || !e.target) { activeKey_.clear(); activeWin_ = 0; return false; }
        writeValue(e, m);
        return true;
    }
    activeKey_.clear();   // 条目没了（换页/窗口重开）：别拿旧 id 继续写
    activeWin_ = 0;
    return false;
}

void SliderSystem::handleRelease(WindowInstance& win, const Vec2& m) {
    (void)m;
    for (auto& e : items_) {
        if (e.winId == win.id) e.dragging = false;
    }
    if (activeWin_ == win.id) {
        activeKey_.clear();
        activeWin_ = 0;
    }
}

void SliderSystem::updateHover(WindowInstance& win, const Vec2& m) {
    const float pad = kHitPadY * g_uiCtx.scale;
    for (auto& e : items_) {
        if (e.winId != win.id) continue;
        if (!e.active || e.disabled) { e.hover = false; continue; }
        Rect hit = e.groove;
        hit.pos.y -= pad;
        hit.size.y += pad * 2.0f;
        e.hover = hit.contains(m);
    }
}

void SliderSystem::endFrame() {
    // 本帧没被 draw 续期 → 失活（拖动跟随一并停），并彻底移除（窗口关了不占状态）
    items_.erase(std::remove_if(items_.begin(), items_.end(),
                                [this](const Entry& e) { return e.frameStamp != frame_; }),
                 items_.end());
    // 按住的那条被回收（窗口关了 / 这帧没画）→ 活动态一起清，别留悬空 id
    if (!activeKey_.empty()) {
        bool alive = false;
        for (const auto& e : items_) {
            if (e.winId == activeWin_ && e.id == activeKey_) { alive = true; break; }
        }
        if (!alive) {
            activeKey_.clear();
            activeWin_ = 0;
        }
    }
    frame_++;
}

void SliderSystem::removeWindow(int winId) {
    items_.erase(std::remove_if(items_.begin(), items_.end(),
                                [&](const Entry& e) { return e.winId == winId; }),
                 items_.end());
    if (activeWin_ == winId) {
        activeKey_.clear();
        activeWin_ = 0;
    }
}

float SliderSystem::valueOf(int winId, const char* id) const {
    const std::string key = id ? id : "";
    for (const auto& e : items_) {
        if (e.winId == winId && e.id == key) return e.target ? *e.target : 0.0f;
    }
    return 0.0f;
}

bool SliderSystem::isActive(int winId, const char* id) const {
    if (activeKey_.empty() || activeWin_ != winId) return false;
    return activeKey_ == (id ? id : "");
}

const char* SliderSystem::activeId(int winId) const {
    return (activeWin_ == winId) ? activeKey_.c_str() : "";
}

} // namespace ui
