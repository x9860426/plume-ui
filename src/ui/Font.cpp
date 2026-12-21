#include "Font.h"
#include "core/Diag.h"
#include "../core/Log.h"
#include "../core/Assets.h"
#include "../render/ThreadScheduler.h"
#include "../render/SdfGen.h"

// P0-A 换成熟生态：字体光栅 stb_truetype → FreeType 2.13.3（deps/freetype-src 静态库）
#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ui {

// 字号口径的唯一基准：1em＝pixelHeight × 该比值（取 SourceHanSansSC 的现状比值
// em/(ascent-descent)＝1000/1448 ≈ 0.69，所以换到这里不会改变现有观感）。
static constexpr float kFontEmPx = 0.69f;

// mono → RGBA：支持 SDF 的后端转距离场（边缘按距离插值，与 SDF 矢量图同源）；
// 不支持的后端保持灰度位图（原样，无双线性以外的 AA）。
static void monoToRgba(RenderDevice* dev, const std::vector<uint8_t>& mono,
                       int w, int h, std::vector<uint8_t>& rgba) {
    rgba.resize((size_t)w * h * 4);
    if (dev && dev->supportsSdfTexture()) {
        sdfgen::grayToSdf(mono.data(), w, h, rgba.data());
    } else {
        ThreadScheduler::get().parallelFor(mono.size(), [&](size_t b, size_t e) {
            for (size_t i = b; i < e; ++i) {
                rgba[i * 4 + 0] = 255; rgba[i * 4 + 1] = 255;
                rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = mono[i];
            }
        });
    }
}

static uint32_t uploadAtlas(RenderDevice* dev, const std::vector<uint8_t>& rgba, int w, int h) {
    // kind = 2：字体纹理（受「字体抗锯齿」开关控制）
    if (dev && dev->supportsSdfTexture()) return dev->createSdfTexture(w, h, rgba.data(), 2);
    return dev ? dev->createTexture(w, h, rgba.data()) : 0;
}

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

// 进程级 FreeType 库句柄（只初始化一次；单线程逐应用驱动，无需加锁）
static FT_Library ftLib() {
    static FT_Library lib = nullptr;
    if (!lib) {
        if (FT_Init_FreeType(&lib) != 0) { lib = nullptr; UI_LOG_ERROR("font: FT_Init_FreeType failed"); }
    }
    return lib;
}

// 单字形光栅结果（FreeType bitmap → 待摆进图集的灰度位图）
struct RasterGlyph {
    uint32_t cp = 0;
    int w = 0, h = 0, left = 0, top = 0;
    float adv = 0.f;
    std::vector<uint8_t> bmp;
};

// 以 em 归一（1em = emPx 像素）设定 face 字号；与旧 stb packSize_/ScaleForPixelHeight 口径等价
static void setEmPx(FT_Face face, float emPx) {
    FT_Set_Char_Size(face, 0, (FT_F26Dot6)std::lround(emPx * 64.0f), 72, 72);
}

static bool rasterGlyph(FT_Face face, uint32_t cp, RasterGlyph& g) {
    g = RasterGlyph();
    g.cp = cp;
    if (cp == '\n' || cp == '\r' || cp == '\t') {
        g.adv = 0.f;   // 控制符：空字形零宽（绘制层按换行/制表自行处理）
        return true;
    }
    if (FT_Load_Char(face, (FT_ULong)cp, FT_LOAD_RENDER | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) != 0) {
        return false;
    }
    FT_GlyphSlot sl = face->glyph;
    g.adv = (float)sl->advance.x / 64.0f;
    g.left = sl->bitmap_left;
    g.top = sl->bitmap_top;
    g.w = (int)sl->bitmap.width;
    g.h = (int)sl->bitmap.rows;
    if (g.w > 0 && g.h > 0) {
        if (sl->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) return false;
        g.bmp.resize((size_t)g.w * (size_t)g.h);
        for (int r = 0; r < g.h; ++r) {
            const uint8_t* src = sl->bitmap.buffer + (ptrdiff_t)r * sl->bitmap.pitch;
            std::memcpy(&g.bmp[(size_t)r * (size_t)g.w], src, (size_t)g.w);
        }
    }
    return true;
}

// ============================================================
// Font::Impl：FreeType face + 图集 skyline 分配器（增量摆放，旧字形 UV 不动）
// ============================================================
struct Font::Impl {
    FT_Face face = nullptr;

    // skyline：从左到右、按 x 递增的「当前天棚高度」折线；末段一直延伸到 allocW
    struct Seg { int x, y; };
    std::vector<Seg> sky;
    int allocW = 0, allocH = 0;

    void reset(int w, int h) {
        allocW = w; allocH = h;
        sky.clear();
        sky.push_back(Seg{0, 0});
    }

    // 在 skyline 上找第一个能放下 w×h 的位置（经典 skyline bottom-left），成功写入 ox/oy
    bool alloc(int w, int h, int& ox, int& oy) {
        if (w <= 0 || h <= 0 || w > allocW || h > allocH || sky.empty()) return false;
        const int n = (int)sky.size();
        int bestY = INT_MAX, bestX = 0, bestI = -1;
        for (int i = 0; i < n; ++i) {
            const int x = sky[(size_t)i].x;
            if (x + w > allocW) break;
            int y = sky[(size_t)i].y;
            int j = i;
            while (true) {
                const int nxt = (j + 1 < n) ? sky[(size_t)(j + 1)].x : allocW;
                if (x + w <= nxt) break;
                ++j;
                if (j >= n) { y = INT_MAX; break; }
                y = std::max(y, sky[(size_t)j].y);
            }
            if (y != INT_MAX && y + h <= allocH && y < bestY) {
                bestY = y; bestX = x; bestI = i;
            }
        }
        if (bestI < 0) return false;
        const int rightX = bestX + w;
        // 摆放前 rightX 处的旧天棚高度（用于在右边界恢复原高度）
        int rightY = 0;
        for (int k = 0; k < n; ++k) {
            if (sky[(size_t)k].x <= rightX) rightY = sky[(size_t)k].y;
            else break;
        }
        std::vector<Seg> ns;
        ns.reserve((size_t)n + 2);
        for (int k = 0; k < n; ++k) {
            if (sky[(size_t)k].x < bestX) ns.push_back(sky[(size_t)k]);
            else break;
        }
        ns.push_back(Seg{bestX, bestY + h});
        if (rightX < allocW) ns.push_back(Seg{rightX, rightY});
        for (int k = 0; k < n; ++k) {
            if (sky[(size_t)k].x > rightX) ns.push_back(sky[(size_t)k]);
        }
        sky.swap(ns);
        ox = bestX; oy = bestY;
        return true;
    }
};

Font::Font() = default;
Font::~Font() {
    if (impl_ && impl_->face) {
        FT_Done_Face(impl_->face);
        impl_->face = nullptr;
    }
    if (dev_ && texId_) dev_->destroyTexture(texId_);
}

// 进程级字体文件缓存（性能优化）：path → 共享字体数据。
// 同一 OTF（约 16.5MB）被多档字号/多应用窗口重复加载时只读盘一次、
// 内存只驻一份。weak_ptr 语义：所有引用者析构后内存自动释放。
// 引擎单线程逐应用驱动，缓存访问无需加锁。
std::shared_ptr<const std::vector<uint8_t>> Font::loadFontFile(const char* path) {
    if (!path) return nullptr;
    static std::unordered_map<std::string, std::weak_ptr<const std::vector<uint8_t>>> cache;
    auto it = cache.find(path);
    if (it != cache.end()) {
        if (auto sp = it->second.lock()) return sp;   // 命中且仍存活：直接复用
        cache.erase(it);                              // 引用已全部释放：清悬挂项
    }
    // UTF-8 路径统一走 Assets（中文路径可用）；行为与 fopen 完全一致
    FILE* f = openFileUtf8(path, "rb");
    if (!f) return nullptr;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n <= 0) { std::fclose(f); return nullptr; }
    auto buf = std::make_shared<std::vector<uint8_t>>((size_t)n);
    size_t rd = std::fread(buf->data(), 1, buf->size(), f);
    std::fclose(f);
    if (rd != buf->size()) return nullptr;
    cache.emplace(path, buf);
    return buf;
}

bool Font::loadFromFile(const char* path, float pixelHeight) {
    ttf_ = loadFontFile(path);
    if (!ttf_) { UI_LOG_ERROR("font: cannot open %s", path); return false; }
    if (impl_ && impl_->face) { FT_Done_Face(impl_->face); impl_->face = nullptr; }   // 换文件：旧 face 作废
    pixelHeight_ = pixelHeight;
    UI_LOG_INFO("font loaded: %s (%zu bytes, %.0fpx) [FreeType]", path, ttf_->size(), pixelHeight);
    return true;
}

bool Font::reloadFile(const char* path, float pixelHeight) {
    if (!path || pixelHeight <= 0.f) return false;
    auto nt = loadFontFile(path);
    if (!nt || nt->empty()) {
        UI_LOG_ERROR("font: reload cannot open %s (keep previous)", path);
        return false;                      // 换档失败就别把旧字体拆掉
    }
    // 就地换字体：对象地址不变 —— g_uiCtx.font、各页面持有的 Font* 都继续
    // 有效（这是「F4 一键换全局字体」不悬垂的前提）。数据/度量/图集全部重来。
    if (impl_ && impl_->face) { FT_Done_Face(impl_->face); impl_->face = nullptr; }
    ttf_ = nt;
    pixelHeight_ = pixelHeight;
    baked_ = false;
    glyphs_.clear();
    bakedCps_.clear();
    failedCps_.clear();
    atlasFull_ = false;
    if (dev_ && texId_) { dev_->destroyTexture(texId_); texId_ = 0; }
    UI_LOG_INFO("font reloaded: %s (%.0fpx) [FreeType]", path, pixelHeight);
    return init(dev_);
}

bool Font::init(RenderDevice* dev) {
    if (!ttf_ || ttf_->empty()) { UI_LOG_ERROR("font: no ttf data"); return false; }
    dev_ = dev;
    bakedCps_.clear();
    failedCps_.clear();
    atlasFull_ = false;
    for (uint32_t c = 32; c < 127; ++c) bakedCps_.insert(c);
    return rebuildAtlas(dev);
}

bool Font::rebake(RenderDevice* dev, float pixelHeight) {
    if (!ttf_ || ttf_->empty() || !dev || pixelHeight <= 0.f) return false;
    if (pixelHeight == pixelHeight_) return true;   // 同字号幂等（无谓重建省 pack+上传）
    pixelHeight_ = pixelHeight;
    // 换密度后容量需求随之变化：清「放不下」标记，允许重新尝试扩容
    failedCps_.clear();
    atlasFull_ = false;
    // bakedCps_ 原样保留（含 ensureGlyphs 动态加入的中文字符）：仅换 raster 密度重新 pack，字集不丢
    return rebuildAtlas(dev);
}

bool Font::ensureInfo() {
    if (impl_ && impl_->face) return true;
    if (!ttf_ || ttf_->empty()) return false;
    FT_Library lib = ftLib();
    if (!lib) return false;
    if (!impl_) impl_ = std::make_unique<Impl>();
    if (impl_->face) { FT_Done_Face(impl_->face); impl_->face = nullptr; }
    if (FT_New_Memory_Face(lib, ttf_->data(), (FT_Long)ttf_->size(), 0, &impl_->face) != 0) {
        impl_->face = nullptr;
        UI_LOG_ERROR("font: FT_New_Memory_Face failed");
        return false;
    }
    static bool sLogged = false;   // 首次成功打一条：证明走的是 FreeType（版本来自库）
    if (!sLogged) {
        sLogged = true;
        FT_Int maj = 0, min = 0, pat = 0;
        FT_Library_Version(lib, &maj, &min, &pat);
        UI_LOG_INFO("[font] FreeType %d.%d.%d ready (face: %s, glyphs=%ld, upem=%u)",
                    (int)maj, (int)min, (int)pat, impl_->face->family_name ? impl_->face->family_name : "?",
                    (long)impl_->face->num_glyphs, (unsigned)impl_->face->units_per_EM);
    }
    return true;
}

bool Font::fontHasCp(uint32_t cp) {
    if (!ensureInfo()) return false;
    if (cp == '\n' || cp == '\r' || cp == '\t') return true;
    return FT_Get_Char_Index(impl_->face, (FT_ULong)cp) != 0;
}

// 把一批光栅结果摆进当前图集（sky：不带填充矩形）；成功返回 true
bool Font::ensureGlyphs(RenderDevice* dev, const char* utf8Text) {
    if (!dev || !utf8Text) return false;
    if (!ttf_ || ttf_->empty()) return false;
    dev_ = dev;
    if (!baked_) {
        bakedCps_.clear();
        for (uint32_t c = 32; c < 127; ++c) bakedCps_.insert(c);
    }
    // 差集收集：本帧文本中未烘焙的码点（排序保证同输入同布局，稳定复现）
    std::vector<uint32_t> newCps;
    const char* s = utf8Text;
    const char* e = s + std::char_traits<char>::length(utf8Text);
    while (s < e) {
        uint32_t cp = decodeUtf8(s, e);
        if (!cp) break;
        // 已知放不下的码点直接跳过：否则每帧都会为它触发一次全量重建
        if (failedCps_.find(cp) != failedCps_.end()) continue;
        if (bakedCps_.find(cp) == bakedCps_.end()) {
            // 字体本身没有这个字（emoji / 生僻符号）：记「放不下」，跳过。
            if (!fontHasCp(cp)) {
                // P3.5 回退链：主字库没有 → 交给回退字体当场烘焙（命中后绘制走回退纹理）
                for (Font* fb : fallbacks_) {
                    if (fb && fb->isReady() && fb->ensureOne(dev, cp)) break;
                }
                failedCps_.insert(cp);
                continue;
            }
            bakedCps_.insert(cp);
            newCps.push_back(cp);
        }
    }
    if (newCps.empty() && baked_) return true;
    // 诊断开关（字体偏差 bug 二分定位）：UI_FONT_INC=0 禁用增量烘焙，强制走全量 rebuildAtlas
    const bool incEnabled = ui::diag().fontInc;
    if (incEnabled && !newCps.empty() && baked_ && impl_ && impl_->face && atlasW_ > 0 && atlasH_ > 0) {
        // ---- 增量烘焙：skyline 分配器只摆新字形（毫秒级，旧字形 UV 不动）----
        // 逐字摆放：放不下的只丢那一个字，其余照常入册（批量全或无会一个字拖垮整段）。
        FT_Face face = impl_->face;
        setEmPx(face, pixelHeight_ * kFontEmPx);
        std::sort(newCps.begin(), newCps.end());
        std::vector<uint32_t> bad;
        size_t added = 0;
        for (uint32_t cp : newCps) {
            RasterGlyph g;
            if (!rasterGlyph(face, cp, g)) { bad.push_back(cp); continue; }
            Packed p;
            p.x0 = p.y0 = p.x1 = p.y1 = 0.f;
            p.u0 = p.v0 = p.u1 = p.v1 = 0.f;
            p.advance = g.adv;
            if (g.w > 0 && g.h > 0) {
                int ox = 0, oy = 0;
                if (!impl_->alloc(g.w + 1, g.h + 1, ox, oy)) { bad.push_back(cp); continue; }
                for (int row = 0; row < g.h; ++row) {
                    std::memcpy(&mono_[(size_t)(oy + row) * (size_t)atlasW_ + (size_t)ox],
                                &g.bmp[(size_t)row * (size_t)g.w], (size_t)g.w);
                }
                p.x0 = (float)g.left;
                p.y0 = (float)(-g.top);
                p.x1 = (float)(g.left + g.w);
                p.y1 = (float)(-g.top + g.h);
                p.u0 = (float)ox / (float)atlasW_;
                p.v0 = (float)oy / (float)atlasH_;
                p.u1 = (float)(ox + g.w) / (float)atlasW_;
                p.v1 = (float)(oy + g.h) / (float)atlasH_;
            }
            glyphs_[cp] = p;
            added++;
        }
        if (added > 0) {
            // mono → RGBA（SDF 后端转距离场，其余保持灰度）→ 纹理重建上传
            monoToRgba(dev_, mono_, atlasW_, atlasH_, rgba_);
            if (texId_) { dev_->destroyTexture(texId_); texId_ = 0; }
            texId_ = uploadAtlas(dev_, rgba_, atlasW_, atlasH_);
            UI_LOG_INFO("font atlas incremental: +%zu glyphs (total %zu, %dx%d)",
                        added, bakedCps_.size(), atlasW_, atlasH_);
        }
        if (bad.empty()) return added > 0;
        // 有字放不下 → 记失败（画 '?'），并从字集撤销；下面的全量扩容再试一次
        for (uint32_t cp : bad) { bakedCps_.erase(cp); failedCps_.insert(cp); }
        UI_LOG_WARN("font: %zu glyphs did not fit in %dx%d atlas", bad.size(), atlasW_, atlasH_);
    }
    // 丢弃本批新码点：从字集撤销（否则下帧仍算「未烘焙」）+ 记入失败集，
    // 避免同一批字反复触发全量重建（高 DPI 下每次数百 ms）
    // 已经逐字入册（glyphs_ 里查得到）的**不丢**——它们有图，丢了反而变「?」
    auto dropNewCps = [&]() {
        size_t dropped = 0;
        for (uint32_t cp : newCps) {
            if (glyphs_.find(cp) != glyphs_.end()) continue;
            bakedCps_.erase(cp);
            failedCps_.insert(cp);
            dropped++;
        }
        UI_LOG_WARN("font: %zu glyphs dropped (atlas %dx%d full, further retries suppressed)",
                    dropped, atlasW_, atlasH_);
    };
    // 容量已到上限且上次仍失败 → 直接放弃本批，不再做无意义的全量 pack
    if (atlasFull_) { dropNewCps(); return false; }
    if (!rebuildAtlas(dev)) { dropNewCps(); return false; }
    return true;
}

bool Font::rebuildAtlas(RenderDevice* dev) {
    if (!ttf_ || ttf_->empty() || bakedCps_.empty()) return false;
    if (!ensureInfo()) return false;
    FT_Face face = impl_->face;
    // 字号按 em 归一（见 kFontEmPx 注释）：1em = pixelHeight_ × 0.69 像素。
    // 任何字体换算后观感大小一致，不会因为垂直度量差异变成巨无霸。
    const float emPx = pixelHeight_ * kFontEmPx;
    setEmPx(face, emPx);
    const float upem = (float)(face->units_per_EM > 0 ? face->units_per_EM : 1000);
    const float sc = emPx / upem;
    const float asc = (float)face->ascender * sc;
    const float desc = (float)face->descender * sc;
    const float hgt = (float)face->height * sc;
    packSize_ = emPx;   // 兼容字段：虚拟 em 字号（px）
    // 行度量按 em 夹取：异常度量（ascent 远超 1em / lineGap 巨大）不许把行高撑爆。
    ascent_  = std::min(asc,  emPx * 0.92f);
    descent_ = std::max(desc, -emPx * 0.28f);
    lineGap_ = std::max(0.0f, std::min(hgt - (asc - desc), emPx * 0.25f));

    // 只光栅化字体真的有的码点：缺字先记 failedCps_（绘制时退化成 '?'）
    std::vector<int> cps;
    cps.reserve(bakedCps_.size());
    for (uint32_t cp : bakedCps_) {
        if (fontHasCp(cp)) cps.push_back((int)cp);
        else failedCps_.insert(cp);
    }
    std::sort(cps.begin(), cps.end());
    if (cps.empty()) return false;

    // 一次性光栅化（扩容重试只重摆矩形、不重新光栅化）
    std::vector<RasterGlyph> rasters;
    rasters.reserve(cps.size());
    for (int cp : cps) {
        RasterGlyph g;
        if (!rasterGlyph(face, (uint32_t)cp, g)) { failedCps_.insert((uint32_t)cp); continue; }
        rasters.push_back(std::move(g));
    }
    if (rasters.empty()) return false;
    // 高字先摆：skyline 装箱更省（同高按码点序，保证确定性）
    std::sort(rasters.begin(), rasters.end(), [](const RasterGlyph& a, const RasterGlyph& b) {
        if (a.h != b.h) return a.h > b.h;
        return a.cp < b.cp;
    });

    int atlasW = atlasW_, atlasH = atlasH_;
    if (atlasW < 1024) atlasW = 1024;
    if (atlasH < 1024) atlasH = 1024;

    bool ok = false;
    while (atlasW <= 4096 && atlasH <= 4096) {
        mono_.assign((size_t)atlasW * (size_t)atlasH, 0);
        impl_->reset(atlasW, atlasH);
        glyphs_.clear();
        ok = true;
        for (const RasterGlyph& g : rasters) {
            Packed p;
            p.x0 = p.y0 = p.x1 = p.y1 = 0.f;
            p.u0 = p.v0 = p.u1 = p.v1 = 0.f;
            p.advance = g.adv;
            if (g.w > 0 && g.h > 0) {
                int ox = 0, oy = 0;
                if (!impl_->alloc(g.w + 1, g.h + 1, ox, oy)) { ok = false; break; }
                for (int row = 0; row < g.h; ++row) {
                    std::memcpy(&mono_[(size_t)(oy + row) * (size_t)atlasW + (size_t)ox],
                                &g.bmp[(size_t)row * (size_t)g.w], (size_t)g.w);
                }
                p.x0 = (float)g.left;
                p.y0 = (float)(-g.top);
                p.x1 = (float)(g.left + g.w);
                p.y1 = (float)(-g.top + g.h);
                p.u0 = (float)ox / (float)atlasW;
                p.v0 = (float)oy / (float)atlasH;
                p.u1 = (float)(ox + g.w) / (float)atlasW;
                p.v1 = (float)(oy + g.h) / (float)atlasH;
            }
            glyphs_[g.cp] = p;
        }
        if (ok) {
            // mono → RGBA（SDF 后端转距离场，其余保持灰度）→ 纹理重建上传
            monoToRgba(dev_, mono_, atlasW, atlasH, rgba_);
            if (texId_) { dev_->destroyTexture(texId_); texId_ = 0; }
            texId_ = uploadAtlas(dev_, rgba_, atlasW, atlasH);
            atlasW_ = atlasW; atlasH_ = atlasH;
            break;
        }
        atlasW *= 2; atlasH *= 2;
    }

    if (!ok) {
        // 到最大尺寸仍放不下：标记「图集已满」，后续新字形不再尝试扩容
        atlasFull_ = true;
        UI_LOG_ERROR("font: atlas too small even at %dx%d for %zu glyphs (growth disabled)",
                     atlasW, atlasH, rasters.size());
        return false;
    }

    atlasFull_ = false;
    baked_ = true;
    UI_LOG_INFO("font atlas rebuilt: %zu glyphs, %dx%d, tex=%u [FreeType]",
                glyphs_.size(), atlasW_, atlasH_, texId_);
    return true;
}

bool Font::ensureOne(RenderDevice* dev, uint32_t codepoint) {
    if (!dev || !ttf_ || ttf_->empty()) return false;
    if (glyphs_.find(codepoint) != glyphs_.end()) return true;
    dev_ = dev;
    if (!baked_) {
        bakedCps_.clear();
        for (uint32_t c = 32; c < 127; ++c) bakedCps_.insert(c);
        if (!rebuildAtlas(dev)) return false;
    }
    if (!fontHasCp(codepoint)) {
        // P3.5 回退链：主字库没有 → 尝试回退字体（命中返回 true，由调用方切回退纹理绘制）
        for (Font* fb : fallbacks_) {
            if (fb && fb->isReady() && fb->ensureOne(dev, codepoint)) return true;
        }
        failedCps_.insert(codepoint);
        return false;
    }
    failedCps_.erase(codepoint);              // 也许上次是偶发失败，这次再试
    bakedCps_.insert(codepoint);

    if (impl_ && impl_->face && baked_ && atlasW_ > 0 && atlasH_ > 0) {
        FT_Face face = impl_->face;
        setEmPx(face, pixelHeight_ * kFontEmPx);
        RasterGlyph g;
        if (rasterGlyph(face, codepoint, g)) {
            Packed p;
            p.x0 = p.y0 = p.x1 = p.y1 = 0.f;
            p.u0 = p.v0 = p.u1 = p.v1 = 0.f;
            p.advance = g.adv;
            bool placed = true;
            if (g.w > 0 && g.h > 0) {
                int ox = 0, oy = 0;
                placed = impl_->alloc(g.w + 1, g.h + 1, ox, oy);
                if (placed) {
                    for (int row = 0; row < g.h; ++row) {
                        std::memcpy(&mono_[(size_t)(oy + row) * (size_t)atlasW_ + (size_t)ox],
                                    &g.bmp[(size_t)row * (size_t)g.w], (size_t)g.w);
                    }
                    p.x0 = (float)g.left;
                    p.y0 = (float)(-g.top);
                    p.x1 = (float)(g.left + g.w);
                    p.y1 = (float)(-g.top + g.h);
                    p.u0 = (float)ox / (float)atlasW_;
                    p.v0 = (float)oy / (float)atlasH_;
                    p.u1 = (float)(ox + g.w) / (float)atlasW_;
                    p.v1 = (float)(oy + g.h) / (float)atlasH_;
                }
            }
            if (placed) {
                glyphs_[codepoint] = p;
                monoToRgba(dev_, mono_, atlasW_, atlasH_, rgba_);
                if (texId_) { dev_->destroyTexture(texId_); texId_ = 0; }
                texId_ = uploadAtlas(dev_, rgba_, atlasW_, atlasH_);
                UI_LOG_INFO("font: healed single glyph U+%04X", codepoint);
                return true;
            }
        }
    }
    // 图集满 → 全量扩容（至多一次），成功就一定有这个字
    if (atlasFull_) { failedCps_.insert(codepoint); return false; }
    if (!rebuildAtlas(dev)) { failedCps_.insert(codepoint); return false; }
    return glyphs_.find(codepoint) != glyphs_.end();
}

bool Font::getQuad(uint32_t codepoint, GlyphQuad& out) const {
    auto it = glyphs_.find(codepoint);
    if (it == glyphs_.end()) it = glyphs_.find(0x3F);
    if (it == glyphs_.end()) return false;
    const Packed& p = it->second;
    out.x0 = p.x0; out.y0 = p.y0; out.x1 = p.x1; out.y1 = p.y1;
    out.u0 = p.u0; out.v0 = p.v0; out.u1 = p.u1; out.v1 = p.v1;
    out.advance = p.advance;
    return true;
}

bool Font::hasAllGlyphs(const char* utf8Text) const {
    if (!utf8Text || !baked_) return false;
    const char* s = utf8Text;
    const char* e = s + std::char_traits<char>::length(utf8Text);
    while (s < e) {
        uint32_t cp = decodeUtf8(s, e);
        if (!cp) break;
        if (glyphs_.find(cp) == glyphs_.end()) return false;
    }
    return true;
}

float Font::measureText(const char* utf8) const {
    if (!utf8) return 0.f;
    const char* s = utf8;
    const char* e = utf8 + std::char_traits<char>::length(utf8);
    float w = 0.f;
    while (s < e) {
        uint32_t cp = decodeUtf8(s, e);
        if (!cp) break;
        GlyphQuad q;
        bool ok = lookupGlyph(cp, q);
        if (!ok) {
            for (Font* fb : fallbacks_) {
                if (fb && fb->isReady() && fb->lookupGlyph(cp, q)) { ok = true; break; }
            }
        }
        if (ok) w += q.advance;                       // 回退字形用回退字体的 advance（宽度对齐渲染）
        else if (getQuad(cp, q)) w += q.advance;      // 最终兜底 '?'
    }
    return w * renderScale_;
}

// ---- P3.5 字体回退链 ----
void Font::addFallback(Font* f) {
    if (!f || f == this) return;
    for (Font* e : fallbacks_) if (e == f) return;
    fallbacks_.push_back(f);
}

bool Font::lookupGlyph(uint32_t codepoint, GlyphQuad& out) const {
    auto it = glyphs_.find(codepoint);
    if (it == glyphs_.end()) return false;
    const Packed& p = it->second;
    out.x0 = p.x0; out.y0 = p.y0; out.x1 = p.x1; out.y1 = p.y1;
    out.u0 = p.u0; out.v0 = p.v0; out.u1 = p.u1; out.v1 = p.v1;
    out.advance = p.advance;
    return true;
}

Font* Font::fallbackForGlyph(uint32_t codepoint, GlyphQuad& out) {
    for (Font* fb : fallbacks_) {
        if (!fb || !fb->isReady()) continue;
        GlyphQuad q;
        if (!fb->lookupGlyph(codepoint, q)) continue;
        out = q;
        if (fbLogged_.insert(codepoint).second) {
            UI_LOG_INFO("[font] fallback hit cp=U+%04X -> fallbackFont(tex=%u px=%.0f)",
                        codepoint, fb->textureId(), fb->pixelHeight());
        }
        return fb;
    }
    return nullptr;
}

} // namespace ui