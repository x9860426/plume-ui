#pragma once
// ============================================================
// 通用上下文菜单（全项目唯一菜单实现）
//
// 右键菜单只该有一套几何/配色/命中：项表由调用方给，选中后回传 op，
// 菜单本身不认识任何业务（不认识文件、不认识页面）。
// 现存 file_menu（文件树右键）与本模块 page_menu（页面卡片右键）都走这里；
// 新增菜单 = 配置表加一条窗 + 打开前 setItems()，禁止再写第二套行高/悬停。
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"
#include <functional>
#include <string>
#include <vector>

namespace ui {
namespace ctxmenu {

struct Item {
    std::string label;          // 菜单文案（UTF-8）
    int  op = -1;               // 操作码（由调用方解释）
    bool enabled = true;        // 灰项：画暗、点了不执行（仍收起菜单）
    bool separatorAbove = false;// 这一项上方画一条分隔线（分组用）
};

// 打开菜单前调用（与窗口配置的项数一致；窗高 = 行高 × 项数）
void setItems(std::vector<Item> items, std::function<void(int op)> onPick);

// 菜单窗高（逻辑像素）：行高 26 × 项数（配置表 defaultH 用这个值）

// 处理器（file_menu / page_menu 共用）
void render(RenderDevice* dev, WindowInstance& win, float alpha);
bool click(WindowInstance& win, const Vec2& m);
void hover(WindowInstance& win, const Vec2& m);

}   // namespace ctxmenu
}   // namespace ui
