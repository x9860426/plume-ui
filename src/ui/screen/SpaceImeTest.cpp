// Screen 骨架 · 内置 Space：IME 中文输入测试页（"ime.test"，P3.2 手工验收页）
// 页面：标题 + 4 行操作说明 + 3 个输入框（通用 / 数字过滤 / 长文本）+ 实时状态区。
// 输入框一律走系统唯一原语 wctl::drawInput + TextInputSystem（requestFocus/placeCaret/caretOn），
// 不自绘光标/不自管焦点；组合串（preedit）显示由 drawInput 自动叠加，本页只读系统状态展示。
#include "BuiltinSpaces.h"
#include "Screen.h"
#include "../Element.h"
#include "../Theme.h"
#include "../win/WinControls.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../win/WindowManager.h"
#include "../tip/TipSystem.h"     // P3.3 统一 tooltip / 光标形状（输入框工字、返回按钮手型）
#include "../i18n/I18n.h"         // P3.5 多语言（标题/返回按钮/输入框标签走 tr，运行时可切）
#include "../../app/AppWindow.h"   // 返回主页：currentApp()->requestContentSwitch("main")
#include "../../render/RenderDevice.h"
#include "../../core/Log.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace ui {
namespace screen {
namespace {

// 尺寸 / 字号（收口裸值；字号为逻辑像素，wctl 内部 ×scale）
constexpr Dp    kImePadDp{ 16.0f };
constexpr Dp    kImeTitleHDp{ 26.0f };
constexpr Dp    kImeHintHDp{ 17.0f };
constexpr Dp    kImeLabelHDp{ 16.0f };
constexpr Dp    kImeInputHDp{ 34.0f };
constexpr Dp    kImeStateHDp{ 15.0f };
constexpr Dp    kImeGapDp{ 6.0f };
constexpr Dp    kImeBackWDp{ 104.0f };   // 「← 返回主页」按钮宽
constexpr Dp    kImeBackHDp{ 26.0f };    // 「← 返回主页」按钮高
constexpr float kImeTitlePx = 17.0f;
constexpr float kImeHintPx = 11.5f;
constexpr float kImeLabelPx = 12.0f;
constexpr float kImeInputPx = 13.0f;
constexpr float kImeStatePx = 11.0f;

constexpr int kImeInputCount = 3;
constexpr int kImeHintCount = 4;

const char* const kImeLabels[kImeInputCount] = {
    u8"① 通用输入（TEXT_ANY，64 字节）",
    u8"② 数字输入（TEXT_INT，仅数字）",
    u8"③ 长文本（TEXT_ANY，128 字节）",
};
const char* const kImeHints[kImeHintCount] = {
    u8"1) 点任意输入框，用中文输入法打拼音：组合串（带下划线）显示在光标处、候选窗贴着光标；选字上屏，Esc 取消组合（原内容不变）。",
    u8"2) 输入框里再点一下可移动光标；切到另一个框或点页面空白：自动提交当前框，组合串随焦点清空。",
    u8"3) 数字框只收数字（中文上屏被过滤）；每行下方显示 buf/caret，页面底部显示系统 preedit 状态，日志看 [ime] 行。",
    u8"4) 点页面空白取消焦点后按空格 / Tab / Enter：不弹系统组合窗、按键不被输入法吞（键盘焦点链照常）。",
};

struct ImeTestState {
    EditText edits[kImeInputCount];
    bool hoverBack = false;      // 「← 返回主页」按钮 hover（点击切回 AppContent "main"）
};

void* imeTestInit(Area& a) {
    (void)a;
    auto* st = new ImeTestState();
    st->edits[0] = EditText(u8"点这里输入中文（组合串带下划线，选字上屏）", 64, TEXT_ANY);
    st->edits[1] = EditText("123", 16, TEXT_INT);
    st->edits[2] = EditText(u8"长文本：试试在中间插入中文（128 字节）", 128, TEXT_ANY);
    return st;
}

void imeTestShutdown(Area& a, void* s) {
    (void)a;
    auto* st = static_cast<ImeTestState*>(s);
    if (!st) return;
    // 先提交并摘文本焦点再释放状态：焦点指针指向 st->edits，不能悬垂（切页也走这里）
    g_winMgr.textInput().blurAll();
    delete st;
}

float imeRowsTop(const Area& a) {
    const Rect c = a.content;
    return c.pos.y + toPx(kImePadDp, a.scale).v + toPx(kImeTitleHDp, a.scale).v +
           toPx(kImeHintHDp, a.scale).v * (float)kImeHintCount + toPx(kImeGapDp, a.scale).v;
}
float imeRowH(const Area& a) {
    return toPx(kImeLabelHDp, a.scale).v + toPx(kImeInputHDp, a.scale).v +
           toPx(kImeStateHDp, a.scale).v + toPx(kImeGapDp, a.scale).v;
}
float imeColX(const Area& a) { return a.content.pos.x + toPx(kImePadDp, a.scale).v; }
float imeColW(const Area& a) {
    return std::max(120.0f, a.content.size.x - toPx(kImePadDp, a.scale).v * 2.0f);
}
// 「← 返回主页」按钮（标题行右侧；点击经 currentApp()->requestContentSwitch("main") 回主界面）
Rect imeBackRect(const Area& a) {
    const float pad = toPx(kImePadDp, a.scale).v;
    const float titleH = toPx(kImeTitleHDp, a.scale).v;
    const float w = toPx(kImeBackWDp, a.scale).v;
    const float h = toPx(kImeBackHDp, a.scale).v;
    return Rect(Vec2(a.content.pos.x + a.content.size.x - pad - w,
                     a.content.pos.y + pad + (titleH - h) * 0.5f),
                Vec2(w, h));
}
// P3.5 语言切换按钮（标题行右侧、返回按钮左边；几何单源）
Rect imeLangRect(const Area& a) {
    const Rect br = imeBackRect(a);
    const float gap = toPx(kImeGapDp, a.scale).v;
    return Rect(Vec2(br.pos.x - gap - br.size.x, br.pos.y), Vec2(br.size.x, br.size.y));
}
Rect imeLabelRect(const Area& a, int i) {
    return Rect(Vec2(imeColX(a), imeRowsTop(a) + imeRowH(a) * (float)i),
                Vec2(imeColW(a), toPx(kImeLabelHDp, a.scale).v));
}
Rect imeInputRect(const Area& a, int i) {
    const Rect lr = imeLabelRect(a, i);
    return Rect(Vec2(lr.pos.x, lr.pos.y + lr.size.y),
                Vec2(lr.size.x, toPx(kImeInputHDp, a.scale).v));
}
Rect imeStateRect(const Area& a, int i) {
    const Rect br = imeInputRect(a, i);
    return Rect(Vec2(br.pos.x, br.pos.y + br.size.y),
                Vec2(br.size.x, toPx(kImeStateHDp, a.scale).v));
}

void imeTestRender(Area& a, void* s, RenderDevice* dev) {
    auto* st = static_cast<ImeTestState*>(s);
    if (!st || !dev) return;
    const Rect r = a.content;
    if (r.size.x <= 1.0f || r.size.y <= 1.0f) return;
    const ThemeColors& tc = currentColors();
    drawRect(dev, r, surfaceAlt(tc));

    Font* f = g_uiCtx.font;
    TextInputSystem& ti = g_winMgr.textInput();
    const float pad = toPx(kImePadDp, a.scale).v;
    float y = r.pos.y + pad;

    // 标题（P3.5 走 i18n：运行中切语言即时换文案）
    wctl::drawTextScaled(dev, f, i18n::tr("ime_test.title"),
                         Rect(Vec2(r.pos.x + pad, y), Vec2(imeColW(a), toPx(kImeTitleHDp, a.scale).v)),
                         tc.accent, kImeTitlePx, 0);
    // P3.5 语言切换按钮（标题行右侧，返回按钮左边）：中文 ⇄ EN，运行时生效不重启
    {
        const Rect lr = imeLangRect(a);
        wctl::drawBtnSecondary(dev, lr, i18n::tr("ime_test.lang_btn"), false, 1.0f);
        tip::declare("imetest.lang", lr, u8"切换界面语言：中文 / EN（运行时生效）", tip::ShapeHand);
    }
    // 返回主页入口（点底栏「IME测试」进来后，一键回主界面）
    const Rect backR = imeBackRect(a);
    wctl::drawBtnSecondary(dev, backR, i18n::tr("ime_test.back"), st->hoverBack, 1.0f);
    tip::declare("imetest.back", backR, u8"返回主页面（结束 IME 测试）", tip::ShapeHand);
    y += toPx(kImeTitleHDp, a.scale).v;
    // 4 行操作说明
    for (int i = 0; i < kImeHintCount; ++i) {
        wctl::drawTextScaled(dev, f, kImeHints[i],
                             Rect(Vec2(r.pos.x + pad, y), Vec2(imeColW(a), toPx(kImeHintHDp, a.scale).v)),
                             Color(tc.text.r, tc.text.g, tc.text.b, 0.72f), kImeHintPx, 0);
        y += toPx(kImeHintHDp, a.scale).v;
    }
    y += toPx(kImeGapDp, a.scale).v;

    // 3 个输入框（系统唯一原语：drawInput 自动叠加组合串/下划线/串内光标并回报光标几何）
    for (int i = 0; i < kImeInputCount; ++i) {
        EditText& ed = st->edits[i];
        const bool focused = ti.focused(ed);
        // P3.5 输入框标签走 i18n（键 ime_test.input0/1/2）
        const char* labelKey[kImeInputCount] = { "ime_test.input0", "ime_test.input1", "ime_test.input2" };
        wctl::drawTextScaled(dev, f, i18n::tr(labelKey[i]), imeLabelRect(a, i), tc.text, kImeLabelPx, 0);
        wctl::drawInput(dev, imeInputRect(a, i), ed.buf.c_str(), ed.placeholder.c_str(),
                        focused, focused && ti.caretOn(), 1.0f, kImeInputPx,
                        focused ? ed.caret : -1);
        // P3.3：输入框声明文本工字光标 + tooltip
        char tipId[24];
        std::snprintf(tipId, sizeof(tipId), "imetest.input.%d", i);
        tip::declare(tipId, imeInputRect(a, i), u8"点击输入（支持中文输入法组合上屏）", tip::ShapeText);
        char line[256];
        std::snprintf(line, sizeof(line), u8"buf=\"%s\"  caret=%d", ed.buf.c_str(), ed.caret);
        wctl::drawTextScaled(dev, f, line, imeStateRect(a, i),
                             Color(tc.text.r, tc.text.g, tc.text.b, 0.62f), kImeStatePx, 0);
    }

    // 底部实时状态区：系统焦点 / preedit / 光标几何（候选窗定位数据单源）
    float sy = imeRowsTop(a) + imeRowH(a) * (float)kImeInputCount + toPx(kImeGapDp, a.scale).v;
    const float lineH = toPx(kImeHintHDp, a.scale).v;
    const float sx = imeColX(a);
    const float sw = imeColW(a);
    const bool has = ti.hasFocus();
    const char* focusName = has ? u8"?" : u8"无（点输入框获得焦点）";
    for (int i = 0; i < kImeInputCount; ++i)
        if (has && ti.focused(st->edits[i])) focusName = kImeLabels[i];

    char l1[320];
    std::snprintf(l1, sizeof(l1), u8"焦点框：%s", focusName);
    wctl::drawTextScaled(dev, f, l1, Rect(Vec2(sx, sy), Vec2(sw, lineH)),
                         has ? tc.accent : Color(tc.text.r, tc.text.g, tc.text.b, 0.7f), kImeStatePx, 0);
    sy += lineH;

    char l2[320];
    std::snprintf(l2, sizeof(l2), u8"系统状态：hasFocus=%d  composing=%d  preedit=\"%s\"  preeditCaret=%d",
                  has ? 1 : 0, ti.composing() ? 1 : 0, ti.preedit().c_str(), ti.preeditCaret());
    wctl::drawTextScaled(dev, f, l2, Rect(Vec2(sx, sy), Vec2(sw, lineH)),
                         ti.composing() ? tc.accent : Color(tc.text.r, tc.text.g, tc.text.b, 0.7f),
                         kImeStatePx, 0);
    sy += lineH;

    float gx = 0.0f, gy = 0.0f, gh = 0.0f;
    const bool gv = ti.caretPos(gx, gy, gh);
    char l3[256];
    std::snprintf(l3, sizeof(l3), u8"光标几何（逻辑）：x=%.1f  y=%.1f  h=%.1f  valid=%d（候选窗/组合窗按它定位）",
                  gx, gy, gh, gv ? 1 : 0);
    wctl::drawTextScaled(dev, f, l3, Rect(Vec2(sx, sy), Vec2(sw, lineH)),
                         Color(tc.text.r, tc.text.g, tc.text.b, 0.62f), kImeStatePx, 0);
    sy += lineH;

    wctl::drawTextScaled(dev, f, u8"入口：主界面底栏「IME测试」按钮（本页右上「← 返回主页」回主界面）；系统自测：--imetest S（日志实证组合/提交/取消）",
                         Rect(Vec2(sx, sy), Vec2(sw, lineH)),
                         Color(tc.text.r, tc.text.g, tc.text.b, 0.55f), kImeStatePx, 0);
}

bool imeTestClick(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<ImeTestState*>(s);
    if (!st || !a.content.contains(ev.pos)) return false;
    // 「← 返回主页」：切回 AppContent "main"（主界面底栏仍有「IME测试」可再进来）
    if (imeBackRect(a).contains(ev.pos)) {
        UI_LOG_INFO("[imetest-page] click back -> content main");
        if (AppWindow* app = currentApp()) app->requestContentSwitch("main");
        return true;
    }
    // P3.5 语言切换：中文 ⇄ EN（i18n 单一入口，运行时立即生效不重启）
    if (imeLangRect(a).contains(ev.pos)) {
        const bool toEn = std::strcmp(i18n::lang(), "en_US") != 0;
        i18n::setLang(toEn ? "en_US" : "zh_CN");
        return true;
    }
    TextInputSystem& ti = g_winMgr.textInput();
    for (int i = 0; i < kImeInputCount; ++i) {
        const Rect box = imeInputRect(a, i);
        if (!box.contains(ev.pos)) continue;
        ti.requestFocus(TEXT_OWNER_PAGE, 0, st->edits[i]);
        ti.placeCaret(st->edits[i], box, ev.pos.x);
        UI_LOG_INFO("[imetest-page] click input %d -> focus=%d caret=%d",
                    i, ti.hasFocus() ? 1 : 0, st->edits[i].caret);
        return true;
    }
    // 点空白：失焦提交（IME 组合串随失焦清空；随后无焦点按键直通）
    if (ti.hasFocus()) {
        ti.blurAll();
        UI_LOG_INFO("[imetest-page] click blank -> blurAll");
    }
    return false;
}

void imeTestHover(Area& a, void* s, const PointerEvent& ev) {
    auto* st = static_cast<ImeTestState*>(s);
    if (!st) return;
    st->hoverBack = a.content.contains(ev.pos) && imeBackRect(a).contains(ev.pos);
}

bool imeTestWheel(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)s; (void)ev;
    return false;
}

void imeTestDrag(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)s; (void)ev;
}

void imeTestRelease(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)s; (void)ev;
}

void imeTestCollect(Area& a, void* s, std::string& out) {
    (void)a; (void)s;
    for (int i = 0; i < kImeInputCount; ++i) out += kImeLabels[i];
    out += u8"焦点框 系统状态 光标几何 返回主页 ";
}

} // namespace

const SpaceType kSpaceImeTest = {
    "ime.test", u8"IME 测试页",
    imeTestInit, imeTestShutdown, imeTestRender,
    imeTestClick, imeTestHover, imeTestWheel, imeTestDrag, imeTestRelease, imeTestCollect
};

} // namespace screen
} // namespace ui