#pragma once
// ============================================================
// 方块伪 3D 等距投影图标（完整照搬 61 的 renderIsoIconToBuffer）
//
// 61 口径：
//   - 7 顶点菱形（固定视角，无摄像机透视除法，无深度排序）
//   - 三个可见面：顶(0) / 前(2) / 右(5)
//   - 面亮度 顶 1.00 / 前 0.745 / 右 0.549（无贴图或关光照时不乘）
//   - 右面额外 +2 档旋转
//   - 每面按网格 quad 做 UV 映射，UV 支持 0~7 档旋转（含 45° 斜切）
//   - 像素 alpha-over 合成（透明方块不会变黑）
//   - 无贴图的面填基本色
//
// 用途：编辑页「贴图属性 3D 预览」、保存/图标保存时写 icons 目录的 128 png。
// ============================================================
#include "FaceTextures.h"

#include <vector>

namespace ui {
namespace content {

// 输出 width×height RGBA（rgba 由调用方预分配并清零）
// faceOrder：等距图三个可见位置（顶/前/右）分别填哪一面，空 = 默认 {0,2,5}。
// 编辑页用它把「当前选中的面」顶到可见位置，换面时 3D 预览才有变化。
void renderIsoIcon(std::vector<unsigned char>& rgba, int width, int height,
                   const FaceSet& faces, const float baseColor[3],
                   const int faceRot[6], bool lighting,
                   const int faceOrder[3] = nullptr);

// 面 UV 旋转（0~7 档，偶数直角 / 奇数 45° 斜切）。伪 3D 图标与编辑页里的
// 3D 预览立方体共用同一份，保证「同一个面在图标 / 预览 / 世界里角度一致」。
void rotateFaceUV(float u, float v, int rotation, float& ru, float& rv);

} // namespace content
} // namespace ui
