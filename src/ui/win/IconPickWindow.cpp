// 图标选择悬浮窗（实现）—— 独立窗，左栏选项项目 + 右侧图片目标（用户口径 2026-12-07 重写）
//
// 版面（自上而下，只有 layoutOf 一份版式，render / click / hover 同读）：
//   标题行：左「选图标」，右「当前：…」
//   主体左栏：选项项目（可滚动）
//       最近使用（用过才出现）
//       矢量图
//       每个取图根（icon_roots.txt 一行一个项目）→ 展开该根下的第一层分类
//   主体右侧：图片目标（5 列圆角卡 = 图 + 图名；选中的那张描边点亮）
//   底栏：一句操作提示
// 结果：单击即写 Target 并关窗；拖动只滚动，不误选。
#include "IconPickWindow.h"
#include "WinControls.h"
#include "WindowButtons.h"
#include "WindowInstance.h"
#include "UiContext.h"
#include "UiEngineContext.h"
#include "LayerStack.h"
#include "RegionSystem.h"
#include "ImageSystem.h"
#include "AssetPickPanel.h"      // scanRoot / toRelAssets（扫盘唯一实现）
#include "WindowConfig.h"
#include "../Element.h"
#include "../Theme.h"
#include "../../core/Assets.h"
#include "../../platform/iface/IFileSystem.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

namespace ui {
namespace iconpick {

namespace {

// ====== 版式（逻辑像素，画的时候统一 ×scale） ======
constexpr float kPadX     = 12.0f;
constexpr float kPadY     = 10.0f;
constexpr float kTitleH   = 20.0f;
constexpr float kRowGap   = 8.0f;
constexpr float kTileGap  = 8.0f;
constexpr int   kColsMin  = 5;           // 图墙一行几列：最少 5（用户口径 2026-12-07）
constexpr int   kColsMax  = 12;          // 最多 12
constexpr float kRadius   = 10.0f;
constexpr float kTextPx   = 13.0f;
constexpr float kCapPx    = 11.0f;
constexpr float kBarThick = 0.01f;
constexpr float kNavW     = 132.0f;      // 左栏宽（逻辑像素）
constexpr float kNavRowH  = 26.0f;       // 左栏一行高
constexpr float kFootH    = 22.0f;       // 底栏高（右边放「− 列数 +」）
constexpr float kCtlBtn   = 20.0f;       // 底栏 ± 钮边长
constexpr int   kNoIdx    = -999;
constexpr size_t kRecentMax = 10;        // 「最近使用」最多记 10 张（用户口径 2026-12-07：别越堆越多）
constexpr const char* kRegionId    = "icon_pick";       // 右侧图墙的滚动区
constexpr const char* kNavRegionId = "icon_pick_nav";   // 左栏选项的滚动区
constexpr const char* kRootsFile   = "assets/config/icon_roots.txt";
constexpr const char* kRecentFile  = "assets/userdata/icon_recent.txt";   // 最近使用 + 列数落盘

// ====== 矢量形状（值 → 显示名；画法统一走 wctl::drawShapeIcon） ======
struct VecOpt { const char* value; const char* label; };
constexpr VecOpt kShapes[] = {
    { "shape:square",   u8"方形"   },
    { "shape:circle",   u8"圆"     },
    { "shape:triangle", u8"三角"   },
    { "shape:polygon",  u8"多边形" },
    { "shape:diamond",  u8"菱形"   },
    { "shape:star",     u8"五角星" },
    { "shape:arrow",    u8"箭头"   },
    { "shape:capsule",  u8"胶囊"   },
};
constexpr int kShapeN = (int)(sizeof(kShapes) / sizeof(kShapes[0]));

// ====== 内置字形（窗口按钮那批 png；路径由 glyphPngPath 单源给出） ======
struct GlyphOpt { const char* key; const char* label; };
constexpr GlyphOpt kGlyphs[] = {
    { "ball",          u8"球"     },
    { "close",         u8"关闭"   },
    { "min",           u8"最小化" },
    { "max",           u8"最大化" },
    { "pin",           u8"钉住"   },
    { "lock",          u8"锁"     },
    { "collapse_down", u8"展开"   },
    { "collapse_up",   u8"收起"   },
};
constexpr int kGlyphN = (int)(sizeof(kGlyphs) / sizeof(kGlyphs[0]));

struct State {
    bool inited = false;
    int  tab = 0;                          // 0 元件（png）/ 1 矢量图
    bool recentView = false;               // 左栏「最近使用」选中
    std::vector<std::string> rootDirs;     // 绝对目录
    std::vector<std::string> rootLabels;
    int  root = 0;
    int  cat  = 0;
    std::vector<std::string> catLabels;
    std::vector<std::string> paths, names;
    std::vector<int> cats;
    int  hoverNav = kNoIdx, hoverTile = kNoIdx;
    int  hoverCtl = -1;                    // 底栏 ± ：0 减 / 1 加
    bool dragGrid = false, dragNav = false, pressMoved = false;
    int  pressIdx = -1;
    float pressX = 0, pressY = 0, dragLastY = 0, flingV = 0, navLastY = 0, navFlingV = 0;
    int  winId = -1;
};

Target* g_target = nullptr;
bool    g_resetOnOpen = false;
// 调用方指定的「目标文件夹」（相对 exe 目录或绝对）。空 = 按 icon_roots.txt 的多根走。
// 用户口径 2026-12-14：选图标要读目标文件夹，不再由全局配置猜一堆根。
std::string g_forcedDir;

// 「最近使用」：本进程里刚选过的图标（新的在前，去重，最多 kRecentMax 张）。
//   用户口径 2026-12-07「先选后，排序到左侧选项最近使用」——右栏选一张就压到左栏这一组最上面。
//   与「一行几列」一起落盘（assets/userdata/icon_recent.txt），重开程序也还在。
std::vector<std::string> g_recent;
int  g_cols = kColsMin;                    // 图墙一行几列（5..12，底栏 ± 调）
bool g_recentLoaded = false;

void pushRecent(const std::string& v) {
    if (v.empty()) return;
    for (size_t i = 0; i < g_recent.size();) {
        if (g_recent[i] == v) g_recent.erase(g_recent.begin() + (std::ptrdiff_t)i);
        else ++i;
    }
    g_recent.insert(g_recent.begin(), v);
    // 运行期间不封顶（用户口径 2026-12-07「不重启就允许越堆越多」），只在下次启动读回时裁到 10 条
}
void saveRecentState() {
    plat::IFileSystem* fs = plat::createFileSystem();
    if (fs) fs->ensureDir(assetPath("assets/userdata"));
    std::string out = std::string("cols=") + std::to_string(g_cols) + "\n";
    for (const std::string& v : g_recent) out += v + "\n";
    writeFileUtf8(assetPath(kRecentFile).c_str(), out);
}
void loadRecentState() {
    if (g_recentLoaded) return;
    g_recentLoaded = true;
    std::string raw;
    if (!readFileUtf8(assetPath(kRecentFile).c_str(), raw)) return;
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= raw.size()) {
        size_t e = raw.find('\n', pos);
        if (e == std::string::npos) e = raw.size();
        std::string ln = raw.substr(pos, e - pos);
        pos = e + 1;
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ' || ln.back() == '\t'))
            ln.pop_back();
        size_t a = 0;
        while (a < ln.size() && (ln[a] == ' ' || ln[a] == '\t')) a++;
        ln = ln.substr(a);
        if (ln.empty()) continue;
        if (ln.rfind("cols=", 0) == 0) {
            const int v = std::atoi(ln.c_str() + 5);
            g_cols = std::min(kColsMax, std::max(kColsMin, v));
            continue;
        }
        lines.push_back(ln);
    }
    // 文件里新的在前：反着压进 g_recent，压完顺序还原。
    //   启动读回只留最近 10 条（用户口径 2026-12-07「重启后保留 10 个，防止越堆越多」），
    //   本次运行里再选就继续往前堆，不封顶。
    const bool tooMany = (lines.size() > kRecentMax);
    if (tooMany) lines.resize(kRecentMax);
    for (size_t i = lines.size(); i > 0; i--) pushRecent(lines[i - 1]);
    if (tooMany) saveRecentState();                     // 顺手把超量老文件裁到 10 条写回
}

// ---- 路径小工具 ----
bool isAbsPath(const std::string& p) {
    return (!p.empty() && (p[0] == '/' || p[0] == '\\')) || (p.size() > 1 && p[1] == ':');
}
std::string trimCopy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}
std::string lastSeg(const std::string& p) {
    const size_t k = p.find_last_of("/\\");
    return (k == std::string::npos) ? p : p.substr(k + 1);
}
// 图名：去哪张图都只显示「文件名（去掉 .png）」，形状/字形显示中文名
std::string prettyName(const std::string& value) {
    if (value.rfind("shape:", 0) == 0) {
        const std::string v = value.substr(6);
        for (int i = 0; i < kShapeN; i++)
            if (v == (kShapes[i].value + 6)) return kShapes[i].label;
        return v;
    }
    for (int i = 0; i < kGlyphN; i++)
        if (value == kGlyphs[i].key) return kGlyphs[i].label;
    std::string n = lastSeg(value);
    if (n.size() > 4 && n.compare(n.size() - 4, 4, ".png") == 0) n = n.substr(0, n.size() - 4);
    return n;
}

// ---- 来源根：一行一个目录（相对 exe 目录；也接受绝对路径），# 开头是注释 ----
void loadRoots(State& st) {
    st.rootDirs.clear();
    st.rootLabels.clear();
    const std::string rootAll = assetsRoot();

    // 调用方指定了目标文件夹：只读这一个（子目录自动成为左栏分类），不看 icon_roots.txt
    if (!g_forcedDir.empty()) {
        const std::string abs = isAbsPath(g_forcedDir) ? g_forcedDir : (rootAll + "/" + g_forcedDir);
        plat::IFileSystem* fs0 = plat::createFileSystem();
        if (fs0) fs0->ensureDir(abs);          // 目标文件夹还没建？建个空的，列表空着也比跳别处清楚
        st.rootDirs.push_back(abs);
        st.rootLabels.push_back(lastSeg(abs));
        st.root = 0;
        return;
    }

    std::vector<std::string> lines;
    std::string raw;
    if (readFileUtf8(kRootsFile, raw)) {
        std::string cur;
        for (size_t i = 0; i <= raw.size(); i++) {
            const char ch = (i < raw.size()) ? raw[i] : '\n';
            if (ch == '\n') {
                if (!cur.empty()) lines.push_back(cur);
                cur.clear();
            } else if (ch != '\r') {
                cur.push_back(ch);
            }
        }
    }
    if (lines.empty()) {                       // 没配置 = 本项目两个常用根
        lines.push_back("assets/images");
        lines.push_back("engine/textures");
    }

    plat::IFileSystem* fs = plat::createFileSystem();
    for (const std::string& ln : lines) {
        const std::string line = trimCopy(ln);
        if (line.empty() || line[0] == '#') continue;
        const std::string abs = isAbsPath(line) ? line : (rootAll + "/" + line);
        if (fs && !fs->exists(abs)) continue;  // 目录不在：静默跳过
        st.rootDirs.push_back(abs);
        st.rootLabels.push_back(lastSeg(abs));
    }
    if (st.rootDirs.empty()) {
        st.rootDirs.push_back(rootAll + "/assets/images");
        st.rootLabels.push_back("images");
    }
    if (st.root >= (int)st.rootDirs.size()) st.root = 0;
}

void rescan(State& st) {
    if (st.rootDirs.empty()) loadRoots(st);
    st.catLabels.clear();
    st.paths.clear();
    st.names.clear();
    st.cats.clear();
    if (st.rootDirs.empty()) return;
    if (st.root < 0 || st.root >= (int)st.rootDirs.size()) st.root = 0;
    assetpick::scanRoot(st.rootDirs[(size_t)st.root], st.paths, st.names, st.cats, st.catLabels);
    if (st.cat >= (int)st.catLabels.size()) st.cat = 0;
}

// ====== 当前页可见项 ======
struct Item {
    std::string value;    // 写回 Target 的字符串
    std::string label;    // 格子下方的小字
};
void buildView(const State& st, std::vector<Item>& out) {
    out.clear();
    if (st.recentView) {
        for (const std::string& v : g_recent) out.push_back({ v, prettyName(v) });
        return;
    }
    if (st.tab == 1) {
        for (int i = 0; i < kShapeN; i++)
            out.push_back({ kShapes[i].value, kShapes[i].label });
        for (int i = 0; i < kGlyphN; i++) {
            const char* rel = wctl::glyphPngPath(kGlyphs[i].key);
            out.push_back({ rel ? rel : "", kGlyphs[i].label });
        }
        return;
    }
    for (int i = 0; i < (int)st.paths.size(); i++) {
        if ((i < (int)st.cats.size()) && st.cats[(size_t)i] != st.cat) continue;
        const std::string nm = (i < (int)st.names.size()) ? prettyName(st.names[(size_t)i])
                                                          : prettyName(st.paths[(size_t)i]);
        out.push_back({ st.paths[(size_t)i], nm });
    }
}

// ====== 左栏选项（一行一项） ======
//   kind：0 最近使用 / 1 矢量图 / 2 取图根（标题行，点了看该根第一类）/ 3 分类
struct NavRow {
    std::string label;
    int  depth = 0;
    int  kind  = 1;
    int  root  = -1;
    int  cat   = -1;
    bool on    = false;
};
void buildNav(const State& st, std::vector<NavRow>& out) {
    out.clear();
    // 「最近使用」常驻第一行：选过就有内容，没选过点进去给一句提示（用户口径：先选后排序到这里）
    out.push_back({ g_recent.empty() ? std::string(u8"最近使用")
                                     : (u8"最近使用 " + std::to_string(g_recent.size())),
                    0, 0, -1, -1, st.recentView });
    out.push_back({ u8"矢量图", 0, 1, -1, -1, !st.recentView && st.tab == 1 });
    const bool imagesOn = !st.recentView && st.tab == 0;
    for (int r = 0; r < (int)st.rootLabels.size(); r++) {
        out.push_back({ st.rootLabels[(size_t)r], 0, 2, r, -1, imagesOn && st.root == r });
        if (!imagesOn || st.root != r) continue;      // 只有当前根展开它的分类（手风琴式，左栏不会太长）
        for (int c = 0; c < (int)st.catLabels.size(); c++)
            out.push_back({ st.catLabels[(size_t)c], 1, 3, r, c,
                            imagesOn && st.root == r && st.cat == c });
    }
}

// ====== 版式单源 ======
struct Layout {
    Rect title, nav, navInner, grid, gridInner, footer;
    Rect btnMinus, btnPlus, colsText;      // 底栏右：− 〔N 列〕 +
};
Layout layoutOf(const WindowInstance& win) {
    const float s = g_uiCtx.scale;
    Layout L;
    const float x = win.x + kPadX * s;
    const float w = std::max(1.0f, win.w - 2.0f * kPadX * s);
    float y = win.y + (win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f) + kPadY * s;

    L.title = Rect(Vec2(x, y), Vec2(w, kTitleH * s));
    y += kTitleH * s + kRowGap * s;

    const float bottom = win.y + win.h - kPadY * s;
    L.footer = Rect(Vec2(x, bottom - kFootH * s), Vec2(w, kFootH * s));
    const float bodyH = std::max(1.0f, L.footer.pos.y - 6.0f * s - y);

    float navW = kNavW * s;
    if (w < navW * 2.2f) navW = std::max(1.0f, w * 0.42f);   // 窗窄了：左栏按比例缩，别把图墙挤没
    L.nav = Rect(Vec2(x, y), Vec2(navW, bodyH));
    const float gx = x + navW + kRowGap * s;
    L.grid = Rect(Vec2(gx, y), Vec2(std::max(1.0f, x + w - gx), bodyH));

    // 底栏右侧控件：+ / 〔N 列〕 / −（自右向左排）
    const float bw = kCtlBtn * s;
    const float fy = L.footer.pos.y + (L.footer.size.y - bw) * 0.5f;
    L.btnPlus  = Rect(Vec2(L.footer.pos.x + L.footer.size.x - bw, fy), Vec2(bw, bw));
    L.colsText = Rect(Vec2(L.btnPlus.pos.x - 4.0f * s - 40.0f * s, L.footer.pos.y),
                      Vec2(40.0f * s, L.footer.size.y));
    L.btnMinus = Rect(Vec2(L.colsText.pos.x - 4.0f * s - bw, fy), Vec2(bw, bw));

    const float gp = 4.0f * s;
    L.navInner = Rect(Vec2(L.nav.pos.x + gp, L.nav.pos.y + gp),
                      Vec2(std::max(1.0f, L.nav.size.x - gp * 2.0f),
                           std::max(1.0f, L.nav.size.y - gp * 2.0f)));
    L.gridInner = Rect(Vec2(L.grid.pos.x + gp, L.grid.pos.y + gp),
                       Vec2(std::max(1.0f, L.grid.size.x - gp * 2.0f),
                            std::max(1.0f, L.grid.size.y - gp * 2.0f)));
    return L;
}

float tileSideOf(float usableW, int cols) {
    const float s = g_uiCtx.scale;
    const float gap = kTileGap * s;
    const int n = std::max(1, cols);
    return std::max(1.0f, (usableW - (float)(n - 1) * gap) / (float)n);
}
Rect tileRectOf(const Rect& base, float usableW, int row, int col, float scrollY, int cols) {
    const float s = g_uiCtx.scale;
    const float side = tileSideOf(usableW, cols);
    const float gap = kTileGap * s;
    return Rect(Vec2(base.pos.x + (float)col * (side + gap),
                     base.pos.y + (float)row * (side + gap) - scrollY),
                Vec2(side, side));
}

// 左栏行矩形（渲染 / 命中同读）：第 i 行
Rect navRowRect(const Rect& inner, int i, float scrollY) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(inner.pos.x + 2.0f * s, inner.pos.y + (float)i * kNavRowH * s - scrollY),
                Vec2(std::max(1.0f, inner.size.x - 4.0f * s), kNavRowH * s));
}
int navHitOf(const Rect& inner, int rowCount, float scrollY, const Vec2& m) {
    const float s = g_uiCtx.scale;
    if (!inner.contains(m) || rowCount <= 0) return -1;
    const float ly = m.y - inner.pos.y + scrollY;
    if (ly < 0.0f) return -1;
    const int i = (int)(ly / (kNavRowH * s));
    return (i >= 0 && i < rowCount) ? i : -1;
}

}  // namespace

// ====== 对外：绑定结果 + 开窗 ======
void bindTarget(Target* t) { g_target = t; }
static void doOpenPicker() {
    g_resetOnOpen = true;                       // 每次开窗重新扫盘（新加的图/项目立刻能看到）
    const int idx = FindWindowConfigIndex("icon_pick");
    if (idx >= 0) g_layerStack.pendingOpen(idx);
}
void openPicker() {
    g_forcedDir.clear();                        // 普通打开：回到多根配置
    doOpenPicker();
}
void openPickerIn(const std::string& dirRel) {
    g_forcedDir = dirRel;                       // 目标文件夹：相对 exe 或绝对；空串等同普通打开
    doOpenPicker();
}

// ====== 渲染 ======
void renderIconPick(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    State& st = win.getState<State>();
    st.winId = win.id;
    if (!st.inited) { st.inited = true; g_resetOnOpen = true; }
    if (g_resetOnOpen) {
        g_resetOnOpen = false;
        st.tab = 0; st.recentView = false; st.root = 0; st.cat = 0;
        loadRecentState();                     // 最近使用 + 列数：从 userdata 读回（没有就空着）
        loadRoots(st);
        rescan(st);
    }

    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color fg(c.text.r, c.text.g, c.text.b, 1.0f);
    const Color accent(c.accent.r, c.accent.g, c.accent.b, 1.0f);
    const Layout L = layoutOf(win);

    // ---- 标题行：左「选图标」 右「当前值」----
    {
        const Rect lt(Vec2(L.title.pos.x, L.title.pos.y), Vec2(L.title.size.x * 0.5f, L.title.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"选图标", lt,
                             Color(fg.r, fg.g, fg.b, alpha), kTextPx * 1.08f, 0);
        const std::string cur = (g_target && !g_target->value.empty())
                              ? (u8"当前：" + prettyName(g_target->value))
                              : std::string(u8"当前：未选");
        const Rect rt(Vec2(L.title.pos.x + L.title.size.x * 0.45f, L.title.pos.y),
                      Vec2(L.title.size.x * 0.55f, L.title.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, cur.c_str(), rt,
                             Color(fg.r, fg.g, fg.b, 0.62f * alpha), kTextPx * 0.92f, 2);
    }

    // ---- 左栏：选项项目 ----
    std::vector<NavRow> nav;
    buildNav(st, nav);
    drawRoundedRect(dev, L.nav, Color(c.bg1.r, c.bg1.g, c.bg1.b, 0.50f * alpha), kRadius * s);
    drawRoundedBorder(dev, L.nav, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                      g_uiCtx.borderWidth(), kRadius * s);
    if (L.navInner.size.y >= kNavRowH * s) {
        const RegionHandle nh = g_regions.begin(dev, win, {
            L.navInner.pos.x - win.x, L.navInner.pos.y - win.y,
            L.navInner.size.x, L.navInner.size.y,
            0, kNavRegionId, 0, 0.0f, false, kBarThick });
        if (nh.valid) {
            for (int i = 0; i < (int)nav.size(); i++) {
                const NavRow& nr = nav[(size_t)i];
                const Rect row = navRowRect(L.navInner, i, nh.scrollY);
                if (row.pos.y + row.size.y < nh.clipY) continue;
                if (row.pos.y > nh.clipY + nh.clipH) break;
                const bool hov = (st.hoverNav == i);
                if (nr.on || hov) {
                    const Rect band(Vec2(row.pos.x, row.pos.y + 1.0f * s),
                                    Vec2(std::max(1.0f, nh.contentW - 4.0f * s),
                                         std::max(1.0f, row.size.y - 2.0f * s)));
                    drawRoundedRect(dev, band, Color(accent.r, accent.g, accent.b,
                                                     (nr.on ? 0.84f : 0.20f) * alpha), 6.0f * s);
                }
                const float ind = (nr.kind == 3) ? 14.0f * s : 6.0f * s;
                const Rect tr(Vec2(row.pos.x + ind, row.pos.y),
                              Vec2(std::max(1.0f, row.size.x - ind - 4.0f * s), row.size.y));
                const Color tc = nr.on ? Color(1.0f, 1.0f, 1.0f, alpha)
                                       : Color(fg.r, fg.g, fg.b, (nr.kind == 2 ? 0.92f : 0.78f) * alpha);
                wctl::drawTextScaled(dev, g_uiCtx.smallFont, nr.label.c_str(), tr, tc,
                                     kCapPx * 1.04f, 0);
            }
            g_regions.end(dev, nh, (float)nav.size() * kNavRowH * s);
        }
    }

    // ---- 右侧：图片目标（网格 + 滚动）----
    drawRoundedRect(dev, L.grid, Color(c.bg1.r, c.bg1.g, c.bg1.b, 0.55f * alpha), kRadius * s);
    drawRoundedBorder(dev, L.grid, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                      g_uiCtx.borderWidth(), kRadius * s);

    std::vector<Item> view;
    buildView(st, view);
    if (L.gridInner.size.y >= 8.0f * s) {
        const RegionHandle h = g_regions.begin(dev, win, {
            L.gridInner.pos.x - win.x, L.gridInner.pos.y - win.y,
            L.gridInner.size.x, L.gridInner.size.y,
            0, kRegionId, 0, 0.0f, false, kBarThick });
        if (h.valid) {
            const float usable = (h.contentW > 1.0f) ? h.contentW : L.gridInner.size.x;
            const float side = tileSideOf(usable, g_cols);
            const int rows = ((int)view.size() + g_cols - 1) / g_cols;
            const float contentH = (float)rows * (side + kTileGap * s);

            const Color capInk(fg.r, fg.g, fg.b, 0.72f * alpha);
            for (int i = 0; i < (int)view.size(); i++) {
                const int row = i / g_cols, col = i % g_cols;
                const Rect t = tileRectOf(L.gridInner, usable, row, col, h.scrollY, g_cols);
                if (t.pos.y + t.size.y < h.clipY) continue;
                if (t.pos.y > h.clipY + h.clipH) break;
                const Item& it = view[(size_t)i];
                const bool hov = (st.hoverTile == i);
                const bool cur = (g_target && !g_target->value.empty() && it.value == g_target->value);
                drawRoundedRect(dev, t, Color(c.bg2.r, c.bg2.g, c.bg2.b,
                                              (hov ? 0.62f : 0.42f) * alpha), 8.0f * s);
                if (cur)
                    drawRoundedBorder(dev, t, Color(accent.r, accent.g, accent.b, 0.95f * alpha),
                                      g_uiCtx.borderWidth() * 2.0f, 8.0f * s);
                else if (hov)
                    drawRoundedBorder(dev, t, Color(1.0f, 1.0f, 1.0f, 0.30f * alpha),
                                      g_uiCtx.borderWidth(), 8.0f * s);

                // 图标区：**正方形**（格子再扁也不许把图拉成长方形）
                //   格子小到放不下图名 → 图名让位，图铺满；图按等比缩进正方形（contain）
                const float in = 6.0f * s;
                float capH = 15.0f * s;
                if (t.size.y - capH - in * 2.0f < 10.0f * s) capH = 0.0f;
                const float availW = std::max(1.0f, t.size.x - in * 2.0f);
                const float availH = std::max(1.0f, t.size.y - capH - in * 2.0f);
                const float iside = std::max(1.0f, std::min(availW, availH));
                const Rect ib(Vec2(t.pos.x + (t.size.x - iside) * 0.5f,
                                   t.pos.y + in + std::max(0.0f, (availH - iside) * 0.5f)),
                              Vec2(iside, iside));
                const Color ink(1.0f, 1.0f, 1.0f, 0.94f * alpha);
                if (!wctl::drawShapeIcon(dev, it.value.c_str(), ib, 0.94f * alpha, ink)) {
                    const ImageTex& tex = g_images.load(dev, it.value.c_str(), 64);
                    if (tex.ok()) {
                        const float ar = (tex.h > 0) ? (float)tex.w / (float)tex.h : 1.0f;
                        float w = iside, hh = iside;
                        if (ar > 1.0f)      hh = iside / ar;     // 宽图：宽占满，高按比例
                        else if (ar < 1.0f) w  = iside * ar;     // 高图：高占满，宽按比例
                        g_images.draw(dev, tex,
                                      Rect(Vec2(ib.pos.x + (iside - w) * 0.5f,
                                                ib.pos.y + (iside - hh) * 0.5f),
                                           Vec2(w, hh)),
                                      0.96f * alpha, Color(1, 1, 1, 1));
                    }
                }
                // 图名（单行截断；格子太小时不写，别压扁图）
                if (capH > 0.0f) {
                    const Rect cap(Vec2(t.pos.x + 4.0f * s, t.pos.y + t.size.y - capH),
                                   Vec2(std::max(1.0f, t.size.x - 8.0f * s), capH));
                    wctl::drawTextScaled(dev, g_uiCtx.smallFont, it.label.c_str(), cap,
                                         cur ? Color(accent.r, accent.g, accent.b, alpha) : capInk,
                                         kCapPx, 1);
                }
            }
            g_regions.end(dev, h, std::max(0.0f, contentH));
        }
        if (view.empty()) {
            const char* emptyTip = st.recentView ? u8"还没选过图标（选过的会出现在这里）"
                                                 : u8"这里没有图（左栏换个分类试试）";
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, emptyTip,
                                   L.gridInner, Color(fg.r, fg.g, fg.b, 0.45f * alpha));
        }
    }

    // ---- 底栏：左边一句提示，右边「− N 列 +」（一行几列 5..12）----
    {
        const Rect hint(Vec2(L.footer.pos.x, L.footer.pos.y),
                        Vec2(std::max(1.0f, L.btnMinus.pos.x - L.footer.pos.x - 6.0f * s),
                             L.footer.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, u8"左栏选项目 · 右边单击一张即选中 · 滚轮/拖动翻页",
                             hint, Color(fg.r, fg.g, fg.b, 0.42f * alpha), kCapPx * 0.95f, 0);
        const Color dim(fg.r, fg.g, fg.b, 0.62f * alpha);
        const Rect btns[2] = { L.btnMinus, L.btnPlus };
        const char* glyph[2] = { "-", "+" };
        for (int i = 0; i < 2; i++) {
            const bool hov = (st.hoverCtl == i);
            drawRoundedRect(dev, btns[i], Color(c.bg2.r, c.bg2.g, c.bg2.b,
                                                (hov ? 0.72f : 0.46f) * alpha), 6.0f * s);
            drawRoundedBorder(dev, btns[i], Color(fg.r, fg.g, fg.b,
                                                  (hov ? 0.34f : 0.16f) * alpha),
                              g_uiCtx.borderWidth(), 6.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.font, glyph[i], btns[i],
                                   hov ? Color(fg.r, fg.g, fg.b, alpha) : dim);
        }
        const std::string colTxt = std::to_string(g_cols) + u8" 列";
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, colTxt.c_str(), L.colsText,
                             dim, kCapPx, 1);
    }
}

// ====== 点击 ======
bool clickIconPick(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    const float s = g_uiCtx.scale;
    const Layout L = layoutOf(win);

    // 底栏 ± ：一行几列（5..12），点了落盘，下次开窗还是这个列数
    if (L.btnMinus.contains(m) || L.btnPlus.contains(m)) {
        const int d = L.btnPlus.contains(m) ? 1 : -1;
        g_cols = std::min(kColsMax, std::max(kColsMin, g_cols + d));
        saveRecentState();
        return true;
    }
    // 左栏：选项项目（点标题行 = 该根第一类；点分类行 = 该分类）
    if (L.nav.contains(m)) {
        std::vector<NavRow> nav;
        buildNav(st, nav);
        const float ny = g_regions.getScroll(win.id, kNavRegionId);
        const int i = navHitOf(L.navInner, (int)nav.size(), ny, m);
        if (i < 0) return true;
        const NavRow& nr = nav[(size_t)i];
        bool changed = false;
        if (nr.kind == 0) {                       // 最近使用
            if (!st.recentView) { st.recentView = true; changed = true; }
        } else if (nr.kind == 1) {                // 矢量图
            if (st.recentView || st.tab != 1) { st.recentView = false; st.tab = 1; changed = true; }
        } else if (nr.kind == 2) {                // 取图根
            if (st.recentView || st.tab != 0 || st.root != nr.root) {
                st.recentView = false;
                st.tab = 0;
                if (st.root != nr.root) { st.root = nr.root; st.cat = 0; rescan(st); }
                changed = true;
            }
        } else if (nr.kind == 3) {                // 分类
            if (st.recentView || st.tab != 0 || st.root != nr.root || st.cat != nr.cat) {
                st.recentView = false;
                st.tab = 0;
                if (st.root != nr.root) { st.root = nr.root; st.cat = 0; rescan(st); }
                st.cat = nr.cat;
                changed = true;
            }
        }
        if (changed) {
            st.hoverTile = kNoIdx;
            g_regions.scrollBy(win.id, kRegionId, 0.0f, -g_regions.getScroll(win.id, kRegionId));
            g_regions.scrollBy(win.id, kNavRegionId, 0.0f, -g_regions.getScroll(win.id, kNavRegionId));
        }
        return true;
    }
    if (!L.grid.contains(m)) return false;

    std::vector<Item> view;
    buildView(st, view);
    const float cw2 = g_regions.getContentW(win.id, kRegionId);
    const float usable = (cw2 > 1.0f) ? cw2 : L.gridInner.size.x;
    const float side = tileSideOf(usable, g_cols);
    const float cell = side + kTileGap * s;
    const float scroll = g_regions.getScroll(win.id, kRegionId);
    const float lx = m.x - L.gridInner.pos.x;
    const float ly = m.y - L.gridInner.pos.y + scroll;
    st.pressIdx = -1;
    st.pressX = m.x; st.pressY = m.y;
    st.pressMoved = false;
    st.dragNav = false;
    st.dragGrid = true;
    st.dragLastY = m.y;
    st.flingV = 0.0f;
    if (lx >= 0.0f && ly >= 0.0f) {
        const int col = (int)(lx / cell), row = (int)(ly / cell);
        if (col >= 0 && col < g_cols && (lx - (float)col * cell) <= side) {
            const int i = row * g_cols + col;
            if (i >= 0 && i < (int)view.size()) st.pressIdx = i;
        }
    }
    return true;
}

// ====== 悬停 ======
void hoverIconPick(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    const float s = g_uiCtx.scale;
    const Layout L = layoutOf(win);
    st.hoverNav = kNoIdx; st.hoverTile = kNoIdx; st.hoverCtl = -1;

    if (L.btnMinus.contains(m)) { st.hoverCtl = 0; return; }
    if (L.btnPlus.contains(m))  { st.hoverCtl = 1; return; }

    if (L.nav.contains(m)) {
        std::vector<NavRow> nav;
        buildNav(st, nav);
        const float ny = g_regions.getScroll(win.id, kNavRegionId);
        st.hoverNav = navHitOf(L.navInner, (int)nav.size(), ny, m);
        return;
    }
    if (!L.gridInner.contains(m)) return;

    std::vector<Item> view;
    buildView(st, view);
    const float cw2 = g_regions.getContentW(win.id, kRegionId);
    const float usable = (cw2 > 1.0f) ? cw2 : L.gridInner.size.x;
    const float side = tileSideOf(usable, g_cols);
    const float cell = side + kTileGap * s;
    const float scroll = g_regions.getScroll(win.id, kRegionId);
    const float lx = m.x - L.gridInner.pos.x;
    const float ly = m.y - L.gridInner.pos.y + scroll;
    if (lx < 0.0f || ly < 0.0f) return;
    const int col = (int)(lx / cell), row = (int)(ly / cell);
    if (col < 0 || col >= g_cols || (lx - (float)col * cell) > side) return;
    const int i = row * g_cols + col;
    if (i >= 0 && i < (int)view.size()) st.hoverTile = i;
}

// ====== 拖动 / 松手 / 滚轮 / 更新 ======
void dragIconPick(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    if (!st.dragGrid) return;
    const float s = g_uiCtx.scale;
    if (!st.pressMoved &&
        (std::fabs(m.x - st.pressX) > 4.0f * s || std::fabs(m.y - st.pressY) > 4.0f * s))
        st.pressMoved = true;
    const float dy = m.y - st.dragLastY;
    if (dy != 0.0f) {
        g_regions.scrollBy(win.id, kRegionId, 0.0f, -dy);
        st.flingV = -dy * 60.0f;
        st.dragLastY = m.y;
    }
}

void releaseIconPick(WindowInstance& win, const Vec2& m) {
    (void)m;
    State& st = win.getState<State>();
    if (st.dragGrid && !st.pressMoved && st.pressIdx >= 0) {
        std::vector<Item> view;
        buildView(st, view);
        const int i = st.pressIdx;
        if (i >= 0 && i < (int)view.size() && !view[(size_t)i].value.empty()) {
            if (g_target) {
                g_target->value = view[(size_t)i].value;
                g_target->done  = true;
            }
            pushRecent(view[(size_t)i].value);       // 选过的进左栏「最近使用」（并落盘）
            saveRecentState();
            g_layerStack.closeWindow(win.id);        // 选中即交回、关窗
        }
    }
    st.dragGrid = false;
    st.dragNav = false;
    st.pressIdx = -1;
    st.pressMoved = false;
}

bool wheelIconPick(WindowInstance& win, const Vec2& m, float delta) {
    const Layout L = layoutOf(win);
    if (L.nav.contains(m)) {
        g_regions.scrollBy(win.id, kNavRegionId, 0.0f, -delta * kNavRowH * 3.0f * g_uiCtx.scale);
        return true;
    }
    if (g_regions.handleWheel(win, m, delta)) return true;
    g_regions.scrollBy(win.id, kRegionId, 0.0f, -delta * kTileGap * 6.0f * g_uiCtx.scale);
    return true;
}

void updateIconPick(WindowInstance& win, float dt) {
    State& st = win.getState<State>();
    if (!st.dragGrid && st.flingV != 0.0f) {
        g_regions.scrollBy(win.id, kRegionId, 0.0f, st.flingV * dt);
        st.flingV *= std::max(0.0f, 1.0f - 6.0f * dt);
        if (std::fabs(st.flingV) < 8.0f) st.flingV = 0.0f;
    }
}

}  // namespace iconpick
}  // namespace ui
