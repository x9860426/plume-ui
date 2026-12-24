#version 450
// VK UI 顶点着色器（唯一源码；改完必须跑 compile_ui_shaders.ps1 重生成 ui_shaders.h）
// 与 UI.frag 共用同一个 push constant 块：字段顺序/类型必须逐字段一致，
// 否则两阶段对同一块内存的解释会错位（VK 的 push constant 两阶段共享）。
// push constant 共 128 字节（Vulkan 保底上限就是 128，不能超）：
//   为腾出圆角裁剪字段，uPageOn/uSdfKind/uTexAA/uFontAA 合并进 uFlags（见 UI.frag 注释）。
layout(push_constant) uniform PC {
    vec2  uResolution;        // 0   布局逻辑尺寸（NDC 基准）
    int   uSDFMode;           // 8   0 = 普通纹理/合批，其余 = SDF 图元模式
    int   uFlags;             // 12  bit0 pageOn / bits1-2 sdfKind / bit3 texAA / bit4 fontAA
    vec2  uRectPos;           // 16  SDF 包围盒左上
    vec2  uRectSize;          // 24  SDF 包围盒尺寸
    float uRadiusTL;          // 32
    float uRadiusTR;          // 36
    float uRadiusBR;          // 40
    float uRadiusBL;          // 44
    float uBorderThickness;   // 48
    float uAAOn;              // 52  矢量图软边强度倍数（0 = 硬边）
    float uSDFRot;            // 56  SDF 图元整体旋转角（度）
    float uPageInv[9];        // 60  屏幕 → 页面 逆单应（行主序 3×3）
    float uTexAAStr;          // 96  图片软边强度倍数
    float uFontAAStr;         // 100 字体软边强度倍数
    float uClipRadius;        // 104 圆角裁剪半径（<=0 = 不裁）
    float _pad0;              // 108
    vec4  uClipRect;          // 112 圆角裁剪矩形 x,y,w,h（逻辑坐标）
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
