#pragma once
// 生成物，勿手改：由 tools\gen_gl_shader_header.ps1 从 src\render\shaders\ui_sdf.glsl 生成。
// 用途：GL 侧 raw string 里的相邻字面量拼接（GL_UI_SDF_TEXT），与 VK 侧 #include 同一份文字。
#define GL_UI_SDF_TEXT R"UI_SHADER(
// ui_sdf.glsl —— UI 片元着色器的 SDF 纯函数（唯一源码）。
//   谁在用：VK 的 UI.frag（#include 本文件）、GL 的 GLDevice.cpp（由 tools\gen_gl_shader_header.ps1
//   生成为 gl_ui_sdf.h 后拼进 kFS）。两边看到的是同一份文字，改这里两边一起变。
//
//   本文件只放纯函数：不声明 uniform / push constant、不读写 i/o、不含 main。
//   若某个函数要用参数块里的量，必须由调用处当实参传进来。

float sdfRoundedBox4(vec2 p, vec2 halfSize, float rTL, float rTR, float rBR, float rBL) {
    float r = (p.x < 0.0 && p.y < 0.0) ? rTL :
              (p.x > 0.0 && p.y < 0.0) ? rTR :
              (p.x > 0.0 && p.y > 0.0) ? rBR : rBL;
    vec2 q = abs(p) - halfSize + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

// 圆角正 n 边形（SDF 模式 9/10）：n = uRadiusTL，起始角 = uRadiusTR(度)，
// 圆润半径 = uRadiusBR(px)，元素自身旋转 = uRadiusBL(度)。
// 顶点半径按包围盒因子放大，n 边形正好铺满元素框；距离在元素自身坐标里各向同性计算。
float sdfRoundPolygon(vec2 p, vec2 halfSize, float nF, float startDeg, float roundPx, float rotDeg) {
    int n = int(clamp(nF, 3.0, 64.0));
    float rot = radians(rotDeg);
    float cr = cos(rot), sr = sin(rot);
    vec2 pr = vec2(p.x * cr + p.y * sr, -p.x * sr + p.y * cr);
    float s0 = radians(startDeg);
    float stepA = 6.2831853 / float(n);
    float mx = 0.0, my = 0.0;
    for (int i = 0; i < 64; i++) {
        if (i >= n) break;
        float a = s0 + stepA * float(i);
        mx = max(mx, abs(cos(a)));
        my = max(my, abs(sin(a)));
    }
    vec2 R  = max(halfSize - vec2(roundPx), vec2(0.5));
    vec2 rv = vec2(R.x / max(mx, 0.001), R.y / max(my, 0.001));
    float inDist = -1e9;
    float outDist = 1e9;
    for (int i = 0; i < 64; i++) {
        if (i >= n) break;
        float a0 = s0 + stepA * float(i);
        float a1 = a0 + stepA;
        vec2 w0 = vec2(cos(a0) * rv.x, sin(a0) * rv.y);
        vec2 w1 = vec2(cos(a1) * rv.x, sin(a1) * rv.y);
        vec2 e = w1 - w0;
        vec2 nrm = normalize(vec2(e.y, -e.x));
        if (dot(-w0, nrm) > 0.0) nrm = -nrm;
        inDist = max(inDist, dot(pr, nrm) - dot(w0, nrm));
        float t = clamp(dot(pr - w0, e) / max(dot(e, e), 1e-6), 0.0, 1.0);
        outDist = min(outDist, length(pr - (w0 + e * t)));
    }
    float dist = (inDist > 0.0) ? outDist : inDist;
    return dist - roundPx;
}

// 「星形 / 箭头」外轮廓距离场（SDF 模式 11）
float sdPolygonN(vec2 p, vec2 v[10], int n) {
    float d = dot(p - v[0], p - v[0]);
    float s = 1.0;
    for (int i = 0, j = n - 1; i < n; j = i, i++) {
        vec2 e = v[j] - v[i];
        vec2 w = p - v[i];
        vec2 b = w - e * clamp(dot(w, e) / max(dot(e, e), 1e-6), 0.0, 1.0);
        d = min(d, dot(b, b));
        bvec3 c = bvec3(p.y >= v[i].y, p.y < v[j].y, e.x * w.y > e.y * w.x);
        if (all(c) || all(not(c))) s *= -1.0;
    }
    return s * sqrt(d);
}

// 单位形状顶点表：1 = 五角星（10 顶点，尖朝上）、2 = 箭头（7 顶点）
vec2 presetVert(int code, int i) {
    if (code == 1) {
        float a = -1.5707963 + 0.6283185 * float(i);
        float r = (mod(float(i), 2.0) < 0.5) ? 1.0 : 0.382;
        return vec2(cos(a) * r, sin(a) * r);
    }
    if (i == 0) return vec2( 0.00, -1.00);
    if (i == 1) return vec2( 0.50, -0.34);
    if (i == 2) return vec2( 0.22, -0.34);
    if (i == 3) return vec2( 0.22,  1.00);
    if (i == 4) return vec2(-0.22,  1.00);
    if (i == 5) return vec2(-0.22, -0.34);
    return vec2(-0.50, -0.34);
}
)UI_SHADER"
