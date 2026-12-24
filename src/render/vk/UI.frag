#version 450
#extension GL_GOOGLE_include_directive : require   // 允许 #include 共享函数体（glslang 支持）
// VK UI 片元着色器（唯一源码；改完必须跑 compile_ui_shaders.ps1 重生成 ui_shaders.h）
//
// 与 OpenGL 侧 engine/shaders/ui.fsh 保持同一代实现：
//   · SDF 模式 0..12 全套（含 9/10 圆角 n 边形、11 星形/箭头、12 距离场纹理）
//   · uSDFRot 图元整体旋转、uPageInv 倾斜页面坐标系
//   · 覆盖率场纹理（图片 / 字体）软边，带各自开关与强度
// 距离一律在「顶点逻辑坐标」vPos 空间计算（不用 gl_FragCoord）——离屏画质档
// 改变光栅像素尺寸时，SDF 距离与软边宽度不会被放大/缩小。
//
// 与 GL 的差别只有参数来源：GL 是 uniform，这里是一个 push constant 块
// （VK 两阶段共享；布局见 UI.vert，必须逐字段一致）。

// push constant 共 128 字节（Vulkan 保底上限 128，不能超；布局必须与 UI.vert / VKDevice_Frame 的 PushData 一致）
layout(push_constant) uniform PC {
    vec2  uResolution;        // 0
    int   uSDFMode;           // 8
    int   uFlags;             // 12  bit0 pageOn / bits1-2 sdfKind(0..2) / bit3 texAA / bit4 fontAA
    vec2  uRectPos;           // 16
    vec2  uRectSize;          // 24
    float uRadiusTL;          // 32
    float uRadiusTR;          // 36
    float uRadiusBR;          // 40
    float uRadiusBL;          // 44
    float uBorderThickness;   // 48
    float uAAOn;              // 52  矢量图软边强度倍数（0 = 硬边）
    float uSDFRot;            // 56
    float uPageInv[9];        // 60..92
    float uTexAAStr;          // 96
    float uFontAAStr;         // 100
    float uClipRadius;        // 104 圆角裁剪半径（<=0 = 不裁）
    float _pad0;              // 108
    vec4  uClipRect;          // 112..128 圆角裁剪矩形 x,y,w,h（逻辑坐标）
} pc;

layout(binding = 0) uniform sampler2D uTex;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec2 vPos;
layout(location = 0) out vec4 frag;

#include "../shaders/ui_sdf.glsl"   // SDF 纯函数唯一源码（GL 侧构建时拷进 engine/shaders/lib/ 由 ShaderLibrary 展开）

void main() {
    // uFlags 解包（原 uPageOn / uSdfKind / uTexAA / uFontAA 四个 int 合并，给圆角裁剪腾 push 常量空间）
    int  sdfKind = (pc.uFlags >> 1) & 3;
    bool pageOn  = (pc.uFlags & 1) != 0;
    bool texAA   = (pc.uFlags & 8) != 0;
    bool fontAA  = (pc.uFlags & 16) != 0;
    // 圆角裁剪覆盖率：vPos 是逻辑坐标（与 SDF 同空间），1px 软边 = 弧线抗锯齿
    float clipA = 1.0;
    if (pc.uClipRadius > 0.0) {
        vec2 cc = pc.uClipRect.xy + pc.uClipRect.zw * 0.5;
        float cd = sdfRoundedBox4(vPos - cc, pc.uClipRect.zw * 0.5,
                                  pc.uClipRadius, pc.uClipRadius, pc.uClipRadius, pc.uClipRadius);
        clipA = clamp(0.5 - cd, 0.0, 1.0);
    }
    if (pc.uSDFMode == 0) {
        vec4 tex = texture(uTex, vUV);
        // 覆盖率场（图片 / 字体）：屏幕空间定宽模糊，与矢量图 SDF 软边同观感。
        // 偏移量 = UV 一阶导数 × 强度（约 str 个屏幕像素），放大缩小柔边宽度不变。
        // 强度 0 → 五点重合，与原位图逐像素一致（等效关闭）。预乘空间混合防黑边。
        if (sdfKind != 0) {
            float str = (sdfKind == 2) ? (fontAA ? pc.uFontAAStr : 0.0)
                                       : (texAA ? pc.uTexAAStr : 0.0);
            if (str <= 0.001) {
                frag = vColor * tex;
            } else {
                vec2 d = fwidth(vUV) * (1.2 * str);
                vec4 p = vec4(tex.rgb * tex.a, tex.a) * 0.4;
                vec4 s1 = texture(uTex, vUV + vec2(d.x, 0.0));
                vec4 s2 = texture(uTex, vUV - vec2(d.x, 0.0));
                vec4 s3 = texture(uTex, vUV + vec2(0.0, d.y));
                vec4 s4 = texture(uTex, vUV - vec2(0.0, d.y));
                p += (vec4(s1.rgb * s1.a, s1.a) + vec4(s2.rgb * s2.a, s2.a) +
                      vec4(s3.rgb * s3.a, s3.a) + vec4(s4.rgb * s4.a, s4.a)) * 0.15;
                vec3 rgb = p.rgb / max(p.a, 1e-4);
                frag = vec4(rgb * vColor.rgb, vColor.a * p.a);
            }
        } else {
            frag = vColor * tex;
        }
    } else {
        vec2 pixelPos = vPos;
        if (pageOn) {
            vec3 sp = vec3(vPos, 1.0);
            vec3 pg = vec3(sp.x * pc.uPageInv[0] + sp.y * pc.uPageInv[1] + pc.uPageInv[2],
                           sp.x * pc.uPageInv[3] + sp.y * pc.uPageInv[4] + pc.uPageInv[5],
                           sp.x * pc.uPageInv[6] + sp.y * pc.uPageInv[7] + pc.uPageInv[8]);
            if (abs(pg.z) > 1e-6) pixelPos = pg.xy / pg.z;
        }
        vec2 center = pc.uRectPos + pc.uRectSize * 0.5;
        vec2 p = pixelPos - center;
        if (abs(pc.uSDFRot) > 1e-4) {
            float srot = radians(pc.uSDFRot);
            float crot = cos(srot), srot2 = sin(srot);
            p = vec2(p.x * crot + p.y * srot2, -p.x * srot2 + p.y * crot);
        }
        vec2 halfSize = pc.uRectSize * 0.5;
        // uAAOn = 软边强度倍数（0 = 硬边，1 = 默认 ≈2px，>1 更柔）
        float aaWidth = 0.51 + 1.49 * clamp(pc.uAAOn, 0.0, 2.5);

        if (pc.uSDFMode == 1) {
            float dist = sdfRoundedBox4(p, halfSize, pc.uRadiusTL, pc.uRadiusTR, pc.uRadiusBR, pc.uRadiusBL);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 3) {
            float dist = sdfRoundedBox4(p, halfSize, pc.uRadiusTL, pc.uRadiusTR, pc.uRadiusBR, pc.uRadiusBL);
            float alpha = clamp(1.0 - max(dist, 0.0) / pc.uBorderThickness, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 4) {
            float dist = (length(p / halfSize) - 1.0) * min(halfSize.x, halfSize.y);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 5) {
            float dist = abs((length(p / halfSize) - 1.0) * min(halfSize.x, halfSize.y))
                       - pc.uBorderThickness * 0.5;
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 6) {
            vec2 pa = pixelPos - pc.uRectPos;
            vec2 ba = pc.uRectSize - pc.uRectPos;
            float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
            float dist = length(pa - ba * h) - pc.uBorderThickness * 0.5;
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 7) {
            float dist = abs((length(p / halfSize) - 1.0) * min(halfSize.x, halfSize.y))
                       - pc.uBorderThickness * 0.5;
            float aDeg = mod(degrees(atan(p.y, p.x)) - pc.uRadiusTR + 720.0, 360.0);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0) * step(aDeg, pc.uRadiusBR);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 8) {
            vec2 p2 = vec2(pc.uRadiusTL, pc.uRadiusTR);
            vec2 e0 = pc.uRectSize - pc.uRectPos, e1 = p2 - pc.uRectSize, e2 = pc.uRectPos - p2;
            vec2 v0 = pixelPos - pc.uRectPos, v1 = pixelPos - pc.uRectSize, v2 = pixelPos - p2;
            vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / dot(e0, e0), 0.0, 1.0);
            vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / dot(e1, e1), 0.0, 1.0);
            vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / dot(e2, e2), 0.0, 1.0);
            float s = sign(e0.x * e2.y - e0.y * e2.x);
            vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                             vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                         vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
            float dist = -sqrt(d.x) * sign(d.y);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 9) {
            float dist = sdfRoundPolygon(p, halfSize, pc.uRadiusTL, pc.uRadiusTR, pc.uRadiusBR, pc.uRadiusBL);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 10) {
            float dist = sdfRoundPolygon(p, halfSize, pc.uRadiusTL, pc.uRadiusTR, pc.uRadiusBR, pc.uRadiusBL);
            float alpha = clamp(1.0 - max(dist, 0.0) / max(pc.uBorderThickness, 0.001), 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 11) {
            float rot = radians(pc.uRadiusTR);
            float cr = cos(rot), sr = sin(rot);
            vec2 pr = vec2(p.x * cr + p.y * sr, -p.x * sr + p.y * cr);
            float code = clamp(pc.uRadiusBR, 1.0, 2.0);
            int  nv = (code < 1.5) ? 10 : 7;
            float rp = max(pc.uRadiusTL, 0.0);
            vec2 rv = max(halfSize - vec2(rp), vec2(0.5));
            vec2 vs[10];
            for (int i = 0; i < 10; i++) vs[i] = presetVert(int(code), i) * rv;
            float dist = sdPolygonN(pr, vs, nv) - rp;
            float alpha = (pc.uBorderThickness > 0.0)
                ? clamp(1.0 - max(dist, 0.0) / max(pc.uBorderThickness, 0.001), 0.0, 1.0)
                : clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (pc.uSDFMode == 12) {
            vec4 tex = texture(uTex, vUV);
            float dist = tex.a * 255.0 - 128.0;
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(tex.rgb * vColor.rgb, vColor.a * alpha);
        } else {
            float outerDist = sdfRoundedBox4(p, halfSize, pc.uRadiusTL, pc.uRadiusTR, pc.uRadiusBR, pc.uRadiusBL);
            vec2 innerHalf = halfSize - vec2(pc.uBorderThickness);
            float innerRadiusTL = max(0.0, pc.uRadiusTL - pc.uBorderThickness);
            float innerRadiusTR = max(0.0, pc.uRadiusTR - pc.uBorderThickness);
            float innerRadiusBR = max(0.0, pc.uRadiusBR - pc.uBorderThickness);
            float innerRadiusBL = max(0.0, pc.uRadiusBL - pc.uBorderThickness);
            float innerDist = sdfRoundedBox4(p, innerHalf, innerRadiusTL, innerRadiusTR, innerRadiusBR, innerRadiusBL);
            float outerAlpha = clamp(0.5 - outerDist / aaWidth, 0.0, 1.0);
            float innerAlpha = clamp(0.5 + innerDist / aaWidth, 0.0, 1.0);
            float alpha = outerAlpha * innerAlpha;
            frag = vec4(vColor.rgb, vColor.a * alpha);
        }
    }
    frag.a *= clipA;   // 圆角裁剪：圆角矩形外的片元 alpha 归零（边缘按 SDF 覆盖率软边）
}
