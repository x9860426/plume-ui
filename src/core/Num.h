#pragma once
// 字符串 → 数字的唯一出处（全项目只此一份）。
//
// 为什么不用 std::atof：(1) 失败返回 0，与「用户真输了 0」无法区分；
// (2) 它接受 "12abc" 这种半截写法，用户在输入框里多打一个字也会被当成有效值，
//     于是面板显示 12、数据里存的也是 12，人却以为自己输的是别的东西。
// 这里要求「整串都得是数字」（允许前后空白），否则返回 false，调用方保持旧值。
//
// 不用 std::from_chars(float)：MinGW 的浮点 from_chars 支持不完整。
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <string>

namespace ui {

inline bool parseFloat(const std::string& s, float& out) {
    if (s.empty()) return false;
    const char* p = s.c_str();
    char* end = nullptr;
    errno = 0;
    const float v = std::strtof(p, &end);
    if (end == p) return false;                 // 一个数字都没吃到
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') ++end;
    if (*end != '\0') return false;             // 后面还有垃圾字符
    if (errno == ERANGE || !std::isfinite(v)) return false;   // 溢出 / inf / nan
    out = v;
    return true;
}

inline bool parseInt(const std::string& s, int& out) {
    float f = 0.0f;
    if (!parseFloat(s, f)) return false;
    if (f < -2147483000.0f || f > 2147483000.0f) return false;
    out = static_cast<int>(f);
    return true;
}

// 便利版：解析失败返回 fallback（全项目禁止再直接 atoi/atof）
inline int parseIntOr(const std::string& s, int fallback = 0) {
    int v = 0;
    return parseInt(s, v) ? v : fallback;
}
inline float parseFloatOr(const std::string& s, float fallback = 0.0f) {
    float v = 0.0f;
    return parseFloat(s, v) ? v : fallback;
}

} // namespace ui
