#version 450
#extension GL_GOOGLE_include_directive : require   // 允许 #include 共享函数体（glslang 支持）
// VK 全屏 FSAA（FXAA 变体）：与 GLDevice.cpp 的 kFsaaFS 同一套算法，
// 差别只是参数走 push constant（VK 两阶段共享，无需 uniform buffer）。
// 强度 = 0 时输出原图（等效关闭）；平坦区直接输出，不动纯色/渐变面。

layout(push_constant) uniform PC {
    vec2  uTexel;      // 源纹理一个像素（边缘检测与混合步长按源像素走）
    float uStrength;   // 0..1：平滑结果与原图混合比例
} pc;

layout(binding = 0) uniform sampler2D uTex;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 frag;

#include "../shaders/ui_luma.glsl"   // luma 唯一源码（GL 侧由 gl_ui_luma.h 拼同一份文字）

void main() {
    vec3 m  = texture(uTex, vUV).rgb;
    vec3 nw = texture(uTex, vUV + vec2(-pc.uTexel.x, -pc.uTexel.y)).rgb;
    vec3 ne = texture(uTex, vUV + vec2( pc.uTexel.x, -pc.uTexel.y)).rgb;
    vec3 sw = texture(uTex, vUV + vec2(-pc.uTexel.x,  pc.uTexel.y)).rgb;
    vec3 se = texture(uTex, vUV + vec2( pc.uTexel.x,  pc.uTexel.y)).rgb;

    float lM  = luma(m);
    float lNW = luma(nw), lNE = luma(ne), lSW = luma(sw), lSE = luma(se);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) { frag = vec4(m, 1.0); return; }

    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.125, 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, -8.0, 8.0) * pc.uTexel;

    vec3 a = 0.5 * (texture(uTex, vUV + dir * (1.0 / 3.0 - 0.5)).rgb +
                    texture(uTex, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uTex, vUV - dir * 0.5).rgb +
                               texture(uTex, vUV + dir * 0.5).rgb);
    float lB = luma(b);
    vec3 filt = ((lB < lMin) || (lB > lMax)) ? a : b;
    frag = vec4(mix(m, filt, clamp(pc.uStrength, 0.0, 1.0)), 1.0);
}
