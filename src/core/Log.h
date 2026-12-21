#pragma once
#include <cstdio>

namespace ui {

enum class LogLevel : int { Trace = 0, Info, Warn, Error };

// 控制台编码单源（启动最先调用，早于任何一条日志）：
// 全工程源码/字符串/日志一律 UTF-8 字节流，而 Windows 控制台默认代码页
// 通常是 936(GBK) → UTF-8 中文按 GBK 解码 = 乱码（锟斤拷/口口口）。
// 这里把输入/输出代码页都切到 UTF-8(65001)，让「输出编码 = 控制台编码」。
// 任何地方禁止再各自 chcp / 改 locale —— 编码口径只此一处。
void InitConsoleUtf8();

// 全项目唯一「写控制台」真源：整行原子写入 + 立即 flush。
// UI 前端（Log::raw）与游戏前端（debug::Logger）都只调这里，
// 不再各自持有互斥量 / 文件流 / 编码切换（想法 [016] 单源收编）。
void logWriteLine(const char* line);

class Log {
public:
    static void setLevel(LogLevel l);
    static LogLevel level();
    static void raw(LogLevel l, const char* tag, const char* fmt, ...);
};

#define UI_LOG_TRACE(...) ::ui::Log::raw(::ui::LogLevel::Trace, "trace", __VA_ARGS__)
#define UI_LOG_INFO(...)  ::ui::Log::raw(::ui::LogLevel::Info,  "info ", __VA_ARGS__)
#define UI_LOG_WARN(...)  ::ui::Log::raw(::ui::LogLevel::Warn,  "warn ", __VA_ARGS__)
#define UI_LOG_ERROR(...) ::ui::Log::raw(::ui::LogLevel::Error, "error", __VA_ARGS__)

} // namespace ui