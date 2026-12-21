// 开发者工具·文件管理编辑（布局组件 · 真实目录）
//
// 用户口径（2026-11-21）：
//   「文件管理编辑」「下面显示文件夹结构」
//   首版全量：内核框架 / 注册的方块 / 贴图资源 / 着色器 / 物理引擎；
//            编辑模组 / 模组1；下载模组 / 备份 / 模组1-自动备份 / 模组1（下载名称）
//   精简（同日）：只保留 内核框架（- 物理引擎 文件夹）、编辑模组、下载模组（- 备份）
//   随即澄清（同日）：「我意思是真实创建的文件夹不是，就显示UI哦」
//     → 树必须来自磁盘扫描，不是写死的表；缺目录就真建出来。
//
// 三个挂载点（相对 exe 目录，UTF-8 路径口径）：
//   内核框架  = engine/          （官方框架，随引擎分发，只读）
//   编辑模组  = userdata/mods/   （当前项目明文源码，可写）
//   下载模组  = content/downloads/（库里的运行包 + backup/）
// 树 = 三个挂载点 + 每层真实子项（目录递归，最多 kMaxDepth 层；文件当叶子，
// 图标是页形折角 + 文件名，例如 engine/physics/physics.lua）。
//
// 本文件只做四件事：确保目录存在 + 扫描磁盘建树 + 绘制 + 命中。
// 目录枚举全走 plat::IFileSystem::listDirs（平台层唯一一处），
// 滚动/裁剪/滚动条全走 RegionSystem，本文件不碰任何 Win32 目录 API、不画滚动条。
// 2026-12-09 清依赖：删掉本文件从未用到的 WindowButtons.h / WindowConfig.h / LayerStack.h
// （wbtn:: / WindowConfig / g_layerStack 在本文件零命中；留着只会让改这些头时白重编一遍）。
#include "WinHandlers.h"
#include "UiTime.h"
#include "WinControls.h"
#include "ImageSystem.h"
#include "RegionSystem.h"   // g_regions（树区滚动）
#include "TextInputSystem.h"
#include "WindowManager.h"
#include "UiContext.h"
#include "../Element.h"
#include "../Theme.h"
#include "UiEngineContext.h"
#include "core/Assets.h"
#include "FilePick.h"      // 选择模式（多选：行勾选 + 点标题带完成）
#include "platform/iface/IFileSystem.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {
namespace modfile {

// ============================================================
// 挂载点（树根单源：改这里就改树根，子层全部来自磁盘）
// ============================================================
struct Mount {
    const char* label;   // 树上显示名
    const char* rel;     // 相对 exe 目录的真实路径（"/" 分隔，无尾斜杠）
};

static const Mount kMounts[] = {
    { u8"内核框架", "engine" },
    { u8"开发引擎", "userdata/mods" },
    { u8"模组数据", "userdata/moddata" },   // 模组长期数据（store.txt / 天空曲线 / 导入的曲线）
    { u8"下载模组", "content/downloads" },
};
constexpr int kMountCount = (int)(sizeof(kMounts) / sizeof(kMounts[0]));

// 必须存在的目录（缺则真建）：三个挂载点 + 用户树里明确点名的两个子文件夹
static const char* const kEnsureDirs[] = {
    "engine",
    "engine/physics",
    "engine/blocks",          // 方块注册表（一个方块一个 lua，见 engine/blocks/README.md）
    "engine/items",           // 道具注册表（见 engine/items/README.md）
    "engine/3dblocks",        // 3D 方块注册表（--@3dblock）
    "engine/icons/blocks",
    "engine/icons/items",
    "engine/icons/3dblocks",
    "engine/textures/blocks",
    "engine/models/items",
    "engine/models/3dblocks",
    "userdata/mods",
    "userdata/moddata",
    "content/downloads",
    "content/downloads/backup",
};
constexpr int kEnsureCount = (int)(sizeof(kEnsureDirs) / sizeof(kEnsureDirs[0]));

// ============================================================
// 节点（扫描产物：一条 = 磁盘上一个真实目录）
// ============================================================
enum Kind {
    KIND_ROOT = 0,   // 一级挂载点
    KIND_DIR  = 1,   // 子目录
    KIND_FILE = 2,   // 文件（叶子，图标记文档，不可展开）
};

struct Node {
    std::string label;    // 显示名（磁盘上的目录/文件名，挂载点用中文名）
    std::string key;      // 相对 exe 的路径（折叠/选中/悬停都用它，重扫不失效）
    int  depth;           // 缩进层级：0/1/2/3
    int  kind;            // Kind
    int  parent;          // 父节点下标（-1=根级）
    bool foldable;        // 是否有展开/折叠箭头（有子目录才为 true）
};

constexpr int kMaxDepth = 4;        // 递归上限（防深层垃圾目录把树撑爆）
constexpr double kScanInterval = 0.40;   // 重扫节流（秒）

// ---- 模组文件管理模块状态（跨页签共享的单一服务对象；收编原 12 个散落 static）----
struct Store {
    std::vector<Node> nodes;
    double scanAt = -1.0e9;
    bool   layoutDone = false;
    // ---- 交互状态（单击锁定 / 双击打开 / 行内重命名）----
    std::string lastPath;          // 上次按下的行（双击判定用）
    double      lastAt = -1.0e9;
    EditText    rename;            // 行内重命名输入（单例：同一时刻只改一行）
    bool        renameNew = false; // 这一行是「刚新建的空壳」：空名提交 = 取消新建并删掉
    std::string notice;            // 给模组页提示胶囊用的一句话
    bool        noticeNew = false;
    // ---- 进程内剪贴板（复制 / 粘贴）：不用系统剪贴板 ----
    std::string clipPath;          // 已复制的来源（相对 exe；空 = 无数据）
    bool        clipIsDir = false;
    bool        clipCut = false;   // 剪切标记：粘贴成功后删源（Ctrl+X）
    std::string renamePath;        // 正在重命名的文件/目录（空 = 没在改）——collectVisible 用它强制展开正在改名的行
};
Store& store() { static Store s; return s; }


inline plat::IFileSystem* fs() { return plat::createFileSystem(); }

// 目录绝对路径：exe 目录 + 相对 key（绝对路径直通由 assetPath 处理）
inline std::string absPath(const std::string& rel) { return assetPath(rel.c_str()); }

// 首次启动把该有的目录真建出来（幂等，缺就补，已有不覆盖）
inline void ensureLayout() {
    if (store().layoutDone) return;
    store().layoutDone = true;
    for (int i = 0; i < kEnsureCount; i++) fs()->ensureDir(absPath(kEnsureDirs[i]));
}

// 把某个目录的直接子项追加进树（目录递归、文件当叶子；先入表再递归，便于判 foldable）
inline void scanInto(int parentIdx, const std::string& rel, int depth) {
    if (depth > kMaxDepth) return;
    std::vector<plat::FsEntry> entries;
    if (!fs()->listDir(absPath(rel), entries)) return;   // 读不到就当空目录
    for (const plat::FsEntry& e : entries) {
        Node child;
        child.label    = e.name;
        child.key      = rel + "/" + e.name;
        child.depth    = depth;
        child.kind     = e.dir ? KIND_DIR : KIND_FILE;
        child.parent   = parentIdx;
        child.foldable = false;
        const int idx = (int)store().nodes.size();
        store().nodes.push_back(child);
        if (e.dir) {
            scanInto(idx, child.key, depth + 1);
            // 递归回来后才知道有没有子项：有子项才给折叠箭头（矢量扩容后按下标取，不能存引用）
            if ((int)store().nodes.size() > idx + 1) store().nodes[(size_t)idx].foldable = true;
        }
    }
}

// 全量重建：挂载点 + 各自递归子目录（折叠状态在 ModItem 里按 key 存，不受重建影响）
inline void rebuild() {
    ensureLayout();
    store().nodes.clear();
    for (int i = 0; i < kMountCount; i++) {
        Node root;
        root.label    = kMounts[i].label;
        root.key      = kMounts[i].rel;
        root.depth    = 0;
        root.kind     = KIND_ROOT;
        root.parent   = -1;
        root.foldable = false;
        const int idx = (int)store().nodes.size();
        store().nodes.push_back(root);
        scanInto(idx, root.key, 1);
        if ((int)store().nodes.size() > idx + 1) store().nodes[(size_t)idx].foldable = true;
    }
}

// 节流重扫：文件管理页可见时才扫，翻完目录下一帧就跟着变
inline void tickScan() {
    const double now = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (store().scanAt < 0.0 || now - store().scanAt > kScanInterval) {
        store().scanAt = now;
        rebuild();
    }
}

// 折叠判定：key 在 fileClosed 里 = 折叠（缺省全展开）
inline bool isClosed(const modpage::ModItem& item, const std::string& key) {
    return std::find(item.fileClosed.begin(), item.fileClosed.end(), key) != item.fileClosed.end();
}

inline void toggleClosed(modpage::ModItem& item, const std::string& key) {
    auto it = std::find(item.fileClosed.begin(), item.fileClosed.end(), key);
    if (it == item.fileClosed.end()) item.fileClosed.push_back(key);
    else item.fileClosed.erase(it);
}

// 可见行收集（渲染与命中同源）：父链上任一目录折叠 → 本行不可见
// 例外：正在改名的那一行（含刚新建的空壳）整条祖先链强制展开——否则输入框根本画不出来
inline int collectVisible(const modpage::ModItem& item, int* out, int maxRows) {
    int n = 0;
    for (int i = 0; i < (int)store().nodes.size() && n < maxRows; i++) {
        const std::string& key = store().nodes[(size_t)i].key;
        const bool onRenameChain = !store().renamePath.empty() &&
            (store().renamePath == key ||
             (store().renamePath.size() > key.size() && store().renamePath.compare(0, key.size() + 1,
                                                                      key + "/") == 0));
        bool vis = true;
        if (!onRenameChain) {
            for (int p = store().nodes[(size_t)i].parent; p >= 0; p = store().nodes[(size_t)p].parent) {
                if (isClosed(item, store().nodes[(size_t)p].key)) { vis = false; break; }
            }
        }
        if (vis) out[n++] = i;
    }
    return n;
}

// ============================================================
// 几何与配色（逻辑像素；运行时 × g_uiCtx.scale；颜色全走 fg 单源派生）
// ============================================================
constexpr float kHeadH    = 26.0f;   // 标题带高（与设置页同口径）
constexpr float kRowH     = 23.0f;   // 一行高
constexpr float kPadX     = 10.0f;   // 行内左内边距
constexpr float kIndentW  = 15.0f;   // 每级缩进
constexpr float kMarkW    = 14.0f;   // 箭头/图标占位宽（PNG 图标约 13px，留 1px 呼吸）
constexpr float kPx       = 11.5f;   // 行文字号
constexpr float kTitlePx  = 13.0f;   // 标题字号
constexpr float kHintPx   = 10.0f;   // 右侧计数小字
constexpr float kSelA     = 0.10f;   // 选中行底
constexpr float kHoverA   = 0.06f;   // 悬停行底
constexpr float kRootA    = 0.95f;   // 根级文字
constexpr float kDirA     = 0.78f;   // 子目录文字
constexpr float kFileA    = 0.60f;   // 文件文字（叶子最暗）
constexpr float kMarkA    = 0.55f;   // 箭头/图标
constexpr float kLineA    = 0.10f;   // 标题下切割线
constexpr float kTopLineA = 0.08f;   // 顶部切割线
constexpr float kSelBarA  = 0.85f;   // 选中 accent 竖条

// ---- 交互状态（单击锁定 / 双击打开 / 行内重命名）----
constexpr double kDoubleClick = 0.35;   // 双击窗口（秒；同一路径两次按下）

// ---- 进程内剪贴板（复制 / 粘贴）----
// 不用系统剪贴板：这里是「把某个文件/目录粘到某目录」，跟「复制路径文本」是两件事。

inline void invalidate() { store().scanAt = -1.0e9; }   // 强制下次 tickScan 重扫

inline std::string parentOf(const std::string& rel) {
    const size_t p = rel.find_last_of('/');
    return (p == std::string::npos) ? std::string() : rel.substr(0, p);
}

inline bool commitRename(const std::string& v) {
    if (store().renamePath.empty()) return false;
    const std::string from = store().renamePath;
    const bool wasNew = store().renameNew;
    store().renamePath.clear();
    store().renameNew = false;
    g_winMgr.textInput().releaseFocus(store().rename);   // 行内输入已结束，摘焦点

    std::string name = v;
    while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.erase(name.begin());
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();

    const size_t p = from.find_last_of('/');
    const std::string oldName = (p == std::string::npos) ? from : from.substr(p + 1);

    // 空名 = 取消。若这一行是刚新建的空壳，顺手把它删掉（用户口径：
    // 「进入调用重命名，如果调用重命名发现输入空代表取消」）
    if (name.empty()) {
        if (wasNew) {
            fs()->removePath(absPath(from));
            invalidate();
            store().notice = u8"已取消新建";
        } else {
            store().notice = u8"已取消重命名";
        }
        store().noticeNew = true;
        return false;
    }
    // 新建后不改名、直接回车：保留默认名，算成功
    if (name == oldName) {
        if (wasNew) { store().notice = u8"已新建"; store().noticeNew = true; invalidate(); }
        return false;
    }
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
        store().notice = u8"名字里不能带路径分隔符";
        store().noticeNew = true;
        return false;
    }
    const std::string to = parentOf(from) + "/" + name;
    if (fs()->renamePath(absPath(from), absPath(to))) {
        store().notice = u8"已重命名";
        invalidate();
    } else {
        store().notice = u8"重命名失败（可能重名或文件被占用）";
    }
    store().noticeNew = true;
    return true;
}

static const char* const kEmptyHint = u8"空目录";

// 区域 id：按标签下标派生，同一窗口内唯一（每列一个树容器，互不共滚）
inline const char* regionId(int slot) {
    static const char* ids[3] = { "mod_file#0", "mod_file#1", "mod_file#2" };
    return (slot >= 0 && slot < 3) ? ids[slot] : ids[0];
}

// ============================================================
// 行前图标（PNG 单源 · assets/images/icons/white/*.png）
//   文件 = file_text / 目录有子项 = chevron_down|right / 空目录 = folder
//   用户口径（2026-11-22）：「代码画的太丑」→ 一律走图片，禁止自绘拼形状。
// ============================================================
constexpr float kMarkIconRatio = 0.94f;   // 图标边长 ÷ 标记列宽（约 13px，与 23px 行高配比）

// 文件按扩展名挑图标（用户 2026-11-22：lua / 3D / 图片 / 着色器 各自要能看出来）
inline bool endsWithNoCase(const std::string& s, const char* suf) {
    const size_t n = std::strlen(suf);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++) {
        char a = (char)std::tolower((unsigned char)s[s.size() - n + i]);
        char b = (char)std::tolower((unsigned char)suf[i]);
        if (a != b) return false;
    }
    return true;
}

inline const char* fileIconPath(const std::string& name) {
    // 脚本 / 代码
    if (endsWithNoCase(name, ".lua")) return UI_ICON("file_code.png");
    if (endsWithNoCase(name, ".py") || endsWithNoCase(name, ".pyw")) return UI_ICON("file_python.png");
    if (endsWithNoCase(name, ".c") || endsWithNoCase(name, ".h") ||
        endsWithNoCase(name, ".cpp") || endsWithNoCase(name, ".hpp") ||
        endsWithNoCase(name, ".cc") || endsWithNoCase(name, ".hh") ||
        endsWithNoCase(name, ".cs") || endsWithNoCase(name, ".rs"))
        return UI_ICON("file_cpp.png");
    if (endsWithNoCase(name, ".js") || endsWithNoCase(name, ".jsx") ||
        endsWithNoCase(name, ".ts") || endsWithNoCase(name, ".tsx") ||
        endsWithNoCase(name, ".mjs") || endsWithNoCase(name, ".cjs") ||
        endsWithNoCase(name, ".java") || endsWithNoCase(name, ".go") ||
        endsWithNoCase(name, ".sh") || endsWithNoCase(name, ".bat") ||
        endsWithNoCase(name, ".ps1"))
        return UI_ICON("file_code.png");
    // 3D 模型 / 网格 / 材质
    if (endsWithNoCase(name, ".obj") || endsWithNoCase(name, ".fbx") ||
        endsWithNoCase(name, ".gltf") || endsWithNoCase(name, ".glb") ||
        endsWithNoCase(name, ".dae") || endsWithNoCase(name, ".stl") ||
        endsWithNoCase(name, ".3ds") || endsWithNoCase(name, ".blend") ||
        endsWithNoCase(name, ".ply") || endsWithNoCase(name, ".mtl"))
        return UI_ICON("file_3d.png");
    // 图片 / 贴图
    if (endsWithNoCase(name, ".png") || endsWithNoCase(name, ".jpg") ||
        endsWithNoCase(name, ".jpeg") || endsWithNoCase(name, ".bmp") ||
        endsWithNoCase(name, ".tga") || endsWithNoCase(name, ".gif") ||
        endsWithNoCase(name, ".webp") || endsWithNoCase(name, ".dds") ||
        endsWithNoCase(name, ".hdr") || endsWithNoCase(name, ".exr") ||
        endsWithNoCase(name, ".psd"))
        return UI_ICON("file_img.png");
    // 着色器
    if (endsWithNoCase(name, ".glsl") || endsWithNoCase(name, ".vert") ||
        endsWithNoCase(name, ".frag") || endsWithNoCase(name, ".comp") ||
        endsWithNoCase(name, ".geom") || endsWithNoCase(name, ".hlsl") ||
        endsWithNoCase(name, ".shader") || endsWithNoCase(name, ".wgsl") ||
        endsWithNoCase(name, ".spv"))
        return UI_ICON("file_shader.png");
    // 文本 / 配置 / 其它
    return UI_ICON("file_text.png");
}

inline const char* nodeMarkPath(const Node& nd, bool open) {
    if (nd.kind == KIND_FILE) return fileIconPath(nd.label);
    if (nd.foldable) return open ? UI_ICON("chevron_down.png")
                                : UI_ICON("chevron_right.png");
    return UI_ICON("folder.png");
}

inline void drawNodeMark(RenderDevice* dev, const Node& nd, const Rect& mark,
                         bool open, const Color& c) {
    const ImageTex& tex = g_images.load(dev, nodeMarkPath(nd, open), 96);
    if (!tex.ok()) return;
    const float side = mark.size.x * kMarkIconRatio;
    const Rect dst(Vec2(mark.pos.x + (mark.size.x - side) * 0.5f,
                        mark.pos.y + (mark.size.y - side) * 0.5f), Vec2(side, side));
    g_images.draw(dev, tex, dst, c.a, Color(c.r, c.g, c.b, 1.0f));
}

}   // namespace modfile

// ============================================================
// 对外接口
// ============================================================
void renderModFilePanel(RenderDevice* dev, WindowInstance& win, const Rect& area,
                        modpage::ModItem& item, float alpha, int slot) {
    using namespace modfile;
    if (!dev || area.size.x < 2.0f || area.size.y < 2.0f) return;
    tickScan();

    // 默认折叠：文件管理标签首次显示时，整棵树的所有目录（挂载点 + 各级子目录）一并收起，
    // 只露组名一行；用户点一下才逐层展开（之后展开/折叠状态按 key 记住，不再被覆盖）
    if (!item.fileFoldsInit) {
        item.fileFoldsInit = true;
        if (item.fileClosed.empty()) {
            for (const Node& nd : store().nodes)
                if (nd.foldable) item.fileClosed.push_back(nd.key);
        }
    }
    (void)win;

    const float s = g_uiCtx.scale;
    const Color fg = modPageFgColor();
    const ThemeColors& c = currentColors();

    // 骨架与设置页完全一致：顶部切线 → 标题带 → 标题下切线 → 裸区域
    drawRect(dev, Rect(Vec2(area.pos.x, area.pos.y + 2.0f * s), Vec2(area.size.x, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, kTopLineA * alpha));

    const float titleY = area.pos.y + kHeadH * s * 0.5f - 13.0f * s + 3.0f * s;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"文件管理编辑",
                         Rect(Vec2(area.pos.x + 4.0f * s, titleY),
                              Vec2(std::max(0.0f, area.size.x - 120.0f * s), 26.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.95f * alpha), kTitlePx, 0);

    char count[128];
    const bool picking = filepick::multiActive();
    if (picking) {
        // 多选模式的唯一提示位：勾了几个、怎么勾、点哪完成（不另加按钮、不占树区高度）
        snprintf(count, sizeof(count), u8"已选 %d 个 · 双击文件勾选/取消 · 点标题这里完成",
                 filepick::chosenCount());
    } else {
        snprintf(count, sizeof(count), u8"%d 组 · %d 项", kMountCount, (int)store().nodes.size());
    }
    wctl::drawTextScaled(dev, g_uiCtx.font, count,
                         Rect(Vec2(area.pos.x, titleY + 4.0f * s),
                              Vec2(std::max(0.0f, area.size.x - 10.0f * s), 20.0f * s)),
                         Color(picking ? c.accent.r : fg.r, picking ? c.accent.g : fg.g,
                               picking ? c.accent.b : fg.b, (picking ? 0.85f : 0.40f) * alpha),
                         kHintPx, 2);

    const float treeTop = area.pos.y + kHeadH * s;
    drawRect(dev, Rect(Vec2(area.pos.x, treeTop - 1.0f * s), Vec2(area.size.x, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, kLineA * alpha));

    const Rect view(area.pos.x, treeTop, area.size.x, std::max(0.0f, area.size.y - kHeadH * s));
    if (view.size.y < kRowH * s) return;

    const RegionHandle h = g_regions.begin(dev, win, {
        view.pos.x - win.x, view.pos.y - win.y, view.size.x, view.size.y,
        0, regionId(slot), 0 });
    if (!h.valid) return;

    int rows[256];
    const int n = collectVisible(item, rows, 256);
    for (int r = 0; r < n; r++) {
        const int node = rows[r];
        const Node& nd = store().nodes[(size_t)node];
        const float y = h.clipY - h.scrollY + (float)r * (kRowH * s);
        if (y + kRowH * s < h.clipY) continue;          // 视口上方，快跳
        if (y > h.clipY + h.clipH) break;               // 视口下方，截断

        const Rect row(h.clipX, y, h.contentW, kRowH * s);
        const bool sel = (!item.fileSel.empty() && item.fileSel == nd.key);
        const bool hov = (!item.fileHover.empty() && item.fileHover == nd.key);
        const bool picked = (nd.kind == KIND_FILE) && filepick::chosen(nd.key);   // 多选已勾选
        if (sel || hov || picked) {
            const float a = picked ? 0.16f : (sel ? kSelA : kHoverA);
            drawRoundedRect(dev, row, Color(c.accent.r, c.accent.g, c.accent.b, a * alpha), 4.0f * s);
        }
        if (sel) {
            drawRect(dev, Rect(Vec2(row.pos.x + 2.0f * s, row.pos.y + 5.0f * s),
                               Vec2(2.0f * s, row.size.y - 10.0f * s)),
                     Color(c.accent.r, c.accent.g, c.accent.b, kSelBarA * alpha));
        }

        const float ind = kPadX * s + (float)nd.depth * (kIndentW * s);
        const Rect mark(row.pos.x + ind, row.pos.y, kMarkW * s, row.size.y);
        drawNodeMark(dev, nd, mark, !isClosed(item, nd.key),
                     Color(fg.r, fg.g, fg.b, kMarkA * alpha));

        const float tx = mark.pos.x + mark.size.x + 6.0f * s;
        // 行内重命名：正在改的这行，文字位置换成输入框（其余行照常）
        if (store().renamePath == nd.key) {
            const Rect editBox(Vec2(tx - 4.0f * s, row.pos.y + 1.0f * s),
                               Vec2(std::max(80.0f * s, row.pos.x + row.size.x - tx - 6.0f * s),
                                    row.size.y - 2.0f * s));
            wctl::drawInput(dev, editBox, store().rename.buf.c_str(), "",
                            store().rename.focused, g_winMgr.textInput().caretOn(),
                            alpha, kPx, store().rename.focused ? store().rename.caret : -1);
            continue;
        }
        const float ta = picked ? 1.0f
                       : ((nd.kind == KIND_ROOT) ? kRootA : (nd.kind == KIND_FILE ? kFileA : kDirA));
        wctl::drawTextScaled(dev, g_uiCtx.font, nd.label.c_str(),
                             Rect(Vec2(tx, row.pos.y), Vec2(std::max(0.0f, row.pos.x + row.size.x - tx), row.size.y)),
                             picked ? Color(c.accent.r, c.accent.g, c.accent.b, ta * alpha)
                                    : Color(fg.r, fg.g, fg.b, ta * alpha), kPx, 0);
        if (picked) {
            // 已勾选的行尾打一个对勾（文本，不新做图标）
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"✓",
                                 Rect(Vec2(row.pos.x, row.pos.y),
                                      Vec2(std::max(0.0f, row.size.x - kPadX * s), row.size.y)),
                                 Color(c.accent.r, c.accent.g, c.accent.b, 0.95f * alpha), kPx, 2);
        }
    }

    if (n == 0) {   // 三个挂载点都扫不到（不可能是 0，兜底一行提示）
        wctl::drawTextScaled(dev, g_uiCtx.font, kEmptyHint,
                             Rect(Vec2(h.clipX + kPadX * s, h.clipY),
                                  Vec2(std::max(0.0f, h.clipW - 2.0f * kPadX * s), kRowH * s)),
                             Color(fg.r, fg.g, fg.b, 0.40f * alpha), kPx, 0);
    }

    g_regions.end(dev, h, (float)n * (kRowH * s));
}

bool clickModFilePanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot, std::string* outFile) {
    using namespace modfile;
    tickScan();
    const float s = g_uiCtx.scale;
    const float treeTop = area.pos.y + kHeadH * s;
    // 多选模式：点顶部标题带 = 完成（把勾选的交出去）。标题带平时不可点，不误触树区
    if (filepick::multiActive() && area.contains(m) && m.y < treeTop) {
        filepick::finish();
        return true;
    }
    if (m.y < treeTop || !area.contains(m)) return false;

    int rows[256];
    const int n = collectVisible(item, rows, 256);
    const float scroll = g_regions.getScroll(win.id, regionId(slot));
    const float rel = m.y - treeTop + scroll;
    const int r = (int)(rel / (kRowH * s));
    if (r < 0 || r >= n) return false;

    const Node& nd = store().nodes[(size_t)rows[r]];
    item.fileSel = nd.key;

    // 行内重命名中又点这一行：重新聚焦并定位光标（失败保留输入框时用得上）
    if (!store().renamePath.empty() && store().renamePath == nd.key) {
        const float ind = kPadX * s + (float)nd.depth * (kIndentW * s);
        const float tx = area.pos.x + ind + kMarkW * s + 6.0f * s;
        const Rect editBox(Vec2(tx - 4.0f * s, m.y - kRowH * s * 0.5f),
                           Vec2(std::max(80.0f * s, area.pos.x + area.size.x - tx - 6.0f * s),
                                kRowH * s));
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, store().rename);
        g_winMgr.textInput().placeCaret(store().rename, editBox, m.x);
        return true;
    }

    // 双击判定（同一路径 kDoubleClick 内第二次按下）
    const double t = nowSec();
    const bool dbl = (nd.key == store().lastPath && (t - store().lastAt) < kDoubleClick);
    store().lastPath = nd.key;
    store().lastAt = t;

    if (nd.kind == KIND_FILE) {
        // 用户口径：**单击 = 锁定选中**，**双击 = 打开**（新建文件内容标签）
        if (dbl && outFile) *outFile = nd.key;
        return true;
    }
    if (nd.foldable) toggleClosed(item, nd.key);   // 目录行：一次按下即展开/折叠（选中同时留下）
    return true;
}

void hoverModFilePanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot) {
    using namespace modfile;
    tickScan();
    item.fileHover.clear();
    const float s = g_uiCtx.scale;
    const float treeTop = area.pos.y + kHeadH * s;
    if (!area.contains(m) || m.y < treeTop) return;

    int rows[256];
    const int n = collectVisible(item, rows, 256);
    const float scroll = g_regions.getScroll(win.id, regionId(slot));
    const float rel = m.y - treeTop + scroll;
    const int r = (int)(rel / (kRowH * s));
    if (r >= 0 && r < n) item.fileHover = store().nodes[(size_t)rows[r]].key;
}

// ============================================================
// 右键命中（上下文菜单入口）+ 行内重命名 + 提示取用
// ============================================================
bool rightClickModFilePanel(WindowInstance& win, const Rect& area, const Vec2& m,
                            modpage::ModItem& item, int slot, std::string* outPath,
                            bool* outIsDir, bool* outRoot) {
    using namespace modfile;
    tickScan();
    const float s = g_uiCtx.scale;
    const float treeTop = area.pos.y + kHeadH * s;
    if (!area.contains(m) || m.y < treeTop) return false;

    int rows[256];
    const int n = collectVisible(item, rows, 256);
    const float scroll = g_regions.getScroll(win.id, regionId(slot));
    const int r = (int)((m.y - treeTop + scroll) / (kRowH * s));
    if (r < 0 || r >= n) return false;

    const Node& nd = store().nodes[(size_t)rows[r]];
    // 三个挂载点（内核框架 / 编辑模组 / 下载模组）也要能右键：
    // 用户口径 2026-11-22「文件夹右键无法打开【新建文件夹 新建文件 删除 重命名 复制 粘贴 打开
    // 复制相对路径 复制绝对路径】」—— 根是唯一稳定可见的目录行，完全没菜单等于功能缺失。
    // 根不给「删除/重命名/复制/打开/在N区域打开」，只给新建·粘贴·复制路径（菜单侧按 outRoot 灰掉）。
    const bool isRoot = (nd.kind == KIND_ROOT);
    item.fileSel = nd.key;
    if (outPath) *outPath = nd.key;
    if (outIsDir) *outIsDir = true;                  // 根一律当目录（新建落它内部、可粘进去）
    if (outRoot) *outRoot = isRoot;
    return true;
}

void modFileBeginRename(WindowInstance& win, const std::string& path, bool burnIfEmpty) {
    using namespace modfile;
    if (path.empty()) return;
    const size_t p = path.find_last_of('/');
    const std::string name = (p == std::string::npos) ? path : path.substr(p + 1);

    store().renamePath = path;
    store().renameNew  = burnIfEmpty;
    // 新建的空壳：输入框留空、用灰字提示默认名，用户直接打字即可；回车空名 = 取消新建
    store().rename.buf  = burnIfEmpty ? std::string() : name;
    store().rename.orig = burnIfEmpty ? std::string() : name;
    store().rename.caret = (int)store().rename.buf.size();
    store().rename.placeholder = burnIfEmpty ? name : "";
    store().rename.multiline = false;
    store().rename.maxBytes = 255;
    store().rename.filter = TEXT_ANY;
    store().rename.onCommit = [](const std::string& v) { modfile::commitRename(v); };
    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, store().rename);   // 直接可打字
}

// ============================================================
// 新建 / 复制 / 粘贴（右键菜单那三项的落地；全项目只这里碰盘）
// ============================================================

bool modFileIsMountRoot(const std::string& rel) {
    for (int i = 0; i < modfile::kMountCount; i++)
        if (rel == modfile::kMounts[i].rel) return true;
    return false;
}

// 工作区下拉要的是「编辑模组」下的真实模组目录名（内核框架只有一个，下载模组不出现在下拉里）
int modFileListChildDirs(const std::string& rel, std::vector<std::string>& out) {
    out.clear();
    std::vector<plat::FsEntry> entries;
    if (!modfile::fs()->listDir(assetPath(rel.c_str()), entries)) return 0;
    for (const plat::FsEntry& e : entries)
        if (e.dir) out.push_back(e.name);
    return (int)out.size();
}

// 目标行若是文件，新东西落在它的父目录里；若是目录就落在它内部
inline std::string childDirOf(const std::string& target, bool targetIsDir) {
    using namespace modfile;
    return targetIsDir ? target : parentOf(target);
}

// 目录里取一个不撞名的名字（文件保留扩展名：「a.lua」→「a (2).lua」）
inline std::string uniqueName(const std::string& dirRel, const std::string& base, bool folder) {
    using namespace modfile;
    const auto join = [&](const std::string& n) {
        return dirRel.empty() ? n : dirRel + "/" + n;
    };
    std::string name = base;
    for (int n = 2; n <= 99 && fs()->exists(absPath(join(name))); n++) {
        if (folder) {
            name = base + " (" + std::to_string(n) + ")";
        } else {
            const size_t dot = base.find_last_of('.');
            if (dot == std::string::npos || dot == 0 || dot + 1 >= base.size())
                name = base + " (" + std::to_string(n) + ")";
            else
                name = base.substr(0, dot) + " (" + std::to_string(n) + ")" + base.substr(dot);
        }
    }
    return join(name);
}

bool modFileMakeChild(const std::string& target, bool targetIsDir, bool folder,
                      std::string& outPath) {
    using namespace modfile;
    outPath.clear();
    const std::string dir = childDirOf(target, targetIsDir);
    const std::string base = folder ? std::string(u8"新建文件夹") : std::string(u8"新建文件.txt");
    const std::string rel = uniqueName(dir, base, folder);
    const bool ok = folder ? fs()->createDir(absPath(rel)) : fs()->createFile(absPath(rel));
    if (!ok) {
        store().notice = folder ? u8"新建文件夹失败（可能重名或无权限）" : u8"新建文件失败（可能重名或无权限）";
        store().noticeNew = true;
        return false;
    }
    invalidate();
    outPath = rel;
    return true;
}

void modFileSetClip(const std::string& path, bool isDir, bool cut) {
    modfile::store().clipPath  = path;
    modfile::store().clipIsDir = isDir;
    modfile::store().clipCut   = cut;
    modfile::store().notice = std::string(cut ? u8"已剪切：" : u8"已复制：") + path;
    modfile::store().noticeNew = true;
}

// 路径是不是目录（优先用当前扫描结果，未扫到就探一次盘）
bool modFileIsDirPath(const std::string& rel) {
    using namespace modfile;
    for (const Node& nd : store().nodes) {
        if (nd.key == rel) return nd.kind != KIND_FILE;
    }
    std::vector<plat::FsEntry> probe;
    return fs()->listDir(absPath(rel), probe);
}

bool modFileClipHasData() {
    return !modfile::store().clipPath.empty();
}

bool modFilePaste(const std::string& target, bool targetIsDir, std::string& outNotice) {
    using namespace modfile;
    if (store().clipPath.empty()) { outNotice = u8"剪贴板为空"; return false; }
    const std::string src = store().clipPath;
    // 不能粘到自己里面：目标是源本身、或是源目录的子目录 —— 都会自己复制自己，直接拒
    const bool intoSelf = store().clipIsDir && !target.empty() &&
        (target == src ||
         (target.size() > src.size() && target.compare(0, src.size() + 1, src + "/") == 0));
    if (intoSelf) {
        outNotice = u8"不能粘到自己（或自己的子目录）里";
        return false;
    }
    const std::string dir = childDirOf(target, targetIsDir);
    const size_t p = src.find_last_of('/');
    const std::string name = (p == std::string::npos) ? src : src.substr(p + 1);
    const std::string dst = uniqueName(dir, name, store().clipIsDir);
    if (!fs()->copyPath(absPath(src), absPath(dst))) {
        outNotice = u8"粘贴失败（可能目标已满或被占用）";
        return false;
    }
    invalidate();
    const size_t q = dst.find_last_of('/');
    const std::string dstName = (q == std::string::npos) ? dst : dst.substr(q + 1);
    if (store().clipCut) {
        // 剪切：副本落地后再删源（顺序反了就等于先删后拷，失败即丢文件）
        const bool removed = fs()->removePath(absPath(src));
        store().clipCut = false;
        store().clipPath.clear();          // 剪切只能粘一次
        invalidate();
        outNotice = removed ? (std::string(u8"已剪切到：") + dstName)
                            : (std::string(u8"已粘贴：") + dstName + u8"（源删除失败，原件仍在）");
        return true;
    }
    outNotice = std::string(u8"已粘贴：") + dstName;
    return true;
}

// 粘贴到「锁定项所在目录」：锁的是目录 → 粘进该目录；锁的是文件 → 粘到其父目录
// （文件管理器的常规语义：粘贴总是落在当前所在的文件夹，不是落在文件里）
bool modFilePasteToSel(const std::string& sel, bool selIsDir, std::string& outNotice) {
    if (sel.empty()) { outNotice = u8"没有选中的文件或目录"; return false; }
    std::string target = sel;
    if (!selIsDir) {
        const size_t p = sel.find_last_of('/');
        target = (p == std::string::npos) ? std::string() : sel.substr(0, p);
    }
    if (target.empty()) { outNotice = u8"该位置不支持粘贴"; return false; }
    return modFilePaste(target, true, outNotice);
}

// 展开并选中某路径：右键菜单里「打开 / 在 N 区域打开」落到目录上时的语义 = 把它展开
// （目录不能被塞进文件内容标签页，所以不建标签、只动树的折叠状态）
void modFileReveal(modpage::ModItem& item, const std::string& path) {
    using namespace modfile;
    if (path.empty()) return;
    tickScan();
    std::string k = path;
    while (!k.empty()) {
        auto it = std::find(item.fileClosed.begin(), item.fileClosed.end(), k);
        if (it != item.fileClosed.end()) item.fileClosed.erase(it);
        const size_t p = k.find_last_of('/');
        if (p == std::string::npos) break;
        k = k.substr(0, p);
    }
    item.fileSel = path;
}

bool modFileTakeNotice(std::string& out) {
    if (!modfile::store().noticeNew) return false;
    out = modfile::store().notice;
    modfile::store().noticeNew = false;
    modfile::store().notice.clear();
    return true;
}

}   // namespace ui

