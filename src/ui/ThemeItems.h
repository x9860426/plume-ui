#pragma once
// ============================================================
// 系统配色项表（主题色「编号 ↔ 名字 ↔ ThemeColors 成员」唯一一份）—— 2026-12-14 新增
//
// 归属：**UI 引擎层**（`src/ui/ThemeItems.*`，编进 `ui_engine`，与 Theme.h 同级）。
// 为什么搬到引擎：这张表描述的是「Theme.h 里哪些字段算一个可选色项」，
// 那是引擎自己的事；原先它埋在业务页 `WinHandlers_ThemeStudio.cpp` 的 `studio::kColorItems`，
// 导致引擎层（字体标记 `ui::markText` 的 `[#n]`）想按编号取色只能再抄一张表 —— 第二套。
// 现在只有这一张：主题工作室的色块网格、颜色选择器的「系统配色」页、
// 元素属性面板的主题色令牌、字体标记 `[#…]` 全部经这里取值。
//
// 编号口径（与颜色参数串 `t:<n>` 完全一致，全工程一个约定）：
//   n = 下标 + 1，即 `[#1]` = 第 1 项 = 背景色1。0 号不表示任何色项。
// ============================================================
#include "Theme.h"

namespace ui {
namespace theme {

// 一个可编辑/可引用的主题色项：显示名 + 指向 ThemeColors 成员的指针（零硬编码颜色）
struct ColorItem {
    const char* name;                 // 显示名（主题工作室列表、`[#名字]` 都认它）
    Color ThemeColors::*ptr;          // 目标颜色成员
};

int                colorItemCount();
const ColorItem*   colorItemAt(int itemIndex);            // 越界 → nullptr
const char*        colorItemName(int itemIndex);          // 越界 → ""
Color ThemeColors::*colorItemMember(int itemIndex);       // 越界 → nullptr
Color              colorItemValueAt(const ThemeColors& c, int itemIndex);  // 越界 → 白
Color              colorItemValue(int itemIndex);         // 当前主题现查
// 按名字查编号（`[#强调色]` 用）：整串相等即命中；找不到返回 -1。
// 不做模糊匹配 —— 打错一个字宁可原样显示标签，也不悄悄换个颜色。
int                colorItemFind(const char* name);

// 12 个分组（主题工作室色块网格 / 选择器「系统配色」页排版用；同表驱动）
int         colorGroupCount();
const char* colorGroupName(int groupIndex);
int         colorGroupStart(int groupIndex);   // 该组首项下标
int         colorGroupSize(int groupIndex);    // 该组项数

} // namespace theme
} // namespace ui