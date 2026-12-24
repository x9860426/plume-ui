// ControlMeta_Lua.cpp：控件种类表（08 分片 §6.5）→ C++ 内存镜像。
//
// 定位：配置表层（§4.1）。种类清单、显示名、默认尺寸/文字、状态位、参数行表（阶段 4b）
// 全部从 `assets/ui/controls/controls.lua` 加载；编辑器与运行时同读这一份。
// 未搬数据的控件种类，paramRows 回落 C++ 静态表（双轨过渡，逐类收编）。
//
// 与页面表加载器同一口径：独立懒初始化 Lua state，只开 base/table/string/math/utf8，
// 不开 io/os/debug，不绑世界 / ui 回调。
#include "WinControls.h"
#include "CtlParams.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ui {
namespace wctl {
namespace {

// 镜像条目：元数据全部用 std::string 持有，避免 Lua state 内字符串指针悬空。
struct MetaEntry {
    std::string name;
    std::string text;
    float w = 0.0f, h = 0.0f;
    int   segs = 0;
    bool  hasOn = false, hasVal = false, hasIdx = false, hasText = false;
};

lua_State* metaState() {
    static lua_State* L = nullptr;
    if (!L) {
        L = luaL_newstate();
        if (!L) return nullptr;
        luaL_requiref(L, LUA_GNAME, luaopen_base, 1);      lua_pop(L, 1);
        luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(L, 1);
        luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(L, 1);
        luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);  lua_pop(L, 1);
        luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);  lua_pop(L, 1);
    }
    return L;
}

// 稳定键 ↔ CtlKind 桥接（唯一映射表；键稳定、不复用、不随显示名改动）。
struct Bridge { const char* key; CtlKind kind; };
const Bridge kBridge[] = {
    { "switch",      CTL_SWITCH },
    { "slider",      CTL_SLIDER },
    { "counter",     CTL_COUNTER },
    { "input",       CTL_INPUT },
    { "check",       CTL_CHECK },
    { "dropdown",    CTL_DROPDOWN },
    { "segmented",   CTL_SEGMENTED },
    { "seg_v",       CTL_SEG_V },
    { "tab_h",       CTL_TAB_H },
    { "tab_v",       CTL_TAB_V },
    { "button",      CTL_BUTTON },
    { "textbtn",     CTL_TEXTBTN },
    { "progress",    CTL_PROGRESS },
    { "ring",        CTL_RING },
    { "palette",     CTL_PALETTE },
    { "cells",       CTL_CELLS },
    { "winbtns",     CTL_WINBTNS },
    { "scrollbox",   CTL_SCROLLBOX },
    { "sandbox",     CTL_SANDBOX },
    { "divider",     CTL_DIVIDER },
    { "fold",        CTL_FOLD },
    { "fold_frame",  CTL_FOLD_FRAME },
    { "superbtn",    CTL_SUPER_BTN },
    { "opt_switch",  CTL_OPTION_SWITCH },
};

std::vector<MetaEntry> g_meta;      // 按 CtlKind 下标
std::vector<int>       g_order;     // 展示位 → CtlKind
std::map<std::string, int> g_keyKind;
bool g_metaLoaded = false;

// ============================================================
// 参数行镜像（阶段 4b）
//
// ParamRow 里的 const char* 必须指向常驻且地址稳定的文本，所以：
//   行标签 / 本地选项文本 → deque<string>（push 不搬家）
//   选项指针数组           → deque<vector<const char*>>（同样不搬家）
// 镜像块用 unique_ptr 持有：地址固定，不会随容器扩容被搬走。
// ============================================================
struct ParamBlock {
    std::deque<std::string>              texts;    // 行标签 / 本地选项文本
    std::deque<std::vector<const char*>> optPtrs;  // 选项指针数组（地址稳定）
    std::vector<ParamRow>                rows;     // 构建完再取 data()，之后不再改
    std::string                          secName[4]; // 分组名（数据里 secs = {...}；空 = 通用名）
};

std::vector<std::unique_ptr<ParamBlock>> g_pblocks;   // 按 CtlKind 下标

// 同族归一：竖向分段 / 竖向页签复用横向同一张参数表（数据只写一份）。
int paramFamily(int kind) {
    switch (kind) {
    case CTL_SEG_V: return CTL_SEGMENTED;
    case CTL_TAB_V: return CTL_TAB_H;
    default:        return kind;
    }
}

// 稳定参数键 ↔ Pid（唯一桥接表；键小写、全局唯一、不复用）。
// 注意：同一语义在不同控件是不同 Pid，所以样式类键必须带控件族前缀（sw_style / sl_style…）。
struct PidBridge { const char* key; int pid; };
const PidBridge kPidBridge[] = {
    { "on",             P_ON },
    { "val",            P_VAL },
    { "idx",            P_IDX },
    { "label",          P_LABEL },
    { "seg_labels",     P_SEG_LABELS },
    { "opts",           P_OPTS },
    { "segs",           P_SEGS },
    { "cell_rows",      P_CELL_ROWS },
    { "div_style",      P_DIV_STYLE },
    { "show_pct",       P_SHOW_PCT },
    { "label_pos",      P_LABEL_POS },
    { "on_pos",         P_ON_POS },
    { "text_color",     P_TEXT_COLOR },
    { "ctl_color",      P_CTL_COLOR },
    { "text_font",      P_TEXT_FONT },
    { "text_scale",     P_TEXT_SCALE },
    { "disabled",       P_DISABLED },
    { "btn_color",      P_BTN_COLOR },
    { "toggle_size",    P_TOGGLE_SIZE },
    { "btn_style",      P_BTN_STYLE },
    { "on_side",        P_ON_SIDE },
    { "sw_style",       P_SW_STYLE },
    { "sw_pattern",     P_SW_EXTRA },
    { "sl_style",       P_SL_STYLE },
    { "show_val",       P_SHOW_VAL },
    { "val_fmt",        P_VAL_FMT },
    { "knob",           P_SL_KNOB },
    { "min",            P_SL_MIN },
    { "max",            P_SL_MAX },
    { "val_pos",        P_SL_VALPOS },
    { "gap",            P_SL_GAP },
    { "sel_text",       P_SEL_TEXT },
    { "dd_style",       P_DD_STYLE },
    { "seg_vis",        P_SEG_VIS },
    { "tab_gap",        P_TAB_GAP },
    { "underline",      P_UNDERLINE },
    { "hover_bg",       P_HOVER_COLOR },
    { "hover_text",     P_HOVER_TEXT },
    { "sel_bg",         P_SEL_BG },
    { "sel_text_color", P_SEL_TEXT_COLOR },
    { "hover_sel_bg",   P_HOVER_SEL_BG },
    { "hover_sel_text", P_HOVER_SEL_TEXT },
    { "off_bg",         P_OFF_BG },
    { "track_color",    P_TRACK_COLOR },
    { "fill_color",     P_FILL_COLOR },
    { "knob_color",     P_KNOB_COLOR },
    { "tick_color",     P_TICK_COLOR },
    { "round_mode",     P_ROUND_MODE },
    { "round",          P_ROUND },
    { "ring_w",         P_RING_W },
    { "text_pos",       P_TXT_POS },
    { "show_alpha",     P_SHOW_ALPHA },
    { "color_fmt",      P_COLOR_FMT },
    { "wb_btns",        P_WB_BTNS },
    { "sb_dir",         P_SB_DIR },
    { "sb_bar",         P_SB_BAR },
  { "sb_show",        P_SB_SHOW },
    { "sb_w",           P_SB_W },
    { "sb_h",           P_SB_H },
    { "div_dir",        P_DIV_DIR },
    { "div_bind",       P_DIV_BIND },
    { "div_bind2",      P_DIV_BIND2 },
    { "cell_size",      P_CELL_SIZE },
    { "cell_gap",       P_CELL_GAP },
    { "cell_square",    P_CELL_SQUARE },
    { "cell_base",      P_CELL_BASE },
    { "cell_round",     P_CELL_ROUND },
    { "cell_count",     P_CELL_COUNT },
    { "cell_color",     P_CELL_COLOR },
    { "cell_h",         P_CELL_H },
    { "fold_open",      P_FOLD_OPEN },
    { "fold_head",      P_FOLD_HEAD },
    { "fold_mark",      P_FOLD_MARK },
    { "fold_card",      P_FOLD_CARD },
    { "fold_headbg",    P_FOLD_HEADBG },
    { "fold_body",      P_FOLD_BODY },
    { "fold_markc",     P_FOLD_MARKC },
    { "seg_igap",       P_SEG_IGAP },
    { "text_alpha",     P_TEXT_ALPHA },
    { "icon_pos",       P_ICON_POS },
    { "seg_mode",       P_SEG_MODE },
    { "seg_xoff",       P_SEG_XOFF },
    { "color_mode",     P_SEG_COLOR_MODE },
    { "seg_alpha_all",  P_SEG_ALPHA_ALL },
    { "img",            P_SUP_IMG },
    { "img_fit",        P_SUP_FIT },
    { "img_pad",        P_SUP_PAD },
    { "sup_anch",       P_SUP_ANCH },
    { "sup_size",       P_SUP_SIZE },
    { "sup_dx",         P_SUP_DX },
    { "sup_dy",         P_SUP_DY },
    { "sup_alpha",      P_SUP_ALPHA },
    { "img2",           P_SUP2_IMG },
    { "img2_fit",       P_SUP2_FIT },
    { "img2_anch",      P_SUP2_ANCH },
    { "img2_size",      P_SUP2_SIZE },
    { "img2_dx",        P_SUP2_DX },
    { "img2_dy",        P_SUP2_DY },
    { "img2_alpha",     P_SUP2_ALPHA },
    { "img2_tint",      P_SUP2_TINT },
    { "img2_hover",     P_SUP2_HOVER },
    { "sup_text",       P_SUP_TEXT },
    { "sup_tanch",      P_SUP_TANCH },
    { "sup_tdx",        P_SUP_TDX },
    { "sup_tdy",        P_SUP_TDY },
    { "sup_tsize",      P_SUP_TSIZE },
    { "sup_talpha",     P_SUP_TALPHA },
    { "sup_tcolor",     P_SUP_TCOLOR },
    { "sup_thover",     P_SUP_THOVER },
    { "sup_tint",       P_SUP_TINT },
    { "sup_talign",     P_SUP_TALIGN },
    { "sup_tshadow",    P_SUP_TSHADOW },
    { "sup_tshdist",    P_SUP_TSHDIST },
    { "sup_tshang",     P_SUP_TSHANG },
    { "sup_tshcolor",   P_SUP_TSHCOLOR },
    { "sup_tstroke",    P_SUP_TSTROKE },
    { "sup_tstrokec",   P_SUP_TSTROKEC },
    { "sup_num",        P_SUP_NUM },
    { "sup_nsize",      P_SUP_NSIZE },
    { "sup_ndx",        P_SUP_NDX },
    { "sup_ndy",        P_SUP_NDY },
    { "sup_nalpha",     P_SUP_NALPHA },
    { "sup_ncolor",     P_SUP_NCOLOR },
    { "sup_nhover",     P_SUP_NHOVER },
};

int pidByKey(const std::string& key) {
    for (const PidBridge& b : kPidBridge)
        if (key == b.key) return b.pid;
    return 0;   // 0 = 未知键（Pid 从 1 起，0 保留给「没有」）
}

int rowTypeOf(const std::string& t) {
    if (t == "num")    return PR_NUM;
    if (t == "drop")   return PR_DROP;
    if (t == "text")   return PR_TEXT;
    if (t == "toggle") return PR_TOGGLE;
    if (t == "color")  return PR_COLOR;
    if (t == "font")   return PR_FONT;
    if (t == "opt2")   return PR_OPT2;
    if (t == "bind")   return PR_BIND;
    if (t == "image")  return PR_IMAGE;
    return PR_TEXT;
}

ParamBlock& blockOf(int kind) {
    auto& p = g_pblocks[kind];
    if (!p) p = std::make_unique<ParamBlock>();
    return *p;
}

// 栈顶 = 某种类的 params 数组；逐行建镜像。未识别的参数键丢弃（自检按行数差立刻暴露）。
void buildParamBlock(lua_State* L, int kind) {
    const int n = (int)luaL_len(L, -1);
    if (n <= 0) return;
    ParamBlock& B = blockOf(kind);
    B.rows.clear();
    for (auto& sn : B.secName) sn.clear();
    // 可选：表里带 secs = { "主图", "副图", … }（最多 4 段）→ 面板分组标题用这份；
    // 不写 = 通用「参数 / 结构 / 外观」。数组部分是行表，字符串键不影响 luaL_len。
    lua_getfield(L, -1, "secs");
    if (lua_istable(L, -1)) {
        const int sn = (int)luaL_len(L, -1);
        for (int i = 1; i <= sn && i <= 4; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_isstring(L, -1)) B.secName[i - 1] = lua_tostring(L, -1);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);   // secs

    auto str = [&](const char* f) -> std::string {
        lua_getfield(L, -1, f);
        std::string s = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
        lua_pop(L, 1); return s;
    };
    auto num = [&](const char* f, float d) -> float {
        lua_getfield(L, -1, f);
        float v = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : d;
        lua_pop(L, 1); return v;
    };

    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, -1, i);
        if (!lua_istable(L, -1)) { lua_pop(L, 1); continue; }

        const int pid = pidByKey(str("key"));
        if (pid == 0) { lua_pop(L, 1); continue; }

        ParamRow row{};
        row.id      = pid;
        row.type    = rowTypeOf(str("type"));
        row.label   = B.texts.emplace_back(str("label")).c_str();
        row.mn      = num("mn", 0.0f);
        row.mx      = num("mx", 0.0f);
        row.step    = num("step", 0.0f);
        row.section = (int)num("section", 0.0f);
        row.def     = num("def", 0.0f);

        lua_getfield(L, -1, "opts");
        if (lua_isstring(L, -1)) {
            // "@组键" = 与游戏 ID 绑定的样式/图案选项，文案单源在 C++ StyleTpl
            const std::string gk = lua_tostring(L, -1);
            if (!gk.empty() && gk[0] == '@') {
                int cnt = 0;
                const char* const* names = optionGroup(gk.c_str() + 1, cnt);
                row.opts = names;
                row.optN = names ? cnt : 0;
            }
        } else if (lua_istable(L, -1)) {
            // 本地纯展示选项：文本进常驻 deque，再建指针数组
            const int on = (int)luaL_len(L, -1);
            std::vector<const char*> ptrs;
            ptrs.reserve(on);
            for (int k = 1; k <= on; ++k) {
                lua_rawgeti(L, -1, k);
                std::string t = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
                lua_pop(L, 1);
                ptrs.push_back(B.texts.emplace_back(t).c_str());
            }
            row.optN = on;
            if (on > 0) {
                B.optPtrs.push_back(std::move(ptrs));
                row.opts = B.optPtrs.back().data();
            }
        }
        lua_pop(L, 1);   // opts

        B.rows.push_back(row);
        lua_pop(L, 1);   // row
    }
}

void ensureLoaded() {
    if (g_metaLoaded) return;
    g_meta.assign(CTL_COUNT, MetaEntry{});
    g_pblocks.clear();
    g_pblocks.resize(CTL_COUNT);   // 默认构造 = nullptr（unique_ptr 不可拷贝，不能用 assign）
    g_order.clear();
    g_keyKind.clear();
    for (const Bridge& b : kBridge) g_keyKind[b.key] = b.kind;

    lua_State* L = metaState();
    if (!L) return;
    if (luaL_loadfile(L, "assets/ui/controls/controls.lua") != LUA_OK) { lua_pop(L, 1); return; }
    if (lua_pcall(L, 0, 1, 0) != LUA_OK)                              { lua_pop(L, 1); return; }
    if (!lua_istable(L, -1))                                           { lua_pop(L, 1); return; }

    // controls[key] → meta[kind]
    lua_getfield(L, -1, "controls");
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2) != 0) {
            const std::string key = lua_isstring(L, -2) ? lua_tostring(L, -2) : "";
            auto it = g_keyKind.find(key);
            if (it == g_keyKind.end()) { lua_pop(L, 1); continue; }
            MetaEntry& e = g_meta[it->second];

            auto str = [&](const char* f) -> std::string {
                lua_getfield(L, -1, f);
                std::string s = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
                lua_pop(L, 1); return s;
            };
            auto num = [&](const char* f, float d) -> float {
                lua_getfield(L, -1, f);
                float v = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : d;
                lua_pop(L, 1); return v;
            };
            auto boole = [&](const char* f, bool d) -> bool {
                lua_getfield(L, -1, f);
                bool v = lua_isboolean(L, -1) ? lua_toboolean(L, -1) != 0 : d;
                lua_pop(L, 1); return v;
            };

            e.name = str("name");
            e.text = str("text");
            e.w = num("w", 0.0f);
            e.h = num("h", 0.0f);
            e.segs = (int)num("segs", 0.0f);
            e.hasOn = boole("hasOn", false);
            e.hasVal = boole("hasVal", false);
            e.hasIdx = boole("hasIdx", false);
            e.hasText = boole("hasText", false);
            lua_pop(L, 1);   // value
        }
    }
    lua_pop(L, 1);   // controls

    // order 数组 → g_order（展示位顺序）
    lua_getfield(L, -1, "order");
    if (lua_istable(L, -1)) {
        const int n = (int)luaL_len(L, -1);
        for (int i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            const std::string key = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
            lua_pop(L, 1);
            auto it = g_keyKind.find(key);
            if (it != g_keyKind.end()) g_order.push_back(it->second);
        }
    }
    lua_pop(L, 1);

    // params[种类键] → 参数行镜像（阶段 4b）；没写的种类保持空 = 回落静态表
    lua_getfield(L, -1, "params");
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2) != 0) {
            const std::string key = lua_isstring(L, -2) ? lua_tostring(L, -2) : "";
            auto it = g_keyKind.find(key);
            if (it == g_keyKind.end() || !lua_istable(L, -1)) { lua_pop(L, 1); continue; }
            buildParamBlock(L, it->second);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    g_metaLoaded = true;
}

// 兜底元数据（镜像未就绪 / 越界时用，不再保留整份静态表）。
const MetaEntry& fallbackEntry() {
    static const MetaEntry fb{ u8"控件", u8"", 300.0f, 80.0f, 0, false, false, false, true };
    return fb;
}

const MetaEntry& entryOf(int kind) {
    ensureLoaded();
    if (kind >= 0 && kind < CTL_COUNT) return g_meta[kind];
    return fallbackEntry();
}

} // namespace

const CtlDef& ctlDef(int kind) {
    static CtlDef cache;
    const MetaEntry& e = entryOf(kind);
    cache.name  = e.name.c_str();
    cache.w     = e.w;
    cache.h     = e.h;
    cache.text  = e.text.c_str();
    cache.segs  = e.segs;
    cache.hasOn = e.hasOn;
    cache.hasVal= e.hasVal;
    cache.hasIdx= e.hasIdx;
    cache.hasText=e.hasText;
    return cache;
}

int ctlOrder(int pos) {
    ensureLoaded();
    if (!g_order.empty()) {
        const int i = std::min(std::max(pos, 0), (int)g_order.size() - 1);
        return g_order[i];
    }
    return std::min(std::max(pos, 0), (int)CTL_COUNT - 1);
}

int controlKindByKey(const std::string& key) {
    ensureLoaded();
    auto it = g_keyKind.find(key);
    return (it != g_keyKind.end()) ? it->second : -1;
}

const char* controlKeyByKind(int kind) {
    for (const Bridge& b : kBridge)
        if (b.kind == (CtlKind)kind) return b.key;
    return "";
}

int luaParamRowCount(int kind) {
    ensureLoaded();
    const int fam = paramFamily(kind);
    if (fam < 0 || fam >= (int)g_pblocks.size() || !g_pblocks[fam]) return 0;
    return (int)g_pblocks[fam]->rows.size();
}

const ParamRow* luaParamRows(int kind) {
    ensureLoaded();
    const int fam = paramFamily(kind);
    if (fam < 0 || fam >= (int)g_pblocks.size() || !g_pblocks[fam]) return nullptr;
    if (g_pblocks[fam]->rows.empty()) return nullptr;
    return g_pblocks[fam]->rows.data();
}

const char* paramSectionName(int kind, int sec) {
    ensureLoaded();
    const int fam = paramFamily(kind);
    if (fam < 0 || fam >= (int)g_pblocks.size() || !g_pblocks[fam]) return nullptr;
    if (sec < 0 || sec >= 4) return nullptr;
    const std::string& s = g_pblocks[fam]->secName[sec];
    return s.empty() ? nullptr : s.c_str();
}

int paramPidByKey(const std::string& key) {
    ensureLoaded();
    return pidByKey(key);
}

const char* paramKeyByPid(int pid) {
    ensureLoaded();
    for (const PidBridge& b : kPidBridge)
        if (b.pid == pid) return b.key;
    return "";
}

} // namespace wctl
} // namespace ui
