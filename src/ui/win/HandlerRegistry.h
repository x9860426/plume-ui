#pragma once
// ============================================================
// 窗口处理器注册表（配置驱动分发）
// 配置表中的 handlerName 在此注册：渲染 + 内容点击 + 内容hover。
// 新增窗口模块 = 实现处理器函数 + 注册一条，零引擎改动。
// 文本输入不经处理器：输入框统一走 TextInputSystem（WindowManager 成员）。
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"
#include <map>
#include <string>

namespace ui {

// 渲染：绘制窗口内容（窗口背景/标题栏/按钮/滚动条由系统统一处理）
using WinRenderFunc = void(*)(RenderDevice* dev, WindowInstance& win, float alpha);
// 内容点击：返回 true = 已消费（命中列表行/按钮等）；False = 未命中（系统继续路由）
using WinClickFunc  = bool(*)(WindowInstance& win, const Vec2& m);
// 内容 hover：更新模块内 hover 态
using WinHoverFunc  = void(*)(WindowInstance& win, const Vec2& m);
// 内容拖拽：click 返回 true 后的鼠标移动（滑条/SV区等跨帧拖动，系统转发）
using WinDragFunc   = void(*)(WindowInstance& win, const Vec2& m);
// 内容释放：拖拽结束（系统转发，复位模块内拖拽标志）
using WinReleaseFunc = void(*)(WindowInstance& win, const Vec2& m);
// 滚轮：鼠标悬停窗口内容时的滚轮事件（下拉列表等模块内自绘滚动容器）；
// 返回 true = 已消费（不穿透到主界面/区域系统）
using WinWheelFunc  = bool(*)(WindowInstance& win, const Vec2& m, float delta);
// 逻辑更新：每帧 render 之前由 LayerStack 统一调用（宿主 dt，已钳 0~0.1s）。
// 动画/弹簧/计时一律走这里，模块禁止自建 steady_clock 或自带 dt 上限。
using WinUpdateFunc = void(*)(WindowInstance& win, float dt);
// 悬浮球自绘：win.ball.custom = true 时由 LayerStack::renderBall 调过来（只画视觉；
// 层级/命中/贴边半隐藏仍归引擎）。引擎不认识任何业务名，靠这条声明位转交。
using WinBallFunc   = void(*)(RenderDevice* dev, WindowInstance& win, float alpha);
// 右键按下（上下文菜单）：返回 true = 已消费。系统只调这一下（不转发 drag/release、
// 不 bringToFront、不 blurAll），业务在这里弹自己的菜单窗。
using WinRightClickFunc = bool(*)(WindowInstance& win, const Vec2& m);
// 「焦点内容」语义动作（剪辑板 / 字号）：系统只报动作码，业务自己判断有没有目标。
//   0=复制 1=剪切 2=粘贴 3=字号+ 4=字号-
// 返回 true = 已消费（系统据此吞掉本帧字符流）。
// 为什么是动作码而不是按键：系统不该把 Ctrl+哪个键的语义塞给业务，业务也不该自己去读键盘；
// 由系统把「Ctrl+C 且没有文本框焦点」翻译成 action=0，交给最上层窗的处理器决定要不要接。
using WinClipActionFunc = bool(*)(WindowInstance& win, int action);
// 点击落在「本窗矩形之外」（点外部关闭收窗之前，先问处理器一次）。
//   返回 true = 这次外部点击归我处理：系统不关这枚窗，也不再派发别的。
//   没注册 / 返回 false = 照旧按 CLOSE_OUTSIDE_CLICK 关窗。
// 用途：背包窗「手上捏着东西时点窗外 = 把手里的东西丢掉」——业务判定不能写进系统层。
using WinOutsideClickFunc = bool(*)(WindowInstance& win, const Vec2& m);
// 触屏「长按」：按住不动超过系统阈值时长才触发（计时归系统，业务不自己攒时间）。
//   触发后这次松手不再补发点击（长按已经消费了这次按下）；返回 true = 已处理。
using WinLongPressFunc = bool(*)(WindowInstance& win, const Vec2& m);

// 【必须成对注册 drag + release 的场景】
//   内容里有滑条 / 色板 / SV 区 / 可拖拽分割线等"按下后继续拖动"的控件：
//   只注册 click 会出现「点一下能改值、按住拖动没反应」。系统只有在 click
//   返回 true（命中并消费）后才把后续鼠标移动转发给 drag，松手转发给
//   release；缺 release 则拖拽标志无法复位（下一次移动会继续改值）。
//   纯按钮/列表类窗口只需 render + click + hover。
struct WinHandler {
    WinRenderFunc  render = nullptr;
    WinClickFunc   click = nullptr;
    WinHoverFunc   hover = nullptr;
    WinDragFunc    drag = nullptr;     // 可选：内容拖拽
    WinReleaseFunc release = nullptr;  // 可选：拖拽释放
    WinWheelFunc   wheel = nullptr;    // 可选：滚轮（下拉列表滚动等）
    WinUpdateFunc  update = nullptr;   // 可选：逻辑更新（宿主 dt；动画/弹簧唯一时间源）
    WinRightClickFunc rightClick = nullptr;  // 可选：右键按下（上下文菜单；追加字段，禁止插到前面）
    // 可选：语义动作（追加字段，禁止插到前面）。0/1/2=复制/剪切/粘贴 3/4=字号±
    // 5=保存当前内容 6=打开内容（Ctrl+S / Ctrl+O；系统只报码，业务自己决定存什么）
    WinClipActionFunc clipAction = nullptr;
    // 可选：悬浮球自绘（追加字段，禁止插到前面）。只有 win.ball.custom=true 的窗口会走到
    WinBallFunc ball = nullptr;
    // 可选：点击落在窗外时先问一次（追加字段，禁止插到前面）。返回 true = 处理器吃掉这次点击
    WinOutsideClickFunc outsideClick = nullptr;
    // 可选：触屏长按（追加字段，禁止插到前面）。只在「按下落在滚轮容器里、手指没动过」时触发
    WinLongPressFunc longPress = nullptr;
};

class HandlerRegistry {
public:
    void registerHandler(const char* name, const WinHandler& h) { funcs_[name] = h; }
    const WinHandler* find(const char* name) const {
        auto it = funcs_.find(name);
        return it != funcs_.end() ? &it->second : nullptr;
    }
private:
    std::map<std::string, WinHandler> funcs_;
};

extern HandlerRegistry g_handlers;

void RegisterAllWindowHandlers();
void RegisterBusinessHandlers();

} // namespace ui