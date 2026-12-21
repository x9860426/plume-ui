#pragma once
// 可视化文件选择（唯一的「挑文件」入口，单选/多选同一条路径）
//
// 2026-12-14 用户口径：「更换文件读取调用可视化选择」——不再弹系统文件对话框，
// 而是打开项目内已有的「文件读取和修改」窗（mod_file，软件层级）让人在树里点。
// 2026-12-14 追加：支持多文件（一次选一批），供模组「数据导入」用。
//
// 用法（调用方只声明意图，不自己拼路径、不开窗、不判后缀）：
//   ui::filepick::begin(".png", [](const std::string& rel){ ... });
//   ui::filepick::beginMulti(".txt", [](const std::vector<std::string>& rels){ ... });
// 交互（都落在 mod_file 窗里，不另建窗）：
//   单选：双击文件行 = 选中并关窗（上层 openDocTab 之前先调 accept）
//   多选：双击文件行 = 勾选/取消（不关窗）；点窗顶部标题带 = 完成，把勾选的交出来
// 结果也留在 filepick 里（results()），供 Lua `ui.pickPath(i)` 读 —— 事件 `ui.pick.done`。
#include <functional>
#include <string>
#include <vector>

namespace ui {
namespace filepick {

void begin(const std::string& ext, std::function<void(const std::string& rel)> cb);
void beginMulti(const std::string& extsCsv,
                std::function<void(const std::vector<std::string>& rels)> cb = nullptr);

bool active();        // 选择模式中（单选或多选）
bool multiActive();   // 多选模式中
bool accept(const std::string& rel);   // true = 这次双击被选择模式吃掉了
bool chosen(const std::string& rel);   // 多选：这一行是否已勾选（行绘制用）
int  chosenCount();

// 多选完成：把勾选的交出去（回调 + doneSink + 关窗）；没勾选则什么都不做返回 false
bool finish();
void cancel();

// 选择模式保活：打开「文件读取和修改」窗（mod_page）并保证「文件管理编辑」标签在显示位。
// mod_page 是帧末建窗，所以这里幂等，由模组的 update 每帧调一次（见 updateModPage）。
void ensurePickUi();

// 最近一次多选结果（Lua 读；空 = 没有）
const std::vector<std::string>& results();
void setDoneSink(std::function<void()> sink);   // 完成时通知宿主（发 ui.pick.done 事件）

}  // namespace filepick
}  // namespace ui
