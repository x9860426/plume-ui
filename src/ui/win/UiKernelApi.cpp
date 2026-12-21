// ============================================================
// UI 内核参数对外查询实现（声明见 UiKernelApi.h）
// 唯一职责：把「编号 + float」转发到内核单源（UiContext / Theme / StyleTpl）——
// 不缓存任何状态，多应用切换天然正确。
// 单树单引擎：调用方与本实现同处一棵树，直接函数调用，无函数指针表、无注入。
// ============================================================
#include "UiKernelApi.h"
#include "UiContext.h"      // UiContext 字段（含派生视觉参数）
#include "StyleTpl.h"       // 控件风格名表/档数唯一单源
#include "../Theme.h"       // g_themes / setCurrentTheme / InitThemes
#include "UiEngineContext.h"  // ui::appCtx()：当前正在驱动的应用上下文
#include "../FloatText.h"      // ui::floatText：切主题成功的肉眼反馈（悬浮式文本，同层引擎模块）
#include "../../core/Text.h"     // ui::fmt：主题名拼装（禁止 char buf + snprintf）

#include <cstdio>

namespace ui {
namespace kernel {

static bool s_themeNamesBuilt = false;

namespace {

// 编号 → UiContext 字段（成员指针：appCtx() 每次现查当前应用）。
// f/b 二者只用其一：连续量填 f，开关填 b。
struct ParamDef {
    float UiContext::* f;
    bool  UiContext::* b;
};

const ParamDef kParams[PARAM_COUNT] = {
    {&UiContext::radiusScaleUser, nullptr},
    {&UiContext::shadowStrength,  nullptr},
    {&UiContext::thicknessUser,   nullptr},
    {&UiContext::uiScaleUser,     nullptr},
    {nullptr, &UiContext::sdfAA},
    {nullptr, &UiContext::baseAA},
    {nullptr, &UiContext::floatWinAA},
    {nullptr, &UiContext::checkboxShowTick},
    {nullptr, &UiContext::circGrad},
    {nullptr, &UiContext::textAutoFit},
};

// 风格族 → UiContext 字段 + StyleTpl 名表（含游戏ID 0「系统跟随」）+ 默认值
struct StyleDef {
    int UiContext::* member;
    const char* const* names;   // StyleTpl 的游戏ID 表
    int count;                  // 含 ID0 的档数
    int def;                    // 引擎默认（内部 0 基）
};

const StyleDef kStyles[STYLE_COUNT] = {
    {&UiContext::btnStyle,       tpl::button::NAMES,    tpl::button::COUNT,    0},
    {&UiContext::switchStyle,    tpl::sw::NAMES,        tpl::sw::COUNT,        0},
    {&UiContext::switchExtra,    tpl::swExtra::NAMES,   tpl::swExtra::COUNT,   0},
    {&UiContext::sliderStyle,    tpl::slider::NAMES,    tpl::slider::COUNT,    0},
    {&UiContext::ringStyle,      tpl::ring::NAMES,      tpl::ring::COUNT,      0},
    {&UiContext::splitterStyle,  tpl::splitter::NAMES,  tpl::splitter::COUNT,  0},
    {&UiContext::ballStyle,      tpl::ball::NAMES,      tpl::ball::COUNT,      0},
    // 滚动条引擎默认 = 内部 2（胶囊·无按钮），见 UiContext 声明
    {&UiContext::scrollbarStyle, tpl::scrollbar::NAMES, tpl::scrollbar::COUNT, 2},
    {&UiContext::checkStyle,     tpl::check::NAMES,     tpl::check::COUNT,     0},
    {&UiContext::dropdownStyle,  tpl::dropdown::NAMES,  tpl::dropdown::COUNT,  0},
    {&UiContext::progressStyle,  tpl::progress::NAMES,  tpl::progress::COUNT,  0},
};

// 内部变体值合法区间 [0, count-2]（count 含 ID0，故可选档数 = count-1）
inline int styleMax(int id) { return kStyles[id].count - 2; }

} // namespace

const char* const* themeNames() {
    // 名称复制到静态缓冲：g_themes[i].name 是 std::string，c_str() 会随
    // 赋值失效，不能长期持有；主题名运行期不变，构建一次即可。
    static char bufs[THEME_COUNT][96];
    static const char* ptrs[THEME_COUNT];
    if (!s_themeNamesBuilt) {
        InitThemes();   // 幂等：注册早于 AppWindow 初始化时也保证名称就绪
        for (int i = 0; i < THEME_COUNT; ++i) {
            std::snprintf(bufs[i], sizeof(bufs[i]), "%s", g_themes[i].name.c_str());
            ptrs[i] = bufs[i];
        }
        s_themeNamesBuilt = true;
    }
    return ptrs;
}

void refreshThemeNames() { s_themeNamesBuilt = false; }

int themeCount() { return ui::themeCount(); }

int themeIndex() { return g_currentTheme; }

void setThemeIndex(int index) { setCurrentTheme(index); }

bool switchThemeByUser(int index) {
    // 系统派发口径：写入仍只有 setCurrentTheme 一处；这里只加「换成功就给肉眼反馈」。
    // 落位交给悬浮式文本（ui/FloatText.h，屏幕 25% 线），本函数不自己画。
    // 文案带字体标记（ui/TextTag.h）：前半句默认色（[N] = 当前主题文字色）；主题名用
    // 系统配色项 [#7]=强调色 + 加粗 + 字号 +6（[f+6]）+ 字距 +2（[k+2]，逐字拉开），
    // 这一条同时把「色项 / 粗体 / 字号 / 字距」四样都摆出来供肉眼验收，胶囊会跟着长高长宽。
    // 编号来自引擎唯一色项表（ui/ThemeItems.h），与主题工作室列表、颜色参数串 t:<n> 同一套，
    // 每帧现查 —— 换主题后名字色立刻变成新主题的强调色。
    if (!setCurrentTheme(index)) return false;   // 越界或同名：没换，不弹
    const int n = themeCount();
    int i = themeIndex();
    if (i < 0 || i >= n) return true;
    const char* name = themeNames()[i];
    ui::floatText(ui::fmt(u8"[N]切换成功 [#7][b][f+6][k+2]%s[/b]", (name && *name) ? name : u8"-").c_str());
    return true;
}

} // namespace kernel
} // namespace ui
