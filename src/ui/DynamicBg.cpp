#include "DynamicBg.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "Element.h"
#include <cmath>
#include <GLFW/glfw3.h>
#include "DynamicBg_Internal.h"

namespace ui {

DynamicBgConfig g_dynBg = { DYN_BG_NONE, 1.0f, 50, 0, false };
static float g_dynBgTime = 0.0f;

// 只读访问器：Part2 样式读时钟用，不暴露可写全局（避免跨编译单元全局可变）
float dynBgTime() { return g_dynBgTime; }

void updateDynamicBg(float deltaMs) {
    g_dynBgTime += deltaMs * g_dynBg.speed * 0.001f;
}

void resetDynamicBg() {
    g_dynBg.type = DYN_BG_NONE;
    g_dynBg.speed = 1.0f;
    g_dynBg.density = 50;
    g_dynBg.colorScheme = 0;
    g_dynBg.enabled = false;
    g_dynBgTime = 0.0f;
}
// ===== 1 Polar Night =====
static void drawDynPolarNight(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    int steps = 50;
    float stepH = sh / steps;
    for (int i = 0; i < steps; i++) {
        float f = (float)i / (steps - 1);
        int r = (int)(4 + (8 - 4) * f);
        int gg = (int)(10 + (16 - 10) * f);
        int b = (int)(24 + (36 - 24) * f);
        fillRectDyn(dev, 0, i * stepH, sw, i * stepH + stepH + 1, r, gg, b, 255);
    }
    for (int i = 0; i < 60; i++) {
        uint32_t hh = (uint32_t)i * 2654435761u;
        float sx = (hh % 1000) / 1000.0f * sw;
        float sy = ((hh >> 10) % 1000) / 1000.0f * sh * 0.4f;
        float tw = 0.5f + 0.5f * sinf(t * 1.0f + i * 0.6f);
        fillRectDyn(dev, sx, sy, sx + 1.5f, sy + 1.5f, 200, 220, 255, (int)(40 + 100 * tw));
    }
    int bands = 3;
    for (int band = 0; band < bands; band++) {
        float baseY = sh * (0.12f + 0.08f * band);
        float amp = 50.0f + 15.0f * band;
        float phase = t * (0.6f + 0.2f * band) + band * 2.0f;
        int nr = 0, ng = 0, nb = 0;
        if (band == 0) { nr = 10; ng = 220; nb = 120; }
        else if (band == 1) { nr = 20; ng = 180; nb = 200; }
        else { nr = 120; ng = 60; nb = 200; }
        int segs = 100;
        for (int i = 0; i < segs; i++) {
            float f0 = (float)i / segs;
            float f1 = (float)(i + 1) / segs;
            float x0 = f0 * sw;
            float x1 = f1 * sw;
            float wave = sinf(f0 * 5.0f + phase) * amp + sinf(f0 * 11.0f + phase * 1.3f) * amp * 0.3f;
            float y0 = baseY + wave;
            float y1 = baseY + sinf(f1 * 5.0f + phase) * amp + sinf(f1 * 11.0f + phase * 1.3f) * amp * 0.3f;
            float env = sinf(f0 * PI);
            int a = (int)(130 * env);
            int thick = 8 + (int)(6 * env);
            fillQuadDyn(dev,
                Vec2(x0, y0 - thick), Vec2(x1, y1 - thick),
                Vec2(x1, y1 + thick), Vec2(x0, y0 + thick),
                nr, ng, nb, a);
            fillQuadDyn(dev,
                Vec2(x0, y0 - thick * 2), Vec2(x1, y1 - thick * 2),
                Vec2(x1, y1 + thick * 2), Vec2(x0, y0 + thick * 2),
                nr, ng, nb, a / 4);
        }
    }
    float mtnY = sh * 0.82f;
    int mtnCount = 12;
    float mtnW = sw / mtnCount;
    for (int i = 0; i <= mtnCount; i++) {
        uint32_t hh = (uint32_t)i * 40503u;
        float peakH = 60.0f + (hh % 80);
        float bx = i * mtnW;
        float prevBx = (i - 1) * mtnW;
        fillTriangleDyn(dev,
            Vec2(prevBx, mtnY), Vec2(bx, mtnY),
            Vec2(prevBx + mtnW * 0.5f, mtnY - peakH),
            15, 20, 35, 255);
    }
    fillRectDyn(dev, 0, mtnY, sw, sh, 20, 28, 45, 255);
}

// ===== 2 Water Wave =====
static void drawDynWaterWave(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 4, 10, 24, 255);
    int sources = 5;
    for (int src = 0; src < sources; src++) {
        uint32_t hh = (uint32_t)src * 2654435761u;
        float sx = (hh % 1000) / 1000.0f * sw;
        float sy = ((hh >> 10) % 1000) / 1000.0f * sh;
        float cycle = 3.0f + (hh % 100) / 100.0f;
        float phase = fmodf(t + src * 0.7f, cycle) / cycle;
        for (int ring = 0; ring < 4; ring++) {
            float r = phase * sw * 0.5f + ring * 40.0f;
            if (r < 5 || r > sw * 0.7f) continue;
            float fade = 1.0f - phase;
            int a = (int)(180 * fade * (1.0f - (float)ring / 4));
            drawCircleDyn(dev, sx, sy, r, 80, 180, 220, a, 2.0f);
        }
    }
}

// ===== 3 Hexagon =====
static void drawDynHexagon(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 6, 8, 14, 255);
    float hexR = 26.0f;
    float hexW = hexR * 1.732f;
    float hexH = hexR * 1.5f;
    for (int row = -1; row < (int)(sh / hexH) + 2; row++) {
        for (int col = -1; col < (int)(sw / hexW) + 2; col++) {
            float cx = col * hexW + (row & 1 ? hexW * 0.5f : 0);
            float cy = row * hexH;
            uint32_t hh = (uint32_t)(row * 73856093u) ^ (uint32_t)(col * 19349663u);
            float pulse = 0.5f + 0.5f * sinf(t * 1.2f + (float)(hh % 1000) * 0.01f);
            int bright = (int)(20 + 50 * pulse);
            Vec2 pts[6];
            for (int k = 0; k < 6; k++) {
                float a = (float)k / 6.0f * TAU + 0.5236f;
                pts[k] = Vec2(cx + cosf(a) * hexR * 0.9f, cy + sinf(a) * hexR * 0.9f);
            }
            fillPolyDyn(dev, pts, 6, bright, bright + 8, bright + 16, 255);
            drawPolyClosedDyn(dev, pts, 6, bright + 30, bright + 40, bright + 50, 200, 1.0f);
        }
    }
}

// ===== 4 Bubble =====
static void drawDynBubble(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    int steps = 40;
    float stepH = sh / steps;
    for (int i = 0; i < steps; i++) {
        float f = (float)i / (steps - 1);
        int r = (int)(4 + (10 - 4) * f);
        int gg = (int)(20 + (35 - 20) * f);
        int b = (int)(35 + (50 - 35) * f);
        fillRectDyn(dev, 0, i * stepH, sw, i * stepH + stepH + 1, r, gg, b, 255);
    }
    int bubbles = 50;
    for (int i = 0; i < bubbles; i++) {
        uint32_t hh = (uint32_t)i * 2654435761u;
        float baseX = (hh % 1000) / 1000.0f * sw;
        float speed = 30.0f + ((hh >> 10) % 1000) / 1000.0f * 60.0f;
        float wobble = sinf(t * 1.5f + i * 0.4f) * 25.0f;
        float yy = fmodf(t * speed + i * 41.0f, sh + 40);
        float xx = baseX + wobble;
        yy = sh - yy;
        float br = 4.0f + ((hh >> 20) % 1000) / 1000.0f * 16.0f;
        drawCircleDyn(dev, xx, yy, br, 180, 230, 255, 160, 1.5f);
        fillCircleDyn(dev, xx - br * 0.3f, yy - br * 0.3f, br * 0.25f, 220, 240, 255, 120);
    }
}

// ===== 5 Star Vortex =====
static void drawDynStarVortex(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 1, 1, 4, 255);
    float cx = sw * 0.5f;
    float cy = sh * 0.5f;
    float maxR = sw * 0.5f;
    int stars = 120;
    for (int i = 0; i < stars; i++) {
        uint32_t hh = (uint32_t)i * 2654435761u;
        float baseR = 30.0f + ((hh >> 10) % 1000) / 1000.0f * maxR;
        float baseAngle = (hh % 1000) / 1000.0f * TAU;
        float orbitSpeed = 1.5f / (baseR / maxR + 0.2f);
        float angle = baseAngle + t * orbitSpeed;
        int trailSegs = 8;
        for (int s = 0; s < trailSegs; s++) {
            float trailF = (float)s / trailSegs;
            float a = angle - trailF * 0.15f * orbitSpeed;
            float r = baseR + trailF * 3.0f;
            float x0 = cx + cosf(a) * r;
            float y0 = cy + sinf(a) * r;
            float a2 = angle - (float)(s + 1) / trailSegs * 0.15f * orbitSpeed;
            float r2 = baseR + (float)(s + 1) / trailSegs * 3.0f;
            float x1 = cx + cosf(a2) * r2;
            float y1 = cy + sinf(a2) * r2;
            int alpha = (int)(200 * (1.0f - trailF));
            drawLineDyn(dev, x0, y0, x1, y1, 200, 220, 255, alpha, 1.5f);
        }
        float sx = cx + cosf(angle) * baseR;
        float sy = cy + sinf(angle) * baseR;
        int sz = 1 + (int)(((hh >> 20) % 100) / 100.0f * 2.5f);
        fillRectDyn(dev, sx - sz, sy - sz, sx + sz, sy + sz, 255, 255, 230, 255);
    }
    int diskSegs = 64;
    for (int ring = 0; ring < 5; ring++) {
        float r0 = 20.0f + ring * 8.0f;
        float r1 = 24.0f + ring * 8.0f;
        int cr = 255;
        int cg = 180 - ring * 25;
        int cb = 40 + ring * 10;
        if (cg < 60) cg = 60;
        for (int i = 0; i < diskSegs; i++) {
            float a0 = (float)i / diskSegs * TAU + t * (2.0f - ring * 0.2f);
            float a1 = (float)(i + 1) / diskSegs * TAU + t * (2.0f - ring * 0.2f);
            int a = 200 - ring * 30;
            fillQuadDyn(dev,
                Vec2(cx + cosf(a0) * r0, cy + sinf(a0) * r0 * 0.3f),
                Vec2(cx + cosf(a1) * r0, cy + sinf(a1) * r0 * 0.3f),
                Vec2(cx + cosf(a1) * r1, cy + sinf(a1) * r1 * 0.3f),
                Vec2(cx + cosf(a0) * r1, cy + sinf(a0) * r1 * 0.3f),
                cr, cg, cb, a);
        }
    }
    fillCircleDyn(dev, cx, cy, 18.0f, 0, 0, 0, 255);
    drawCircleDyn(dev, cx, cy, 20.0f, 255, 200, 100, 200, 2.0f);
    drawCircleDyn(dev, cx, cy, 28.0f, 255, 150, 50, 80, 1.0f);
}

// ===== 6 Audio Spectrum =====
static void drawDynAudioSpectrum(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 4, 4, 8, 255);
    int bars = 64;
    float barW = sw / bars;
    float baseY = sh * 0.85f;
    for (int i = 0; i < bars; i++) {
        float freq = (float)i / bars;
        float h1 = sinf(t * 3.0f + freq * 10.0f) * 0.5f + 0.5f;
        float h2 = sinf(t * 5.0f + freq * 6.0f + 1.0f) * 0.5f + 0.5f;
        float h3 = sinf(t * 2.0f + freq * 15.0f + 2.0f) * 0.5f + 0.5f;
        float amp = (h1 * 0.5f + h2 * 0.3f + h3 * 0.2f);
        float envelope = sinf(freq * PI);
        float barH = amp * envelope * sh * 0.6f + 10.0f;
        int r = (int)(50 + 200 * freq);
        int gg = (int)(200 - 100 * freq);
        int b = (int)(200 + 55 * (1.0f - freq));
        fillRectDyn(dev, i * barW + 1, baseY - barH, (i + 1) * barW - 1, baseY, r, gg, b, 220);
        fillRectDyn(dev, i * barW + 1, baseY + barH * 0.3f, (i + 1) * barW - 1, baseY + barH * 0.3f + 3, r, gg, b, 100);
    }
    int waveSegs = 100;
    float prevWX = 0, prevWY = 0;
    for (int i = 0; i <= waveSegs; i++) {
        float f = (float)i / waveSegs;
        float x = f * sw;
        float wave1 = sinf(t * 4.0f + f * 20.0f) * 30.0f;
        float wave2 = sinf(t * 6.0f + f * 8.0f + 1.5f) * 20.0f;
        float y = sh * 0.3f + wave1 + wave2;
        if (i > 0) {
            drawLineDyn(dev, prevWX, prevWY, x, y, 0, 255, 200, 180, 2.0f);
        }
        prevWX = x; prevWY = y;
    }
}

// ===== 7 Wave Interference =====
static void drawDynWaveInterfer(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 3, 6, 16, 255);
    int sources = 4;
    float srcX[4], srcY[4];
    for (int i = 0; i < sources; i++) {
        uint32_t hh = (uint32_t)i * 2654435761u;
        srcX[i] = (hh % 1000) / 1000.0f * sw;
        srcY[i] = ((hh >> 10) % 1000) / 1000.0f * sh;
    }
    int rings = 12;
    for (int src = 0; src < sources; src++) {
        for (int ring = 0; ring < rings; ring++) {
            float phase = fmodf(t * 0.8f + ring * 0.5f + src * 0.3f, (float)rings) / rings;
            float r = phase * sw * 0.6f;
            if (r < 5) continue;
            float fade = 1.0f - phase;
            int a = (int)(120 * fade);
            int cr = 60 + src * 40;
            int cg = 140 + src * 20;
            int cb = 200 - src * 30;
            drawCircleDyn(dev, srcX[src], srcY[src], r, cr, cg, cb, a, 1.5f);
        }
    }
    int gridStep = 8;
    for (int y = 0; y < sh; y += gridStep) {
        for (int x = 0; x < sw; x += gridStep) {
            float total = 0;
            for (int src = 0; src < sources; src++) {
                float dx = x - srcX[src], dy = y - srcY[src];
                float dist = sqrtf(dx * dx + dy * dy);
                total += sinf(dist * 0.05f - t * 2.0f);
            }
            float intensity = (total / sources) * 0.5f + 0.5f;
            if (intensity > 0.7f) {
                fillRectDyn(dev, x, y, x + gridStep, y + gridStep,
                    (int)(40 + 80 * intensity), (int)(100 + 100 * intensity),
                    (int)(160 + 95 * intensity), (int)(200 * (intensity - 0.7f) / 0.3f));
            }
        }
    }
    for (int src = 0; src < sources; src++) {
        fillCircleDyn(dev, srcX[src], srcY[src], 5.0f, 255, 255, 200, 255);
    }
}

// ===== 8 Digital Rain =====
static void drawDynDigitalRain(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 0, 2, 4, 255);
    int cols = 40;
    float colW = sw / cols;
    int charSize = 14;
    for (int c = 0; c < cols; c++) {
        uint32_t hh = (uint32_t)c * 2654435761u;
        float speed = 30.0f + ((hh >> 10) % 1000) / 1000.0f * 60.0f;
        float offset = ((hh % 1000) / 1000.0f) * sh;
        float headY = fmodf(t * speed + offset, sh + 100.0f) - 50.0f;
        int trailLen = 15 + (hh % 10);
        for (int tr = 0; tr < trailLen; tr++) {
            float y = headY - tr * charSize;
            if (y < 0 || y > sh) continue;
            float fade = 1.0f - (float)tr / trailLen;
            int a = (int)(255 * fade * fade);
            int r = 0, gg, b;
            if (tr == 0) { gg = 255; b = 255; r = 200; }
            else if (tr < 3) { gg = 255; b = 180; r = 0; }
            else { gg = (int)(180 + 75 * fade); b = (int)(40 + 60 * fade); r = 0; }
            float x = c * colW + colW * 0.5f;
            int glyphType = (int)fmodf(t * 3.0f + c * 7.0f + tr * 11.0f, 6.0f);
            float size = charSize * 0.35f;
            float rot = glyphType * 0.52f + t * 0.5f;
            if (glyphType < 3) {
                Vec2 pts[3];
                for (int k = 0; k < 3; k++) {
                    float a2 = (float)k / 3 * TAU + rot;
                    pts[k] = Vec2(x + cosf(a2) * size, y + sinf(a2) * size);
                }
                fillPolyDyn(dev, pts, 3, r, gg, b, a);
            } else if (glyphType < 5) {
                Vec2 pts[4];
                for (int k = 0; k < 4; k++) {
                    float a2 = (float)k / 4 * TAU + rot;
                    pts[k] = Vec2(x + cosf(a2) * size, y + sinf(a2) * size);
                }
                fillPolyDyn(dev, pts, 4, r, gg, b, a);
            } else {
                fillRectDyn(dev, x - size, y - size * 0.5f, x + size, y + size * 0.5f, r, gg, b, a);
            }
        }
    }
}

// ===== 9 Energy Shield =====
static void drawDynEnergyShield(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 2, 5, 15, 255);
    float cx = sw * 0.5f, cy = sh * 0.5f;
    float shieldR = sw * 0.35f;
    int hexRings = 4;
    for (int ring = hexRings; ring >= 0; ring--) {
        float ringR = shieldR * (float)ring / hexRings;
        int hexCount = 6 + ring * 4;
        for (int hex = 0; hex < hexCount; hex++) {
            float hexAngle = (float)hex / hexCount * TAU + t * 0.1f * (ring + 1);
            float hexCx = cx + cosf(hexAngle) * ringR;
            float hexCy = cy + sinf(hexAngle) * ringR;
            float hexSize = 12.0f + sinf(t * 2.0f + hex * 0.5f + ring) * 4.0f;
            float pulse = sinf(t * 1.5f + ring * 0.8f + hex * 0.3f) * 0.5f + 0.5f;
            Vec2 hexPts[6];
            for (int k = 0; k < 6; k++) {
                float a = (float)k / 6 * TAU + t * 0.2f;
                hexPts[k] = Vec2(hexCx + cosf(a) * hexSize, hexCy + sinf(a) * hexSize);
            }
            int cr = (int)(0 + 100 * pulse);
            int cg = (int)(150 + 105 * pulse);
            int cb = (int)(200 + 55 * pulse);
            drawPolyClosedDyn(dev, hexPts, 6, cr, cg, cb, (int)(100 + 100 * pulse), 1.5f);
            if (pulse > 0.6f) {
                fillPolyDyn(dev, hexPts, 6, cr * 0.3f, cg * 0.3f, cb * 0.3f, (int)(60 * pulse));
            }
        }
    }
    int arcs = 8;
    for (int arc = 0; arc < arcs; arc++) {
        float arcAngle = (float)arc / arcs * TAU + t * 0.5f;
        float arcR1 = shieldR * 0.3f;
        float arcR2 = shieldR * 1.1f;
        float pulse = sinf(t * 3.0f + arc * 0.8f) * 0.5f + 0.5f;
        drawLineDyn(dev, cx + cosf(arcAngle) * arcR1, cy + sinf(arcAngle) * arcR1,
                  cx + cosf(arcAngle) * arcR2, cy + sinf(arcAngle) * arcR2,
                  0, 200, 255, (int)(80 + 120 * pulse), 2.0f);
    }
    fillCircleDyn(dev, cx, cy, 8.0f + sinf(t * 4.0f) * 3.0f, 0, 255, 220, 255);
    fillCircleDyn(dev, cx, cy, 20.0f + sinf(t * 4.0f) * 5.0f, 0, 200, 255, 60);
}

// ===== 10 Honeycomb Matrix =====
static void drawDynHoneycombMatrix(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 4, 6, 14, 255);
    float hexSize = 25.0f;
    float hexW = hexSize * 1.732f;
    float hexH = hexSize * 1.5f;
    int cols = (int)(sw / hexW) + 2;
    int rows = (int)(sh / hexH) + 2;
    float cx = sw * 0.5f, cy = sh * 0.5f;
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            float hx = c * hexW + (r % 2) * hexW * 0.5f;
            float hy = r * hexH;
            float dx = hx - cx, dy = hy - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            float wave = sinf(t * 1.5f - dist * 0.01f) * 0.5f + 0.5f;
            float pulse = sinf(t * 2.0f + dist * 0.008f) * 0.5f + 0.5f;
            float size = hexSize * (0.7f + 0.3f * wave);
            Vec2 hexPts[6];
            for (int k = 0; k < 6; k++) {
                float a = (float)k / 6 * TAU + 0.5236f;
                hexPts[k] = Vec2(hx + cosf(a) * size, hy + sinf(a) * size);
            }
            int cr = (int)(40 + 80 * wave);
            int cg = (int)(100 + 120 * pulse);
            int cb = (int)(30 + 60 * (1.0f - pulse));
            drawPolyClosedDyn(dev, hexPts, 6, cr, cg, cb, (int)(80 + 100 * wave), 1.5f);
            if (wave > 0.6f) {
                fillPolyDyn(dev, hexPts, 6, cr * 0.4f, cg * 0.4f, cb * 0.4f, (int)(80 * wave));
            }
            if (pulse > 0.8f) {
                fillCircleDyn(dev, hx, hy, 3.0f, 200, 255, 150, 200);
            }
        }
    }
}

// ===== 11 Ripple Wave =====
static void drawDynRippleWave(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 5, 10, 20, 255);
    int drops = 6;
    struct Drop { float x, y; float phase; };
    Drop dropsArr[6];
    for (int i = 0; i < drops; i++) {
        uint32_t hh = (uint32_t)i * 2654435761u;
        dropsArr[i].x = (hh % 1000) / 1000.0f * sw;
        dropsArr[i].y = ((hh >> 10) % 1000) / 1000.0f * sh;
        dropsArr[i].phase = (hh % 100) / 100.0f * 3.0f;
    }
    for (int d = 0; d < drops; d++) {
        float cycle = 2.0f;
        float phase = fmodf(t + dropsArr[d].phase, cycle) / cycle;
        for (int ring = 0; ring < 5; ring++) {
            float ringPhase = phase + ring * 0.15f;
            if (ringPhase > 1.0f) continue;
            float r = ringPhase * sw * 0.3f;
            float fade = 1.0f - ringPhase;
            int a = (int)(180 * fade);
            drawCircleDyn(dev, dropsArr[d].x, dropsArr[d].y, r, 100, 180, 255, a, 2.0f);
            drawCircleDyn(dev, dropsArr[d].x, dropsArr[d].y, r * 0.7f, 150, 200, 255, a / 2, 1.0f);
        }
        if (phase < 0.1f) {
            fillCircleDyn(dev, dropsArr[d].x, dropsArr[d].y, 5.0f * (1.0f - phase / 0.1f), 200, 220, 255, 200);
        }
    }
    for (int y = 0; y < sh; y += 4) {
        for (int x = 0; x < sw; x += 4) {
            float total = 0;
            for (int d = 0; d < drops; d++) {
                float dx = x - dropsArr[d].x;
                float dy = y - dropsArr[d].y;
                float dist = sqrtf(dx * dx + dy * dy);
                total += sinf(dist * 0.04f - t * 3.0f + dropsArr[d].phase) / (1.0f + dist * 0.005f);
            }
            float intensity = total * 0.5f + 0.5f;
            if (intensity > 0.55f) {
                fillRectDyn(dev, x, y, x + 4, y + 4,
                    (int)(40 + 60 * intensity), (int)(80 + 100 * intensity),
                    (int)(140 + 115 * intensity), (int)(120 * (intensity - 0.55f) / 0.45f));
            }
        }
    }
}

// ===== 12 Spectrum Wave =====
static void drawDynSpectrumWave(RenderDevice* dev, int w, int h) {
    float t = g_dynBgTime;
    float sw = (float)w, sh = (float)h;
    fillRectDyn(dev, 0, 0, sw, sh, 2, 2, 8, 255);
    int bars = 64;
    float barW = sw / bars;
    for (int bar = 0; bar < bars; bar++) {
        float f = (float)bar / bars;
        float wave1 = sinf(t * 2.0f + f * TAU * 2.0f) * 0.5f + 0.5f;
        float wave2 = sinf(t * 1.5f + f * TAU * 3.0f + 1.0f) * 0.5f + 0.5f;
        float wave3 = sinf(t * 3.0f + f * TAU + 2.0f) * 0.5f + 0.5f;
        float height = (wave1 * 0.4f + wave2 * 0.3f + wave3 * 0.3f) * sh * 0.6f;
        float x = bar * barW;
        int cr = (int)(255 * (1.0f - f));
        int cg = (int)(255 * (f < 0.5f ? f * 2.0f : 1.0f - (f - 0.5f) * 2.0f));
        int cb = (int)(255 * f);
        fillRectDyn(dev, x, sh - height, x + barW - 1, sh, cr, cg, cb, 220);
        fillRectDyn(dev, x, sh - height - 5, x + barW - 1, sh - height, cr, cg, cb, 255);
        float mirrorHeight = height * 0.3f;
        fillRectDyn(dev, x, 0, x + barW - 1, mirrorHeight, cr, cg, cb, 60);
        for (int particle = 0; particle < 3; particle++) {
            float py = sh - height + (float)particle / 3 * height;
            float px = x + barW * 0.5f + sinf(t * 4.0f + bar * 0.2f + particle) * barW * 0.3f;
            fillCircleDyn(dev, px, py, 1.5f, 255, 255, 255, 150);
        }
    }
    for (int line = 0; line < 3; line++) {
        float lineY = sh * (0.3f + 0.15f * line);
        Vec2 prev;
        bool hasPrev = false;
        for (int x = 0; x <= sw; x += 8) {
            float f = (float)x / sw;
            float wave = sinf(t * (1.0f + line * 0.5f) + f * TAU * (2.0f + line)) * 20.0f;
            float y = lineY + wave;
            if (hasPrev) {
                int cr = (int)(100 + 155 * sinf(t + line));
                int cg = (int)(50 + 100 * cosf(t * 0.7f + line * 0.5f));
                int cb = (int)(150 + 105 * sinf(t * 0.5f + line * 0.3f));
                drawLineDyn(dev, prev.x, prev.y, (float)x, y, cr, cg, cb, 150, 2.0f);
            }
            prev = Vec2((float)x, y);
            hasPrev = true;
        }
    }
}

// ===== MORE_DYN_BG_MARKER =====

void drawDynamicBg(RenderDevice* dev, int w, int h) {
    if (!dev || !g_dynBg.enabled || g_dynBg.type == DYN_BG_NONE) return;
    // 纯渲染：只读 g_dynBgTime 状态，零推进（时间单源铁律 1.5——
    // 推进统一在 update 链 MainUI::update → updateDynamicBg(frameDt_)；
    // 旧版此处自建 glfwGetTime 计时，且 drawDynBgPreview 复入本函数
    // 造成同帧双推进：主题工作室预览开启时动画速度翻倍）
    switch (g_dynBg.type) {
        case DYN_BG_POLAR_NIGHT:    drawDynPolarNight(dev, w, h); break;
        case DYN_BG_WATER_WAVE:     drawDynWaterWave(dev, w, h); break;
        case DYN_BG_HEXAGON:        drawDynHexagon(dev, w, h); break;
        case DYN_BG_BUBBLE:         drawDynBubble(dev, w, h); break;
        case DYN_BG_STAR_VORTEX:    drawDynStarVortex(dev, w, h); break;
        case DYN_BG_AUDIO_SPECTRUM: drawDynAudioSpectrum(dev, w, h); break;
        case DYN_BG_WAVE_INTERFER:  drawDynWaveInterfer(dev, w, h); break;
        case DYN_BG_DIGITAL_RAIN:   drawDynDigitalRain(dev, w, h); break;
        case DYN_BG_ENERGY_SHIELD:  drawDynEnergyShield(dev, w, h); break;
        case DYN_BG_HONEYCOMB_MATRIX: drawDynHoneycombMatrix(dev, w, h); break;
        case DYN_BG_RIPPLE_WAVE:    drawDynRippleWave(dev, w, h); break;
        case DYN_BG_SPECTRUM_WAVE:  drawDynSpectrumWave(dev, w, h); break;
        case DYN_BG_MATRIX_CODE:    drawDynMatrixCode(dev, w, h); break;
        case DYN_BG_QUANTUM_FIELD:  drawDynQuantumField(dev, w, h); break;
        case DYN_BG_VORTEX_MATRIX:  drawDynVortexMatrix(dev, w, h); break;
        case DYN_BG_LAVA_MATRIX:    drawDynLavaMatrix(dev, w, h); break;
        case DYN_BG_DARK_MATTER:    drawDynDarkMatter(dev, w, h); break;
        case DYN_BG_SPACETIME_GRID: drawDynSpacetimeGrid(dev, w, h); break;
        case DYN_BG_PHOTON_MATRIX:  drawDynPhotonMatrix(dev, w, h); break;
        case DYN_BG_PLASMA_MATRIX:  drawDynPlasmaMatrix(dev, w, h); break;
        case DYN_BG_NEON_PULSE:     drawDynNeonPulse(dev, w, h); break;
        case DYN_BG_EMERALD_MATRIX: drawDynEmeraldMatrix(dev, w, h); break;
        case DYN_BG_BAMBOO_SWAY:    drawDynBambooSway(dev, w, h); break;
        case DYN_BG_MECHANICAL_GEARS: drawDynMechanicalGears(dev, w, h); break;
        case DYN_BG_PHANTOM_CHESS:  drawDynPhantomChess(dev, w, h); break;
        case DYN_BG_STARDUST_SYMPHONY: drawDynStardustSymphony(dev, w, h); break;
        case DYN_BG_SPACETIME_TAPESTRY: drawDynSpacetimeTapestry(dev, w, h); break;
        case DYN_BG_SPACETIME_BUTTERFLY: drawDynSpacetimeButterfly(dev, w, h); break;
        default: break;
    }
}

void drawDynBgPreview(RenderDevice* dev, float x, float y, float w, float h, float winRatio) {
    if (!dev) return;
    drawRect(dev, Rect(x, y, w, h), Color::rgb(20, 20, 30, 200));
    float innerW, innerH, innerX, innerY;
    if (winRatio > w / h) {
        innerW = w;
        innerH = w / winRatio;
        innerX = x;
        innerY = y + (h - innerH) / 2;
    } else {
        innerH = h;
        innerW = h * winRatio;
        innerX = x + (w - innerW) / 2;
        innerY = y;
    }
    if (innerW < 1) innerW = 1;
    if (innerH < 1) innerH = 1;
    int iw = (int)innerW, ih = (int)innerH;
    if (iw < 1) iw = 1;
    if (ih < 1) ih = 1;
    if (g_dynBg.type != DYN_BG_NONE) {
        dev->setScissorRect((int)innerX, (int)innerY, iw, ih);
        drawDynamicBg(dev, iw, ih);
        dev->resetScissorRect();
    }
    drawBorder(dev, Rect(innerX, innerY, innerW, innerH), Color::rgb(100, 100, 120, 150), 1);
}

} // namespace ui