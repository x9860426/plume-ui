#pragma once
// ============================================================
// 字体库（assets/fonts 的唯一扫描/系统字体单源）
//
// 历史：字体扫描 + system.txt 读写原先只长在模组页里（WinHandlers_ModPage.cpp）；
// F4 设置窗要加「默认字体」下拉 + 重新扫描按钮后，两处各写一套必然漂移 —— 统一收编到本模块：
//   模组页 / 属性面板 / 快捷面板 / F4 设置 全部调这里。
//
// 口径（用户 2026-11-26）：
//   · 文件名（去扩展名）就是选项名，丢一档字体进目录就多一个选项，零硬编码；
//   · 字体列表最上面恒有「默认（<系统字体名>）」，其 rel 为空 = 跟随系统；
//   · 系统字体存在 assets/fonts/system.txt（一行路径），
//     没设过 / 那档被删 → 优先名字含「快乐」的档 → 否则第一档；
//   · 换系统字体 = 写一行 + 全局三档字体就地重载（F4 一键换整个界面）。
// ============================================================
#include <string>
#include <vector>

namespace ui {
namespace uifont {

struct Entry {
    std::string name;   // 显示名（文件名去扩展名）
    std::string rel;    // 相对资源根（assets/fonts/xxx.ttf）
};

// 目录扫描结果（首次调用扫一次；按显示名排序保证选项次序稳定）
const std::vector<Entry>& list();
// 丢掉缓存重扫（F4「重新扫描字体目录」用；新丢进去的字体立刻可选）
void rescan();

// 系统字体（system.txt 单源）
std::string systemRel();

// 选项表：0 号 = 「默认」（rel 空，跟随系统字体），其后是目录每一档
std::vector<Entry> options();
// C 字符串表（下拉用；返回到下次 options 变化前有效）
const char* const* optionNames(int& count);
// 只含真实字体的 C 字符串表（F4「默认字体」下拉用：那里不该出现「默认」伪项）
const char* const* fontNames(int& count);

// 只写 system.txt（不碰界面字体）
void setSystem(const std::string& rel);

// 字体**昵称**（显示名）：字体内部的 family 名改不了、文件名又是 ID（system.txt / 别处认它），
// 所以昵称单独存一份别名表 `assets/fonts/names.txt`（一行 `assets/fonts/x.otf=昵称`）。
//   · 传空昵称 = 清掉别名，显示名回到文件名；
//   · 写完自动 rescan()，下拉/列表立刻读到新昵称；
//   · 用户口径 2026-12-14：「重命名怎么重命名 ID，不应该昵称吗」—— 名字归名字，文件归文件。
bool setDisplayName(const std::string& rel, const std::string& nick);
// 写 system.txt + 立刻把整个界面换成这档（对象就地重载，指针不悬垂）
bool applySystem(const std::string& rel);
// 文本层的默认字体（= 系统字体）
std::string defaultRel();

// F4「打开字体目录」：资源管理器打开 assets/fonts
bool openDir();

} // namespace uifont
} // namespace ui
