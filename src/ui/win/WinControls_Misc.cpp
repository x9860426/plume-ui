#include "WinControls_Internal.h"
#include "../Font.h"
#include "../Theme.h"
#include "UiContext.h"
#include "ImageSystem.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string>

namespace ui {
namespace wctl {

// 颜色值文本的显示写法（0 = #RRGGBBAA / 1 = (R,G,B,A)），面板点一下切、沙盘读同一份
int g_ctlColorFmt = 0;
int g_ctlShowAlpha = 1;   // 颜色值文本默认带透明度（末位 A）

// ====== 本地 png 图标（窗口按钮 / 悬浮球）======
// 全项目一套：assets/images/ui/ui_window/<key>.png；只换图不改代码。
const char* glyphPngPath(const char* key) {
    static const char* const kBall     = "assets/images/ui/ui_window/ball.png";
    static const char* const kClose    = "assets/images/ui/ui_window/close.png";
    static const char* const kMin      = "assets/images/ui/ui_window/min.png";
    static const char* const kMax      = "assets/images/ui/ui_window/max.png";
    static const char* const kPin      = "assets/images/ui/ui_window/pin.png";
    static const char* const kLock     = "assets/images/ui/ui_window/lock.png";
    static const char* const kColDown  = "assets/images/ui/ui_window/collapse_down.png";
    static const char* const kColUp    = "assets/images/ui/ui_window/collapse_up.png";
    static const char* const kHelp     = "assets/images/ui/ui_window/help.png";
    if (!key) return "";
    if (!std::strcmp(key, "ball")) return kBall;
    if (!std::strcmp(key, "close")) return kClose;
    if (!std::strcmp(key, "min")) return kMin;
    if (!std::strcmp(key, "max")) return kMax;
    if (!std::strcmp(key, "pin")) return kPin;
    if (!std::strcmp(key, "lock")) return kLock;
    if (!std::strcmp(key, "collapse_down")) return kColDown;
    if (!std::strcmp(key, "collapse_up")) return kColUp;
    if (!std::strcmp(key, "help")) return kHelp;
    return "";
}

bool drawGlyphPng(RenderDevice* dev, const char* key, const Rect& box, float alpha,
                  const Color& tint, float target) {
    const char* rel = glyphPngPath(key);
    if (!rel[0]) return false;
    return drawIconPngFile(dev, rel, box, alpha, tint, target);
}

bool drawIconPngFile(RenderDevice* dev, const char* relPath, const Rect& box, float alpha,
                     const Color& tint, float target) {
    if (!dev || !relPath || !relPath[0] || box.size.x < 1.0f || box.size.y < 1.0f) return false;
    const ImageTex& tex = g_images.load(dev, relPath, (int)(std::min(box.size.x, box.size.y) * 3.0f));
    if (!tex.ok()) return false;
    // 按 alpha 墨迹占比反折算：图形可见边长恒定占 box 的 target，不随图包留白忽大忽小
    float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
    float frac = 0.88f;
    if (g_images.probeAlphaBox(relPath, x0, y0, x1, y1)) {
        const float f = std::max(x1 - x0, y1 - y0);
        if (f > 0.05f) frac = f;
    }
    const float lim  = std::min(box.size.x, box.size.y);
    const float side = std::min(lim * target / frac, lim);
    const Rect dst(Vec2(box.pos.x + (box.size.x - side) * 0.5f,
                        box.pos.y + (box.size.y - side) * 0.5f), Vec2(side, side));
    g_images.draw(dev, tex, dst, alpha, tint);
    return true;
}

// ---- 下拉按钮：全引擎唯一画法（原 DropdownSystem::draw 内联的「系统默认」也收编到这里）----
// 几何一律按「控件高 / 32」派生（与 drawToggle 的 u = 高/32 同一套），块内与屏幕两条路共用，
// 不再出现 × g_uiCtx.scale 的固定像素（那是 01 §4 明令禁止的写法）。
struct DdSkin {
    int   radiusMode;   // 0 = 系统按钮圆角（btnRadius：主题只给配色，形状归控件风格）/ 1 = 块高半径（整圆胶囊）
    int   bgMode;       // 0 = bg2 面底 / 1 = 无填充
    float bwMul;        // 边框线宽倍率（相对基准 1）
    bool  innerLine;    // 是否再画一圈内缩细线（空心描边）
};
static const DdSkin kDdSkins[3] = {
    {0, 0, 1.0f, false},   // 0 系统默认：面底 + 1× 边
    {1, 0, 2.0f, false},   // 1 圆角胶囊：整圆端 + 2× 边
    {0, 1, 2.2f, true },   // 2 空心描边：无底 + 粗外框 + 内缩细线
};

// 设计基准高（系统下拉按钮高一档 = 32；u = 控件高 / 32，32 高时与旧「n × scale」等价）
static const float kDdDesignH  = 32.0f;
static const float kDdArrowOff = 12.0f;   // 箭头距右边
static const float kDdPadX     = 8.0f;    // 文字左内距
static const float kDdPadY     = 2.0f;    // 文字上内距

void drawDropdownButton(RenderDevice* dev, const Rect& r, const char* text,
                        bool hover, bool open, float alpha, Font* font, int style,
                        const Color* textCol, float textScale, float zoom,
                        int roundMode, float roundVal) {
    if (!dev || r.size.x <= 2.0f || r.size.y <= 2.0f) return;
    ThemeColors& c = currentColors();
    // zoom > 0 = 画板块内（坐标是设计单位，顶点之后统一乘 zoom）；0 = 屏幕像素调用方
    const bool  block = (zoom > 0.0f);
    const float h = r.size.y;
    const float u = block ? (h / kDdDesignH) : g_uiCtx.scale;   // 唯一长度乘子
    int st = (style < 0) ? 0 : (style > 2 ? 2 : style);
    const DdSkin& sk = kDdSkins[st];

    // 系统默认皮肤的圆角取「按钮圆角」而不是「主题输入圆角」：换主题只换颜色，
    // 下拉按钮的外形归控件风格（radiusScale / 专属圆润值），否则萌趣乐园这类
    // inputRadius 很大的主题会把下拉强行顶成胶囊（用户 2026-12-05 反馈）。
    float rad = (sk.radiusMode == 1) ? h * 0.5f
                                     : c.btnRadius * u * g_uiCtx.radiusScale();
    // 专属「圆润值/圆润模式」：设了就盖掉皮肤算出来的圆角（-1 = 跟随系统）
    rad = ctlRoundOf(r, rad, roundMode, roundVal);
    const bool  hov = open || hover;
    const Color ac (c.accent.r, c.accent.g, c.accent.b, alpha);
    const Color ib (c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, alpha);

    // 底：bg2（第二层表面色，比 inputBg 深一档）。白板上纯白底 = 什么都看不见，只能靠底色立住这个面
    if (sk.bgMode == 0)
        drawRoundedRect(dev, r, Color(c.bg2.r, c.bg2.g, c.bg2.b, 235.0f / 255.0f * alpha), rad);

    // 线宽：块内取 max(按高派生, 1 屏幕像素换算回设计单位)，否则缩到亚像素就变一缕灰线
    float lw = 1.0f * u * sk.bwMul;
    if (block) {
        const float oneScreenPx = 1.0f / (zoom > 1e-4f ? zoom : 1e-4f);
        if (lw < oneScreenPx) lw = oneScreenPx;
    }
    // 边：高亮只在 hover/展开时走强调色，其余走 inputBorder
    const Color bc = hov ? Color(ac.r, ac.g, ac.b, 190.0f / 255.0f * alpha)
                         : Color(ib.r, ib.g, ib.b, 165.0f / 255.0f * alpha);
    drawRoundedBorder(dev, r, bc, lw, rad);

    // 空心描边：内缩一圈细线（结构差异，任何缩放倍率下都和实心框分得开）
    if (sk.innerLine) {
        const float inset = std::min(h * 0.16f, std::min(r.size.x, r.size.y) * 0.25f);
        if (inset > lw * 1.5f && r.size.x > inset * 3.0f && r.size.y > inset * 3.0f) {
            const Rect in(Vec2(r.pos.x + inset, r.pos.y + inset),
                          Vec2(r.size.x - inset * 2.0f, r.size.y - inset * 2.0f));
            drawRoundedBorder(dev, in, Color(ib.r, ib.g, ib.b, 140.0f / 255.0f * alpha),
                              std::max(lw * 0.6f, block ? lw : lw * 0.6f),
                              std::max(0.0f, rad - inset));
        }
    }

    // 文字（专属文字色可覆盖；字号仍按控件高换算 = textPxForCtrl(h) * 倍率）
    if (text && text[0]) {
        const Rect textR(Vec2(r.pos.x + kDdPadX * u, r.pos.y + kDdPadY * u),
                         Vec2(std::max(0.0f, r.size.x - (kDdPadX + kDdArrowOff * 2.0f) * u),
                              std::max(0.0f, h - kDdPadY * 2.0f * u)));
        const Color tx = textCol
            ? Color(textCol->r, textCol->g, textCol->b, 220.0f / 255.0f * alpha)
            : Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * alpha);
        const float ts = (textScale > 0.05f) ? textScale : 1.0f;
        drawTextScaled(dev, font ? font : g_uiCtx.smallFont, text, textR, tx,
                       textPxForCtrl(h) * ts, 0);
    }

    // 下拉三角（矢量，SDF 软边）
    const float ax = r.pos.x + r.size.x - kDdArrowOff * u;
    const float ay = r.pos.y + h * 0.5f;
    const float half = 4.0f * u;
    fillTriangle(dev, ax - half, ay - half * 0.5f, ax + half, ay - half * 0.5f,
                 ax, ay + half * 0.75f,
                 Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f * alpha));
}

// ============================================================
// 悬浮球「特别绘制」族（内部 2..3 = 游戏ID 3..4）
// ============================================================
// 由 LayerStack::renderBall 在 g_uiCtx.ballStyle>1 时统一分发到此。
// 主题色单源、零裸色；各 case 自绘阴影与高光；白色标签由 renderBall 统一叠加。
// 2=玻璃 3=渐变（本体风格）。
void drawBallStyled(RenderDevice* dev, float cx, float cy, float r, float alpha, int style) {
    if (!dev || r <= 0.0f) return;
    ThemeColors& c = currentColors();
    float bw = g_uiCtx.borderWidth();
    Color ac(c.accent.r, c.accent.g, c.accent.b, alpha);
    Color ac2(c.accent2.r, c.accent2.g, c.accent2.b, alpha);
    Color bg3(c.bg3.r, c.bg3.g, c.bg3.b, alpha);
    Color ib(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, alpha);
    Color shadow(0, 0, 0, 50.0f / 255.0f * alpha);
    Rect br(Vec2(cx - r, cy - r), Vec2(r * 2.0f, r * 2.0f));

    switch (style) {
    case 2: { // 玻璃：半透明底 + 顶部高光 + 描边 + 高光点
        fillEllipse(dev, cx + 2.0f, cy + 4.0f, r, r, shadow);
        fillCircle(dev, cx, cy, r, Color(bg3.r, bg3.g, bg3.b, 130.0f / 255.0f * alpha));
        fillEllipse(dev, cx, cy - 0.28f * r, r * 0.68f, r * 0.42f,
                    Color(1, 1, 1, 45.0f / 255.0f * alpha));
        fillCircle(dev, cx - 0.36f * r, cy - 0.36f * r, r * 0.12f,
                   Color(1, 1, 1, 170.0f / 255.0f * alpha));
        drawCircle(dev, cx, cy, r, bw, Color(ib.r, ib.g, ib.b, 160.0f / 255.0f * alpha));
        break; }

    case 3: { // 渐变：横向 accent→accent2 渐变圆（圆角矩形 radius=r）+ 描边
        fillEllipse(dev, cx + 2.0f, cy + 4.0f, r, r, shadow);
        drawRoundedGradientRectH(dev, br, ac, ac2, r);
        drawCircle(dev, cx, cy, r, bw, Color(ac.r, ac.g, ac.b, 200.0f / 255.0f * alpha));
        break; }

    default:
        fillCircle(dev, cx, cy, r, ac);
        break;
    }
}

// ============================================================
// 计数器 / 步进器（唯一实现；主界面 pctl::drawStepper 转发到这里）
//   左圆角 − / 平边数值 / 右圆角 ＋ 三段拼合，整组一条外框。
//   数值区是输入框语义：聚焦加粗高亮 + 光标（TextInputSystem 提供状态）。
// textBase 由调用方选基准：悬浮窗 kWinFontScale、主界面 1.0（历史观感不变）。
// ============================================================
static void stepperTextCenter(RenderDevice* dev, Font* f, const char* utf8,
                              const Rect& r, const Color& c, float textBase) {
    if (!f || !f->isReady() || !utf8) return;
    const float sc = uiTextFit(f, utf8, textBase, r.size.y, r.size.x);
    const float tw = f->measureText(utf8) * sc;
    const float th = f->scaledLineHeight() * sc;
    Vec2 p = {r.pos.x + (r.size.x - tw) * 0.5f, r.pos.y + (r.size.y - th) * 0.5f};
    drawText(dev, f, utf8, p, c, sc);
}

// 三段一体控件（计数器 / 选项切换器）共用底框：左圆角、中段平边、右圆角 + 分隔线 + 外框
static void drawTripleChrome(RenderDevice* dev, const Rect& minus, const Rect& val,
                             const Rect& plus, const ThemeColors& c, float rad, float bw) {
    const float s = g_uiCtx.scale;
    const Color btnBg = Color(c.inputBg.r, c.inputBg.g, c.inputBg.b, 230.0f / 255.0f);
    drawLeftRoundedRect(dev, minus, btnBg, rad);
    drawRect(dev, val, Color(c.inputBg.r, c.inputBg.g, c.inputBg.b, 248.0f / 255.0f));
    drawRightRoundedRect(dev, plus, btnBg, rad);
    const Color dividerColor = Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 90.0f / 255.0f);
    drawRect(dev, {Vec2(minus.pos.x + minus.size.x, minus.pos.y + 6.0f * s),
                   Vec2(1.0f, minus.size.y - 12.0f * s)}, dividerColor);
    drawRect(dev, {Vec2(plus.pos.x, plus.pos.y + 6.0f * s),
                   Vec2(1.0f, plus.size.y - 12.0f * s)}, dividerColor);
    const Rect groupRect(minus.pos,
                         Vec2(plus.pos.x + plus.size.x - minus.pos.x, minus.size.y));
    const Color groupBorder = Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 140.0f / 255.0f);
    drawRoundedBorder(dev, groupRect, groupBorder, bw, rad);
}
void drawStepper(RenderDevice* dev, const Rect& minus, const Rect& val,
                 const Rect& plus, const char* valText,
                 bool hoverMinus, bool hoverPlus, Font* f, Font* bigF,
                 bool valFocused, bool valCaretOn, int valCaretByte,
                 bool valHover, float textBase, const Color* valCol,
                 int roundMode, float roundVal) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    // 触摸仲裁：整个步进器（减 / 值 / 加）都算「按下要操作控件」，
    // 手指按在这上面不许被系统当成容器滚动（否则只能点、不能按住左右拖改值）
    grab::claimRect(minus);
    grab::claimRect(val);
    grab::claimRect(plus);
    float rad = 8.0f * s * g_uiCtx.radiusScale();
    float bw = g_uiCtx.borderWidth();
    // 专属「圆润值/圆润模式」：按整组矩形换算（左右圆角端与整组外框共用这一个）
    {
        const Rect groupRect(minus.pos, Vec2(plus.pos.x + plus.size.x - minus.pos.x, minus.size.y));
        rad = ctlRoundOf(groupRect, rad, roundMode, roundVal);
    }

    // 左圆角 / 平边中段 / 右圆角 三段拼合（计数器与选项切换器共用这一份底框）
    drawTripleChrome(dev, minus, val, plus, c, rad, bw);

    // 数值区焦点/悬停高亮（输入框反馈；系统级——任何步进器数值区均可编辑）
    if (valFocused || valHover) {
        Color hb = Color(c.accent.r, c.accent.g, c.accent.b,
                         (valFocused ? 200.0f : 120.0f) / 255.0f);
        drawRoundedBorder(dev, val, hb, valFocused ? 1.6f * bw : bw, 2.0f * s);
    }

    // ±号（hover 高亮 accent）
    stepperTextCenter(dev, bigF, "-", minus, hoverMinus ? c.accent : c.text, textBase);
    stepperTextCenter(dev, bigF, "+", plus, hoverPlus ? c.accent : c.text, textBase);

    // 数值区：居中数值 + 焦点光标（与居中文本同基线；缩放同源 uiTextFit）
    const char* vs = valText ? valText : "";
    // 数值文字色：调用方给了就用（画板专属「文字颜色」），否则 system inputText
    const Color vcol = valCol ? Color(valCol->r, valCol->g, valCol->b, valCol->a) : c.inputText;
    stepperTextCenter(dev, f, vs, val, vcol, textBase);
    if (valFocused && valCaretOn && f && f->isReady()) {
        const float sc = uiTextFit(f, vs, textBase, val.size.y, val.size.x);
        const float tw = f->measureText(vs) * sc;
        int cb = valCaretByte;
        if (cb < 0) cb = 0;
        if (cb > (int)std::strlen(vs)) cb = (int)std::strlen(vs);
        char pre[128];
        std::snprintf(pre, sizeof(pre), "%.*s", cb, vs);   // 光标前缀（按字节切）
        const float cx = val.pos.x + (val.size.x - tw) * 0.5f + f->measureText(pre) * sc;
        const float chh = val.size.y * 0.55f;
        drawRect(dev, Rect(Vec2(cx, val.pos.y + (val.size.y - chh) * 0.5f),
                           Vec2(1.5f * s, chh)), c.inputText);
    }
}

// ============================================================
// 选项切换器（唯一实现）：左 < 按钮 | 当前选项文字 | 右 > 按钮
//   与计数器同一套三段底框/圆角/主题/触摸抓取；左右点一下循环切一个选项
//   （首尾回绕由 optionCycleIndex 统一算，业务只存当前下标）。
// ============================================================
void drawOptionSwitch(RenderDevice* dev, const Rect& left, const Rect& val,
                      const Rect& right, const char* optionText,
                      bool hoverLeft, bool hoverRight, Font* f, Font* bigF,
                      float textBase, const Color* valCol,
                      int roundMode, float roundVal) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    // 触摸仲裁：整组都算控件抓取区，按在左右箭头上不能被当成容器滚动
    grab::claimRect(left);
    grab::claimRect(val);
    grab::claimRect(right);
    float rad = 8.0f * s * g_uiCtx.radiusScale();
    const float bw = g_uiCtx.borderWidth();
    const Rect groupRect(left.pos, Vec2(right.pos.x + right.size.x - left.pos.x, left.size.y));
    rad = ctlRoundOf(groupRect, rad, roundMode, roundVal);
    drawTripleChrome(dev, left, val, right, c, rad, bw);
    stepperTextCenter(dev, bigF, "<", left, hoverLeft ? c.accent : c.text, textBase);
    stepperTextCenter(dev, bigF, ">", right, hoverRight ? c.accent : c.text, textBase);
    const Color vcol = valCol ? Color(valCol->r, valCol->g, valCol->b, valCol->a) : c.inputText;
    stepperTextCenter(dev, f, optionText ? optionText : "", val, vcol, textBase);
}

int optionCycleIndex(int cur, int count, int delta) {
    if (count <= 0) return 0;
    int n = (cur % count + count) % count + delta;
    n %= count;
    if (n < 0) n += count;
    return n;
}
void stepperDragBegin(StepperDrag& d, float mouseX) {
    d.active = true;
    d.baseX = mouseX;
    d.lastStep = 0;
}

int stepperDragSteps(StepperDrag& d, float mouseX) {
    if (!d.active) return 0;
    const float px = kStepperDragPx * g_uiCtx.scale;      // 屏幕像素 / 一步（缩放单源）
    const int now = (int)std::lround((mouseX - d.baseX) / std::max(1.0f, px));
    const int delta = now - d.lastStep;
    if (delta != 0) d.lastStep = now;
    return delta;
}

void stepperDragEnd(StepperDrag& d) {
    d.active = false;
    d.lastStep = 0;
}

// ============================================================
// 控件抓取区（触摸仲裁单源）：绘制时登记，按下时查询
// ============================================================
namespace grab {

struct Claim { int winId = -1; Rect r; };
static std::vector<Claim> g_claims;

void beginFrame() { g_claims.clear(); }

void claimRectFor(int winId, const Rect& r) {
    if (winId < 0 || r.size.x <= 0.0f || r.size.y <= 0.0f) return;
    g_claims.push_back({ winId, r });
}

void claimRect(const Rect& r) { claimRectFor(g_uiCtx.renderWinId, r); }

bool hit(int winId, const Vec2& m) {
    if (winId < 0) return false;
    // 后登记的在上层：从尾向前找
    for (size_t i = g_claims.size(); i > 0; --i) {
        const Claim& c = g_claims[i - 1];
        if (c.winId != winId) continue;
        if (c.r.contains(m)) return true;
    }
    return false;
}

} // namespace grab

void drawWindowTabItem(RenderDevice* dev, const Rect& r, const char* utf8,
                       int state, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float rad = 4.0f * s * g_uiCtx.radiusScale();
    Color tc;
    if (state == 2) {
        drawRoundedRect(dev, r, Color(c.accent.r, c.accent.g, c.accent.b,
                                      180.0f / 255.0f * alpha), rad);
        tc = Color(c.btnText.r, c.btnText.g, c.btnText.b, alpha);
    } else if (state == 1) {
        drawRoundedRect(dev, r, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b,
                                      200.0f / 255.0f * alpha), rad);
        tc = Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * alpha);
    } else {
        tc = Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f * alpha);
    }
    drawTextScaled(dev, g_uiCtx.font, utf8, r, tc, 11.0f, 1);
}

void drawSideItem(RenderDevice* dev, const Rect& r, const char* utf8,
                  int state, Font* f, float alpha, int styleId, float px) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float rad = (styleId == 1)
        ? 6.0f * s * g_uiCtx.radiusScale()
        : r.size.y * 0.5f * g_uiCtx.radiusScale();

    Color textCol;
    if (state == 2) {
        Color c1(c.accent.r, c.accent.g, c.accent.b, alpha);
        Color c2(c.accent2.r, c.accent2.g, c.accent2.b, alpha);
        drawRoundedGradientRect(dev, r, c1, c2, rad);
        textCol = Color(c.btnText.r, c.btnText.g, c.btnText.b, alpha);
    } else if (state == 1) {
        bool tabStyle = (styleId == 1);
        Color bg = tabStyle
            ? Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 200.0f / 255.0f * alpha)
            : Color(c.menuSelBg.r, c.menuSelBg.g, c.menuSelBg.b, 160.0f / 255.0f * alpha);
        drawRoundedRect(dev, r, bg, rad);
        float ta = tabStyle ? 220.0f : 255.0f;
        textCol = Color(c.text.r, c.text.g, c.text.b, ta / 255.0f * alpha);
    } else {
        textCol = Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f * alpha);
    }

    if (px > 0.0f) drawTextScaled(dev, f, utf8, r, textCol, px, 1);
    else           drawTextCenterAt(dev, f, utf8, r, textCol);
}

// ====== 色块（全项目唯一画法）======
// 两种语义，别的模块不许再自己拼：
//   正常颜色 → 整块铺满颜色（带透明时底下铺棋盘格），外围一圈细边；
//   跟随系统配色 → 外圈用「跟随到的那个颜色」描边，中间铺输入底居中写「跟随」，
//                  中间不铺颜色：避免和"恰好同色的裸色"混看。
// radius < 0 = 走系统按钮圆角（btnRadius × 主题圆角缩放）。
void drawColorSwatch(RenderDevice* dev, const Rect& r, const Color& col, float alpha,
                     bool follow, float radius) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    float rad = radius;
    if (rad < 0.0f) rad = c.btnRadius * s * g_uiCtx.radiusScale();
    if (r.size.x <= 1.0f || r.size.y <= 1.0f) return;
    const float ca = clampf(col.a, 0.0f, 1.0f) * alpha;

    if (!follow) {
        if (col.a < 0.999f) {
            // 透明度可读：白底 + 灰格（按 2px 内缩，不越出圆角太多）
            drawRoundedRect(dev, r, Color(1, 1, 1, alpha), rad);
            const float cs = std::max(4.0f * s, 4.0f);
            const Rect in(Vec2(r.pos.x + 1.0f * s, r.pos.y + 1.0f * s),
                          Vec2(r.size.x - 2.0f * s, r.size.y - 2.0f * s));
            const int rows = (int)std::ceil(in.size.y / cs), cols = (int)std::ceil(in.size.x / cs);
            for (int j = 0; j < rows; j++) {
                const float y0 = in.pos.y + j * cs;
                const float y1 = std::min(y0 + cs, in.pos.y + in.size.y);
                for (int i = 0; i < cols; i++) {
                    if (((i + j) & 1) == 0) continue;
                    const float x0 = in.pos.x + i * cs;
                    const float x1 = std::min(x0 + cs, in.pos.x + in.size.x);
                    drawRect(dev, Rect(x0, y0, x1 - x0, y1 - y0),
                             Color(0.86f, 0.86f, 0.86f, alpha));
                }
            }
        }
        drawRoundedRect(dev, r, Color(col.r, col.g, col.b, ca), rad);
        drawRoundedBorder(dev, r,
                          Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 0.55f * alpha),
                          1.0f * s, rad);
        return;
    }

    // 跟随：中间 = 输入底，字 = 主题正文色；外圈 = 跟随色
    drawRoundedRect(dev, r, Color(c.inputBg.r, c.inputBg.g, c.inputBg.b, alpha), rad);
    const float ring = std::max(1.6f * s, std::min(r.size.y * 0.10f, 3.0f * s));
    drawRoundedBorder(dev, r, Color(col.r, col.g, col.b, ca), ring, rad);
    // 太小放不下两个字 → 只留一个跟随色圆点（不做第三套图形）
    if (r.size.x < 30.0f * s || r.size.y < 15.0f * s) {
        const float dr = std::min(r.size.x, r.size.y) * 0.16f;
        drawCircle(dev, r.pos.x + r.size.x * 0.5f, r.pos.y + r.size.y * 0.5f,
                   dr, dr * 2.0f, Color(col.r, col.g, col.b, ca));
        return;
    }
    float px = std::min(12.0f * s, r.size.y * 0.56f);
    if (Font* f = g_uiCtx.smallFont) {
        const float w1 = measureTextScaled(f, u8"跟随", 1.0f);
        if (w1 > 0.0f) px = std::min(px, r.size.x * 0.70f / w1);
    }
    drawTextScaled(dev, g_uiCtx.smallFont, u8"跟随", r,
                   Color(c.text.r, c.text.g, c.text.b, alpha), px, 1);
}


} // namespace wctl
} // namespace ui