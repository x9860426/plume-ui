// ModPage_Doc.cpp：WinHandlers_ModPage.cpp 按功能区拆分（2026-11-27）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace modpage {

// ============================================================
// .mod 文档格式（2026-11-27 从零定义）
//
// 目的：把「画板 = 若干元素(WILayer) + 画布尺寸」存进可读、可 diff、可升版本的文本文件。
//      以前只有 mod_page.state（界面布局），没有任何内容存档。
//
// 设计：
//   - 文本、按行；首行 `MODDOC <版本>`。版本从 1 起（0 留给"未定义"）。
//   - 字符串用「长度:原始字节」编码 —— 中文/空格/换行都不需要转义。
//   - 颜色写 r g b a（浮点）；布尔写 0/1。
//   - 控件参数袋（CtlParams）的 nums/strs 两个 map 单独按条写。
//   - **字段单源**：save/load 共用下面 visitLayer 这张字段表，新增字段只改一处，
//     从根上杜绝「存了没读 / 读了没存」。
//
// 放哪：路径由调用方给（推荐 userdata/mods/<名字>/<页>.mod）。
// ============================================================

// ---- 写 ----

// ---- 读（同时充当 visitLayer 的访问者）----

// ---- 字段表（单源）：save/load 共用这一张，新增字段只改这里 ----

// 控件参数袋：两个 map 单独按条写/读（变长，不进字段表）
void saveCtl(ModSave& w, const wctl::CtlParams& p) {
    w.out += "ctl_n "; w.out += std::to_string(p.nums.size()); w.out += '\n';
    for (auto& kv : p.nums) {
        char b[48]; std::snprintf(b, sizeof b, "%.7g", (double)kv.second);
        w.out += std::to_string(kv.first); w.out += ' '; w.out += b; w.out += '\n';
    }
    w.out += "ctl_s "; w.out += std::to_string(p.strs.size()); w.out += '\n';
    for (auto& kv : p.strs) {
        w.out += std::to_string(kv.first); w.out += ' ';
        w.out += std::to_string(kv.second.size()); w.out += ':'; w.out += kv.second; w.out += '\n';
    }
}
bool readCtl(ModRead& r, wctl::CtlParams& p) {
    if (!r.ok || !r.peekKey("ctl_n")) return false;
    double n = 0; if (!r.readNum(n)) return false;
    for (int i = 0; i < (int)n; ++i) {
        std::string ln; if (!r.readRestOfLine(ln)) return false;
        int id = 0; float val = 0;
        if (std::sscanf(ln.c_str(), "%d %f", &id, &val) < 2) { r.ok = false; r.err = "ctl_num"; return false; }
        p.nums[id] = val;
    }
    if (!r.peekKey("ctl_s")) return false;
    double m = 0; if (!r.readNum(m)) return false;
    for (int i = 0; i < (int)m; ++i) {
        const size_t sp = r.in.find(' ', r.pos);
        if (sp == std::string::npos) { r.ok = false; r.err = "ctl_str id"; return false; }
        const int id = (int)std::strtol(r.in.substr(r.pos, sp - r.pos).c_str(), nullptr, 10);
        r.pos = sp + 1;
        std::string sv; if (!r.readStr(sv)) return false;
        p.strs[id] = sv;
    }
    return true;
}

std::string serializeLayers(const std::vector<State::WILayer>& layers, int canvasW, int canvasH,
                            int fit) {
    ModSave w;
    w.out += "MODDOC "; w.out += std::to_string(kModDocVersion); w.out += '\n';
    w.out += "CANVAS_W "; w.out += std::to_string(canvasW); w.out += '\n';
    w.out += "CANVAS_H "; w.out += std::to_string(canvasH); w.out += '\n';
    // 页级布局适配（每个页面/悬浮窗各自一份）：0 等比留白 / 1 贴边重排
    w.out += "FIT "; w.out += std::to_string(fit == 1 ? 1 : 0); w.out += '\n';
    w.out += "COUNT "; w.out += std::to_string(layers.size()); w.out += '\n';
    for (const State::WILayer& L : layers) {
        State::WILayer copy = L;
        w.out += "L\n";
        visitLayer(copy, w);
        saveCtl(w, L.ctlParams);
        w.out += "E\n";
    }
    return w.out;
}

bool parseLayers(const std::string& text, std::vector<State::WILayer>& out,
                 int& canvasW, int& canvasH, std::string& err, int* fit) {
    ModRead r(text);
    if (!r.peekKey("MODDOC")) { err = "缺 MODDOC"; return false; }
    double ver = 0; if (!r.readNum(ver)) { err = r.err; return false; }
    if ((int)ver < 1 || (int)ver > kModDocVersion) { err = "版本不符（文件 " + std::to_string((int)ver) + "）"; return false; }
    const bool migrateDiv = ((int)ver < 2);   // 旧档：分割线方向要折算
    if (!r.peekKey("CANVAS_W")) { err = "缺 CANVAS_W"; return false; }
    double cw = 0, ch = 0;
    if (!r.readNum(cw)) { err = r.err; return false; }
    if (!r.peekKey("CANVAS_H")) { err = "缺 CANVAS_H"; return false; }
    if (!r.readNum(ch)) { err = r.err; return false; }
    canvasW = (int)cw; canvasH = (int)ch;
    // FIT 行可能没有（老档）：缺省 0 = 等比留白
    int f = 0;
    if (r.peekKey("FIT")) {
        double fv = 0;
        if (!r.readNum(fv)) { err = r.err; return false; }
        f = ((int)fv == 1) ? 1 : 0;
    }
    if (fit) *fit = f;
    if (!r.peekKey("COUNT")) { err = "缺 COUNT"; return false; }
    double cnt = 0; if (!r.readNum(cnt)) { err = r.err; return false; }

    out.clear();
    for (int i = 0; i < (int)cnt; ++i) {
        if (!r.peekLine("L")) { err = "缺 L"; return false; }
        State::WILayer L;
        visitLayer(L, r);
        if (!r.ok) { err = r.err; return false; }
        if (!readCtl(r, L.ctlParams)) { err = "控件参数: " + r.err; return false; }
        if (migrateDiv && L.kind == 3 && L.tpl == wctl::CTL_DIVIDER) {
            // 旧方向：0 跟随 / 1 水平 → 上下（横线，新 1）；2 垂直 → 左右（竖线，新 0）。
            if (L.ctlParams.nums.count(wctl::P_DIV_DIR))
                L.ctlParams.setNum(wctl::P_DIV_DIR,
                    (L.ctlParams.num(wctl::P_DIV_DIR, 0.0f) == 2.0f) ? 0.0f : 1.0f);
            // 绑定（P_DIV_BIND/BIND2）保留：新旧语义都是「存元素 id」，id 没变，直接沿用。
        }
        if (!r.peekLine("E")) { err = "缺 E"; return false; }
        out.push_back(std::move(L));
    }
    return true;
}

// ---- 文件读写（路径由调用方给）----
bool saveModPage(const std::string& path, const std::vector<State::WILayer>& layers, int w, int h,
                 int fit) {
    return writeFileUtf8(path.c_str(), serializeLayers(layers, w, h, fit));
}
bool loadModPage(const std::string& path, std::vector<State::WILayer>& layers,
                 int& w, int& h, std::string& err, int* fit) {
    std::string text;
    if (!readFileUtf8(path.c_str(), text) || text.empty()) { err = "读取失败: " + path; return false; }
    return parseLayers(text, layers, w, h, err, fit);
}

// ---- 自动往返测试：造→存→读回→再序列化，逐字节比对（等价覆盖全部字段）----
bool modSelfTest(std::string& err) {
    std::vector<State::WILayer> in;
    State::WILayer a;
    a.name = u8"图片甲"; a.path = UI_ICON("emote.png");
    a.kind = 0; a.w = 480.0f; a.h = 270.5f; a.dx = 12.5f; a.dy = -3.25f; a.ang = 17.0f;
    a.id = 7; a.opacity = 66; a.flipH = true; a.visible = false;
    a.tint = Color(0.1f, 0.2f, 0.3f, 0.4f); a.tintRole = 3; a.shape = 2;
    in.push_back(a);

    State::WILayer b;
    b.name = u8"文本 换行"; b.kind = 2; b.text = u8"你好，世界: 100%";
    b.fontSize = 33.5f; b.weight = 700; b.alignH = 2; b.alignV = 0;
    b.strokeW = 1.5f; b.strokeColor = Color(1, 0, 0, 1);
    b.textColor = Color(0.08f, 0.08f, 0.08f, 1);
    b.ctlParams.setNum(wctl::P_VAL, 42.0f);
    b.ctlParams.setStr(wctl::P_OPTS, u8"甲,乙,丙");
    in.push_back(b);

    const std::string want = serializeLayers(in, 1920, 1080, 1);
    const std::string path = "_modselftest.mod";
    if (!writeFileUtf8(path.c_str(), want)) { err = "写盘失败"; return false; }

    std::vector<State::WILayer> out; int cw = 0, ch = 0;
    std::string perr;
    int fitOut = 0;
    const bool loaded = loadModPage(path, out, cw, ch, perr, &fitOut);
    std::remove(path.c_str());
    if (!loaded) { err = "读回失败: " + perr; return false; }
    if (cw != 1920 || ch != 1080) { err = "画布尺寸不符"; return false; }
    if (fitOut != 1) { err = "布局适配档不符"; return false; }

    const std::string got = serializeLayers(out, cw, ch, fitOut);
    if (got != want) {
        size_t i = 0;
        while (i < want.size() && i < got.size() && want[i] == got[i]) ++i;
        err = "往返不一致 @" + std::to_string(i) + " [" + want.substr(i, 24) + "] vs [" + got.substr(i, 24) + "]";
        return false;
    }
    return true;
}


// ============================================================
// 页面库本地持久化（用户口径 2026-12-02：真正存本地、重启读回，不是内存模拟）
//   userdata/mods/pages/index.txt   页面列表：PAGE <len>:<id> <len>:<name> <len>:<icon>
//   userdata/mods/pages/<id>.mod    每页图层（复用上面 .mod 单页格式）
// ============================================================
namespace {

void ensurePagesDir() {
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return;
    fs->ensureDir("userdata");
    fs->ensureDir("userdata/mods");
    fs->ensureDir(kPagesDir);
}
std::string pageModPath(const std::string& id) {
    return std::string(kPagesDir) + "/" + id + ".mod";
}
} // namespace

void wiPagesSaveIndex(const State& st) {
    ensurePagesDir();
    std::string o = "PAGES 1\n";
    for (const State::WIPageEntry& p : st.wiPageList) {
        o += "PAGE ";
        o += std::to_string(p.id.size());   o += ':'; o += p.id;   o += ' ';
        o += std::to_string(p.name.size()); o += ':'; o += p.name; o += ' ';
        o += std::to_string(p.icon.size()); o += ':'; o += p.icon;
        o += '\n';
    }
    o += "END\n";
    writeFileUtf8(kPagesIndex, o);
}

bool wiPagesSaveOne(State& st, const std::string& id) {
    auto it = st.wiPages.find(id);
    if (it == st.wiPages.end()) return false;
    ensurePagesDir();
    // 画布分辨率跟着页一起存：运行时按它摆。
    // 【铁律】页面画布永远是**编辑画布 1920×1080**，不是沙盘当前那块模拟窗口画布 ——
    // 选 4:3 模拟演示时保存，会把 size 写成 1920×1440，整页 dx/dy 随之错位（用户报的真 bug）。
    const int cw = (int)kWIEditArtW, ch = (int)kWIEditArtH;
    const int fit = st.pageFit;                 // 页级布局适配：跟着这一页一起存
    const bool ok = saveModPage(pageModPath(id), it->second, cw, ch, fit);
    // 阶段 3：同一出口再导出契约 .lua（.mod 留作缓存/旧档兼容；运行时读档闭环在阶段 5）。
    std::string name = id;
    for (const State::WIPageEntry& p : st.wiPageList)
        if (p.id == id) { name = p.name; break; }
    writeFileUtf8(pageLuaPath(id).c_str(),
                  serializePageLua(id, name, it->second, cw, ch, fit));
    return ok;
}

void wiPagesDeleteFile(const std::string& id) {
    plat::IFileSystem* fs = plat::createFileSystem();
    if (fs) {
        fs->removePath(pageModPath(id));
        fs->removePath(pageLuaPath(id));
    }
}

void wiPagesLoadAll(State& st) {
    st.wiPageList.clear();
    st.wiPages.clear();
    st.wiPageInited = true;          // 无档也算「已加载」，别再塞默认条目
    std::string txt;
    if (!readFileUtf8(kPagesIndex, txt) || txt.empty()) return;
    size_t pos = 0;
    while (pos < txt.size()) {
        size_t nl = txt.find('\n', pos);
        if (nl == std::string::npos) nl = txt.size();
        std::string line = txt.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "END") break;
        if (line.rfind("PAGE ", 0) != 0) continue;
        size_t q = 5;                                   // 跳过 "PAGE "
        auto readField = [&](std::string& out) -> bool {
            const size_t colon = line.find(':', q);
            if (colon == std::string::npos) return false;
            const long n = std::strtol(line.substr(q, colon - q).c_str(), nullptr, 10);
            if (n < 0) return false;
            const size_t s = colon + 1;
            if (s + (size_t)n > line.size()) return false;
            out = line.substr(s, (size_t)n);
            q = s + (size_t)n;
            if (q < line.size() && line[q] == ' ') ++q;
            return true;
        };
        State::WIPageEntry e;
        if (!readField(e.id)) continue;
        readField(e.name);
        readField(e.icon);
        if (e.id.empty()) continue;
        st.wiPageList.push_back(std::move(e));
    }
    // 旧档迁移（用户口径 2026-12-02）：page_1 这类占位 id 不是新格式，读档时一次性换成
    // float_i_<32 位二进制>，.mod 文件跟着改名，index 重写。旧 id 只做这一遍，之后不再出现。
    {
        bool changed = false;
        for (State::WIPageEntry& p : st.wiPageList) {
            // 下划线开头 = 内部诊断临时页（_selftest_page），没有用户语义，不迁移
            if (p.id.empty() || p.id[0] == '_' || wiPageIdIsNewFormat(p.id)) continue;
            const std::string nid = wiPagesNewId(st);      // 已占用的会被跳过（列表里已有新 id）
            plat::IFileSystem* fs = plat::createFileSystem();
            if (fs) {
                const std::string from = pageModPath(p.id);
                const std::string to   = pageModPath(nid);
                if (fs->exists(from)) {
                    if (fs->exists(to)) fs->removePath(to);   // 上一次半迁移的残留，清掉再改
                    if (!fs->renamePath(from, to) && fs->copyPath(from, to))
                        fs->removePath(from);                 // 改名失败就复制+删源，别留两份
                }
                UI_LOG_INFO("[pageid] migrate %s -> %s exists=%d", p.id.c_str(), nid.c_str(),
                            (int)(fs ? fs->exists(from) : 0));
            }
            p.id = nid;
            changed = true;
        }
        if (changed) wiPagesSaveIndex(st);
    }

    for (const State::WIPageEntry& p : st.wiPageList) {
        std::vector<State::WILayer> layers;
        int cw = 0, ch = 0, fit = 0;
        std::string err;
        // 阶段 5：优先读契约 .lua（玩家改表 → 重启生效）；缺文件 / 解析失败回落 .mod 旧档兼容。
        if (!loadPageLua(pageLuaPath(p.id), layers, cw, ch, err, &fit) &&
            !loadModPage(pageModPath(p.id), layers, cw, ch, err, &fit))
            continue;
        st.wiPageFit[p.id] = fit;
        // 老档迁移（用户口径 2026-12-05）：「绝对坐标」已从下拉里去掉，
        //   读到 posMode==1 的元素一次性折成相对坐标 —— 位置数值不动，
        //   在 1920×1080 画布下画面完全一致，换比例之后才按百分比适配。
        for (State::WILayer& L : layers)
            if (L.posMode == 1) L.posMode = 0;
        st.wiPages[p.id] = std::move(layers);
    }
}

} // namespace modpage
} // namespace ui
