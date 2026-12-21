// ============================================================
// 伪 3D 等距图标（逐行照搬 61 UIManager.cpp:590-708）
// ============================================================
#include "IsoIcon.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ui {
namespace content {
namespace {

struct Pt { float x, y; };

// 61 的 rotateUV：0~7 档，偶数档直角、奇数档 45° 斜切
inline void rotateUV(float u, float v, int rotation, float& ru, float& rv) {
    const int r = ((rotation % 8) + 8) % 8;
    if (r % 2 == 0) {
        switch (r) {
            case 2: ru = 1.0f - v; rv = u; break;
            case 4: ru = 1.0f - u; rv = 1.0f - v; break;
            case 6: ru = v; rv = 1.0f - u; break;
            default: ru = u; rv = v; break;
        }
    } else {
        const float angle = r * 0.785398163f;
        const float c = cosf(angle), s = sinf(angle);
        ru = 0.5f + (u - 0.5f) * c - (v - 0.5f) * s;
        rv = 0.5f + (u - 0.5f) * s + (v - 0.5f) * c;
    }
}

// 三角形内逐像素填充 + UV 采样 + alpha-over 合成（61 同款重心坐标扫描）
void fillTri(std::vector<unsigned char>& rgba, int width, int height,
             const Pt& a, const Pt& b, const Pt& c,
             float ua, float va, float ub, float vb, float uc, float vc,
             const FacePixels* px, float bright, const float baseC[3], int rot) {
    float minX = std::min({a.x, b.x, c.x});
    float maxX = std::max({a.x, b.x, c.x});
    float minY = std::min({a.y, b.y, c.y});
    float maxY = std::max({a.y, b.y, c.y});
    int startX = std::max(0, (int)std::floor(minX));
    int startY = std::max(0, (int)std::floor(minY));
    int endX = std::min(width - 1, (int)std::ceil(maxX));
    int endY = std::min(height - 1, (int)std::ceil(maxY));

    const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::fabs(area) < 1e-6f) return;

    const bool hasTex = (px && px->valid());
    for (int y = startY; y <= endY; y++) {
        for (int x = startX; x <= endX; x++) {
            const float ptx = x + 0.5f, pty = y + 0.5f;
            const float w0 = ((b.x - ptx) * (c.y - pty) - (b.y - pty) * (c.x - ptx)) / area;
            const float w1 = ((c.x - ptx) * (a.y - pty) - (c.y - pty) * (a.x - ptx)) / area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;

            const int idx = (y * width + x) * 4;
            const float u = w0 * ua + w1 * ub + w2 * uc;
            const float v = w0 * va + w1 * vb + w2 * vc;

            if (hasTex) {
                float ru = 0.0f, rv2 = 0.0f;
                rotateUV(u, v, rot, ru, rv2);
                if (ru < 0) ru = 0; if (ru > 1) ru = 1;
                if (rv2 < 0) rv2 = 0; if (rv2 > 1) rv2 = 1;
                int tx = (int)(ru * px->res); if (tx >= px->res) tx = px->res - 1;
                int ty = (int)(rv2 * px->res); if (ty >= px->res) ty = px->res - 1;
                const unsigned char* tc = &px->rgba[(ty * px->res + tx) * 4];
                const float sr = tc[0] * bright, sg = tc[1] * bright, sb = tc[2] * bright;
                const float sa = tc[3] / 255.0f;
                const float da = rgba[idx + 3] / 255.0f;
                const float outA = sa + da * (1.0f - sa);
                if (outA > 0.001f) {
                    rgba[idx]     = (unsigned char)((sr * sa + rgba[idx]     * da * (1.0f - sa)) / outA);
                    rgba[idx + 1] = (unsigned char)((sg * sa + rgba[idx + 1] * da * (1.0f - sa)) / outA);
                    rgba[idx + 2] = (unsigned char)((sb * sa + rgba[idx + 2] * da * (1.0f - sa)) / outA);
                    rgba[idx + 3] = (unsigned char)(outA * 255.0f);
                }
            } else {
                rgba[idx]     = (unsigned char)(baseC[0] * 255);
                rgba[idx + 1] = (unsigned char)(baseC[1] * 255);
                rgba[idx + 2] = (unsigned char)(baseC[2] * 255);
                rgba[idx + 3] = 255;
            }
        }
    }
}

} // namespace

// 对外暴露同一份 rotateUV（3D 预览立方体的贴图也要按面旋转档位走，不能各写一套）
void rotateFaceUV(float u, float v, int rotation, float& ru, float& rv) {
    rotateUV(u, v, rotation, ru, rv);
}

void renderIsoIcon(std::vector<unsigned char>& rgba, int width, int height,
                   const FaceSet& faces, const float baseColor[3],
                   const int faceRot[6], bool lighting,
                   const int faceOrder[3]) {
    if (width <= 0 || height <= 0) return;
    rgba.assign((size_t)width * height * 4, 0);

    const float sz = (float)width;
    const float cx = sz * 0.5f;
    const float cy = sz * 0.5f;
    const float hw = sz * 0.42f;
    const float topH = sz * 0.2f;
    const float sideH = sz * 0.28f;

    const Pt vTop     {cx,            cy - topH - sideH};
    const Pt vLeft    {cx - hw,       cy - sideH};
    const Pt vRight   {cx + hw,       cy - sideH};
    const Pt vCenter  {cx,            cy - sideH + topH};
    const Pt vBotLeft {cx - hw,       cy + topH};
    const Pt vBotRight{cx + hw,       cy + topH};
    const Pt vBottom  {cx,            cy + topH + topH};

    struct IsoFace { Pt pts[4]; int texIdx; float bright; int extraRot; };
    // 三个可见位置（顶 / 前 / 右）各自贴哪一面；默认 {0,2,5}，
    // 编辑页可把「当前选中的面」顶到「前」的位置（换面时 3D 预览跟着变）
    const int slotFace[3] = {
        faceOrder ? faceOrder[0] : 0,
        faceOrder ? faceOrder[1] : 2,
        faceOrder ? faceOrder[2] : 5,
    };
    const IsoFace isoFaces[3] = {
        {{vTop, vRight, vCenter, vLeft},        slotFace[0], 1.000f, 0},   // 顶
        {{vLeft, vCenter, vBottom, vBotLeft},   slotFace[1], 0.745f, 0},   // 前
        {{vRight, vBotRight, vBottom, vCenter}, slotFace[2], 0.549f, 2},   // 右（额外 +2 档）
    };

    for (int fi = 0; fi < 3; fi++) {
        const IsoFace& f = isoFaces[fi];
        const FacePixels& px = faces.f[f.texIdx];
        const bool hasTex = px.valid();
        const float bright = (hasTex && lighting) ? f.bright : 1.0f;
        const int rot = (faceRot ? faceRot[f.texIdx] : 0) + f.extraRot;

        // 面 = 两个三角形：pts[0,1,2] 与 pts[0,2,3]；UV 四角 (0,0)(1,0)(1,1)(0,1)
        for (int tri = 0; tri < 2; tri++) {
            const Pt& a = f.pts[0];
            const Pt& b = (tri == 0) ? f.pts[1] : f.pts[2];
            const Pt& c = (tri == 0) ? f.pts[2] : f.pts[3];
            // UV 四角 (0,0)(1,0)(1,1)(0,1)：
            // 三角1 = pts[0](0,0) pts[1](1,0) pts[2](1,1)
            // 三角2 = pts[0](0,0) pts[2](1,1) pts[3](0,1)
            // 之前 vb 恒为 0，三角2 的右下顶点被映射成 (1,0) —— 每个面的右下半个三角形
            // 采到的是图右上角的像素，伪3D 图标看起来就是斜的/错位（61 原版是 (tri==0)?0:1）
            const float ua = 0.0f, va = 0.0f;
            const float ub = 1.0f, vb = (tri == 0) ? 0.0f : 1.0f;
            const float uc = (tri == 0) ? 1.0f : 0.0f;
            const float vc = 1.0f;
            fillTri(rgba, width, height, a, b, c,
                    ua, va, ub, vb, uc, vc,
                    hasTex ? &px : nullptr, bright, baseColor, rot);
        }
    }
}

} // namespace content
} // namespace ui
