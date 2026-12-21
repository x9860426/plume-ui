// ============================================================
// 临时 3D 预览扩展补丁：cgltf 解析 + 软件光栅化（只服务编辑页 3D 区域）
// ============================================================
#include "GlbPreview.h"

#include "core/Assets.h"
#include "core/Log.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"


namespace ui {
namespace content {
namespace {

struct Mat4 { float m[16]; };

// glTF 矩阵列主序：out = M * v
void applyMat(const float* m, const float in[3], float out[3]) {
    out[0] = m[0] * in[0] + m[4] * in[1] + m[8]  * in[2] + m[12];
    out[1] = m[1] * in[0] + m[5] * in[1] + m[9]  * in[2] + m[13];
    out[2] = m[2] * in[0] + m[6] * in[1] + m[10] * in[2] + m[14];
}

// 只保留线性部分（法线用，去掉平移）
const cgltf_accessor* findAttr(const cgltf_primitive* prim, cgltf_attribute_type t, int index) {
    for (cgltf_size i = 0; i < prim->attributes_count; i++) {
        const cgltf_attribute& a = prim->attributes[i];
        if (a.type == t && a.index == index) return a.data;
    }
    return nullptr;
}

// image → RGBA（只支持内嵌 buffer_view；外部 uri 的 .gltf 跳过）
bool decodeImage(const cgltf_image* img, GlbTex& out) {
    if (!img) return false;
    const void* bytes = nullptr;
    size_t size = 0;
    if (img->buffer_view) {
        bytes = cgltf_buffer_view_data(img->buffer_view);
        size = img->buffer_view->size;
    }
    if (!bytes || size == 0) return false;
    int w = 0, h = 0;
    if (!decodeImageBytes(bytes, (int)size, w, h, out.rgba)) return false;
    out.w = w; out.h = h;
    return true;
}

int texIndexForPrimitive(const cgltf_data* data, const cgltf_primitive* prim, GlbModel& out,
                         std::vector<int>& texMap) {
    int tex = -1;
    const cgltf_material* mat = prim->material;
    if (mat && mat->has_pbr_metallic_roughness && mat->pbr_metallic_roughness.base_color_texture.texture) {
        const cgltf_texture* t = mat->pbr_metallic_roughness.base_color_texture.texture;
        const cgltf_size ti = (cgltf_size)(t - data->textures);
        if (ti < texMap.size()) return texMap[ti];
    }
    (void)tex;
    return -1;
}

void addPrimitive(const cgltf_data* data, const cgltf_primitive* prim, const float* worldMat,
                  GlbModel& out, std::vector<int>& texMap, bool& anyUV) {
    if (prim->type != cgltf_primitive_type_triangles) return;
    const cgltf_accessor* pos = findAttr(prim, cgltf_attribute_type_position, 0);
    if (!pos) return;
    const cgltf_accessor* uv = findAttr(prim, cgltf_attribute_type_texcoord, 0);
    const cgltf_size count = prim->indices ? prim->indices->count : pos->count;

    const int texIdx = texIndexForPrimitive(data, prim, out, texMap);
    float base[4] = {1, 1, 1, 1};
    if (prim->material && prim->material->has_pbr_metallic_roughness) {
        for (int i = 0; i < 4; i++)
            base[i] = prim->material->pbr_metallic_roughness.base_color_factor[i];
    }

    for (cgltf_size i = 0; i + 2 < count; i += 3) {
        GlbTriangle tri;
        tri.tex = texIdx;
        tri.color[0] = base[0]; tri.color[1] = base[1]; tri.color[2] = base[2];
        bool ok = true;
        for (int k = 0; k < 3; k++) {
            const cgltf_size vi = prim->indices ? cgltf_accessor_read_index(prim->indices, i + k) : (i + k);
            float p[3] = {0, 0, 0};
            if (!cgltf_accessor_read_float(pos, vi, p, 3)) { ok = false; break; }
            float wp[3];
            applyMat(worldMat, p, wp);
            tri.p[k][0] = wp[0]; tri.p[k][1] = wp[1]; tri.p[k][2] = wp[2];
            if (uv) {
                float t[2] = {0, 0};
                if (cgltf_accessor_read_float(uv, vi, t, 2)) {
                    tri.uv[k][0] = t[0];
                    tri.uv[k][1] = 1.0f - t[1];   // glTF 原点在左下，屏幕/图像原点在左上
                    anyUV = true;
                }
            }
        }
        if (!ok) continue;
        // 面法线（世界空间）
        const float e1[3] = {tri.p[1][0] - tri.p[0][0], tri.p[1][1] - tri.p[0][1], tri.p[1][2] - tri.p[0][2]};
        const float e2[3] = {tri.p[2][0] - tri.p[0][0], tri.p[2][1] - tri.p[0][1], tri.p[2][2] - tri.p[0][2]};
        float n[3] = {e1[1] * e2[2] - e1[2] * e2[1],
                      e1[2] * e2[0] - e1[0] * e2[2],
                      e1[0] * e2[1] - e1[1] * e2[0]};
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-9f) continue;   // 退化三角形
        tri.n[0] = n[0] / len; tri.n[1] = n[1] / len; tri.n[2] = n[2] / len;
        out.tris.push_back(tri);
    }
}

} // namespace

void GlbModel::clear() {
    tris.clear();
    texs.clear();
    meshCount = 0;
    maxDim = 1.0f;
    aabb[0] = aabb[1] = aabb[2] = aabb[3] = aabb[4] = aabb[5] = 0.0f;
}

void GlbModel::center(float& cx, float& cy, float& cz) const {
    cx = (aabb[0] + aabb[3]) * 0.5f;
    cy = (aabb[1] + aabb[4]) * 0.5f;
    cz = (aabb[2] + aabb[5]) * 0.5f;
}

bool loadGlbModel(const std::string& absPath, GlbModel& out, std::string& err) {
    out.clear();
    err.clear();
    std::string bytes;
    if (absPath.empty() || !readFileUtf8(absPath.c_str(), bytes) || bytes.empty()) {
        err = "读不到 glb 文件";
        return false;
    }

    cgltf_options opt{};
    cgltf_data* data = nullptr;
    cgltf_result r = cgltf_parse(&opt, bytes.data(), bytes.size(), &data);
    if (r != cgltf_result_success || !data) {
        err = "GLB 解析失败";
        if (data) cgltf_free(data);
        return false;
    }
    // 内嵌 buffer（GLB 的 BIN chunk）；外部 .bin 不支持
    r = cgltf_load_buffers(&opt, data, nullptr);
    if (r != cgltf_result_success) {
        err = "GLB buffer 读取失败（外部 .bin 不支持）";
        cgltf_free(data);
        return false;
    }

    // 纹理表（每张 base color 图解码一次）
    std::vector<int> texMap(data->textures_count, -1);
    for (cgltf_size i = 0; i < data->textures_count; i++) {
        const cgltf_texture* t = &data->textures[i];
        if (!t->image) continue;
        GlbTex tex;
        if (!decodeImage(t->image, tex)) continue;
        out.texs.push_back(std::move(tex));
        texMap[i] = (int)out.texs.size() - 1;
    }

    bool anyUV = false;
    // 场景节点（无 scene 时退回全部节点）
    auto visitNode = [&](const cgltf_node* node, auto&& self) -> void {
        if (node->mesh) {
            out.meshCount++;
            float wm[16];
            cgltf_node_transform_world(node, wm);
            for (cgltf_size p = 0; p < node->mesh->primitives_count; p++)
                addPrimitive(data, &node->mesh->primitives[p], wm, out, texMap, anyUV);
        }
        for (cgltf_size c = 0; c < node->children_count; c++) self(node->children[c], self);
    };
    if (data->scene && data->scene->nodes_count) {
        for (cgltf_size i = 0; i < data->scene->nodes_count; i++) visitNode(data->scene->nodes[i], visitNode);
    } else {
        for (cgltf_size i = 0; i < data->nodes_count; i++) {
            // 跳过有父节点的（从根开始，避免重复）
            const cgltf_node* n = &data->nodes[i];
            if (!n->parent) visitNode(n, visitNode);
        }
    }
    cgltf_free(data);

    if (out.tris.empty()) { err = "GLB 里没有可用三角形"; out.clear(); return false; }

    // AABB / 归一化基准
    float bmin[3] = {1e9f, 1e9f, 1e9f}, bmax[3] = {-1e9f, -1e9f, -1e9f};
    for (const GlbTriangle& t : out.tris) {
        for (int k = 0; k < 3; k++) {
            for (int a = 0; a < 3; a++) {
                bmin[a] = std::min(bmin[a], t.p[k][a]);
                bmax[a] = std::max(bmax[a], t.p[k][a]);
            }
        }
    }
    out.aabb[0] = bmin[0]; out.aabb[1] = bmin[1]; out.aabb[2] = bmin[2];
    out.aabb[3] = bmax[0]; out.aabb[4] = bmax[1]; out.aabb[5] = bmax[2];
    out.maxDim = std::max({bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]});
    if (out.maxDim < 0.001f) out.maxDim = 1.0f;

    UI_LOG_INFO("glb loaded: %s tris=%d meshes=%d tex=%d uv=%d maxDim=%.3f",
                absPath.c_str(), (int)out.tris.size(), out.meshCount, (int)out.texs.size(),
                anyUV ? 1 : 0, out.maxDim);
    return true;
}

bool renderGlbToRgba(const GlbModel& m, int w, int h, const GlbView& v,
                     std::vector<unsigned char>& rgba) {
    rgba.clear();
    if (!m.valid() || w < 8 || h < 8) return false;
    if (w > tune::kMaxPixels) w = tune::kMaxPixels;
    if (h > tune::kMaxPixels) h = tune::kMaxPixels;
    rgba.assign((size_t)w * h * 4, 0);

    const float maxDim = m.maxDim > 0.001f ? m.maxDim : 1.0f;
    float cxOff = 0.0f, cyOff = 0.0f, czOff = 0.0f;
    m.center(cxOff, cyOff, czOff);

    const float yr = v.yawDeg * 0.01745329f, pr = v.pitchDeg * 0.01745329f, rr = v.rollDeg * 0.01745329f;
    const float cyR = cosf(yr), syR = sinf(yr), cpR = cosf(pr), spR = sinf(pr);
    const float crR = cosf(rr), srR = sinf(rr);

    // 与体素预览同一套相机参数
    float sc = (w < h ? w : h) * tune::kScreenScale * v.zoomSize;
    float modelScale = 1.0f, cd = tune::kCamDist, handOX = 0.0f, handOY = 0.0f;
    float tanHalf = 1.0f, aspect = (float)w / (float)h;
    if (v.simulate) {
        cd = 0.5f + v.offZ;
        float fovRad = v.fovDeg * 0.01745329f;
        if (fovRad < 0.1f) fovRad = 0.1f;
        tanHalf = tanf(fovRad * 0.5f);
        if (tanHalf < 0.01f) tanHalf = 0.01f;
        modelScale = v.scale * tune::kSimScale;
        handOX = tune::kSimHandOX + v.offX;
        handOY = tune::kSimHandOY + v.offY;
    }
    const float scrCx = w * 0.5f, scrCy = h * 0.5f;

    std::vector<float> zbuf((size_t)w * h, 1e30f);
    const float lightDir[3] = {tune::kLightX, tune::kLightY, tune::kLightZ};

    struct SV { float x, y, d, u, v; };
    for (const GlbTriangle& tri : m.tris) {
        SV sv[3];
        bool behind = false;
        for (int k = 0; k < 3; k++) {
            const float nx = (tri.p[k][0] - cxOff) / maxDim;
            const float ny = (tri.p[k][1] - cyOff) / maxDim;
            const float nz = (tri.p[k][2] - czOff) / maxDim;
            float sx, sy, depth;
            if (v.simulate) {
                const float lx = nx * maxDim - cxOff;
                const float ly = ny * maxDim - cyOff;
                const float lz = nz * maxDim - czOff;
                const float rx = lx * crR - ly * srR;
                const float ry = lx * srR + ly * crR;
                const float py2 = ry * cpR - lz * spR;
                const float pz2 = ry * spR + lz * cpR;
                const float x3 = rx * cyR + pz2 * syR;
                const float y3 = py2;
                const float z2 = -rx * syR + pz2 * cyR;
                const float s = modelScale / maxDim;
                const float wx = x3 * s + handOX;
                const float wy = y3 * s + handOY;
                const float wz = z2 * s - cd;
                depth = -wz;
                if (depth < tune::kMinDepth) depth = tune::kMinDepth;
                sx = scrCx + (wx / (depth * tanHalf * aspect)) * 0.5f * w;
                sy = scrCy - (wy / (depth * tanHalf)) * 0.5f * h;
            } else {
                const float x1 = nx * cyR + nz * syR;
                const float z1 = -nx * syR + nz * cyR;
                const float y2 = ny * cpR - z1 * spR;
                const float z2 = ny * spR + z1 * cpR;
                const float x3 = x1 * crR - y2 * srR;
                const float y3 = x1 * srR + y2 * crR;
                const float zc = z2 + cd;
                depth = zc < tune::kMinDepth ? tune::kMinDepth : zc;
                sx = scrCx + x3 / depth * sc;
                sy = scrCy + y3 / depth * sc;
            }
            sv[k].x = sx; sv[k].y = sy; sv[k].d = depth;
            sv[k].u = tri.uv[k][0]; sv[k].v = tri.uv[k][1];
        }
        // 投影到相机空间的面法线（光照用；sim 与自由都用同一旋转）
        float rn[3];
        {
            const float x1 = tri.n[0] * cyR + tri.n[2] * syR;
            const float z1 = -tri.n[0] * syR + tri.n[2] * cyR;
            const float y2 = tri.n[1] * cpR - z1 * spR;
            const float z2 = tri.n[1] * spR + z1 * cpR;
            rn[0] = x1 * crR - y2 * srR;
            rn[1] = x1 * srR + y2 * crR;
            rn[2] = z2;
        }
        if (rn[2] < 0.0f) { rn[0] = -rn[0]; rn[1] = -rn[1]; rn[2] = -rn[2]; }  // 双面光照
        float bright = 1.0f;
        if (v.lighting) {
            const float ln = sqrtf(lightDir[0] * lightDir[0] + lightDir[1] * lightDir[1] + lightDir[2] * lightDir[2]);
            const float d = rn[0] * lightDir[0] / ln + rn[1] * lightDir[1] / ln + rn[2] * lightDir[2] / ln;
            bright = tune::kAmbient + tune::kDiffuse * fabsf(d);
        }

        // 屏幕空间包围盒
        float minX = std::min({sv[0].x, sv[1].x, sv[2].x});
        float maxX = std::max({sv[0].x, sv[1].x, sv[2].x});
        float minY = std::min({sv[0].y, sv[1].y, sv[2].y});
        float maxY = std::max({sv[0].y, sv[1].y, sv[2].y});
        if (maxX < 0 || maxY < 0 || minX > w || minY > h) continue;
        const int x0 = std::max(0, (int)floorf(minX));
        const int x1i = std::min(w - 1, (int)ceilf(maxX));
        const int y0 = std::max(0, (int)floorf(minY));
        const int y1i = std::min(h - 1, (int)ceilf(maxY));
        if (x0 > x1i || y0 > y1i) continue;

        // 重心坐标分母：cross(p1-p2, p0-p2)（与 b0/b1 的分子同向，符号必须一致）
        const float area = (sv[1].x - sv[2].x) * (sv[0].y - sv[2].y) -
                           (sv[1].y - sv[2].y) * (sv[0].x - sv[2].x);
        if (fabsf(area) < tune::kZeroArea) continue;   // 屏幕空间退化
        const float invArea = 1.0f / area;

        const GlbTex* tex = (tri.tex >= 0 && tri.tex < (int)m.texs.size()) ? &m.texs[tri.tex] : nullptr;
        for (int py = y0; py <= y1i; py++) {
            const float fy = (float)py + 0.5f;
            for (int px = x0; px <= x1i; px++) {
                const float fx = (float)px + 0.5f;
                float b0 = ((sv[1].x - sv[2].x) * (fy - sv[2].y) - (sv[1].y - sv[2].y) * (fx - sv[2].x)) * invArea;
                float b1 = ((sv[2].x - sv[0].x) * (fy - sv[0].y) - (sv[2].y - sv[0].y) * (fx - sv[0].x)) * invArea;
                float b2 = 1.0f - b0 - b1;
                const float eps = tune::kBaryEps;
                if (b0 < eps || b1 < eps || b2 < eps) continue;

                // 1/w 插值（透视校正）
                const float invW = b0 / sv[0].d + b1 / sv[1].d + b2 / sv[2].d;
                if (invW <= 1e-9f) continue;
                const float depth = 1.0f / invW;
                float* zp = &zbuf[(size_t)py * w + px];
                if (depth >= *zp) continue;

                float colR = tri.color[0], colG = tri.color[1], colB = tri.color[2];
                unsigned char alpha = 255;
                if (tex && tex->ok()) {
                    float u = (b0 * sv[0].u / sv[0].d + b1 * sv[1].u / sv[1].d + b2 * sv[2].u / sv[2].d) * depth;
                    float vv = (b0 * sv[0].v / sv[0].d + b1 * sv[1].v / sv[1].d + b2 * sv[2].v / sv[2].d) * depth;
                    u = u - floorf(u);
                    vv = vv - floorf(vv);
                    const int tx = std::min(tex->w - 1, std::max(0, (int)(u * tex->w)));
                    const int ty = std::min(tex->h - 1, std::max(0, (int)(vv * tex->h)));
                    const unsigned char* tp = &tex->rgba[((size_t)ty * tex->w + tx) * 4];
                    alpha = tp[3];
                    if (alpha < tune::kAlphaCut) continue;
                    colR *= tp[0] / 255.0f;
                    colG *= tp[1] / 255.0f;
                    colB *= tp[2] / 255.0f;
                }
                colR *= bright; colG *= bright; colB *= bright;
                unsigned char* op = &rgba[((size_t)py * w + px) * 4];
                op[0] = (unsigned char)std::min(255.0f, colR * 255.0f);
                op[1] = (unsigned char)std::min(255.0f, colG * 255.0f);
                op[2] = (unsigned char)std::min(255.0f, colB * 255.0f);
                op[3] = alpha;
                *zp = depth;
            }
        }
    }
    return true;
}

} // namespace content
} // namespace ui

