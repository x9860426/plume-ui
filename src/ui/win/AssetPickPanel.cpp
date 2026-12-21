// 素材选择面板（实现）—— 布局页右中【图片】/【按钮】按一下拉出，不是窗
//
// 版面（自上而下）：标题 → 顶部标签（算法 / 图标 / 标签 / 按钮 / 底板，灰色包裹一行 5 枚）→ 缩略图网格 + 右侧分类列
// 数据：扫 assets/images 下所有 png，按第一层子目录归类（library / icons / ui / dev / 根）
#include "AssetPickPanel.h"
#include "RegionSystem.h"
#include "ImageSystem.h"
#include "WinControls.h"
#include "WindowInstance.h"
#include "UiContext.h"
#include "../../core/Assets.h"
#include "../../platform/iface/IFileSystem.hpp"   // 目录枚举唯一入口（listDir）
#include "../Theme.h"
#include "../Element.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {

namespace assetpick {

// ====== 版式（逻辑像素，画的时候统一 ×scale；改版式只动这一组） ======
constexpr float kPanelMinW  = 384.0f;   // 最窄与层级面板一致
constexpr float kHeadH      = 32.0f;    // 头部（标题）
constexpr float kPadX       = 12.0f;    // 左右内边距
constexpr float kRadius     = 10.0f;    // 面板圆角
constexpr float kEdgeHit    = 8.0f;     // 左边缘拖拽命中宽
constexpr float kGripW      = 3.0f;     // 握把小竖条
constexpr float kGripH      = 44.0f;
constexpr float kTabH       = 30.0f;    // 顶部标签行高
constexpr float kTabGap     = 4.0f;     // 标签之间的缝（一行 5 枚，最小宽也要排得下）
constexpr float kSectionGap = 12.0f;    // 段与段之间的呼吸位（标题/标签/矢量入口/网格互不贴脸）
constexpr float kTabPad     = 3.0f;     // 标签外面那层灰色包裹的内边距
constexpr float kCatW       = 84.0f;    // 右侧分类列宽
constexpr float kCatH       = 40.0f;    // 分类钮高
constexpr float kCatGap     = 6.0f;
constexpr int   kCols       = 5;        // 缩略图一行五枚（用户口径「一行排列5个（目前最小宽）」）
constexpr float kTileGap    = 8.0f;
constexpr float kGridPad    = 4.0f;     // 灰色包裹与格子之间的内边距
constexpr float kTileInset  = 5.0f;     // 图与格子边距
constexpr float kTextPx     = 13.0f;    // 标签/分类字号（逻辑像素，禁止再乘 scale）
constexpr float kTitleA     = 0.96f;
constexpr float kTextA      = 0.90f;
constexpr float kMutedA     = 0.50f;
constexpr float kTileBgA    = 0.30f;    // 缩略图格子底
constexpr float kRowSelR    = 7.0f;
constexpr float kTabOnA     = 0.22f;    // 选中标签的底
constexpr float kCatOnA     = 0.85f;    // 选中分类钮（实心）
constexpr float kBarThick   = 0.01f;    // 无滑动条（滚动/裁剪仍全交系统）
constexpr float kFlingK     = 60.0f;
constexpr float kFlingDecay = 6.0f;
constexpr float kFlingMin   = 8.0f;
constexpr float kDragSlop   = 4.0f;
constexpr const char* kRegionId = "asset_pick";
constexpr int   kNoHoverIdx = -999;   // 「没有悬停」的哨兵（负数下标已被矢量选项占用）

// ====== 目录即配置（用户口径「分类不需要硬编码，什么文件夹，我新建文件夹他识别的到」） ======
// assets/images 下：第一层目录 = 顶部标签（算法 / 图标 / 标签 / 按钮 / 底板…），
// 第二层目录 = 右侧分类。新增/改名文件夹不用改代码，展开面板时扫盘自动出项。
constexpr const char* kRoot = "assets/images";
constexpr const char* kLooseCat = "本层";   // 标签目录里直接摊着的 png 归到这一分类
constexpr const char* kSrcFile = "源.txt";  // 跨目录取图：文件夹里只放这个文本，内容写别的目录（如 engine/icons）

// 标签名去掉开头的排序号：文件夹可以叫「1图标」「2-按钮」，显示只取「图标」「按钮」。
// 排序就靠这个数字前缀（不改代码、按名字自动排），没前缀就按名字排。
inline std::string stripIndexPrefix(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
    while (i < s.size() && (s[i] == '-' || s[i] == '_' || s[i] == ' ' || s[i] == '.')) i++;
    return (i > 0 && i < s.size()) ? s.substr(i) : s;
}

// 读「源.txt」第一行非空内容（相对 exe 资源根的目录）。
// 必须走 readFileUtf8（_wfopen 宽字符）：路径里有中文，std::fopen 走 ANSI 会打不开。
inline bool readSrcFile(const std::string& tabDir, std::string& out) {
    const std::string f = tabDir + "/" + kSrcFile;
    std::string raw;
    if (!readFileUtf8(f.c_str(), raw)) return false;
    out = raw;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ' || out.back() == '\t'))
        out.pop_back();
    const size_t lead = out.find_first_not_of(" \t");
    if (lead == std::string::npos) { out.clear(); return false; }
    out = out.substr(lead);
    return !out.empty();
}

// ====== 扫盘（唯一实现：素材面板与图标窗共用）======
// 枚举一律走 IFileSystem::listDir（与文件管理页同一套），业务不再开 std::filesystem 遍历：
// 那套在 Windows 上按 ANSI 解释窄字符串，中文目录（1图标）会扫空/漏项。
static std::string baseNameOf(const std::string& p) {
    const size_t k = p.find_last_of("/\\");
    return (k == std::string::npos) ? p : p.substr(k + 1);
}
static void childDirsOf(plat::IFileSystem* fs, const std::string& dir,
                        std::vector<std::string>& out) {
    std::vector<plat::FsEntry> es;
    if (!fs || !fs->listDir(dir, es)) return;
    for (const plat::FsEntry& e : es)
        if (e.dir) out.push_back(dir + "/" + e.name);
}
static bool dirHasPng(plat::IFileSystem* fs, const std::string& dir) {
    std::vector<plat::FsEntry> es;
    if (!fs || !fs->listDir(dir, es)) return false;
    for (const plat::FsEntry& e : es) {
        if (e.dir || e.name.size() <= 4) continue;
        std::string ext = e.name.substr(e.name.size() - 4);
        for (char& ch : ext) ch = (char)std::tolower((unsigned char)ch);
        if (ext == ".png") return true;
    }
    return false;
}

std::string toRelAssets(const std::string& fullAbs) {
    const std::string rootAll = assetsRoot();
    std::string rel = fullAbs;
    if (rel.size() > rootAll.size() + 1 && rel.compare(0, rootAll.size(), rootAll) == 0)
        rel = rel.substr(rootAll.size() + 1);
    return rel;
}

void scanRoot(const std::string& rootAbs,
              std::vector<std::string>& paths, std::vector<std::string>& names,
              std::vector<int>& cats, std::vector<std::string>& catLabels) {
    paths.clear(); names.clear(); cats.clear(); catLabels.clear();
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return;

    // 第一层子目录 = 分类（listDir：目录在前、同类按名升序 → 天然稳定顺序）
    std::vector<std::string> subdirs;
    childDirsOf(fs, rootAbs, subdirs);
    std::sort(subdirs.begin(), subdirs.end(),
              [](const std::string& a, const std::string& b) {
                  return baseNameOf(a) < baseNameOf(b);
              });
    for (const std::string& d : subdirs) catLabels.push_back(baseNameOf(d));

    // 根目录里直接摊着的 png → 「本层」分类（有才建，没就省一枚钮）
    int looseCat = -1;
    if (dirHasPng(fs, rootAbs)) {
        looseCat = (int)catLabels.size();
        catLabels.push_back(kLooseCat);
    }
    if (catLabels.empty()) return;               // 空根 = 不生成标签（不留「点开一片空白」）

    // 递归收图（core/Assets 的 helper，内部只走 listDir）：
    // 相对 root 的第一段 = 分类名；只剩文件名 = 本层散图
    std::vector<std::string> files;
    listFilesRecursive(rootAbs, ".png", files);
    for (const std::string& full : files) {
        std::string rel = full;
        if (rel.size() > rootAbs.size() + 1 && rel.compare(0, rootAbs.size(), rootAbs) == 0)
            rel = rel.substr(rootAbs.size() + 1);
        const size_t slash = rel.find('/');
        int catIdx = -1;
        if (slash == std::string::npos) {
            catIdx = looseCat;
        } else {
            const std::string seg = rel.substr(0, slash);
            for (int i = 0; i < (int)catLabels.size(); i++)
                if (catLabels[(size_t)i] == seg) { catIdx = i; break; }
        }
        if (catIdx < 0) continue;
        paths.push_back(toRelAssets(full));
        names.push_back(baseNameOf(full));
        cats.push_back(catIdx);
    }
}

// 素材面板：标签 = assets/images 的第一层目录（算法 / 图标 / 标签 / 按钮 / 底板…），
// 分类 = 标签目录的第二层。每个标签目录的实际扫描走 scanRoot（与图标窗同一份）。
void resetList(State& st) {
    st.paths.clear();
    st.names.clear();
    st.cats.clear();
    st.fileTabs.clear();
    st.tabLabels.clear();
    st.tabCats.clear();
    st.inited = true;

    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return;

    const std::string rootAll  = assetsRoot();          // exe 目录（与工作目录无关）
    const std::string rootTabs = rootAll + "/" + kRoot;

    std::vector<std::string> tabs;
    childDirsOf(fs, rootTabs, tabs);
    std::sort(tabs.begin(), tabs.end(),
              [](const std::string& a, const std::string& b) {
                  return baseNameOf(a) < baseNameOf(b);
              });

    for (const std::string& tabDir : tabs) {
        // 取图根目录默认就是标签文件夹；若它只是个「跳板」（只有 源.txt），改从那儿扫
        std::string root = tabDir;
        std::vector<std::string> subdirs;
        childDirsOf(fs, tabDir, subdirs);
        if (subdirs.empty() && !dirHasPng(fs, tabDir)) {
            std::string rel;
            if (readSrcFile(tabDir, rel)) {
                const std::string alt = rootAll + "/" + rel;
                if (fs->exists(alt)) root = alt;
            }
        }
        std::vector<std::string> p, n;
        std::vector<int> c;
        std::vector<std::string> labs;
        scanRoot(root, p, n, c, labs);
        if (labs.empty()) continue;                  // 空目录 = 不生成标签

        const int tabIdx = (int)st.tabLabels.size();
        st.tabLabels.push_back(stripIndexPrefix(baseNameOf(tabDir)));
        st.tabCats.push_back(labs);
        for (size_t i = 0; i < p.size(); i++) {
            st.paths.push_back(p[i]);
            st.names.push_back(n[i]);
            st.fileTabs.push_back(tabIdx);
            st.cats.push_back(c[i]);
        }
    }

    st.sel = -1;
    st.hoverIdx = kNoHoverIdx;
    st.tab = 0;
    st.cat = 0;
}

// ====== 几何 ======
inline float panelWidthPx(const Rect& pageRect, const State& st) {
    const float s = g_uiCtx.scale;
    const float pad = kPadX * s;
    const float maxW = std::max(kPanelMinW * s, pageRect.size.x - pad);
    return std::min(std::max(st.wLogical * s, kPanelMinW * s), maxW);
}
Rect dropRect(const Rect& pageRect, const State& st) {
    const float s = g_uiCtx.scale;
    const float pad = kPadX * s;
    const float w = panelWidthPx(pageRect, st);
    const float top = pageRect.pos.y + pad;
    const float h = std::max(1.0f, pageRect.pos.y + pageRect.size.y - top);
    float x = pageRect.pos.x + pageRect.size.x - w;
    x = std::max(pageRect.pos.x + pad, x);
    return Rect(Vec2(x, top), Vec2(std::min(w, pageRect.pos.x + pageRect.size.x - x), h));
}
bool panelCovers(const Rect& pageRect, const State& st, const Vec2& m) {
    if (!st.open) return false;
    const float s = g_uiCtx.scale;
    const Rect p = dropRect(pageRect, st);
    const Rect hit(Vec2(p.pos.x - kEdgeHit * s, p.pos.y), Vec2(p.size.x + kEdgeHit * s, p.size.y));
    return hit.contains(m);
}
inline Rect edgeHitRect(const Rect& panel) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(panel.pos.x - kEdgeHit * 0.5f * s, panel.pos.y), Vec2(kEdgeHit * s, panel.size.y));
}
inline Rect tabRect(const Rect& row, int i, int count) {
    const float s = g_uiCtx.scale;
    const float pad = kTabPad * s;
    const float gap = kTabGap * s;
    const float innerW = std::max(1.0f, row.size.x - pad * 2.0f);
    const int n = (count > 0) ? count : 1;
    const float w = (innerW - (float)(n - 1) * gap) / (float)n;
    return Rect(Vec2(row.pos.x + pad + (float)i * (w + gap), row.pos.y + pad),
                Vec2(std::max(1.0f, w), std::max(1.0f, row.size.y - pad * 2.0f)));
}
inline Rect catRect(const Rect& catCol, int i) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(catCol.pos.x, catCol.pos.y + (float)i * (kCatH + kCatGap) * s),
                Vec2(catCol.size.x, kCatH * s));
}

// ====== 版式单源（MD §4「布局单源化」）======
// 面板的段（自上而下）：头部标题 → [顶部标签行] → 主体（网格 | 分类列）。
// render / click / hover 一律读这一份，禁止三处各算一遍。
// 段间距规则：**谁不画那个段，它的缝也不留** —— 上一版矢量面板顶部「多空一层」的根因
// 就是 body 顶按「有标签行」的公式写死（kHeadH + kSectionGap），标签行没画、缝却还在。
struct PickLayout {
    Rect panel, head, tabRow, body, grid, gridInner, catCol;
    bool hasTabs = false;          // 只有元件面板（vecOnly=false）才有标签行 + 分类列
};

inline PickLayout layoutOf(const Rect& pageRect, const State& st) {
    const float s = g_uiCtx.scale;
    PickLayout p;
    p.panel = dropRect(pageRect, st);
    p.head  = Rect(Vec2(p.panel.pos.x, p.panel.pos.y), Vec2(p.panel.size.x, kHeadH * s));

    float top = p.head.pos.y + p.head.size.y;      // 头部下沿
    if (st.vecOnly) {
        p.tabRow = Rect(Vec2(p.panel.pos.x, top), Vec2(0.0f, 0.0f));
        top += kSectionGap * 0.5f * s;             // 没有标签行：只留半缝
    } else {
        p.hasTabs = true;
        p.tabRow = Rect(Vec2(p.panel.pos.x + kPadX * s, top + kSectionGap * 0.5f * s),
                        Vec2(std::max(1.0f, p.panel.size.x - 2.0f * kPadX * s), kTabH * s));
        top = p.tabRow.pos.y + p.tabRow.size.y + kSectionGap * 0.5f * s;
    }

    const float bottom = p.panel.pos.y + p.panel.size.y - kPadX * s;
    p.body = Rect(Vec2(p.panel.pos.x + kPadX * s, top),
                  Vec2(std::max(1.0f, p.panel.size.x - 2.0f * kPadX * s),
                       std::max(1.0f, bottom - top)));
    // 矢量图面板没有分类列：整片宽度都给格子
    const float gridW = std::max(1.0f, p.body.size.x - (st.vecOnly ? 0.0f : (kCatW * s + kTileGap * s)));
    p.grid = Rect(p.body.pos, Vec2(gridW, p.body.size.y));
    // 灰色包裹里面真正滚的那片（用户口径「这些信息的ui灰色包裹着」）
    const float gp = kGridPad * s;
    p.gridInner = Rect(Vec2(p.grid.pos.x + gp, p.grid.pos.y + gp),
                       Vec2(std::max(1.0f, p.grid.size.x - gp * 2.0f),
                            std::max(1.0f, p.grid.size.y - gp * 2.0f)));
    p.catCol = Rect(Vec2(p.body.pos.x + p.body.size.x - kCatW * s, p.body.pos.y),
                    Vec2(kCatW * s, p.body.size.y));
    return p;
}
// 格子边长：按「可用宽」算 —— 系统会给滚动条预留一条，`RegionHandle::contentW` 才是真能用的宽
inline float tileSideOf(float usableW) {
    const float s = g_uiCtx.scale;
    const float gap = kTileGap * s;
    return std::max(1.0f, (usableW - (float)(kCols - 1) * gap) / (float)kCols);
}
inline Rect tileRectOf(const Rect& base, float usableW, int row, int col, float scrollY) {
    const float s = g_uiCtx.scale;
    const float side = tileSideOf(usableW);
    const float gap = kTileGap * s;
    return Rect(Vec2(base.pos.x + (float)col * (side + gap),
                     base.pos.y + (float)row * (side + gap) - scrollY),
                Vec2(side, side));
}

// ====== 当前「标签 + 分类」下可见的条目（全局下标） ======
// 矢量选项只在【矢量图】那枚钮打开的专用面板里出现（vecOnly）。
// 元件面板里不再有「算法」标签 / 矢量选项（用户口径 2026-11-26
// 「那元件的矢量图，也就是算法应该删掉啊」）——两个入口各管各的。
inline bool vecOptionsVisible(const State& st) {
    return st.vecOnly;
}

inline void buildView(const State& st, std::vector<int>& out) {
    out.clear();
    // 矢量图形是独立类型（负数 = 合成项，-1..-4），只在【矢量图】专用面板里出现：
    // 点了直接落一块矢量元素，不挑文件。元件面板（vecOnly=false）一格都不放。
    if (vecOptionsVisible(st)) {
        out.push_back(-1);   // 矢量方形
        out.push_back(-2);   // 矢量圆
        out.push_back(-3);   // 矢量三角
        out.push_back(-4);   // 矢量多边形
        out.push_back(-5);   // 矢量菱形（2026-12-05）
        out.push_back(-6);   // 矢量五角星
        out.push_back(-7);   // 矢量箭头
        out.push_back(-8);   // 矢量胶囊（左右半圆 + 中间方形，2026-12-06）
    }
    for (int i = 0; i < (int)st.paths.size(); i++) {
        if (st.vecOnly) break;                 // 矢量图面板不混图片（用户口径 2026-11-26「拆开来单独选项」）
        if (st.fileTabs[(size_t)i] != st.tab) continue;
        if (st.cats[(size_t)i] != st.cat) continue;
        out.push_back(i);
    }
}

// 前 n 个是负数合成项（矢量区）
inline int vecCountOf(const std::vector<int>& view) {
    int n = 0;
    while (n < (int)view.size() && view[(size_t)n] < 0) n++;
    return n;
}

// 「第 i 项在第几行第几列」的唯一算法。
// 有矢量区（vecOnly 面板）时它占第 0 行、图片从第 1 行起；没有矢量区（元件面板）时图片就从第 0 行起。
// 基准行必须由 vecN 推导 —— 上一版把「图片从第 1 行起」写死，元件面板里第 0 行整行空着（用户口径「这么大间隔」）。
inline int tileBaseRow(int vecN) {
    return (vecN > 0) ? (vecN + kCols - 1) / kCols : 0;   // 矢量区占满整行（7 项 = 两行）
}
inline void tileRowCol(int i, int vecN, int& row, int& col) {
    if (vecN > 0 && i < vecN) { row = i / kCols; col = i % kCols; return; }   // 矢量区
    const int seq = i - vecN;
    row = tileBaseRow(vecN) + seq / kCols;
    col = seq % kCols;
}

// 反算：点到的 (row,col) 是第几项（-1 = 空位/越界）
inline int tileIndexOf(int row, int col, int vecN, int total) {
    if (vecN > 0 && row < tileBaseRow(vecN)) {                            // 矢量区
        const int i2 = row * kCols + col;
        return (i2 < vecN) ? i2 : -1;
    }
    const int i = vecN + (row - tileBaseRow(vecN)) * kCols + col;
    return (i >= 0 && i < total) ? i : -1;
}

inline void drawRoundedIcon(RenderDevice* dev, const char* path, const Rect& dst,
                            float alpha, const Color& tint) {
    const ImageTex& tex = g_images.load(dev, path, 64);
    g_images.draw(dev, tex, dst, alpha, tint);
}

void renderDrop(RenderDevice* dev, WindowInstance& win, const Rect& pageRect,
                State& st, float alpha) {
    if (!dev || !st.open) return;
    st.winId = win.id;
    if (!st.inited) resetList(st);
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color fg(c.text.r, c.text.g, c.text.b, 1.0f);
    const Color accent(c.accent.r, c.accent.g, c.accent.b, 1.0f);

    const PickLayout L = layoutOf(pageRect, st);
    const Rect& panel = L.panel;
    if (panel.size.x < 60.0f * s) return;

    // 底板：实底 + 圆角描边（与层级面板同款）
    drawRoundedRect(dev, panel, Color(c.bg1.r, c.bg1.g, c.bg1.b, alpha), kRadius * s);
    drawRoundedBorder(dev, panel, Color(fg.r, fg.g, fg.b, 0.24f * alpha),
                      g_uiCtx.borderWidth(), kRadius * s);

    // 左边缘握把
    const float gripA = st.dragEdge ? 0.70f : (st.hoverEdge ? 0.40f : 0.18f);
    const Rect grip(Vec2(panel.pos.x + 2.0f * s, panel.pos.y + (panel.size.y - kGripH * s) * 0.5f),
                    Vec2(kGripW * s, kGripH * s));
    drawRoundedRect(dev, grip, Color(accent.r, accent.g, accent.b, gripA * alpha), kGripW * 0.5f * s);

    // 标题（「元件」/「矢量图」由点的那枚钮决定）
    const Rect& head = L.head;
    wctl::drawTextCenterAt(dev, g_uiCtx.font, st.title.empty() ? u8"素材" : st.title.c_str(), head,
                           Color(c.title.r, c.title.g, c.title.b, kTitleA * alpha));
    drawRect(dev, Rect(Vec2(panel.pos.x + kPadX * s, head.pos.y + head.size.y - 1.0f * s),
                       Vec2(std::max(1.0f, panel.size.x - 2.0f * kPadX * s), 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.10f * alpha));

    // 顶部标签：外面一层灰色包裹，里面按目录数一行排开（图标 / 标签 / 按钮 / 底板…）
    // 只有元件面板有这一段；矢量图面板没有标签行，layout 里连缝都不留
    if (L.hasTabs) {
    const Rect& tabRow = L.tabRow;
    drawRoundedRect(dev, tabRow, Color(c.bg2.r, c.bg2.g, c.bg2.b, 0.38f * alpha), kRowSelR * s);
    drawRoundedBorder(dev, tabRow, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                      g_uiCtx.borderWidth(), kRowSelR * s);
    const int tabN = (int)st.tabLabels.size();
    for (int i = 0; i < tabN; i++) {
        const Rect r = tabRect(tabRow, i, tabN);
        const bool on = (st.tab == i);
        const bool hov = (st.hoverTab == i);
        if (on || hov)
            drawRoundedRect(dev, r, Color(accent.r, accent.g, accent.b,
                                          (on ? kTabOnA : kTabOnA * 0.45f) * alpha), kRowSelR * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, st.tabLabels[(size_t)i].c_str(), r,
                             Color(fg.r, fg.g, fg.b, (on ? 1.0f : kTextA) * alpha), kTextPx, 1);
    }
    }

    const Rect& body = L.body;
    const Rect& grid = L.grid;
    const Rect& gridInner = L.gridInner;
    const Rect& catCol = L.catCol;

    // 灰色包裹：容器先铺一层灰（不随滚动），格子在里面走
    drawRoundedRect(dev, grid, Color(c.bg2.r, c.bg2.g, c.bg2.b, 0.38f * alpha), kRowSelR * s);
    drawRoundedBorder(dev, grid, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                      g_uiCtx.borderWidth(), kRowSelR * s);

    // ---- 缩略图网格（滚动/裁剪交 RegionSystem，region id "asset_pick"）----
    std::vector<int> view;
    buildView(st, view);
    if (gridInner.size.y >= tileSideOf(gridInner.size.x)) {
        const RegionHandle h = g_regions.begin(dev, win, {
            gridInner.pos.x - win.x, gridInner.pos.y - win.y, gridInner.size.x, gridInner.size.y,
            0, kRegionId, 0, 0.0f, false, kBarThick });
        if (h.valid) {
            // 行宽必须用系统给的可用宽（contentW 已扣掉滚动条预留的那条），
            // 否则第 5 列会伸进预留区里被裁掉 —— 用户口径「第5个右边按钮会被折叠导致显示被切割」
            const float usable = (h.contentW > 1.0f) ? h.contentW : gridInner.size.x;
            const float side = tileSideOf(usable);
            const int vecN = vecCountOf(view);
            const int imgN = (int)view.size() - vecN;
            const int rows = tileBaseRow(vecN) + (imgN + kCols - 1) / kCols;
            const float contentH = (float)rows * (side + kTileGap * s);
            for (int i = 0; i < (int)view.size(); i++) {
                int row = 0, col = 0;
                tileRowCol(i, vecN, row, col);
                const Rect t = tileRectOf(gridInner, usable, row, col, h.scrollY);
                if (t.pos.y + t.size.y < h.clipY) continue;
                if (t.pos.y > h.clipY + h.clipH) break;
                const int gi = view[(size_t)i];
                const bool on = (gi < 0) ? (st.vecShape == -gi) : (st.sel == gi);
                const bool hov = (st.hoverIdx == gi);
                // 格子底 = 黑透明（白线图标压在灰底/黑底上才看得见；主题色太浅会糊成一片）
                drawRoundedRect(dev, t, Color(0.0f, 0.0f, 0.0f,
                                              (on ? 0.34f : (hov ? kTileBgA * 1.3f : kTileBgA)) * alpha),
                                kRowSelR * s);
                if (on) drawRoundedBorder(dev, t, Color(accent.r, accent.g, accent.b, 0.90f * alpha),
                                          g_uiCtx.borderWidth() * 2.0f, kRowSelR * s);
                const float in = kTileInset * s;
                const float inner = std::max(1.0f, t.size.x - in * 2.0f);
                if (gi < 0) {
                    // 合成选项（矢量方形/圆/三角/多边形）：白矢量图形，和缩略图同规格的格子
                    const float side2 = inner * 0.56f;
                    const float ccx = t.pos.x + t.size.x * 0.5f;
                    const float ccy = t.pos.y + t.size.y * 0.5f;
                    const Color inkv(1.0f, 1.0f, 1.0f, 0.92f * alpha);
                    const float rr = side2 * 0.5f;
                    if (gi == -1) {
                        drawRoundedRect(dev, Rect(Vec2(ccx - rr, ccy - rr), Vec2(side2, side2)),
                                        inkv, side2 * 0.20f);
                    } else if (gi == -2) {
                        fillCircle(dev, ccx, ccy, rr, inkv);
                    } else if (gi == -8) {
                        // 胶囊：左右半圆 + 中间方形（缩略图宽一点，圆角 = 高的一半）
                        const float w2 = side2 * 1.5f;
                        drawRoundedRect(dev, Rect(Vec2(ccx - w2 * 0.5f, ccy - rr), Vec2(w2, side2)),
                                        inkv, rr);
                    } else if (gi == -5) {
                        // 菱形 = 正四边形（顶点朝上）：与画板同一套 SDF 原语，缩略图即真实形状
                        ui::fillRoundedPolygon(dev, Vec2(ccx, ccy), Vec2(rr, rr), 0.0f, 4, 0.0f,
                                               rr * 0.10f, true, inkv);
                    } else if (gi == -6 || gi == -7) {
                        // 五角星 / 箭头：直接调画板用的那支预置外轮廓原语，形状与落板后完全一致
                        ui::fillPresetShape(dev, Vec2(ccx, ccy), Vec2(rr, rr), 0.0f,
                                            (gi == -6) ? ui::kPresetStar : ui::kPresetArrow,
                                            0.0f, true, inkv);
                    } else {
                        // 三角 / 六边形：与画板同一套顶点规则（单位圆 → 包围盒归一化铺满格子）
                        const int n = (gi == -3) ? 3 : 6;
                        Vec2 u[6];
                        float minx = 1e30f, maxx = -1e30f, miny = 1e30f, maxy = -1e30f;
                        for (int k = 0; k < n; k++) {
                            const float th = -1.5707963f + (float)k * 6.2831853f / (float)n;
                            u[k] = Vec2(cosf(th), sinf(th));
                            minx = std::min(minx, u[k].x); maxx = std::max(maxx, u[k].x);
                            miny = std::min(miny, u[k].y); maxy = std::max(maxy, u[k].y);
                        }
                        const float ox = (minx + maxx) * 0.5f, oy = (miny + maxy) * 0.5f;
                        const float sx = (maxx - minx > 1e-5f) ? 2.0f / (maxx - minx) : 1.0f;
                        const float sy = (maxy - miny > 1e-5f) ? 2.0f / (maxy - miny) : 1.0f;
                        Vec2 pts[6];
                        for (int k = 0; k < n; k++)
                            pts[k] = Vec2(ccx + rr * (u[k].x - ox) * sx,
                                          ccy + rr * (u[k].y - oy) * sy);
                        fillPolygon(dev, pts, n, inkv);
                    }
                    static const char* kNm[8] = { u8"矢量方形", u8"矢量圆",
                                                  u8"矢量三角", u8"矢量多边形",
                                                  u8"矢量菱形", u8"矢量五角星", u8"矢量箭头",
                                                  u8"矢量胶囊" };
                    wctl::drawTextScaled(dev, g_uiCtx.font, kNm[-gi - 1],
                                         Rect(Vec2(t.pos.x, ccy + side2 * 0.5f + 4.0f * s),
                                              Vec2(t.size.x, t.size.y * 0.30f)),
                                         Color(1.0f, 1.0f, 1.0f, 0.92f * alpha), kTextPx, 1);
                    continue;
                }
                const ImageTex& tex = g_images.load(dev, st.paths[(size_t)gi].c_str(), 96);
                if (tex.ok()) {
                    float w = inner, hh = inner;
                    const float ar = (tex.h > 0) ? (float)tex.w / (float)tex.h : 1.0f;
                    if (ar > 1.0f)      hh = inner / ar;   // 横图：宽度贴满
                    else if (ar < 1.0f) w  = inner * ar;   // 竖图：高度贴满
                    g_images.draw(dev, tex, Rect(Vec2(t.pos.x + (t.size.x - w) * 0.5f,
                                                      t.pos.y + (t.size.y - hh) * 0.5f),
                                                 Vec2(w, hh)),
                                  0.96f * alpha, Color(1, 1, 1, 1));
                } else {
                    drawRoundedIcon(dev, UI_ICON("file_img.png"),
                                    Rect(Vec2(t.pos.x + in, t.pos.y + in), Vec2(inner, inner)),
                                    kMutedA * alpha, fg);
                }
            }
            // 矢量区 / 图片区之间的分割线（两个区，不是混排）：
            // 位置 = 第 0 行底 + 缝的一半，跟着滚动走；滚出去就不画
            if (vecN > 0) {
                const float ly = gridInner.pos.y - h.scrollY
                               + (float)tileBaseRow(vecN) * (side + kTileGap * s) - (kTileGap * s) * 0.5f;
                if (ly > h.clipY + 2.0f && ly < h.clipY + h.clipH - 2.0f) {
                    drawRect(dev, Rect(Vec2(gridInner.pos.x + 2.0f * s, ly - 0.5f * s),
                                       Vec2(usable - 4.0f * s, 1.0f * s)),
                             Color(fg.r, fg.g, fg.b, 0.22f * alpha));
                }
                // 矢量区最后一格之后空出来的第一个格子里写区名（说明这几行是「矢量图形」）
                const int labCol = vecN % kCols;
                const int labRow = vecN / kCols;
                const Rect lab(Vec2(gridInner.pos.x + (float)labCol * (side + kTileGap * s),
                                    gridInner.pos.y - h.scrollY + (float)labRow * (side + kTileGap * s)),
                               Vec2(side, side));
                if (labCol < kCols && lab.pos.y + lab.size.y > h.clipY && lab.pos.y < h.clipY + h.clipH) {
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"矢量图形", lab,
                                         Color(fg.r, fg.g, fg.b, kMutedA * alpha), kTextPx, 1);
                }
            }
            g_regions.end(dev, h, std::max(0.0f, contentH));
        }
    }

    // ---- 右侧分类列：当前标签目录下的子文件夹（矢量图面板没有分类，整段跳过）----
    static const std::vector<std::string> kNoCats;
    const std::vector<std::string>& cats =
        (st.tab >= 0 && st.tab < (int)st.tabCats.size()) ? st.tabCats[(size_t)st.tab] : kNoCats;
    for (int i = 0; !st.vecOnly && i < (int)cats.size(); i++) {
        const Rect r = catRect(catCol, i);
        if (r.pos.y + r.size.y > catCol.pos.y + catCol.size.y) break;
        const bool on = (st.cat == i);
        const bool hov = (st.hoverCat == i);
        if (on) {
            drawRoundedRect(dev, r, Color(accent.r, accent.g, accent.b, kCatOnA * alpha), kRowSelR * s);
        } else {
            drawRoundedRect(dev, r, Color(0.0f, 0.0f, 0.0f, (hov ? 0.20f : 0.12f) * alpha), kRowSelR * s);
        }
        // 字色：选中 = 白（压在强调色上）；未选中 = 主题正文色（面板底是浅色，白字看不见）
        const Color tc = on ? Color(1.0f, 1.0f, 1.0f, alpha)
                            : Color(c.text.r, c.text.g, c.text.b, (hov ? 1.0f : kTextA) * alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, cats[(size_t)i].c_str(), r, tc, kTextPx, 1);
    }
}

bool clickDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m) {
    if (!st.open) return false;
    st.winId = win.id;
    if (!st.inited) resetList(st);
    const float s = g_uiCtx.scale;
    const PickLayout L = layoutOf(pageRect, st);
    const Rect& panel = L.panel;
    if (!panel.contains(m) && !edgeHitRect(panel).contains(m)) {
        st.open = false;                   // 点面板外 = 收起，并吃掉这一下
        st.dragEdge = false;
        st.listDrag = false;
        st.flingV = 0.0f;
        return true;
    }
    if (edgeHitRect(panel).contains(m)) { st.dragEdge = true; return true; }

    // 顶部标签（矢量图面板 layout 里就没有 tabRow，hasTabs=false 直接跳过）
    if (L.hasTabs && L.tabRow.contains(m)) {
        const Rect& tabRow = L.tabRow;
        const int tabN = (int)st.tabLabels.size();
        for (int i = 0; i < tabN; i++)
            if (tabRect(tabRow, i, tabN).contains(m)) {
                if (st.tab != i) { st.tab = i; st.cat = 0; st.hoverIdx = kNoHoverIdx; st.sel = -1; }
                g_regions.scrollBy(win.id, kRegionId, 0.0f, -g_regions.getScroll(win.id, kRegionId));
                return true;
            }
        return true;
    }

    const Rect& body = L.body;
    const Rect& catCol = L.catCol;
    if (L.hasTabs && catCol.contains(m)) {
        static const std::vector<std::string> kNoCats;
        const std::vector<std::string>& cats =
            (st.tab >= 0 && st.tab < (int)st.tabCats.size()) ? st.tabCats[(size_t)st.tab] : kNoCats;
        for (int i = 0; i < (int)cats.size(); i++) {
            if (!catRect(catCol, i).contains(m)) continue;
            st.cat = i;
            st.hoverIdx = kNoHoverIdx;
            // 换分类 = 回到顶部（走系统公开的滚动接口，不自己维护偏移）
            g_regions.scrollBy(win.id, kRegionId, 0.0f, -g_regions.getScroll(win.id, kRegionId));
            return true;
        }
        return true;
    }

    // 缩略图：按下只记位置，选择等松手（拖动滚动不许顺手换选择）
    const Rect& grid = L.grid;                 // 灰色包裹（含内边距）
    const Rect& gridInner = L.gridInner;       // 里面真正滚的那片
    if (grid.contains(m)) {
        std::vector<int> view;
        buildView(st, view);
        const float cw = g_regions.getContentW(win.id, kRegionId);
        const float usableW = (cw > 1.0f) ? cw : gridInner.size.x;   // 与渲染同一份「可用宽」
        const float side = tileSideOf(usableW);
        const float cell = side + kTileGap * s;
        const float scroll = g_regions.getScroll(win.id, kRegionId);
        const float lx = m.x - gridInner.pos.x;
        const float ly = m.y - gridInner.pos.y + scroll;
        const int col = (lx < 0.0f) ? -1 : (int)(lx / cell);
        const int row = (ly < 0.0f) ? -1 : (int)(ly / cell);
        int idx = -1;
        if (gridInner.contains(m) && col >= 0 && col < kCols && row >= 0) {
            // 落在缝上（不在格子里）不算命中
            if (lx - (float)col * cell <= side) {
                const int vecN = vecCountOf(view);
                const int i = tileIndexOf(row, col, vecN, (int)view.size());
                if (i >= 0) idx = view[(size_t)i];
            }
        }
        if (idx < 0) {                     // 矢量选项（合成项）：按下即落，不进拖动滚动
            st.vecShape = -idx;
            st.vecPicked = true;
            st.picked = false;
            st.sel = -1;
            st.pressIdx = -1;
            return true;
        }
        st.pressIdx = idx;
        st.pressX = m.x;
        st.pressY = m.y;
        st.pressMoved = false;
        st.listDrag = true;
        st.dragLastY = m.y;
        st.flingV = 0.0f;
        return true;
    }
    return true;                            // 面板里其余空白：吃掉
}

bool dragDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m) {
    if (!st.open) return false;
    if (st.listDrag) {
        const float s = g_uiCtx.scale;
        if (!st.pressMoved &&
            (std::abs(m.x - st.pressX) > kDragSlop * s || std::abs(m.y - st.pressY) > kDragSlop * s))
            st.pressMoved = true;
        const float dy = m.y - st.dragLastY;
        if (dy != 0.0f) {
            g_regions.scrollBy(win.id, kRegionId, 0.0f, -dy);
            st.flingV = -dy * kFlingK;
            st.dragLastY = m.y;
        }
        return true;
    }
    if (!st.dragEdge) return false;
    const float s = g_uiCtx.scale;
    const float pad = kPadX * s;
    const float maxW = std::max(kPanelMinW * s, pageRect.size.x - pad);
    float w = pageRect.pos.x + pageRect.size.x - m.x;
    w = std::min(std::max(w, kPanelMinW * s), maxW);
    st.wLogical = w / s;
    return true;
}

void releaseDrop(State& st) {
    // 按在缩略图上、且没移动 → 落选择（拖动 = 只滚不改选择）
    if (st.listDrag && !st.pressMoved && st.pressIdx >= 0) {
        st.sel = st.pressIdx;
        st.picked = true;                 // 「这一下真的选了」：业务据此落块，旧选择不会被误用
    }
    st.dragEdge = false;
    st.listDrag = false;
    st.pressIdx = -1;
    st.pressMoved = false;
}

void hoverDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m) {
    if (!st.open) {
        st.hoverEdge = false;
        st.hoverTab = -1;
        st.hoverCat = -1;
        st.hoverIdx = kNoHoverIdx;
        return;
    }
    const float s = g_uiCtx.scale;
    const PickLayout L = layoutOf(pageRect, st);
    const Rect& panel = L.panel;
    st.hoverEdge = edgeHitRect(panel).contains(m);
    st.hoverTab = -1;
    st.hoverCat = -1;
    st.hoverIdx = kNoHoverIdx;
    if (L.hasTabs && L.tabRow.contains(m)) {
        const Rect& tabRow = L.tabRow;
        const int tabN = (int)st.tabLabels.size();
        for (int i = 0; i < tabN; i++)
            if (tabRect(tabRow, i, tabN).contains(m)) { st.hoverTab = i; return; }
        return;
    }
    const Rect& body = L.body;
    const Rect& catCol = L.catCol;
    if (L.hasTabs && catCol.contains(m)) {
        static const std::vector<std::string> kNoCats;
        const std::vector<std::string>& cats =
            (st.tab >= 0 && st.tab < (int)st.tabCats.size()) ? st.tabCats[(size_t)st.tab] : kNoCats;
        for (int i = 0; i < (int)cats.size(); i++)
            if (catRect(catCol, i).contains(m)) { st.hoverCat = i; return; }
        return;
    }
    const Rect& gridInner = L.gridInner;
    if (!gridInner.contains(m)) return;
    std::vector<int> view;
    buildView(st, view);
    const float cw = g_regions.getContentW(win.id, kRegionId);
    const float usableW = (cw > 1.0f) ? cw : gridInner.size.x;
    const float side = tileSideOf(usableW);
    const float cell = side + kTileGap * s;
    const float scroll = g_regions.getScroll(win.id, kRegionId);
    const float lx = m.x - gridInner.pos.x;
    const float ly = m.y - gridInner.pos.y + scroll;
    const int col = (int)(lx / cell);
    const int row = (int)(ly / cell);
    if (col < 0 || col >= kCols || row < 0) return;
    if (lx - (float)col * cell > side) return;
    const int vecN = vecCountOf(view);
    const int i = tileIndexOf(row, col, vecN, (int)view.size());
    if (i >= 0) st.hoverIdx = view[(size_t)i];
}

bool wheelDrop(WindowInstance& win, const Vec2& m, float delta) {
    if (g_regions.handleWheel(win, m, delta)) return true;
    g_regions.scrollBy(win.id, kRegionId, 0.0f, -delta * kTileGap * 6.0f);
    return true;
}

void updateDrop(State& st, float dt) {
    if (!st.listDrag && st.flingV != 0.0f) {
        if (st.winId >= 0) g_regions.scrollBy(st.winId, kRegionId, 0.0f, st.flingV * dt);
        st.flingV *= std::max(0.0f, 1.0f - kFlingDecay * dt);
        if (std::fabs(st.flingV) < kFlingMin) st.flingV = 0.0f;
    }
}

}  // namespace assetpick
}  // namespace ui
