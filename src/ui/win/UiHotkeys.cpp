// AI生成
// UI 层热键表实现（声明见 UiHotkeys.h）
#include "UiHotkeys.h"

#include "LayerStack.h"
#include "WindowManager.h"

#include <cstring>

#include "../Theme.h"
#include "../../app/AppWindow.h"
#include "../../core/Log.h"

namespace ui {

namespace {

bool toggleWindow(const char* configId, const char* label) {
    if (auto* w = g_layerStack.findWindowByConfig(configId)) {
        g_layerStack.closeWindow(w->id);
        UI_LOG_INFO("ui hotkey: close %s window", label);
        return true;
    }
    g_winMgr.openWindow(configId);
    UI_LOG_INFO("ui hotkey: open %s window", label);
    return true;
}

bool closeTopWindow() {
    auto wins = g_layerStack.allWindows();
    if (wins.empty()) return false;
    for (auto it = wins.rbegin(); it != wins.rend(); ++it) {
        WindowInstance* w = *it;
        if (!w || w->disposed) continue;
        const WindowConfig* cfg = w->config();
        const std::string cfgId = (cfg && cfg->id) ? cfg->id : "";
        if (cfgId == "dev_panel") continue;
        UI_LOG_INFO("ui hotkey: esc -> close top window %d", w->id);
        g_layerStack.closeWindow(w->id);
        return true;
    }
    return false;
}

} // namespace

std::vector<KeyBinding> buildUiKeyTable(AppWindow* app) {
    (void)app;

    std::vector<KeyBinding> t;
    t.push_back({291 /*F2*/, KMOD_NONE,
                 [] { return toggleWindow("debug_settings", "debug_settings"); }, KSCOPE_ALL, {},
                 "UI：F2 调试设置窗（层级维护页：警告/软件/底悬浮窗/底 四栏 + 沙盘）"});
    // F3 主题循环已删（2026-12-05 用户拍板）：换风格统一走 F4 设置页「外观 · 风格」下拉，
    // 选择即生效、并随 ui_settings.txt 落盘，重启读回。快捷键不再提供第二入口。
    t.push_back({300 /*F11*/, KMOD_NONE,
                 [] {
                     if (AppWindow* a = currentApp()) a->window().toggleFullscreen();
                     return true;
                 }, KSCOPE_ALL, {},
                 "UI：F11 全屏/窗口切换（与设置窗全屏开关同一状态源）"});
    t.push_back({256 /*Esc*/, KMOD_NONE,
                 [] { return closeTopWindow(); }, KSCOPE_ALL, {},
                 "UI：Esc 关最上层悬浮窗"});
    // F8 临时验收热键已删（2026-12-14 用户拍板「测试全部删除」「没问题，F8删除」）：
    // 居中提示与悬浮式文本的位置/观感都已验收，快捷键不再留验收入口；
    // 系统接口 ui::showToastCentered / ui::floatText 保留，由需要的业务直接调用。
    return t;
}

} // namespace ui
