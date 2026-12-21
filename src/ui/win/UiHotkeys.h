#pragma once
// AI生成
// ============================================================
// UI 层热键表（热键归 UI 管，不写在引擎里）
//
// 2026-11-19 用户拍板：引擎侧不再自带硬编码快捷键（F2/F3/F4/F11/Esc 已从
// AppWindow::buildKeyBindings 清空）。键位改由 UI 层提供一张表，引擎只保留
// KeyRouter 机制与调用点——「谁管键位」从代码位置变成数据归属，判定逻辑没变。
//
// 表内容 = 应用能力（悬浮窗 / 主题 / 全屏 / 返回），不涉及游戏内核：
//   F2 / F4 → 设置悬浮窗（开则关、未开则开）
//   F3      → 主题循环（只 start/game/base 三底）
//   F11     → 全屏切换
//   Esc     → 关最上层悬浮窗；没有窗时关存档页；再没有则不接（留给内容页，
//             例如沙盒世界里的 Esc 是回主页，由 GameContent 自己处理）
// ============================================================
#include <vector>

#include "KeyRouter.h"

namespace ui {

class AppWindow;

// 建表（AppWindow 启动时调一次）：返回 UI 层统一键表
std::vector<KeyBinding> buildUiKeyTable(AppWindow* app);
std::vector<KeyBinding> buildBusinessKeyTable(AppWindow* app);

} // namespace ui
