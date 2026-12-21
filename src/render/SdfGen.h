// 抗锯齿纹理：把 alpha 当作「覆盖率场」喂给着色器，由片元着色器做屏幕空间定宽软边。
//
// 为什么不用几何距离场（EDT）：
//   字体图集和 PNG 图标本身已经带抗锯齿（边缘是 0..255 的覆盖率），
//   EDT 必须先二值化（alpha > 128），细笔画（汉字 1px 竖线、小字号）峰值
//   灰度常常不到 128，会被判成「外部」→ 笔画被削细，看上去比原来更锐利。
//
// 着色器端（GL kFS / VK UI.frag 的覆盖率场分支）做的是「屏幕空间定宽模糊」：
//   vec2 d = fwidth(vUV) * (0.9 * 强度);   // 一个屏幕像素对应多少 UV
//   5 点加权（中心 0.4 + 四邻 0.15），在预乘空间混合防黑边；
//   强度 0 → 五点重合，结果与原位图逐像素一致（等效关闭）。
//   这样柔边宽度恒为约「强度」个屏幕像素，放大/缩小都不变，观感与矢量图 SDF 同源。
#pragma once
#include <cstdint>
#include <vector>

namespace ui {
namespace sdfgen {

// 已废弃的系数（保留仅为兼容旧调用点的默认参数）：软边宽度现在由强度滑条控制。
inline constexpr float kEdgeSoftness = 1.15f;

// RGBA → 覆盖率场（原样保留 RGB/A，只为把纹理标成 SDF 采样通道）
inline void alphaToSdf(const uint8_t* rgba, int w, int h, uint8_t* out, float /*spread*/ = 1.0f) {
    if (!rgba || !out || w <= 0 || h <= 0) return;
    const size_t n = (size_t)w * h * 4;
    for (size_t i = 0; i < n; ++i) out[i] = rgba[i];
}

// 灰度（字体图集）→ RGBA 覆盖率场：RGB=255，A=原灰度
inline void grayToSdf(const uint8_t* gray, int w, int h, uint8_t* out, float /*spread*/ = 1.0f) {
    if (!gray || !out || w <= 0 || h <= 0) return;
    const size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; ++i) {
        out[i * 4 + 0] = 255;
        out[i * 4 + 1] = 255;
        out[i * 4 + 2] = 255;
        out[i * 4 + 3] = gray[i];
    }
}

} // namespace sdfgen
} // namespace ui
