#pragma once
// ============================================================
// Plume-UI · 统一焦点管理器（P3.1；《UI骨架规范》§7.4 全条落地）
//
// 职责：
//   · 控件级焦点遍历：向底主 Screen 的每个可见 Area 的 Space 收集可聚焦控件（SpaceType::collectFocus），
//     再收各悬浮窗（Screen 型宿主由 provider 收集其 Area 控件；旧悬浮窗整窗作为一个焦点节点）
//   · 跨悬浮窗 / 多宿主：底 Space 控件 → 悬浮窗控件 / 整窗 → 环回，一份焦点（FocusRef{host,area,key}）
//   · 激活：Enter / Space → SpaceType::focusActivate（开关 / 视口复位等）或旧悬浮窗 bringToFront
//   · 鼠标焦点跟随点击：ScreenArea 点击命中可聚焦控件即成为焦点
//   · 渲染：焦点环统一画在悬浮窗层之上（AppWindow::frame ④ 之前调 focus::render）
//   · 宿主关闭：forgetHost(hostId) 摘 provider + 清该宿主焦点（ScreenFloatWin 析构调）
// 宿主 provider：Screen 型悬浮窗（screen_float）在 ensureInit 里 registerHostFocus(win.id, collect, activate)；
//   主 Screen（host=0）内置，不需要登记。
// 显式 service：进程唯一（见《UI骨架规范》§2；FocusManager.cpp svc() 进白名单）。
// ============================================================
#include "../screen/ScreenTypes.h"
#include <string>
#include <vector>

namespace ui {
class RenderDevice;
namespace screen { struct Area; struct Screen; }

namespace focus {

struct FocusItem {
    int host = 0;              // 0 = 底内容层主 Screen；>0 = 悬浮窗实例 id（WindowInstance.id）
    int area = -1;             // 该宿主 Screen 下的 Area id（-1 = 整窗节点）
    std::string key;           // 控件 key（Area 内唯一）或 "window"
    std::string label;         // 显示 / 日志名
    Rect rect;                 // 屏幕绝对坐标（窗口客户区逻辑像素；与 PointerEvent.pos 同口径）
    bool isWindow = false;     // true = 旧悬浮窗整窗节点（无 Screen 内容的悬浮窗）
};

struct FocusRef {
    int host = -1;
    int area = -1;
    std::string key;
};

using CollectFn  = void (*)(int hostId, std::vector<FocusItem>& out);
using ActivateFn = bool (*)(int hostId, const char* key, int area);

// ---- 宿主 provider（Screen 型悬浮窗登记；主 Screen host=0 内置）----
void registerHostFocus(int hostId, CollectFn collectFn, ActivateFn activateFn);
void unregisterHostFocus(int hostId);
void forgetHost(int hostId);          // 摘 provider + 清该宿主焦点 + 从快照剔除

// ---- 键盘链动作（KeyRouter Tab / Shift+Tab / Enter / Space 入口）----
bool step(int delta);                 // 遍历全部可见可聚焦项，循环移动焦点
bool activate();                      // 激活当前焦点项（返回是否接住）
void clear();
void refresh();                       // 重新收集快照（step/activate/render/logState 内部自动调）
void logState(const char* tag);       // 诊断：[focus] tag: items=N current=host:area:key + 逐项明细
std::string describe();               // "host:area:key"（无焦点 = "(none)"）
bool stepActive(int delta);
bool activateActive();
const FocusRef& current();

// ---- 鼠标：焦点跟随点击（ScreenArea 按下时由 ScreenSystem 调）----
void focusAtPointer(int hostId, screen::Area& a, const Vec2& pos);   // pos = 屏幕绝对（逻辑像素）

// ---- 渲染：焦点环（AppWindow 帧内悬浮窗层之后、toast 之前调）----
void render(RenderDevice* dev, float scale);

// ---- 供 Screen 型宿主 provider 复用 ----
void collectScreenItems(screen::Screen& scr, int hostId, std::vector<FocusItem>& out);
bool activateScreenItem(screen::Screen& scr, int areaId, const char* key);

} // namespace focus
} // namespace ui