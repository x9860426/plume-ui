// AI生成
#include "HandlerRegistry.h"
#include "WinHandlers.h"
#include "../screen/Screen.h"   // 分割线右键菜单 screen_menu（ctxmenu 转发：screenMenuRender/Click/Hover）

namespace ui {

// 处理器注册表唯一定义（key = 配置表 handlerName，配置驱动分发）
HandlerRegistry g_handlers;

// ============================================================
// 注册全部窗口处理器（引擎初始化时调用一次）
// 新增窗口模块 = 配置表加条目 + 这里加一行注册，零引擎改动
// ============================================================
void RegisterAllWindowHandlers() {
    // 模板窗（备份原样还原的真实处理器）
    { WinHandler h; h.render = renderDock; h.click = clickDock; h.hover = hoverDock; g_handlers.registerHandler("handler_dock", h); }
    { WinHandler h; h.render = renderDebug; h.click = clickDebug; h.hover = hoverDebug; g_handlers.registerHandler("handler_debug", h); }
    { WinHandler h; h.render = renderSideSettings; h.click = clickSideSettings; h.hover = hoverSideSettings; g_handlers.registerHandler("handler_side_settings", h); }
    { WinHandler h; h.render = renderBallDemo; h.click = clickBallDemo; h.hover = hoverBallDemo; g_handlers.registerHandler("handler_ball_demo", h); }
    { WinHandler h; h.render = tiltpage::renderTiltPage; h.click = tiltpage::clickTiltPage; h.hover = tiltpage::hoverTiltPage;
      h.drag = tiltpage::dragTiltPage; h.release = tiltpage::releaseTiltPage; h.update = tiltpage::updateTiltPage;
      g_handlers.registerHandler("handler_tilt_page", h); }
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
    //   page_menu    卡片右键菜单（内部走通用 ctxmenu）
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

    // 分割线右键菜单（screen_menu；命中分割线右键弹出，内部走通用 ctxmenu）
    g_handlers.registerHandler("handler_screen_menu", {
        screen::screenMenuRender, screen::screenMenuClick, screen::screenMenuHover });

    // 图标选择悬浮窗（icon_pick；属性面板槽位【选…】打开，选中写回槽位）
    g_handlers.registerHandler("handler_icon_pick", {
        iconpick::renderIconPick, iconpick::clickIconPick, iconpick::hoverIconPick,
        iconpick::dragIconPick, iconpick::releaseIconPick,
        iconpick::wheelIconPick, iconpick::updateIconPick });

    // 运行时页面窗（ui_page；编辑器左下【演示】的内存层表预览走这里，页面表 .lua → 与编辑器同源绘制）
    g_handlers.registerHandler("handler_ui_page", {
        renderUIPage, clickUIPage, hoverUIPage, dragUIPage, releaseUIPage });


    // 调试设置（debug_settings；F2，与设置同款侧边导航大窗：运行/渲染/环境 + 层级沙盘）
    g_handlers.registerHandler("handler_debug_settings", {
        renderDebugSettings, clickDebugSettings, hoverDebugSettings,
        dragDebugSettings, releaseDebugSettings, wheelDebugSettings });

    // 开发面板、查看面板、模组页、新建、沙盘设置 → 业务侧注册（WinHandlers_BusinessConfig.cpp）

    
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

    
    // 数字键盘（keypad_numeric；按键输入 0-9 . -）
    g_handlers.registerHandler("handler_keypad_numeric", {
        renderKeypadNumeric, clickKeypadNumeric, hoverKeypadNumeric });

    // 背包、创建世界、游戏设置 → 业务侧注册（WinHandlers_BusinessConfig.cpp）
}

} // namespace ui