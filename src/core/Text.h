#pragma once
// 字符串拼装的两件小事，全项目共用（不要再各自 char buf[N] + snprintf）：
//
//   ui::fmt(fmt, ...)  →  std::string，按需分配，永不截断
//   ui::putLine(...)   →  给日志/存档这类「按行写」的场景留位（本文件只放 fmt）
//
// 为什么不再用 char buf[N]：中文一个汉字 3 字节，48 字节只装得下 16 个汉字；
// 溢出时 snprintf 静默截断，界面上看不出「少了一半」，只看到名字莫名断掉。
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {

// printf 风格 → std::string。用 vsnprintf 先量长度再分配，内容多长都不截断。
inline std::string fmt(const char* format, ...) {
    if (!format) return std::string();
    va_list ap;
    va_start(ap, format);
    va_list ap2;
    va_copy(ap2, ap);
    const int need = std::vsnprintf(nullptr, 0, format, ap);
    va_end(ap);
    if (need <= 0) { va_end(ap2); return std::string(); }
    std::string out(static_cast<size_t>(need), '\0');
    std::vsnprintf(out.data(), out.size() + 1, format, ap2);
    va_end(ap2);
    return out;
}

} // namespace ui
