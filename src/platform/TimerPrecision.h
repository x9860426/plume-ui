#pragma once

namespace plat {

// ============================================================
// 进程级高精度定时器作用域（RAII）
// ------------------------------------------------------------
// 存在理由：Windows 默认系统定时器粒度 15.6ms，sleep_until/sleep_for 会被
// 「向上取整到下一个时钟中断」。主循环按 FPS_IDLE=30（33.3ms）节拍睡眠时
// 实测落到 46ms ≈ 21.7fps——目标帧率不达标（不是逻辑错，是定时器精度）。
// 构造期间把粒度提到 ms（默认 1ms，timeBeginPeriod），析构恢复。
//
// 使用约束：
//   - 只在「需要帧率节拍」的进程生命周期内构造（main 入口一个实例即可），
//     不要每帧构造/析构（每次调用都会改系统定时器状态）。
//   - 非 Windows 平台为空实现（Linux/macOS 的 nanosleep 精度本就足够）。
// ============================================================
class TimerPrecision {
public:
    explicit TimerPrecision(unsigned ms = 1);
    ~TimerPrecision();

    TimerPrecision(const TimerPrecision&) = delete;
    TimerPrecision& operator=(const TimerPrecision&) = delete;

    bool     active() const { return active_; }   // 是否真的生效（查询/日志用）
    unsigned ms() const { return ms_; }           // 生效粒度（毫秒）

private:
    unsigned ms_ = 0;
    bool     active_ = false;
};

} // namespace plat
