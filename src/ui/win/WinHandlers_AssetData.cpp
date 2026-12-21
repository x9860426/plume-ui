// 资源数据窗（handler_theme_data / handler_font_data）—— 2026-12-14 新增
//
// 用户口径：「设置的外观和字体也打开临时数据窗口悬浮窗」「打开后详细编辑、查看和更换」
//   「删磁盘上的文件」「跨平台：系统文件对话框/安卓跳转麻烦，干脆在项目内解决」。
// 参照物 = 进阶光影·数据窗（handler_shader_data）：系统标题栏 + 列表 + 底部按钮条，
// 底板/描边/阴影/关闭钮全由 WindowConfig 画，这里只画列表与按钮。
//
// 一个实现供两扇窗（主题 / 字体），差别只在「数据源」这一层 —— 不为第二种资源再抄一份列表窗。
//
// 分工（单源，谁都不许另写一套）：
//   主题枚举 = kernel::themeNames/themeCount/themeIndex；换 = kernel::switchThemeByUser（唯一写路径）
//   主题文件 = ui::ThemeFileOf（槽位⇄文件的唯一登记处）；重扫 = ui::RescanThemes
//   字体枚举 = ui::uifont::list / rescan；换 = ui::uifont::applySystem（写 system.txt + 整界面重载）
//   枚举磁盘 = ui::listFiles（唯一入口）      删文件 = ui::removeFile（唯一删除入口）
//   复制进目录 = plat::IFileSystem::copyPath  改名 = IFileSystem::renamePath
//   挑文件 = ui::filepick（项目内可视化选择，不开系统对话框：跨平台的用户口径）
//   滚动/裁剪/滚动条 = RegionSystem          行内输入 = TextInputSystem（不自己处理按键）
//   提示只写窗底状态行（say，4 秒淡出），不再另弹 toast：同一件事只在一处说
#include "WinHandlers.h"
#include "WinControls.h"
#include "RegionSystem.h"
#include "TextInputSystem.h"
#include "WindowButtons.h"
#include "UiContext.h"
#include "UiTime.h"
#include "WindowManager.h"
#include "FilePick.h"
#include "../Element.h"
#include "../Theme.h"
#include "UiFonts.h"
#include "UiKernelApi.h"
#include "core/Assets.h"
#include "core/Log.h"
#include "platform/iface/IFileSystem.hpp"
#include "platform/iface/IFileDialog.hpp"
#include "platform/iface/PlatformCaps.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace ui {
namespace assetdata {

// ---- 两种资源（同一套窗，只换数据源）----
enum Kind { KIND_THEME = 0, KIND_FONT = 1, KIND_COUNT };

constexpr const char* kThemeDirRel = "themes";             // exe 同级：用户主题目录
constexpr const char* kFontDirRel  = "assets/fonts";       // 字体目录（uifont 的单源目录）
constexpr const char* kThemeExt    = ".json";
constexpr const char* kFontExt     = ".ttf,.otf";

// ---- 版式（与进阶光影·数据窗同一套比例，不另立一套）----
constexpr float kPadX   = 12.0f;
constexpr float kPadY   = 8.0f;
constexpr float kRowH   = 30.0f;
constexpr float kFootH  = 36.0f;
constexpr float kBtnW   = 76.0f;
constexpr float kBtnH   = 26.0f;
constexpr float kNamePx = 12.0f;
constexpr float kMetaPx = 10.0f;
constexpr float kZebraA = 0.055f;
constexpr float kHoverA = 0.10f;
constexpr float kLineA  = 0.12f;
constexpr float kNameA  = 0.92f;
constexpr float kMetaA  = 0.62f;
constexpr float kBtnPx  = 12.0f;
constexpr float kScanInterval = 0.60f;

const char* regionId(Kind k) { return k == KIND_THEME ? "theme_data#list" : "font_data#list"; }

struct Asset {
    std::string name;     // 显示名（主题名 / 字体文件名去扩展名）
    std::string file;     // 文件绝对路径（空 = 内置主题，没有文件）
    std::string rel;      // 字体专用：资源相对路径（uifont 认这个）
    long long   bytes = -1;
    bool builtin = false; // 内置主题（不落文件、不能删/改名）
    int  themeIndex = -1; // 主题专用：kernel 索引
    bool current = false;
};

struct St {
    std::vector<Asset> items;
    double scanAt = -1.0e9;
    int hoverRow = -1;
    int hoverBtn = -1;
    int selRow = -1;             // 选中（更换 / 导出 / 改昵称 / 删除的对象）
    int delRow = -1;             // 删除待确认：第一次点「删除」只记下这是哪一行
    double delAt = -1.0e9;
    std::string msg;             // 窗底状态行
    double msgAt = -1.0e9;
    bool renaming = false;       // 行内改名中
    int  renRow = -1;
    bool pendingCommit = false;  // 输入框刚提交（下一帧落地）
    EditText edit;
};

static St g_st[KIND_COUNT];
static std::map<std::string, long long> g_sizeCache;   // 文件大小缓存（字体十几 MB，不能每 0.6 秒读一遍）

// 底栏按钮：删除不再是行尾小 ×（用户口径：「删除下面按钮啊，删除要 2 次确定」），
// 收进底栏与导入/导出/改昵称/刷新并列，点两次才动手。
enum Btn { B_IMPORT = 0, B_EXPORT = 1, B_RENAME = 2, B_DELETE = 3, B_REFRESH = 4, B_COUNT };
static const char* const kBtnLabel[B_COUNT] = { u8"导入", u8"导出", u8"改昵称", u8"删除", u8"刷新" };
static const char* const kBtnLabelDel = u8"确认删除";

// 导出目录（项目内固定落点，不开系统对话框：跨平台的用户口径）。
// 用户自己知道去哪找：设置页不再有「打开目录」按钮，所以导出后状态行把完整路径写出来。
constexpr const char* kExportDirRel = "userdata/export";

inline std::string baseName(const std::string& p) {
    const size_t s = p.find_last_of("/\\");
    return (s == std::string::npos) ? p : p.substr(s + 1);
}

// 去首尾空白（昵称输入用：用户手滑敲个空格不该存进名字里）
inline std::string trimCopy(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
    return s.substr(b, e - b);
}

inline void say(Kind k, const std::string& m) { g_st[k].msg = m; g_st[k].msgAt = nowSec(); }

// 文件大小：读一遍取字节数（缓存；同一路径只读一次）
inline long long sizeOf(const std::string& abs) {
    if (abs.empty()) return -1;
    auto it = g_sizeCache.find(abs);
    if (it != g_sizeCache.end()) return it->second;
    std::string data;
    long long n = readFileUtf8(abs.c_str(), data) ? (long long)data.size() : -1;
    g_sizeCache[abs] = n;
    return n;
}

inline void humanSize(long long b, char* buf, size_t cap) {
    if (b < 0) { std::snprintf(buf, cap, u8"—"); return; }
    if (b < 1024) std::snprintf(buf, cap, "%lld B", b);
    else if (b < 1024 * 1024) std::snprintf(buf, cap, "%.1f KB", (double)b / 1024.0);
    else std::snprintf(buf, cap, "%.1f MB", (double)b / (1024.0 * 1024.0));
}

// ---- 数据源：主题 = kernel 表 + ThemeFileOf（槽位⇄文件唯一登记处）----
inline void scanThemes(std::vector<Asset>& out) {
    out.clear();
    const int n = kernel::themeCount();
    const int cur = kernel::themeIndex();
    const char* const* names = kernel::themeNames();
    for (int i = 0; i < n; i++) {
        Asset a;
        a.themeIndex = i;
        a.name = (names && names[i]) ? names[i] : std::string(u8"—");
        a.file = ThemeFileOf(i);
        a.builtin = a.file.empty();
        a.bytes = a.builtin ? -1 : sizeOf(a.file);
        a.current = (i == cur);
        out.push_back(std::move(a));
    }
}

// ---- 数据源：字体 = uifont 表（唯一扫描处）+ systemRel 判当前 ----
inline void scanFonts(std::vector<Asset>& out) {
    out.clear();
    const std::vector<uifont::Entry>& fl = uifont::list();
    const std::string cur = uifont::systemRel();
    for (const uifont::Entry& e : fl) {
        Asset a;
        a.name = e.name;
        a.rel = e.rel;
        a.file = assetPath(e.rel.c_str());
        a.bytes = sizeOf(a.file);
        a.current = (e.rel == cur);
        out.push_back(std::move(a));
    }
}

inline void rescan(Kind k) {
    St& st = g_st[k];
    st.scanAt = nowSec();
    if (k == KIND_THEME) scanThemes(st.items); else scanFonts(st.items);
    if (st.selRow >= (int)st.items.size()) st.selRow = -1;
    if (st.delRow >= (int)st.items.size()) st.delRow = -1;
}

inline void tickScan(Kind k) {
    St& st = g_st[k];
    if (st.scanAt < 0.0 || nowSec() - st.scanAt > kScanInterval) rescan(k);
}

// ---- 操作：更换（设为当前）----
inline void applyItem(Kind k, int row) {
    St& st = g_st[k];
    if (row < 0 || row >= (int)st.items.size()) return;
    const Asset& a = st.items[(size_t)row];
    st.selRow = row;
    if (a.current) { say(k, u8"这已经是当前使用的了"); return; }
    if (k == KIND_THEME) {
        // 换主题唯一写路径：switchThemeByUser（内部 setCurrentTheme + 弹「切换成功」提示）
        const bool ok = kernel::switchThemeByUser(a.themeIndex);
        say(k, ok ? (std::string(u8"已切换：") + a.name) : (std::string(u8"切换失败：") + a.name));
    } else {
        const bool ok = uifont::applySystem(a.rel);
        say(k, ok ? (std::string(u8"已切换：") + a.name) : (std::string(u8"切换失败：") + a.name));
    }
    st.scanAt = -1.0e9;   // 当前标记变了，下一帧重扫
}

// ---- 操作：删除（真删磁盘文件；当前在用的先切回默认再删）----
inline bool deleteItem(Kind k, int row) {
    St& st = g_st[k];
    if (row < 0 || row >= (int)st.items.size()) return false;
    const Asset a = st.items[(size_t)row];      // 拷贝：删完 items 会重扫
    if (a.builtin || a.file.empty()) { say(k, u8"内置项没有文件，删不了"); return false; }
    if (a.current) {
        // 正在用的先切回默认，再删文件（用户口径：删当前要先把界面切回去，不能留个悬空引用）
        if (k == KIND_THEME) kernel::setThemeIndex(0);
        else uifont::applySystem(std::string());
    }
    if (!removeFile(a.file)) { say(k, std::string(u8"删除失败：") + a.name); return false; }
    g_sizeCache.erase(a.file);
    if (k == KIND_THEME) { RescanThemes(); } else { uifont::rescan(); }
    st.selRow = -1;
    st.scanAt = -1.0e9;
    say(k, std::string(u8"已删除：") + a.name);
    UI_LOG_INFO("[assetdata] 删除 %s", a.name.c_str());
    return true;
}

// ---- 操作：把挑好的一批文件复制进目标目录（系统选择器和项目内挑选共用这一份）----
inline void copyInto(Kind k, const std::string& dirRel, const std::vector<std::string>& srcs) {
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) { say(k, u8"导入失败：没有文件系统"); return; }
    const std::string dstDir = assetPath(dirRel.c_str());
    fs->ensureDir(dstDir);
    int ok = 0, skip = 0;
    for (const std::string& src : srcs) {
        const std::string dst = dstDir + "/" + baseName(src);
        if (src == dst) { ++skip; continue; }                 // 已经在目标目录里
        if (fs->exists(dst)) { ++skip; continue; }            // 同名不覆盖，防手滑
        if (fs->copyPath(src, dst)) ++ok; else ++skip;
    }
    if (k == KIND_THEME) RescanThemes(); else uifont::rescan();
    g_st[k].scanAt = -1.0e9;
    char buf[96];
    std::snprintf(buf, sizeof(buf), u8"导入 %d 个%s", ok, skip ? u8"（有同名跳过）" : "");
    say(k, buf);
    UI_LOG_INFO("[assetdata] %s 导入 %d 个，跳过 %d 个", dirRel.c_str(), ok, skip);
}

// ---- 操作：导入（用户口径：Win 走系统文件管理器，安卓走系统申请）----
// 桌面：plat::IFileDialog::pickOpenMulti —— 系统多选，取消就是取消，不偷偷换别的选择器。
// 安卓：SAF（ACTION_OPEN_DOCUMENT）要 Java Activity 接 onActivityResult，本工程 Android 侧
//       是纯 NativeActivity、一行 Java 都没有，暂时退回项目内文件树（ui::filepick），
//       真接 SAF 得单独补 Java + JNI 那一摊，不能在这里假装支持。
inline void importFiles(Kind k) {
    const std::string dirRel = (k == KIND_THEME) ? std::string(kThemeDirRel) : std::string(kFontDirRel);
    const char* desc = (k == KIND_THEME) ? u8"主题文件 (*.json)" : u8"字体文件 (*.ttf;*.otf)";
    const char* pat  = (k == KIND_THEME) ? "*.json" : "*.ttf;*.otf";

    if constexpr (!plat::kIsAndroid) {
        plat::IFileDialog* dlg = plat::createFileDialog();
        std::vector<std::string> picked;
        plat::FileDialogFilter filter{desc, pat};
        if (!dlg || !dlg->pickOpenMulti(picked, u8"选择要导入的文件（可多选）", filter)) {
            say(k, u8"导入已取消");
            return;
        }
        copyInto(k, dirRel, picked);
        return;
    } else {
        const std::string exts = (k == KIND_THEME) ? std::string(kThemeExt) : std::string(kFontExt);
        plat::IFileSystem* fs = plat::createFileSystem();
        if (fs) fs->ensureDir(assetPath(dirRel.c_str()));
        filepick::beginMulti(exts, [k, dirRel](const std::vector<std::string>& rels) {
            std::vector<std::string> abs;
            abs.reserve(rels.size());
            for (const std::string& rel : rels) abs.push_back(assetPath(rel.c_str()));
            copyInto(k, dirRel, abs);
        });
        say(k, u8"在文件管理里挑要导入的文件（可多选）");
        return;
    }
}

// ---- 操作：导出（把选中项的文件复制到 userdata/export，同名自动加时间戳后缀）----
inline void exportItem(Kind k) {
    St& st = g_st[k];
    if (st.selRow < 0 || st.selRow >= (int)st.items.size()) { say(k, u8"先点一行选中，再点「导出」"); return; }
    const Asset& a = st.items[(size_t)st.selRow];
    if (a.builtin || a.file.empty()) { say(k, u8"内置项没有文件，导不出"); return; }
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) { say(k, u8"导出失败：没有文件系统"); return; }
    const std::string dir = assetPath(kExportDirRel);
    fs->ensureDir(dir);

    const std::string fn = baseName(a.file);
    const size_t dot = fn.find_last_of('.');
    const std::string stem = (dot == std::string::npos) ? fn : fn.substr(0, dot);
    const std::string ext  = (dot == std::string::npos) ? std::string() : fn.substr(dot);
    std::string dst = dir + "/" + fn;
    if (fs->exists(dst)) {                       // 同名不覆盖：加 (2)(3)… 后缀，导几次都留得下
        for (int n = 2; n < 1000; n++) {
            char suf[16];
            std::snprintf(suf, sizeof(suf), "(%d)", n);
            const std::string probe = dir + "/" + stem + suf + ext;
            if (!fs->exists(probe)) { dst = probe; break; }
        }
    }
    if (!fs->copyPath(a.file, dst)) { say(k, std::string(u8"导出失败：") + fn); return; }
    say(k, std::string(u8"已导出到 ") + kExportDirRel + "/" + baseName(dst));
    UI_LOG_INFO("[assetdata] 导出 %s -> %s", a.name.c_str(), dst.c_str());
}

// ---- 操作：行内改**昵称**（显示名）----
// 用户口径（2026-12-14）：「重命名怎么重命名 ID，不应该昵称吗」——名字归名字、文件归文件：
//   · 主题：改 JSON 里的 "name"，文件名（= ID）不动；
//   · 字体：写昵称表 assets/fonts/names.txt，文件名（system.txt 认的 ID）不动。
// 所以这里既不 rename 文件、也不会让别处记着的路径失效。
inline void beginRename(Kind k, WindowInstance& win) {
    St& st = g_st[k];
    if (st.selRow < 0 || st.selRow >= (int)st.items.size()) { say(k, u8"先点一行选中，再点「改昵称」"); return; }
    const Asset& a = st.items[(size_t)st.selRow];
    if (a.builtin || a.file.empty()) { say(k, u8"内置项没有文件，改不了昵称"); return; }
    st.renaming = true;
    st.renRow = st.selRow;
    st.pendingCommit = false;
    st.edit.buf = a.name;                        // 预填当前**昵称**（不是文件名）
    st.edit.orig = st.edit.buf;
    st.edit.placeholder = u8"新昵称（只改显示名，文件名不动）";
    st.edit.maxBytes = 96;
    st.edit.filter = TEXT_ANY;
    st.edit.multiline = false;
    st.edit.caret = (int)st.edit.buf.size();
    st.edit.onCommit = [k](const std::string&) { g_st[k].pendingCommit = true; };
    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.edit);
    say(k, u8"改昵称：回车确认，Esc 取消（文件名 / ID 不变）");
}

// 落地昵称：只写「名字」，不碰文件名
inline void commitRename(Kind k) {
    St& st = g_st[k];
    st.pendingCommit = false;
    if (!st.renaming || st.renRow < 0 || st.renRow >= (int)st.items.size()) { st.renaming = false; return; }
    const Asset a = st.items[(size_t)st.renRow];
    const std::string raw = st.edit.buf;
    st.renaming = false;
    st.renRow = -1;
    g_winMgr.textInput().releaseFocus(st.edit);

    const std::string nick = trimCopy(raw);
    if (nick.empty()) { say(k, u8"昵称不能空（原名保留）"); return; }
    if (nick == a.name) { say(k, u8"昵称没变"); return; }

    if (k == KIND_THEME) {
        if (!SetThemeName(a.themeIndex, nick)) { say(k, std::string(u8"改昵称失败：") + a.name); return; }
        RescanThemes();                          // 名称表重读，下拉/读数和这里一起变
    } else {
        if (!uifont::setDisplayName(a.rel, nick)) { say(k, std::string(u8"改昵称失败：") + a.name); return; }
    }
    st.scanAt = -1.0e9;
    say(k, std::string(u8"已改昵称：") + nick + u8"（文件名不变）");
    UI_LOG_INFO("[assetdata] 改昵称 %s -> %s", a.name.c_str(), nick.c_str());
}

// ---- 版式几何（绘制/命中共用一份）----
struct Layout {
    Rect area;
    Rect list;
    Rect btn[B_COUNT];
};

inline Layout layout(const WindowInstance& win) {
    const float s = g_uiCtx.scale;
    const float titleH = win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f;
    Layout L;
    L.area = Rect(Vec2(win.x, win.y), Vec2(win.w, win.h));
    const float top    = win.y + titleH + kPadY * s;
    const float bottom = win.y + win.h - kPadY * s;
    const float footY  = bottom - kFootH * s;
    L.list = Rect(Vec2(win.x + kPadX * s, top),
                  Vec2(std::max(0.0f, win.w - kPadX * 2.0f * s),
                       std::max(0.0f, footY - top - 4.0f * s)));
    const float by = footY + (kFootH * s - kBtnH * s) * 0.5f;
    for (int i = 0; i < B_COUNT; i++) {
        L.btn[i] = Rect(Vec2(win.x + kPadX * s + (float)i * (kBtnW + 8.0f) * s, by),
                        Vec2(kBtnW * s, kBtnH * s));
    }
    return L;
}

}  // namespace assetdata

// ============================================================
// 对外：两扇窗共用一份实现
// ============================================================
namespace {

using namespace assetdata;

void renderData(Kind k, RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    St& st = g_st[k];
    tickScan(k);
    // 输入框失去焦点（Esc / 点别处）→ 本次改名作废，不留半开状态
    if (st.renaming && !g_winMgr.textInput().focused(st.edit) && !st.pendingCommit) {
        st.renaming = false;
        st.renRow = -1;
    }

    const float s = g_uiCtx.scale;
    const Layout L = layout(win);
    const ThemeColors& c = currentColors();
    const Color fg = c.text;                 // 本窗底板由系统画（浅色），字色跟主题正文色
    const Color accent = c.accent;

    if (L.list.size.y >= kRowH * s) {
        const RegionHandle h = g_regions.begin(dev, win, {
            L.list.pos.x - win.x, L.list.pos.y - win.y, L.list.size.x, L.list.size.y,
            0, regionId(k), 0 });
        if (h.valid) {
            for (int r = 0; r < (int)st.items.size(); r++) {
                const Asset& it = st.items[(size_t)r];
                const float y = h.clipY - h.scrollY + (float)r * (kRowH * s);
                if (y + kRowH * s < h.clipY) continue;
                if (y > h.clipY + h.clipH) break;

                const Rect row(h.clipX, y, h.contentW, kRowH * s);
                const bool hov = (r == st.hoverRow);
                const bool sel = (r == st.selRow);

                if (it.current) {
                    drawRoundedRect(dev, Rect(Vec2(row.pos.x, row.pos.y + 1.0f * s),
                                              Vec2(row.size.x, row.size.y - 2.0f * s)),
                                    Color(accent.r, accent.g, accent.b, 0.10f * alpha), 4.0f * s);
                    drawRoundedRect(dev, Rect(Vec2(row.pos.x + 2.0f * s, row.pos.y + 5.0f * s),
                                              Vec2(3.0f * s, row.size.y - 10.0f * s)),
                                    Color(accent.r, accent.g, accent.b, 0.85f * alpha), 2.0f * s);
                } else if (sel) {
                    drawRoundedRect(dev, Rect(Vec2(row.pos.x, row.pos.y + 1.0f * s),
                                              Vec2(row.size.x, row.size.y - 2.0f * s)),
                                    Color(accent.r, accent.g, accent.b, 0.16f * alpha), 4.0f * s);
                } else if (hov) {
                    drawRoundedRect(dev, Rect(Vec2(row.pos.x, row.pos.y + 1.0f * s),
                                              Vec2(row.size.x, row.size.y - 2.0f * s)),
                                    Color(accent.r, accent.g, accent.b, kHoverA * alpha), 4.0f * s);
                } else if ((r & 1) != 0) {
                    drawRoundedRect(dev, Rect(Vec2(row.pos.x, row.pos.y + 1.0f * s),
                                              Vec2(row.size.x, row.size.y - 2.0f * s)),
                                    Color(fg.r, fg.g, fg.b, kZebraA * alpha), 4.0f * s);
                }

                // 名字：改名中的那一行就地变输入框（行内编辑，不另开一扇输入窗）
                const float nameX = row.pos.x + 10.0f * s;
                const float nameW = std::max(0.0f, row.pos.x + row.size.x - nameX - 96.0f * s);
                const Rect nameR(Vec2(nameX, row.pos.y), Vec2(nameW, row.size.y));
                if (st.renaming && st.renRow == r) {
                    const Rect inR(Vec2(nameX, row.pos.y + 3.0f * s),
                                   Vec2(nameW, row.size.y - 6.0f * s));
                    const bool focused = g_winMgr.textInput().focused(st.edit);
                    wctl::drawInput(dev, inR, st.edit.buf.c_str(), st.edit.placeholder.c_str(),
                                    focused, focused && g_winMgr.textInput().caretOn(), alpha,
                                    12.0f, focused ? st.edit.caret : -1);
                } else {
                    wctl::drawTextScaled(dev, g_uiCtx.font, it.name.c_str(), nameR,
                                         Color(fg.r, fg.g, fg.b, (it.current ? 1.0f : kNameA) * alpha),
                                         kNamePx, 0);
                }

                // 右侧 meta：内置 / 大小（当前行让位给「当前」胶囊）
                const float rightGap = (it.current ? 8.0f : 10.0f) * s;
                const Rect metaR(Vec2(row.pos.x, row.pos.y),
                                 Vec2(std::max(0.0f, row.size.x - rightGap - 10.0f * s), row.size.y));
                if (it.builtin) {
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"内置", metaR,
                                         Color(fg.r, fg.g, fg.b, kMetaA * alpha), kMetaPx, 2);
                } else {
                    char sz[32];
                    humanSize(it.bytes, sz, sizeof(sz));
                    wctl::drawTextScaled(dev, g_uiCtx.font, sz, metaR,
                                         Color(fg.r, fg.g, fg.b, kMetaA * alpha), kMetaPx, 2);
                }

                if (it.current) {
                    const Rect pill(Vec2(row.pos.x + row.size.x - 8.0f * s - 40.0f * s,
                                         row.pos.y + (kRowH * s - 17.0f * s) * 0.5f),
                                    Vec2(40.0f * s, 17.0f * s));
                    drawRoundedRect(dev, pill, Color(accent.r, accent.g, accent.b, 0.82f * alpha),
                                    pill.size.y * 0.5f);
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"当前", pill,
                                         Color(1.0f, 1.0f, 1.0f, alpha), kMetaPx, 1);
                }

                if (r + 1 < (int)st.items.size()) {
                    drawRect(dev, Rect(Vec2(row.pos.x + 6.0f * s, row.pos.y + row.size.y - 1.0f * s),
                                       Vec2(std::max(0.0f, row.size.x - 12.0f * s), 1.0f * s)),
                             Color(fg.r, fg.g, fg.b, kLineA * alpha));
                }
            }

            if (st.items.empty()) {
                wctl::drawTextScaled(dev, g_uiCtx.font,
                                     (k == KIND_THEME) ? u8"themes 目录里还没有主题文件"
                                                       : u8"assets/fonts 里还没有字体文件",
                                     Rect(Vec2(h.clipX + kPadX * s, h.clipY),
                                          Vec2(std::max(0.0f, h.clipW - 2.0f * kPadX * s), kRowH * s)),
                                     Color(fg.r, fg.g, fg.b, 0.40f * alpha), kNamePx, 0);
            }
            g_regions.end(dev, h, (float)st.items.size() * (kRowH * s));
        }
    }

    // 底栏：按钮 + 状态行（常态显示选中行的完整路径 = 「详细查看」）
    const float lineY = L.btn[0].pos.y - 5.0f * s;
    drawRect(dev, Rect(Vec2(L.area.pos.x + kPadX * s, lineY),
                       Vec2(std::max(0.0f, L.area.size.x - kPadX * 2.0f * s), 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.10f * alpha));

    // 「删除」两段式：选中一行的有效文件才亮；第一次点变红写「确认删除」，再点才真删。
    const bool delPending = (st.delRow >= 0 && st.delRow == st.selRow &&
                             nowSec() - st.delAt < kHintStaySec);
    const bool delEnabled = (st.selRow >= 0 && st.selRow < (int)st.items.size() &&
                             !st.items[(size_t)st.selRow].builtin);
    const Color delRed(0.88f, 0.29f, 0.24f, alpha);
    const Color delRedFill(0.88f, 0.29f, 0.24f, 0.16f * alpha);
    for (int i = 0; i < B_COUNT; i++) {
        if (i != B_DELETE) {
            wctl::drawBtnSecondary(dev, L.btn[i], kBtnLabel[i], st.hoverBtn == i, alpha, kBtnPx);
            continue;
        }
        const bool hovBtn = (st.hoverBtn == B_DELETE);
        if (delPending) {
            wctl::drawBtn(dev, L.btn[i], kBtnLabelDel, hovBtn, alpha, kBtnPx, 1.0f, 0,
                          nullptr, false, &delRed, &delRedFill);
        } else {
            wctl::drawBtn(dev, L.btn[i], kBtnLabel[i], hovBtn, alpha, kBtnPx, 1.0f, 0,
                          nullptr, !delEnabled, &delRed, &delRedFill);
        }
    }

    const char* foot = nullptr;
    std::string footStr;
    const bool fresh = !st.msg.empty() && nowSec() - st.msgAt < kHintStaySec;
    if (fresh) {
        foot = st.msg.c_str();
    } else if (st.selRow >= 0 && st.selRow < (int)st.items.size()) {
        const Asset& a = st.items[(size_t)st.selRow];
        char sz[32];
        humanSize(a.bytes, sz, sizeof(sz));
        if (a.builtin) footStr = a.name + u8" · 内置（没有文件）";
        else footStr = a.file + u8"  ·  " + sz;
        foot = footStr.c_str();
    } else {
        foot = u8"点一行即更换（同时选中）· 底栏 导出 / 改昵称 / 删除，删除点两次才真删";
    }
    const float tx = L.btn[B_COUNT - 1].pos.x + L.btn[B_COUNT - 1].size.x + 8.0f * s;
    const float footA = fresh ? 0.90f : 0.62f;
    wctl::drawTextScaled(dev, g_uiCtx.font, foot,
                         Rect(Vec2(tx, L.btn[0].pos.y),
                              Vec2(std::max(0.0f, L.area.pos.x + L.area.size.x - kPadX * s - tx),
                                   L.btn[0].size.y)),
                         Color(fg.r, fg.g, fg.b, footA * alpha), kMetaPx, 0);
}

bool clickData(Kind k, WindowInstance& win, const Vec2& m) {
    St& st = g_st[k];
    tickScan(k);
    const float s = g_uiCtx.scale;
    const Layout L = layout(win);
    if (!L.area.contains(m)) return false;

    // 改名中：点输入框 = 聚焦/定位光标，其余点击一律当「先结束改名」
    if (st.renaming) {
        if (L.list.contains(m)) {
            const float scroll = g_regions.getScroll(win.id, regionId(k));
            const int r = (int)((m.y - L.list.pos.y + scroll) / (kRowH * s));
            if (r == st.renRow) {
                const Rect inR(Vec2(L.list.pos.x + 10.0f * s, L.list.pos.y + (float)r * (kRowH * s) - scroll + 3.0f * s),
                               Vec2(std::max(0.0f, L.list.size.x - 116.0f * s), (kRowH - 6.0f) * s));
                g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.edit);
                g_winMgr.textInput().placeCaret(st.edit, inR, m.x);
                return true;
            }
        }
        if (!st.pendingCommit) {
            st.edit.onCommit = nullptr;
            g_winMgr.textInput().releaseFocus(st.edit);
            st.renaming = false;
            st.renRow = -1;
            say(k, u8"改名已取消");
            return true;
        }
    }

    for (int i = 0; i < B_COUNT; i++) {
        if (!L.btn[i].contains(m)) continue;
        if (i == B_IMPORT) { st.delRow = -1; importFiles(k); return true; }
        if (i == B_EXPORT) { st.delRow = -1; exportItem(k); return true; }
        if (i == B_RENAME) { st.delRow = -1; beginRename(k, win); return true; }
        if (i == B_DELETE) {
            if (st.selRow < 0 || st.selRow >= (int)st.items.size()) { say(k, u8"先点一行选中，再点「删除」"); return true; }
            if (st.items[(size_t)st.selRow].builtin) { say(k, u8"内置项没有文件，删不了"); return true; }
            // 两段式：同一次确认窗口内再点才算数（用户口径：删除要 2 次确定）
            if (st.delRow == st.selRow && nowSec() - st.delAt < kHintStaySec) {
                const int row = st.selRow;
                st.delRow = -1;
                deleteItem(k, row);      // 状态行由 deleteItem 写「已删除：xxx」，这里不覆盖
            } else {
                st.delRow = st.selRow;
                st.delAt = nowSec();
                say(k, std::string(u8"再点一次「确认删除」就真删：") + st.items[(size_t)st.selRow].name);
            }
            return true;
        }
        if (i == B_REFRESH) {
            st.delRow = -1;
            if (k == KIND_THEME) { RescanThemes(); kernel::refreshThemeNames(); }
            else uifont::rescan();
            st.scanAt = -1.0e9;
            say(k, u8"已重新扫描");
            return true;
        }
    }

    if (L.list.contains(m)) {
        const float scroll = g_regions.getScroll(win.id, regionId(k));
        const int r = (int)((m.y - L.list.pos.y + scroll) / (kRowH * s));
        if (r >= 0 && r < (int)st.items.size()) {
            st.delRow = -1;              // 换了选中行，之前的删除确认作废
            applyItem(k, r);
        }
    }
    return true;
}

void hoverData(Kind k, WindowInstance& win, const Vec2& m) {
    St& st = g_st[k];
    tickScan(k);
    const float s = g_uiCtx.scale;
    const Layout L = layout(win);
    st.hoverRow = -1;
    st.hoverBtn = -1;
    for (int i = 0; i < B_COUNT; i++) if (L.btn[i].contains(m)) { st.hoverBtn = i; return; }
    if (L.list.contains(m)) {
        const float scroll = g_regions.getScroll(win.id, regionId(k));
        const int r = (int)((m.y - L.list.pos.y + scroll) / (kRowH * s));
        if (r >= 0 && r < (int)st.items.size()) st.hoverRow = r;
    }
}

void updateData(Kind k, WindowInstance& win, float dt) {
    (void)win; (void)dt;
    St& st = g_st[k];
    if (st.pendingCommit) commitRename(k);
}

}  // namespace

// ---- 对外入口（WinHandlers.h 声明）----
void renderThemeData(RenderDevice* dev, WindowInstance& win, float alpha) {
    renderData(assetdata::KIND_THEME, dev, win, alpha);
}
bool clickThemeData(WindowInstance& win, const Vec2& m) {
    return clickData(assetdata::KIND_THEME, win, m);
}
void hoverThemeData(WindowInstance& win, const Vec2& m) {
    hoverData(assetdata::KIND_THEME, win, m);
}
void updateThemeData(WindowInstance& win, float dt) {
    updateData(assetdata::KIND_THEME, win, dt);
}

void renderFontData(RenderDevice* dev, WindowInstance& win, float alpha) {
    renderData(assetdata::KIND_FONT, dev, win, alpha);
}
bool clickFontData(WindowInstance& win, const Vec2& m) {
    return clickData(assetdata::KIND_FONT, win, m);
}
void hoverFontData(WindowInstance& win, const Vec2& m) {
    hoverData(assetdata::KIND_FONT, win, m);
}
void updateFontData(WindowInstance& win, float dt) {
    updateData(assetdata::KIND_FONT, win, dt);
}

}  // namespace ui