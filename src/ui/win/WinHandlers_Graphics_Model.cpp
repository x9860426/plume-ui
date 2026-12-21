#include "WinHandlers_Graphics_Internal.h"
#include "UiTime.h"   // 时间单源 ui::nowSec()
#include "WinHandlers_ModPage.h"   // wsModNames / modMetaOfDir / modEnabledOfDir（模组参数页的清单来源）
#include "../../app/ContentRegistry.h"   // 模组效果声明与开关（唯一读写点）
#include <cstdint>                 // intptr_t（效果行下标塞进 Row::self）
#include "UiKernelApi.h"    // themeNames / themeCount / themeIndex / setThemeIndex（主题单源）
#include "../Theme.h"       // OpenThemesDir / RescanThemes（主题目录）
#include "core/Assets.h"   // assetPath / readFileUtf8 / writeFileUtf8（设置持久化）
#include "core/Log.h"      // UI_LOG_INFO（设置读回条数）
#include "platform/iface/IFileSystem.hpp"   // ensureDir（首次落盘前建目录）
#include "../../app/AppContent.h"   // showToast：保存/读盘的肉眼反馈（全局浮层提示-下）
#include "core/Text.h"              // ui::fmt（不截断的字符串拼装）
#include <cstdio>                   // snprintf（读出行）
#include <ctime>                    // localtime_s / strftime（另存为的文件名时间戳）
#include <chrono>

namespace ui {

namespace gset {

const PageDef PAGES_PLAYER[] = {
    // Plume-UI 引擎：设置只留「界面」页（外观/字体/窗口/画面/控件风格/渲染）。
    // 「游戏」页与「操作」页（触屏/键鼠/陀螺仪等角色控制项）已删除。
    {u8"界面", u8"外观 · 字体 · 窗口 · 控件风格 · 渲染", nullptr},
};

const SettingsVariant kPlayerVariant = {
    PAGES_PLAYER, (int)(sizeof(PAGES_PLAYER) / sizeof(PAGES_PLAYER[0])),
    u8"设置", "gset_content", true
};

// 沙盘设置：版式同 F4 设置页，页面按「辅助线 / 画幅 / 演示页」分三档
const PageDef PAGES_SANDBOX[] = {
    {u8"辅助线", u8"构图红线 · 十字 / 井字", nullptr},
    {u8"画幅",   u8"沙盘比例 · 跟随窗口", nullptr},
    {u8"演示页", u8"整页预览 · 遮罩 · 空白点击", nullptr},
};

const SettingsVariant kSandboxVariant = {
    PAGES_SANDBOX, (int)(sizeof(PAGES_SANDBOX) / sizeof(PAGES_SANDBOX[0])),
    u8"沙盘设置", "gset_sandbox_content", false
};

// 调试设置（F2）：走与设置窗完全同一套系统（页表 + buildDebugRows + gset::render/click/...）
const PageDef PAGES_DEBUG[] = {
    {u8"UI引擎层级", u8"警告 · 软件 · 底悬浮窗 · 底", nullptr},
    {u8"双模式",     u8"标记模式 · 游戏模式 / 3d模式", nullptr},
};

const SettingsVariant kDebugVariant = {
    PAGES_DEBUG, (int)(sizeof(PAGES_DEBUG) / sizeof(PAGES_DEBUG[0])),
    u8"调试", "gset_debug_content", false
};

// ============================================================
// 模组参数（ESC 菜单 →「模组参数」/ F3）
//
// 左边一页 = 磁盘上 userdata/mods 里的一个模组（页名 = mod.lua 的 name，
// 副行 = 启用状态 · 类型 · 版本）；右边 = 这个模组暴露给界面的参数。
// 页表在 refreshModPages() 里扫盘生成：模组加/删/改名/启停之后不用改任何代码，
// 也不需要写死模组名 —— 界面只认「磁盘上有什么」。
// ============================================================
static PageDef      g_modPages[MAX_PAGES];
static std::string  g_modNav[MAX_PAGES];    // PageDef 存的是指针，文字得自己留一份
static std::string  g_modSub[MAX_PAGES];
static std::vector<std::string> g_modDirs;  // 第 i 页对应的模组目录名
SettingsVariant kModVariant = { g_modPages, 0, u8"模组参数", "gset_mod_content", true };

const std::string& modPageDir(int page) {
    static const std::string kNoPage;
    if (page < 0 || page >= (int)g_modDirs.size()) return kNoPage;
    return g_modDirs[(size_t)page];
}

void refreshModPages() {
    // 扫盘有成本：没到间隔就不扫（启停/改名最慢半秒后反映到页签上）
    static double lastScan = -1.0;
    const double now = ui::nowSec();
    if (lastScan >= 0.0 && now - lastScan < 0.5) return;
    lastScan = now;

    const std::vector<std::string> dirs = modpage::wsModNames();
    const int n = ((int)dirs.size() < MAX_PAGES) ? (int)dirs.size() : MAX_PAGES;
    bool same = ((int)g_modDirs.size() == n);
    for (int i = 0; same && i < n; i++)
        if (g_modDirs[(size_t)i] != dirs[(size_t)i]) same = false;

    // 目录没变也未必没变化：改名 / 改版本 / 启停都会动副行文字，所以逐项比一遍算出来的页名 + 副行
    for (int i = 0; same && i < n; i++) {
        const modpage::ModMeta m = modpage::modMetaOfDir(dirs[(size_t)i]);
        const bool on = modpage::modEnabledOfDir(dirs[(size_t)i]);
        if ((m.name.empty() ? dirs[(size_t)i] : m.name) != g_modNav[i]) same = false;
        std::string sub = on ? u8"已启用" : u8"未启用";
        if (!m.type.empty())    { sub += u8" · "; sub += m.type; }
        if (!m.version.empty()) { sub += u8" v";  sub += m.version; }
        if (sub != g_modSub[i]) same = false;
    }
    if (same) return;

    g_modDirs = std::vector<std::string>(dirs.begin(), dirs.begin() + n);
    for (int i = 0; i < n; i++) {
        const modpage::ModMeta m = modpage::modMetaOfDir(g_modDirs[(size_t)i]);
        const bool on = modpage::modEnabledOfDir(g_modDirs[(size_t)i]);
        g_modNav[i] = m.name.empty() ? g_modDirs[(size_t)i] : m.name;
        std::string sub = on ? u8"已启用" : u8"未启用";
        if (!m.type.empty())    { sub += u8" · "; sub += m.type; }
        if (!m.version.empty()) { sub += u8" v";  sub += m.version; }
        g_modSub[i] = sub;
    }
    // 文字全部写好之后再取指针：中途赋值 std::string 可能重分配，
    // 指针留到这一步统一挂上，页表里就不会有指向旧缓冲的悬空串。
    for (int i = 0; i < n; i++) {
        g_modPages[i].nav = g_modNav[i].c_str();
        g_modPages[i].sub = g_modSub[i].c_str();
        g_modPages[i].key = nullptr;
    }
    kModVariant.pageCount = n;
}

const char* const MODE_LABELS[] = {u8"系统应用窗口", u8"无边框", u8"引擎边框"};
const char* const THREAD_LABELS[] = {u8"单线程", u8"双线程", u8"四线程",
                                     u8"全部线程"};
const char* const BACKEND_LABELS[] = {u8"OpenGL", u8"Vulkan"};
const char* const kFsaaScopeLabel[] = {u8"全部界面", u8"仅游戏画面"};

const CapLabels g_capLabels;

// 数据窗入口（2026-12-14）：外观 / 字体两组各一颗，弹出对应的资源数据窗（theme_data / font_data）。
// 窗里的落地在 WinHandlers_AssetData.cpp；设置页这两组本身照旧能改，不是搬走。
// 目录类的动作（打开目录 / 重新扫描 / 导入 / 导出 / 删除）用户口径已收到数据窗里，
// 设置页不再保留那两颗「打开目录 / 重新扫描」按钮（2026-12-14 晚）。
static void pressOpenThemeData(void*) { g_winMgr.openWindow("theme_data"); }
static void pressOpenFontData(void*)  { g_winMgr.openWindow("font_data"); }
static const char* const kThemeDataBtnNames[1] = { u8"打开外观数据窗" };
static void (*const kThemeDataBtnPress[1])(void*) = { pressOpenThemeData };
static const char* const kFontDataBtnNames[1] = { u8"打开字体数据窗" };
static void (*const kFontDataBtnPress[1])(void*) = { pressOpenFontData };

// 「外观 · 切换风格」两颗按钮：直接换主题（单源 = setThemeIndex），self 指向设置页 State
static void pressThemePrev(void* self) {
    State* st = (State*)self;
    const int n = ui::kernel::themeCount();
    if (n <= 0) return;
    st->themeSel = (ui::kernel::themeIndex() + n - 1) % n;
    ui::kernel::switchThemeByUser(st->themeSel);   // 用户主动切：成功弹悬浮式文本「切换成功：<名>」
}
static void pressThemeNext(void* self) {
    State* st = (State*)self;
    const int n = ui::kernel::themeCount();
    if (n <= 0) return;
    st->themeSel = (ui::kernel::themeIndex() + 1) % n;
    ui::kernel::switchThemeByUser(st->themeSel);   // 同上
}
static const char* const kThemeBtnNames[2] = { u8"上一套", u8"下一套" };
static void (*const kThemeBtnPress[2])(void*) = { pressThemePrev, pressThemeNext };
static void readThemeName(void*, char* buf, int cap) {
    const int n = ui::kernel::themeCount();
    int i = ui::kernel::themeIndex();
    if (i < 0 || i >= n) i = 0;
    const char* names = (n > 0) ? ui::kernel::themeNames()[i] : u8"-";
    std::snprintf(buf, (size_t)cap, u8"%d/%d  %s", i + 1, n, names ? names : "-");
}

// ============================================================
// 设置页的「行表」按分组拆开：一段一行表，返回本段行数。
// 原来 307 行一个函数，加一项要往下翻几十行找插入点，且 n 的作用域贯穿全篇；
// 现在每段自己算自己的 n，主函数只按顺序累加（行序 = 调用序）。
// ============================================================

static int rowsLook(Row* r, State& st) {
    int n = 0;
    // 风格（主题）只此一处入口：F3 主题循环已删，换风格在设置页选，重启按 ui_settings.txt 读回
    r[n++] = {RK_GROUP, u8"外观"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"风格";
        d.items = ui::kernel::themeNames(); d.itemCount = ui::kernel::themeCount();
        d.itarget = &st.themeSel; d.idirty = &st.themeDirty;
        d.key = "win.theme";
        r[n++] = d; }
    {   Row b; b.kind = RK_BTNSTRIP; b.label = u8"切换风格";
        b.items = kThemeBtnNames; b.itemCount = 2;
        b.presses = kThemeBtnPress; b.self = &st;
        r[n++] = b; }
    {   Row ro; ro.kind = RK_READOUT; ro.label = u8"当前风格";
        ro.read = readThemeName; ro.self = &st;
        r[n++] = ro; }
    {   Row b; b.kind = RK_BTNSTRIP; b.label = nullptr;   // 资源数据窗：详情/更换/删除/导入/导出/改名都在窗里
        b.items = kThemeDataBtnNames; b.itemCount = 1; b.presses = kThemeDataBtnPress;
        r[n++] = b; }
    {   Row h; h.kind = RK_HINT;
        h.label = u8"主题文件放在 exe 同级的 themes/ 目录。文件的导入 / 导出 / 删除 / 改名、"
                  u8"以及「重新扫描」，现在统统在「打开外观数据窗」里做（设置页不再单列目录按钮）。"
                  u8"换风格随时用上面的「上一套 / 下一套」或「风格」下拉，重启会读回。";
        r[n++] = h; }
    return n;
}

static int rowsFont(Row* r, State& st) {
    int n = 0;
    const std::vector<ui::uifont::Entry>& fl = ui::uifont::list();
    if (!st.fontDirty) {
        st.fontSel = 0;
        const std::string sys = ui::uifont::systemRel();
        for (int i = 0; i < (int)fl.size(); i++)
            if (fl[(size_t)i].rel == sys) { st.fontSel = i; break; }
    }
    int nf = 0;
    const char* const* fnames = ui::uifont::fontNames(nf);
    r[n++] = {RK_GROUP, u8"字体"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"默认字体";
        d.items = fnames; d.itemCount = nf;
        d.itarget = &st.fontSel; d.idirty = &st.fontDirty;
        r[n++] = d; }
    {   Row h; h.kind = RK_HINT;
        h.label = u8"选一档就是「整个界面的字体」（标题/面板/按钮文字全跟着换，"
                  u8"文本元素里选「默认」的也用它）。加字体 / 删字体 / 改名 / 重扫"
                  u8"都在「打开字体数据窗」里做（设置页不再单列目录按钮）。";
        r[n++] = h; }
    {   Row b; b.kind = RK_BTNSTRIP; b.label = nullptr;   // 资源数据窗：详情/更换/删除/导入/导出/改名都在窗里
        b.items = kFontDataBtnNames; b.itemCount = 1; b.presses = kFontDataBtnPress;
        r[n++] = b; }
    return n;
}

static int rowsWindow(Row* r, State& st) {
    int n = 0;
    r[n++] = {RK_GROUP, u8"窗口"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"窗口模式";
        d.items = MODE_LABELS;
        d.itemCount = (int)(sizeof(MODE_LABELS) / sizeof(MODE_LABELS[0]));
        d.itarget = &st.mode; d.idirty = &st.modeDirty; d.act = RA_MODE;
        d.key = "win.mode";
        r[n++] = d; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"窗口缩放";
        s.ftarget = &g_uiCtx.uiScaleUser;
        s.fmin = UiContext::kUiScaleMin; s.fmax = UiContext::kUiScaleMax;
        s.vscale = 100.0f; s.fmt = "%.0f%%"; s.defer = true;
        s.key = "win.scale";
        r[n++] = s; }
    {   Row h; h.kind = RK_HINT;
        h.label = u8"放大不封顶：窗口一直放大到贴住屏幕边；超出屏幕的部分由系统"
                  u8"把窗口压回屏内（内容按实际大小重排），不会画到屏幕外。";
        r[n++] = h; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"窗口圆润值";
        s.ftarget = &g_uiCtx.windowRound; s.fmin = 0.0f; s.fmax = 2.0f;
        s.vscale = UiContext::WINDOW_ROUND_BASE; s.fmt = "%.0fpx";
        s.key = "win.round";
        r[n++] = s; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"全屏";
        t.act = RA_FULLSCREEN;
        r[n++] = t; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"全屏隐藏顶部界面";
        t.btarget = &g_uiCtx.fullscreenHideBar;
        t.key = "win.fshide";
        r[n++] = t; }
    return n;
}

static int rowsGfx(Row* r, State& st) {
    int n = 0;
    r[n++] = {RK_GROUP, u8"画面"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"界面渲染";
        d.items = wx::shared::quality::kUiOptionLabel;
        d.itemCount = wx::shared::quality::kUiOptionCount;
        d.itarget = &st.res; d.idirty = &st.resDirty;
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"游戏画面渲染";
        d.items = wx::shared::quality::kUiOptionLabel;
        d.itemCount = wx::shared::quality::kUiOptionCount;
        d.itarget = &st.gameRes; d.idirty = &st.gameResDirty;
        r[n++] = d; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"矢量图抗锯齿";
        t.btarget = &g_uiCtx.sdfAA; t.key = "aa.sdf";
        r[n++] = t; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"矢量图抗锯齿强度";
        s.ftarget = &g_uiCtx.sdfAAStrength; s.fmin = 0.0f; s.fmax = 2.5f;
        s.fmt = "%.2f"; s.showIf = &g_uiCtx.sdfAA; s.key = "aa.sdfstr";
        r[n++] = s; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"图片抗锯齿";
        t.btarget = &g_uiCtx.texAA; t.key = "aa.tex";
        r[n++] = t; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"图片抗锯齿强度";
        s.ftarget = &g_uiCtx.texAAStrength; s.fmin = 0.0f; s.fmax = 3.0f;
        s.fmt = "%.2f"; s.showIf = &g_uiCtx.texAA; s.key = "aa.texstr";
        r[n++] = s; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"像素画（贴图最近邻）";
        t.btarget = &g_uiCtx.pixelArt; t.key = "aa.pixelart";
        r[n++] = t; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"字体抗锯齿";
        t.btarget = &g_uiCtx.fontAA; t.key = "aa.font";
        r[n++] = t; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"字体抗锯齿强度";
        s.ftarget = &g_uiCtx.fontAAStrength; s.fmin = 0.0f; s.fmax = 3.0f;
        s.fmt = "%.2f"; s.showIf = &g_uiCtx.fontAA; s.key = "aa.fontstr";
        r[n++] = s; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"抗锯齿（FSAA）";
        t.btarget = &g_uiCtx.fsaa; t.key = "aa.fsaa";
        r[n++] = t; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"FSAA 作用范围";
        d.items = kFsaaScopeLabel; d.itemCount = 2;
        d.itarget = &g_uiCtx.fsaaScope; d.showIf = &g_uiCtx.fsaa;
        d.key = "aa.fsaascope";
        r[n++] = d; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"FSAA 强度";
        s.ftarget = &g_uiCtx.fsaaStrength; s.fmin = 0.0f; s.fmax = 1.0f;
        s.vscale = 100.0f; s.fmt = "%.0f%%"; s.showIf = &g_uiCtx.fsaa;
        s.key = "aa.fsaastr";
        r[n++] = s; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"圆角强度";
        s.ftarget = &g_uiCtx.radiusScaleUser; s.fmin = 0.0f; s.fmax = 2.0f;
        s.fmt = "%.1f"; s.key = "gfx.radius";
        r[n++] = s; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"阴影强度";
        s.ftarget = &g_uiCtx.shadowStrength; s.fmin = 0.0f; s.fmax = 1.0f;
        s.vscale = 100.0f; s.fmt = "%.0f%%"; s.key = "gfx.shadow";
        r[n++] = s; }
    {   Row s; s.kind = RK_SLIDER; s.label = u8"边框厚度";
        s.ftarget = &g_uiCtx.thicknessUser; s.fmin = 0.0f; s.fmax = 2.0f;
        s.fmt = "%.1f"; s.key = "gfx.thick";
        r[n++] = s; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"圆形进度渐变";
        t.btarget = &g_uiCtx.circGrad; t.key = "gfx.circgrad";
        r[n++] = t; }
    {   Row t; t.kind = RK_TOGGLE; t.label = u8"复选框显示勾";
        t.btarget = &g_uiCtx.checkboxShowTick; t.key = "gfx.checktick";
        r[n++] = t; }
    return n;
}

static int rowsCtlStyle(Row* r) {
    int n = 0;
    r[n++] = {RK_GROUP, u8"控件风格"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"按钮风格";
        d.items = tpl::button::NAMES + 1; d.itemCount = tpl::button::COUNT - 1;
        d.itarget = &g_uiCtx.btnStyle; d.key = "style.btn";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"开关风格";
        d.items = tpl::sw::NAMES + 1; d.itemCount = tpl::sw::COUNT - 1;
        d.itarget = &g_uiCtx.switchStyle; d.key = "style.switch";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"开关图案";
        d.items = tpl::swExtra::NAMES + 1; d.itemCount = tpl::swExtra::COUNT - 1;
        d.itarget = &g_uiCtx.switchExtra; d.key = "style.swextra";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"滑条风格";
        d.items = tpl::slider::NAMES + 1; d.itemCount = tpl::slider::COUNT - 1;
        d.itarget = &g_uiCtx.sliderStyle; d.key = "style.slider";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"下拉风格";
        d.items = tpl::dropdown::NAMES + 1; d.itemCount = tpl::dropdown::COUNT - 1;
        d.itarget = &g_uiCtx.dropdownStyle; d.key = "style.dropdown";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"复选框风格";
        d.items = tpl::check::NAMES + 1; d.itemCount = tpl::check::COUNT - 1;
        d.itarget = &g_uiCtx.checkStyle; d.key = "style.check";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"滚动条风格";
        d.items = tpl::scrollbar::NAMES + 1; d.itemCount = tpl::scrollbar::COUNT - 1;
        d.itarget = &g_uiCtx.scrollbarStyle; d.key = "style.scrollbar";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"悬浮球风格";
        d.items = tpl::ball::NAMES + 1; d.itemCount = tpl::ball::COUNT - 1;
        d.itarget = &g_uiCtx.ballStyle; d.key = "style.ball";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"分割线风格";
        d.items = tpl::splitter::NAMES + 1; d.itemCount = tpl::splitter::COUNT - 1;
        d.itarget = &g_uiCtx.splitterStyle; d.key = "style.splitter";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"环形进度风格";
        d.items = tpl::ring::NAMES + 1; d.itemCount = tpl::ring::COUNT - 1;
        d.itarget = &g_uiCtx.ringStyle; d.key = "style.ring";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"条形进度风格";
        d.items = tpl::progress::NAMES + 1; d.itemCount = tpl::progress::COUNT - 1;
        d.itarget = &g_uiCtx.progressStyle; d.key = "style.progress";
        r[n++] = d; }
    return n;
}

static int rowsRender(Row* r, State& st) {
    int n = 0;
    r[n++] = {RK_GROUP, u8"渲染"};
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"渲染后端";
        d.items = BACKEND_LABELS;
        d.itemCount = appVulkanAvailable() ? 2 : 1;
        d.itarget = &st.backend; d.idirty = &st.backendDirty;
        r[n++] = d; }
    {   Row h; h.kind = RK_HINT;
        h.label = u8"切后端会重建应用窗口（悬浮窗/滚动位置/视觉参数随快照迁移），会闪一下。"
                  u8"UI 与 3D 世界（体素）都走所选后端：OpenGL 世界直渲进 FBO；"
                  u8"Vulkan 世界与 UI 共用同一个 VkDevice，渲进离屏目标后由 UI 合成。"
                  u8"Vulkan 世界渲染器起不来时，世界页给居中提示条，不黑屏。";
        r[n++] = h; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"UI 帧数";
        d.items = g_capLabels.ptr;
        d.itemCount = wx::shared::fps::kStepCount;
        d.itarget = &st.cap; d.idirty = &st.capDirty; d.key = "rnd.cap";
        r[n++] = d; }
    {   Row d; d.kind = RK_DROPDOWN; d.label = u8"渲染线程";
        d.items = THREAD_LABELS;
        d.itemCount = appBackendIsVulkan() ? 4 : 1;
        d.itarget = &g_uiCtx.threadMode; d.idirty = &g_uiCtx.threadModeDirty;
        d.key = "rnd.thread";
        r[n++] = d; }
    return n;
}


// 「界面」页：UI 引擎侧的系统参数（外观 / 字体 / 窗口 / 画面 / 控件风格 / 渲染）
int buildUiRows(Row* r, State& st) {
    int n = 0;
    n += rowsLook(r + n, st);       // 外观：风格切换 / 主题目录
    n += rowsFont(r + n, st);       // 字体：默认字体 + 字体目录
    n += rowsWindow(r + n, st);     // 窗口：模式 / 缩放 / 圆润 / 全屏
    n += rowsGfx(r + n, st);        // 画面：渲染档位 / 四类抗锯齿 / 圆角阴影边框
    n += rowsCtlStyle(r + n);       // 控件风格：11 类控件的样式表
    n += rowsRender(r + n, st);     // 渲染：后端 / UI 帧数 / 线程
    return n;
}

// 持久化全量行表（界面页）：boot / flush / tick 都按全量序列化 ——
int buildPlayerRows(Row* r, State& st) {
    return buildUiRows(r, st);
}

// ------------------------------------------------------------
// 模组参数页的行表：上半「这个模组是谁」（只读），下半「能调什么」。
// 只读行的文字指向本帧的静态缓冲 —— 行表每帧重建，渲染完就丢，不需要额外生命周期。
// ------------------------------------------------------------
static std::string g_modInfoHold[6];
static void readModInfo(void* p, char* buf, int cap) {
    const std::string* s = (const std::string*)p;
    std::snprintf(buf, (size_t)cap, "%s", (s && !s->empty()) ? s->c_str() : "-");
}

// ---- 模组参数页的「启动 / 效果」行（2026-12-13）----
// 启动：一个开关写启用名单；效果：按 mod.lua 的 effects 声明逐项生成开关。
// 目录/效果 id 放静态表里，行表每帧重建时重填，get/set 只认下标。
static std::string g_modRowDir;
static constexpr int kModEffMax = 16;
static std::string g_modEffDirs[kModEffMax];
static std::string g_modEffIds[kModEffMax];
static std::string g_modEffNames[kModEffMax];

static float getModParamsEnabled(void*) {
    return modpage::modEnabledOfDir(g_modRowDir) ? 1.0f : 0.0f;
}
static void setModParamsEnabled(void*, float v) {
    if (g_modRowDir.empty()) return;
    modpage::modSetEnabledDir(g_modRowDir, v > 0.5f);
}
static float getModParamsEffect(void* self) {
    const int i = (int)(intptr_t)self - 1;
    if (i < 0 || i >= kModEffMax) return 1.0f;
    return ui::content::modEffectOn(g_modEffDirs[i], g_modEffIds[i]) ? 1.0f : 0.0f;
}
static void setModParamsEffect(void* self, float v) {
    const int i = (int)(intptr_t)self - 1;
    if (i < 0 || i >= kModEffMax) return;
    ui::content::setModEffectDir(g_modEffDirs[i], g_modEffIds[i], v > 0.5f);
}

static int rowsModParams(Row* r, int page) {
    int n = 0;
    const std::string& dir = modPageDir(page);
    if (dir.empty()) {
        Row h; h.kind = RK_HINT;
        h.label = u8"userdata/mods 下还没有模组：把模组目录丢进去（每个目录一份 mod.lua），"
                  u8"回到这一页就会多出一格。";
        r[n++] = h;
        return n;
    }
    const modpage::ModMeta m = modpage::modMetaOfDir(dir);
    const bool on = modpage::modEnabledOfDir(dir);
    g_modInfoHold[0] = m.name.empty() ? dir : m.name;
    g_modInfoHold[1] = std::string(u8"v") + (m.version.empty() ? std::string(u8"未标注") : m.version)
                     + (m.type.empty() ? std::string() : (u8" · " + m.type));
    g_modInfoHold[2] = "userdata/mods/" + dir;
    g_modInfoHold[3] = on ? u8"已启用（脚本已加载）" : u8"未启用（只占位，不跑脚本）";
    g_modInfoHold[4] = m.desc.empty() ? std::string(u8"（mod.lua 里没写 desc）") : m.desc;

    r[n++] = {RK_GROUP, u8"模组"};
    {   Row ro; ro.kind = RK_READOUT; ro.label = u8"名称"; ro.read = readModInfo; ro.self = &g_modInfoHold[0];
        r[n++] = ro; }
    {   Row ro; ro.kind = RK_READOUT; ro.label = u8"版本"; ro.read = readModInfo; ro.self = &g_modInfoHold[1];
        r[n++] = ro; }
    {   Row ro; ro.kind = RK_READOUT; ro.label = u8"目录"; ro.read = readModInfo; ro.self = &g_modInfoHold[2];
        r[n++] = ro; }
    {   Row ro; ro.kind = RK_READOUT; ro.label = u8"状态"; ro.read = readModInfo; ro.self = &g_modInfoHold[3];
        r[n++] = ro; }
    {   Row ro; ro.kind = RK_READOUT; ro.label = u8"简介"; ro.read = readModInfo; ro.self = &g_modInfoHold[4];
        r[n++] = ro; }
    {   Row h; h.kind = RK_HINT;
        h.label = u8"启停 / 改名 / 简介在 F5 开发引擎页的【模组】卡片里改；"
                  u8"这一页只管「调参数」，改完立刻生效。注意：模组每次进世界会按自己的配置"
                  u8"（scripts/mod/sky_light.lua 的 CFG）重置一遍，想长期改就改那份配置。";
        r[n++] = h; }

    // ---- 启动：这一个模组开不开（写启用名单，唯一写点走内容层）----
    r[n++] = {RK_GROUP, u8"启动"};
    {
        g_modRowDir = dir;
        Row t; t.kind = RK_TOGGLE;
        t.label = u8"启用这个模组";
        t.get = getModParamsEnabled;      // get/set 都从 g_modRowDir 取目录
        t.set = setModParamsEnabled;
        t.key = nullptr;                  // 状态落在 _enabled.txt，不重复落设置文件
        r[n++] = t;
    }
    {   Row h; h.kind = RK_HINT;
        h.label = u8"启用 = 名单里有它，进世界时脚本按顺序加载；停用 = 只占位不跑脚本。"
                  u8"多个模组可以同时启用，效果按下面的开关各自叠加。";
        r[n++] = h; }

    // ---- 效果：模组在 mod.lua 里声明的「有什么效果」，逐项开关 ----
    r[n++] = {RK_GROUP, u8"效果"};
    {
        const std::vector<ui::content::ModEffect> effs = ui::content::modEffectsOfDir(dir);
        if (effs.empty()) {
            Row h; h.kind = RK_HINT;
            h.label = u8"这个模组没在 mod.lua 里声明 effects（没有可单独开关的效果）："
                      u8"要么它是纯资源包（贴图/模型整包替换），要么参数在别处（光影 → 上方参数行）。";
            r[n++] = h;
        } else {
            const int cnt = (int)effs.size() > 16 ? 16 : (int)effs.size();
            for (int i = 0; i < cnt; i++) {
                g_modEffIds[i]  = effs[i].id;
                g_modEffDirs[i] = dir;
                Row t; t.kind = RK_TOGGLE;
                g_modEffNames[i] = effs[i].name.empty() ? effs[i].id : effs[i].name;
                t.label = g_modEffNames[i].c_str();
                t.self = (void*)(intptr_t)(i + 1);   // 行序号 → 效果表下标
                t.get = getModParamsEffect;
                t.set = setModParamsEffect;
                t.key = nullptr;                     // 状态落在模组目录 effects.txt
                r[n++] = t;
            }
            Row h; h.kind = RK_HINT;
            h.label = u8"每项关掉 = 这一类效果不做（其它照旧），状态存在模组目录的 effects.txt，"
                      u8"下次进来还是这个样子。";
            r[n++] = h;
        }
    }

    r[n++] = {RK_GROUP, u8"参数"};
    {   Row h; h.kind = RK_HINT;
        h.label = u8"这个模组没有向引擎登记可调参数（纯脚本 / 纯资源模组）："
                  u8"它的行为写在模组目录的 mod.lua 与 scripts 里，改文件即可，界面这边没有滑条可拖。";
        r[n++] = h; }
    return n;
}

int buildRows(Row* r, State& st, int page, const SettingsVariant& v) {
    if (page < 0 || page >= v.pageCount) page = 0;
    if (&v == &kSandboxVariant) return buildSandboxRows(r, st, page);
    if (&v == &kModVariant) return rowsModParams(r, page);
    if (&v == &kDebugVariant) return buildDebugRows(r, st, page);
    if (&v == &kPlayerVariant) {
        return buildUiRows(r, st);                    // 界面：UI 引擎侧（仅此一页）
    }
    return buildUiRows(r, st);
}

char ddIds[MAX_ROWS][48];
int  optVal[MAX_ROWS];
bool optDirty[MAX_ROWS];

}} // namespace gset

// ---------------------------------------------------------------------------
// 设置持久化：assets/config/ui_settings.txt
//
// 机制：Row::key 非空的行 = 可持久化项，一行一条 `key=value`。
//   写：tick() 遍历行表取当前值拼文本，与上次落盘不同、且静默 0.6s 才写
//       （拖滑条时每帧变值，只在松手后落一次盘；退出走 flush 强制写）。
//   读：boot() 启动早期执行一次，把文件值写回各行目标（g_uiCtx / fps 单源），
//       此后新建窗口不再读 —— 不会把用户刚调的值盖回旧档。
//
// 不在这里存的项（各有单源，重复存 = 第二状态源，禁止）：
//   · 界面 / 游戏画面渲染档 → assets/config/render.txt（FpsQualityApi）
//   · 默认字体 → assets/fonts/system.txt（uifont）
//   · 渲染后端 → 启动参数 --vk / --gl（切后端要重建窗口，不能热读）
//
// 两个特殊键（值不在普通字段里，必须落到真正的单源上）：
//   win.mode → g_uiCtx.frameMode() / setFrameMode()
//   rnd.cap  → fps::state().uiCap，按档位下标存（indexOfCap / capOfIndex）
// ---------------------------------------------------------------------------
namespace ui { namespace gset { namespace persist {

namespace {
constexpr const char* kFile = "assets/config/ui_settings.txt";
constexpr double kQuietSec = 0.6;   // 变化后静默多久才落盘

bool g_loaded = false;
bool g_dirty  = false;          // 有值自上次落盘后又变过（没变就绝不写盘）
AppWindow* g_owner = nullptr;   // 首个应用：g_uiCtx 是每应用实例，只持久化它，子应用不抢写
double g_lastChange = 0.0;
double g_lastWrite  = 0.0;
std::string g_lastSnap;   // 上次落盘内容（无变化不写）

// 窗口级状态（不在某一行上）：上次打开的页签 + 各页卡片/段折叠掩码，按变体 regionId 各存一份
struct Session {
    int tab = -1;
    uint64_t collapsed[MAX_PAGES] = {};
    uint64_t secCollapsed[MAX_PAGES] = {};
    int fsMode = 0;
    int fsTwoCol = 0;
    float scroll[MAX_PAGES] = {};
};
std::map<std::string, Session> g_sess;

std::string sessionText() {
    std::string out; char buf[128];
    for (const auto& kv : g_sess) {
        std::snprintf(buf, sizeof(buf), "%s.tab=%d\n", kv.first.c_str(), kv.second.tab);
        out += buf;
        std::snprintf(buf, sizeof(buf), "%s.fs=%d\n", kv.first.c_str(), kv.second.fsMode);
        out += buf;
        std::snprintf(buf, sizeof(buf), "%s.twocol=%d\n", kv.first.c_str(), kv.second.fsTwoCol);
        out += buf;
        for (int p = 0; p < MAX_PAGES; ++p) {
            std::snprintf(buf, sizeof(buf), "%s.collapsed%d=%llu\n", kv.first.c_str(), p,
                          (unsigned long long)kv.second.collapsed[p]);
            out += buf;
            std::snprintf(buf, sizeof(buf), "%s.secCollapsed%d=%llu\n", kv.first.c_str(), p,
                          (unsigned long long)kv.second.secCollapsed[p]);
            out += buf;
            std::snprintf(buf, sizeof(buf), "%s.scroll%d=%.1f\n", kv.first.c_str(), p, (double)kv.second.scroll[p]);
            out += buf;
        }
    }
    return out;
}

// 一行的当前值；行没可取值 → false
bool valueOf(const Row& r, float& out) {
    if (r.key == nullptr) return false;
    if (std::strcmp(r.key, "win.mode") == 0) { out = (float)g_uiCtx.frameMode(); return true; }
    if (std::strcmp(r.key, "win.theme") == 0) { out = (float)ui::kernel::themeIndex(); return true; }
    if (std::strcmp(r.key, "rnd.cap") == 0)  {
        out = (float)wx::shared::fps::indexOfCap(wx::shared::fps::state().uiCap);
        return true;
    }
    if (r.ftarget != nullptr) { out = *r.ftarget; return true; }
    // self 可以是空：引擎接口那种行（世界时钟）回调自己取单源，不需要挂 State
    if (r.get != nullptr) { out = r.get(r.self); return true; }
    if (r.itarget != nullptr) { out = (float)*r.itarget; return true; }
    if (r.btarget != nullptr) { out = *r.btarget ? 1.0f : 0.0f; return true; }
    return false;
}

// 把值写回一行；越界按该行滑条范围夹住（下拉/开关不走范围）
void storeValue(Row& r, float v) {
    if (std::strcmp(r.key, "win.mode") == 0) { g_uiCtx.setFrameMode((int)(v + 0.5f)); return; }
    if (std::strcmp(r.key, "win.theme") == 0) { ui::kernel::setThemeIndex((int)(v + 0.5f)); return; }
    if (std::strcmp(r.key, "rnd.cap") == 0)  {
        wx::shared::fps::setUiCap(wx::shared::fps::capOfIndex((int)(v + 0.5f)));
        return;
    }
    if (r.ftarget != nullptr) {
        if (v < r.fmin) v = r.fmin;
        if (v > r.fmax) v = r.fmax;
        *r.ftarget = v;
        return;
    }
    if (r.set != nullptr) {
        if (v < r.fmin) v = r.fmin;
        if (v > r.fmax) v = r.fmax;
        r.set(r.self, v);
        return;
    }
    if (r.itarget != nullptr) { *r.itarget = (int)(v + 0.5f); if (r.idirty) *r.idirty = true; return; }
    if (r.btarget != nullptr) { *r.btarget = (v > 0.5f); return; }
}

std::string serialize(const Row* rows, int n) {
    std::string out = "# Vastbox 设置（F4 设置页：窗口 / 画面 / 控件风格 / 渲染）\n";
    char buf[96];
    for (int i = 0; i < n; i++) {
        float v = 0.0f;
        if (!valueOf(rows[i], v)) continue;
        std::snprintf(buf, sizeof(buf), "%s=%.3f\n", rows[i].key, (double)v);
        out += buf;
    }
    out += sessionText();
    return out;
}

std::string readFileText(const char* path) {
    std::string txt;
    if (!readFileUtf8(path, txt)) return std::string();
    return txt;
}

// 落盘唯一出口：先保证目录在（首装/复制到新目录时 assets/config 可能还不存在）
bool writeSettings(const std::string& snap) {
    plat::createFileSystem()->ensureDir(assetPath("assets/config"));
    return writeFileUtf8(assetPath(kFile).c_str(), snap);
}
} // namespace

// 启动读回：构建一遍全量行表（仅当"声明"用，不建窗），把文件值写回各行目标。
// 行表里 itarget 指向 st（本函数内临时 State），st 的字段在这里只当占位；
// win.mode / rnd.cap 两个键已在上面的特例里直接落单源，不依赖这个 State。
void boot() {
    if (g_loaded) return;
    g_loaded = true;
    g_owner = AppManager::current();   // 首个应用持有设置页与 g_uiCtx
    g_lastChange = nowSec();
    g_lastWrite  = nowSec();

    State st;                  // 仅供行表指针落地，函数返回即失效
    Row rows[MAX_ROWS];
    const int n = buildPlayerRows(rows, st);   // 界面页 + 操作页：全量读回（含 ctl.*）

    const std::string txt = readFileText(assetPath(kFile).c_str());
    int applied = 0;
    if (!txt.empty()) {        // 没存过档 = 全用代码默认值
        size_t pos = 0;
        while (pos < txt.size()) {
            size_t eol = txt.find('\n', pos);
            if (eol == std::string::npos) eol = txt.size();
            std::string line = txt.substr(pos, eol - pos);
            pos = eol + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq);
            const float v = (float)std::atof(line.c_str() + eq + 1);
            for (int i = 0; i < n; i++) {
                if (rows[i].key != nullptr && key == rows[i].key) {
                    storeValue(rows[i], v);
                    applied++;
                    break;
                }
            }
        }
    }
    g_lastSnap = serialize(rows, n);   // 以读回后的现状为基线，tick 只有真变才写
    // 会话级状态（页签 / 折叠掩码）从同一文件里读回
    if (!txt.empty()) {
        size_t pos = 0;
        while (pos < txt.size()) {
            size_t eol = txt.find('\n', pos);
            if (eol == std::string::npos) eol = txt.size();
            std::string line = txt.substr(pos, eol - pos);
            pos = eol + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = line.substr(0, eq);
            unsigned long long val = std::strtoull(line.c_str() + eq + 1, nullptr, 10);
            int page = -1;
            char rid[64] = {0};
            if (std::sscanf(key.c_str(), "%63[^.].tab", rid) == 1) {
                g_sess[rid].tab = (int)val;
            } else if (std::sscanf(key.c_str(), "%63[^.].fs", rid) == 1) {
                g_sess[rid].fsMode = (int)val;
            } else if (std::sscanf(key.c_str(), "%63[^.].twocol", rid) == 1) {
                g_sess[rid].fsTwoCol = (int)val;
            } else if (std::sscanf(key.c_str(), "%63[^.].scroll%d", rid, &page) == 2 && page >= 0 && page < MAX_PAGES) {
                g_sess[rid].scroll[page] = std::atof(line.c_str() + eq + 1);
            } else if (std::sscanf(key.c_str(), "%63[^.].collapsed%d", rid, &page) == 2 && page >= 0 && page < MAX_PAGES) {
                g_sess[rid].collapsed[page] = val;
            } else if (std::sscanf(key.c_str(), "%63[^.].secCollapsed%d", rid, &page) == 2 && page >= 0 && page < MAX_PAGES) {
                g_sess[rid].secCollapsed[page] = val;
            }
        }
    }
    UI_LOG_INFO("settings: boot %d key(s) from %s (frameMode=%d uiCap=%d)",
                applied, kFile, g_uiCtx.frameMode(), wx::shared::fps::state().uiCap);
}

// 渲染进窗口前把上次的页签 / 折叠掩码写回 State
void restoreSession(const char* rid, int& tab, uint64_t* collapsed, uint64_t* sec, int pageCount,
                    int& fsMode, bool& fsTwoCol, float* scrollByPage) {
    fsMode = 0;
    fsTwoCol = false;
    for (int p = 0; p < MAX_PAGES; ++p) scrollByPage[p] = 0.0f;
    if (!rid) return;
    auto it = g_sess.find(rid);
    if (it == g_sess.end()) return;
    if (it->second.tab >= 0 && it->second.tab < pageCount) tab = it->second.tab;
    fsMode = it->second.fsMode;
    fsTwoCol = it->second.fsTwoCol != 0;
    for (int p = 0; p < pageCount && p < MAX_PAGES; ++p) {
        collapsed[p] = it->second.collapsed[p];
        sec[p] = it->second.secCollapsed[p];
        scrollByPage[p] = it->second.scroll[p];
    }
}

// 每帧把当前页签 / 折叠掩码记进会话（落盘由 tick 静默后写一次）
void rememberSession(const char* rid, int tab, const uint64_t* collapsed,
                     const uint64_t* sec, int pageCount) {
    if (!rid) return;
    Session& s = g_sess[rid];
    s.tab = tab;
    for (int p = 0; p < pageCount && p < MAX_PAGES; ++p) {
        s.collapsed[p] = collapsed[p];
        s.secCollapsed[p] = sec[p];
    }
}

// 每帧记当前全屏形态 / 双列开关 / 当前页滚动位置（滚动位置按页存）
void rememberView(const char* rid, int fsMode, bool fsTwoCol, float scrollY) {
    if (!rid) return;
    Session& s = g_sess[rid];
    s.fsMode = fsMode;
    s.fsTwoCol = fsTwoCol ? 1 : 0;
    if (s.tab >= 0 && s.tab < MAX_PAGES) s.scroll[s.tab] = scrollY;
}

// 每帧比对（由设置页 render 传进来的行表）：值变了就记时间，静默够久才写一次
void tick(const Row* rows, int n, const char* rid, int tab,
          const uint64_t* collapsed, const uint64_t* sec, int pageCount,
          int fsMode, bool fsTwoCol, float scrollY) {
    if (!g_loaded) boot();
    if (AppManager::current() == nullptr || AppManager::current() != g_owner) return;   // 子应用不抢写
    rememberSession(rid, tab, collapsed, sec, pageCount);
    rememberView(rid, fsMode, fsTwoCol, scrollY);
    const std::string snap = serialize(rows, n);
    const double t = nowSec();
    if (snap != g_lastSnap) { g_lastSnap = snap; g_dirty = true; g_lastChange = t; return; }
    if (!g_dirty) return;                     // 没改过：不写盘
    if (t - g_lastChange < kQuietSec) return;  // 还在拖：等松手
    if (writeSettings(snap)) {
        g_dirty = false;
        g_lastWrite = t;
    }
}

// 退出前强制落盘：不等静默窗口，避免"改完立刻关窗口"丢最后一次
void flush() {
    if (AppManager::current() == nullptr) return;   // 应用已销毁：g_uiCtx 悬空，不读不写
    Row rows[MAX_ROWS];
    State st;
    const int n = buildPlayerRows(rows, st);   // 同上：全量（界面页 + 操作页）
    const std::string snap = serialize(rows, n);
    if (writeSettings(snap)) {
        g_lastSnap = snap;
        g_lastWrite = nowSec();
        g_loaded = true;
    }
}

}} // namespace gset::persist

} // namespace ui
