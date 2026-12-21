// ModPage_State.cpp：模组页的状态持久化与目录解析（2026-12-11 再拆）。
//   管：engine/ui_state/mod_page.state 的读写、trim、Lua 文件 id 清单、模组子目录名。
//   不管：模组元信息（ModPage_ModMeta）、几何（ModPage_Geom / ModPage_Chips）、
//         文件操作落地（ModPage_FileOps）、磁盘模组清单（ModPage_Mods）、卡片（ModPage_Card）。
// 逻辑与拆分前逐行一致。
#include "WinHandlers_ModPage.h"
#include "core/Assets.h"         // ui::listFiles：读目录唯一入口
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// ModPage_State.cpp：WinHandlers_ModPage.cpp 按功能区拆分（2026-11-27）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。


// ============================================================
// 编辑状态持久化（engine/ui_state/mod_page.state）
//   存：三列显隐 + 宽度权重、每列标签（含打开的文件路径 / 标签开关）、
//       每列当前显示的标签、文件管理标签的折叠与选中目录、正文字号。
//   作用：重启悬浮窗 / 重开项目，直接回到上次关闭时的分割与标签，秒进状态。
// ============================================================

std::string trimSp(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
    while (!s.empty() && (s.front() == ' ' || s.front() == '\r' || s.front() == '\t')) s.erase(s.begin());
    return s;
}

std::string serializeState(const State& st) {
    std::string o = "V1\n";
    char b[192];
    std::snprintf(b, sizeof(b), "vis %d %d %d\n", st.vis[0] ? 1 : 0, st.vis[1] ? 1 : 0,
                  st.vis[2] ? 1 : 0);
    o += b;
    std::snprintf(b, sizeof(b), "w %.4f %.4f %.4f\n", st.w[0], st.w[1], st.w[2]);
    o += b;
    // base 行：第三个数是「开发引擎是否停在模组设置页」（老存档没有 → 0，照旧进内容类目）
    std::snprintf(b, sizeof(b), "base %d %d %d\n", st.baseTab, st.baseWS,
                  st.baseModPage ? 1 : 0);
    o += b;
    std::snprintf(b, sizeof(b), "font %.2f\n", fileDocFontPx());
    o += b;
    // 沙盘画幅偏好（辅助线档 + 演示窗口比例档），版本 3：
    //   辅助线 0 关闭 / 1 十字 / 2 3×3 / 3 5×5；演示比例 0 跟随当前窗口 / 1 16:9 / 2 16:10 / 3 4:3 / 4 21:9
    //   （演示比例只影响【演示】预览的画布，编辑画布恒 1920×1080）
    std::snprintf(b, sizeof(b), "sb %d %d 3\n", st.sbGuide, st.sbRatio);
    o += b;
    // 红线层级：0=元素之下（最后面） 1=元素之上（最前）
    std::snprintf(b, sizeof(b), "sbg %d\n", st.sbGuideTop);
    o += b;
    // 16:9 安全区绿框：0=关 1=开（默认开；沙盘设置里可关）
    std::snprintf(b, sizeof(b), "sbsafe %d\n", st.sbSafe);
    o += b;
    // 演示页行为（半透明遮罩 / 点空白三档）：与沙盘偏好同一份状态一起回来
    std::snprintf(b, sizeof(b), "sbd %d %d\n", st.sbDemoDim, st.sbDemoBlank);
    o += b;
    for (int r = 0; r < kRegionCount; r++) {
        std::snprintf(b, sizeof(b), "act %d %d\n", r, st.activeItem[r]);
        o += b;
        for (int k = 0; k < (int)st.items[r].size(); k++) {
            const ModItem& it = st.items[r][k];
            std::snprintf(b, sizeof(b), "i %d %d %d %d %d\n", r, it.id, it.page,
                          it.open ? 1 : 0, it.hover);
            o += b;
            std::snprintf(b, sizeof(b), "doc %d %d ", r, k);
            o += b; o += it.docPath; o += "\n";
            std::snprintf(b, sizeof(b), "sel %d %d ", r, k);
            o += b; o += it.fileSel; o += "\n";
            for (const std::string& key : it.fileClosed) {
                std::snprintf(b, sizeof(b), "c %d %d ", r, k);
                o += b; o += key; o += "\n";
            }
        }
    }
    o += "END\n";
    return o;
}

void applyStateText(State& st, const std::string& txt) {
    for (int r = 0; r < kRegionCount; r++) {
        st.items[r].clear();
        st.activeItem[r] = -1;
    }
    size_t pos = 0;
    while (pos < txt.size()) {
        size_t nl = txt.find('\n', pos);
        if (nl == std::string::npos) nl = txt.size();
        const std::string line = trimSp(txt.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty()) continue;
        if (line == "END") break;

        const size_t sp = line.find(' ');
        const std::string tag = (sp == std::string::npos) ? line : line.substr(0, sp);
        const std::string rest = (sp == std::string::npos) ? std::string() : line.substr(sp + 1);

        if (tag == "vis") {
            int a = 0, b2 = 0, c2 = 0;
            if (std::sscanf(rest.c_str(), "%d %d %d", &a, &b2, &c2) == 3) {
                st.vis[0] = (a != 0); st.vis[1] = (b2 != 0); st.vis[2] = (c2 != 0);
            }
        } else if (tag == "w") {
            float a = 0, b2 = 0, c2 = 0;
            if (std::sscanf(rest.c_str(), "%f %f %f", &a, &b2, &c2) == 3) {
                st.w[0] = a; st.w[1] = b2; st.w[2] = c2;
            }
        } else if (tag == "base") {
            int a = 0, b2 = 0, c2 = -1;
            const int got = std::sscanf(rest.c_str(), "%d %d %d", &a, &b2, &c2);
            if (got >= 2) {
                st.baseTab = a; st.baseWS = b2;
                st.baseModPage = (got >= 3) && (c2 == 1);
                if (st.baseTab < 0 || st.baseTab >= kItemTabs) st.baseTab = 0;
                if (st.baseWS > 0 && st.baseTab > 2) st.baseTab = 0;   // 开发引擎只有三个内容类目
            }
        } else if (tag == "font") {
            float f = 0.0f;
            if (std::sscanf(rest.c_str(), "%f", &f) == 1 && f >= 1.0f) fileDocSetFontPx(f);
        } else if (tag == "sb") {
            // 两个值：辅助线档 / 演示窗口比例档（第三个是语义版本，可无）。
            //   老档里的比例值照读：它现在只决定【演示】的画布比例，不会影响编辑布局。
            int g = 0, r = 1;
            std::sscanf(rest.c_str(), "%d %d", &g, &r);
            if (g >= 0 && g < kSbGuideN) st.sbGuide = g;
            else if (g == 2 || g == 3)   st.sbGuide = 2;   // 老「井字」→ 3×3
            if (r >= 0 && r < kSbRatioN) st.sbRatio = r;
            else                         st.sbRatio = 1;   // 越界 → 16:9
        } else if (tag == "sbg") {
            // 红线层级：0=元素之下 1=元素之上；缺行（旧档）→ 默认最后面
            int t = 0;
            if (std::sscanf(rest.c_str(), "%d", &t) == 1) st.sbGuideTop = (t != 0) ? 1 : 0;
        } else if (tag == "sbsafe") {
            // 16:9 安全区绿框：缺行（旧档）→ 默认开
            int v = 1;
            if (std::sscanf(rest.c_str(), "%d", &v) == 1) st.sbSafe = (v != 0) ? 1 : 0;
        } else if (tag == "sbd") {
            // 演示页：半透明遮罩 0/1，点空白 0/1/2；越界一律回默认（旧档没有这行 → 默认）
            int dim = 0, blank = 0;
            if (std::sscanf(rest.c_str(), "%d %d", &dim, &blank) >= 1) {
                st.sbDemoDim = (dim != 0) ? 1 : 0;
                st.sbDemoBlank = (blank >= 0 && blank <= 2) ? blank : 0;
            }
        } else if (tag == "act") {
            int r = -1, a = -1;
            if (std::sscanf(rest.c_str(), "%d %d", &r, &a) == 2 && r >= 0 && r < kRegionCount)
                st.activeItem[r] = a;
        } else if (tag == "i") {
            int r = -1, id = 0, page = 0, open = 1, hover = -1;
            if (std::sscanf(rest.c_str(), "%d %d %d %d %d", &r, &id, &page, &open, &hover) >= 2 &&
                r >= 0 && r < kRegionCount) {
                ModItem it;
                it.id = id; it.page = page; it.open = (open != 0); it.hover = hover;
                if (id == 2) it.fileFoldsInit = true;   // 存档已带折叠状态，别再铺默认全折叠
                st.items[r].push_back(it);
            }
        } else if (tag == "doc" || tag == "sel" || tag == "c") {
            int r = -1, k = -1, off = 0;
            if (std::sscanf(rest.c_str(), "%d %d%n", &r, &k, &off) >= 2 &&
                r >= 0 && r < kRegionCount && k >= 0 && k < (int)st.items[r].size()) {
                const std::string tail = trimSp(rest.substr((size_t)off));
                ModItem& it = st.items[r][(size_t)k];
                if (tag == "doc")       it.docPath = tail;
                else if (tag == "sel")  it.fileSel = tail;
                else if (!tail.empty()) it.fileClosed.push_back(tail);
            }
        }
    }
    // 全隐藏的存档不可用（至少留第三列），且当前显示标签越界要清掉
    if (!st.vis[0] && !st.vis[1] && !st.vis[2]) st.vis[2] = true;
    for (int r = 0; r < kRegionCount; r++)
        if (st.activeItem[r] >= (int)st.items[r].size()) st.activeItem[r] = -1;
}

void loadStateFromDisk(State& st) {
    std::string txt;
    if (!readFileUtf8(kStateFile, txt) || txt.empty()) return;
    applyStateText(st, txt);
    st.savedSnap = txt;
}

void saveStateToDisk(State& st) {
    const std::string snap = serializeState(st);
    if (snap == st.savedSnap) return;
    st.savedSnap = snap;
    plat::createFileSystem()->ensureDir(assetPath(kStateDir));
    writeFileUtf8(kStateFile, snap);
}

// 一条卡片：kind 0=方块 1=道具；icon 为空时卡片中央画名称

// 当前工作区的模组目录（相对 exe）。ws<=0（内核框架）或越界 → 空串
std::string wsModRel(const State& st, int ws) {
    const int k = ws - 1;
    if (k < 0 || k >= (int)st.wsMods.size()) return std::string();
    return std::string("userdata/mods/") + st.wsMods[(size_t)k];
}

// 目录里的 *.lua → id（去扩展名；_ 开头的模板/注册表不参与）
// 读目录统一走 ui::listFiles（只这一层，后缀过滤在那里做）
void listLuaIds(const std::string& rel, std::vector<std::string>& out) {
    out.clear();
    if (rel.empty()) return;
    const std::vector<std::string> files = ui::listFiles(rel, ".lua", 0);
    for (const std::string& p : files) {
        const size_t slash = p.find_last_of("/\\");
        const std::string name = (slash == std::string::npos) ? p : p.substr(slash + 1);
        const std::string id = name.substr(0, name.size() - 4);
        if (id.empty() || id[0] == '_') continue;   // _template / _registry 不参与
        out.push_back(id);
    }
}

// 某个目录下有没有这个 id 的 lua（判「已覆盖」用）
bool hasLuaId(const std::string& rel, const std::string& id) {
    if (rel.empty() || id.empty()) return false;
    return plat::createFileSystem()->exists(assetPath((rel + "/" + id + ".lua").c_str()));
}

// 标签 → 模组目录里的子目录名（与内核 engine/* 一一对应）
const char* modSubDir(int tab) {
    return (tab == 1) ? "items" : (tab == 2) ? "3dblocks" : "blocks";
}

// 模组自有条目对应的文件（相对 exe）：userdata/mods/<模组>/<子目录>/<id>.lua
// 只用于「模组新建」组 —— 内核文件绝不走这条路。
std::string modItemRel(const State& st, const std::string& id) {
    const std::string rel = wsModRel(st, st.baseWS);
    if (rel.empty() || id.empty() || id[0] == '_') return std::string();
    return rel + "/" + modSubDir(st.baseTab) + "/" + id + ".lua";
}


} // namespace modpage
} // namespace ui
