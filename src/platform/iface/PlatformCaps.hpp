#pragma once
// ============================================================
// 平台能力（编译期常量，不是运行时分发）
//
// 只放「哪些功能在这台平台上根本不存在」这类事实，业务层（设置页、输入层）
// 直接读常量把入口锁死，避免出现「设置里能选、选了没反应」的假开关。
//
// 安卓的 __ANDROID__ 由 NDK 工具链定义；桌面上不定义。
// ============================================================

namespace plat {

constexpr bool kIsAndroid =
#if defined(__ANDROID__)
    true;
#else
    false;
#endif

// 有没有键鼠输入通路。
// 安卓端没有开发键鼠模式（没有捕获光标、没有 ~ 切换），操作模式恒为触屏；
// 设置页据此隐藏「模式」下拉，CtrlMode 的 touchMode()/mouseMode() 据此恒判触屏。
constexpr bool kHasKeyboardMouse = !kIsAndroid;

} // namespace plat
