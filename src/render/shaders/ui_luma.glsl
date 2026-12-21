// ui_luma.glsl —— 递归式抗锯齿里的亮度函数（唯一源码）。
//   谁在用：VK 的 UI_fsaa.frag、GL 的 GLDevice.cpp（拼进 kFsaaFS）。

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
