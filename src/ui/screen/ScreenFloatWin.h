#pragma once
// ============================================================
// Screen 骨架 · 共享窗口（P2.3）
// 悬浮窗 "screen_float" 的内容区 = 一套 Screen（同 Screen/Area/Strip/Space + 分割线），
// 不另写整页 content handler；共享模式开时与本页同类型 Area 共用同一个 Space 实例（一份状态）。
// 注册 = 动态窗口配置一条 + 处理器一条（RegisterBusinessHandlers 调 screenRegisterFloatingWindow）。
// ============================================================
namespace ui {
namespace screen {

void screenRegisterFloatingWindow();
void screenFloatSplitForCheck();   // 验证入口（--floatsplit）：对悬浮窗共享窗口内部分支执行一次 splitArea（同拆分按钮路径）

} // namespace screen
} // namespace ui