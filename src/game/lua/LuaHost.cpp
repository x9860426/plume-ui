// AI生成
// 全局脚本层实现：两级权重（声明与权限表见 LuaHost.h）
#include "LuaHost.h"
#include "core/Diag.h"

#include "core/Log.h"
#include "core/Ticker.h"   // 引擎节拍（全局唯一计数）：ticker.every/after 挂在这里
#include "core/Assets.h"   // ui::assetPath / ui::listFilesRecursive（唯一目录枚举）
#include "platform/iface/IFileSystem.hpp"   // fs.*：目录枚举（读写仍走 core/Assets）
#include "ui/Theme.h"
#include "ui/win/FilePick.h"   // ui.pickFiles：可视化多选（唯一选择入口，不自己拼路径）
#include "../app/ContentRegistry.h"   // 模组启用/效果声明（mods.enabled/mods.effect）
#include "../app/AppContent.h"        // ui::showToast：ui.toast 的唯一出口（浮层提示-下）
#include "../../ui/FloatText.h"       // ui::floatText：悬浮式文本（UI 引擎层，ui.floatText 的唯一出口）

#include <algorithm>   // world.fill 的边界归一化（swap / min / max）
#include <map>         // store：模组长期数据的键值表
#include <cstring>     // store：key 长度校验（strlen）
#include "core/Num.h"  // store：数字读回的唯一解析（ui::parseFloat）

#ifdef _WIN32
#include <windows.h>
#endif

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>

namespace vx {

namespace {

LuaHost*   gHost  = nullptr;
lua_State* gCoreL = nullptr;
lua_State* gModL  = nullptr;


bool isCoreOrMod(lua_State* L) { return gHost && gHost->isCoreOrMod(L); }

int denyCoreOrMod(lua_State* L, const char* fn) {
    (void)L;
    UI_LOG_WARN("[lua] 权限不足：%s 仅 core/mod 层可用（当前 player 层）", fn);
    return 0;
}

// ---- log(fmt, ...) ----
int l_log(lua_State* L) {
    const int n = lua_gettop(L);
    if (n == 0) return 0;

    const char* fmtRaw = luaL_tolstring(L, 1, nullptr);
    const std::string fmt = fmtRaw ? fmtRaw : "";
    lua_pop(L, 1);

    std::string out;
    int arg = 2;
    for (size_t i = 0; i < fmt.size(); ++i) {
        if (fmt[i] != '%' || i + 1 >= fmt.size()) { out += fmt[i]; continue; }
        const char spec = fmt[i + 1];
        if (spec == '%') { out += '%'; ++i; continue; }
        const bool known = (spec == 's' || spec == 'd' || spec == 'i' ||
                            spec == 'f' || spec == 'g' || spec == 'x');
        if (!known || arg > n) { out += fmt[i]; continue; }

        if (spec == 's') {
            const char* s = luaL_tolstring(L, arg, nullptr);
            out += s ? s : "";
            lua_pop(L, 1);
        } else if (spec == 'x') {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%llx", (unsigned long long)lua_tointeger(L, arg));
            out += buf;
        } else if (spec == 'd' || spec == 'i') {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%lld", (long long)lua_tointeger(L, arg));
            out += buf;
        } else {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.6g", (double)lua_tonumber(L, arg));
            out += buf;
        }
        ++arg;
        ++i;
    }
    UI_LOG_INFO("[lua] %s", out.c_str());
    return 0;
}

// ---- on / emit ----
int l_on(lua_State* L) {
    const char* event = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);

    lua_getglobal(L, "__vx_handlers");
    lua_getfield(L, -1, event);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, event);
    }
    const int n = (int)lua_rawlen(L, -1);
    lua_pushvalue(L, 2);
    lua_rawseti(L, -2, n + 1);
    lua_pop(L, 2);
    return 0;
}

int l_emit(lua_State* L) {
    const char* event = luaL_checkstring(L, 1);
    const int nargs = lua_gettop(L) - 1;

    lua_getglobal(L, "__vx_handlers");
    lua_getfield(L, -1, event);
    if (lua_istable(L, -1)) {
        const int n = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            for (int a = 0; a < nargs; ++a) lua_pushvalue(L, 2 + a);
            if (lua_pcall(L, nargs, 0, 0) != LUA_OK) {
                UI_LOG_WARN("[lua] emit(%s) 回调出错: %s", event, lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 2);
    return 0;
}

int l_ui_toast(lua_State* L) {
    const char* s = luaL_checkstring(L, 1);
    // 真出口只有一个：引擎 ui::showToast（浮层提示-下）。这里以前转一手宿主回调，
    // 现在直接调引擎，链路里不留第二份实现（2026-12-14 收编）。
    if (s && *s) ui::showToast(s);
    return 0;
}

// 悬浮式文本（2026-12-14 新增）：ui.floatText(text [, spec 表]) → 返回 id
// spec 字段（都可选）：delay / hold / rise_sec / fade_sec / fade_delay / rise_pct / rise_dist / size
// 多条并发由引擎管（ui/FloatText.h），脚本不自己计时、不自己排队。
int l_ui_floatText(lua_State* L) {
    const char* s = luaL_checkstring(L, 1);
    if (!s || !*s) { lua_pushinteger(L, 0); return 1; }
    ui::FloatTextSpec spec;
    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "delay");     if (lua_isnumber(L, -1)) spec.delaySec = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, 2, "hold");      if (lua_isnumber(L, -1)) spec.holdSec  = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, 2, "rise_sec");  if (lua_isnumber(L, -1)) spec.riseSec  = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, 2, "fade_sec");  if (lua_isnumber(L, -1)) spec.fadeSec  = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, 2, "fade_delay");if (lua_isnumber(L, -1)) spec.fadeDelaySec = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, 2, "rise_pct");  if (lua_isnumber(L, -1)) spec.risePct  = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, 2, "rise_dist"); if (lua_isnumber(L, -1)) { spec.riseDist = (float)lua_tonumber(L, -1); spec.risePct = 0.0f; } lua_pop(L, 1);
        lua_getfield(L, 2, "size");      if (lua_isnumber(L, -1)) spec.fontPx   = (float)lua_tonumber(L, -1); lua_pop(L, 1);
    }
    lua_pushinteger(L, (lua_Integer)ui::floatText(s, spec));
    return 1;
}

// ---- 主题：只读查询 + 整套切换；颜色值不再开放给脚本改 ----
// 2026-11-19 用户要求：内容层不得改全局主题颜色（UI 底色/强调色不由游戏决定）。
int l_theme_set(lua_State* L) {
    const int idx = (int)luaL_checkinteger(L, 1);
    const bool ok = ui::setCurrentTheme(idx);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}
int l_theme_count(lua_State* L) { lua_pushinteger(L, ui::themeCount()); return 1; }
int l_theme_name(lua_State* L) { lua_pushstring(L, ui::currentTheme().name.c_str()); return 1; }

// ---- UI 引擎：开窗（core）----
int l_window_open(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "ui.window.open");
    const char* id = luaL_checkstring(L, 1);
    const int r = gHost ? gHost->openUiWindow(id) : -1;
    lua_pushinteger(L, (lua_Integer)r);
    return 1;
}
int l_ui_page(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "ui.page");
    const char* pid = luaL_checkstring(L, 1);
    if (gHost) gHost->openUiPage(pid);
    lua_pushboolean(L, gHost ? 1 : 0);
    return 1;
}
// ---- UI 引擎：可视化多选文件（core+mod）----
//   ui.pickFiles(".txt,.json")  打开「文件读取和修改」窗的勾选模式；双击文件 = 勾选/取消，点标题带 = 完成
//   ui.pickCount()              最近一次勾选完成的数量
//   ui.pickPath(i)              第 i 个（1 起）选中文件的相对路径；越界返回 nil
// 完成时发事件 "ui.pick.done"（core → mod）；脚本在里面读 pickCount/pickPath。
// 枚举与后缀判断不在脚本侧做：勾选在 C++（mod_file 树 + core/Assets 的 extMatchCsv）。
int l_ui_pick_files(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "ui.pickFiles");
    const char* exts = luaL_optstring(L, 1, "");
    ui::filepick::beginMulti(exts ? exts : "");
    lua_pushboolean(L, ui::filepick::multiActive() ? 1 : 0);
    return 1;
}
int l_ui_pick_count(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)ui::filepick::results().size());
    return 1;
}
int l_ui_pick_path(lua_State* L) {
    const int i = (int)luaL_checkinteger(L, 1);
    const std::vector<std::string>& rs = ui::filepick::results();
    if (i < 1 || i > (int)rs.size()) { lua_pushnil(L); return 1; }
    lua_pushstring(L, rs[(size_t)i - 1].c_str());
    return 1;
}

int l_ui_warning(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "ui.warning");
    const char* t = luaL_checkstring(L, 1);
    const char* m = luaL_checkstring(L, 2);
    const int r = gHost ? gHost->openUiWarning(t, m) : -1;
    lua_pushinteger(L, (lua_Integer)r);
    return 1;
}

// ---- fs：工程内文件「读取与修改」（脚本层唯一文件 IO 出口，2026-12-13）----
//
// 为什么要有：以前脚本要用文件只能去 core 的 io/os（裸 fopen，中文路径必炸），
// 而且「选文件」只能调 Windows 系统对话框。这里把工程内文件能力做成一扇门：
//   读 / 列 / 存在 / 打开 → 全部脚本
//   写 / 新建 / 删除 / 改名 → core、mod（player 只读）
// 底层只有两处既有实现：core/Assets（读写、path 解析）+ plat::IFileSystem（目录枚举），
// 这里不新写任何 IO。所有路径都会被夹在工程目录（assetsRoot）内，越界一律拒绝。

// ---- 长期数据目录：userdata/moddata/<模组id>/ ----
// 目录规则（只此一处）：
//   userdata/mods/<模组目录>      下载的模组本体（模组包，不写参数）
//   userdata/moddata/<模组id>     该模组的长期数据（参数、缓存、统计），模组脚本只能写这里
// mod 层写文件一律夹在自己的 moddata 目录内；core（软件）不受此限，仍夹在工程根内。
static bool fsScriptId(lua_State* L, std::string& out) {
    lua_getglobal(L, "__script_id");
    const char* s = lua_tostring(L, -1);
    bool ok = false;
    if (s && *s) {
        std::string id = s;
        ok = id.size() <= 48;
        for (char ch : id) {
            const bool legal = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                               (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
            if (!legal) { ok = false; break; }
        }
        if (ok) out = id;
    }
    lua_pop(L, 1);
    return ok;
}
static bool fsModDataRoot(lua_State* L, std::string& outRel) {
    if (!gHost || !gHost->isModState(L)) return false;
    std::string id;
    if (!fsScriptId(L, id)) return false;
    outRel = "userdata/moddata/" + id;
    return true;
}
int l_fs_data(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "fs.data");
    const char* sub = luaL_optstring(L, 1, "");
    std::string base;
    if (gHost && gHost->isModState(L)) {
        if (!fsModDataRoot(L, base)) { lua_pushnil(L); return 1; }
    } else {
        base = "userdata/moddata/_core";       // 软件层共用一个长期数据目录
    }
    plat::createFileSystem()->ensureDir(ui::assetPath(base.c_str()));   // 只建模组数据根，sub 不建
    std::string rel = base;
    if (sub && *sub) rel += std::string("/") + sub;
    lua_pushstring(L, ui::assetPath(rel.c_str()).c_str());
    return 1;
}
// 路径前缀比较：'/' 与 '\\' 视为同一分隔符（assetPath 有时用 / 拼、Windows 自己回 \）
static bool pathPrefix(const std::string& abs, const std::string& root) {
    if (abs.size() <= root.size()) return false;
    for (size_t i = 0; i < root.size(); ++i) {
        char a = abs[i], b = root[i];
        if (a == '\\') a = '/';
        if (b == '\\') b = '/';
        if (a != b) return false;
    }
    const char sep = abs[root.size()];
    return sep == '/' || sep == '\\';
}
// 写权限：mod 层只准写自己的 moddata 目录；core 层不限（仍在工程根内）
static bool fsWriteAllowed(lua_State* L, const std::string& abs) {
    if (!gHost || !gHost->isModState(L)) return true;
    std::string rootRel;
    if (!fsModDataRoot(L, rootRel)) return false;
    return pathPrefix(abs, ui::assetPath(rootRel.c_str()));
}

// 路径规范化 + 白名单：相对路径按资源根解析，绝对路径必须在资源根之内
static bool fsResolve(const char* rel, std::string& outAbs) {
    if (!rel) return false;
    const std::string in = rel;
    const std::string abs = ui::assetPath(in.c_str());
    const std::string& root = ui::assetsRoot();
    if (root.empty()) return false;
    if (abs.size() < root.size()) return false;
    if (abs.compare(0, root.size(), root) != 0) return false;   // 不在工程目录里
    if (abs.size() > root.size() && abs[root.size()] != '/' && abs[root.size()] != '\\') return false;
    outAbs = abs;
    return true;
}

int l_fs_root(lua_State* L) {
    lua_pushstring(L, ui::assetsRoot().c_str());
    return 1;
}
int l_fs_exists(lua_State* L) {
    std::string abs;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, plat::createFileSystem()->exists(abs) ? 1 : 0);
    return 1;
}
int l_fs_list(lua_State* L) {
    std::string abs;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushnil(L); return 1; }
    std::vector<plat::FsEntry> items;
    if (!plat::createFileSystem()->listDir(abs, items)) { lua_pushnil(L); return 1; }
    lua_createtable(L, (int)items.size(), 0);
    for (size_t i = 0; i < items.size(); ++i) {
        lua_createtable(L, 0, 2);
        lua_pushstring(L, items[i].name.c_str()); lua_setfield(L, -2, "name");
        lua_pushboolean(L, items[i].dir ? 1 : 0); lua_setfield(L, -2, "dir");
        lua_rawseti(L, -2, (int)i + 1);
    }
    return 1;
}
int l_fs_read(lua_State* L) {
    std::string abs, text;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushnil(L); return 1; }
    if (!ui::readFileUtf8(abs.c_str(), text)) { lua_pushnil(L); return 1; }
    lua_pushstring(L, text.c_str());
    return 1;
}
int l_fs_write(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "fs.write");
    std::string abs;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushboolean(L, 0); return 1; }
    if (!fsWriteAllowed(L, abs)) {
        UI_LOG_WARN("[lua] 拒绝写入：模组只能写自己的 userdata/moddata 目录");
        lua_pushboolean(L, 0); return 1;
    }
    const char* data = luaL_checkstring(L, 2);
    lua_pushboolean(L, ui::writeFileUtf8(abs.c_str(), std::string(data)) ? 1 : 0);
    return 1;
}
int l_fs_mkdir(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "fs.mkdir");
    std::string abs;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushboolean(L, 0); return 1; }
    if (!fsWriteAllowed(L, abs)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, plat::createFileSystem()->ensureDir(abs) ? 1 : 0);
    return 1;
}
int l_fs_remove(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "fs.remove");
    std::string abs;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushboolean(L, 0); return 1; }
    if (!fsWriteAllowed(L, abs)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, plat::createFileSystem()->removePath(abs) ? 1 : 0);
    return 1;
}
int l_fs_rename(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "fs.rename");
    std::string from, to;
    if (!fsResolve(luaL_checkstring(L, 1), from) || !fsResolve(luaL_checkstring(L, 2), to)) {
        lua_pushboolean(L, 0); return 1;
    }
    if (!fsWriteAllowed(L, from) || !fsWriteAllowed(L, to)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, plat::createFileSystem()->renamePath(from, to) ? 1 : 0);
    return 1;
}
int l_fs_open(lua_State* L) {
    std::string abs;
    if (!fsResolve(luaL_checkstring(L, 1), abs)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, plat::createFileSystem()->openInShell(abs) ? 1 : 0);
    return 1;
}

// ============================================================
// store：模组长期数据（路径由系统定，脚本只给 key）
//
// 2026-12-14 用户口径：「模组调用自动保存到这个路径，由系统管理，不要 lua 自己瞎保存、自己找」。
// 所以模组不再拼 fs.data 路径、不再自己 write：调 store.set(k, v) 就自动落到
//   userdata/moddata/<模组id>/store.txt   （core 层为 userdata/moddata/_core/store.txt）
// 换存储位置 / 加版本 / 加原子写，只改这一段，脚本一行不用动。
//
// 文件格式（一行一条，值里的 \ \n \t 转义）：
//   <key>\t<type>\t<value>        type = s(字符串) / n(数字) / b(布尔)
// key 只允许字母数字与 _ . -，长度 ≤ 64（挡住路径注入）。
// 每次 set/remove 立即整文件重写：模组数据只有几十条，够快，且永远一份真相，不另存缓存。
// ============================================================
static bool storeFileRestrict(lua_State* L, std::string& outRel) {
    std::string base;
    if (gHost && gHost->isModState(L)) {
        if (!fsModDataRoot(L, base)) return false;
    } else {
        base = "userdata/moddata/_core";
    }
    outRel = base + "/store.txt";
    return true;
}
static bool storeKeyOk(const char* k) {
    if (!k || !*k) return false;
    const size_t n = std::strlen(k);
    if (n > 64) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = k[i];
        const bool legal = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
        if (!legal) return false;
    }
    return true;
}
static std::string storeEsc(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}
static std::string storeUnesc(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char n = s[i + 1];
            if (n == 'n') { out += '\n'; ++i; continue; }
            if (n == 't') { out += '\t'; ++i; continue; }
            if (n == '\\') { out += '\\'; ++i; continue; }
        }
        out += s[i];
    }
    return out;
}
struct StoreRow { char type; std::string value; };
static bool storeLoad(lua_State* L, std::map<std::string, StoreRow>& out) {
    std::string rel, text;
    if (!storeFileRestrict(L, rel)) return false;
    if (!ui::readFileUtf8(ui::assetPath(rel.c_str()).c_str(), text)) return true;   // 没文件 = 空
    size_t pos = 0;
    while (pos < text.size()) {
        const size_t eol = text.find('\n', pos);
        const std::string line = text.substr(pos, (eol == std::string::npos ? text.size() : eol) - pos);
        pos = (eol == std::string::npos) ? text.size() : eol + 1;
        if (line.empty() || line[0] == '#') continue;
        const size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        const size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        const std::string key = line.substr(0, t1);
        const std::string ty  = line.substr(t1 + 1, t2 - t1 - 1);
        if (key.empty() || ty.empty()) continue;
        out[key] = StoreRow{ ty[0], storeUnesc(line.substr(t2 + 1)) };
    }
    return true;
}
static bool storeSave(lua_State* L, const std::map<std::string, StoreRow>& kv) {
    std::string rel;
    if (!storeFileRestrict(L, rel)) return false;
    plat::createFileSystem()->ensureDir(ui::assetPath(rel.substr(0, rel.find_last_of('/')).c_str()));
    std::string text = "# Vastbox 模组长期数据（系统管理，键值由模组 store.set 写入）\n";
    for (const auto& it : kv) {
        char ty = it.second.type;
        text += it.first + "\t" + std::string(1, ty) + "\t" + storeEsc(it.second.value) + "\n";
    }
    return ui::writeFileUtf8(ui::assetPath(rel.c_str()).c_str(), text);
}
int l_store_set(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "store.set");
    const char* key = luaL_checkstring(L, 1);
    if (!storeKeyOk(key)) { UI_LOG_WARN("[lua] store.set 拒绝：key 只能是字母数字 _ . -（≤64）"); lua_pushboolean(L, 0); return 1; }
    const int vt = lua_type(L, 2);
    StoreRow row{'s', ""};
    if (vt == LUA_TNUMBER) { char buf[64]; std::snprintf(buf, sizeof(buf), "%.8g", lua_tonumber(L, 2)); row = StoreRow{'n', buf}; }
    else if (vt == LUA_TBOOLEAN) { row = StoreRow{'b', lua_toboolean(L, 2) ? "1" : "0"}; }
    else if (vt == LUA_TSTRING) { row = StoreRow{'s', lua_tostring(L, 2)}; }
    else { UI_LOG_WARN("[lua] store.set 拒绝：值只收 字符串/数字/布尔"); lua_pushboolean(L, 0); return 1; }

    std::map<std::string, StoreRow> kv;
    if (!storeLoad(L, kv)) { lua_pushboolean(L, 0); return 1; }
    kv[key] = row;
    lua_pushboolean(L, storeSave(L, kv) ? 1 : 0);
    return 1;
}
int l_store_get(lua_State* L) {
    if (!isCoreOrMod(L)) { denyCoreOrMod(L, "store.get"); lua_pushnil(L); return 1; }
    const char* key = luaL_checkstring(L, 1);
    std::map<std::string, StoreRow> kv;
    if (!storeLoad(L, kv)) { lua_pushnil(L); return 1; }
    auto it = kv.find(key);
    if (it == kv.end()) { lua_pushnil(L); return 1; }
    const StoreRow& r = it->second;
    if (r.type == 'n') { float f = 0.0f; lua_pushnumber(L, ui::parseFloat(r.value, f) ? (double)f : 0.0); }
    else if (r.type == 'b') { lua_pushboolean(L, r.value == "1" ? 1 : 0); }
    else { lua_pushstring(L, r.value.c_str()); }
    return 1;
}
int l_store_has(lua_State* L) {
    if (!isCoreOrMod(L)) { denyCoreOrMod(L, "store.has"); lua_pushboolean(L, 0); return 1; }
    std::map<std::string, StoreRow> kv;
    if (!storeLoad(L, kv)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, kv.count(luaL_checkstring(L, 1)) ? 1 : 0);
    return 1;
}
int l_store_remove(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "store.remove");
    std::map<std::string, StoreRow> kv;
    if (!storeLoad(L, kv)) { lua_pushboolean(L, 0); return 1; }
    lua_pushboolean(L, kv.erase(luaL_checkstring(L, 1)) ? (storeSave(L, kv) ? 1 : 0) : 1);
    return 1;
}
int l_store_keys(lua_State* L) {
    if (!isCoreOrMod(L)) { denyCoreOrMod(L, "store.keys"); lua_pushnil(L); return 1; }
    std::map<std::string, StoreRow> kv;
    if (!storeLoad(L, kv)) { lua_pushnil(L); return 1; }
    lua_createtable(L, (int)kv.size(), 0);
    int i = 1;
    for (const auto& it : kv) { lua_pushstring(L, it.first.c_str()); lua_rawseti(L, -2, i++); }
    return 1;
}
int l_store_path(lua_State* L) {
    std::string rel;
    if (!storeFileRestrict(L, rel)) { lua_pushnil(L); return 1; }
    lua_pushstring(L, ui::assetPath(rel.c_str()).c_str());
    return 1;
}


// ---- Lua 窗口注册（core+mod）----
int l_window_register(lua_State* L) {
    if (!isCoreOrMod(L)) return denyCoreOrMod(L, "ui.window.register");
    const char* id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    LuaWindowRegisterInfo info;
    info.id = id;

    lua_getfield(L, 2, "title");
    if (lua_isstring(L, -1)) info.title = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "w");
    if (lua_isnumber(L, -1)) info.w = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "h");
    if (lua_isnumber(L, -1)) info.h = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "minW");
    if (lua_isnumber(L, -1)) info.minW = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "minH");
    if (lua_isnumber(L, -1)) info.minH = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "layer");
    if (lua_isnumber(L, -1)) info.layer = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "closePolicy");
    if (lua_isnumber(L, -1)) info.closePolicy = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "page");
    if (lua_isstring(L, -1)) info.pageId = lua_tostring(L, -1);
    lua_pop(L, 1);

    // flags 数组：字符串列表 → info.flags
    lua_getfield(L, 2, "flags");
    if (lua_istable(L, -1)) {
        const int n = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= n; i++) {
            lua_rawgeti(L, -1, i);
            if (lua_isstring(L, -1)) info.flags.push_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    if (info.title.empty()) info.title = "Lua窗口";

    // 记录注册者层级（GameContent 回调根据 tier 做白名单过滤）
    if (gHost && gHost->isModState(L)) info.tier = 2;
    else info.tier = 3;  // core

    if (gHost && gHost->registerLuaWindow(info)) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    lua_pushstring(L, "窗口注册失败（ID 可能已存在或功能未绑定）");
    return 2;
}


// mods.enabled(id) ---- 所有层级只读。
// 启用名单里存的是目录名（光影天空），脚本文件名是 id（sky_light），
// 所以走 content::modEnabledById 的 id→目录 反查（内部有缓存，tick 里随便调）。
int l_mods_enabled(lua_State* L) {
    const char* id = luaL_optstring(L, 1, "");
    lua_pushboolean(L, ui::content::modEnabledById(id));
    return 1;
}

// mods.effect(id, 效果id) ---- 只读：模组参数页里这一项效果有没有开。
// 声明写在 mod.lua 的 effects 表，状态在模组目录的 effects.txt；没声明一律按「开」。
int l_mods_effect(lua_State* L) {
    const char* id  = luaL_optstring(L, 1, "");
    const char* eff = luaL_optstring(L, 2, "");
    const std::string dir = ui::content::modDirOfId(id);
    lua_pushboolean(L, dir.empty() ? true : ui::content::modEffectOn(dir, eff));
    return 1;
}

// ---- 引擎节拍：ticker.every / after / cancel ----
// 全工程唯一计数器是 core::ticker()（引擎每帧 pump 一次），脚本只是往里挂任务。
// 回调存进注册表（ref），C++ 侧按 id 找回 —— 脚本改了闭包变量也能正常跑。
int l_ticker_add(lua_State* L, bool once) {
    if (!gHost) { lua_pushnil(L); return 1; }
    const double sec = luaL_checknumber(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);   // 弹出一个副本进注册表
    const int id = gHost->scheduleBeat(L, sec, ref, once);
    if (id <= 0) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, id);
    return 1;
}

int l_ticker_every(lua_State* L) { return l_ticker_add(L, false); }
int l_ticker_after(lua_State* L) { return l_ticker_add(L, true); }

int l_ticker_cancel(lua_State* L) {
    const int id = (int)luaL_checkinteger(L, 1);
    if (gHost && id > 0) gHost->cancelBeat((unsigned)id);
    return 0;
}

// ticker.now() -> 引擎累计秒（自进程第一帧起，暂停/卡顿不跳）
// ticker.dt()  -> 最近一帧的步长（秒）
// 想自己写计数器的脚本用这两个：local t=ticker.now() 判差，或累积 ticker.dt()。
int l_ticker_now(lua_State* L) {
    lua_pushnumber(L, core::ticker().now());
    return 1;
}

int l_ticker_dt(lua_State* L) {
    lua_pushnumber(L, core::ticker().lastDt());
    return 1;
}

void reg(lua_State* L, const char* name, lua_CFunction fn) {
    lua_pushcfunction(L, fn);
    lua_setglobal(L, name);
}

} // namespace


// ============================================================
// 生命周期
// ============================================================

bool LuaHost::init(std::string& err) {
    if (core_.L) return true;
    gHost = this;

    core_.L = luaL_newstate();
    if (!core_.L) { err = "luaL_newstate(core) 失败"; return false; }
    core_.tier = LuaTier::Core;

    mod_.L = luaL_newstate();
    if (!mod_.L) {
        lua_close(core_.L);
        core_.L = nullptr;
        err = "luaL_newstate(mod) 失败";
        return false;
    }
    mod_.tier = LuaTier::Mod;
    gModL = mod_.L;

    player_.L = luaL_newstate();
    if (!player_.L) {
        lua_close(mod_.L);
        lua_close(core_.L);
        mod_.L = nullptr;
        core_.L = nullptr;
        err = "luaL_newstate(player) 失败";
        return false;
    }
    player_.tier = LuaTier::Player;
    gCoreL = core_.L;

    registerCommon(core_);
    registerCoreOnly(core_);
    registerCommon(mod_);
    registerCommon(player_);

    // 证据行：主题强调色必须保持主题本身的默认值，脚本不得改（见 ui.theme 注册处）
    const ui::ThemeColors& tc = ui::currentColors();
    UI_LOG_INFO("[lua] theme accent=(%.2f,%.2f,%.2f)（脚本无改色权限）",
                tc.accent.r, tc.accent.g, tc.accent.b);

    UI_LOG_INFO("[lua] host ready (Lua %s)：core+mod+player 三 state",
                LUA_VERSION_MAJOR "." LUA_VERSION_MINOR);
    return true;
}

void LuaHost::registerCommon(TierState& st) {
    lua_State* L = st.L;

    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);        lua_pop(L, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);  lua_pop(L, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);  lua_pop(L, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);  lua_pop(L, 1);

    lua_newtable(L);
    lua_setglobal(L, "__vx_handlers");

    reg(L, "log", l_log);
    reg(L, "on", l_on);
    reg(L, "emit", l_emit);


    // 模组自查（所有层级只读）：mods.enabled("sky_light")
    // 启用名单按目录名存，这里按 mod.lua 的 id 反查；走缓存，tick 里调用不读盘。
    lua_newtable(L);
    lua_pushcfunction(L, l_mods_enabled); lua_setfield(L, -2, "enabled");
    lua_pushcfunction(L, l_mods_effect);  lua_setfield(L, -2, "effect");
    lua_setglobal(L, "mods");

    // 引擎节拍（全局唯一计数 core::ticker()）：脚本只登记，计时与派发在引擎里
    //   local id = ticker.every(1.0, function(dt) ... end)   -- 每秒一次
    //   ticker.after(2.5, function(dt) ... end)              -- 2.5 秒后一次
    //   ticker.cancel(id)
    // 与液体同一套节拍：引擎每帧 pump 一次，不会一帧跑很多次。
    // 想自己写计数器的脚本用 ticker.now() / ticker.dt()（或 on("tick") 自己攒 dt）。
    lua_newtable(L);
    lua_pushcfunction(L, l_ticker_every);  lua_setfield(L, -2, "every");
    lua_pushcfunction(L, l_ticker_after);  lua_setfield(L, -2, "after");
    lua_pushcfunction(L, l_ticker_cancel); lua_setfield(L, -2, "cancel");
    lua_pushcfunction(L, l_ticker_now);    lua_setfield(L, -2, "now");
    lua_pushcfunction(L, l_ticker_dt);     lua_setfield(L, -2, "dt");
    lua_setglobal(L, "ticker");

    lua_newtable(L);
    lua_pushcfunction(L, l_ui_toast); lua_setfield(L, -2, "toast");
    lua_pushcfunction(L, l_ui_floatText); lua_setfield(L, -2, "floatText");

    lua_newtable(L);   // ui.theme（只读查询 + 整套切换；不支持逐色改写）
    lua_pushcfunction(L, l_theme_set);   lua_setfield(L, -2, "set");
    lua_pushcfunction(L, l_theme_count); lua_setfield(L, -2, "count");
    lua_pushcfunction(L, l_theme_name);  lua_setfield(L, -2, "name");
    lua_setfield(L, -2, "theme");

    lua_newtable(L);   // ui.window
    lua_pushcfunction(L, l_window_open);    lua_setfield(L, -2, "open");     // core only
    lua_pushcfunction(L, l_window_register); lua_setfield(L, -2, "register"); // core only
    lua_setfield(L, -2, "window");
    lua_pushcfunction(L, l_ui_page);     lua_setfield(L, -2, "page");    // core only
    lua_pushcfunction(L, l_ui_warning);  lua_setfield(L, -2, "warning"); // core only
    lua_pushcfunction(L, l_ui_pick_files); lua_setfield(L, -2, "pickFiles");  // core/mod
    lua_pushcfunction(L, l_ui_pick_count); lua_setfield(L, -2, "pickCount");
    lua_pushcfunction(L, l_ui_pick_path);  lua_setfield(L, -2, "pickPath");

    lua_setglobal(L, "ui");

    // fs：工程内文件读取与修改（底层 = core/Assets + plat::IFileSystem，本处不写 IO）
    lua_newtable(L);
    lua_pushcfunction(L, l_fs_root);    lua_setfield(L, -2, "root");
    lua_pushcfunction(L, l_fs_exists);  lua_setfield(L, -2, "exists");
    lua_pushcfunction(L, l_fs_list);    lua_setfield(L, -2, "list");
    lua_pushcfunction(L, l_fs_read);    lua_setfield(L, -2, "read");
    lua_pushcfunction(L, l_fs_write);   lua_setfield(L, -2, "write");   // core/mod
    lua_pushcfunction(L, l_fs_mkdir);   lua_setfield(L, -2, "mkdir");   // core/mod
    lua_pushcfunction(L, l_fs_remove);  lua_setfield(L, -2, "remove");  // core/mod
    lua_pushcfunction(L, l_fs_rename);  lua_setfield(L, -2, "rename");  // core/mod
    lua_pushcfunction(L, l_fs_open);    lua_setfield(L, -2, "open");
    lua_pushcfunction(L, l_fs_data);    lua_setfield(L, -2, "data");   // 长期数据目录（core/mod）
    lua_setglobal(L, "fs");

    // store：模组长期数据（路径系统定，脚本只给 key；同 fs 一样 core/mod 才可写）
    lua_newtable(L);
    lua_pushcfunction(L, l_store_set);     lua_setfield(L, -2, "set");
    lua_pushcfunction(L, l_store_get);     lua_setfield(L, -2, "get");
    lua_pushcfunction(L, l_store_has);     lua_setfield(L, -2, "has");
    lua_pushcfunction(L, l_store_remove);  lua_setfield(L, -2, "remove");
    lua_pushcfunction(L, l_store_keys);    lua_setfield(L, -2, "keys");
    lua_pushcfunction(L, l_store_path);    lua_setfield(L, -2, "path");
    lua_setglobal(L, "store");
}

void LuaHost::registerCoreOnly(TierState& st) {
    lua_State* L = st.L;
    luaL_requiref(L, LUA_IOLIBNAME, luaopen_io, 0); lua_pop(L, 1);
    luaL_requiref(L, LUA_OSLIBNAME, luaopen_os, 0); lua_pop(L, 1);
}

int LuaHost::loadTierDir(TierState& st, const std::string& dir) {
    // 枚举走全项目唯一实现（core/Assets::listFilesRecursive → IFileSystem::listDir）：
    // 不再用 std::filesystem 遍历，中文路径不扫空、与文件管理页同一套口径。
    // 只列本层（maxDepth=0）：core/ 与 player/ 由 loadTiers 各自再列一次，
    // 递归会把子目录脚本重复加载到 root 层。
    std::vector<std::string> files;
    ui::listFilesRecursive(ui::assetPath(dir.c_str()), ".lua", files, 0);
    std::sort(files.begin(), files.end());

    lua_State* L = st.L;
    int okCount = 0;
    for (const std::string& path : files) {
        // 记住「现在执行的是哪个脚本」：mod 层据此把自己的长期数据夹到
        // userdata/moddata/<脚本名>/ 里（下载模组归下载模组，长期数据归长期数据，互不越界）。
        const size_t slash = path.find_last_of("/\\");
        std::string sid = (slash == std::string::npos) ? path : path.substr(slash + 1);
        const size_t dot = sid.find_last_of('.');
        if (dot != std::string::npos) sid.erase(dot);
        lua_pushstring(L, sid.c_str());
        lua_setglobal(L, "__script_id");

        if (luaL_loadfile(L, path.c_str()) != LUA_OK) {
            UI_LOG_WARN("[lua] 加载失败 %s: %s", path.c_str(), lua_tostring(L, -1));
            lua_pop(L, 1);
            continue;
        }
        if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
            UI_LOG_WARN("[lua] 执行出错 %s: %s", path.c_str(), lua_tostring(L, -1));
            lua_pop(L, 1);
            continue;
        }
        ++okCount;
        UI_LOG_INFO("[lua] loaded %s", slash == std::string::npos ? path.c_str() : path.c_str() + slash + 1);
    }
    return okCount;
}

int LuaHost::loadTiers(const std::string& baseDir, std::string& err) {
    if (!core_.L || !mod_.L || !player_.L) { err = "脚本层未初始化"; return 0; }

    const int nRoot   = loadTierDir(core_, baseDir);
    const int nCore   = loadTierDir(core_, baseDir + "/core");
    const int nMod    = loadTierDir(mod_, baseDir + "/mod");
    const int nPlayer = loadTierDir(player_, baseDir + "/player");

    UI_LOG_INFO("[lua] 权重统计：core=%d（root %d + core/ %d），mod=%d，player=%d",
                nRoot + nCore, nRoot, nCore, nMod, nPlayer);
    return nRoot + nCore + nMod + nPlayer;
}

std::string LuaHost::resolveScriptDir() {
    using namespace std::filesystem;
    {
        const std::string& env = ui::diag().scripts;   // VX_SCRIPTS
        if (!env.empty() && exists(env)) return env;
    }
    char exe[1024] = {0};
#ifdef _WIN32
    if (GetModuleFileNameA(nullptr, exe, (DWORD)sizeof(exe) - 1)) {
        path p = path(exe).parent_path() / "scripts";
        if (exists(p)) return p.string();
    }
#endif
    path cwd = current_path() / "scripts";
    if (exists(cwd)) return cwd.string();
    return "scripts";
}

// ============================================================
// 事件派发
//
// 两件硬约束（2026-12-13，Lua 玩法接口方案阶段 2）：
//   1. tick 有毫秒预算：超了就停，本帧剩下的回调跳过（记一次 overrun，不刷屏）。
//   2. 同一事件连续出错 3 次 → 本层该事件停用，别让一个坏模组每帧刷日志 + 烧 CPU。
// ============================================================

bool LuaHost::tierDisabled(TierState& st, const char* event) const {
    return st.disabled.find(event) != st.disabled.end();
}

void LuaHost::noteTierError(TierState& st, const char* event, const char* msg) {
    const int n = ++st.errStreak[event];
    if (n < kErrStreakLimit) {
        UI_LOG_WARN("[lua] %s 回调出错(%d/%d): %s", event, n, kErrStreakLimit, msg ? msg : "?");
        return;
    }
    st.disabled.insert(event);
    st.errStreak.erase(event);
    UI_LOG_WARN("[lua] %s 连续出错 %d 次 → 本层该事件已停用（重启或重载模组后恢复）",
                event, kErrStreakLimit);
}

void LuaHost::noteTierOk(TierState& st, const char* event) {
    auto it = st.errStreak.find(event);
    if (it != st.errStreak.end()) st.errStreak.erase(it);
}

bool LuaHost::callEvent(TierState& st, const char* event, int nargs, const int64_t* args,
                        const std::chrono::steady_clock::time_point* deadline) {
    if (!st.L || tierDisabled(st, event)) return false;
    lua_State* L = st.L;

    lua_getglobal(L, "__vx_handlers");
    lua_getfield(L, -1, event);
    bool veto = false;
    if (lua_istable(L, -1)) {
        const int n = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= n && !veto; ++i) {
            // tick 预算：每次进回调前看一眼时钟（比逐条指令插桩便宜，也够用）
            if (deadline != nullptr && std::chrono::steady_clock::now() >= *deadline) {
                lua_pop(L, 2);
                return veto;
            }
            lua_rawgeti(L, -1, i);
            for (int a = 0; a < nargs; ++a) lua_pushinteger(L, (lua_Integer)args[a]);
            if (lua_pcall(L, nargs, 1, 0) != LUA_OK) {
                noteTierError(st, event, lua_tostring(L, -1));
                lua_pop(L, 1);
            } else {
                noteTierOk(st, event);
                if ((st.tier == LuaTier::Core || st.tier == LuaTier::Mod) &&
                    lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                    veto = true;
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 2);
    return veto;
}

bool LuaHost::callNumberEvent(TierState& st, const char* event, int nargs, const double* args,
                              const std::chrono::steady_clock::time_point* deadline) {
    if (!st.L || tierDisabled(st, event)) return false;
    lua_State* L = st.L;

    lua_getglobal(L, "__vx_handlers");
    lua_getfield(L, -1, event);
    bool veto = false;
    if (lua_istable(L, -1)) {
        const int n = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= n && !veto; ++i) {
            if (deadline != nullptr && std::chrono::steady_clock::now() >= *deadline) {
                lua_pop(L, 2);
                return veto;
            }
            lua_rawgeti(L, -1, i);
            for (int a = 0; a < nargs; ++a) lua_pushnumber(L, (lua_Number)args[a]);
            if (lua_pcall(L, nargs, 1, 0) != LUA_OK) {
                noteTierError(st, event, lua_tostring(L, -1));
                lua_pop(L, 1);
            } else {
                noteTierOk(st, event);
                if ((st.tier == LuaTier::Core || st.tier == LuaTier::Mod) &&
                    lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                    veto = true;
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 2);
    return veto;
}

void LuaHost::emitAll(const char* event, int nargs, const int64_t* args) {
    const bool veto = callEvent(core_, event, nargs, args);
    if (!veto) {
        const bool vetoMod = callEvent(mod_, event, nargs, args);
        if (!vetoMod) callEvent(player_, event, nargs, args);
    }
}


void LuaHost::emitTick(double dt) {
    const double args[1] = {dt};
    writeCellsFrame_ = 0;
    // 预算从「这一帧的 tick 开始」算起：core + mod + player 共用这一份
    const auto start = std::chrono::steady_clock::now();
    const auto deadline = start + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                      std::chrono::duration<double, std::milli>(kTickBudgetMs));

    const bool veto = callNumberEvent(core_, "tick", 1, args, &deadline);
    if (!veto) {
        const bool vetoMod = callNumberEvent(mod_, "tick", 1, args, &deadline);
        if (!vetoMod) callNumberEvent(player_, "tick", 1, args, &deadline);
    }

    const double usedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (usedMs > kTickBudgetMs) {
        // 超预算是设计好的刹车，不该变成日志洪水
        if ((++overrunStreak_ % kOverrunLogEvery) == 1) {
            UI_LOG_WARN("[lua] tick 超出预算 %.1fms > %.1fms（本帧剩余回调已跳过）",
                        usedMs, kTickBudgetMs);
        }
    }
}

int LuaHost::openUiWindow(const char* configId) {
    if (!openWindow_) {
        UI_LOG_WARN("[lua] ui.window.open(%s)：宿主未绑定窗口管理器", configId);
        return -1;
    }
    const int id = openWindow_(configId);
    UI_LOG_INFO("[lua] ui.window.open(%s) -> %d", configId, id);
    return id;
}

int LuaHost::openUiWarning(const char* title, const char* msg) {
    if (!warning_) {
        UI_LOG_WARN("[lua] ui.warning：宿主未绑定窗口管理器");
        return -1;
    }
    const int id = warning_(title, msg);
    UI_LOG_INFO("[lua] ui.warning(%s) -> %d", title, id);
    return id;
}

int LuaHost::openUiPage(const char* pageId) {
    if (!openPage_) {
        UI_LOG_WARN("[lua] ui.page(%s)：宿主未绑定页面窗", pageId ? pageId : "");
        return 0;
    }
    openPage_(pageId);
    UI_LOG_INFO("[lua] ui.page(%s)", pageId ? pageId : "");
    return 1;
}

void LuaHost::bindUiPage(std::function<void(const char*)> openPage) {
    openPage_ = std::move(openPage);
}

void LuaHost::emitPageEvent(const char* event, int sourceTier) {
    if (!event || !*event) return;
    // 事件权限分级：sourceTier 决定哪些层级可以接收
    // core(3) → 只派发给 core；mod(2) → core+mod；player(1) → 全部
    callEvent(core_, event, 0, nullptr);
    if (sourceTier <= 2) callEvent(mod_, event, 0, nullptr);
    if (sourceTier <= 1) callEvent(player_, event, 0, nullptr);
}

void LuaHost::bindUi(std::function<int(const char*)> openWindow,
                     std::function<int(const char*, const char*)> warning) {
    openWindow_ = std::move(openWindow);
    warning_ = std::move(warning);
    // 多选完成 → 事件（不把回调塞进脚本栈：脚本在下一事件里用 ui.pickCount/pickPath 取结果）
    ui::filepick::setDoneSink([this]() { emitPageEvent("ui.pick.done", 2); });
}

void LuaHost::bindLuaWindowRegister(std::function<bool(const LuaWindowRegisterInfo&)> registerFunc) {
    registerLuaWindow_ = std::move(registerFunc);
}

bool LuaHost::registerLuaWindow(const LuaWindowRegisterInfo& info) {
    if (!registerLuaWindow_) return false;
    return registerLuaWindow_(info);
}


void LuaHost::shutdown() {
    clearBeats();                    // 先把脚本节拍从全局计数器上摘掉，再关 lua_State
    if (player_.L) { lua_close(player_.L); player_.L = nullptr; }
    if (mod_.L)    { lua_close(mod_.L);    mod_.L = nullptr; }
    if (core_.L)   { lua_close(core_.L);   core_.L = nullptr; }
    gCoreL = nullptr;
    gModL  = nullptr;
    gHost = nullptr;
}

// ============================================================
// 引擎节拍：脚本任务（ticker.every / after / cancel）
// 定时与派的都在 core::ticker()（全局唯一计数，引擎每帧 pump），
// 这里只负责「把 Lua 函数挂上去 / 摘下来 / 到点调用」。
// ============================================================
int LuaHost::scheduleBeat(lua_State* L, double sec, int fnRef, bool once) {
    if (!L || fnRef < 0) return 0;
    BeatJob* job = new BeatJob;
    job->host = this;
    job->L    = L;
    job->ref  = fnRef;
    job->once = once;
    const unsigned ticket = core::ticker().add(sec, &LuaHost::beatThunk, job,
                                               once ? "lua_once" : "lua_every");
    if (!ticket) {
        delete job;
        return 0;
    }
    job->id = ticket;
    beatJobs_[ticket] = job;
    return (int)ticket;
}

void LuaHost::cancelBeat(unsigned id) {
    if (!id) return;
    auto it = beatJobs_.find(id);
    if (it == beatJobs_.end()) return;
    BeatJob* job = it->second;
    core::ticker().remove(id);
    if (job->L && job->ref >= 0) luaL_unref(job->L, LUA_REGISTRYINDEX, job->ref);
    delete job;
    beatJobs_.erase(it);
}

void LuaHost::clearBeats() {
    for (auto& kv : beatJobs_) {
        BeatJob* job = kv.second;
        core::ticker().remove(kv.first);
        if (job->L && job->ref >= 0) luaL_unref(job->L, LUA_REGISTRYINDEX, job->ref);
        delete job;
    }
    beatJobs_.clear();
}

double LuaHost::beatThunk(void* user, const core::Beat& b) {
    BeatJob* job = static_cast<BeatJob*>(user);
    if (!job || !job->L) return 0.0;
    lua_State* L = job->L;
    lua_rawgeti(L, LUA_REGISTRYINDEX, job->ref);
    lua_pushnumber(L, (lua_Number)b.elapsed);      // 回调收到「距上次多久」
    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        const char* msg = lua_tostring(L, -1);
        UI_LOG_WARN("[lua] ticker 回调出错: %s", msg ? msg : "?");
        lua_pop(L, 1);
    }
    if (job->once && job->host) job->host->cancelBeat(job->id);   // 一次性：跑完就摘
    return 0.0;   // 脚本任务间隔固定，沿用当前值
}

LuaHost::~LuaHost() { shutdown(); }

} // namespace vx
