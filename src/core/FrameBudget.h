#pragma once
// ============================================================
// 帧预算系统（申请制 + 分区空闲 + 阶梯降帧 + 最高需求优先）
//
// 一、申请制（谁要降帧谁申请）
//   FrameRequest{ maxFps 活跃上限, minFps 空闲下限, stepFps 每档降幅 }
//   · 申请了（maxFps>0 或 minFps>0）→ 按申请值走阶梯；
//   · 未申请（0/0）→ **活跃时跟随底 UI 的活跃上限**，空闲时不表态。
//     这条是「拖滑条被降到 3fps」的修复：主界面有 {60,3} 的申请，鼠标压在
//     悬浮窗上时主界面按分区空闲降到 3；若未申请的窗此时「不表态」，整机就
//     被拖到 3fps（333ms 一帧，滑条一格一格跳）。跟随底 UI 上限后，默认窗
//     的活跃手感与主界面一致，又不擅自把整机拉到不限（省电语义保留）。
//
// 二、分区空闲（方案 1，开关 g_uiCtx.regionIdle）
//   活跃度按「区域」独立记账：key = 0 是底 UI（主界面），key = 窗口实例 id
//   是各悬浮窗。鼠标压在谁身上/拖谁/点谁，才算谁活跃（markActive）；
//   没被碰的区域**不会被别的区域的鼠标唤醒**，按自己的空闲时长独立走阶梯。
//   开关关闭 = 退回全局口径（任一区域活跃 → 全体活跃）。
//
// 三、阶梯降帧（预测式）
//   静默 IDLE_SEC 起，每 STEP_SEC 降 stepFps 档，直到 minFps。
//   上限申请为 0（不限）时，阶梯从 BASE_FPS 往下探。
//
// 四、最高需求优先（方案 2 的语义基础）
//   整机节拍 = max(各区域目标)（loopTargetFps）：
//   任一区域申请「不限/更高」，整机就跟它跑满，其余区域按自身速率让步
//   （它们的动画/状态仍按自己的下限推进，不抢节拍）。
//
// 使用纪律：申请是电平语义，每个渲染帧重报一次（beginFrame→request…→
// endFrame），本轮没再申请的项自动失效；脏活只有主循环一处消费。
// ============================================================

#include <chrono>
#include <map>

namespace core {

// ====== 单个申请者的帧预算 ======
// maxFps 取值语义：
//   > 0  → 活跃期最多这么多帧（上限）
//   = 0  → 不限（完全运行）
//   < 0  → **明确要求不限**：只要本区域活跃，整机就跑满（高帧需求优先，
//          其余区域按自身目录让步）——「游戏视图」这类窗用这个
struct FrameRequest {
    int maxFps  = 0;   // 活跃上限：0 = 不限（但需靠别人给节奏），<0 = 明确抢占满帧
    int minFps  = 0;   // 空闲下限：0 = 不降帧
    int stepFps = 0;   // 每档降幅：0 = 用 FrameGovernor::STEP_FPS
};

// ====== 帧预算登记表（每个应用窗口一份） ======
class FrameGovernor {
public:
    // ---- 阶梯参数（单源常量，勿在调用侧重复写数字）----
    static constexpr double IDLE_SEC = 2.0;   // 静默多久开始降帧（秒）
    static constexpr double STEP_SEC = 1.0;   // 每档停留时长（秒）
    static constexpr int    STEP_FPS = 10;    // 每档降幅（帧/秒）
    static constexpr int    BASE_FPS = 60;    // 上限不限时，阶梯起点帧率
    static constexpr int    KEY_BASE = 0;     // 底 UI（主界面）key（窗口 id 从 1 起）

    // ---- 帧内收集（电平语义）----
    void beginFrame();                              // 帧首：采样时钟 + 开新一轮
    void request(int key, const FrameRequest& r);   // 申请/更新（同 key 覆盖）
    void markActive(int key);                       // 该区域有交互/画面在变 → 空闲清零
    void endFrame();                                // 帧尾：清理本轮未申请且长期空闲的项
    void clear();                                   // 全部清空（应用重建时）

    bool empty() const { return items_.empty(); }
    size_t count() const { return items_.size(); }

    // ---- 查询 ----
    double idleSec(int key) const;     // 该区域空闲时长（秒；无记录返回极大值）
    bool   hasRequest(int key) const;  // 该 key 是否申请过（0/0 视为未申请）

    // ---- 目标帧率 ----
    // 单区域目标（perRegion=false 时用全局最短空闲 = 旧的全局口径）
    int targetFps(int key, bool allowIdleStep, bool perRegion) const;
    // 整机节拍：max(各区域目标)，0 = 不限。任一区域要更高 → 整机跟它跑
    int loopTargetFps(bool allowIdleStep, bool perRegion) const;

    // ---- 聚合（调试/展示用）----
    int activeMax() const;   // 0 = 不限
    int idleFloor() const;   // 0 = 不降帧
    int stepFps() const;     // >0

private:
    static int ladderFor(const FrameRequest& r, double idle, bool allowIdleStep, int defStep);
    double globalIdle() const;   // 全局口径：所有区域里的最短空闲
    int    baseActiveCeil() const; // 底 UI 的活跃上限（0 = 不限）；未申请也视为不限

    struct Item {
        FrameRequest req;
        unsigned     gen = 0;         // 收集代（endFrame 清理用）
        double       lastActive = 0;  // 最后一次活跃时刻（秒，进程时钟）
    };
    std::map<int, Item> items_;
    unsigned gen_ = 0;
    double   now_ = 0;                // 本帧时钟（beginFrame 采样）
};

} // namespace core
