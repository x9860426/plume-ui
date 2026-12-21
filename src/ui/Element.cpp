#include "Element.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "../core/Log.h"
#include <cstring>
#include <cmath>
#include <algorithm>

namespace ui {

static uint32_t decodeUtf8(const char*& s, const char* end) {
    if (s >= end) return 0;
    uint8_t c = uint8_t(*s++);
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0) {
        uint32_t r = c & 0x1F; if (s < end) r = (r << 6) | (*s++ & 0x3F); return r;
    }
    if ((c & 0xF0) == 0xE0) {
        uint32_t r = c & 0x0F;
        if (s < end) r = (r << 6) | (*s++ & 0x3F);
        if (s < end) r = (r << 6) | (*s++ & 0x3F);
        return r;
    }
    if ((c & 0xF8) == 0xF0) {
        uint32_t r = c & 0x07;
        if (s < end) r = (r << 6) | (*s++ & 0x3F);
        if (s < end) r = (r << 6) | (*s++ & 0x3F);
        if (s < end) r = (r << 6) | (*s++ & 0x3F);
        return r;
    }
    return 0x3F;
}


static float clampRadius(float rad, float w, float h) {
    if (rad * 2 > w) rad = w * 0.5f;
    if (rad * 2 > h) rad = h * 0.5f;
    return rad;
}

// 圆角正 n 边形（SDF 模式 9）：白板「矢量图」的唯一绘制原语。
//   c/half   = 元素中心与半宽高（屏幕坐标，沿元素自身的两轴）
//   angDeg   = 元素世界旋转角（度）
//   sides    = 边数 3..64；startDeg = 首顶点角（-45 方 / -90 三角与多边形）
//   roundPx  = 四角圆润半径（像素，0 = 尖角；取到 min(half) 时收敛成内切圆）
//   aa       = 该元素专属抗锯齿：开 = 系统软边，关 = 硬边（临时改系统 AA 开关，画完恢复）
// 距离场与 AA 全由渲染系统（SDF 着色器 + setAAEnabled）负责，业务不许自搓顶点/羽化环。
void fillRoundedPolygon(RenderDevice* dev, const Vec2& c, const Vec2& half,
                        float angDeg, int sides, float startDeg, float roundPx,
                        bool aa, const Color& col) {
    if (!dev || sides < 3 || half.x <= 0.0f || half.y <= 0.0f) return;
    // 圆润封顶到「内切圆半径 = 短半轴 × cos(π/sides)」：角一旦磨过内切圆，形状就塌成圆，
    // 三角/低边数尤其明显（三个角「挤到中心」+ 边缘发虚都是这个原因）。
    const float maxRound = std::min(half.x, half.y) * std::cos(kPi / (float)sides);
    roundPx = std::min(std::max(0.0f, roundPx), maxRound);
    // 元素这一格只在引擎 AA 开着时才生效（元素关 = 硬边；引擎关 = 整屏都不做 AA，元素开关不算数）
    const bool aaWas = dev->aaEnabled();
    dev->setAAEnabled(aaWas && aa);
    dev->setSDFParams(9, c.x - half.x, c.y - half.y, half.x * 2.0f, half.y * 2.0f,
                      (float)sides, startDeg, roundPx, angDeg, 0.0f);
    const float m = 2.0f;                       // SDF 外扩边距（与其它 SDF 图元同口径）
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x - m, -half.y - m), Vec2(half.x + m, -half.y - m),
                          Vec2(half.x + m, half.y + m),  Vec2(-half.x - m, half.y + m) };
    Vertex v[4];
    for (int i = 0; i < 4; i++) {
        const Vec2 w(c.x + loc[i].x * ca - loc[i].y * sa, c.y + loc[i].x * sa + loc[i].y * ca);
        v[i] = { w, Vec2(0.5f, 0.5f), col };
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    dev->setAAEnabled(aaWas);
}

// 圆角正 n 边形阴影（SDF 模式 10）：与 fillRoundedPolygon 同形状，但 alpha = 内部0 /
//   边缘外 blur 像素渐变到0（阴影口径，不画实体内部）。阴影形状匹配矢量图实体，
//   不会像 drawShadow（圆角矩形 SDF 模式 3）那样在三角形/多边形角外露出黑底。
void drawShadowPolygon(RenderDevice* dev, const Vec2& c, const Vec2& half,
                       float angDeg, int sides, float startDeg, float roundPx,
                       float blur, float offsetY, const Color& col) {
    if (!dev || sides < 3 || half.x <= 0.0f || half.y <= 0.0f || blur <= 0.0f) return;
    const float maxRound = std::min(half.x, half.y) * std::cos(kPi / (float)sides);
    roundPx = std::min(std::max(0.0f, roundPx), maxRound);
    // SDF 模式 10：参数同模式 9，第10参数 = blur（uBorderThickness）
    dev->setSDFParams(10, c.x - half.x, c.y - half.y + offsetY, half.x * 2.0f, half.y * 2.0f,
                      (float)sides, startDeg, roundPx, angDeg, blur);
    // quad 外扩 = blur + aaW（与 drawShadow 同口径，覆盖阴影模糊扩散范围）
    const float m = blur + 2.0f;
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x - m, -half.y - m), Vec2(half.x + m, -half.y - m),
                          Vec2(half.x + m, half.y + m),  Vec2(-half.x - m, half.y + m) };
    Vertex v[4];
    for (int i = 0; i < 4; i++) {
        const Vec2 w(c.x + loc[i].x * ca - loc[i].y * sa,
                     c.y + offsetY + loc[i].x * sa + loc[i].y * ca);
        v[i] = { w, Vec2(0.5f, 0.5f), col };
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// 四角独立圆角矩形（可旋转）：白板「方形」的逐角圆润入口。
//   距离场用系统现成的四角半径版（SDF 模式 1 填充 / 3 阴影），旋转交给 setSDFRotation，
//   画完立刻归零 —— 其它图元不吃这个值。四角顺序：右上 → 右下 → 左下 → 左上。
static void cornerRectClamp(float& v, float cap) { v = std::min(std::max(0.0f, v), cap); }

void fillCornerRect(RenderDevice* dev, const Vec2& c, const Vec2& half, float angDeg,
                    float tl, float tr, float br, float bl, bool aa, const Color& col) {
    if (!dev || half.x <= 0.0f || half.y <= 0.0f) return;
    const float cap = std::min(half.x, half.y);
    cornerRectClamp(tl, cap); cornerRectClamp(tr, cap);
    cornerRectClamp(br, cap); cornerRectClamp(bl, cap);
    // 元素这一格只在引擎 AA 开着时才生效（与 fillRoundedPolygon 同一口径）
    const bool aaWas = dev->aaEnabled();
    dev->setAAEnabled(aaWas && aa);
    dev->setSDFParams(1, c.x - half.x, c.y - half.y, half.x * 2.0f, half.y * 2.0f,
                      tl, tr, br, bl, 0.0f);
    dev->setSDFRotation(angDeg);
    const float m = 2.0f;
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x - m, -half.y - m), Vec2(half.x + m, -half.y - m),
                          Vec2(half.x + m, half.y + m),  Vec2(-half.x - m, half.y + m) };
    Vertex v[4];
    for (int i = 0; i < 4; i++) {
        const Vec2 w(c.x + loc[i].x * ca - loc[i].y * sa, c.y + loc[i].x * sa + loc[i].y * ca);
        v[i] = { w, Vec2(0.5f, 0.5f), col };
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    dev->setSDFRotation(0.0f);
    dev->setAAEnabled(aaWas);
}

// 同形状阴影（SDF 模式 3 + 旋转）：alpha = 内部0 / 边缘外 blur 像素渐变到0。
void drawShadowCornerRect(RenderDevice* dev, const Vec2& c, const Vec2& half, float angDeg,
                          float tl, float tr, float br, float bl,
                          float blur, float offsetY, const Color& col) {
    if (!dev || half.x <= 0.0f || half.y <= 0.0f || blur <= 0.0f) return;
    const float cap = std::min(half.x, half.y);
    cornerRectClamp(tl, cap); cornerRectClamp(tr, cap);
    cornerRectClamp(br, cap); cornerRectClamp(bl, cap);
    dev->setSDFParams(3, c.x - half.x, c.y - half.y + offsetY, half.x * 2.0f, half.y * 2.0f,
                      tl, tr, br, bl, blur);
    dev->setSDFRotation(angDeg);
    const float m = blur + 2.0f;
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x - m, -half.y - m), Vec2(half.x + m, -half.y - m),
                          Vec2(half.x + m, half.y + m),  Vec2(-half.x - m, half.y + m) };
    Vertex v[4];
    for (int i = 0; i < 4; i++) {
        const Vec2 w(c.x + loc[i].x * ca - loc[i].y * sa,
                     c.y + offsetY + loc[i].x * sa + loc[i].y * ca);
        v[i] = { w, Vec2(0.5f, 0.5f), col };
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    dev->setSDFRotation(0.0f);
}

// 「预置外轮廓图形」（SDF 模式 11）：星形 / 箭头的唯一绘制原语。
//   形状顶点表在着色器里（presetVert），这里只把「半框、旋转、圆润、AA」交给渲染系统；
//   圆润半径夹到短半轴的 50%：内凹角磨过一半就糊成一团，没有观感意义。
void fillPresetShape(RenderDevice* dev, const Vec2& c, const Vec2& half,
                     float angDeg, int code, float roundPx, bool aa, const Color& col) {
    if (!dev || half.x <= 0.0f || half.y <= 0.0f) return;
    roundPx = std::min(std::max(0.0f, roundPx), std::min(half.x, half.y) * 0.5f);
    const bool aaWas = dev->aaEnabled();
    dev->setAAEnabled(aaWas && aa);
    // setSDFParams 形参序 (TL, TR, BR, BL, border)：TL=圆润(px) TR=旋转角 BR=形状码
    dev->setSDFParams(11, c.x - half.x, c.y - half.y, half.x * 2.0f, half.y * 2.0f,
                      roundPx, angDeg, (float)code, 0.0f, 0.0f);
    const float m = 2.0f;
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x - m, -half.y - m), Vec2(half.x + m, -half.y - m),
                          Vec2(half.x + m, half.y + m),  Vec2(-half.x - m, half.y + m) };
    Vertex v[4];
    for (int i = 0; i < 4; i++) {
        const Vec2 w(c.x + loc[i].x * ca - loc[i].y * sa, c.y + loc[i].x * sa + loc[i].y * ca);
        v[i] = { w, Vec2(0.5f, 0.5f), col };
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    dev->setAAEnabled(aaWas);
}

// 同形状阴影（SDF 模式 11 + border=blur）：alpha = 内部0 / 边缘外 blur 渐变到0。
void drawShadowPresetShape(RenderDevice* dev, const Vec2& c, const Vec2& half,
                           float angDeg, int code, float roundPx,
                           float blur, float offsetY, const Color& col) {
    if (!dev || half.x <= 0.0f || half.y <= 0.0f || blur <= 0.0f) return;
    roundPx = std::min(std::max(0.0f, roundPx), std::min(half.x, half.y) * 0.5f);
    dev->setSDFParams(11, c.x - half.x, c.y - half.y + offsetY, half.x * 2.0f, half.y * 2.0f,
                      roundPx, angDeg, (float)code, 0.0f, blur);
    const float m = blur + 2.0f;
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x - m, -half.y - m), Vec2(half.x + m, -half.y - m),
                          Vec2(half.x + m, half.y + m),  Vec2(-half.x - m, half.y + m) };
    Vertex v[4];
    for (int i = 0; i < 4; i++) {
        const Vec2 w(c.x + loc[i].x * ca - loc[i].y * sa,
                     c.y + offsetY + loc[i].x * sa + loc[i].y * ca);
        v[i] = { w, Vec2(0.5f, 0.5f), col };
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// 贴图四边形（元件）：图铺满元素框，可旋转、UV 含翻转，一次 drawTriangles 画完。
//   贴图边缘的平滑不再由元素自己处理 —— 统一交给整帧的 FSAA 后处理（present 前一趟），
//   所以这里既不外扩、也不碰 SDF，落到合批快路径。
void drawSprite(RenderDevice* dev, uint32_t tex,
                  const Vec2& c, const Vec2& half, float angDeg,
                  const Vec2 uv[4], const Color& col) {
    if (!dev || !tex || half.x <= 0.0f || half.y <= 0.0f) return;
    const float rad = angDeg * kPi / 180.0f;
    const float ca = std::cos(rad), sa = std::sin(rad);
    const Vec2 loc[4] = { Vec2(-half.x, -half.y), Vec2(half.x, -half.y),
                          Vec2(half.x,  half.y), Vec2(-half.x, half.y) };
    Vertex vs[4];
    for (int i = 0; i < 4; i++)
        vs[i] = { Vec2(c.x + loc[i].x * ca - loc[i].y * sa,
                       c.y + loc[i].x * sa + loc[i].y * ca), uv[i], col };
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(vs, 4, idx, 6, tex, true);
}

void drawRect(RenderDevice* dev, const Rect& r, const Color& c) {
    if (!dev) return;
    float x0 = r.pos.x, y0 = r.pos.y;
    float x1 = x0 + r.size.x, y1 = y0 + r.size.y;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);
}

// 直角矩形填充 + 软边 AA（SDF 模式 1、半径 0）。
// drawRect 是纯顶点四边形：可合批但边缘硬；需要「和系统其它 SDF 图元一样的边」时用这个
// （构图红线、辅助线这类细长条最明显）。AA 开关跟随全局 uAAOn。
void fillRectAA(RenderDevice* dev, const Rect& r, const Color& c) {
    if (!dev || r.size.x <= 0.0f || r.size.y <= 0.0f) return;
    const float aaW = 2.0f;
    const float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    const float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawBorder(RenderDevice* dev, const Rect& r, const Color& c, float t) {
    // 直角描边：SDF 模式 2 + radius=0（中心对齐、厚度精确、软边 AA）
    // 替代旧四条 drawRect 硬拼（无 AA 且厚度非整数时左上/右下不均）
    if (!dev) return;
    dev->setSDFParams(2, r.pos.x, r.pos.y, r.size.x, r.size.y, 0, 0, 0, 0, t);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float radius) {
    if (!dev) return;
    float rad = clampRadius(radius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawRect(dev, r, c); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, rad, rad, rad, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// 四角独立圆角矩形：SDF 着色器原生支持四角独立半径（四槽位），
// 每角单独 clamp（不超过宽/高的一半），任意一角为 0 时该角绘制直角。
void drawCornerRadiiRect(RenderDevice* dev, const Rect& r, const Color& c,
                         float tl, float tr, float bl, float br) {
    if (!dev) return;
    float hw = r.size.x * 0.5f, hh = r.size.y * 0.5f;
    if (tl > hw) tl = hw;  if (tl > hh) tl = hh;
    if (tr > hw) tr = hw;  if (tr > hh) tr = hh;
    if (bl > hw) bl = hw;  if (bl > hh) bl = hh;
    if (br > hw) br = hw;  if (br > hh) br = hh;
    if (tl < 1.0f && tr < 1.0f && bl < 1.0f && br < 1.0f) { drawRect(dev, r, c); return; }

    // setSDFParams 形参序为 (TL, TR, BR, BL)：BR 在 BL 前（与 RenderDevice.h 一致）
    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, tl, tr, br, bl, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawTopRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float topRadius) {
    if (!dev) return;
    float rad = clampRadius(topRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawRect(dev, r, c); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, rad, 0, 0, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawBottomRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float bottomRadius) {
    if (!dev) return;
    float rad = clampRadius(bottomRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawRect(dev, r, c); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, 0, 0, rad, rad, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawLeftRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float leftRadius) {
    if (!dev) return;
    float rad = clampRadius(leftRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawRect(dev, r, c); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, 0, 0, rad, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawRightRoundedRect(RenderDevice* dev, const Rect& r, const Color& c, float rightRadius) {
    if (!dev) return;
    float rad = clampRadius(rightRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawRect(dev, r, c); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, 0, rad, rad, 0, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float radius) {
    if (!dev) return;
    float rad = clampRadius(radius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawBorder(dev, r, c, thickness); return; }

    dev->setSDFParams(2, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, rad, rad, rad, thickness);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawTopRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float topRadius) {
    if (!dev) return;
    float rad = clampRadius(topRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawBorder(dev, r, c, thickness); return; }

    dev->setSDFParams(2, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, rad, 0, 0, thickness);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawBottomRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float bottomRadius) {
    if (!dev) return;
    float rad = clampRadius(bottomRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawBorder(dev, r, c, thickness); return; }

    dev->setSDFParams(2, r.pos.x, r.pos.y, r.size.x, r.size.y, 0, 0, rad, rad, thickness);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawLeftRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float leftRadius) {
    if (!dev) return;
    float rad = clampRadius(leftRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawBorder(dev, r, c, thickness); return; }

    dev->setSDFParams(2, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, 0, 0, rad, thickness);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawRightRoundedBorder(RenderDevice* dev, const Rect& r, const Color& c, float thickness, float rightRadius) {
    if (!dev) return;
    float rad = clampRadius(rightRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawBorder(dev, r, c, thickness); return; }

    dev->setSDFParams(2, r.pos.x, r.pos.y, r.size.x, r.size.y, 0, rad, rad, 0, thickness);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawShadow(RenderDevice* dev, const Rect& r, float blur, float offsetY, const Color& c, float radius) {
    if (!dev || blur <= 0) return;
    float rad = clampRadius(radius, r.size.x, r.size.y);

    dev->setSDFParams(3, r.pos.x, r.pos.y + offsetY, r.size.x, r.size.y, rad, rad, rad, rad, blur);

    const float aaW = 2.0f;
    float x0 = r.pos.x - blur - aaW;
    float y0 = r.pos.y + offsetY - blur - aaW;
    float x1 = r.pos.x + r.size.x + blur + aaW;
    float y1 = r.pos.y + offsetY + r.size.y + blur + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawBottomShadow(RenderDevice* dev, const Rect& r, float blur, float offsetY, const Color& c, float bottomRadius) {
    if (!dev || blur <= 0) return;
    float rad = clampRadius(bottomRadius, r.size.x, r.size.y);

    dev->setSDFParams(3, r.pos.x, r.pos.y + offsetY, r.size.x, r.size.y, 0, 0, rad, rad, blur);

    const float aaW = 2.0f;
    float x0 = r.pos.x - blur - aaW;
    float y0 = r.pos.y + offsetY - blur - aaW;
    float x1 = r.pos.x + r.size.x + blur + aaW;
    float y1 = r.pos.y + offsetY + r.size.y + blur + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c},
        {{x1, y0}, {1, 0}, c},
        {{x1, y1}, {1, 1}, c},
        {{x0, y1}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}


void drawGradientRect(RenderDevice* dev, const Rect& r, const Color& top, const Color& bottom) {
    if (!dev) return;
    float x0 = r.pos.x, y0 = r.pos.y;
    float x1 = x0 + r.size.x, y1 = y0 + r.size.y;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, top},
        {{x1, y0}, {1, 0}, top},
        {{x1, y1}, {1, 1}, bottom},
        {{x0, y1}, {0, 1}, bottom},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);
}

void drawRoundedGradientRect(RenderDevice* dev, const Rect& r, const Color& top, const Color& bottom, float radius) {
    if (!dev) return;
    float rad = clampRadius(radius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawGradientRect(dev, r, top, bottom); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, rad, rad, rad, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, top},
        {{x1, y0}, {1, 0}, top},
        {{x1, y1}, {1, 1}, bottom},
        {{x0, y1}, {0, 1}, bottom},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

// 左右水平渐变圆角矩形（进度条/滑条填充：左 accent → 右 accent2）
void drawCornerRadiiGradientRectH(RenderDevice* dev, const Rect& r, const Color& left, const Color& right,
                                  float tl, float tr, float br, float bl) {
    if (!dev) return;
    // 每角先按矩形尺寸夹取（与 drawCornerRadiiRect 同一规则），再决定是否走 SDF
    tl = clampRadius(tl, r.size.x, r.size.y);
    tr = clampRadius(tr, r.size.x, r.size.y);
    br = clampRadius(br, r.size.x, r.size.y);
    bl = clampRadius(bl, r.size.x, r.size.y);
    const bool sdf = (tl >= 1.0f || tr >= 1.0f || br >= 1.0f || bl >= 1.0f);

    if (sdf)
        dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, tl, tr, br, bl, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    // 左列 = left 右列 = right：vColor 顶点插值即水平渐变
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, left},
        {{x1, y0}, {1, 0}, right},
        {{x1, y1}, {1, 1}, right},
        {{x0, y1}, {0, 1}, left},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    if (sdf)
        dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawRoundedGradientRectH(RenderDevice* dev, const Rect& r, const Color& left, const Color& right, float radius) {
    // 四角同圆 = 每角独立实现的薄封装（禁止两份渐变顶点代码）
    float rad = clampRadius(radius, r.size.x, r.size.y);
    drawCornerRadiiGradientRectH(dev, r, left, right, rad, rad, rad, rad);
}


void drawTopRoundedGradientRect(RenderDevice* dev, const Rect& r, const Color& top, const Color& bottom, float topRadius) {
    if (!dev) return;
    float rad = clampRadius(topRadius, r.size.x, r.size.y);
    if (rad < 1.0f) { drawGradientRect(dev, r, top, bottom); return; }

    dev->setSDFParams(1, r.pos.x, r.pos.y, r.size.x, r.size.y, rad, rad, 0, 0, 0);

    const float aaW = 2.0f;
    float x0 = r.pos.x - aaW, y0 = r.pos.y - aaW;
    float x1 = r.pos.x + r.size.x + aaW, y1 = r.pos.y + r.size.y + aaW;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, top},
        {{x1, y0}, {1, 0}, top},
        {{x1, y1}, {1, 1}, bottom},
        {{x0, y1}, {0, 1}, bottom},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);

    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}


void drawArc(RenderDevice* dev, float cx, float cy, float radius, float penWidth,
             float startAngleDeg, float sweepAngleDeg, const Color& c, bool roundCap) {
    if (!dev || sweepAngleDeg <= 0 || radius <= 0 || penWidth <= 0) return;
    // SDF 弧描边（模式7，单 draw call 软边 AA；替代旧多边形条带硬边实现）
    drawArcEllipse(dev, cx, cy, radius, radius, penWidth, startAngleDeg, sweepAngleDeg, c);
    if (roundCap) {
        // 圆头：两端各一个 SDF 实心圆（半径 = 半线宽，软边 AA）
        float halfPen = penWidth * 0.5f;
        float aStart = startAngleDeg * kPi / 180.0f;
        float aEnd = (startAngleDeg + sweepAngleDeg) * kPi / 180.0f;
        fillCircle(dev, cx + radius * cosf(aStart), cy + radius * sinf(aStart), halfPen, c);
        fillCircle(dev, cx + radius * cosf(aEnd), cy + radius * sinf(aEnd), halfPen, c);
    }
}


void drawText(RenderDevice* dev, Font* font, const char* utf8,
              const Vec2& pos, const Color& c, float scale) {
    if (!dev || !font || !font->isReady() || !utf8) return;
    if (!font->hasAllGlyphs(utf8)) {
        font->ensureGlyphs(dev, utf8);
        if (!font->isReady()) return;
        // P3.5 字体回退链：主字体缺的字 → 让回退字体也把这段文本里它有的字烘进各自图集
        for (Font* fb : font->fallbacks()) {
            if (fb && fb->isReady() && !fb->hasAllGlyphs(utf8)) fb->ensureGlyphs(dev, utf8);
        }
    }
    float actualScale = scale * font->renderScale();
    // 性能优化：顶点/索引缓冲 static thread_local 跨帧复用——clear() 保
    // 容量，文字渲染（每帧最高频路径）零堆分配（旧实现每次调用局部
    // 构造 vector 均触发堆分配+释放）。本函数独占缓冲，与其他图元绘
    // 制函数互不别名（仅自递归不安全，drawText 无自递归）
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> idx;
    verts.clear();
    idx.clear();
    verts.reserve(std::strlen(utf8) * 4);
    idx.reserve(std::strlen(utf8) * 6);

    float penX = 0.f;
    float baseline = pos.y + font->ascent() * actualScale;
    const char* s = utf8;
    const char* e = s + std::strlen(utf8);
    // P3.5 回退链多纹理：连续同归属字体的字形成一段，切字体（=切图集纹理）时先 flush 上一段。
    Font* runFont = nullptr;
    auto flushRun = [&]() {
        if (!verts.empty() && runFont) {
            dev->drawTriangles(verts.data(), (int)verts.size(),
                               idx.data(), (int)idx.size(),
                               runFont->textureId(), true);
        }
        verts.clear();
        idx.clear();
        runFont = nullptr;
    };
    while (s < e) {
        uint32_t cp = decodeUtf8(s, e);
        if (!cp) break;
        Font* gf = font;
        GlyphQuad q;
        bool ok = font->lookupGlyph(cp, q);                       // 主字体直查
        if (!ok) {
            if (Font* fb = font->fallbackForGlyph(cp, q)) gf = fb; // 回退链（命中打日志一次）
            else ok = font->getQuad(cp, q);                        // 都没有 → 主字体 '?'
        }
        if (!ok) continue;
        if (runFont && gf != runFont) flushRun();
        runFont = gf;
        float x0 = pos.x + (penX + q.x0) * actualScale;
        float y0 = baseline + q.y0 * actualScale;
        float x1 = pos.x + (penX + q.x1) * actualScale;
        float y1 = baseline + q.y1 * actualScale;
        uint32_t b = (uint32_t)verts.size();
        verts.push_back({{x0, y0}, {q.u0, q.v0}, c});
        verts.push_back({{x1, y0}, {q.u1, q.v0}, c});
        verts.push_back({{x1, y1}, {q.u1, q.v1}, c});
        verts.push_back({{x0, y1}, {q.u0, q.v1}, c});
        idx.push_back(b + 0); idx.push_back(b + 1); idx.push_back(b + 2);
        idx.push_back(b + 0); idx.push_back(b + 2); idx.push_back(b + 3);
        penX += q.advance;
    }
    flushRun();
}


// ============================================================
// SDF 图元公共入口：四边形 quad 覆盖图元包围盒（外扩 AA 边距），
// 着色器按 mode 计算距离场做软边抗锯齿（GL/VK 同一管线）：
//   4=椭圆填充  5=椭圆描边  6=线段  7=椭圆弧描边  8=三角形填充
// 参数槽位：模式 1/4/5/7 → (x,y,w,h)=包围矩形（椭圆内切）；
//   6 → (p0,p1)=线段两端点；8 → (p0,p1)=顶点0/1，(tl,tr)=顶点2
// ============================================================
static void sdfQuad(RenderDevice* dev, const Rect& r, const Color& c, int mode,
                    float p0x, float p0y, float p1x, float p1y,
                    float tl, float tr, float br, float bl, float th) {
    if (!dev) return;
    const float aaW = 2.0f;
    Vertex v[4] = {
        {{r.pos.x - aaW, r.pos.y - aaW}, {0, 0}, c},
        {{r.pos.x + r.size.x + aaW, r.pos.y - aaW}, {1, 0}, c},
        {{r.pos.x + r.size.x + aaW, r.pos.y + r.size.y + aaW}, {1, 1}, c},
        {{r.pos.x - aaW, r.pos.y + r.size.y + aaW}, {0, 1}, c},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->setSDFParams(mode, p0x, p0y, p1x, p1y, tl, tr, br, bl, th);
    dev->drawTriangles(v, 4, idx, 6, 0, false);
    dev->setSDFParams(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

void drawLine(RenderDevice* dev, float x1, float y1, float x2, float y2, float thickness, const Color& c) {
    if (!dev || thickness <= 0) return;
    // SDF 线段（平端点）：p0=端点A p1=端点B，quad=线段包围盒外扩半线宽
    float pad = thickness * 0.5f;
    float x0 = std::min(x1, x2) - pad, y0 = std::min(y1, y2) - pad;
    float xM = std::max(x1, x2) + pad, yM = std::max(y1, y2) + pad;
    sdfQuad(dev, Rect(Vec2(x0, y0), Vec2(xM - x0, yM - y0)), c, 6,
            x1, y1, x2, y2, 0, 0, 0, 0, thickness);
}

void fillCircle(RenderDevice* dev, float cx, float cy, float radius, const Color& c) {
    if (!dev || radius <= 0) return;
    // SDF 椭圆填充：内切于包围矩形（软边 AA，悬浮球/按钮图形共用）
    sdfQuad(dev, Rect(Vec2(cx - radius, cy - radius), Vec2(radius * 2, radius * 2)),
            c, 4, cx - radius, cy - radius, radius * 2, radius * 2, 0, 0, 0, 0, 0);
}

void drawCircle(RenderDevice* dev, float cx, float cy, float radius, float penWidth, const Color& c) {
    if (!dev || radius <= 0 || penWidth <= 0) return;
    // SDF 椭圆描边：内切矩形=椭圆包围盒，quad 外扩 penWidth
    float e = radius + penWidth;
    sdfQuad(dev, Rect(Vec2(cx - e, cy - e), Vec2(e * 2, e * 2)),
            c, 5, cx - radius, cy - radius, radius * 2, radius * 2, 0, 0, 0, 0, penWidth);
}

void fillTriangle(RenderDevice* dev, float x1, float y1, float x2, float y2, float x3, float y3, const Color& c) {
    if (!dev) return;
    // SDF 三角形填充：p0/p1/p2 = 三顶点（软边 AA，图钉尖共用）
    float x0 = std::min(x1, std::min(x2, x3)), xM = std::max(x1, std::max(x2, x3));
    float y0 = std::min(y1, std::min(y2, y3)), yM = std::max(y1, std::max(y2, y3));
    sdfQuad(dev, Rect(Vec2(x0, y0), Vec2(xM - x0, yM - y0)),
            c, 8, x1, y1, x2, y2, x3, y3, 0, 0, 0);
}

void fillEllipse(RenderDevice* dev, float cx, float cy, float rx, float ry, const Color& c) {
    if (!dev || rx <= 0 || ry <= 0) return;
    // SDF 椭圆填充：内切于包围矩形（软边 AA，悬浮球高光/阴影共用）
    sdfQuad(dev, Rect(Vec2(cx - rx, cy - ry), Vec2(rx * 2, ry * 2)),
            c, 4, cx - rx, cy - ry, rx * 2, ry * 2, 0, 0, 0, 0, 0);
}

void drawEllipseOutline(RenderDevice* dev, float cx, float cy, float rx, float ry, float penWidth, const Color& c) {
    if (!dev || rx <= 0 || ry <= 0 || penWidth <= 0) return;
    int segments = std::max(16, (int)(std::max(rx, ry) * 0.5f) + 16);
    for (int i = 0; i < segments; i++) {
        float a1 = i * 2.0f * kPi / segments;
        float a2 = (i + 1) * 2.0f * kPi / segments;
        drawLine(dev, cx + rx * cosf(a1), cy + ry * sinf(a1),
                 cx + rx * cosf(a2), cy + ry * sinf(a2), penWidth, c);
    }
}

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

void fillPolygonConcave(RenderDevice* dev, const Vec2* pts, int count, const Color& c) {    if (!dev || count < 3) return;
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

void drawArcEllipse(RenderDevice* dev, float cx, float cy, float rx, float ry, float penWidth, float startAngleDeg, float sweepAngleDeg, const Color& c) {
    if (!dev || rx <= 0 || ry <= 0 || penWidth <= 0 || sweepAngleDeg <= 0) return;
    // SDF 椭圆弧描边：内切矩形=椭圆包围盒，tr=起始角 br=扫过角，单 draw call 整弧软边
    float e = std::max(rx, ry) + penWidth;
    sdfQuad(dev, Rect(Vec2(cx - e, cy - e), Vec2(e * 2, e * 2)),
            c, 7, cx - rx, cy - ry, rx * 2, ry * 2, 0, startAngleDeg, sweepAngleDeg, 0, penWidth);
}

void drawDiagonalGradientRect(RenderDevice* dev, const Rect& r, const Color& c1, const Color& c2) {
    if (!dev) return;
    Color mid = {(c1.r + c2.r) * 0.5f, (c1.g + c2.g) * 0.5f, (c1.b + c2.b) * 0.5f, (c1.a + c2.a) * 0.5f};
    float x0 = r.pos.x, y0 = r.pos.y;
    float x1 = x0 + r.size.x, y1 = y0 + r.size.y;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, c1},
        {{x1, y0}, {1, 0}, mid},
        {{x1, y1}, {1, 1}, c2},
        {{x0, y1}, {0, 1}, mid},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);
}

void drawHorizontalGradientRect(RenderDevice* dev, const Rect& r, const Color& left, const Color& right) {
    if (!dev) return;
    float x0 = r.pos.x, y0 = r.pos.y;
    float x1 = x0 + r.size.x, y1 = y0 + r.size.y;
    Vertex v[4] = {
        {{x0, y0}, {0, 0}, left},
        {{x1, y0}, {1, 0}, right},
        {{x1, y1}, {1, 1}, right},
        {{x0, y1}, {0, 1}, left},
    };
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    dev->drawTriangles(v, 4, idx, 6, 0, false);
}

void fillRadialGradientCircle(RenderDevice* dev, float cx, float cy, float maxR, const Color& centerColor, const Color& edgeColor) {
    if (!dev || maxR <= 0) return;
    int rings = 8;
    for (int i = rings; i >= 1; i--) {
        float t = (float)i / rings;
        float r = maxR * t;
        Color c = {
            centerColor.r + (edgeColor.r - centerColor.r) * t,
            centerColor.g + (edgeColor.g - centerColor.g) * t,
            centerColor.b + (edgeColor.b - centerColor.b) * t,
            centerColor.a + (edgeColor.a - centerColor.a) * t
        };
        fillCircle(dev, cx, cy, r, c);
    }
    fillCircle(dev, cx, cy, maxR * 0.1f, centerColor);
}

} // namespace ui