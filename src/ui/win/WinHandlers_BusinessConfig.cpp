// AI生成
#include "WindowConfig.h"
#include "HandlerRegistry.h"
#include "WinHandlers.h"
#include "UiHotkeys.h"
#include "LayerStack.h"
#include "WindowManager.h"
#include "../screen/ScreenFloatWin.h"   // P2.3：悬浮窗 "screen_float" 内容区=Screen（动态配置 + 处理器）
#include "../focus/FocusManager.h"       // P3.1：统一焦点管理器（Tab/Shift+Tab 遍历 + Enter/Space 激活）
#include "../undo/UndoStack.h"           // P3.4：统一命令栈（Ctrl+Z 撤销 / Ctrl+Y 重做）

#include "../../app/AppWindow.h"
#include "../../core/Log.h"

namespace ui {

namespace {

bool toggleWindow(const char* configId, const char* label) {
    if (auto* w = g_layerStack.findWindowByConfig(configId)) {
        g_layerStack.closeWindow(w->id);
        UI_LOG_INFO("business hotkey: close %s window", label);
        return true;
    }
    g_winMgr.openWindow(configId);
    UI_LOG_INFO("business hotkey: open %s window", label);
    return true;
}

} // namespace

static void RegisterBusinessWindowConfigs() {
    // 设置（F4）：无标题栏 + 单指整窗拖动（行间空白/标签上按下拖动即移窗，
    // 落在滑条/按钮上仍归控件。）触屏单指、双指都能移。
    // 设置窗：居中对话框（ANCHOR_CENTER），禁止移动 —— 不声明 WIN_DRAGGABLE，
    // 移动闸门（applyWindowMove / 3.4 / 标题栏）一律拒绝（用户口径 2026-12-08）。
    RegisterWindowConfig({ "game_settings", "设置",
      WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_SIDE_TABS | WIN_HAS_CLOSE,
      713, 486, 583, 421, CLOSE_BUTTON_ONLY, 0, "handler_game_settings", 80,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER, u8"F4 开关；ESC 也可关" });


    // 资源数据窗（2026-12-14）：设置页「外观」「字体」两组的「打开数据窗」按钮弹出。
    // 与进阶光影·数据同骨架、同关法（点窗外也关）；一个实现 WinHandlers_AssetData.cpp 供两扇窗用。
    // 层级/绑定：设置窗本身是 LAYER_DEV 且不绑页面（主页也能开），所以这两扇窗同层、不绑页面
    // ——否则从主页进设置时，绑页面的窗会被页面隐藏规则一起收掉（开了看不见）。
    RegisterWindowConfig({ "theme_data", "外观·数据",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_AUTO_ZORDER | WIN_HAS_CLOSE,
      560, 380, 420, 260, CLOSE_OUTSIDE_CLICK, 0, "handler_theme_data", 0,
      {12,12,12,12}, LAYER_DEV, false, 32.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 245.0f, 13.0f, 22.0f, ANCHOR_CENTER,
      u8"设置→外观→「打开数据窗」；点一行即更换 · × 删文件 · 导入/导出/改昵称；点窗外 / × 关" });

    RegisterWindowConfig({ "font_data", "字体·数据",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_AUTO_ZORDER | WIN_HAS_CLOSE,
      560, 380, 420, 260, CLOSE_OUTSIDE_CLICK, 0, "handler_font_data", 0,
      {12,12,12,12}, LAYER_DEV, false, 32.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 245.0f, 13.0f, 22.0f, ANCHOR_CENTER,
      u8"设置→字体→「打开数据窗」；点一行即更换 · × 删文件 · 导入/导出/改昵称；点窗外 / × 关" });

    RegisterWindowConfig({ "dev_panel", "开发工具条",
      WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR | WIN_AUTO_ZORDER | WIN_PAGE_BOUND |
      WIN_HUD_PANEL,
      344, 68, 50, 68, CLOSE_BUTTON_ONLY, 0, "handler_dev_panel", 0,
      {0,0,0,0}, LAYER_PLAYER, true, 68.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f, ANCHOR_FREE, u8"常驻左上角；ESC 不关（走界面入口）" });

    RegisterWindowConfig({ "view_panel", "查看",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR |
      WIN_AUTO_ZORDER | WIN_HAS_CLOSE | WIN_PAGE_BOUND,
      560, 400, 360, 260, CLOSE_BUTTON_ONLY, 0, "handler_view_panel", 0,
      {12,12,12,12}, LAYER_DEV, true, 44.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER });

    RegisterWindowConfig({ "mod_page", "开发引擎",
      WIN_FULLSCREEN | WIN_TRANSPARENT | WIN_NO_TITLE_BAR | WIN_AUTO_ZORDER |
      WIN_NO_FOCUS_RAISE | WIN_EXCLUSIVE_PAGE,
      880, 540, 700, 420, CLOSE_BUTTON_ONLY, 0, "handler_mod_page", 0,
      {0,0,0,0}, LAYER_DEV, true, 36.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER, u8"工具条「开发引擎」/ F5 打开；左侧关闭钮或 ESC 关" });

    RegisterWindowConfig({ "mod_new", "新建",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR | WIN_HAS_CLOSE | WIN_AUTO_ZORDER |
      WIN_PAGE_BOUND,
      320, 236, 280, 210, CLOSE_OUTSIDE_CLICK, 0, "handler_mod_new", 0,
      {10,10,10,10}, LAYER_DEV, true, 36.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER, u8"开发引擎页【+】打开；三个入口暂未开放" });

    // 宽屏首次提示（handler_wide_hint）：设备比例 >16:9 时首次进游戏告知
    // 「已把界面缩放设为 120%」，两个按钮：同意 / 不同意（改回原档）。
    // 警告层级 + 模态：压在所有窗上面，外部点击被遮罩吸收，只能点按钮。
    RegisterWindowConfig({ "wide_hint", "屏幕比例提示",
      WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      460, 260, 460, 260, CLOSE_MODAL, 0, "handler_wide_hint", 140,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER });

    RegisterWindowConfig({ "ui_float", "沙盘设置",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_SIDE_TABS | WIN_HAS_CLOSE,
      560, 360, 480, 320, CLOSE_BUTTON_ONLY, 0, "handler_ui_float", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER, u8"布局页左上【设置】：辅助线 / 画幅 / 演示页" });
}

void RegisterBusinessHandlers() {
    RegisterBusinessWindowConfigs();
    screen::screenRegisterFloatingWindow();   // P2.3：登记共享窗口悬浮窗（配置 "screen_float" + handler_screen_float）


    {
        // 资源数据窗：渲染/点击/悬停 + update（行内改名提交靠 update）
        WinHandler h;
        h.render = renderThemeData; h.click = clickThemeData; h.hover = hoverThemeData;
        h.update = updateThemeData;
        g_handlers.registerHandler("handler_theme_data", h);
        WinHandler f;
        f.render = renderFontData; f.click = clickFontData; f.hover = hoverFontData;
        f.update = updateFontData;
        g_handlers.registerHandler("handler_font_data", f);
    }

    g_handlers.registerHandler("handler_wide_hint", {
        widehint::renderWideHint, widehint::clickWideHint, widehint::hoverWideHint });

    g_handlers.registerHandler("handler_dev_panel", {
        renderDevPanel, clickDevPanel, hoverDevPanel });

    g_handlers.registerHandler("handler_view_panel", {
        renderViewPanel, clickViewPanel, hoverViewPanel,
        dragViewPanel, releaseViewPanel, wheelViewPanel });

    {
        // 显式字段写法：模组页多挂一条 ball（悬浮球自绘声明位，引擎只按声明转交）
        WinHandler h;
        h.render = renderModPage;
        h.click = clickModPage;
        h.hover = hoverModPage;
        h.drag = dragModPage;
        h.release = releaseModPage;
        h.wheel = wheelModPage;
        h.update = updateModPage;
        h.rightClick = rightClickModPage;
        h.clipAction = clipActionModPage;
        h.ball = renderModPageBall;
        g_handlers.registerHandler("handler_mod_page", h);
    }

    g_handlers.registerHandler("handler_mod_new", {
        renderModNew, clickModNew, hoverModNew });

    // 新建模组（mod_create）：【模组】页网格第一张卡「新建」打开的可视化表单（名称/目录/版本/简介/16:9 预览图）。
    // 与上面那枚条目菜单同名不同窗：这枚建磁盘实体，走 modpage::modCreate 单份落地。
    // 模组是统称（用户口径 2026-12-09），表单里不再有材质包/方块包/界面包的类型三选。
    RegisterWindowConfig({ "mod_create", "新建模组",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      460, 416, 460, 416, CLOSE_BUTTON_ONLY, 0, "handler_mod_create", 140,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 235.0f, 100.0f,
      3.0f, 30.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER });
    {
        WinHandler h;
        h.render = modcreate::renderModCreate;
        h.click  = modcreate::clickModCreate;
        h.hover  = modcreate::hoverModCreate;
        h.update = modcreate::updateModCreate;
        g_handlers.registerHandler("handler_mod_create", h);
    }

    g_handlers.registerHandler("handler_ui_float", {
        renderUIFloat, clickUIFloat, hoverUIFloat,
        dragUIFloat, releaseUIFloat, wheelUIFloat });

    g_handlers.registerHandler("handler_game_settings", {
        renderGameSettings, clickGameSettings, hoverGameSettings,
        dragGameSettings, releaseGameSettings, wheelGameSettings });
}

std::vector<KeyBinding> buildBusinessKeyTable(AppWindow* app) {
    (void)app;

    std::vector<KeyBinding> t;
    t.push_back({293 /*F4*/, KMOD_NONE,
                 [] { return toggleWindow("game_settings", "settings"); }, KSCOPE_ALL, {},
                 "业务：F4 设置窗（界面 / 操作两页：外观·字体·窗口·控件风格·渲染·线程 / 触屏·键鼠），跨内容页"});
    // F5：开发引擎（可视化模组编辑器）——直接开关 mod_page，不再切沙盒底页（世界已剥离）
    t.push_back({294 /*F5*/, KMOD_NONE,
                 [] { return toggleWindow("mod_page", "mod_page"); }, KSCOPE_ALL, {},
                 "业务：F5 开关可视化编辑页（开发引擎 / mod_page）"});
    // F6：文件读取和修改（软件层级的 Lua 窗，core 层脚本注册；替代系统文件对话框入口）
    t.push_back({295 /*F6*/, KMOD_NONE,
                 [] { return toggleWindow("file_edit", "file_edit"); }, KSCOPE_ALL, {},
                 "业务：F6 文件读取和修改窗（选/读/改/存，路径夹在工程目录内）"});
    // P3.1：统一焦点链（《UI骨架规范》§7.4 全条落地）—— 全局档（KSCOPE_ALL 必填 reason）；
    // 文本输入有焦点时 KeyRouter 整链让位（route 第 0 条）→ 字符/光标/Esc 仍归输入框。
    // 焦点遍历范围：当前页 Space 内可聚焦控件（底主 Screen 各 Area）→ 悬浮窗控件 / 旧悬浮窗整窗 → 环回。
    t.push_back({258 /*Tab*/, KMOD_NONE,
                 [] { return focus::stepActive(1); }, KSCOPE_ALL, {},
                 "P3 焦点链：Tab 遍历可聚焦控件（当前页 Space 控件 → 悬浮窗控件/整窗 → 环回）"});
    t.push_back({258 /*Tab*/, KMOD_SHIFT,
                 [] { return focus::stepActive(-1); }, KSCOPE_ALL, {},
                 "P3 焦点链：Shift+Tab 反向遍历可聚焦控件"});
    t.push_back({257 /*Enter*/, KMOD_NONE,
                 [] { return focus::activateActive(); }, KSCOPE_ALL, {},
                 "P3 焦点链：Enter 激活当前焦点控件（属性开关切换 / 3D 视口复位 / 悬浮窗置顶）"});
    t.push_back({32 /*Space*/, KMOD_NONE,
                 [] { return focus::activateActive(); }, KSCOPE_ALL, {},
                 "P3 焦点链：Space 激活当前焦点控件（同 Enter）"});
    // P3.4 撤销/重做（统一命令栈 undo::svc()；文本输入有焦点时由 KeyRouter 第 0 条让位给输入框）
    t.push_back({90 /*Z*/, KMOD_CTRL,
                 [] { return undo::svc().undo(); }, KSCOPE_ALL, {},
                 "P3.4 撤销 Ctrl+Z（属性开关 / 视角复位 / 布局拖比例·拆分·合并·最大化）"});
    t.push_back({89 /*Y*/, KMOD_CTRL,
                 [] { return undo::svc().redo(); }, KSCOPE_ALL, {},
                 "P3.4 重做 Ctrl+Y（撤销栈的反向）"});
    t.push_back({90 /*Z*/, (uint32_t)(KMOD_CTRL | KMOD_SHIFT),
                 [] { return undo::svc().redo(); }, KSCOPE_ALL, {},
                 "P3.4 重做 Ctrl+Shift+Z（部分笔记本键盘无 Y 键）"});
    return t;
}

} // namespace ui
