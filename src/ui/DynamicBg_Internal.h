#pragma once
// DynamicBg 内部共享头：DynamicBg.cpp（样式 1~12 + 派发）与 DynamicBg_Part2.cpp（样式 13~28）共用。
#include "DynamicBg.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "Element.h"
#include <cmath>
#include <GLFW/glfw3.h>

namespace ui {

float dynBgTime();   // 动态背景时钟只读访问器（写入仍在 DynamicBg.cpp 的 updateDynamicBg，单一变量不外露）
inline const float PI = kPi;
inline const float TAU = 6.28318f;

inline void fillRectDyn(RenderDevice* dev, float x1, float y1, float x2, float y2, int r, int gg, int b, int a) {
    drawRect(dev, Rect(x1, y1, x2 - x1, y2 - y1), Color::rgb(r, gg, b, a));
}

inline void drawLineDyn(RenderDevice* dev, float x1, float y1, float x2, float y2, int r, int gg, int b, int a, float thick) {
    drawLine(dev, x1, y1, x2, y2, thick, Color::rgb(r, gg, b, a));
}

inline void fillCircleDyn(RenderDevice* dev, float cx, float cy, float radius, int r, int gg, int b, int a) {
    if (radius < 0.5f) return;
    fillEllipse(dev, cx, cy, radius, radius, Color::rgb(r, gg, b, a));
}

inline void drawCircleDyn(RenderDevice* dev, float cx, float cy, float radius, int r, int gg, int b, int a, float thick) {
    if (radius < 0.5f) return;
    drawEllipseOutline(dev, cx, cy, radius, radius, thick, Color::rgb(r, gg, b, a));
}

inline void fillQuadDyn(RenderDevice* dev, Vec2 p1, Vec2 p2, Vec2 p3, Vec2 p4, int r, int gg, int b, int a) {
    Vec2 pts[4] = {p1, p2, p3, p4};
    fillPolygon(dev, pts, 4, Color::rgb(r, gg, b, a));
}

inline void fillPolyDyn(RenderDevice* dev, Vec2* pts, int count, int r, int gg, int b, int a) {
    fillPolygonConcave(dev, pts, count, Color::rgb(r, gg, b, a));
}

inline void drawPolyClosedDyn(RenderDevice* dev, Vec2* pts, int count, int r, int gg, int b, int a, float thick) {
    drawPolygonOutline(dev, pts, count, thick, Color::rgb(r, gg, b, a));
}

inline void fillTriangleDyn(RenderDevice* dev, Vec2 p1, Vec2 p2, Vec2 p3, int r, int gg, int b, int a) {
    fillTriangle(dev, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, Color::rgb(r, gg, b, a));
}

// 样式 13~28（DynamicBg_Part2.cpp 定义，drawDynamicBg 派发）
void drawDynMatrixCode(RenderDevice* dev, int w, int h);
void drawDynQuantumField(RenderDevice* dev, int w, int h);
void drawDynVortexMatrix(RenderDevice* dev, int w, int h);
void drawDynLavaMatrix(RenderDevice* dev, int w, int h);
void drawDynDarkMatter(RenderDevice* dev, int w, int h);
void drawDynSpacetimeGrid(RenderDevice* dev, int w, int h);
void drawDynPhotonMatrix(RenderDevice* dev, int w, int h);
void drawDynPlasmaMatrix(RenderDevice* dev, int w, int h);
void drawDynNeonPulse(RenderDevice* dev, int w, int h);
void drawDynEmeraldMatrix(RenderDevice* dev, int w, int h);
void drawDynBambooSway(RenderDevice* dev, int w, int h);
void drawDynMechanicalGears(RenderDevice* dev, int w, int h);
void drawDynPhantomChess(RenderDevice* dev, int w, int h);
void drawDynStardustSymphony(RenderDevice* dev, int w, int h);
void drawDynSpacetimeTapestry(RenderDevice* dev, int w, int h);
void drawDynSpacetimeButterfly(RenderDevice* dev, int w, int h);

} // namespace ui
