// Screen 骨架 · .layout 布局序列化（文本格式，带 version + migrateScreen）
//
// 文件落点：相对资源根（userdata/screens/<id>.layout），读写一律走 core/Assets（UTF-8 路径单源）。
// 格式（一行一条，# 开头为注释）：
//   version=1
//   screen=<页 id>
//   area=<id>|<spaceType>|<name>
//   strip=<areaId>|<align>|<size>|<visible 0/1>|<kind>|<title>
//   split=<id>|V或H|<ratio>|<firstArea>|<secondArea>
// 布局只存比例/拓扑，不存绝对像素：窗口缩放后读回仍按新 bounds 重算。
#include "Screen.h"
#include "../diag/ViolationSystem.h"
#include "../../core/Assets.h"
#include "../../core/Log.h"
#include "../../platform/iface/IFileSystem.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace ui {
namespace screen {
namespace {

std::vector<std::string> splitBy(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t p = 0;
    while (true) {
        const size_t q = s.find(sep, p);
        if (q == std::string::npos) { out.push_back(s.substr(p)); break; }
        out.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return out;
}

bool startsWith(const std::string& s, const char* prefix) {
    const size_t n = std::char_traits<char>::length(prefix);
    return s.size() >= n && s.compare(0, n, prefix) == 0;
}

} // namespace

int migrateScreen(ScreenDef& def, int fromVersion) {
    int v = fromVersion;
    if (v < 1) {
        // v0（没写 version 行的旧档 / 手写最小档）：缺 spaceType 的 Area 补默认页，空页补一整块
        for (AreaDef& a : def.areas) {
            if (a.spaceType.empty()) a.spaceType = "view.3d";
        }
        if (def.areas.empty()) {
            AreaDef a;
            a.id = 0;
            a.name = "main";
            a.spaceType = "view.3d";
            def.areas.push_back(a);
        }
        UI_LOG_INFO("[screen] migrateScreen: '%s' v%d -> v1", def.id.c_str(), fromVersion);
        v = 1;
    }
    def.version = kScreenLayoutVersion;
    return def.version;
}

bool saveScreenLayout(const Screen& scr, const std::string& relPath) {
    std::string out = "# Plume-UI screen layout (see ScreenTypes.h)\n";
    out += "version=" + std::to_string(kScreenLayoutVersion) + "\n";
    out += "screen=" + scr.def.id + "\n";
    for (const AreaDef& a : scr.def.areas) {
        out += "area=" + std::to_string(a.id) + "|" + a.spaceType + "|" + a.name + "\n";
        for (const StripDef& s : a.strips) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "strip=%d|%d|%.3f|%d|%s|%s\n",
                          a.id, s.align, s.size, s.visible ? 1 : 0, s.kind.c_str(), s.title.c_str());
            out += buf;
        }
    }
    for (const SplitDef& s : scr.def.splits) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "split=%d|%c|%.6f|%d|%d\n",
                      s.id, (s.dir == DIR_HORIZONTAL) ? 'H' : 'V', s.ratio, s.firstArea, s.secondArea);
        out += buf;
    }
    const std::string abs = assetPath(relPath.c_str());
    // 目录不存在先逐级建出来（平台层 ensureDir 唯一入口；写盘失败直接返回 false 由宿主打日志）
    const size_t slash = relPath.find_last_of('/');
    if (slash != std::string::npos && slash > 0) {
        plat::createFileSystem()->ensureDir(assetPath(relPath.substr(0, slash).c_str()));
    }
    const bool ok = writeFileUtf8(abs.c_str(), out);
    UI_LOG_INFO("[screen] layout save %s: %s", relPath.c_str(), ok ? "ok" : "FAILED");
    return ok;
}

bool loadScreenLayout(Screen& scr, const std::string& relPath) {
    std::string text;
    const std::string abs = assetPath(relPath.c_str());
    if (!readFileUtf8(abs.c_str(), text)) return false;

    ScreenDef def;
    def.version = 0;   // 没出现 version= 行 = 旧档 v0，交给 migrateScreen
    const std::vector<std::string> lines = splitBy(text, '\n');
    for (std::string line : lines) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (startsWith(line, "version=")) {
            def.version = std::atoi(line.c_str() + 8);
        } else if (startsWith(line, "screen=")) {
            def.id = line.substr(7);
        } else if (startsWith(line, "area=")) {
            const std::vector<std::string> p = splitBy(line.substr(5), '|');
            if (p.size() < 2) continue;
            AreaDef a;
            a.id = std::atoi(p[0].c_str());
            a.spaceType = p[1];
            a.name = (p.size() > 2) ? p[2] : p[1];
            def.areas.push_back(a);
        } else if (startsWith(line, "strip=")) {
            const std::vector<std::string> p = splitBy(line.substr(6), '|');
            if (p.size() < 5) continue;
            const int areaId = std::atoi(p[0].c_str());
            StripDef s;
            s.align = std::atoi(p[1].c_str());
            s.size = (float)std::atof(p[2].c_str());
            s.visible = (std::atoi(p[3].c_str()) != 0);
            s.kind = p[4];
            s.title = (p.size() > 5) ? p[5] : std::string();
            for (AreaDef& a : def.areas) {
                if (a.id == areaId) { a.strips.push_back(s); break; }
            }
        } else if (startsWith(line, "split=")) {
            const std::vector<std::string> p = splitBy(line.substr(6), '|');
            if (p.size() < 5) continue;
            SplitDef s;
            s.id = std::atoi(p[0].c_str());
            s.dir = (!p[1].empty() && p[1][0] == 'H') ? DIR_HORIZONTAL : DIR_VERTICAL;
            s.ratio = (float)std::atof(p[2].c_str());
            s.firstArea = std::atoi(p[3].c_str());
            s.secondArea = std::atoi(p[4].c_str());
            def.splits.push_back(s);
        }
    }

    migrateScreen(def, def.version);

    // 重建运行时（保留调用前的 bounds / scale：调用方先设 bounds 再读档）
    const Rect b = scr.bounds;
    const float s = scr.scale;
    screenShutdown(scr);
    scr.def = def;
    scr.bounds = b;
    scr.scale = s;
    scr.maximized = kAreaNone;
    for (const AreaDef& d : scr.def.areas) {
        Area a;
        a.id = d.id;
        a.name = d.name;
        a.spaceType = d.spaceType;
        a.strips = d.strips;
        scr.areas.push_back(a);
        initAreaSpace(scr.areas.back());   // 查注册表建独立 Space 实例（refs=1）
    }
    rebuildFromDef(scr);
    layoutScreen(scr, b, s);
    UI_LOG_INFO("[screen] layout load ok: %s (v%d areas=%d splits=%d)",
                relPath.c_str(), scr.def.version, (int)scr.def.areas.size(), (int)scr.def.splits.size());
    return true;
}

void applyScreenDef(Screen& scr, const ScreenDef& def, int maximized) {
    // 整体重建（loadScreenLayout 的内存版）：撤销/重做合并快照用。
    // 注意：销毁旧 Area 的 Space 实例 → 调用方需保证撤销栈里没有引用旧 Space 状态的命令
    // （ScreenUndo 的快照命令在 push 前已 clear 栈）。
    if (screenIsRendering()) {   // 运行期护栏：重建会 shutdown 旧 Space 实例，渲染中不允许
        UI_VIOLATION("SCREEN_MUTATE_IN_RENDER", u8"applyScreenDef 在 screenRender 期间被调用：整体重建只能放事件/撤销重做回调，不在渲染里");
        return;
    }
    const Rect b = scr.bounds;
    const float s = scr.scale;
    screenShutdown(scr);
    scr.def = def;
    scr.bounds = b;
    scr.scale = s;
    scr.maximized = kAreaNone;
    scr.savedRects.clear();
    for (const AreaDef& d : scr.def.areas) {
        Area a;
        a.id = d.id;
        a.name = d.name;
        a.spaceType = d.spaceType;
        a.strips = d.strips;
        scr.areas.push_back(a);
        initAreaSpace(scr.areas.back());
    }
    rebuildFromDef(scr);
    layoutScreen(scr, b, s);
    if (maximized >= 0 && findArea(scr, maximized)) maximizeArea(scr, maximized);   // 重建后进入最大化（layout 后矩形才是正常态）
    // P3.4 复检：共享模式下 screenShutdown→screenPrimaryGone 会把宿主 boundArea 置空；
    // 重建完成后重新走 setPrimaryScreen（sharedMode 开 → 所有登记宿主重新 bindHost 到新实例）
    if (primaryScreen() == &scr && sharedMode()) setPrimaryScreen(&scr);
    UI_LOG_INFO("[screen] apply def: areas=%d splits=%d max=%d",
                (int)scr.def.areas.size(), (int)scr.def.splits.size(), scr.maximized);
}

} // namespace screen
} // namespace ui