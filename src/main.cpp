// AI生成
// 万象沙盒 · UI 引擎唯一入口（游戏内核已整体删除，2026-11-17）
//
// 单树单引擎：一棵 src/ 树里只剩 UI 引擎本体（core / platform / render / ui / app），
// 这里只做两件组装：把工作目录切到 exe 旁、交给 UI 主循环。
#include "core/resource/Root.hpp"

int uiengine_main(int argc, char** argv);

int main(int argc, char** argv) {
    wx::shared::chdirToExeDir();
    return uiengine_main(argc, argv);
}
