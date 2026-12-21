#include "Ticker.h"

namespace core {

namespace {
constexpr double kMinInterval = 0.01;   // 再小就是每帧狂派发，按它兜底
constexpr double kMaxAccum    = 3.0;    // 卡顿/切后台回来最多留 3 个间隔，不一口气补很多拍
} // namespace

unsigned Ticker::add(double intervalSec, BeatFn fn, void* user, const char* name) {
    if (!fn) return 0;
    Entry e;
    e.id       = nextId_++;
    e.interval = (intervalSec > kMinInterval) ? intervalSec : kMinInterval;
    e.fn       = fn;
    e.user     = user;
    e.name     = name ? name : "";
    items_.push_back(e);
    return e.id;
}

void Ticker::remove(unsigned id) {
    if (!id) return;
    for (Entry& e : items_) {
        if (e.id == id) { e.dead = true; return; }
    }
}

Beat Ticker::stepOne(Entry& e, double dt) {
    Beat b;
    b.name     = e.name;
    b.interval = e.interval;

    if (dt > 0.0) e.accum += dt;
    if (e.accum < e.interval) {          // 还没到点：只回报剩余时间，不执行
        b.elapsed = e.accum;
        b.left    = e.interval - e.accum;
        return b;
    }
    e.accum -= e.interval;
    if (e.accum > e.interval * kMaxAccum) e.accum = e.interval * kMaxAccum;

    b.fired   = true;
    b.ticks   = 1;
    b.elapsed = e.interval;              // 到点这一刻正好隔了一个间隔

    // 回调里可能 add/remove（脚本回调尤其会），items_ 可能重分配 → e 不能再用。
    // 先把回调要的东西拷到局部，回来按 id 重新找。
    const unsigned id  = e.id;
    BeatFn         fn  = e.fn;
    void*          usr = e.user;
    const double next = fn(usr, b);

    Entry* x = find(id);
    if (!x) return b;                    // 回调里把自己注销了
    if (next > kMinInterval) x->interval = next;
    b.interval = x->interval;
    b.left     = (x->interval > x->accum) ? (x->interval - x->accum) : 0.0;
    return b;
}

Beat Ticker::feed(double dt) {
    Beat all;
    all.name = "all";

    // 引擎时间：只在这里累加（feed(id,dt) 是调用方自己控节奏，不进全局钟）
    if (dt > 0.0) {
        now_ += dt;
        lastDt_ = dt;
    }

    // 快照本轮要推进的 id：回调里任意 add/remove 都不会让遍历失效
    agenda_.clear();
    agenda_.reserve(items_.size());
    for (const Entry& e : items_) if (!e.dead) agenda_.push_back(e.id);

    double minLeft = -1.0;
    double minInterval = 0.0;
    for (unsigned id : agenda_) {
        Entry* e = find(id);
        if (!e) continue;
        const Beat b = stepOne(*e, dt);
        if (b.fired) {
            all.fired = true;
            all.ticks += b.ticks;
        }
        // 整体反馈报「最早要到点的那个任务」：调用方据此知道下一次派发还剩多久
        if (minLeft < 0.0 || b.left < minLeft) {
            minLeft = b.left;
            minInterval = b.interval;
        }
    }
    all.interval = minInterval;
    all.left     = (minLeft < 0.0) ? 0.0 : minLeft;
    reap();
    return all;
}

Beat Ticker::feed(unsigned id, double dt) {
    if (!id) return Beat{};
    Entry* e = find(id);
    if (!e) return Beat{};
    const Beat b = stepOne(*e, dt);
    reap();
    return b;
}

Ticker::Entry* Ticker::find(unsigned id) {
    for (Entry& e : items_) if (e.id == id && !e.dead) return &e;
    return nullptr;
}

void Ticker::reap() {
    size_t w = 0;
    for (size_t i = 0; i < items_.size(); ++i) {
        if (!items_[i].dead) items_[w++] = items_[i];
    }
    items_.resize(w);
}

int Ticker::count() const {
    int n = 0;
    for (const Entry& e : items_) if (!e.dead) ++n;
    return n;
}

bool Ticker::empty() const { return count() == 0; }

Ticker& ticker() {
    static Ticker t;   // 进程级唯一实例：整局游戏只有这一份计数
    return t;
}

Beat pump(double dt) { return ticker().feed(dt); }

} // namespace core
