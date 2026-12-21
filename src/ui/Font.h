#pragma once
#include "../render/RenderDevice.h"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ui {

struct GlyphQuad {
    float x0, y0, x1, y1;   // vertex offsets relative to pen (y down, screen space)
    float u0, v0, u1, v1;   // atlas UV
    float advance;          // horizontal advance after this glyph
};

// Loads an external TTF/OTT file and bakes a glyph atlas. Supports dynamic
// on-demand baking: call ensureGlyphs() with any UTF-8 text and missing
// codepoints are added to the atlas automatically (re-packed + re-uploaded).
class Font {
public:
    Font();
    ~Font();
    // pc_ 含内部自引用指针（nodes→堆、pixels→mono_.data()），拷贝/移动
    // 必然悬垂——Font 一律经 unique_ptr 持有（AppWindow 现行用法）
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    bool loadFromFile(const char* path, float pixelHeight);

    // 就地换字体文件（同名同址、对象指针不变）：数据/度量/图集全部重建。
    // 全局换字体走这里 —— 页面/上下文里缓存的 Font* 地址不失效，
    // 不像换 unique_ptr 那样把 g_uiCtx.font 变成悬垂指针。
    bool reloadFile(const char* path, float pixelHeight);


    // Initial bake: ASCII 32..126 only. Call once after load.
    bool init(RenderDevice* dev);

    // Re-bake the atlas at a new pixel height (same baked codepoint set —
    // glyphs added via ensureGlyphs are kept). ttf data stays in memory so
    // this is a pure repack+reupload. Use when the window/logic size changes
    // so glyphs are re-rasterized at the new density instead of being
    // vertex-stretched (blurry) by drawText scale.
    bool rebake(RenderDevice* dev, float pixelHeight);

    // Ensures all codepoints in utf8Text are in the atlas. If new characters
    // are found, the atlas is re-packed and re-uploaded. Safe to call every
    // frame (no-op when nothing new).
    bool ensureGlyphs(RenderDevice* dev, const char* utf8Text);

    bool   isReady()    const { return baked_ && texId_ != 0; }
    float  pixelHeight() const { return pixelHeight_; }
    float  ascent()     const { return ascent_; }
    float  lineHeight() const { return ascent_ - descent_ + lineGap_; }

    float  scaledLineHeight() const { return (ascent_ - descent_ + lineGap_) * renderScale_; }

    uint32_t textureId() const { return texId_; }

    bool getQuad(uint32_t codepoint, GlyphQuad& out) const;
    float measureText(const char* utf8) const;
    bool hasAllGlyphs(const char* utf8Text) const;

    // 单字兜底：绘制时发现某码点不在册 → 当场补烘一个（失败才记「?」）。
    // 任何一次增量/批量漏掉的字，下一帧都会被补回来，不再长期显示问号。
    bool   ensureOne(RenderDevice* dev, uint32_t codepoint);
    bool   hasGlyph(uint32_t codepoint) const { return glyphs_.find(codepoint) != glyphs_.end(); }
    size_t glyphCount() const { return glyphs_.size(); }

    void setRenderScale(float s) { renderScale_ = s; }
    float renderScale() const { return renderScale_; }

    // ---- P3.5 字体回退链 ----
    // 主字体缺字形 → 依次查回退字体（Font* 生命周期由宿主 AppWindow 保证长于主字体）。
    void addFallback(Font* f);                     // 追加到链尾（去重、跳过自身）
    void clearFallbacks() { fallbacks_.clear(); }
    const std::vector<Font*>& fallbacks() const { return fallbacks_; }
    // 直接查册：只查本字体的 glyphs_（不回落 '?'、不查回退链）——链解析由调用方逐级查
    bool lookupGlyph(uint32_t codepoint, GlyphQuad& out) const;
    // 在回退链里找该码点字形；命中返回归属字体并写 out（每个码点首次命中打一条 [font] fallback hit）
    Font* fallbackForGlyph(uint32_t codepoint, GlyphQuad& out);

private:
    bool rebuildAtlas(RenderDevice* dev);

    // 字体自带的字库信息（stbtt）：用来在 pack 之前先判断某个码点
    // **这只字体到底有没有**。没有的字形直接记 failedCps_（画 '?'），
    // 绝不塞进 pack —— 一个缺字会让整批 pack 失败，进而整段文字全变 '?'。
    bool  ensureInfo();
    bool  fontHasCp(uint32_t cp);

    // 字体文件数据进程级共享（性能优化）：同一 OTF（约 16.5MB）被多档
    // 字体/多应用窗口重复加载时只读盘一次、内存只驻一份——旧实现每档
    // 字体独立拷贝 ttf_，3 档 × N 应用 = 数百 MB 冗余。
    // 引擎单线程逐应用驱动，缓存访问无需加锁。
    static std::shared_ptr<const std::vector<uint8_t>> loadFontFile(const char* path);

    std::shared_ptr<const std::vector<uint8_t>> ttf_;  // 共享字体数据（rebake 只读）
    // ---- P0-A 换成熟生态：字体光栅 stb_truetype → FreeType 2.13.3 ----
    // 实现细节全收进 Impl（FreeType face + 图集 skyline 分配器，定义在 Font.cpp）；
    // 对外 API 与行为（em 归一度量 / 动态增量烘焙 / 图集扩容 / 回退链）不变。
    struct Impl;
    std::unique_ptr<Impl> impl_;
    float pixelHeight_ = 24.f;
    float packSize_ = 0.f;    // em 归一后的虚拟字号（pack/度量共用；rebuildAtlas 里算）
    float ascent_ = 0.f, descent_ = 0.f, lineGap_ = 0.f;
    int   atlasW_ = 2048, atlasH_ = 2048;
    uint32_t texId_ = 0;
    // 裸指针约定：设备必须活得比 Font 久（析构时 destroyTexture 依赖
    // 设备存活且 GL 上下文 current——由宿主 AppWindow 显式析构序保证：
    // 字体先于设备释放）
    RenderDevice* dev_ = nullptr;
    bool baked_ = false;

    struct Packed { float x0,y0,x1,y1,u0,v0,u1,v1,advance; };
    std::unordered_map<uint32_t, Packed> glyphs_;
    std::unordered_set<uint32_t> bakedCps_;   // O(1) 查找（每帧 ensureGlyphs 热路径）
    float renderScale_ = 1.0f;

    // ---- 图集增量烘焙 ----
    // 图集单声道像素在 Impl 的 skyline 分配器管理下增量摆放：
    // 新字形只光栅化并放到已有空地（毫秒级）；全量 repack 仅留给
    // init/rebake（换像素密度）/图集满扩容。旧字形 UV 不动。
    // ---- 图集满保护（防每帧全量重建）----
    // 症状：高 DPI / 大分辨率下字集扩到 4096² 后仍有字形放不下，旧逻辑每帧
    // 走一次全量 rebuildAtlas（16M 像素 pack + RGBA 转换）→ 每帧数百 ms 尖峰。
    // 策略：放不下的码点进 failedCps_（不再触发重建、日志只报一次）；全量
    // 重建在最大尺寸失败后置 atlasFull_，后续新字形直接丢弃，不再尝试扩容。
    std::unordered_set<uint32_t> failedCps_;   // 图集满时被丢弃的码点
    bool atlasFull_ = false;                   // 4096² 仍放不下 → 停止扩容尝试
    std::vector<uint8_t> mono_;           // 图集单声道像素（Impl 的 skyline 在此摆放）
    std::vector<uint8_t> rgba_;           // 上传缓冲（mono→RGBA，复用不重分配）
    // ---- P3.5 末尾追加：字体回退链 ----
    std::vector<Font*> fallbacks_;          // 回退字体链（主字体缺字形时按序查）
    std::unordered_set<uint32_t> fbLogged_; // [font] fallback hit 日志去重（每码点一条）
};

} // namespace ui