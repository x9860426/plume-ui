#version 450
// VK UI 顶点着色器（唯一源码；改完必须跑 compile_ui_shaders.ps1 重生成 ui_shaders.h）
// 与 UI.frag 共用同一个 push constant 块：字段顺序/类型必须逐字段一致，
// 否则两阶段对同一块内存的解释会错位（VK 的 push constant 两阶段共享）。
layout(push_constant) uniform PC {
    vec2  uResolution;        // 布局逻辑尺寸（NDC 基准）
    int   uSDFMode;           // 0 = 普通纹理/合批，其余 = SDF 图元模式
    int   uPageOn;            // 1 = 倾斜页面坐标系生效
    vec2  uRectPos;           // SDF 包围盒左上
    vec2  uRectSize;          // SDF 包围盒尺寸
    float uRadiusTL;
    float uRadiusTR;
    float uRadiusBR;
    float uRadiusBL;
    float uBorderThickness;
    float uAAOn;              // 矢量图软边强度倍数（0 = 硬边）
    float uSDFRot;            // SDF 图元整体旋转角（度）
    float uPageInv[9];        // 屏幕 → 页面 逆单应（行主序 3×3）
    int   uSdfKind;           // 纹理类型：0 普通 / 1 图片 / 2 字体
    int   uTexAA;             // 图片抗锯齿开关
    int   uFontAA;            // 字体抗锯齿开关
    float uTexAAStr;          // 图片软边强度倍数
    float uFontAAStr;         // 字体软边强度倍数
} pc;

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out vec2 vPos;   // 顶点逻辑坐标（与 uRectPos/uRectSize 同空间）

void main() {
    // aPos 已在「布局逻辑尺寸」空间；离屏光栅像素尺寸变化不影响这里（同 GL 的 vPos 方案）。
    vec2 ndc = vec2(aPos.x / pc.uResolution.x * 2.0 - 1.0,
                    aPos.y / pc.uResolution.y * 2.0 - 1.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
    vColor = aColor;
    vPos = aPos;
}
