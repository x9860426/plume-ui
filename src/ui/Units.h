#pragma once
// ============================================================
// UI 单位类型（《UI骨架规范.md》§3 坐标与单位契约的类型化落点）
//
//   Dp = 逻辑像素（dp）：布局 / 尺寸 / 字号 / 热区 / 圆角。
//        屏幕像素 = toPx(dp, g_uiCtx.scale)（全工程唯一换算公式）。
//   Px = 屏幕像素（px）：WindowInstance x/y/w/h、指针事件坐标、RegionRequest。
//
// 约定：只在「换算边界」（建窗 / 布局整理 / 命中 / 存盘读写）用强类型标出单位，
// 不要把全工程每个 float 都套壳；新写的换算入口必须用 toPx / toDp，禁止再裸写 `* scale`。
// ============================================================
namespace ui {

struct Dp { float v = 0.0f; };   // 逻辑像素（dp）
struct Px { float v = 0.0f; };   // 屏幕像素（px）

constexpr Dp operator""_dp(long double v) { return Dp{ (float)v }; }
constexpr Px operator""_px(long double v) { return Px{ (float)v }; }

// 唯一换算点：逻辑像素 → 屏幕像素
inline Px toPx(Dp d, float scale) { return Px{ d.v * scale }; }
// 唯一换算点：屏幕像素 → 逻辑像素（scale 无效时原样返回，避免除零）
inline Dp toDp(Px p, float scale) { return Dp{ (scale > 0.0001f) ? (p.v / scale) : p.v }; }

} // namespace ui