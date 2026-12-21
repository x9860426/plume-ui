#pragma once
// ============================================================
// 引擎节拍计数器（core，不是 UI）—— 2026-12-13 收编
//
// 全工程唯一的「每隔 N 秒做一次」实现。
// 以前各个系统自己写 `double accum_; accum_ += dt; if (accum_ < interval) return;`
// —— 同一段计时逻辑散在各处，谁也不知道别人的节拍，也没法从外部观测「拍子在不在走」。
//
// 现在只有这一处：申请一张票 + 一个回调，每帧统一 feed(dt)，系统负责计时与派发。
//   · feed() 每次调用都返回 Beat 反馈：这一拍跑没跑、隔了多久、下一拍还剩多久；
//   · 回调里拿到的也是同一个 Beat，需要自定义间隔的系统直接 return 下一拍的秒数。
//
// 用法（扩展只声明意图，过程交系统）：
//     auto t = g_ticks.add(1.0, &onBeat, user, "fluid");
//     g_ticks.feed(t, dt);      // 每帧一次；返回值即反馈
//     g_ticks.remove(t);        // 不需要了
// ============================================================
#include <vector>

namespace core {

// 一次派发的反馈。调用方据此判断「刚跑没跑、下一拍还等多久」，不必自己再存时间。
struct Beat {
    bool        fired    = false;   // 本次是否真的到点并执行了回调
    int         ticks    = 0;       // 本次执行了几拍（卡顿后最多补 1 拍）
    double      interval = 0.0;     // 该任务当前间隔（秒）
    double      elapsed  = 0.0;     // 距上次执行过了多久（秒）
    double      left     = 0.0;     // 距下次执行还剩多久（秒，>= 0）
    const char* name     = "";      // 注册名（诊断用）
};

// 节拍回调：执行一拍；返回值 = 下一拍想要的间隔（<= 0 表示沿用当前间隔）。
using BeatFn = double (*)(void* user, const Beat& b);

class Ticker {
public:
    // 注册节拍任务，返回稳定 id（0 = 参数不合法，未注册）
    unsigned add(double intervalSec, BeatFn fn, void* user, const char* name);
    // 注销（id 无效时静默）
    void remove(unsigned id);

    // 每帧唯一入口：推进全部任务，返回整体反馈（逐个任务的反馈在回调里）
    Beat feed(double dt);
    // 只推进一个任务（想自己控节奏的系统用），同样返回反馈
    Beat feed(unsigned id, double dt);

    int  count() const;
    bool empty() const;

    // 引擎时间（秒）：自进程第一帧起累计的已推进时间（只由 feed(dt) 全量推进累加）。
    // 给想「自己攒计数器」的调用方读用（脚本 ticker.now()、需要按时间戳差值判断的系统）。
    double now() const { return now_; }
    // 最近一次全量 feed 的 dt（脚本 ticker.dt()，自己攒时直接用）。
    double lastDt() const { return lastDt_; }

private:
    struct Entry {
        unsigned    id       = 0;
        double      interval = 1.0;
        double      accum    = 0.0;   // 已累积的真实时间（秒）
        BeatFn      fn       = nullptr;
        void*       user     = nullptr;
        const char* name     = "";
        bool        dead     = false;
    };
    Beat stepOne(Entry& e, double dt);
    void reap();                      // 清掉已注销的条目（不在遍历中擦除）
    Entry* find(unsigned id);

    std::vector<Entry>   items_;
    std::vector<unsigned> agenda_;   // 本轮要推进的 id 快照（回调里可任意 add/remove）
    unsigned nextId_ = 1;
    double   now_    = 0.0;          // 引擎累计时间（feed(dt) 全量推进时累加）
    double   lastDt_ = 0.0;          // 最近一次全量 feed 的步长
};

// ---- 进程级唯一实例 ----
// 引擎只有一个计数器：任何 C++ 系统、任何 Lua 脚本都往这里挂任务，别自己再 new 一个。
// 谁想「每隔 N 秒做一次」都走它（液体、诊断、脚本 ticker.every）。
Ticker& ticker();

// 每帧调一次（引擎主循环，AppWindow::frame）：推进全局计数器，返回整体反馈。
Beat pump(double dt);

} // namespace core
