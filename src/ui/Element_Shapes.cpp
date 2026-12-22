// AI生成
// ============================================================
// Element 绘制原语 · 三角带网格类（声明见 Element.h）
//   fillPolygon / fillPolygonConcave / drawPolygonOutline / fillPie / fillRadialDiscWithHole
//
// 从 Element.cpp 拆出（单文件 ≤1000 行硬规则：check_rules file-too-long）。
// 口径与 Element.cpp 一致：跨帧 thread_local 缓冲复用（clear 保容量零堆分配），
// 颜色/顶点全由调用方给（主题色 / 已换算坐标），本文件不写任何业务数值。
// ============================================================
#include "Element.h"
#include "core/Math.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace ui {

void fillPolygon(RenderDevice* dev, const Vec2* pts, int count, const Color& c) {
    if (!dev || count < 3) return;
    // 性能优化：缓冲跨帧复用（同 drawText，clear() 保容量零堆分配）
    static thread_local std::vector<uint32_t> idx;
    static thread_local std::vector<Vertex> verts;
    idx.clear();
    verts.clear();
    idx.reserve((count - 2) * 3);
    for (int i = 1; i < count - 1; i++) {
        idx.push_back(0);
        idx.push_back(i);
        idx.push_back(i + 1);
    }
    verts.reserve(count);
    for (int i = 0; i < count; i++) {
        verts.push_back({pts[i], {0, 0}, c});
    }
    dev->drawTriangles(verts.data(), count, idx.data(), (int)idx.size(), 0, false);
}

void fillPolygonConcave(RenderDevice* dev, const Vec2* pts, int count, const Color& c) {
    if (!dev || count < 3) return;
    float cx = 0, cy = 0;
    for (int i = 0; i < count; i++) { cx += pts[i].x; cy += pts[i].y; }
    cx /= count; cy /= count;
    // 性能优化：缓冲跨帧复用（同 fillPolygon）
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> idx;
    verts.clear();
    idx.clear();
    verts.reserve(count + 1);
    idx.reserve(count * 3);
    verts.push_back({{cx, cy}, {0, 0}, c});
    for (int i = 0; i < count; i++) {
        verts.push_back({pts[i], {0, 0}, c});
    }
    for (int i = 0; i < count; i++) {
        idx.push_back(0);
        idx.push_back(1 + i);
        idx.push_back(1 + (i + 1) % count);
    }
    dev->drawTriangles(verts.data(), (int)verts.size(), idx.data(), (int)idx.size(), 0, false);
}

void drawPolygonOutline(RenderDevice* dev, const Vec2* pts, int count, float penWidth, const Color& c) {
    if (!dev || count < 2) return;
    for (int i = 0; i < count; i++) {
        int j = (i + 1) % count;
        drawLine(dev, pts[i].x, pts[i].y, pts[j].x, pts[j].y, penWidth, c);
    }
}

void fillPie(RenderDevice* dev, float cx, float cy, float rx, float ry, float startAngleDeg, float sweepAngleDeg, const Color& c) {
    if (!dev || rx <= 0 || ry <= 0 || sweepAngleDeg <= 0) return;
    int segments = std::max(4, (int)(sweepAngleDeg / 5.0f) + 4);
    // 性能优化：缓冲跨帧复用（同 fillPolygon）
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> idx;
    verts.clear();
    idx.clear();
    verts.reserve(segments + 1);
    idx.reserve(segments * 3);
    verts.push_back({{cx, cy}, {0, 0}, c});
    float startRad = startAngleDeg * kPi / 180.0f;
    for (int i = 0; i <= segments; i++) {
        float a = startRad + (sweepAngleDeg * kPi / 180.0f) * i / segments;
        verts.push_back({{cx + rx * cosf(a), cy + ry * sinf(a)}, {0, 0}, c});
    }
    for (int i = 0; i < segments; i++) {
        idx.push_back(0);
        idx.push_back(1 + i);
        idx.push_back(1 + i + 1);
    }
    dev->drawTriangles(verts.data(), (int)verts.size(), idx.data(), (int)idx.size(), 0, false);
}

// ============================================================
// 带偏心圆洞的圆盘（OrbMenu 环形盘唯一实现；声明见 Element.h）
// 形状 = 盘内 ∩ 洞外（洞圆在盘沿咬一口，盘心恒在洞外 → 形状关于盘心星形）。
// 做法：以盘心为扇心，逐角度求「射线 ∩ 洞圆」的进入点 t0 ——
//   命中且 t0 < R → 边界取 t0（洞沿）；否则取 R（盘沿）。
// 这样洞沿是一段真正的圆弧。旧写法把洞圆上的点按「盘心角度」硬配到外圆
// 同角度上，对偏心洞是错的：盘会在光钮下半圈把洞填回去 → 光钮与盘连在一起。
// 不用 SDF 模式（模式 9 已被白板「圆角正 n 边形」占用）；缓冲跨帧复用。
// ============================================================
void fillRadialDiscWithHole(RenderDevice* dev, float cx, float cy, float R,
                            float holeCx, float holeCy, float holeR,
                            const Color& color) {
    if (!dev || R <= 0.0f) return;

    const int kSeg = 144;
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> idx;
    verts.clear();
    idx.clear();
    verts.reserve((size_t)kSeg + 1);
    idx.reserve((size_t)kSeg * 3);

    const float fx = cx - holeCx, fy = cy - holeCy;        // 盘心相对洞心
    const float c2 = fx * fx + fy * fy - holeR * holeR;    // 盘心在洞外 → c2 > 0
    verts.push_back({ Vec2(cx, cy), Vec2(0, 0), color });   // 扇心（盘心）

    const float kTwoPi = 6.28318530718f;
    for (int i = 0; i < kSeg; i++) {
        const float a = kTwoPi * (float)i / (float)kSeg;
        const float ca = cosf(a), sa = sinf(a);
        float r = R;
        if (holeR > 0.0f && c2 > 0.0f) {
            const float b = fx * ca + fy * sa;              // f·d
            const float disc = b * b - c2;
            if (disc > 0.0f) {
                const float t0 = -b - sqrtf(disc);          // 射线进入洞圆的最近点
                if (t0 > 0.0f && t0 < R) r = t0;
            }
        }
        verts.push_back({ Vec2(cx + ca * r, cy + sa * r), Vec2(0, 0), color });
    }
    for (int i = 0; i < kSeg; i++) {
        idx.push_back(0);
        idx.push_back((uint32_t)(1 + i));
        idx.push_back((uint32_t)(1 + (i + 1) % kSeg));
    }
    dev->drawTriangles(verts.data(), (int)verts.size(), idx.data(), (int)idx.size(), 0, false);
}

} // namespace ui