#pragma once

// 矢量图元素专属参数的取值范围（唯一来源）。
// 属性面板（ElemPropPanel）的加减步进、数值输入夹取，与画板绘制（ModPage_Layout）
// 的顶点数夹取都从这里取 —— 禁止在任一处另写一套 5 / 64 / 5%。
//
// 语义：
//   kSidesMin/Max —— 多边形边数。5 = 最少边（再少就不是「多边形」了），
//                     64 = 上限（再多与「圆」肉眼无差，白烧顶点）。
//   kRoundStep    —— 圆润值一步（面板加减钮/按住拖动每次走的量），满值 = kRoundMax。
//   kRoundFollow  —— 圆润值「跟随系统」哨兵（-1）
//   kCornerRectCount / cornerText / cornerParse / cornerUniform —— 方形逐角圆润的 4 角编解码
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include "../../core/Num.h"

namespace ui {
namespace wi {

constexpr int   kSidesMin  = 5;      // 多边形最少边数
constexpr int   kSidesMax  = 64;     // 多边形最多边数
constexpr float kRoundStep = 0.05f;  // 圆润值一步（5%）
constexpr float kRoundMin  = 0.0f;   // 自定义圆润值下限（尖角）
constexpr float kRoundMax  = 1.0f;   // 自定义圆润值上限（最圆）
// 圆润值对界面显示的单位换算（存 0..1、显示 0..100%）：面板显示与数值输入共用这一个
constexpr float kRoundPct  = 100.0f;
// 圆润值「跟随系统」哨兵：vround = -1 表示不自定义、跟随全局圆润强度（默认就是它）。
// 跟随时圆润比例 = kRoundFollowBase × 系统圆润强度 radiusScale()（0 直角 / 1 默认 / 2 极圆）。
constexpr float kRoundFollow     = -1.0f;
// 基准 0.25：默认档（强度 1）≈ 25% 圆润（轻微圆角，与按钮默认胶囊观感协调），极圆档 ≈ 50%。
constexpr float kRoundFollowBase = 0.25f;

// ---- 方形逐角圆润（4 个角，每角一个值；-1 跟随系统 / 0..1 该角专属）----
// 编解码只有这一处：.mod 与 Lua 都写成稀疏串 "i:v i:v"（只写有专属值的角，i 从 0 起，
// 顺序 = 方形顶点序 右上 → 右下 → 左下 → 左上）。旧档只有整体 vround 时由读侧展开成四角同值。
constexpr int kCornerRectCount = 4;

inline std::string cornerText(const float* c, int n) {
    std::string s;
    char buf[32];
    for (int i = 0; i < n; i++) {
        if (c[i] < 0.0f) continue;                     // 跟随系统的角不落盘（旧档照样能读）
        std::snprintf(buf, sizeof buf, "%s%d:%.4f", s.empty() ? "" : " ", i, c[i]);
        s += buf;
    }
    return s;
}

inline void cornerParse(const std::string& s, int n, float* c) {
    for (int i = 0; i < n; i++) c[i] = kRoundFollow;
    size_t p = 0;
    while (p < s.size()) {
        size_t sp = s.find(' ', p);
        if (sp == std::string::npos) sp = s.size();
        const std::string tok = s.substr(p, sp - p);
        p = sp + 1;
        const size_t colon = tok.find(':');
        if (colon == std::string::npos) continue;
        const int idx = ui::parseIntOr(tok.substr(0, colon));
        const float v = ui::parseFloatOr(tok.substr(colon + 1));
        if (idx >= 0 && idx < n)
            c[idx] = (v < 0.0f) ? kRoundFollow : std::min(kRoundMax, std::max(kRoundMin, v));
    }
}

// 四角是否同值：同 → 返回该值（可为 -1 全跟随）；不同 → kRoundMixed（面板显示「混合」，写档降级用 -1）
constexpr float kRoundMixed = -2.0f;
inline float cornerUniform(const float* c, int n) {
    const float first = (c[0] < 0.0f) ? kRoundFollow : c[0];
    for (int i = 1; i < n; i++) {
        const float v = (c[i] < 0.0f) ? kRoundFollow : c[i];
        if (std::fabs(v - first) > 1e-4f) return kRoundMixed;
    }
    return first;
}

// ---- 圆角「不随放大」的固化半径（设计像素，四角序；-1 = 还没固化）----
// 与上面 crn 的差别只有一点：这里存的是**绝对长度**，不是 0..1 的比例，所以不能夹到 1。
// 编解码同样只有这一处，.mod 与 Lua 都写稀疏串 "i:v i:v"。
inline std::string radText(const float* c, int n) {
    std::string s;
    char buf[40];
    for (int i = 0; i < n; i++) {
        if (c[i] < 0.0f) continue;
        std::snprintf(buf, sizeof buf, "%s%d:%.2f", s.empty() ? "" : " ", i, c[i]);
        s += buf;
    }
    return s;
}

inline void radParse(const std::string& s, int n, float* c) {
    for (int i = 0; i < n; i++) c[i] = -1.0f;
    size_t p = 0;
    while (p < s.size()) {
        size_t sp = s.find(' ', p);
        if (sp == std::string::npos) sp = s.size();
        const std::string tok = s.substr(p, sp - p);
        p = sp + 1;
        const size_t colon = tok.find(':');
        if (colon == std::string::npos) continue;
        const int idx = ui::parseIntOr(tok.substr(0, colon));
        const float v = ui::parseFloatOr(tok.substr(colon + 1));
        if (idx >= 0 && idx < n && v >= 0.0f) c[idx] = v;
    }
}

} // namespace wi
} // namespace ui
