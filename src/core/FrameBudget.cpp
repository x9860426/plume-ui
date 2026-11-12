#include "core/FrameBudget.h"

#include <algorithm>
#include <limits>

namespace core {

namespace {
// 进程时钟（秒）：steady_clock 起点做零，全表共用一个时基
double clockSec() {
    using namespace std::chrono;
    static const steady_clock::time_point t0 = steady_clock::now();
    return duration<double>(steady_clock::now() - t0).count();
}
} // namespace

void FrameGovernor::beginFrame() {
    now_ = clockSec();
    ++gen_;   // 新一轮收集：本轮 request 的项打新代，未申请的项在 endFrame 清理
}

void FrameGovernor::request(int key, const FrameRequest& r) {
    Item& it = items_[key];
    const bool fresh = (it.gen == 0);
    it.req = r;
    it.gen = gen_;
    // 首次登记即视为刚活跃（新开的窗不该一上来就被判空闲）
    if (fresh) it.lastActive = now_;
}

// 活跃时刻用**实时时钟**而不是 now_：now_ 是上一帧 beginFrame 采样的旧值，
// 低帧率下（3fps）它比真实时间落后最多 333ms——刚点过的区域会被算成
// 「已经空闲 300ms」，阶梯判定与调试读数都会偏。
void FrameGovernor::markActive(int key) { items_[key].lastActive = clockSec(); }

void FrameGovernor::endFrame() {
    for (auto it = items_.begin(); it != items_.end();) {
        const bool claimed = (it->second.gen == gen_);
        const double idle = now_ - it->second.lastActive;
        // 本轮没再申请、且已经空闲很久 → 彻底剔除（窗口关了不会无限攒条目）
        if (!claimed && idle > 30.0) it = items_.erase(it);
        else ++it;
    }
}

void FrameGovernor::clear() { items_.clear(); }

double FrameGovernor::idleSec(int key) const {
    auto it = items_.find(key);
    if (it == items_.end()) return std::numeric_limits<double>::max();
    return std::max(0.0, now_ - it->second.lastActive);
}

bool FrameGovernor::hasRequest(int key) const {
    auto it = items_.find(key);
    if (it == items_.end()) return false;
    return it->second.req.maxFps != 0 || it->second.req.minFps > 0;
}

double FrameGovernor::globalIdle() const {
    if (items_.empty()) return std::numeric_limits<double>::max();
    double m = std::numeric_limits<double>::max();
    for (const auto& kv : items_) m = std::min(m, std::max(0.0, now_ - kv.second.lastActive));
    return m;
}

int FrameGovernor::activeMax() const {
    if (items_.empty()) return 0;          // 无申请 = 完全运行
    int m = 0;
    for (const auto& kv : items_) {
        const int v = kv.second.req.maxFps;
        if (v <= 0) return 0;              // 任一不限 → 整体不限
        if (v > m) m = v;
    }
    return m;
}

int FrameGovernor::idleFloor() const {
    if (items_.empty()) return 0;
    int m = 0;
    bool any = false;
    for (const auto& kv : items_) {
        const int v = kv.second.req.minFps;
        if (v <= 0) return 0;              // 任一「不降」→ 整体不降
        if (!any || v > m) m = v;          // 取最强要求（不允许低于任何人下限）
        any = true;
    }
    return any ? m : 0;
}

int FrameGovernor::stepFps() const {
    int m = 0;
    for (const auto& kv : items_) m = std::max(m, kv.second.req.stepFps);
    return m > 0 ? m : STEP_FPS;
}

int FrameGovernor::ladderFor(const FrameRequest& r, double idle, bool allowIdleStep, int defStep) {
    const bool demandFull = (r.maxFps < 0);         // 明确抢占满帧（高帧需求优先）
    if (r.maxFps == 0 && r.minFps <= 0) return 0;   // 未申请 → 完全运行
    if (!allowIdleStep) return demandFull ? 0 : r.maxFps;
    if (r.minFps <= 0) return demandFull ? 0 : r.maxFps;
    if (idle < IDLE_SEC) return demandFull ? 0 : r.maxFps;   // 活跃期：-1 = 不限

    const int start = (r.maxFps > 0) ? r.maxFps : BASE_FPS;
    int floorF = std::min(r.minFps, start);
    const int step = (r.stepFps > 0) ? r.stepFps : defStep;
    const int steps = 1 + (int)((idle - IDLE_SEC) / STEP_SEC);
    int f = start - steps * step;
    if (f < floorF) f = floorF;
    return f;
}

int FrameGovernor::baseActiveCeil() const {
    auto it = items_.find(KEY_BASE);
    if (it == items_.end()) return 0;          // 底 UI 未申请 → 不限
    const int v = it->second.req.maxFps;
    return v > 0 ? v : 0;                      // 0 / 负数 = 不限
}

int FrameGovernor::targetFps(int key, bool allowIdleStep, bool perRegion) const {
    auto it = items_.find(key);
    if (it == items_.end()) return 0;
    const double idle = perRegion ? idleSec(key) : globalIdle();
    const FrameRequest& r = it->second.req;
    // 未申请（0/0）且活跃 → 跟随底 UI 上限；空闲 → 不表态（0）
    if (r.maxFps == 0 && r.minFps <= 0)
        return idle < IDLE_SEC ? baseActiveCeil() : 0;
    return ladderFor(r, idle, allowIdleStep, stepFps());
}

int FrameGovernor::loopTargetFps(bool allowIdleStep, bool perRegion) const {
    if (items_.empty()) return 0;
    const double gidle = globalIdle();
    const int baseCeil = baseActiveCeil();
    int best = 0;
    bool any = false;
    for (const auto& kv : items_) {
        const FrameRequest& r = kv.second.req;
        const double idle = perRegion ? std::max(0.0, now_ - kv.second.lastActive) : gidle;
        int t;
        if (r.maxFps == 0 && r.minFps <= 0) {
            // 未申请者（默认悬浮窗）：活跃时跟随底 UI 上限，空闲时不表态。
            // 不参与 max 的话，「主界面按分区空闲降到 3fps」会把正在拖滑条的
            // 悬浮窗一起拖到 3fps —— 这正是「我明明交互了却没升帧」的来源。
            if (idle >= IDLE_SEC) continue;
            t = baseCeil;
        } else {
            t = ladderFor(r, idle, allowIdleStep, stepFps());
        }
        if (t <= 0) return 0;                            // 任一区域要「不限」→ 整机跑满
        if (!any || t > best) { best = t; any = true; }
    }
    return any ? best : 0;
}

} // namespace core
