#pragma once
#include "../core/Math.h"

#include "../render/RenderDevice.h"
#include "Font.h"
#include <string>
#include <vector>

namespace ui {

void drawRect(RenderDevice* dev, const Rect& r, const Color& c);
void fillRectAA(RenderDevice* dev, const Rect& r, const Color& c);   // 同上但软边 AA（SDF 半径 0）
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
// 四角独立圆角的水平渐变矩形（滑条/进度"只圆起点端"的填充单源）：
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
// 圆角正 n 边形（SDF 模式 9 的系统原语，白板「矢量图」唯一入口）：
//   c/half = 元素中心与半宽高（屏幕坐标，沿元素自身两轴）；angDeg = 元素世界旋转角；
//   sides = 边数 3..64；startDeg = 首顶点角（-45 方 / -90 三角与多边形）；
//   roundPx = 四角圆润半径（像素）；aa = 该元素专属抗锯齿（走系统 SDF AA 开关）。
// 距离场、旋转、圆润、抗锯齿全部由渲染系统负责，业务禁止自搓顶点或羽化环。
void fillRoundedPolygon(RenderDevice* dev, const Vec2& c, const Vec2& half,
                        float angDeg, int sides, float startDeg, float roundPx,
                        bool aa, const Color& col);
// 圆角正 n 边形阴影（SDF 模式 10，白板矢量图专用）：参数同 fillRoundedPolygon，
//   额外 blur=模糊宽度(像素)、offsetY=竖直偏移(像素)、col=阴影色(通常黑+alpha)。
//   阴影形状与矢量图实体一致（多边形 SDF），不会像 drawShadow（圆角矩形 SDF）那样
//   在实体边缘外露出不透明黑底。
void drawShadowPolygon(RenderDevice* dev, const Vec2& c, const Vec2& half,
                       float angDeg, int sides, float startDeg, float roundPx,
                       float blur, float offsetY, const Color& col);

// 白板「预置外轮廓图形」（SDF 模式 11 的唯一入口，2026-12-05 新增）：
//   code = kPresetStar(五角星) / kPresetArrow(箭头)；形状顶点与距离场都在渲染系统里，
//   业务只给形状码。圆润沿用同一套「像素半径 = 比例 × 短半轴」，四角同值、内凹角同值，
//   旋转沿用元素世界旋转角；pr 上限由本函数夹到短半轴的 50%（再大就糊成一团）。
constexpr int kPresetStar  = 1;
constexpr int kPresetArrow = 2;
void fillPresetShape(RenderDevice* dev, const Vec2& c, const Vec2& half,
                     float angDeg, int code, float roundPx, bool aa, const Color& col);
// 同形状阴影（SDF 模式 11，blur>0 走渐变口径），形状与实体一致，不露圆角矩形黑底。
void drawShadowPresetShape(RenderDevice* dev, const Vec2& c, const Vec2& half,
                           float angDeg, int code, float roundPx,
                           float blur, float offsetY, const Color& col);

// 四角独立圆角矩形（可旋转，2026-12-05）：白板「方形」逐角圆润的唯一入口。
//   复用系统现成的四角圆角矩形距离场（SDF 模式 1/3），只多传一个元素旋转角；
//   tl/tr/br/bl 直接是像素半径，每个角互不影响（0 = 该角直角）。
//   四角顺序与方形顶点顺序一致：右上 → 右下 → 左下 → 左上。
void fillCornerRect(RenderDevice* dev, const Vec2& c, const Vec2& half, float angDeg,
                    float tl, float tr, float br, float bl, bool aa, const Color& col);
// 同形状阴影（SDF 模式 3 + 旋转），blur = 模糊宽度（像素）。
void drawShadowCornerRect(RenderDevice* dev, const Vec2& c, const Vec2& half, float angDeg,
                          float tl, float tr, float br, float bl,
                          float blur, float offsetY, const Color& col);
// 贴图四边形（元件）：图铺满元素框，可旋转、UV 含翻转，只走一次 drawTriangles。
// 贴图自己的边缘平滑不再由元素做——整帧统一交给 FSAA 后处理（present 前一趟）。
//   c/half = 元素框中心与半宽高（屏幕坐标，沿自身两轴）；angDeg = 元素世界旋转角；
//   uv[4] = 四角 UV（含翻转，顺序同屏幕四角：左上→右上→右下→左下）。
void drawSprite(RenderDevice* dev, uint32_t tex, const Vec2& c, const Vec2& half,
                float angDeg, const Vec2 uv[4], const Color& col);
void fillPolygonConcave(RenderDevice* dev, const Vec2* pts, int count, const Color& c);
void drawPolygonOutline(RenderDevice* dev, const Vec2* pts, int count, float penWidth, const Color& c);
void fillPie(RenderDevice* dev, float cx, float cy, float rx, float ry, float startAngleDeg, float sweepAngleDeg, const Color& c);
void drawArcEllipse(RenderDevice* dev, float cx, float cy, float rx, float ry, float penWidth, float startAngleDeg, float sweepAngleDeg, const Color& c);
void drawDiagonalGradientRect(RenderDevice* dev, const Rect& r, const Color& c1, const Color& c2);
void drawHorizontalGradientRect(RenderDevice* dev, const Rect& r, const Color& left, const Color& right);
void fillRadialGradientCircle(RenderDevice* dev, float cx, float cy, float maxR, const Color& centerColor, const Color& edgeColor);
// 带偏心圆洞的圆盘（OrbMenu 环形盘唯一实现：盘内 ∩ 洞外，三角带网格）
void fillRadialDiscWithHole(RenderDevice* dev, float cx, float cy, float R, float holeCx, float holeCy, float holeR, const Color& color);



} // namespace ui