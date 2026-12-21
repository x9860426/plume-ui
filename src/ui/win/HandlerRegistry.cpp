// AI生成
#include "HandlerRegistry.h"
#include "WinHandlers.h"

namespace ui {

// 处理器注册表唯一定义（key = 配置表 handlerName，配置驱动分发）
HandlerRegistry g_handlers;

// ============================================================
// 注册全部窗口处理器（引擎初始化时调用一次）
// 新增窗口模块 = 配置表加条目 + 这里加一行注册，零引擎改动
// ============================================================
void RegisterAllWindowHandlers() {
    // 警告（warning）
    g_handlers.registerHandler("handler_warning", {
        renderWarning, clickWarning, hoverWarning });

    // 退出确认（exit_confirm；自注册，层级同警告模板 LAYER_GLOBAL）
    g_handlers.registerHandler("handler_exit_confirm", {
        renderExitConfirm, clickExitConfirm, hoverExitConfirm });

    // 未保存确认（file_confirm；文件内容标签关标签前问「保存/不保存/取消」）
    g_handlers.registerHandler("handler_file_confirm", {
        renderFileConfirm, clickFileConfirm, hoverFileConfirm });

    // 页面库卡片管理（【页面】页·「悬浮窗」分类）——
    //   page_rename  改名浮窗（update：首次进入塞当前名并聚焦输入框）
    //   page_delete  删除确认（删除按钮连点两次才执行）
    //   page_menu    卡片右键菜单（内部走通用 ctxmenu，与 file_menu 同一套画法）
    {
        WinHandler h;
        h.render = pageops::renderPageRename;
        h.click  = pageops::clickPageRename;
        h.hover  = pageops::hoverPageRename;
        h.update = pageops::updatePageRename;
        g_handlers.registerHandler("handler_page_rename", h);
    }
    g_handlers.registerHandler("handler_page_delete", {
        pageops::renderPageDelete, pageops::clickPageDelete, pageops::hoverPageDelete });
    g_handlers.registerHandler("handler_page_menu", {
        pageops::renderPageMenu, pageops::clickPageMenu, pageops::hoverPageMenu });

    // 图标选择悬浮窗（icon_pick；属性面板槽位【选…】打开，选中写回槽位）
    g_handlers.registerHandler("handler_icon_pick", {
        iconpick::renderIconPick, iconpick::clickIconPick, iconpick::hoverIconPick,
        iconpick::dragIconPick, iconpick::releaseIconPick,
        iconpick::wheelIconPick, iconpick::updateIconPick });

    // 运行时页面窗（ui_page；ui.page(id) 打开，页面表 .lua → 与编辑器同源绘制）
    g_handlers.registerHandler("handler_ui_page", {
        renderUIPage, clickUIPage, hoverUIPage });

    // Lua 注册窗口（handler_lua_window；ui.window.register 注册，页面表驱动渲染）
    g_handlers.registerHandler("handler_lua_window", {
        renderLuaWindow, clickLuaWindow, hoverLuaWindow });

    // 游戏菜单（game_menu）/ 运行状态角标（game_hud）随游戏内核删除
    // （2026-11-17）：它们是 3D 世界底页的产物，UI 引擎不再进入世界。

    // 设置（settings / about 各自处理器名，配置表驱动变体）
    g_handlers.registerHandler("handler_settings", {
        renderSettings, clickSettings, hoverSettings, dragSettings, releaseSettings,
        nullptr, updateGameSettings });
    g_handlers.registerHandler("handler_about", {
        renderAbout, clickSettings, hoverSettings, nullptr, nullptr });

    // 停靠（dock_lr / dock_tb 共用）
    g_handlers.registerHandler("handler_dock", {
        renderDock, clickDock, hoverDock });

    // 调试（debug，可多实例）
    g_handlers.registerHandler("handler_debug", {
        renderDebug, clickDebug, hoverDebug });


    // 调试设置（debug_settings；F2，与设置同款侧边导航大窗：运行/渲染/环境 + 层级沙盘）
    g_handlers.registerHandler("handler_debug_settings", {
        renderDebugSettings, clickDebugSettings, hoverDebugSettings,
        dragDebugSettings, releaseDebugSettings, wheelDebugSettings });

    // 开发面板、查看面板、模组页、新建、沙盘设置 → 业务侧注册（WinHandlers_BusinessConfig.cpp）

    // 文件操作上下文菜单（file_menu；只交回选择，不自己动标签/磁盘）
    g_handlers.registerHandler("handler_file_menu", {
        renderFileMenu, clickFileMenu, hoverFileMenu });

    // 开发者工具·设置不再是独立窗：画在模组页右侧内容区（见 WinHandlers_ModPage.cpp）

    // 「新建」浮窗、沙盘设置 → 业务侧注册（WinHandlers_BusinessConfig.cpp）

    // 层级设置**不是窗口**（2026-11-24 用户口径「不创建悬浮窗显示右边，类似下拉按钮打开的选项」）：
    //   它是布局页右上【层级】钮拉出的下拉面板，画在模组页内部，见 LayerSetPanel.cpp。

    // 模组·详细编辑页**不再注册**：它不是窗口（2026-11-24 用户口径「我要求一个悬浮窗」），
    // 已并进 mod_page 内部一页，由模组页的处理器直接转调（见 WinHandlers_ModPage.cpp）。

    // 颜色选择器（color_picker；R/G/B/Alpha/Hex 精确输入走 TextInputSystem）
    g_handlers.registerHandler("handler_color_picker", {
        renderColorPicker, clickColorPicker, hoverColorPicker,
        dragColorPicker, releaseColorPicker });

    // 图片编辑器（image_editor；画板+色彩调整+画笔+旋转翻转+撤销重做）
    g_handlers.registerHandler("handler_image_editor", {
        renderImageEditor, clickImageEditor, hoverImageEditor,
        dragImageEditor, releaseImageEditor });

    // 主题工作室（theme_studio；wheel = 下拉列表滚动）
    g_handlers.registerHandler("handler_theme_studio", {
        renderThemeStudio, clickThemeStudio, hoverThemeStudio,
        dragThemeStudio, releaseThemeStudio, wheelThemeStudio });

    // 侧边设置（side_settings）
    g_handlers.registerHandler("handler_side_settings", {
        renderSideSettings, clickSideSettings, hoverSideSettings });

    // 数字键盘（keypad_numeric；按键输入 0-9 . -）
    g_handlers.registerHandler("handler_keypad_numeric", {
        renderKeypadNumeric, clickKeypadNumeric, hoverKeypadNumeric });

    // 身份证输入器（keypad_idcard；0-9 X + 退格）
    g_handlers.registerHandler("handler_keypad_idcard", {
        renderKeypadIdcard, clickKeypadIdcard, hoverKeypadIdcard });

    // 分割器测试（splitter_demo；drag/release = 分割条拖拽写值）
    g_handlers.registerHandler("handler_splitter", {
        renderSplitterDemo, clickSplitterDemo, hoverSplitterDemo,
        dragSplitterDemo, releaseSplitterDemo });

    // 背包、创建世界、游戏设置 → 业务侧注册（WinHandlers_BusinessConfig.cpp）

    // 沙盘测试（sandbox_demo；滚轮=缩放，左键拖拽=平移）
    g_handlers.registerHandler("handler_sandbox", {
        renderSandboxDemo, clickSandboxDemo, hoverSandboxDemo,
        dragSandboxDemo, releaseSandboxDemo, wheelSandboxDemo });

    // 悬浮球测试（ball_demo；窗口自带悬浮球按钮，可收成球 / 点击球展开）
    g_handlers.registerHandler("handler_ball_demo", {
        renderBallDemo, clickBallDemo, hoverBallDemo });

    // HUD 布局编辑器（handler_hud_layout）随体素世界的 hud:hotbar 一并剥离（Plume-UI 移植）。

    // 3D 倾斜页面（tilt_page；2D 模拟 3D，参考引擎 Plume-UI 移植）
    // update 由 LayerStack::updateAll 每帧统一调用（宿主 dt），render 内不再自建时钟。
    g_handlers.registerHandler("handler_tilt_page", {
        tiltpage::renderTiltPage, tiltpage::clickTiltPage, tiltpage::hoverTiltPage,
        tiltpage::dragTiltPage, tiltpage::releaseTiltPage, nullptr,
        tiltpage::updateTiltPage });

    // 创建世界、游戏设置 → 业务侧注册（WinHandlers_BusinessConfig.cpp）

    // 文字卡片（版权/支持/公告/下载/开源协议/言论规范共用一套绘制与交互）
    g_handlers.registerHandler("handler_text_card", {
        renderTextCard, clickTextCard, hoverTextCard });
    g_handlers.registerHandler("handler_ui_engine", {
        renderUiEngineSettings, clickUiEngineSettings, hoverUiEngineSettings,
        dragUiEngineSettings, releaseUiEngineSettings, wheelUiEngineSettings });
}

} // namespace ui