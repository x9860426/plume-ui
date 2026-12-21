#pragma once
// 生成物，勿手改：由 tools\gen_gl_shader_header.ps1 从 src\render\shaders\ui_luma.glsl 生成。
// 用途：GL 侧 raw string 里的相邻字面量拼接（GL_UI_LUMA_TEXT），与 VK 侧 #include 同一份文字。
#define GL_UI_LUMA_TEXT R"UI_SHADER(
// ui_luma.glsl —— 递归式抗锯齿里的亮度函数（唯一源码）。
//   谁在用：VK 的 UI_fsaa.frag、GL 的 GLDevice.cpp（拼进 kFsaaFS）。

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
)UI_SHADER"
