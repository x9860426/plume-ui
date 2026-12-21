// AI生成
// 字体标记实现（口径与标签表见 TextTag.h）
// 归属：UI 引擎层（src/ui，编进 ui_engine）。解析、量宽、绘制全在此一处；
// 宿主（AppWindow / 页面 / Lua 桥）只调 API，不许自己再切字符串或自算位置。
#include "TextTag.h"

#include "Element.h"            // drawLine（下划线原语）
#include "ThemeItems.h"         // 系统配色项表（[#n] / [#名字] 的唯一数据源）
#include "win/UiTime.h"         // ui::nowSec：全工程唯一时间源（闪烁只读它）
#include "win/WinControls.h"    // wctl::measureTextScaled / drawTextScaled / textScaleOf
#include "win/UiContext.h"      // g_uiCtx.scale：逻辑像素 → 屏幕像素的唯一换算因子
#include "../core/Num.h"        // parseFloat / parseInt：字符串转数字的唯一出处

#include <algorithm>
#include <cmath>
#include <utility>

namespace ui {

namespace {

// ---- 本模块的派生基准（改观感只动这几个比例，不写死像素）----
constexpr float kBlinkDefaultSec    = 0.25f;  // [s] 不写间隔时的每拍时长
constexpr float kMinBlinkSec        = 0.01f;  // 间隔下限：0 会让透明度每帧翻转
constexpr float kBoldOffsetRatio    = 0.05f;  // 假粗体：往右下压第二遍的偏移 = 字号 × 0.05
constexpr float kUnderlineGapRatio  = 0.10f;  // 下划线离基线 = 字号 × 0.10
constexpr float kUnderlineThickRatio = 0.07f; // 下划线粗细 = 字号 × 0.07
constexpr float kMinFontPx          = 6.0f;   // 字号下限：再小就成糊点
constexpr float kMaxFontPx          = 200.0f; // 字号上限：防手滑写 [f=2000] 把字画到屏外
constexpr float kRunLineRatio       = 1.35f;  // 一段字的行框高 = 该段字号 × 该比例（放得下上下延伸，不被系统等比缩回）
constexpr float kMaxGapPx           = 100.0f; // 字距手写上限：再大就是手滑（[-100, 100] 之外算认不出）
constexpr float kGapMinRatio        = -0.5f;  // 字距最紧 = -0.5 个字号（再紧字就叠在一起）
constexpr float kGapMaxRatio        = 3.0f;   // 字距最松 = 3 个字号

// 整行统一透明度乘进颜色（颜色只在解析时算一次，绘制不再改 alpha）
Color withA(const Color& c, float alpha) { return Color(c.r, c.g, c.b, c.a * alpha); }

std::string trimCopy(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
    return s.substr(b, e - b);
}

std::vector<std::string> splitBy(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char ch : s) {
        if (ch == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(ch);
    }
    out.push_back(cur);
    return out;
}

// 单个字母色板（语义色，固定值；`[N]` 不在这里，它 = 调用方给的 base）
bool paletteColor(char key, Color& out) {
    switch (key) {
        case 'R': out = Color::Red();     return true;
        case 'G': out = Color::Green();   return true;
        case 'B': out = Color::Blue();    return true;
        case 'Y': out = Color::Yellow();  return true;
        case 'P': out = Color::Magenta(); return true;
        case 'K': out = Color::Black();   return true;
        case 'O': out = Color::rgb(255, 140, 40); return true;
        default:  return false;
    }
}

// [(r,g,b)] / [(r,g,b,a)]：0..255，第 4 位是透明度；与设置页颜色框写法一致
bool parseRgbTag(const std::string& t, float alpha, Color& out) {
    if (t.size() < 5 || t.front() != '(' || t.back() != ')') return false;
    const std::vector<std::string> parts = splitBy(t.substr(1, t.size() - 2), ',');
    if (parts.size() < 3 || parts.size() > 4) return false;
    int v[4] = {255, 255, 255, 255};
    for (size_t i = 0; i < parts.size(); ++i) {
        if (!parseInt(trimCopy(parts[i]), v[i])) return false;
        if (v[i] < 0 || v[i] > 255) return false;
    }
    out = withA(Color::rgb((uint8_t)v[0], (uint8_t)v[1], (uint8_t)v[2], (uint8_t)v[3]), alpha);
    return true;
}

// [#编号] / [#名字]：**精确取系统配色**。数据源只有引擎那份色项表（ThemeItems.cpp）：
//   · 全数字 = 编号（1 起，与颜色参数串 t:<n> 同一套；0 与越界都算认不出）；
//   · 其它 = 表格里的显示名，整串相等才算命中（不做模糊匹配）；
//   · 值在这里现查当前主题，所以切主题后同一段文字自动换色。
bool parseSystemColorTag(const std::string& t, float alpha, Color& out) {
    if (t.size() < 2 || t[0] != '#') return false;
    const std::string key = trimCopy(t.substr(1));
    if (key.empty()) return false;
    int idx = -1;
    bool allDigits = true;
    for (char ch : key) { if (ch < '0' || ch > '9') { allDigits = false; break; } }
    if (allDigits) {
        int n = 0;
        if (!parseInt(key, n)) return false;
        if (n < 1 || n > theme::colorItemCount()) return false;
        idx = n - 1;
    } else {
        idx = theme::colorItemFind(key.c_str());
    }
    if (idx < 0) return false;
    out = withA(theme::colorItemValue(idx), alpha);
    return true;
}

// 逻辑像素 → 屏幕像素的唯一换算（与 textScaleOf 同源：px × scale × 悬浮窗放大）。
// 字距、假粗体偏移、行框高、下划线粗细都按它换成屏幕单位 —— 不在这里另算一份比例。
float screenPerLogic() { return g_uiCtx.scale * wctl::kWinFontScale; }

// 按码点切（汉字 3 字节也不许切半个）：返回 {起始下标, 结束下标} 列表
std::vector<std::pair<size_t, size_t>> utf8Spans(const std::string& s) {
    std::vector<std::pair<size_t, size_t>> out;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = (unsigned char)s[i];
        size_t n = 1;
        if (c >= 0xF0) n = 4;
        else if (c >= 0xE0) n = 3;
        else if (c >= 0xC0) n = 2;
        if (i + n > s.size()) n = 1;          // 截断的多字节尾巴：当单字节处理，不越界
        out.push_back({ i, i + n });
        i += n;
    }
    return out;
}

// 一段的字间距（**屏幕像素**）：按字号夹取，再按系统缩放换算；0 = 正常字距（走整串绘制的快路）
float runGapScreen(const TagRun& r, float rpx) {
    if (r.gapPx == 0.0f) return 0.0f;
    float g = std::max(rpx * kGapMinRatio, std::min(rpx * kGapMaxRatio, r.gapPx));
    return g * screenPerLogic();
}

// 一段的绘制/量宽宽度（**屏幕像素**）：整串宽 + 字距 × 间隙数（间隙数 = 字数 - 1）
float tagRunWidth(Font* f, const TagRun& r, float px) {
    if (r.text.empty()) return 0.0f;
    const float rpx = tagRunPx(r, px);
    const float w = wctl::measureTextScaled(f, r.text.c_str(), rpx);
    const float gap = runGapScreen(r, rpx);
    if (gap == 0.0f) return w;
    const int n = (int)utf8Spans(r.text).size();
    return w + gap * (float)std::max(0, n - 1);
}

// 解析器状态机 = 当前生效的样式（标签只改状态，文字按状态切段）
struct ParseState {
    Color color;
    bool  bold = false;
    bool  underline = false;
    std::vector<Color> blinkColors;   // 非空 = 在闪
    float blinkSec = 0.0f;
    float pxAbs = 0.0f;               // >0 = 绝对字号；0 = 不覆盖
    float pxDelta = 0.0f;             // 相对整行字号的增减
    float gapPx = 0.0f;               // 字间距（逻辑像素，每两个字之间额外留的距）
};

// [f=24] / [f+4] / [f-4] / [f]：字号。绝对与相对都给，行内重点最常用「相对」。
bool parseFontTag(const std::string& t, ParseState& st) {
    if (t == "f") { st.pxAbs = 0.0f; st.pxDelta = 0.0f; return true; }   // 回到整行字号
    if (t.size() < 2) return false;
    float v = 0.0f;
    if (t[1] == '=') {
        if (!parseFloat(trimCopy(t.substr(2)), v)) return false;
        if (v < kMinFontPx || v > kMaxFontPx) return false;              // 越界当认不出（原样显示）
        st.pxAbs = v;
        st.pxDelta = 0.0f;
        return true;
    }
    if (t[1] == '+' || t[1] == '-') {
        if (!parseFloat(trimCopy(t.substr(2)), v)) return false;
        st.pxAbs = 0.0f;
        st.pxDelta = (t[1] == '-') ? -v : v;
        return true;
    }
    return false;
}

// [k=2] / [k+2] / [k-2] / [k]：字间距（每两个字之间额外留的逻辑像素，负数收紧）。
// 夹取在绘制/量宽时按字号算（runGapScreen），这里只管「写进来的是不是合法数」。
bool parseGapTag(const std::string& t, ParseState& st) {
    if (t == "k") { st.gapPx = 0.0f; return true; }                    // 回到正常字距
    if (t.size() < 2) return false;
    float v = 0.0f;
    if (t[1] == '=') {
        if (!parseFloat(trimCopy(t.substr(2)), v)) return false;
        if (v < -kMaxGapPx || v > kMaxGapPx) return false;             // 手滑写大了：当认不出
        st.gapPx = v;
        return true;
    }
    if (t[1] == '+' || t[1] == '-') {                                  // 在当前字距上加减（可叠加）
        if (!parseFloat(trimCopy(t.substr(2)), v)) return false;
        float g = st.gapPx + ((t[1] == '-') ? -v : v);
        st.gapPx = std::max(-kMaxGapPx, std::min(kMaxGapPx, g));
        return true;
    }
    return false;
}

// [s] / [s=间隔] / [s=间隔,R>G>B]：色序列里可用 N（= 当前色）或字母或 (r,g,b)
bool parseBlinkTag(const std::string& t, ParseState& st, float alpha) {
    if (t.size() == 1) {                        // [s]：本色闪，默认 0.25 秒
        st.blinkSec = kBlinkDefaultSec;
        st.blinkColors.assign(1, st.color);
        return true;
    }
    if (t[1] != '=') return false;              // 不是 [s=...] 就不是本标签
    const std::vector<std::string> parts = splitBy(t.substr(2), ',');
    float sec = 0.0f;
    if (parts.empty() || !parseFloat(trimCopy(parts[0]), sec)) return false;
    std::vector<Color> seq;
    for (size_t i = 1; i < parts.size(); ++i) {
        for (const std::string& seg : splitBy(trimCopy(parts[i]), '>')) {
            const std::string ct = trimCopy(seg);
            if (ct.empty()) continue;
            Color col;
            if (ct == "N") col = st.color;
            else if (ct.size() == 1 && paletteColor(ct[0], col)) col = withA(col, alpha);
            else if (ct[0] == '#') { if (!parseSystemColorTag(ct, alpha, col)) continue; }
            else if (!parseRgbTag(ct, alpha, col)) continue;   // 认不出的色跳过，不炸整行
            seq.push_back(col);
        }
    }
    if (seq.empty()) seq.push_back(st.color);   // 只给了间隔没给色：本色闪
    st.blinkSec = std::max(kMinBlinkSec, sec);
    st.blinkColors = std::move(seq);
    return true;
}

// 处理一个 [...] 的内容；false = 认不出（调用方把整段方括号原样显示）
bool parseOneTag(const std::string& tagRaw, ParseState& st, const Color& base, float alpha) {
    const std::string t = trimCopy(tagRaw);
    if (t.empty()) return false;
    if (t == "no") {                            // 全清
        st.color = base; st.bold = false; st.underline = false;
        st.blinkColors.clear(); st.blinkSec = 0.0f;
        st.pxAbs = 0.0f; st.pxDelta = 0.0f; st.gapPx = 0.0f;
        return true;
    }
    if (t == "b")  { st.bold = true;  return true; }
    if (t == "/b") { st.bold = false; return true; }
    if (t == "u")  { st.underline = true;  return true; }
    if (t == "/u") { st.underline = false; return true; }
    if (t == "/s") { st.blinkColors.clear(); st.blinkSec = 0.0f; return true; }
    if (t[0] == 'f') return parseFontTag(t, st);
    if (t[0] == 'k') return parseGapTag(t, st);
    if (t[0] == 's') return parseBlinkTag(t, st, alpha);
    if (t[0] == '#') {                          // 系统配色项（编号或名字）
        Color c;
        if (!parseSystemColorTag(t, alpha, c)) return false;
        st.color = c;
        return true;
    }
    if (t[0] == '(') {                          // 自定义 RGB
        Color c;
        if (!parseRgbTag(t, alpha, c)) return false;
        st.color = c;
        return true;
    }
    if (t.size() == 1) {
        if (t[0] == 'N') { st.color = base; return true; }   // 默认色 = 调用方 base（通常主题文字色）
        Color c;
        if (paletteColor(t[0], c)) { st.color = withA(c, alpha); return true; }
    }
    return false;
}

// 闪烁相位：整周期 = 2 × 每拍 × 色数（前半拍显示该色、后半拍透明）。
// 只按 now 推，不存起始时刻、不挂定时器 —— 模块里没有第二个计时源。
bool blinkColorAt(const TagRun& r, double now, Color& out) {
    const int n = (int)r.blinkColors.size();
    if (n <= 0 || r.blinkSec <= 0.0f) return true;
    const double beat = 2.0 * (double)r.blinkSec;
    const double period = beat * (double)n;
    const double p = std::fmod(now, period);
    int idx = (int)(p / beat);
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    if (p - (double)idx * beat >= (double)r.blinkSec) return false;   // 这一拍是透明的
    out = r.blinkColors[(size_t)idx];
    return true;
}

} // namespace

TagLine tagParse(const char* tagged, const Color& base, float alpha) {
    TagLine out;
    if (!tagged || !*tagged) return out;
    ParseState st;
    st.color = base;
    std::string plain;
    // 收字：把攒下来的普通文字按「当前状态」切成一段（样式变了就切）
    auto flush = [&]() {
        if (plain.empty()) return;
        TagRun r;
        r.text = plain;
        r.color = st.color;
        r.bold = st.bold;
        r.underline = st.underline;
        r.blinkColors = st.blinkColors;
        r.blinkSec = st.blinkSec;
        r.pxAbs = st.pxAbs;
        r.pxDelta = st.pxDelta;
        r.gapPx = st.gapPx;
        out.runs.push_back(std::move(r));
        plain.clear();
    };
    const std::string src(tagged);
    size_t i = 0;
    while (i < src.size()) {
        if (src[i] != '[') { plain.push_back(src[i]); ++i; continue; }
        const size_t close = src.find(']', i + 1);
        if (close == std::string::npos) { plain += src.substr(i); break; }   // 没闭合：'[' 当普通字
        ParseState next = st;                                   // 先试解析，成功才切段（前一段用旧样式）
        if (parseOneTag(src.substr(i + 1, close - i - 1), next, base, alpha)) {
            flush();
            st = next;
        } else {
            plain += src.substr(i, close - i + 1);               // 认不出：原样显示，别静默吞掉
        }
        i = close + 1;
    }
    flush();
    return out;
}

std::string tagStrip(const char* tagged) {
    std::string out;
    for (const TagRun& r : tagParse(tagged, Color()).runs) out += r.text;
    return out;
}

float tagRunPx(const TagRun& run, float basePx) {
    float px = (run.pxAbs > 0.0f) ? run.pxAbs : (basePx + run.pxDelta);
    if (px < kMinFontPx) px = kMinFontPx;
    if (px > kMaxFontPx) px = kMaxFontPx;
    return px;
}

float tagMeasure(Font* f, const TagLine& line, float px) {
    float w = 0.0f;
    for (const TagRun& r : line.runs) {
        if (r.text.empty()) continue;
        w += tagRunWidth(f, r, px);        // 整串宽 + 字距 × 间隙数（与绘制同一处换算）
    }
    return w;
}

float tagMaxPx(const TagLine& line, float px) {
    float mx = px;
    for (const TagRun& r : line.runs) {
        const float rpx = tagRunPx(r, px);
        if (rpx > mx) mx = rpx;
    }
    return mx;
}

void tagDraw(RenderDevice* dev, Font* f, const TagLine& line, const Rect& box, float px) {
    if (!dev || !f || !f->isReady() || px <= 0.0f) return;
    const double now = nowSec();
    const float u2s = screenPerLogic();                    // 逻辑像素 → 屏幕像素（与 textScaleOf 同源）
    const float centerY = box.pos.y + box.size.y * 0.5f;   // 整行垂直中线：各样字号都按它居中
    float penX = box.pos.x;
    for (const TagRun& r : line.runs) {
        if (r.text.empty()) continue;
        const float rpx = tagRunPx(r, px);                 // 这段自己的字号（与量宽同一处换算）
        const float w = tagRunWidth(f, r, px);             // 整串宽 + 字距 × 间隙数
        const float gap = runGapScreen(r, rpx);            // 字间距（屏幕像素，0 = 走整串快路）
        Color col = r.color;
        if (!r.blinkColors.empty()) {
            Color blinkCol;
            if (!blinkColorAt(r, now, blinkCol)) { penX += w; continue; }   // 透明拍：这段不画，位置照占
            col = blinkCol;
        }
        // 行框高按该段字号给足（不然系统会把这行等比缩回去，字就永远大不了）；
        // 垂直居中压在同一条中线上，大小字混排不会一上一下。屏幕单位，与 box 同口径。
        const float rh = std::max(box.size.y, rpx * kRunLineRatio * u2s);
        const float top = centerY - rh * 0.5f;
        const float boldOff = rpx * kBoldOffsetRatio * u2s;
        if (gap == 0.0f) {
            const Rect rr(penX, top, w + 1.0f, rh);
            if (r.bold) {
                // 假粗体：往右下再压一遍（与模板页同一招，不另找第二套粗体写法）
                wctl::drawTextScaled(dev, f, r.text.c_str(),
                                     Rect(rr.pos.x + boldOff, rr.pos.y + boldOff, rr.size.x, rr.size.y),
                                     col, rpx, 0);
            }
            wctl::drawTextScaled(dev, f, r.text.c_str(), rr, col, rpx, 0);
        } else {
            // 有字距：逐字绘制（只有这条路才需要，字距为 0 时仍整串一次画完，不多出 draw call）
            float gx = penX;
            for (const auto& sp : utf8Spans(r.text)) {
                const std::string g = r.text.substr(sp.first, sp.second - sp.first);
                const float gw = wctl::measureTextScaled(f, g.c_str(), rpx);
                const Rect gr(gx, top, gw + 1.0f, rh);
                if (r.bold) {
                    wctl::drawTextScaled(dev, f, g.c_str(),
                                         Rect(gr.pos.x + boldOff, gr.pos.y + boldOff, gr.size.x, gr.size.y),
                                         col, rpx, 0);
                }
                wctl::drawTextScaled(dev, f, g.c_str(), gr, col, rpx, 0);
                gx += gw + gap;
            }
        }
        if (r.underline) {
            // 下划线压在基线下方：字号换算统一读 textScaleOf（与 draw 同一口径）
            const float sc = wctl::textScaleOf(f, rpx);
            const float lineH = f->scaledLineHeight() * sc;
            const float t0 = top + (rh - lineH) * 0.5f;
            const float uy = t0 + f->ascent() * sc + rpx * kUnderlineGapRatio * u2s;
            const float thick = std::max(1.0f, rpx * kUnderlineThickRatio * u2s);
            drawLine(dev, penX, uy, penX + w, uy, thick, col);
        }
        penX += w;
    }
}

float markMeasure(Font* f, const char* tagged, float px) {
    return tagMeasure(f, tagParse(tagged, Color()), px);
}

float markMaxPx(const char* tagged, float px) {
    return tagMaxPx(tagParse(tagged, Color()), px);
}

void markText(RenderDevice* dev, Font* f, const char* tagged, const Rect& box,
              float px, const Color& base, int align, float alpha) {
    const TagLine line = tagParse(tagged, base, alpha);
    if (line.runs.empty()) return;
    const float total = tagMeasure(f, line, px);
    float x = box.pos.x;
    if (box.size.x > 0.0f) {
        if (align == 1)      x = box.pos.x + (box.size.x - total) * 0.5f;
        else if (align == 2) x = box.pos.x + box.size.x - total;
    }
    tagDraw(dev, f, line, Rect(x, box.pos.y, total, box.size.y), px);
}

} // namespace ui
