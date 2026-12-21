#version 450
// VK 全屏 FSAA（FXAA）顶点着色器：整屏三角形由 gl_VertexIndex 生成，无顶点缓冲。
// 生成方式见 src/render/vk/compile_ui_shaders.ps1（输出 kUI_Fsaa_Vert_SPV）。
layout(location = 0) out vec2 vUV;

void main() {
    // 三个顶点 → 覆盖整屏的三角形：(0,0) (2,0) (0,2) 在 UV 空间
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
