#include "WinControls_Internal.h"
#include "../Font.h"
#include "../Theme.h"
#include "UiContext.h"
#include "core/Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace ui {
namespace wctl {

// 悬浮窗文字统一放大系数见头文件 kWinFontScale（单源；步进器等共享控件
// 需要显式选择窗口基准还是页面基准，不能在实现文件里再藏一份）。

// ---- 字号换算单源（px → 绘制缩放）----
// drawTextScaled（画）/ measureTextScaled（量）/ 输入框光标定位 三处共用；
// 任何一处自算比例都会让「量出来的宽度」和「画出来的位置」对不上
float textScaleOf(Font* f, float px) {
    if (!f) return 1.0f;
    float denom = f->pixelHeight() * f->renderScale();
    return denom > 0.0f ? (px * g_uiCtx.scale * kWinFontScale) / denom : 1.0f;
}

// 开关胶囊的设计高（drawToggle 的比例基准：内边距/滑块/线宽都按 高/32 派生）。
// 32 = 设置窗行内 toggle 的设计高，任何尺寸下规则一致（见 drawToggle 注释）。
const float kToggleDesignH = 32.0f;

// 颜色线性插值（渐变端点色计算）
Color lerpColor(const Color& a, const Color& b, float t) {
    return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

// ---- 单行超宽拦截（系统层，唯一实现）----
// 一行文字量出来比矩形还宽时，不许画出去压边/压在别的卡片上：
//   · 正常词组 → 按码点截断并补「…」（导航副标题这类长说明走这条）
//   · 单字/极短（≤ 4 个码点，如按钮里「创」首字兜底）→ 截断会变成只剩省略号，
//     改为返回原始文本，交给 uiTextFit 等比缩小
// 码点边界：UTF-8 逐字节取「非续字节(10xxxxxx)」当切点，绝不切半个汉字。
static std::string fitEllipsis(Font* f, const char* utf8, float maxW, float sc) {
    std::string s(utf8);
    if (maxW <= 0.0f || !f) return s;
    if (f->measureText(utf8) * sc <= maxW) return s;          // 放得下，整句返回

    std::vector<size_t> cuts;                                  // 每个码点的起始字节
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char ch = (unsigned char)s[i];
        if ((ch & 0xC0) != 0x80) cuts.push_back(i);
    }
    if (cuts.size() <= 4) return s;                            // 太短：交给缩放兜底

    const std::string ell = u8"…";
    const float ew = f->measureText(ell.c_str()) * sc;
    // 二分最长前缀（前缀宽度 + 省略号宽度 ≤ maxW）
    size_t lo = 0, hi = cuts.size();                           // lo 可保留的码点数
    while (lo + 1 < hi) {
        const size_t mid = (lo + hi) / 2;
        const std::string probe = s.substr(0, cuts[mid]);
        if (f->measureText(probe.c_str()) * sc + ew <= maxW) lo = mid;
        else hi = mid;
    }
    if (lo == 0) return std::string();                         // 连一个码点都放不下：不画
    return s.substr(0, cuts[lo]) + ell;
}

void drawTextScaled(RenderDevice* dev, Font* f, const char* utf8, const Rect& r,
                    const Color& c, float px, int align) {
    if (!f || !f->isReady() || !utf8 || !utf8[0]) return;
    // 逻辑像素字号 px × 系统缩放 × 悬浮窗放大 = 期望实际高度；
    // 实际高度 = pixelHeight × renderScale × scale参数 → 反解 scale（textScaleOf 单源）
    float sc = textScaleOf(f, px);
    // 超界拦截归系统：整句比矩形宽 → 先按码点截断补「…」（业务只给几何，不截字符串）；
    // 太短无法补省略号的再走 uiTextFit 等比缩小。r.size.x/h <= 0 表示该方向不约束。
    std::string fitted;
    if (r.size.x > 0.0f) {
        fitted = fitEllipsis(f, utf8, r.size.x, sc);
        if (fitted.empty()) return;               // 连一个码点都放不下：宁可不画，也不越界
        if (fitted != utf8) utf8 = fitted.c_str();
    }
    sc = uiTextFit(f, utf8, sc, r.size.y, r.size.x);
    float tw = f->measureText(utf8) * sc;
    float th = f->scaledLineHeight() * sc;
    float x = r.pos.x;
    if (align == 1)      x = r.pos.x + (r.size.x - tw) * 0.5f;
    else if (align == 2) x = r.pos.x + r.size.x - tw;
    float y = r.pos.y + (r.size.y - th) * 0.5f;
    drawText(dev, f, utf8, Vec2(x, y), c, sc);
}

void drawFormLabel(RenderDevice* dev, const Rect& r, const char* utf8, float alpha) {
    ThemeColors& c = currentColors();
    drawTextScaled(dev, g_uiCtx.font, utf8, r,
                   Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * alpha),
                   11.0f, 0);
}

// ---- 圆润模式统一换算（按钮/文本按钮/下拉/分段/页签共用；改规则只动这里） ----
// 为什么要有它：圆角在「元素框被拉长/拉宽」时两种诉求都合理 ——
//   ① 等比例圆润（当前）：圆角按短边算并封顶半短边，长条永远是规整胶囊，不会圆到失真；
//   ② 拉伸圆润：圆角跟着长边一起放大、不封顶，等于把整块 UI 等比放大时的观感。
// 0 跟随系统 = 直接还回各控件原有算法（都是开关那条「高/32」缩放基准），历史观感不变。
// 圆润值 0 = 不指定（仍用主题）；>0 = 以「圆润值 × 短边/32」当半径（与开关同一刻度）。
// 注意：值一旦填了，**任何模式都生效**（以前 mode 0 直接忽略值，等于填了也没反应 = 「锁死」）。
float ctlRoundOf(const Rect& r, float baseRad, int mode, float roundVal) {
    if (roundVal <= 0.0f) return baseRad;
    const float mn = std::min(r.size.x, r.size.y);
    const float mx = std::max(r.size.x, r.size.y);
    if (mn <= 1e-3f) return baseRad;
    const float rad = roundVal * (mn / 32.0f);
    if (mode == 2) return std::max(0.0f, rad * (mx / mn));      // 拉伸：不封顶
    return std::min(rad, mn * 0.5f);                            // 其余：封顶半短边
}

// ---- 文本宽度（逻辑像素）：与 drawTextScaled 同口径 ----
// 用途：行内分段排布（一行里既有普通文字又有可点链接）必须先量后画，
// 页面不得自算 px→像素的比例（字号、缩放、悬浮窗放大三者都在系统里）
void drawMarqueeText(RenderDevice* dev, Font* f, const char* utf8, const Rect& rect,
                     float offsetPx, float px, const Color& color, float gapPx) {
    if (!dev || !utf8 || !utf8[0]) return;
    if (rect.size.x <= 1.0f || rect.size.y <= 1.0f) return;
    const float textW = measureTextScaled(f, utf8, px);
    const float pitch = textW + gapPx;
    if (textW <= 1.0f || pitch <= 1.0f) return;
    float off = std::fmod(offsetPx, pitch);       // 首尾相接：偏移永远落在 [0, pitch)
    if (off < 0.0f) off += pitch;
    dev->pushScissorRect((int)rect.pos.x, (int)rect.pos.y,
                         (int)rect.size.x, (int)rect.size.y);
    const int copies = (int)((rect.size.x + off) / pitch) + 2;
    for (int k = 0; k < copies; k++) {
        drawTextScaled(dev, f, utf8,
                       Rect(rect.pos.x - off + (float)k * pitch, rect.pos.y,
                            textW + 4.0f * g_uiCtx.scale, rect.size.y),
                       color, px, 0);
    }
    dev->popScissorRect();
}

float measureTextScaled(Font* f, const char* utf8, float px) {    if (!utf8 || !utf8[0]) return 0.0f;
    // 正常路径：字形已在图集里，按真实 advance 量
    if (f && f->isReady()) {
        float w = f->measureText(utf8) * textScaleOf(f, px);
        if (w > 0.0f) return w;
    }
    // 兜底：图集未就绪 / 该串字形尚未烘焙（中文按需入集前就是这种状态）
    // 返回 0 会让调用方把所有分段排到同一 x（文字叠成一团），
    // 这里按码点估算（全角=1 字高，ASCII≈0.55 字高）；真实宽度一就绪，
    // 调用方的「字宽变化 → 重排」会把它纠正到精确值。
    float unit = px * g_uiCtx.scale * kWinFontScale;
    float w = 0.0f;
    for (const unsigned char* p = (const unsigned char*)utf8; *p; ) {
        if (*p < 0x80) { w += unit * 0.55f; p += 1; }
        else if ((*p & 0xE0) == 0xC0) { w += unit; p += 2; }
        else if ((*p & 0xF0) == 0xE0) { w += unit; p += 3; }
        else { w += unit; p += 4; }
    }
    return w;
}

float fontPxForScreen(float screenPx) {
    float gs = g_uiCtx.scale;
    return gs > 0.0f ? screenPx / (gs * kWinFontScale) : screenPx;
}

// 控件文字字号单源实现（规则见头文件注释）
float textPxForCtrl(float ctrlScreenH) {
    float s = g_uiCtx.scale;
    float designH = (s > 0.0f) ? ctrlScreenH / s : ctrlScreenH;
    float px = designH * 0.46f;
    return px < 11.0f ? 11.0f : px;
}

// 画板控件字号：**共用 textPxForCtrl 的比例核**（0.46 已经把那套 em/放大系数揉进去了，
// 另起一个系数就会让字整体大一圈或小一圈），唯一差别是**没有 11px 可读地板** ——
// 地板是浮窗行的规则，套到画板上，块缩小到 40px 时字还卡在 13px，看着就是「缩小不缩」。
// 注意：这里**不能再调 textPxForCtrl**（它内部就有 11px 地板），必须自己走一遍比例核，
// 否则环形进度/进度条的字号缩到 11 就不动了（就是用户说的「为什么有最小值」）。
float textPxForBlock(float blockScreenH, float ratioOfCtrlH) {
    float s = g_uiCtx.scale;
    const float designH = (s > 0.0f) ? (blockScreenH * ratioOfCtrlH) / s : (blockScreenH * ratioOfCtrlH);
    float px = designH * 0.46f;
    return px < 0.5f ? 0.5f : px;   // 只防 0，不做可读地板
}

// ====== 系统文本自适应（行高/行宽超出可用矩形 → 自动等比缩小；全引擎单源）======
// 需求：控件文字"超过底"或"超过右边界"（字体偏大撑出按钮、压到相邻格子）时，
// 系统自动缩到刚好放下，并在终端报告"哪里字体超了、系统已暴力兜底"。
// 开关：g_uiCtx.textAutoFit（功能）/ g_uiCtx.textAutoFitLog（报不报）。
// 返回"适配后的绘制缩放"：未超界 = baseDrawScale 原样；超界 = 缩小后的缩放。
// 调用方用它同时缩放 measure/行高 → 居中与左对齐仍准确、不偏移。
// availH<=0 不约束高度；availW<=0 不约束宽度（旧调用保持原行为）。
// 宽高双约束取更紧的比例：只按高度适配时，长标签会横向压住下一格控件，
// 这是「布局给了整块矩形、绘制却只用了高度」造成的单源断链。
float uiTextFit(Font* f, const char* utf8, float baseDrawScale,
                float availH, float availW) {
    if (!f || !utf8 || !g_uiCtx.textAutoFit || availH <= 0.0f) return baseDrawScale;
    const float th = f->scaledLineHeight() * baseDrawScale;   // 当前行高（含绘制缩放）
    const float tw = (availW > 0.0f) ? f->measureText(utf8) * baseDrawScale : 0.0f;
    float s = (th > availH) ? availH / th : 1.0f;             // 高度方向需要的比例
    if (availW > 0.0f && tw > availW) {
        const float sw = availW / tw;                         // 宽度方向需要的比例
        if (sw < s) s = sw;                                   // 取更紧的，保证两向都不越界
    }
    if (s >= 1.0f) return baseDrawScale;                      // 放得下 → 不缩放
    if (s < 0.2f) s = 0.2f;                                   // 保底：不缩到看不清
    if (g_uiCtx.textAutoFitLog) {
        // 终端报告"哪里字体超了、系统自动暴力处理了"。同文本只报一次，防每帧刷屏。
        static std::unordered_set<std::string> seen;
        if (seen.size() < 256) {
            std::string key(utf8);
            if (seen.insert(key).second)
                UI_LOG_WARN("text overflow: \"%s\" need=%.0fx%.0f > box=%.0fx%.0f -> auto-shrink x%.2f (系统暴力兜底)",
                            utf8, tw, th, availW, availH, s);
        }
    }
    return baseDrawScale * s;
}

// 矩形内左对齐文本的唯一实现：布局给多大矩形，系统就按多大矩形适配字号。
// 业务侧（复选框条、行标签等）只传几何，不量宽、不改字号、不写裸值。
void drawTextLeftFit(RenderDevice* dev, Font* f, const char* utf8,
                     const Rect& r, const Color& col) {
    if (!f || !f->isReady() || !utf8) return;
    const float sc = uiTextFit(f, utf8, kWinFontScale, r.size.y, r.size.x);
    const float th = f->scaledLineHeight() * sc;
    Vec2 p = {r.pos.x, r.pos.y + (r.size.y - th) * 0.5f};
    drawText(dev, f, utf8, p, col, sc);
}

// 旧签名只有 pos + 行高：宽度不约束，转发到唯一实现（不产生第二套缩放口径）。
void drawTextLeftAt(RenderDevice* dev, Font* f, const char* utf8,
                    const Vec2& pos, float h, const Color& col) {
    drawTextLeftFit(dev, f, utf8, Rect(pos, Vec2(0.0f, h)), col);
}

// 量宽口径单源：LeftFit/At 路径（availW=0）实际将使用的绘制缩放。
// 与 uiTextFit 的「高度收缩」分支严格同式（含 textAutoFit 开关语义），
// 折行/测量用 measureText × 本函数结果，禁止再自算缩放或用位图空间估算。
float textScaleForHeight(Font* f, float h) {
    float sc = kWinFontScale;
    if (f && g_uiCtx.textAutoFit && h > 0.0f) {
        const float th = f->scaledLineHeight() * sc;
        if (th > h && th > 0.0f) sc = h / th;
    }
    return sc;
}

// 矩形文字量宽唯一实现：入参是屏幕像素行高，与 drawTextLeftFit/At 同口径。
// 业务侧（行内分栏、折行排版）只传几何，不再自己乘 measure × 缩放。
float measureTextForHeight(Font* f, const char* utf8, float h) {
    if (!f || !utf8 || !utf8[0]) return 0.0f;
    return f->measureText(utf8) * textScaleForHeight(f, h);
}

void drawTextCenterAt(RenderDevice* dev, Font* f, const char* utf8,
                      const Rect& r, const Color& col) {
    if (!f || !f->isReady() || !utf8) return;
    float sc = uiTextFit(f, utf8, kWinFontScale, r.size.y, r.size.x);
    float tw = f->measureText(utf8) * sc;
    float th = f->scaledLineHeight() * sc;
    Vec2 p = {r.pos.x + (r.size.x - tw) * 0.5f, r.pos.y + (r.size.y - th) * 0.5f};
    drawText(dev, f, utf8, p, col, sc);
}

} // namespace wctl
} // namespace ui
