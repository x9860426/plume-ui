#include "WinControls_Internal.h"
#include "../Font.h"
#include "../Theme.h"
#include "UiContext.h"
#include "WindowManager.h"   // P3.2 IME：焦点组合串/光标几何（TextInputSystem）
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace ui {
namespace wctl {

// ---- 输入框文本几何/光标换算（单源；drawInput 光标绘制与
//      TextInputSystem::placeCaret 点击定位共用，公式不得另写） ----

// 图标位宽（屏幕像素，单源）：框内左侧图标正方边长 = 框高 × 0.62
static float inputIconSpan(const Rect& r) {
    return r.size.y * 0.62f;
}

// 空输入框的系统兜底提示（调用方没给 placeholder 时用）。
// 只此一处：文案要改就改这里，不在各调用点各写一句。
constexpr const char* kEmptyHint = u8"请输入";

Rect inputTextRect(const Rect& r, bool withIcon) {
    float s = g_uiCtx.scale;
    float left = r.pos.x + 10.0f * s;
    float w = r.size.x - 20.0f * s;
    if (withIcon) {
        // 图标位 = 左内边 + 图标边长 + 图标与文字之间的 6*scale 间隔
        const float span = inputIconSpan(r) + 6.0f * s;
        left += span;
        w -= span;
    }
    if (w < 1.0f) w = 1.0f;
    return Rect(Vec2(left, r.pos.y), Vec2(w, r.size.y));
}

static float inputFontScale(Font* f, float px) {
    return textScaleOf(f, px);   // 与 drawTextScaled 同一口径
}

float caretXFromByte(Font* f, const char* value, int caretByte, float px) {
    if (!f || !f->isReady()) return 0.0f;
    if (caretByte < 0 || !value) return f->measureText(value ? value : "") * inputFontScale(f, px);
    int len = (int)std::strlen(value);
    if (caretByte > len) caretByte = len;
    if (caretByte == len) return f->measureText(value) * inputFontScale(f, px);
    std::string prefix(value, (size_t)caretByte);
    return f->measureText(prefix.c_str()) * inputFontScale(f, px);
}

int byteFromCaretX(Font* f, const char* value, float localX, float px) {
    if (!f || !f->isReady() || !value) return 0;
    int len = (int)std::strlen(value);
    if (len == 0 || localX <= 0.0f) return 0;
    float sc = inputFontScale(f, px);
    if (localX >= f->measureText(value) * sc) return len;
    // 逐字符边界推进（边界 i 的 x = 前 i 字节宽度；取离 localX 最近边界）；
    // buf 上限 64 字节，O(n²) 前缀测量无性能问题
    int best = 0;
    float bestDist = localX;               // 边界 0 距离 = localX
    int i = 0;
    while (i < len) {
        int n = 1;
        while (i + n < len && ((unsigned char)value[i + n] & 0xC0) == 0x80) n++;
        int next = i + n;
        std::string prefix(value, (size_t)next);
        float bx = f->measureText(prefix.c_str()) * sc;
        float d = std::abs(bx - localX);
        if (d < bestDist) { bestDist = d; best = next; }
        i = next;
    }
    return best;
}

void drawInput(RenderDevice* dev, const Rect& r, const char* value,
               const char* placeholder, bool focused, bool caretOn,
               float alpha, float px, int caretByte, const Color* textCol,
               int roundMode, float roundVal, const char* iconPng) {
    ThemeColors& c = currentColors();
    Font* f = g_uiCtx.font;
    float s = g_uiCtx.scale;
    // 触摸仲裁：输入框整块算控件抓取区 —— 手指点上去必须立刻进输入态，
    // 不能被系统当成「容器的轻点/滑动挂起」拖一帧再补发（用户 2026-12-08 报）。
    grab::claimRect(r);
    float rad = c.inputRadius * s * g_uiCtx.radiusScale();
    // 专属「圆润值/圆润模式」（0 跟随系统 = 主题，其余按模式换算）
    rad = ctlRoundOf(r, rad, roundMode, roundVal);
    // 底：inputBg@240（对照参考 L1086）
    drawRoundedRect(dev, r,
                    Color(c.inputBg.r, c.inputBg.g, c.inputBg.b,
                          240.0f / 255.0f * alpha), rad);
    // 边框：焦点 accent@200 / 普通 inputBorder@120（焦点反馈是本原语核心增强）
    Color bc = focused
        ? Color(c.accent.r, c.accent.g, c.accent.b, 200.0f / 255.0f * alpha)
        : Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                120.0f / 255.0f * alpha);
    drawRoundedBorder(dev, r, bc, g_uiCtx.borderWidth(), rad);
    // 框内左侧图标（可选）：位置与文字让位同一份几何（inputTextRect(r, true)）
    if (iconPng && iconPng[0]) {
        const float d = inputIconSpan(r);
        const Rect ib(Vec2(r.pos.x + 10.0f * s, r.pos.y + (r.size.y - d) * 0.5f), Vec2(d, d));
        wctl::drawIconPngFile(dev, iconPng, ib, alpha,
                              Color(c.inputText.r, c.inputText.g, c.inputText.b, 1.0f), 0.92f);
    }
    if (!f || !f->isReady()) return;
    // 文字区：内边距单源（inputTextRect）
    Rect tr = inputTextRect(r, iconPng && iconPng[0]);

    bool empty = !value || !value[0];
    // 文字色：调用方给了就用（画板专属「文字颜色」），否则走系统令牌
    const Color inkCol = textCol ? Color(textCol->r, textCol->g, textCol->b, alpha)
                                 : Color(c.inputText.r, c.inputText.g, c.inputText.b, alpha);
    const Color phCol  = textCol ? Color(textCol->r, textCol->g, textCol->b, 120.0f / 255.0f * alpha)
                                 : Color(c.text.r, c.text.g, c.text.b, 120.0f / 255.0f * alpha);
    if (empty && !focused) {
        // 提示词的两条显示条件同时成立才画：**没在输入** + **数据为空**。
        // 一进入输入状态（有焦点）提示词就让位，只留光标 —— 否则光标和灰字重叠，
        // 也分不清「这是提示」还是「已经打进去的字」。
        // 调用方没给提示词（nullptr / ""）就退回系统兜底：空框不能什么都不显示。
        const char* hint = (placeholder && placeholder[0]) ? placeholder : kEmptyHint;
        wctl::drawTextScaled(dev, f, hint, tr, phCol, px, 0);
        return;
    }
    // ---- P3.2 IME 组合串显示（仅当前焦点框 + 系统 IME 正在组合）----
    // 组合串不写 buf：显示为「buf 前缀 + preedit + buf 后缀」，preedit 带下划线，
    // 光标落在 preedit 内（preeditCaret，UTF-8 字节偏移）。组合取消/结束 → 空串 → 原样。
    TextInputSystem& tin = g_winMgr.textInput();
    const bool imeComp = focused && tin.hasFocus() && tin.composing();
    const char* val = value ? value : "";
    const int vlen = (int)std::strlen(val);
    int cb = (caretByte < 0) ? vlen : caretByte;    // -1 = 文末（与下方光标口径一致）
    if (cb > vlen) cb = vlen;
    if (cb < 0) cb = 0;
    float textW = 0.0f;
    if (imeComp) {
        const std::string& pre = tin.preedit();
        int pc = tin.preeditCaret();
        if (pc < 0) pc = 0;
        if (pc > (int)pre.size()) pc = (int)pre.size();
        std::string merged;
        merged.reserve(pre.size() + (size_t)vlen);
        merged.append(val, (size_t)cb);
        merged.append(pre);
        merged.append(val + cb, (size_t)(vlen - cb));
        drawTextScaled(dev, f, merged.c_str(), tr, inkCol, px, 0);
        // 组合串下划线（文字底）：区间按合成串前缀测量（与光标同一换算单源）
        const float preX = tr.pos.x + caretXFromByte(f, merged.c_str(), cb, px);
        const float preW = f->measureText(pre.c_str()) * textScaleOf(f, px);
        const float th = f->scaledLineHeight() * textScaleOf(f, px);
        const float uy = tr.pos.y + (tr.size.y + th) * 0.5f - 1.5f * s;
        drawRect(dev, Rect(Vec2(preX, uy), Vec2(std::max(preW, 1.0f * s), 1.0f * s)),
                 Color(c.accent.r, c.accent.g, c.accent.b, alpha));
        textW = caretXFromByte(f, merged.c_str(), cb + pc, px);
    } else {
        if (!empty) drawTextScaled(dev, f, value, tr, inkCol, px, 0);
        textW = caretXFromByte(f, value, caretByte, px);
    }
    // 光标几何回报输入系统（AppWindow 每帧换算客户区像素 → 平台 IME 定位组合窗/候选窗）
    if (focused) tin.noteCaretPos(tr.pos.x + textW, tr.pos.y, r.size.y);
    // 光标：焦点 + 闪烁开（组合中常亮）。caretByte = UTF-8 字节偏移（-1 = 文末）；
    // 中间偏移换算单源 caretXFromByte（UTF-8 前缀测量，中文定位准确）
    if (focused && (caretOn || imeComp)) {
        float cx = tr.pos.x + textW + 1.0f * s;
        // 竖线：高 = 输入框 55% 居中（视觉平衡，与字号弱耦合）
        float ch = r.size.y * 0.55f;
        drawRect(dev, Rect(Vec2(cx, r.pos.y + (r.size.y - ch) * 0.5f),
                           Vec2(1.5f * s, ch)),
                 Color(c.inputText.r, c.inputText.g, c.inputText.b, alpha));
    }
}

// ============================================================
// 多行文本区（文件页正文；无底板无边框，整块区域 = 文本画布）
// ============================================================
int textAreaLineCount(const std::string& buf) {
    int n = 1;
    for (char ch : buf) if (ch == '\n') n++;
    return n;
}

int textAreaLineStart(const std::string& buf, int line) {
    if (line <= 0) return 0;
    int cur = 0;
    for (int i = 0; i < (int)buf.size(); ++i)
        if (buf[(size_t)i] == '\n' && ++cur == line) return i + 1;
    return (int)buf.size();
}

void textAreaCaretLine(const std::string& buf, int caretByte, int& line, int& colByte) {
    int pos = caretByte;
    if (pos < 0) pos = 0;
    if (pos > (int)buf.size()) pos = (int)buf.size();
    int start = 0;
    for (int i = pos - 1; i >= 0; --i)
        if (buf[(size_t)i] == '\n') { start = i + 1; break; }
    line = 0;
    for (int i = 0; i < start; ++i) if (buf[(size_t)i] == '\n') line++;
    colByte = pos - start;
}

std::string textAreaLineText(const std::string& buf, int line) {
    const int start = textAreaLineStart(buf, line);
    int end = start;
    while (end < (int)buf.size() && buf[(size_t)end] != '\n') end++;
    return buf.substr((size_t)start, (size_t)(end - start));
}

void drawTextArea(RenderDevice* dev, const Rect& area, const std::string& buf,
                  float scrollY, float px, float alpha, const Color& c,
                  bool focused, bool caretOn, int caretByte,
                  int selA, int selB, const std::vector<TextSpan>* spans) {
    if (!dev || area.size.x < 2.0f || area.size.y < 2.0f) return;
    const float s = g_uiCtx.scale;
    const float lineH = px * kTextAreaLineH * s;
    const int total = textAreaLineCount(buf);

    // 选区归一化（调用方传 min/max，这里再夹一次，防越界）
    if (selA > selB) std::swap(selA, selB);
    if (selA < 0 || selB < 0) { selA = -1; selB = -1; }
    if (selB > (int)buf.size()) selB = (int)buf.size();
    const bool hasSel = (selA >= 0 && selB > selA);

    const int first = std::max(0, (int)std::floor(scrollY / (lineH > 0.0f ? lineH : 1.0f)));
    const int nSpans = spans ? (int)spans->size() : 0;
    int spanCur = 0;   // 行是递增的，span 游标只往前推（总代价 O(行 + 段)）
    for (int i = first; i < total; ++i) {
        const float y = area.pos.y + (float)i * lineH - scrollY;
        if (y + lineH < area.pos.y) continue;                       // 视口上方
        if (y > area.pos.y + area.size.y) break;                    // 视口下方
        const std::string text = textAreaLineText(buf, i);
        const int ls = textAreaLineStart(buf, i);
        const int le = ls + (int)text.size();

        // ① 选区底色（与文字同源色相，低透明度；零硬编码）
        if (hasSel) {
            const int sa = std::max(ls, selA);
            const int sb = std::min(le, selB);
            if (sa < sb) {
                const float x1 = area.pos.x + caretXFromByte(g_uiCtx.font, text.c_str(), sa - ls, px);
                const float x2 = area.pos.x + caretXFromByte(g_uiCtx.font, text.c_str(), sb - ls, px);
                drawRect(dev, Rect(Vec2(x1, y), Vec2(std::max(1.0f * s, x2 - x1), lineH)),
                         Color(c.r, c.g, c.b, 0.20f * alpha));
            }
        }

        // ② 正文：无 spans 直接整行画；有 spans 按区间分段换色
        if (!text.empty()) {
            if (nSpans <= 0) {
                drawTextScaled(dev, g_uiCtx.font, text.c_str(),
                               Rect(Vec2(area.pos.x, y), Vec2(area.size.x, lineH)), c, px, 0);
            } else {
                while (spanCur < nSpans && (*spans)[(size_t)spanCur].end <= ls) spanCur++;
                int cx = ls;
                int k = spanCur;
                while (cx < le) {
                    int segEnd = le;
                    Color segCol = c;
                    while (k < nSpans && (*spans)[(size_t)k].end <= cx) k++;
                    if (k < nSpans) {
                        const TextSpan& sp = (*spans)[(size_t)k];
                        if (sp.begin <= cx) {                 // 落在某段内
                            // 片段色只管 RGB，透明度跟随正文（c.a），
                            // 否则高亮处比整页更不透明、页面淡入时它不跟着淡
                            segCol = Color(sp.color.r, sp.color.g, sp.color.b, c.a);
                            if (sp.end < segEnd) segEnd = sp.end;
                        } else if (sp.begin < segEnd) {       // 段之前的普通文字
                            segEnd = sp.begin;
                        }
                    }
                    if (segEnd <= cx) segEnd = cx + 1;        // 防死循环（异常 span）
                    const std::string sub = text.substr((size_t)(cx - ls), (size_t)(segEnd - cx));
                    const float sx = area.pos.x + caretXFromByte(g_uiCtx.font, text.c_str(), cx - ls, px);
                    drawTextScaled(dev, g_uiCtx.font, sub.c_str(),
                                   Rect(Vec2(sx, y), Vec2(std::max(1.0f, area.pos.x + area.size.x - sx), lineH)),
                                   segCol, px, 0);
                    cx = segEnd;
                }
            }
        }
    }

    if (focused && caretOn) {
        int cl = 0, cc = 0;
        textAreaCaretLine(buf, caretByte, cl, cc);
        const float cy = area.pos.y + (float)cl * lineH - scrollY;
        if (cy >= area.pos.y - lineH && cy <= area.pos.y + area.size.y) {
            const std::string ln = textAreaLineText(buf, cl);
            const float cx = area.pos.x + caretXFromByte(g_uiCtx.font, ln.c_str(), cc, px);
            drawRect(dev, Rect(Vec2(cx, cy + 2.0f * s), Vec2(1.0f * s, lineH - 4.0f * s)), c);
        }
    }
}

} // namespace wctl
} // namespace ui
