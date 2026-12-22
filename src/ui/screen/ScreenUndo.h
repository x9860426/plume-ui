// AI生成
#pragma once
// ============================================================
// Screen 布局操作的撤销/重做包装（P3.4）
// 原语（maximizeArea/splitArea/mergeArea/setSplitRatio）仍是唯一实现；
// 本层只负责「执行原语 + 往 undo::svc() 压一条可逆命令」。
//   · 拖比例 / 拆分 / 最大化：轻量命令（反向调原语，零状态拷贝）
//   · 合并：快照命令（applyScreenDef 整体重建；push 前清空命令栈，避免旧 Space 状态指针悬垂）
//   · 宿主切页/Screen 销毁前调 clearUndo() 清栈（Space 状态随之释放）
// ============================================================
#include "Screen.h"

namespace ui {
namespace screen {

void   undoMaximize(Screen& scr, AreaId id);          // 最大化/还原切换（可撤销）
bool   undoMerge(Screen& scr, AreaId id);             // 合并 Area（可撤销，快照命令）
AreaId undoSplit(Screen& scr, AreaId target, int dir, float ratio, const char* spaceType);
bool   undoSetSplitRatio(Screen& scr, int splitId, float ratio);
// 右键菜单原语（合并一侧整棵子树 / 互换分割线两侧）：快照撤销（ScreenLayoutCmd，同 undoMerge）
bool   undoMergeSide(Screen& scr, int splitId, bool absorbSecond);
bool   undoSwapSplitSides(Screen& scr, int splitId);
void   clearUndo();                                   // 清空全局 undo 栈（宿主切页/Screen 销毁）

} // namespace screen
} // namespace ui