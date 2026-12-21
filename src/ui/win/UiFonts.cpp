#include "UiFonts.h"
#include "core/Assets.h"
#include "platform/iface/IFileSystem.hpp"
#include "app/AppWindow.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <string>


namespace ui {
namespace uifont {

namespace {

constexpr const char* kSysFile = "assets/fonts/system.txt";
// 昵称表（一行 `assets/fonts/x.otf=昵称`）：字体文件名是 ID、内部 family 名改不了，
// 想让界面显示「思源粗体」这种昵称就记在这里（用户口径 2026-12-14）。
constexpr const char* kNickFile = "assets/fonts/names.txt";

// 读昵称表（rel → 昵称）；文件不存在 = 空表
std::map<std::string, std::string> readNicks() {
    std::map<std::string, std::string> out;
    std::string txt;
    if (!readFileUtf8(assetPath(kNickFile).c_str(), txt)) return out;
    size_t i = 0;
    while (i < txt.size()) {
        size_t e = txt.find('\n', i);
        if (e == std::string::npos) e = txt.size();
        std::string line = txt.substr(i, e - i);
        i = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        out[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return out;
}

void writeNicks(const std::map<std::string, std::string>& m) {
    std::string txt = "# 字体昵称（一行：资源相对路径=昵称）；删掉一行就回到文件名\n";
    for (const auto& kv : m) {                 // std::map 有序 → 文件内容稳定，便于肉眼比对
        if (kv.second.empty()) continue;
        txt += kv.first + "=" + kv.second + "\n";
    }
    writeFileUtf8(assetPath(kNickFile).c_str(), txt);
}

// 字体库缓存。三条约定：
// ① list() 首次扫一次（16MB 级字体多，每帧扫目录太贵）；
// ② rescan() 才重扫（新丢进目录的字体要按 F4 的「重新扫描」才认）；
// ③ 容器堆上静态、故意不析构（与字体缓存同款退出期防崩约定）。
struct Store {
    std::vector<Entry> list;
    bool scanned = false;
    std::vector<std::string> sysRel;        // 单元素容器：system.txt 的值（空 = 跟随第一档）
    std::vector<std::string> optNames;      // options() 的显示名
    std::vector<Entry> opts;                // options() 的 rel
    std::vector<const char*> optPtrs;       // 下拉用 C 字符串表
    std::vector<const char*> namePtrs;      // 只列真实字体时用的 C 字符串表
    unsigned listVer = 0;                   // list() 每次重扫 +1（namePtrs 据此重建）
    unsigned nameVer = ~0u;
    bool optDirty = true;                  // 选项表待重建（rescan / 换系统字体后置位）
};

Store& store() {
    static Store* s = new Store();
    return *s;
}

// system.txt → 一行干净路径
std::string readSysFile() {
    std::string s;
    if (!readFileUtf8(assetPath(kSysFile).c_str(), s)) return std::string();
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' ||
                          s.back() == ' '  || s.back() == '\t')) s.pop_back();
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t')) b++;
    return s.substr(b);
}

// 缓存失效：下一次 options()/optionNames() 重建
void bust() { store().optDirty = true; }

} // namespace

const std::vector<Entry>& list() {
    Store& s = store();
    if (s.scanned) return s.list;
    s.scanned = true;
    s.list.clear();
    // 读目录统一走 ui::listFiles（全项目唯一入口），后缀过滤在那一处做
    const std::vector<std::string> files = ui::listFiles("assets/fonts", ".ttf,.otf,.ttc", 0);
    const std::map<std::string, std::string> nicks = readNicks();   // 昵称表：有别名就用别名
    for (const std::string& f : files) {
        const size_t slash = f.find_last_of("/\\");
        const std::string name = (slash == std::string::npos) ? f : f.substr(slash + 1);
        const size_t dot = name.find_last_of('.');
        if (dot == std::string::npos) continue;
        Entry e;
        e.rel = "assets/fonts/" + name;
        e.name = name.substr(0, dot);
        auto it = nicks.find(e.rel);
        if (it != nicks.end() && !it->second.empty()) e.name = it->second;
        s.list.push_back(std::move(e));
    }
    // 目录顺序不可控（中文名按字节排会乱），按显示名排 → 选项次序稳定可预期
    std::sort(s.list.begin(), s.list.end(), [](const Entry& a, const Entry& b) {
        return a.name < b.name;
    });
    return s.list;
}

void rescan() {
    Store& s = store();
    s.scanned = false;
    s.list.clear();
    s.listVer++;
    list();
    // 系统字体可能指向刚被删的档：丢掉解析结果重新解析（兜底档会接手）
    s.sysRel.clear();
    systemRel();
    bust();
}

std::string systemRel() {
    Store& s = store();
    if (!s.sysRel.empty()) return s.sysRel[0];
    const std::string file = readSysFile();
    for (const Entry& e : list())
        if (e.rel == file) { s.sysRel.push_back(file); return s.sysRel[0]; }
    // 没设过 / 文件里的那档已被删：默认就是 SourceHanSansSC-Bold（2026-11-28 用户口径
    // 「设置全局字体为 SourceHanSansSC-Bold」）。不再按名字挑「开心体」那类活泼字体 ——
    // 默认必须是可预期的确定一档，找不到才退回目录第一档。
    for (const Entry& e : list())
        if (e.rel == "assets/fonts/SourceHanSansSC-Bold.otf") {
            s.sysRel.push_back(e.rel); return s.sysRel[0];
        }
    s.sysRel.push_back(list().empty() ? std::string() : list()[0].rel);
    return s.sysRel[0];
}

std::vector<Entry> options() {
    Store& s = store();
    if (s.optDirty) {
        s.opts.clear();
        s.optNames.clear();
        Entry d;
        d.rel = "";
        // 「默认」不再带括号和字体名（用户 2026-11-26：那一串在窄控件里显示成
        // 「默认？？？」，而且「改完默认后显示的不是默认」）。要跟随哪一档，
        // F4 设置窗的「默认字体」下拉会直接标出当前那档。
        d.name = u8"默认";
        s.opts.push_back(d);
        s.optNames.push_back(d.name);
        for (const Entry& e : list()) {
            s.opts.push_back(e);
            s.optNames.push_back(e.name);
        }
        s.optPtrs.clear();
        s.optPtrs.reserve(s.optNames.size());          // 先 reserve：避免扩容让 c_str 指针搬家
        for (const std::string& n : s.optNames) s.optPtrs.push_back(n.c_str());
        s.optDirty = false;
    }
    return s.opts;
}

const char* const* optionNames(int& count) {
    options();
    Store& s = store();
    count = (int)s.optPtrs.size();
    return s.optPtrs.empty() ? nullptr : s.optPtrs.data();
}

const char* const* fontNames(int& count) {
    Store& s = store();
    const std::vector<Entry>& l = list();
    if (s.nameVer != s.listVer || s.namePtrs.size() != l.size()) {
        s.namePtrs.clear();
        s.namePtrs.reserve(l.size());
        for (const Entry& e : l) s.namePtrs.push_back(e.name.c_str());
        s.nameVer = s.listVer;
    }
    count = (int)s.namePtrs.size();
    return s.namePtrs.empty() ? nullptr : s.namePtrs.data();
}

void setSystem(const std::string& rel) {
    Store& s = store();
    if (!rel.empty()) {
        bool exists = false;
        for (const Entry& e : list())
            if (e.rel == rel) { exists = true; break; }
        if (!exists) return;                        // 不在目录里的档不认
    }
    s.sysRel.clear();
    s.sysRel.push_back(rel);
    writeFileUtf8(assetPath(kSysFile).c_str(), (rel.empty() ? std::string() : rel) + "\n");
    bust();                                        // 「默认（X）」显示名要跟着变
}

bool applySystem(const std::string& rel) {
    setSystem(rel);
    if (rel.empty()) return false;
    return applyGlobalFont(rel);
}

bool setDisplayName(const std::string& rel, const std::string& nick) {
    if (rel.empty()) return false;
    bool exists = false;
    for (const Entry& e : list()) if (e.rel == rel) { exists = true; break; }
    if (!exists) return false;                       // 不在目录里的档不认
    std::map<std::string, std::string> m = readNicks();
    if (nick.empty()) m.erase(rel);
    else m[rel] = nick;
    writeNicks(m);
    rescan();                                        // 名称表/下拉一起失效重扫
    return true;
}

std::string defaultRel() { return systemRel(); }

bool openDir() {
    // 打开目录统一走 ui::openDirInShell（唯一入口：不存在先建再开）
    return ui::openDirInShell("assets/fonts");
}

} // namespace uifont
} // namespace ui
