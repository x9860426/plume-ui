#pragma once
// ============================================================
// 内置 Space 声明（每个 Space 一个 cpp）
// 新增一个 Space：新建 1 个 cpp 定义 const SpaceType + 在本头加一行 extern +
// 在 SpaceRegistry.cpp 的 registerBuiltinSpaces() 里加一行 REGISTER_SPACE。
// 共享窗（WindowConfig 标了 WIN_SHARED）：不用手写 Space —— registerSharedWindowSpaces()
//   按配置表自动登记，id = sharedWindowSpaceId(配置 id)（"win." + 窗配置 id）。
// ============================================================
#include "SpaceRegistry.h"
#include <string>

namespace ui {
namespace screen {

extern const SpaceType kSpaceImeTest;  // "ime.test" ：IME 中文输入测试页（P3.2 手工验收：--content ime_test）

// ---- 共享窗 Space（SpaceSharedWin.cpp：配置表驱动，WINDOW_CONFIGS / g_dynamicConfigs 里带 WIN_SHARED 的窗）----
// Space id 单源：前缀 "win." + 窗配置 id（例：debug_settings → "win.debug_settings"）。
std::string sharedWindowSpaceId(const char* cfgId);
// 按窗配置表登记共享窗 Space（幂等：已登记过的 id 跳过；内置 Space 登记 / 动态悬浮窗注册时调）
void registerSharedWindowSpaces();

// ---- 底页 Space（SpaceAppContent.cpp：配置表驱动，AppContent 注册表里的每个底页自动登记 "app.<底页名>"）----
// Space id 单源：前缀 "app." + 底页名（例：main → "app.main" / ime_test → "app.ime_test"）。
// 每区一份独立「模拟底」：内嵌子窗口跑该 AppContent + 它自己的悬浮窗层，可交互。
std::string appContentSpaceId(const char* contentName);
// 按 AppContent 注册表登记底页 Space（幂等：已登记过的 id 跳过；内置 Space 登记时调）
void registerAppContentSpaces();

} // namespace screen
} // namespace ui