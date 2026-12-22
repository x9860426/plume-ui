#pragma once
// ============================================================
// 内置 Space 声明（每个 Space 一个 cpp）
// 新增一个 Space：新建 1 个 cpp 定义 const SpaceType + 在本头加一行 extern +
// 在 SpaceRegistry.cpp 的 registerBuiltinSpaces() 里加一行 REGISTER_SPACE。
// ============================================================
#include "SpaceRegistry.h"

namespace ui {
namespace screen {

extern const SpaceType kSpaceImeTest;  // "ime.test" ：IME 中文输入测试页（P3.2 手工验收：--content ime_test）

} // namespace screen
} // namespace ui