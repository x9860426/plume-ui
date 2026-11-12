#pragma once
#include "../core/Math.h"

#include "../render/RenderDevice.h"
#include "Font.h"
#include <string>
#include <vector>

namespace ui {

void drawRect(RenderDevice* dev, const Rect& r, const Color& c);
void drawBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness);
void drawText(RenderDevice* dev, Font* font, const char* utf8,
              const Vec2& pos, const Color& c, float scale = 1.0f);

// 滚动容器统一走 RegionSystem（win/RegionSystem.h）：申请区域即获得
// 裁剪/滚轮/滚动条绘制与拖拽/hover/clamp 全套系统能力，禁用私有实现

void drawRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float radius);
// 四角独立圆角矩形（规范：每角半径独立配置，0=直角；系统 chrome 专用）
void drawCornerRadiiRect(RenderDevice* dev, const Rect& r, const Color& c,
                         float tl, float tr, float bl, float br);
void drawTopRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float topRadius);
void drawBottomRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float bottomRadius);
void drawLeftRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float leftRadius);
void drawRightRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float rightRadius);
void drawRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float radius);
void drawTopRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float topRadius);
void drawBottomRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float bottomRadius);
void drawLeftRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float leftRadius);
void drawRightRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float rightRadius);
void drawShadow(RenderDevice* dev, const Rect& r, float blur, float offsetY, const Color& c, float radius = 0.0f);
void drawBottomShadow(RenderDevice* dev, const Rect& r, float blur, float offsetY, const Color& c, float bottomRadius = 0.0f);
void drawGradientRect(RenderDevice* dev, const Rect& r, const Color& top, const Color& bottom);
void drawRoundedGradientRect(RenderDevice* dev, const Rect& r, const Color& top, const Color& bottom, float radius);
void drawRoundedGradientRectH(RenderDevice* dev, const Rect& r, const Color& left, const Color& right, float radius);
// 四角独立圆角的水平渐变矩形（滑条/进度「只圆起点端」的填充单源）：
// 进度填充应从轨道起点端继承圆角、终点端保持直角，四角同圆会把左端盖成方角。
void drawCornerRadiiGradientRectH(RenderDevice* dev, const Rect& r, const Color& left, const Color& right,
                                  float tl, float tr, float br, float bl);
void drawTopRoundedGradientRect(RenderDevice* dev, const Rect& r, const Color& top, const Color& bottom, float topRadius);
void drawArc(RenderDevice* dev, float cx, float cy, float radius, float penWidth,
             float startAngleDeg, float sweepAngleDeg, const Color& c, bool roundCap = false);
void drawLine(RenderDevice* dev, float x1, float y1, float x2, float y2, float thickness, const Color& c);
void fillCircle(RenderDevice* dev, float cx, float cy, float radius, const Color& c);
void drawCircle(RenderDevice* dev, float cx, float cy, float radius, float penWidth, const Color& c);
void fillTriangle(RenderDevice* dev, float x1, float y1, float x2, float y2, float x3, float y3, const Color& c);
void fillEllipse(RenderDevice* dev, float cx, float cy, float rx, float ry, const Color& c);
void drawEllipseOutline(RenderDevice* dev, float cx, float cy, float rx, float ry, float penWidth, const Color& c);
void fillPolygon(RenderDevice* dev, const Vec2* pts, int count, const Color& c);
void fillPolygonConcave(RenderDevice* dev, const Vec2* pts, int count, const Color& c);
void drawPolygonOutline(RenderDevice* dev, const Vec2* pts, int count, float penWidth, const Color& c);
void fillPie(RenderDevice* dev, float cx, float cy, float rx, float ry, float startAngleDeg, float sweepAngleDeg, const Color& c);
void drawArcEllipse(RenderDevice* dev, float cx, float cy, float rx, float ry, float penWidth, float startAngleDeg, float sweepAngleDeg, const Color& c);
void drawDiagonalGradientRect(RenderDevice* dev, const Rect& r, const Color& c1, const Color& c2);
void drawHorizontalGradientRect(RenderDevice* dev, const Rect& r, const Color& left, const Color& right);
void fillRadialGradientCircle(RenderDevice* dev, float cx, float cy, float maxR, const Color& centerColor, const Color& edgeColor);

// ============================================================
// 带偏心圆洞的径向渐变圆盘（甜甜圈菜单盘面唯一实现）
//
// 场景：圆盘上要「挖掉」一块圆形区域，透出下方背景（等价 CSS mask-image
//   radial-gradient 挖洞）。引擎没有 alpha 擦除/mask 能力 → 真穿透只能靠
//   「洞内不产生面片」，故按极角求边界后作扇三角化：
//   对每个极角 θ，从盘心射一条射线，求它与洞圆的最近交点 t（射线-圆二次
//   方程），边界半径取 min(R, t) —— 洞咬盘沿的那段自然退到洞的圆孤上，
//   其余段仍是盘沿。整条边界对盘心星形（洞心在盘外），扇形三角化成立。
// 顶点色：按「边界半径 / R」在 centerColor→edgeColor 间插值（径向渐变）。
// 前提：洞圆必须与盘沿相交（|h| + hr > R > |h| - hr）。这正是环形菜单
//   光钮的形态（光钮中心在盘沿外一点，洞比光钮大一圈 → 留出透明空隙）。
//   洞整块内嵌盘内（环形）不属本原语能力，此时退化为实心整盘。
// 参数均为屏幕像素；调用方负责乘 g_uiCtx.scale。
// ============================================================
void fillRadialDiscWithHole(RenderDevice* dev, float cx, float cy, float R,
                            float holeCx, float holeCy, float holeR,
                            const Color& color);

// ============================================================
// 垂直线性渐变实心圆（上亮下暗）
//
// 场景：光钮/球体这类「有体积感」的圆形按钮，需要 CSS linear-gradient(180deg)
//   的效果；fillRadialGradientCircle 是同心径向渐变，做不到上下分色。
// 实现：三角扇 96 段，顶点色按 y 在 top→bottom 间插值，单次 drawTriangles。
// 参数均为屏幕像素；调用方负责乘 g_uiCtx.scale。
// ============================================================
void fillVerticalGradientCircle(RenderDevice* dev, float cx, float cy, float r,
                                const Color& top, const Color& bottom);



} // namespace ui