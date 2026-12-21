// ============================================================
// 图像系统实现（解码 → 抗锯齿重采样 → 纹理 → 贴图）
//
// 抗锯齿的关键在「先滤波再缩小」：把源图每个像素按覆盖面积摊到目标
// 像素上（area average），全程在预乘 alpha 空间累加，最后除权重还原。
// 这样 256px 图标缩到 32px 时边缘是连续灰度过渡（等价于 8×8 超采样），
// 而不是「最近邻抖动」或「双线性漏采样」造成的锯齿/白边。
// ============================================================
#include "ImageSystem.h"
#include "UiContext.h"          // g_uiCtx.pixelArt：方块贴图放大走最近邻（像素画）
#include "core/Assets.h"
#include "render/SdfGen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace ui {

ImageSystem g_images;

namespace {

// 目录即配置：assets/images 现在是「标签/分类」两层，图标实际路径随文件夹名变化。
// 调用点仍写老路径（assets/images/icons/white/xxx.png 之类），老路径读不到时按**文件名**在整棵树里找一次；
// 表只建一次（首次失败时），之后 O(1)。文件名重复时取排序靠前的那份，保证稳定。
inline std::string baseNameOf(const std::string& p) {
    const size_t slash = p.find_last_of("/\\");
    return (slash == std::string::npos) ? p : p.substr(slash + 1);
}

const std::unordered_map<std::string, std::string>& imageNameIndex() {
    static const std::unordered_map<std::string, std::string> idx = [] {
        std::unordered_map<std::string, std::string> m;
        std::vector<std::string> all;
        // 枚举走全项目唯一实现（core/Assets 的 listFilesRecursive → IFileSystem::listDir）：
        // 不再用 std::filesystem 扫 CWD，中文目录不会扫空，也不再依赖「当前工作目录 = exe」。
        listFilesRecursive(assetPath("assets/images"), nullptr, all);
        auto isImage = [](const std::string& p) {
            const size_t dot = p.find_last_of('.');
            if (dot == std::string::npos) return false;
            std::string e = p.substr(dot);
            for (char& c : e) c = (char)std::tolower((unsigned char)c);
            return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".bmp";
        };
        all.erase(std::remove_if(all.begin(), all.end(),
                                 [&](const std::string& p) { return !isImage(p); }),
                  all.end());
        std::sort(all.begin(), all.end());   // 重名取字典序靠前（排布稳定）
        for (const std::string& p : all) {
            const std::string key = baseNameOf(p);
            if (m.find(key) == m.end()) m[key] = p;
        }
        return m;
    }();
    return idx;
}

// 面积平均重采样（预乘 alpha；srcRGBA / dstRGBA 均为 8bit 非预乘）
void resampleArea(const unsigned char* src, int sw, int sh,
                  unsigned char* dst, int dw, int dh) {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    // 累加器（预乘 alpha 的 r/g/b 与总权重）
    std::vector<float> acc((size_t)dw * dh * 4, 0.0f);
    std::vector<float> wsum((size_t)dw * dh, 0.0f);

    const float fx = (float)dw / (float)sw;   // 源 1 像素 = 目标 fx 像素宽
    const float fy = (float)dh / (float)sh;
    for (int sy = 0; sy < sh; sy++) {
        // 源像素在目标坐标里的纵向覆盖区间
        float y0 = sy * fy, y1 = y0 + fy;
        int dy0 = (int)std::floor(y0), dy1 = (int)std::ceil(y1);
        if (dy1 > dh) dy1 = dh;
        for (int dy = dy0; dy < dy1; dy++) {
            float wy = std::fmin(y1, (float)dy + 1.0f) - std::fmax(y0, (float)dy);
            if (wy <= 0.0f) continue;
            for (int sx = 0; sx < sw; sx++) {
                const unsigned char* p = src + ((size_t)sy * sw + sx) * 4;
                float a = p[3] / 255.0f;
                if (p[3] == 0 && p[0] == 0 && p[1] == 0 && p[2] == 0) continue;
                float r = p[0] * a, g = p[1] * a, b = p[2] * a;
                float x0 = sx * fx, x1 = x0 + fx;
                int dx0 = (int)std::floor(x0), dx1 = (int)std::ceil(x1);
                if (dx1 > dw) dx1 = dw;
                for (int dx = dx0; dx < dx1; dx++) {
                    float wx = std::fmin(x1, (float)dx + 1.0f) - std::fmax(x0, (float)dx);
                    if (wx <= 0.0f) continue;
                    float w = wx * wy;
                    size_t di = (size_t)dy * dw + dx;
                    acc[di * 4 + 0] += r * w;
                    acc[di * 4 + 1] += g * w;
                    acc[di * 4 + 2] += b * w;
                    acc[di * 4 + 3] += p[3] * w;
                    wsum[di] += w;
                }
            }
        }
    }
    for (size_t i = 0; i < (size_t)dw * dh; i++) {
        float w = wsum[i];
        unsigned char* o = dst + i * 4;
        if (w <= 0.0f) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
        float a = acc[i * 4 + 3] / w;              // 平均 alpha（0..255）
        float inv = (a > 0.0f) ? (255.0f / a) : 0.0f;
        // 预乘还原：颜色 = 加权平均(颜色×alpha) / 平均(alpha)
        o[3] = (unsigned char)std::lround(std::fmin(255.0f, std::fmax(0.0f, a)));
        o[0] = (unsigned char)std::lround(std::fmin(255.0f, std::fmax(0.0f, acc[i * 4 + 0] / w * inv)));
        o[1] = (unsigned char)std::lround(std::fmin(255.0f, std::fmax(0.0f, acc[i * 4 + 1] / w * inv)));
        o[2] = (unsigned char)std::lround(std::fmin(255.0f, std::fmax(0.0f, acc[i * 4 + 2] / w * inv)));
    }
}

} // namespace

const ImageTex& ImageSystem::load(RenderDevice* dev, const char* relPath, int maxPx) {
    static const ImageTex kEmpty;
    if (!dev || !relPath || !relPath[0]) return kEmpty;

    // 烘焙尺寸量化到 16 的倍数：窗口连续缩放不会一格一格重新解码
    int px = maxPx > 0 ? ((maxPx + 15) / 16) * 16 : 0;
    // 缓存键必须带设备维度：纹理句柄属于设备上下文，多应用各自持一份
    // RenderDevice 时，旧设备的 tex id 在新设备上无效 → 画出来是乱码/方块。
    // 设备重建（切后端/分辨率重启）同理 → 旧键随设备指针变化自动失效。
    char devKey[24];
    std::snprintf(devKey, sizeof(devKey), "%p", (void*)dev);
    std::string key = std::string(devKey) + "|" + relPath + "#" + std::to_string(px);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;

    ImageTex out;
    cache_[key] = out;   // 先占位：解码失败也不会每帧重试

    std::string path = assetPath(relPath);
    std::string bytes;
    if (!readFileUtf8(path.c_str(), bytes) || bytes.empty()) {
        // 老路径读不到 → 按文件名在 assets/images 整棵树里找（目录结构随时可改，调用点不用动）
        const auto& idx = imageNameIndex();
        auto hit = idx.find(baseNameOf(relPath));
        if (hit != idx.end()) {
            const std::string alt = assetPath(hit->second.c_str());
            if (alt != path) { bytes.clear(); readFileUtf8(alt.c_str(), bytes); }
        }
    }
    if (bytes.empty()) return cache_[key];

    int sw = 0, sh = 0;
    std::vector<unsigned char> decoded;
    if (!decodeImageBytes(bytes.data(), (int)bytes.size(), sw, sh, decoded)) return cache_[key];

    int tw = sw, th = sh;
    if (px > 0 && (sw > px || sh > px)) {
        if (sw >= sh) { tw = px; th = (int)std::lround((double)sh * px / sw); }
        else          { th = px; tw = (int)std::lround((double)sw * px / sh); }
        if (tw < 1) tw = 1;
        if (th < 1) th = 1;
    }

    std::vector<unsigned char> scaled;
    const unsigned char* rgba = decoded.data();
    if (tw != sw || th != sh) {
        scaled.resize((size_t)tw * th * 4);
        resampleArea(decoded.data(), sw, sh, scaled.data(), tw, th);
        rgba = scaled.data();
    }

    out.w = tw;
    out.h = th;
    // PNG → SDF（仅支持 SDF 的后端）：alpha 通道转有符号距离场（EDT），
    // 边缘按距离插值，与系统 SDF 矢量图同源。不支持的后端保持原样。
    if (dev->supportsSdfTexture()) {
        std::vector<unsigned char> sdfRgba((size_t)tw * th * 4);
        sdfgen::alphaToSdf(rgba, tw, th, sdfRgba.data());
        out.tex = dev->createSdfTexture(tw, th, sdfRgba.data(), 1);   // kind=1 图片
    } else {
        out.tex = dev->createTexture(tw, th, rgba);
    }
    cache_[key] = out;
    return cache_[key];
}

const ImageTex& ImageSystem::uploadRgba(RenderDevice* dev, const std::string& key,
                                        const uint8_t* rgba, int w, int h) {
    static const ImageTex kEmpty;
    if (!dev || !rgba || w <= 0 || h <= 0) return kEmpty;
    char devKey[24];
    std::snprintf(devKey, sizeof(devKey), "%p", (void*)dev);
    const std::string k = std::string(devKey) + "|rgba|" + key;

    // 像素指纹：内容没变就原样返回旧纹理。
    // 以前这里无条件 destroy + create，3D 预览每帧 6 个面 = 每帧 6 次完整
    // 图像上传；VK 下每次重建都要新分配一张描述符，一旦某次分配/上传失败，
    // 录制侧拿到的逻辑 id 依然有效但回放侧没有这张纹理 → 该面永久画成白纹理
    // （用户报的「顶面固定白色」）。指纹一致时零 VK 调用。
    uint64_t hash = 1469598103934665603ull;
    const size_t nbytes = (size_t)w * (size_t)h * 4u;
    for (size_t i = 0; i < nbytes; i++) {
        hash ^= (uint64_t)rgba[i];
        hash *= 1099511628211ull;
    }
    auto it = cache_.find(k);
    if (it != cache_.end() && it->second.tex && it->second.w == w && it->second.h == h &&
        it->second.hash == hash) {
        // 采样档位每帧对一次：F4 里切「像素画」当帧生效，不用把纹理全丢了重建
        dev->setTextureFilter(it->second.tex, !g_uiCtx.pixelArt);
        return it->second;
    }
    // 动态图内容变了：后端支持原地更新时只替换像素，不销毁/重建纹理。
    if (it != cache_.end() && it->second.tex && it->second.w == w && it->second.h == h &&
        dev->supportsTextureUpdate() && dev->updateTexture(it->second.tex, w, h, rgba)) {
        it->second.hash = hash;
        dev->setTextureFilter(it->second.tex, !g_uiCtx.pixelArt);
        return it->second;
    }
    if (it != cache_.end() && it->second.tex) dev->destroyTexture(it->second.tex);
    ImageTex out;
    out.w = w;
    out.h = h;
    out.hash = hash;
    out.tex = dev->createTexture(w, h, rgba);
    // 方块贴图/伪3D 预览都从这里上传：默认最近邻（16px 放大是硬像素，不是糊一片）
    dev->setTextureFilter(out.tex, !g_uiCtx.pixelArt);
    cache_[k] = out;
    return cache_[k];
}

void ImageSystem::release(RenderDevice* dev, const std::string& key) {
    if (!dev || key.empty()) return;
    char devKey[24];
    std::snprintf(devKey, sizeof(devKey), "%p", (void*)dev);
    const std::string k = std::string(devKey) + "|rgba|" + key;
    auto it = cache_.find(k);
    if (it == cache_.end()) return;
    if (it->second.tex) dev->destroyTexture(it->second.tex);
    cache_.erase(it);
}

bool ImageSystem::probeSize(const char* relPath, int& w, int& h) {
    w = 0; h = 0;
    if (!relPath || !relPath[0]) return false;
    std::string bytes;
    if (!readFileUtf8(assetPath(relPath).c_str(), bytes) || bytes.empty()) {
        // 同 load()：老路径读不到就按文件名兜底（目录结构随时可改）
        const auto& idx = imageNameIndex();
        auto hit = idx.find(baseNameOf(relPath));
        if (hit == idx.end()) return false;
        bytes.clear();
        if (!readFileUtf8(assetPath(hit->second.c_str()).c_str(), bytes) || bytes.empty()) return false;
    }
    if (!probeImageSize(bytes.data(), (int)bytes.size(), w, h)) {
        w = 0; h = 0;
        return false;
    }
    return w > 0 && h > 0;
}

bool ImageSystem::probeAlphaBox(const char* relPath, float& x0, float& y0, float& x1, float& y1) {
    x0 = 0.0f; y0 = 0.0f; x1 = 1.0f; y1 = 1.0f;
    if (!relPath || !relPath[0]) return false;
    static std::unordered_map<std::string, float[4]> cache;
    auto it = cache.find(relPath);
    if (it != cache.end()) {
        x0 = it->second[0]; y0 = it->second[1]; x1 = it->second[2]; y1 = it->second[3];
        return (x1 - x0) > 0.0f && (y1 - y0) > 0.0f;
    }
    std::string bytes;
    if (!readFileUtf8(assetPath(relPath).c_str(), bytes) || bytes.empty()) {
        const auto& idx = imageNameIndex();          // 同 load()：老路径 → 文件名兜底
        auto hit = idx.find(baseNameOf(relPath));
        if (hit == idx.end()) return false;
        bytes.clear();
        if (!readFileUtf8(assetPath(hit->second.c_str()).c_str(), bytes) || bytes.empty()) return false;
    }
    int w = 0, h = 0;
    std::vector<unsigned char> px;
    if (!decodeImageBytes(bytes.data(), (int)bytes.size(), w, h, px)) return false;
    int minX = w, minY = h, maxX = -1, maxY = -1;
    for (int y = 0; y < h; y++) {
        const unsigned char* row = px.data() + (size_t)y * (size_t)w * 4;
        for (int x = 0; x < w; x++) {
            if (row[x * 4 + 3] <= 10) continue;
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
    }
    if (maxX < minX || maxY < minY) return false;          // 全透明图
    const float fx0 = (float)minX / (float)w;
    const float fy0 = (float)minY / (float)h;
    const float fx1 = (float)(maxX + 1) / (float)w;
    const float fy1 = (float)(maxY + 1) / (float)h;
    cache[relPath][0] = fx0; cache[relPath][1] = fy0;
    cache[relPath][2] = fx1; cache[relPath][3] = fy1;
    x0 = fx0; y0 = fy0; x1 = fx1; y1 = fy1;
    return true;
}

void ImageSystem::draw(RenderDevice* dev, const ImageTex& img, const Rect& dst,
                       float alpha, const Color& tint) {
    if (!dev || !img.ok() || dst.size.x <= 0.0f || dst.size.y <= 0.0f) return;
    const Color c(tint.r, tint.g, tint.b, tint.a * alpha);
    Vertex v[4] = {
        { Vec2(dst.pos.x,              dst.pos.y),              Vec2(0, 0), c },
        { Vec2(dst.pos.x + dst.size.x, dst.pos.y),              Vec2(1, 0), c },
        { Vec2(dst.pos.x + dst.size.x, dst.pos.y + dst.size.y), Vec2(1, 1), c },
        { Vec2(dst.pos.x,              dst.pos.y + dst.size.y), Vec2(0, 1), c },
    };
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    dev->drawTriangles(v, 4, idx, 6, img.tex, true);
}

void ImageSystem::releaseAll() {
    cache_.clear();   // 纹理随设备重建失效：只清缓存，不在此处销毁句柄
}

} // namespace ui

