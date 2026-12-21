// ============================================================
// 道具/3D方块模型（体素路线，照搬 61 UIManagerItemEdit.inl）
// ============================================================
#include "ItemModel.h"

#include "HandAnim.h"   // 挖/放动作（与方块手持同一份）
#include "mathx.h"      // vx::Vec3（原 game/voxel/mathx.h，随模型预览收编进 app）
#include "core/Assets.h"
#include "core/Log.h"
#include "platform/iface/IFileSystem.hpp"
#include "render/RenderDevice.h"

#include <algorithm>
#include <cstring>
#include <map>


#include "stb_image_write.h"

namespace ui {
namespace content {
namespace {

plat::IFileSystem* platFs() {
    static plat::IFileSystem* s = nullptr;
    if (!s) s = plat::createFileSystem();
    return s;
}

// 61 面方向定义：6 面 × 4 顶点偏移(±1) + 亮度 + 相邻偏移
const float kFaceVerts[6][4][3] = {
    {{1,-1,1}, {1,-1,-1}, {1,1,-1}, {1,1,1}},     // +x
    {{-1,-1,-1}, {-1,-1,1}, {-1,1,1}, {-1,1,-1}}, // -x
    {{-1,1,1}, {1,1,1}, {1,1,-1}, {-1,1,-1}},     // +y
    {{-1,-1,-1}, {1,-1,-1}, {1,-1,1}, {-1,-1,1}}, // -y
    {{-1,-1,1}, {1,-1,1}, {1,1,1}, {-1,1,1}},     // +z
    {{1,-1,-1}, {-1,-1,-1}, {-1,1,-1}, {1,1,-1}}, // -z
};
const float kFaceBright[6] = {0.75f, 0.65f, 1.00f, 0.40f, 0.85f, 0.55f};
const int   kFaceAdj[6][3] = {{1,0,0}, {-1,0,0}, {0,-1,0}, {0,1,0}, {0,0,1}, {0,0,-1}};

long long voxelKey(int ix, int iy, int iz) {
    return (long long)ix * 10000000LL * 10000000LL + (long long)iy * 10000000LL + iz;
}

// 图片过大时最近邻缩到上限（像素贴图放大用最近邻，不糊）
const int kMaxSrcPx = 128;

} // namespace

void ItemModel::clear() {
    faces.clear();
    voxelCount = 0;
    srcW = srcH = 0;
    maxDim = 1.0f;
    aabb[0] = aabb[1] = aabb[2] = aabb[3] = aabb[4] = aabb[5] = 0.0f;
}

void ItemModel::center(float& cx, float& cy, float& cz) const {
    cx = (aabb[0] + aabb[3]) * 0.5f;
    cy = (aabb[1] + aabb[4]) * 0.5f;
    cz = (aabb[2] + aabb[5]) * 0.5f;
}

bool buildItemModelFromPng(const std::string& absPath, float pixelSize, int maxLayers,
                           int alphaThreshold, int bumpMode, ItemModel& out, std::string& err) {
    out.clear();
    err.clear();
    if (absPath.empty()) { err = "路径为空"; return false; }
    if (pixelSize <= 0.0f) pixelSize = 0.1f;
    if (maxLayers < 1) maxLayers = 1;
    if (maxLayers > 32) maxLayers = 32;
    if (alphaThreshold < 0) alphaThreshold = 0;
    if (alphaThreshold > 255) alphaThreshold = 255;

    std::string bytes;
    if (!readFileUtf8(absPath.c_str(), bytes) || bytes.empty()) { err = "读不到文件"; return false; }
    int w = 0, h = 0;
    std::vector<unsigned char> decoded;
    if (!decodeImageBytes(bytes.data(), (int)bytes.size(), w, h, decoded) || w <= 0 || h <= 0) { err = "PNG/TGA 解码失败"; return false; }

    // 过大先缩放（体素数 = w*h*层数，128 以上预览必然卡）
    std::vector<unsigned char> scaled;
    if (w > kMaxSrcPx || h > kMaxSrcPx) {
        const int nw = std::min(w, kMaxSrcPx), nh = std::min(h, kMaxSrcPx);
        scaled.resize((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++) {
            int sy = (int)((float)y * h / nh); if (sy >= h) sy = h - 1;
            for (int x = 0; x < nw; x++) {
                int sx = (int)((float)x * w / nw); if (sx >= w) sx = w - 1;
                memcpy(&scaled[((size_t)y * nw + x) * 4], &decoded[((size_t)sy * w + sx) * 4], 4);
            }
        }
        decoded.clear();
        w = nw; h = nh;
    }
    const unsigned char* px = scaled.empty() ? decoded.data() : scaled.data();

    const float halfW = w * 0.5f;
    const float halfH = h * 0.5f;
    out.pixelSize = pixelSize;
    out.srcW = w;
    out.srcH = h;

    std::vector<ItemVoxel> voxels;
    voxels.reserve((size_t)w * h);
    std::map<long long, int> grid;      // 占用网格（面剔除用）
    grid.clear();

    float bmin[3] = {1e9f, 1e9f, 1e9f};
    float bmax[3] = {-1e9f, -1e9f, -1e9f};

    // 第 1 步：逐像素生成体素 + 构建占用网格（z 正负双份镜像）
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const size_t idx = ((size_t)y * w + x) * 4;
            const unsigned char r = px[idx], g = px[idx + 1], b = px[idx + 2], a = px[idx + 3];
            if ((int)a < alphaThreshold) continue;
            float lum = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
            int layers;
            if (bumpMode == 0) {
                layers = std::max(1, maxLayers);          // 完全平面：均匀厚度
            } else {
                if (bumpMode == 2) lum = 1.0f - lum;      // 暗则凸：反转亮度
                layers = 1 + (int)(lum * (maxLayers - 1) + 0.5f);
            }
            layers = std::max(1, std::min(layers, std::max(1, maxLayers)));
            const float pxs = (x - halfW) * pixelSize;
            const float pys = (halfH - y) * pixelSize;
            const float cr = r / 255.0f, cg = g / 255.0f, cb = b / 255.0f;
            for (int z = 0; z < layers; z++) {
                const float pzs = (float)z * pixelSize;
                ItemVoxel v;
                v.x = pxs; v.y = pys; v.z = pzs;
                v.r = cr; v.g = cg; v.b = cb;
                v.ix = x; v.iy = y; v.iz = z;
                voxels.push_back(v);
                grid[voxelKey(x, y, z)] = 1;
                bmin[0] = std::min(bmin[0], pxs); bmax[0] = std::max(bmax[0], pxs);
                bmin[1] = std::min(bmin[1], pys); bmax[1] = std::max(bmax[1], pys);
                bmin[2] = std::min(bmin[2], pzs); bmax[2] = std::max(bmax[2], pzs);
                if (z > 0) {
                    v.z = -pzs; v.iz = -z;
                    voxels.push_back(v);
                    grid[voxelKey(x, y, -z)] = 1;
                    bmin[2] = std::min(bmin[2], -pzs);
                }
            }
        }
    }
    if (!scaled.empty()) scaled.clear();
    decoded.clear();

    if (voxels.empty()) { err = "图片全透明（没有可转换的像素）"; return false; }

    const float half = pixelSize * 0.5f;
    out.aabb[0] = bmin[0] - half; out.aabb[1] = bmin[1] - half; out.aabb[2] = bmin[2] - half;
    out.aabb[3] = bmax[0] + half; out.aabb[4] = bmax[1] + half; out.aabb[5] = bmax[2] + half;
    out.maxDim = std::max({out.aabb[3] - out.aabb[0], out.aabb[4] - out.aabb[1], out.aabb[5] - out.aabb[2]});
    if (out.maxDim < 0.001f) out.maxDim = 1.0f;
    out.voxelCount = (int)voxels.size();

    // 第 2 步：6 方向面剔除 → 只留外露的面
    out.faces.reserve(voxels.size() * 3);
    for (const ItemVoxel& v : voxels) {
        for (int dir = 0; dir < 6; dir++) {
            const int nx = v.ix + kFaceAdj[dir][0];
            const int ny = v.iy + kFaceAdj[dir][1];
            const int nz = v.iz + kFaceAdj[dir][2];
            if (grid.find(voxelKey(nx, ny, nz)) != grid.end()) continue;   // 内部共享面
            ItemVoxelFace f;
            f.cx = v.x; f.cy = v.y; f.cz = v.z;
            f.r = v.r; f.g = v.g; f.b = v.b;
            f.dir = dir;
            out.faces.push_back(f);
        }
    }
    return !out.faces.empty();
}

void drawItemModel(RenderDevice* dev, const ItemModel& m, const ItemViewParams& p) {
    if (!dev || !m.valid()) return;
    const float vx0 = p.view.pos.x, vy0 = p.view.pos.y;
    const float vw = p.view.size.x, vh = p.view.size.y;
    if (vw < 4.0f || vh < 4.0f) return;

    const float maxDim = m.maxDim > 0.001f ? m.maxDim : 1.0f;
    float cxOff = 0.0f, cyOff = 0.0f, czOff = 0.0f;
    m.center(cxOff, cyOff, czOff);
    const float half = m.pixelSize * 0.5f / maxDim;

    const bool sim = p.simulate;
    const float yr = p.yawDeg * 0.01745329f;
    const float pr = p.pitchDeg * 0.01745329f;
    const float rr = p.rollDeg * 0.01745329f;
    const float cyR = cosf(yr), syR = sinf(yr);
    const float cpR = cosf(pr), spR = sinf(pr);
    const float crR = cosf(rr), srR = sinf(rr);

    const float scrCx = vx0 + vw * 0.5f;
    const float scrCy = vy0 + vh * 0.5f;

    // 自由预览：61 sc = min(w,h)*0.4*itemZoomSize，cd=2.5，s=1
    float sc = (vw < vh ? vw : vh) * 0.4f * p.zoomSize;
    float modelScale = 1.0f;
    float cd = 2.5f, handOX = 0.0f, handOY = 0.0f;
    float tanHalf = 1.0f, aspect = 1.0f;
    // 挖/放动作：旋转在相机基坐标系里做，平移直接叠到手部位置（61 同序）
    float animA[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    vx::Vec3 animOff(0.0f, 0.0f, 0.0f);
    if (sim) {
        cd = 0.5f + p.offZ;
        float fovRad = p.fovDeg * 0.01745329f;
        if (fovRad < 0.1f) fovRad = 0.1f;
        tanHalf = tanf(fovRad * 0.5f);
        if (tanHalf < 0.01f) tanHalf = 0.01f;
        aspect = (vh > 1.0f) ? (vw / vh) : 1.0f;
        modelScale = p.scale * 0.24f;
        handOX = 0.3f + p.offX;
        handOY = -0.25f + p.offY;
        handanim::rotation(p.animType, p.animPhase, p.animScale, animA);
        animOff = handanim::offset(p.animType, p.animPhase, p.animScale);
    }

    struct Quad {
        Vec2 pts[4];
        float z;          // 排序用（越小越远）
        Color col;
    };
    std::vector<Quad> quads;
    quads.reserve(m.faces.size());

    for (const ItemVoxelFace& f : m.faces) {
        const float bx = (f.cx - cxOff) / maxDim;
        const float by = (f.cy - cyOff) / maxDim;
        const float bz = (f.cz - czOff) / maxDim;
        Quad q;
        float zsum = 0.0f;
        for (int k = 0; k < 4; k++) {
            const float nx = bx + kFaceVerts[f.dir][k][0] * half;
            const float ny = by + kFaceVerts[f.dir][k][1] * half;
            const float nz = bz + kFaceVerts[f.dir][k][2] * half;
            if (sim) {
                // 61：v_local = 归一化坐标×maxDim → 居中 → userRot → 缩放(modelScale/maxDim) → 平移
                float lx = nx * maxDim - cxOff;
                float ly = ny * maxDim - cyOff;
                float lz = nz * maxDim - czOff;
                // glm 矩阵顺序：roll(Z) 先应用 → pitch(X) → yaw(Y)（61 simModel 同序）
                const float rx = lx * crR - ly * srR;
                const float ry = lx * srR + ly * crR;
                const float py2 = ry * cpR - lz * spR;
                const float pz2 = ry * spR + lz * cpR;
                const float x3 = rx * cyR + pz2 * syR;
                const float y3 = py2;
                const float z2 = -rx * syR + pz2 * cyR;
                const float s = modelScale / maxDim;
                // 挖/放动作：先按 animA 旋转（相机基），再叠手部平移 + 动作平移
                const float px = x3 * s, py = y3 * s, pz = z2 * s;
                const float ax2 = animA[0][0] * px + animA[0][1] * py + animA[0][2] * pz;
                const float ay2 = animA[1][0] * px + animA[1][1] * py + animA[1][2] * pz;
                const float az2 = animA[2][0] * px + animA[2][1] * py + animA[2][2] * pz;
                const float wx = ax2 + handOX + animOff.x;
                const float wy = ay2 + handOY + animOff.y;
                const float wz = az2 - cd - animOff.z;   // 动作 z 是「前推」，前方 = -z
                const float depth = -wz;
                const float safeDepth = depth < 0.01f ? 0.01f : depth;
                const float ndcX = wx / (safeDepth * tanHalf * aspect);
                const float ndcY = wy / (safeDepth * tanHalf);
                q.pts[k].x = scrCx + ndcX * 0.5f * vw;
                q.pts[k].y = scrCy - ndcY * 0.5f * vh;
                zsum += wz;
            } else {
                const float x1 = nx * cyR + nz * syR;
                const float z1 = -nx * syR + nz * cyR;
                const float y2 = ny * cpR - z1 * spR;
                const float z2 = ny * spR + z1 * cpR;
                const float x3 = x1 * crR - y2 * srR;
                const float y3 = x1 * srR + y2 * crR;
                const float zc = z2 + cd;
                const float safeZc = zc < 0.01f ? 0.01f : zc;
                q.pts[k].x = scrCx + x3 / safeZc * sc;
                q.pts[k].y = scrCy + y3 / safeZc * sc;
                zsum += z2;
            }
        }
        // 背面剔除（61 同式）
        const float cr2 = (q.pts[1].x - q.pts[0].x) * (q.pts[2].y - q.pts[0].y) -
                          (q.pts[1].y - q.pts[0].y) * (q.pts[2].x - q.pts[0].x);
        if (cr2 > 0.0f) continue;
        const float bright = p.lighting ? kFaceBright[f.dir] : 1.0f;
        q.col = Color(f.r * bright, f.g * bright, f.b * bright, 1.0f);
        q.z = zsum * 0.25f;
        quads.push_back(q);
    }
    if (quads.empty()) return;

    // 画家算法：远 → 近（61 写的是降序；正确顺序应为升序，否则近层会被远层盖掉）
    std::sort(quads.begin(), quads.end(), [](const Quad& a, const Quad& b) { return a.z < b.z; });

    const bool wire = p.wireframe;
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve(quads.size() * (wire ? 20 : 4));
    idx.reserve(quads.size() * (wire ? 36 : 6));

    auto pushVert = [&](const Vec2& pt, const Color& col) {
        Vertex v;
        v.pos = pt;
        v.uv = Vec2(0.0f, 0.0f);
        v.color = col;
        verts.push_back(v);
        return (uint32_t)(verts.size() - 1);
    };

    for (const Quad& q : quads) {
        const uint32_t i0 = pushVert(q.pts[0], q.col);
        const uint32_t i1 = pushVert(q.pts[1], q.col);
        const uint32_t i2 = pushVert(q.pts[2], q.col);
        const uint32_t i3 = pushVert(q.pts[3], q.col);
        idx.push_back(i0); idx.push_back(i1); idx.push_back(i2);
        idx.push_back(i0); idx.push_back(i2); idx.push_back(i3);

        if (wire) {
            // 61 线框色 IM_COL32(30,30,30,255)；线用 1px 细四边形（同一批里画，保序）
            const Color wc = Color(30.f / 255.f, 30.f / 255.f, 30.f / 255.f, 1.0f);
            for (int k = 0; k < 4; k++) {
                const Vec2 a = q.pts[k];
                const Vec2 b = q.pts[(k + 1) & 3];
                float dx = b.x - a.x, dy = b.y - a.y;
                const float len = sqrtf(dx * dx + dy * dy);
                if (len < 0.5f) continue;
                const float nx2 = -dy / len * 0.5f, ny2 = dx / len * 0.5f;
                const uint32_t e0 = pushVert(Vec2(a.x + nx2, a.y + ny2), wc);
                const uint32_t e1 = pushVert(Vec2(a.x - nx2, a.y - ny2), wc);
                const uint32_t e2 = pushVert(Vec2(b.x - nx2, b.y - ny2), wc);
                const uint32_t e3 = pushVert(Vec2(b.x + nx2, b.y + ny2), wc);
                idx.push_back(e0); idx.push_back(e1); idx.push_back(e2);
                idx.push_back(e0); idx.push_back(e2); idx.push_back(e3);
            }
        }
    }

    dev->drawTriangles(verts.data(), (int)verts.size(), idx.data(), (int)idx.size(), 0, false);
}

std::string itemModelDirRel() { return "engine/models/items"; }
std::string itemSrcDirRel()   { return "engine/models/items"; }
std::string itemGlbRel(const std::string& id) { return itemModelDirRel() + "/" + id + ".glb"; }
std::string itemSrcPngRel(const std::string& id) { return itemSrcDirRel() + "/" + id + "_src.png"; }

bool copyToAsset(const std::string& absSrc, const std::string& relDst) {
    if (absSrc.empty() || relDst.empty()) return false;
    const std::string dst = assetPath(relDst.c_str());
    size_t sl = dst.find_last_of("\\/");
    if (sl != std::string::npos) platFs()->ensureDir(dst.substr(0, sl));
    if (platFs()->exists(dst)) platFs()->removePath(dst);
    return platFs()->copyPath(absSrc, dst);
}

namespace {
void pngCollect2(void* ctx, void* data, int size) {
    if (data && size > 0) ((std::string*)ctx)->append((const char*)data, (size_t)size);
}
}

bool writeSquareIconPng(const std::string& absSrc, const std::string& relDst, int size) {
    if (absSrc.empty() || relDst.empty()) return false;
    if (size < 8) size = 8;
    if (size > 512) size = 512;
    std::string bytes;
    if (!readFileUtf8(absSrc.c_str(), bytes) || bytes.empty()) return false;
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;
    if (!decodeImageBytes(bytes.data(), (int)bytes.size(), w, h, rgba) || w <= 0 || h <= 0) return false;

    std::vector<unsigned char> canvas((size_t)size * size * 4, 0);
    // 等比装入（contain），最近邻采样，居中，四周透明
    const float k = (w > h) ? (float)size / w : (float)size / h;
    const int dw = std::max(1, (int)(w * k));
    const int dh = std::max(1, (int)(h * k));
    const int ox = (size - dw) / 2, oy = (size - dh) / 2;
    for (int y = 0; y < dh; y++) {
        int sy = (int)((float)y * h / dh); if (sy >= h) sy = h - 1;
        for (int x = 0; x < dw; x++) {
            int sx = (int)((float)x * w / dw); if (sx >= w) sx = w - 1;
            memcpy(&canvas[((size_t)(y + oy) * size + (x + ox)) * 4],
                   &rgba[((size_t)sy * w + sx) * 4], 4);
        }
    }

    std::string png;
    if (!stbi_write_png_to_func(pngCollect2, &png, size, size, 4, canvas.data(), size * 4) || png.empty())
        return false;
    const std::string dst = assetPath(relDst.c_str());
    size_t sl = dst.find_last_of("\\/");
    if (sl != std::string::npos) platFs()->ensureDir(dst.substr(0, sl));
    return writeFileUtf8(dst.c_str(), png);
}

} // namespace content
} // namespace ui
