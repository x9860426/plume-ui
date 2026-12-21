// AI生成
//= 触点绑定系统的唯一实现（说明见 TouchSystem.h）
#include "TouchSystem.h"
#include "UiContext.h"
#include <algorithm>
#include <cmath>

namespace ui {

TouchSystem g_touch;

// ---------------- 内部 ----------------

TouchSystem::Zone* TouchSystem::findZone(int key) {
    for (auto& z : zones_) if (z.key == key) return &z;
    return nullptr;
}

const TouchSystem::Zone* TouchSystem::findZone(int key) const {
    for (const auto& z : zones_) if (z.key == key) return &z;
    return nullptr;
}

int TouchSystem::contactIndex(std::uint64_t id) const {
    if (id == 0) return -1;
    for (int i = 0; i < (int)contacts_.size(); ++i)
        if (contacts_[i].id == id) return i;
    return -1;
}

// 空闲区域按优先级挑触点：一个触点只归一个区域，高优先级挑完低优先级才轮到
void TouchSystem::assignFree() {
    if (contacts_.empty() || zones_.empty()) return;

    bool used[kTouchMaxContacts] = {};
    const int cn = (int)contacts_.size();
    for (const auto& z : zones_) {
        if (!z.bound) continue;
        const int i = contactIndex(z.bound);
        if (i >= 0 && i < kTouchMaxContacts) used[i] = true;
    }

    order_.clear();
    for (int i = 0; i < (int)zones_.size(); ++i) {
        const Zone& z = zones_[i];
        if (z.bound) continue;
        if (z.rect.size.x <= 0.0f || z.rect.size.y <= 0.0f) continue;   // 停用
        order_.push_back(i);
    }
    std::sort(order_.begin(), order_.end(), [this](int a, int b) {
        const Zone& za = zones_[a];
        const Zone& zb = zones_[b];
        if (za.priority != zb.priority) return za.priority > zb.priority;  // 大者先挑
        return za.key < zb.key;                                             // 同档按 key 定序（可复现）
    });

    for (int idx : order_) {
        Zone& z = zones_[idx];
        for (int i = 0; i < cn; ++i) {
            if (used[i]) continue;
            if (!z.rect.contains(contacts_[i].pos)) continue;
            used[i] = true;
            z.bound = contacts_[i].id;
            z.p.reset();
            z.p.id = z.bound;
            z.p.active = true;
            z.p.began = true;
            z.p.start = z.p.pos = z.p.prev = contacts_[i].pos;
            break;
        }
    }
}

// ---------------- 对外 ----------------

void TouchSystem::beginFrame(const TouchContact* contacts, int count) {
    ++frame_;
    contacts_.clear();
    if (contacts && count > 0) {
        const int n = std::min(count, kTouchMaxContacts);
        contacts_.insert(contacts_.end(), contacts, contacts + n);
    }

    const float scale = (g_uiCtx.scale > 0.0f) ? g_uiCtx.scale : 1.0f;
    const float slop = kTouchTapSlop * scale;

    for (auto& z : zones_) {
        // 上一帧的「刚抬起/点按」只活一帧，这里统一收掉
        if (!z.bound) {
            if (z.p.ended || z.p.tap) z.p.reset();
            else { z.p.active = false; z.p.began = false; z.p.moved = false; z.p.delta = Vec2(); }
            continue;
        }

        const bool disabled = (z.rect.size.x <= 0.0f || z.rect.size.y <= 0.0f);
        const int  i = contactIndex(z.bound);
        if (disabled || i < 0) {
            // 抬指 / 区域停用：解绑。区域停用不结算点按（手指是被窗口抢走的，不是点按）
            z.p.active = false;
            z.p.began = false;
            z.p.ended = true;
            z.p.tap = (!disabled && i < 0 && !z.p.moved);
            z.p.delta = Vec2();
            z.p.id = 0;
            z.bound = 0;
            continue;
        }

        z.p.began = false;
        z.p.ended = false;
        z.p.tap = false;
        z.p.prev = z.p.pos;
        z.p.pos = contacts_[i].pos;
        z.p.delta = z.p.pos - z.p.prev;
        if (!z.p.moved) {
            const float dx = z.p.pos.x - z.p.start.x;
            const float dy = z.p.pos.y - z.p.start.y;
            if (std::fabs(dx) + std::fabs(dy) > slop) z.p.moved = true;
        }
        z.p.active = true;
    }

    assignFree();
}

void TouchSystem::declare(int key, const Rect& rect, int priority) {
    Zone* z = findZone(key);
    if (!z) {
        Zone nz;
        nz.key = key;
        zones_.push_back(nz);
        z = &zones_.back();
    }
    z->rect = rect;
    z->priority = priority;
    z->stamp = frame_;
}

const TouchPointer& TouchSystem::pointer(int key) const {
    const Zone* z = findZone(key);
    return z ? z->p : none_;
}

void TouchSystem::endFrame() {
    zones_.erase(std::remove_if(zones_.begin(), zones_.end(),
                                [this](const Zone& z) { return z.stamp != frame_; }),
                 zones_.end());
}

void TouchSystem::clear() {
    zones_.clear();
    contacts_.clear();
    order_.clear();
}

float TouchSystem::pinchSpan() const {
    if (contacts_.size() < 2) return 0.0f;
    const Vec2 d = contacts_[1].pos - contacts_[0].pos;
    return std::sqrt(d.x * d.x + d.y * d.y);
}

} // namespace ui
