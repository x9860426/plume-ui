// 控件专属参数表（唯一数据源）+ 列表解析
// 新增控件：参数行写进数据（assets/ui/controls/controls.lua 的 params 段），
//   参数键 → Pid 在 ControlMeta_Lua.cpp 的 kPidBridge 登记；面板只按行类型分支，不写身份 if。
//   还没搬的种类才临时用下面的静态表（搬一件删一件）。
#include "CtlParams.h"
#include "WinControls.h"
#include "StyleTpl.h"    // 开关模板文案单源（sw::NAMES）
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ui {
namespace wctl {

namespace {

// ---- 选项表（下拉型参数共用）----
// 开关模板：文案单源取 StyleTpl.h 的 sw::NAMES（游戏ID 即下标）。
// 跳过「系统默认」（= 胶囊，跟随系统时就是它），五档 = 跟随 + 四个具体风格。
// 值语义 = 内部 switchStyle：0 跟随（绘制侧转成 -1）/ 1 方形 / 2 半圆润 / 3 机械 / 4 渐变
const char* const kSwStyleOpts[5] = { tpl::sw::NAMES[0], tpl::sw::NAMES[2], tpl::sw::NAMES[3],
                                      tpl::sw::NAMES[4], tpl::sw::NAMES[5] };
// 开关图案：整表复用 StyleTpl.h 的 swExtra::NAMES（14 项，0 = 系统跟随），
// 不另抄一份名字；绘制侧同样只有 drawSwitchExtra 这一处实现。
const char* const kSwExtraOpts[tpl::swExtra::COUNT] = {
    tpl::swExtra::NAMES[0],  tpl::swExtra::NAMES[1],  tpl::swExtra::NAMES[2],
    tpl::swExtra::NAMES[3],  tpl::swExtra::NAMES[4],  tpl::swExtra::NAMES[5],
    tpl::swExtra::NAMES[6],  tpl::swExtra::NAMES[7],  tpl::swExtra::NAMES[8],
    tpl::swExtra::NAMES[9],  tpl::swExtra::NAMES[10], tpl::swExtra::NAMES[11],
    tpl::swExtra::NAMES[12], tpl::swExtra::NAMES[13]
};
// 滑条模板：整表复用 tpl::slider::NAMES（9 档，0=系统跟随，其余是游戏ID），绘制侧只有 drawSlider 一处
const char* const kSlStyleOpts[tpl::slider::COUNT] = {
    tpl::slider::NAMES[0], tpl::slider::NAMES[1], tpl::slider::NAMES[2],
    tpl::slider::NAMES[3], tpl::slider::NAMES[4], tpl::slider::NAMES[5],
    tpl::slider::NAMES[6], tpl::slider::NAMES[7], tpl::slider::NAMES[8]
};
// 下拉按钮风格：整表复用 tpl::dropdown::NAMES（4 档，下标即游戏ID：
// 0 系统跟随 / 1 系统默认 / 2 圆角胶囊 / 3 空心描边），绘制侧只有 drawComboBtnStyled 一处
const char* const kDdStyleOpts[tpl::dropdown::COUNT] = {
    tpl::dropdown::NAMES[0], tpl::dropdown::NAMES[1],
    tpl::dropdown::NAMES[2], tpl::dropdown::NAMES[3]
};

// 参数行表本身**全部在数据里**（assets/ui/controls/controls.lua 的 params 段，阶段 4b 已全量搬完）。
// 本文件只留三样 C++ 侧不变的东西：选项组桥接（文案单源在 StyleTpl.h）、键 ↔ Pid、颜色参数串编解码。
} // namespace

int paramRowCount(int kind) {
    return luaParamRowCount(kind);
}

const ParamRow* paramRows(int kind) {
    return luaParamRows(kind);
}

const char* const* optionGroup(const char* key, int& count) {
    count = 0;
    if (!key || !*key) return nullptr;
    // 组键 → 静态选项表：文案真源在 StyleTpl.h，这里只声明「取哪几档、什么顺序」。
    if (std::strcmp(key, "sw_style") == 0) { count = 5;                    return kSwStyleOpts; }
    if (std::strcmp(key, "sw_extra") == 0) { count = tpl::swExtra::COUNT;  return kSwExtraOpts; }
    if (std::strcmp(key, "sl_style") == 0) { count = tpl::slider::COUNT;   return kSlStyleOpts; }
    if (std::strcmp(key, "dd_style") == 0) { count = tpl::dropdown::COUNT; return kDdStyleOpts; }
    if (std::strcmp(key, "div_style") == 0) { count = tpl::splitter::COUNT; return tpl::splitter::NAMES; }
    return nullptr;
}

std::string colorParamWrite(const Color& c, int token) {
    char b[64];
    if (token > 0) { std::snprintf(b, sizeof b, "t:%d", token); return b; }
    // 裸色必须**带上透明度**，否则调透明度永远存不下来（元素色/文字色/开关色全走这里）
    std::snprintf(b, sizeof b, "c:%.3f,%.3f,%.3f,%.3f",
                  (double)c.r, (double)c.g, (double)c.b, (double)c.a);
    return b;
}

bool colorParamRead(const std::string* s, int& token, Color& rgb) {
    token = 0;
    if (!s || s->empty()) return false;
    // 文本形态（属性页显示/手填）：`#RRGGBB-222`（A 十进制 0..255）、旧式 `#RRGGBBAA`、
    // 或 `(R,G,B)-222` / `(R,G,B,A)`（0..255，A 可省）
    if ((*s)[0] == '#') {
        unsigned r = 0, g = 0, b = 0, a = 255;
        const size_t n = s->size();
        if (n >= 7 && std::sscanf(s->c_str() + 1, "%2x%2x%2x", &r, &g, &b) >= 3) {
            if (n >= 8 && (*s)[7] == '-') {          // 新写法：`#RRGGBB-十进制A`
                int ad = 255;
                std::sscanf(s->c_str() + 8, "%d", &ad);
                a = (unsigned)std::max(0, std::min(255, ad));
            } else if (n >= 9) {
                std::sscanf(s->c_str() + 7, "%2x", &a);   // 旧写法：`#RRGGBBAA`
            }
            rgb = Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
            return true;
        }
        return false;
    }
    if ((*s)[0] == '(') {
        float r = 0, g = 0, b = 0, a = 255;
        const int got = std::sscanf(s->c_str() + 1, "%f,%f,%f,%f", &r, &g, &b, &a);
        if (got >= 3) {
            if (got < 4) {                           // `(R,G,B)-十进制A`
                // 找 ")-" 的位置（手写扫描，不引 <cstring>）
                const char* c0 = s->c_str();
                const char* p = nullptr;
                for (const char* q = c0; *q; q++)
                    if (q[0] == ')' && q[1] == '-') { p = q + 2; break; }
                if (p) {
                    int ad = 255;
                    std::sscanf(p, "%d", &ad);
                    a = (float)std::max(0, std::min(255, ad));
                }
            }
            rgb = Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
            return true;
        }
        return false;
    }
    if (s->size() > 2 && (*s)[0] == 't' && (*s)[1] == ':') {
        token = (int)std::strtol(s->c_str() + 2, nullptr, 10);
        return token > 0;
    }
    if (s->size() > 2 && (*s)[0] == 'c' && (*s)[1] == ':') {
        float r = 0, g = 0, b = 0, a = 1.0f;
        const int got = std::sscanf(s->c_str() + 2, "%f,%f,%f,%f", &r, &g, &b, &a);
        if (got >= 3) {
            rgb = Color(r, g, b, (got >= 4) ? a : 1.0f);   // 第 4 位 = 透明度（0..1）
            return true;
        }
    }
    return false;
}

void splitList(const std::string& s, std::vector<std::string>& out, bool keepEmpty) {
    out.clear();
    // 中文逗号 / 顿号先归一到 ASCII 逗号（UTF-8 三字节），再按单字节切
    std::string t = s;
    auto norm = [&t](const char* pat) {
        size_t p = 0;
        while ((p = t.find(pat, p)) != std::string::npos) { t.replace(p, 3, ","); p += 1; }
    };
    norm(u8"，");
    norm(u8"、");
    if (t.empty()) return;             // 空串 = 没有列表（不是「一项空」）
    auto trim = [](std::string& x) {
        while (!x.empty() && std::isspace((unsigned char)x.front())) x.erase(x.begin());
        while (!x.empty() && std::isspace((unsigned char)x.back())) x.pop_back();
    };
    std::string cur;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] != ',') { cur += t[i]; continue; }
        trim(cur);
        if (!cur.empty() || keepEmpty) out.push_back(cur);   // keepEmpty = 位置必须留着（空槽不许塌位）
        cur.clear();
    }
    trim(cur);
    if (!cur.empty() || keepEmpty) out.push_back(cur);
}

void splitDelim(const std::string& s, char delim, std::vector<std::string>& out, bool keepEmpty) {
    out.clear();
    // 全角「｜」（UTF-8 三字节）先归一到半角 '|'，两种写法都能用
    std::string t = s;
    if (delim == '|') {
        size_t p = 0;
        while ((p = t.find(u8"｜", p)) != std::string::npos) { t.replace(p, 3, "|"); p += 1; }
    }
    std::string cur;
    for (char ch : t) {
        if (ch != delim) { cur += ch; continue; }
        out.push_back(cur);
        cur.clear();
    }
    if (!cur.empty() || keepEmpty || !t.empty()) out.push_back(cur);
}

std::string joinList(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++) {
        if (i) s += u8"，";
        s += v[i];
    }
    return s;
}

// ---- 分段 / 页签一格：`图标|文本|常态底|停留底|选中底|字色|透明度`（写回时末尾加 `@2`）----
// 老档（5 段、没有 @2）自动折算：底 既是常态也是选中（老档就这两种状态共用一个色）。
void segSlotParse(const std::string& slot, std::vector<std::string>& f) {
    std::vector<std::string> raw;
    splitDelim(slot, '|', raw, true);
    bool v2 = false;
    if (!raw.empty() && raw.back() == "@2") { v2 = true; raw.pop_back(); }
    f.assign((size_t)kSegFieldN, std::string());
    if (v2) {
        for (size_t i = 0; i < raw.size() && i < (size_t)kSegFieldN; i++) f[i] = raw[i];
        return;
    }
    // 老档：文本|底|停留|字色|透明度
    f[0] = std::string();                                  // 图标
    f[1] = raw.size() > 0 ? raw[0] : std::string();         // 文本
    f[2] = raw.size() > 1 ? raw[1] : std::string();         // 常态底
    f[3] = raw.size() > 2 ? raw[2] : std::string();         // 停留底
    f[4] = raw.size() > 1 ? raw[1] : std::string();         // 选中底 = 老档的「底」
    f[5] = raw.size() > 3 ? raw[3] : std::string();         // 文字色
    f[6] = raw.size() > 4 ? raw[4] : std::string();         // 透明度
}

std::string segSlotJoin(const std::vector<std::string>& f) {
    std::string s;
    for (int i = 0; i < kSegFieldN; i++) {
        if (i) s += "|";
        if (i < (int)f.size()) s += f[(size_t)i];
    }
    s += "|@2";                                            // 版本标记：新格式不会再被当老档读
    return s;
}


} // namespace wctl
} // namespace ui
