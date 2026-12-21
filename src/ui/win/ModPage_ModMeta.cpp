// ModPage_ModMeta.cpp：模组元信息（mod.json 清单字段 / 启用开关 / 条数 / 类型标签）。
//   数据单源：界面上的「启用」「条数」「类型」都从 modMeta() 读，不各自再解析文本。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// ---- 模组可视化信息面板：清单 / 启用 / 条数（数据单源，2026-12-09）----
// mod.lua 是平铺的 key = "value" 清单。信息面板只读展示字段，不跑 Lua ——
// 执行用户脚本是加载器的事，这里一行都不执行（看 / 启停 / 改名字简介够用了）。
static std::string metaValueOf(const std::string& text, const char* key) {
    const size_t klen = std::strlen(key);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = trimSp(text.substr(pos, eol - pos));
        pos = eol + 1;
        if (line.size() < klen + 1 || line.compare(0, 2, "--") == 0) continue;
        if (line.compare(0, klen, key) != 0) continue;
        size_t k = klen;
        while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) k++;
        if (k >= line.size() || line[k] != '=') continue;
        const size_t q1 = line.find('"', k + 1);
        if (q1 == std::string::npos) continue;
        const size_t q2 = line.find('"', q1 + 1);
        if (q2 == std::string::npos) continue;
        return line.substr(q1 + 1, q2 - q1 - 1);
    }
    return std::string();
}

const ModMeta& modMeta(State& st) {
    if (st.modMetaWs == st.baseWS) return st.modMetaCache;
    st.modMetaWs = st.baseWS;
    st.modMetaCache = ModMeta{};
    const std::string rel = wsModRel(st, st.baseWS);
    if (rel.empty()) return st.modMetaCache;
    std::string text;
    if (!readFileUtf8(assetPath((rel + "/mod.lua").c_str()).c_str(), text)) return st.modMetaCache;
    ModMeta& m = st.modMetaCache;
    m.ok      = true;
    m.id      = metaValueOf(text, "id");
    m.name    = metaValueOf(text, "name");
    m.version = metaValueOf(text, "version");
    m.type    = metaValueOf(text, "type");
    m.desc    = metaValueOf(text, "desc");
    m.cover   = metaValueOf(text, "cover");
    if (m.name.empty()) m.name = st.wsMods[(size_t)(st.baseWS - 1)];   // 没写 name 就用目录名
    // 预览图路径先算好：渲染每帧都要用，不能每次都读 mod.lua
    st.modCoverPath = m.cover.empty()
        ? std::string()
        : ("userdata/mods/" + st.wsMods[(size_t)(st.baseWS - 1)] + "/" + m.cover);
    return st.modMetaCache;
}

// 改一个展示字段：整行替换（其余行原样保留），没有这一行就补在末尾。
// 只允许 name / desc —— id / type 是身份字段，改了会让覆盖关系对不上，禁止从这里动。
// 入参是「模组目录的相对路径」：当前工作区那一个（wsModRel）和页面里随手点的任意一个
// （modsDirRel）都走这一份，写法只有一处。
static bool modMetaWriteRel(const std::string& rel, const char* key,
                            const std::string& value, std::string& err) {
    err.clear();
    if (std::string(key) != "name" && std::string(key) != "desc" &&
        std::string(key) != "cover") {           // cover = 16:9 预览图的文件名（展示字段）
        err = u8"这个字段不允许在这里改";
        return false;
    }
    std::string v;
    for (char ch : value) {                       // 引号/反斜杠转义，换行压成空格（单行字段）
        if (ch == '\n' || ch == '\r') v += ' ';
        else if (ch == '"' || ch == '\\') { v += '\\'; v += ch; }
        else v += ch;
    }
    v = trimSp(v);
    if (v.empty()) { err = u8"不能为空"; return false; }
    if (rel.empty()) { err = u8"没有选中模组"; return false; }
    const std::string path = assetPath((rel + "/mod.lua").c_str());
    std::string text;
    if (!readFileUtf8(path.c_str(), text)) { err = u8"读不到 mod.lua"; return false; }
    const std::string nl = std::string(key) + " = \"" + v + "\"";
    const size_t klen = std::strlen(key);
    std::string out;
    bool replaced = false;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find('\n', pos);
        const bool last = (eol == std::string::npos);
        if (last) eol = text.size();
        const std::string raw = text.substr(pos, eol - pos);
        const std::string line = trimSp(raw);
        bool hit = false;
        if (line.compare(0, 2, "--") != 0 && line.size() > klen &&
            line.compare(0, klen, key) == 0) {
            size_t k = klen;
            while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) k++;
            hit = (k < line.size() && line[k] == '=');
        }
        out += hit ? nl : raw;
        if (hit) replaced = true;
        if (last) break;
        out += '\n';
        pos = eol + 1;
    }
    if (!replaced) {
        if (!out.empty() && out.back() != '\n') out += '\n';
        out += nl + "\n";
    }
    if (!writeFileUtf8(path.c_str(), out)) { err = u8"写入失败"; return false; }
    return true;
}

// 当前工作区那一个（信息面板的三个入口用）
bool modMetaSet(State& st, const char* key, const std::string& value, std::string& err) {
    const std::string rel = wsModRel(st, st.baseWS);
    if (!modMetaWriteRel(rel, key, value, err)) return false;
    st.modMetaWs = -1;                            // 下一帧重读
    return true;
}

// 【模组】页：按目录名寻址的同一套写入口 + 读入口
std::string modsDirRel(const std::string& dir) {
    return dir.empty() ? std::string() : ("userdata/mods/" + dir);
}

// 卡片预览图：把 mod.lua 里的文件名换成绝对路径；没写、或盘上没了，一律回空串（渲染画空槽）
std::string modCoverAbs(const std::string& dir, const std::string& coverName) {
    if (dir.empty() || coverName.empty()) return std::string();
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return std::string();
    const std::string rel = modsDirRel(dir) + "/" + coverName;
    const std::string abs = assetPath(rel.c_str());
    return fs->exists(abs) ? abs : std::string();
}

bool modMetaSetDir(const std::string& dir, const char* key,
                   const std::string& value, std::string& err) {
    return modMetaWriteRel(modsDirRel(dir), key, value, err);
}

ModMeta modMetaOfDir(const std::string& dir) {
    ModMeta m;
    const std::string rel = modsDirRel(dir);
    if (rel.empty()) return m;
    std::string text;
    const std::string path = assetPath((rel + "/mod.lua").c_str());
    if (!readFileUtf8(path.c_str(), text)) return m;
    m.ok      = true;
    m.id      = metaValueOf(text, "id");
    m.name    = metaValueOf(text, "name");
    m.version = metaValueOf(text, "version");
    m.type    = metaValueOf(text, "type");
    m.desc    = metaValueOf(text, "desc");
    m.cover   = metaValueOf(text, "cover");
    if (m.name.empty()) m.name = dir;             // 没写 name 就用目录名（与信息面板同口径）
    return m;
}

// 启用名单：userdata/mods/_enabled.txt，一行一个模组目录名。
// 下划线开头不是模组目录（wsModNames 只认有 mod.lua 的目录），不会混进下拉。
// 读写都收到内容层的单点：读 content::modEnabledDir / 路径 content::enabledListRel
// （2026-12-10「启用即生效」—— 这个文件现在不只界面在读了，禁止再各写一份解析）。

static std::string wsModDir(const State& st) {
    const int k = st.baseWS - 1;
    if (k < 0 || k >= (int)st.wsMods.size()) return std::string();
    return st.wsMods[(size_t)k];
}

// 启用名单的读与写，全部按「目录名」做（页面要改别人的启停，不能只认当前工作区）。
// modEnabled / modSetEnabled 只是「当前工作区」这层壳，读写的仍是同一份名单。
bool modEnabledOfDir(const std::string& dir) {
    return content::modEnabledDir(dir);
}

void modSetEnabledDir(const std::string& dir, bool on) {
    if (dir.empty()) return;
    // 写盘 + 刷新叠加层的实现在内容层单点（content::setModEnabledDir），别在这里再写一份。
    content::setModEnabledDir(dir, on);
}

bool modEnabled(State& st) {
    if (st.modOnWs == st.baseWS) return st.modOn;
    st.modOnWs = st.baseWS;
    st.modOn = modEnabledOfDir(wsModDir(st));
    return st.modOn;
}

void modSetEnabled(State& st, bool on) {
    const std::string dir = wsModDir(st);
    if (dir.empty()) return;
    modSetEnabledDir(dir, on);
    st.modOn = on;
    st.modOnWs = st.baseWS;
}

// 跨类目条数：自有（内核没有的 id）/ 覆盖（内核有同名）。带缓存，删条目时置 -1。
void modCounts(State& st, int& selfN, int& coverN) {
    if (st.modCntWs != st.baseWS) {
        st.modCntWs = st.baseWS;
        st.modCntSelf = st.modCntCover = 0;
        const std::string rel = wsModRel(st, st.baseWS);
        if (!rel.empty()) {
            for (int tab = 0; tab <= 2; tab++) {
                std::vector<std::string> ids;
                listLuaIds(rel + "/" + modSubDir(tab), ids);
                for (const std::string& id : ids) {
                    const bool inKern = (tab == 0) ? (content::findBlock(id) != nullptr)
                                      : (tab == 1) ? (content::findItem(id) != nullptr)
                                                   : (content::findBlock3D(id) != nullptr);
                    if (inKern) st.modCntCover++;
                    else        st.modCntSelf++;
                }
            }
        }
    }
    selfN = st.modCntSelf;
    coverN = st.modCntCover;
}

const char* modTypeLabel(const std::string& type) {
    if (type == "texture") return u8"材质包";
    if (type == "block")   return u8"方块包";
    if (type == "ui")      return u8"界面包";
    if (type.empty())      return u8"模组";
    return type.c_str();
}

} // namespace modpage
} // namespace ui
