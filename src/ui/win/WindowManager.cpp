// AI生成
#include "WindowManager.h"
#include "UiContext.h"
#include "HandlerRegistry.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "SplitterSystem.h"
#include "SliderSystem.h"
#include "SandboxSystem.h"
#include "WindowButtons.h"
#include "WindowConfig.h"
#include "WinControls.h"      // wctl::grab：控件抓取区（触摸仲裁：滑条/步进器按下即拖）
#include "WinHandlers.h"
#include "../Element.h"
#include "UiEngineContext.h"   // appSuspendWindows()：子窗口禁悬浮窗短路判定
#include "../../platform/iface/IFileSystem.hpp"   // Ctrl+C：选中文本写系统剪贴板
#include <cstdio>

namespace ui {

// 旧全局单例 g_winMgr 已删除：多应用架构后每应用独立
// （AppFwd.h 宏转发到 AppManager 当前应用的 winMgr 成员）

// 悬浮球点击判定阈值：按下后拖动超过该距离视为"拖动"而非"点击恢复"
static constexpr float BALL_DRAG_THRESHOLD = 6.0f;

// 长按时长（秒）：按住不动到这么久就派发一次。手感常量，只此一处
static constexpr double kLongPressSec = 0.5;
// 嵌入子窗（clampWindows=false）缩放时的「不封顶」上限（够大即可，不做边界夹取）
static constexpr float kResizeNoLimit = 1.0e6f;

void WindowManager::init() {
    RegisterAllWindowHandlers();  // UI 引擎通用处理器
    RegisterBusinessHandlers();   // 业务侧处理器（窗口配置 + handler 注册）
}

void WindowManager::beginHostFrame() {
    // 帧边界复位（宿主 AppWindow::frame 帧首唯一调用点）：
    // 内容页自己调过 → 标记已置位 → 宿主补调直接跳过（零重复输入/重复绘制）；
    // 内容页没接（3D 世界页 / 将来的新页）→ 标记仍为 false → 宿主补调生效。
    // 幂等收在系统内部，扩展侧不需要知道「谁驱动了这一帧」。
    inputDrivenThisFrame_ = false;
    framedThisFrame_      = false;
}

int WindowManager::openWindow(const char* configId) {
    // 嵌入子窗（模拟底）里开的悬浮窗 → 应用层注入接口转宿主窗口那层（真悬浮窗：全窗居中/最上层/自由拖，
    // 不嵌套）；返回 -1 = 非嵌入子窗 → 走本应用自己的 layerStack
    const int hid = appEmbeddedOpenWindow(configId);
    if (hid >= 0) return hid;
    return g_layerStack.createWindow(configId);
}

int WindowManager::openWarning(const char* title, const char* msg) {
    const int hid = appEmbeddedOpenWarning(title, msg);   // 嵌入子窗：警告窗同样转宿主那层
    if (hid >= 0) return hid;
    int id = g_layerStack.createWindow("warning");
    if (WindowInstance* w = g_layerStack.findWindow(id)) {
        if (title) w->warningTitle = title;
        if (msg)   w->warningMsg = msg;
    }
    return id;
}

// ============================================================
// 帧首：全部输入路由
// ============================================================
void WindowManager::handleInput(Input& in) {
    if (inputDrivenThisFrame_) return;   // 本帧内容页已驱动 → 宿主补调跳过
    inputDrivenThisFrame_ = true;
    Vec2 m = in.mouse();
    // 帧号自增（全局单源：调试/录制序号；周期动画请用真实时间）
    g_uiCtx.frameId++;
    // 鼠标位置镜像到全局单源（调试窗「输入」页展示，参考 GetCursorPos）
    g_uiCtx.mouseX = m.x;
    g_uiCtx.mouseY = m.y;
    mouseConsumed_ = false;
    // 子窗口禁悬浮窗（allowSuspendWindows=false）：本应用内所有
    // 悬浮窗/悬浮窗/悬浮球交互全停——不消费任何输入（主界面照常）
    if (appSuspendWindows()) return;

    // ---- 统一文本输入：悬垂校验 → 字符流（Enter 提交可能改变焦点，
    //      随后的快捷键豁免判定用新状态） ----
    textInput_.validateOwners();
    textInput_.feedChars(in);

    // ---- 环形菜单悬浮球：应用内最高优先（高于窗口收拢球与面板命中）----
    // 默认禁用（测试入口）：禁用时 orbMenu_.handleInput 第一行直接返回 false，本段零影响。
    // 只在「命中球 / 展开态」时接管；接管后本次输入不再向窗口层派发
    // （输入命中唯一消费）。Esc 收起不在这里判：走 KeyRouter 统一热键表
    // （UiHotkeys.cpp 的 Esc 绑定先收 orb 再关栈顶窗）。
    if (orbMenu_.handleInput(in)) {
        mouseConsumed_ = true;
        return;
    }

    // ---- 中键（非左右键）：系统派发平移 —— 沙盘平移 / 滚轮容器平移滚内容。
    //      不派发 click、不进左键拖拽状态机、绝不移窗；未命中容器则不响应。 ----
    if (in.mousePressed(2)) {
        midDown_ = true;
        midPos_ = m;
        mouseConsumed_ = true;      // 中键按下不许再触发控件点击
        beginMidPan(m);
    }
    if (in.mouseReleased(2)) {
        midDown_ = false;
        midPos_ = m;
        endMidPan();
    }
    if (midDown_) {
        midPos_ = m;
        midPanDrag(m);
    }

    // 指针来源（手指 / 鼠标）：触屏单指在容器内要「轻点/滑动」仲裁（见 3.2.5）；
    // 整窗能否被拖动只看窗口的 WIN_DRAGGABLE（movable）标志，不另设策略字段。
    pointerTouch_ = in.lastPointerWasTouch();

    // ---- 按下（左键） ----
    if (in.mousePressed(0)) {
        mouseConsumed_ = onMousePressed(m);
    }
    // ---- 按下（右键）：上下文菜单唯一入口，不动层级/不碰文本焦点/不进拖拽状态机 ----
    if (in.mousePressed(1)) {
        mouseConsumed_ = onMouseRightPressed(m);
    }
    // ---- 释放（左键） ----
    if (in.mouseReleased(0)) {
        onMouseReleased(m);
    }
    // ---- 移动（拖拽推进 + hover 刷新） ----
    onMouseMove(m, in.mouseDown(0));

    // ---- 长按（计时归系统；业务只在 handler.longPress 里接结果） ----
    pollLongPress(m, in.mouseDown(0));

    // ---- 双指手势（触摸屏）：只喂给容器内容（沙盘平移/缩放、滚轮容器平移），
    //      外围空白不响应 —— 绝不靠双指移窗（用户口径 2026-12-08）。
    if (in.touchPanning()) {
        if (in.touchFingers() == 0) {
            endTwoFingerPan();
        } else {
            onTwoFingerPan(in.touchCentroid(), in.touchPan(), in.touchZoom());
        }
    }

    // ---- 滚轮 ----
    wheelConsumed_ = false;
    if (in.wheelDelta() != 0.0f) {
        // 修饰键旁路：340/344=Shift（左右），341/345=Ctrl（左右）——
        // handler 的 wheel 回调拿不到 Input，沙盘缩放/横移只能由系统给
        wheelCtrl_  = in.keyDown(341) || in.keyDown(345);
        wheelShift_ = in.keyDown(340) || in.keyDown(344);
        wheelConsumed_ = onWheel(m, in.wheelDelta());
    }

    // ---- 快捷键 ----
    onKeys(in);
}

// ============================================================
// 右键按下：上下文菜单派发（handler.rightClick）
//   只做一件事：命中窗口 → 交给它的 rightClick。不 bringToFront、不 blurAll、
//   不设 mode_（右键松手不产生拖拽语义）。没有窗口命中时顺手收起已有的
//   上下文菜单（点空白即取消，符合右键菜单习惯）。
// ============================================================
bool WindowManager::onMouseRightPressed(const Vec2& m) {
    WindowInstance* hit = g_layerStack.hitTest(m);
    if (!hit) {
        // 右键点空白 = 取消已有上下文菜单：按声明找，取最上面那枚（系统不认识菜单的业务名）
        auto ws = g_layerStack.allWindows();
        for (auto it = ws.rbegin(); it != ws.rend(); ++it) {
            WindowInstance* w = *it;
            if (!w || w->disposed || !w->visible) continue;
            if (!w->hasFlag(WIN_CONTEXT_MENU)) continue;
            g_layerStack.closeWindow(w->id);
            return true;
        }
        return false;
    }
    if (g_layerStack.isBelowBarrier(hit)) return true;
    const WinHandler* h = g_handlers.find(hit->config()->handlerName);
    if (h && h->rightClick && h->rightClick(*hit, m)) return true;
    return false;
}

// ============================================================
// 点外部关闭：层内最上面那枚「点击外部即关」的窗（CLOSE_OUTSIDE_CLICK）
//   只取一枚 —— 一次点外部关一层，不连锁把多个临时浮层一起收掉。
//   不依赖 topWindow()：整页工具窗（WIN_EXCLUSIVE_PAGE）被点一下就置顶时，菜单会被压到
//   它下面，只判「栈顶」就永远关不掉（用户实测 bug）。
// ============================================================
static WindowInstance* topOutsideClickWindow() {
    auto ws = g_layerStack.allWindows();   // 物理序：层低→高，层内栈底→栈顶
    for (auto it = ws.rbegin(); it != ws.rend(); ++it) {
        WindowInstance* w = *it;
        if (!w || w->disposed || !w->visible || w->alpha < 0.001f) continue;
        if (w->clickThrough()) continue;
        // 屏障之后的临时浮层不参与「点外部关闭」：模态/遮罩/独占窗压在上面时，
        // 点击归屏障，不能顺手把下层的浮层收掉（否则点确认键只会关掉被遮住的背包窗）
        if (g_layerStack.isBelowBarrier(w)) continue;
        if (w->config() && w->config()->closePolicy == CLOSE_OUTSIDE_CLICK) return w;
    }
    return nullptr;
}

// ============================================================
// 按下路由（规范 §9.1 完整实现）
// ============================================================
bool WindowManager::onMousePressed(const Vec2& m) {
    // 新的一次按下 = 上一次交互结束：双指移窗目标就地解锁，
    // 免得「上一轮手势的残窗」被下一轮手势顺手带走。
    panWinId_ = -1;
    // 文本失焦提交：任何点击发生 → 当前焦点输入框统一提交（点击输入框
    // 本身时，其处理器 click 会 requestFocus 重新获焦并预填新值）
    textInput_.blurAll();

    // 0.6 点外部关闭（最先、独立于命中与层级）：
    //   把所有 CLOSE_OUTSIDE_CLICK 窗（右键菜单 / 新建浮窗 / 侧边设置这类临时浮层）收在一起判断，
    //   只要点击点**不在其中任何一枚的矩形内** → 全部收起并消费本次点击。
    //   放在 hitTest 之前，就不怕「菜单被整页窗盖住 → hitTest 返回别人 → 只认栈顶的那套永远关不掉」。
    {
        std::vector<WindowInstance*> outs;
        for (WindowInstance* w : g_layerStack.allWindows()) {
            if (!w || w->disposed || !w->visible || w->alpha < 0.001f) continue;
            // 屏障（模态/遮罩/WIN_BLOCK_BELOW）之后的浮层不算「这次点击的外部」：
            // 上方压着确认窗时，点确认键不能被这一层抢先收掉（实例：退出确认点确定
            // 只会关掉被遮住的背包窗，游戏并不退出）
            if (g_layerStack.isBelowBarrier(w)) continue;
            if (w->config() && w->config()->closePolicy == CLOSE_OUTSIDE_CLICK) outs.push_back(w);
        }
        if (!outs.empty()) {
            bool insideAny = false;
            for (WindowInstance* w : outs) {
                if (w->contains(m, wbtn::titleBarHeight(*w))) { insideAny = true; break; }
            }
            if (!insideAny) {
                for (WindowInstance* w : outs) {
                    // 收窗之前先问一次处理器：它可能要把「点窗外」当业务动作
                    // （背包窗手上拿着东西时点窗外 = 丢掉），返回 true 就不关这一枚。
                    const WinHandler* h = (w->config() && w->config()->handlerName)
                                          ? g_handlers.find(w->config()->handlerName) : nullptr;
                    if (h && h->outsideClick && h->outsideClick(*w, m)) continue;
                    g_layerStack.closeWindow(w->id);
                }
                return true;
            }
        }
    }

    // 0. 悬浮球最高优先（任何层任何球先于面板命中）
    if (WindowInstance* bw = g_layerStack.hitTestBall(m)) {
        activeId_ = bw->id;
        mode_ = MODE_BALL;
        ballMoved_ = false;
        offX_ = (int)(m.x - bw->ball.x);
        offY_ = (int)(m.y - bw->ball.y);
        bw->ball.dragging = true;
        bw->ball.downMouseX = (int)m.x;
        bw->ball.downMouseY = (int)m.y;
        return true;  // 消费
    }

    // 1. 面板命中测试（层高→低、层内栈顶→栈底，唯一最上层命中窗）
    WindowInstance* hit = g_layerStack.hitTest(m);

    // 屏障之后的窗（更低层/同层更靠下）不吃点击：点击结果归屏障，
    // 不聚焦、不置顶、不触发内容交互（游戏菜单这类"独占操作"的窗靠这条生效）
    if (hit && g_layerStack.isBelowBarrier(hit)) return true;

    // 1.5 点外部关闭（**不再要求「栈顶」**）：层内最上面那枚 CLOSE_OUTSIDE_CLICK 窗，
    //     只要本次点击没落在它身上就收起它，并消费本次点击（第一下只收菜单，
    //     不顺手把点击传给下层控件）。修的是「整页工具窗一被点就置顶 → 菜单被压到
    //     它下面 → 点哪里都关不掉」这一类层级漂移，用户实测。
    if (WindowInstance* co = topOutsideClickWindow()) {
        if (co != hit) {
            // 同上：处理器可以先吃掉这次「点窗外」（背包手上拿着东西 = 丢掉）
            const WinHandler* hco = (co->config() && co->config()->handlerName)
                                     ? g_handlers.find(co->config()->handlerName) : nullptr;
            if (!(hco && hco->outsideClick && hco->outsideClick(*co, m)))
                g_layerStack.closeWindow(co->id);
            return true;
        }
    }

    if (!hit) {
        // 未命中任何窗口面板：
        // a) 已无「点外部关闭」窗可收（上面 1.5 处理过了）→ 看遮罩
        if (g_layerStack.topOverlayBarrier()) return true;   // 事件被遮罩吸收（规范 §2.7）
        // b) 无遮罩 → 穿透到主界面
        return false;
    }

    // 2. 命中窗口：若非全局栈顶 → 先聚焦（bringToFront，规范 §2.4）
    //    例外：声明了 WIN_NO_FOCUS_RAISE 的窗（取色器/临时浮层）只响应、不重排层级，
    //    否则「点它自己的控件」都会把它从父窗上面挪下去。
    WindowInstance* top = g_layerStack.topWindow();
    bool isTopmost = (top == hit);
    if (!isTopmost && !hit->hasFlag(WIN_NO_FOCUS_RAISE)) {
        g_layerStack.bringToFront(hit->id);
        // chrome 区（标题栏按钮/标题栏拖拽/缩放手柄）：意图明确，
        // 聚焦后本次点击继续执行（对齐参考 window_interaction.cpp L44-53
        // 置顶后不消费点击——远程触摸/多窗恢复场景点关闭一次生效）
        // 内容区仍按 clickThroughToFront 判定（防误触下层控件）
        if (wbtn::handlePress(*hit, m) == wbtn::BtnAction::None &&
            !hit->config()->clickThroughToFront)
            return true;  // 消费（聚焦即结果）
    }

    // 3. 栈顶窗正常交互（优先级从高到低）
    // 3.1 标题栏按钮（关闭/悬浮球/置顶/固定大小/折叠）
    int btnAction = (int)wbtn::handlePress(*hit, m);
    if (btnAction != (int)wbtn::BtnAction::None) {
        execBtnAction(*hit, btnAction, m);
        return true;  // 消费
    }
    // 3.2 系统滚动条（区域系统统一派发，扩展代码不参与）
    if (g_regions.handlePress(*hit, m)) {
        activeId_ = hit->id;
        mode_ = MODE_SCROLLBAR;
        return true;  // 消费
    }
    // 3.2.5 触屏：落在「展开的下拉列表」里 → 交下拉系统挂起（滑动滚列表，轻点才选中）
    //   排在滚轮容器之前：下拉浮层画在所有内容之上（renderPopups 最后画），
    //   它压在容器上时先手必须是列表自己，否则手指会被容器抢去滚背后的内容。
    //   浮层不属于滚轮容器（没登记 region），少了这一档就会掉到 3.3 的 h->click
    //   → 一按就选中收起，手指根本滑不动（用户 2026-12-10 报）。
    if (pointerTouch_ && g_dropdowns.touchBegin(*hit, m)) {
        activeId_ = hit->id;
        mode_ = MODE_DROPDOWN;
        touchDown_ = m;
        touchLast_ = m;
        return true;  // 挂起：本帧不派发点击
    }
    // 3.2.6 触屏：落在滚轮容器里 → 先挂起（不立刻派发点击）
    //   滑动 = 滚内容；轻点 = release 时补发点击（replayTouchClick）。
    //   容器内部绝不进 MODE_MOVE —— 单指滚动与单指拖窗是两条路，不许混。
    if (pointerTouch_) {
        // 控件优先：滑条 / 步进器这类「按下就要拖」的控件在绘制时已登记抓取区，
        // 命中就照常走内容处理器（按下跳值、跟随拖动、按住左右拖改值），
        // 不进「轻点/滑动挂起」——否则手指只能点一下、拖不动（用户 2026-12-08 报）。
        if (!wctl::grab::hit(hit->id, m)) {
            if (const char* rid = g_regions.regionIdAt(hit->id, m)) {
                activeId_ = hit->id;
                mode_ = MODE_TOUCH_HOLD;
                touchHoldRegion_ = rid;
                touchDown_ = m;
                touchLast_ = m;
                pressAt_ = std::chrono::steady_clock::now();   // 长按计时起点
                pressPos_ = m;
                longPressFired_ = false;
                return true;  // 挂起：本帧不派发
            }
        }
    }
    // 3.3 内容区点击 → 分发给窗口处理器（注册表配置驱动）
    const WinHandler* h = g_handlers.find(hit->config()->handlerName);
    if (h && h->click && h->click(*hit, m)) {
        activeId_ = hit->id;
        mode_ = MODE_CONTENT;  // 后续 drag/release 由系统转发给处理器
        pressAt_ = std::chrono::steady_clock::now();   // 长按计时起点（鼠标长按也走这条）
        pressPos_ = m;
        longPressFired_ = false;
        return true;  // 处理器已消费
    }
    // 3.4 内容未命中（= 悬浮窗「外围空白」）：
    //     a) movable（WIN_DRAGGABLE）且无标题栏、未锁尺寸 → 整窗拖动；
    //     b) movable = false → 绝不强行移动，位置一点不改，事件往下传；
    //     c) 全屏/独占页属屏障级，空白处照样拦截并消费（不允许穿透到世界）。
    //     容器内部在 3.2.5 就被挂起/滚动了，到不了这里（两类语义不混）。
    if (hit->isDraggable() && !hit->hasTitleBar() && !hit->fixedSize) {
        activeId_ = hit->id;
        mode_ = MODE_MOVE;
        offX_ = (int)(m.x - hit->x);
        offY_ = (int)(m.y - hit->y);
        return true;
    }
    if (hit->hasFlag(WIN_FULLSCREEN) || hit->hasFlag(WIN_EXCLUSIVE_PAGE))
        return true;
    return false;   // 不可移动：事件往下传，不改位置
}

// ============================================================
// 整窗移动（唯一实现）
//   鼠标 / 手指单指（MODE_MOVE）都走这里：
//   前置闸门：movable（WIN_DRAGGABLE）为假或已锁（fixedSize）→ 一个像素都不动。
//   这是所有移动路径的最后一道闸：任何新加的手势/按钮想移窗，都必须过这里，
//   所以「禁止移动」不会被某条漏判的分支绕过（用户 2026-12-08 报设置窗仍可拖）。
//   之后：屏幕内 clamp（折叠时按标题栏高算）+ 回写相对坐标（rel 是位置记忆单源）。
// ============================================================
void WindowManager::applyWindowMove(WindowInstance& win, float nx, float ny) {
    if (!win.isDraggable() || win.fixedSize) return;
    win.x = nx;
    win.y = ny;
    // 屏幕边界夹取（总开关 = g_uiCtx.clampWindows）：嵌入子窗「模拟底」置 false —— 虚拟屏不是
    // 边界限制，窗口跟指针自由移动（显示由所属 Area 裁剪；rel 照写）。
    if (g_uiCtx.clampWindows) {
        const float hh = win.collapsed ? wbtn::titleBarHeight(win) : win.h;
        win.x = std::max(0.0f, std::min(win.x, (float)g_uiCtx.winW - win.w));
        win.y = std::max(0.0f, std::min(win.y, (float)g_uiCtx.winH - hh));
    }
    win.syncRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);
}

// ============================================================
// 双指手势 → 只喂容器（沙盘平移/捏合缩放、滚轮容器平移）
//   起手一帧只探测「质心是不是落在容器内容上」：
//     沙盘 → 记 panKind_=1，进平移；滚轮容器 → panKind_=2，平移=滚内容；
//     外围空白 → 整段手势不响应（绝不移窗，符合用户口径）。
// ============================================================
void WindowManager::onTwoFingerPan(const Vec2& centroid, const Vec2& delta, float zoom) {
    if (panKind_ == 0) {
        WindowInstance* hit = g_layerStack.hitTest(centroid);
        if (!hit || g_layerStack.isBelowBarrier(hit)) return;
        panWinId_ = hit->id;
        panRegion_.clear();
        if (g_sandboxes.handlePress(*hit, centroid, true)) {        // 沙盘：双指平移
            panKind_ = 1;
        } else if (const char* rid = g_regions.regionIdAt(hit->id, centroid)) {
            panKind_ = 2;                                           // 滚轮容器：平移=滚
            panRegion_ = rid;
        } else {
            panWinId_ = -1;                                         // 空白外围：不响应
            return;
        }
        mouseConsumed_ = true;
        return;   // 起手帧不推进，避免手势第一下跳一格
    }
    WindowInstance* w = g_layerStack.findWindow(panWinId_);
    if (!w || w->disposed) { endTwoFingerPan(); return; }
    if (panKind_ == 1) {
        g_sandboxes.handleDrag(*w, centroid);                       // 平移
        // 捏合 → 走沙盘既有的滚轮缩放通道（档倍率取该沙盘申请值；一帧最多 4 档防暴走）
        if (zoom > 0.0f && std::fabs(zoom - 1.0f) > 0.02f) {
            float zstep = g_sandboxes.wheelZoomStepAt(*w, centroid);
            if (zstep <= 1.001f) zstep = kDefaultWheelZoomStep;
            const float stepsF = std::log(zoom) / std::log(zstep);
            int steps = (int)std::lround(stepsF);
            if (steps == 0) steps = (zoom > 1.0f) ? 1 : -1;
            if (steps > 4) steps = 4;
            if (steps < -4) steps = -4;
            for (int i = 0; i < std::abs(steps); ++i)
                g_sandboxes.handleWheel(*w, centroid, steps > 0 ? 1.0f : -1.0f, true, false);
        }
    } else if (panKind_ == 2 && !panRegion_.empty()) {
        g_regions.scrollBy(w->id, panRegion_.c_str(), -delta.x, -delta.y);
    }
    mouseConsumed_ = true;
}

void WindowManager::endTwoFingerPan() {
    if (panKind_ == 1) g_sandboxes.endDrag();
    panWinId_ = -1;
    panKind_  = 0;
    panRegion_.clear();
}

// ============================================================
// 中键平移（系统派发；与双指手势同一套「只喂容器」口径）
//   沙盘 → handlePress(panModifier=true) 进平移，后续 handleDrag 推进；
//   滚轮容器 → 按下点记区域，后续位移滚内容（手指/鼠标下移 = 内容上滚同口径取反）；
//   空白外围 / 无可平移容器 → 整段不响应（绝不移窗、绝不缩放）。
// ============================================================
void WindowManager::beginMidPan(const Vec2& m) {
    midKind_  = 0;
    midWinId_ = -1;
    midRegion_.clear();
    midLast_ = m;
    WindowInstance* hit = g_layerStack.hitTest(m);
    if (!hit || g_layerStack.isBelowBarrier(hit)) return;
    midWinId_ = hit->id;
    if (g_sandboxes.handlePress(*hit, m, true)) {          // 沙盘：中键平移
        midKind_ = 1;
    } else if (const char* rid = g_regions.regionIdAt(hit->id, m)) {
        midKind_ = 2;                                     // 滚轮容器：平移=滚内容
        midRegion_ = rid;
    } else {
        midWinId_ = -1;                                   // 空白外围：不响应
    }
}

void WindowManager::midPanDrag(const Vec2& m) {
    if (midKind_ == 0 || midWinId_ < 0) return;
    WindowInstance* w = g_layerStack.findWindow(midWinId_);
    if (!w || w->disposed) { endMidPan(); return; }
    if (midKind_ == 1) {
        g_sandboxes.handleDrag(*w, m);                    // 沙盘平移
    } else if (midKind_ == 2 && !midRegion_.empty()) {
        // 内容跟着指针走：指针上移（y 变小）→ scrollY 变大
        g_regions.scrollBy(w->id, midRegion_.c_str(), midLast_.x - m.x, midLast_.y - m.y);
    }
    midLast_ = m;
    mouseConsumed_ = true;
}

void WindowManager::endMidPan() {
    if (midKind_ == 1) g_sandboxes.endDrag();
    midKind_  = 0;
    midWinId_ = -1;
    midRegion_.clear();
}

// ============================================================
// 长按（系统派发）：按住不动 → 计时到点 → handler.longPress
//   鼠标与触屏同一套：① 当前是「按下被内容接住」或「触屏容器内挂起」；② 仍按着；
//   ③ 位移没超过 8*scale 抖动阈；④ 这枚窗的处理器注册了 longPress。
//   触发后 longPressFired_ = true：触屏松手不再补点击、再滑动也不转滚动。
// ============================================================
void WindowManager::pollLongPress(const Vec2& m, bool buttonDown) {
    if (!buttonDown || longPressFired_) return;
    if (mode_ != MODE_TOUCH_HOLD && mode_ != MODE_CONTENT) return;
    if (pointerTouch_) {
        const float slop = 8.0f * g_uiCtx.scale;
        if (std::fabs(m.x - pressPos_.x) > slop || std::fabs(m.y - pressPos_.y) > slop) return;
    } else {
        // 鼠标：按住时手抖一两像素不算移动，阈值放大到 12*scale（鼠标本来就比手指稳）
        const float slop = 12.0f * g_uiCtx.scale;
        if (std::fabs(m.x - pressPos_.x) > slop || std::fabs(m.y - pressPos_.y) > slop) return;
    }
    const double heldSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - pressAt_).count();
    if (heldSec < kLongPressSec) return;

    WindowInstance* w = g_layerStack.findWindow(activeId_);
    if (!w || !w->config()) return;
    const WinHandler* h = g_handlers.find(w->config()->handlerName);
    if (!h || !h->longPress) return;
    // 先置标志再回调：回调里可能开窗/关窗，不能再回头走一次轻点
    longPressFired_ = true;
    h->longPress(*w, pressPos_);
}

// ============================================================
// 触屏「轻点」补发（容器内部的按下先挂起，滑动=滚内容、轻点=点击）
//   顺序与按下时一致：滚动条 → 内容处理器 click → 立刻补 release。
//   容器内部永远不触发整窗拖动（用户口径：不要把两者混在一起）。
// ============================================================
void WindowManager::replayTouchClick(WindowInstance& win, const Vec2& m) {
    if (g_regions.handlePress(win, m)) {
        activeId_ = win.id;
        mode_ = MODE_SCROLLBAR;
        return;
    }
    const WinHandler* h = win.config() ? g_handlers.find(win.config()->handlerName) : nullptr;
    if (h && h->click && h->click(win, m)) {
        if (h->release) h->release(win, m);   // 轻点没有拖动过程：点击链到此结束
    }
}

// ============================================================
// 移动路由
// ============================================================
void WindowManager::onMouseMove(const Vec2& m, bool anyButtonDown) {
    // ---- 拖拽中：按 activeId 现查窗口（查不到则安全复位，规范 §9.2） ----
    if (mode_ != MODE_NONE) {
        WindowInstance* w = g_layerStack.findWindow(activeId_);
        if (!w) {  // 窗口已被删除：安全取消本次交互
            mode_ = MODE_NONE;
            activeId_ = -1;
            g_regions.endDrag();
            return;
        }
        switch (mode_) {
        case MODE_MOVE: {
            // 屏幕边界约束 + 相对坐标回写都在 applyWindowMove 里（唯一一份）
            applyWindowMove(*w, m.x - offX_, m.y - offY_);
            break;
        }
        case MODE_RESIZE: {
            const WindowConfig* cfg = w->config();
            float minW = cfg ? cfg->minW * g_uiCtx.scale : 100.0f;
            float minH = cfg ? cfg->minH * g_uiCtx.scale : 80.0f;
            // 尺寸上限：右/下不得超出屏幕（悬浮窗大小不能超过屏幕），
            // 极小屏兜底仍保配置最小尺寸；嵌入子窗（clampWindows=false）不封顶
            float maxW = g_uiCtx.clampWindows ? (float)g_uiCtx.winW - w->x : kResizeNoLimit;
            float maxH = g_uiCtx.clampWindows ? (float)g_uiCtx.winH - w->y : kResizeNoLimit;
            w->w = std::max(minW, std::min(m.x - w->x + offX_, maxW));
            w->h = std::max(minH, std::min(m.y - w->y + offY_, maxH));
            break;
        }
        case MODE_SCROLLBAR:
            g_regions.handleDrag(*w, m);
            break;
        case MODE_BALL:
            w->ball.x = m.x - offX_;
            w->ball.y = m.y - offY_;
            // 球位回写相对坐标（球位记忆以 relBx/relBy 为单源）
            w->syncBallRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);
            // 按下点位移超过阈值 → 标记为拖动（释放时不恢复窗口）；
            // 拖动即刻取消半隐藏并恢复透明度（对照参考 L2073-2074）
            if (std::abs(m.x - w->ball.downMouseX) > BALL_DRAG_THRESHOLD ||
                std::abs(m.y - w->ball.downMouseY) > BALL_DRAG_THRESHOLD) {
                ballMoved_ = true;
                w->ball.hidden = false;
                w->ball.alpha = 1.0f;
                w->ball.idleTime = 0;
            }
            break;
        case MODE_TOUCH_HOLD: {
            // 手指移动超过阈值 = 想滚内容（不是点击）→ 转成拖动滚动。
            // 阈值取 8*scale：小于它算手指抖动，仍然按「轻点」处理。
            // 长按已经触发过就不再转滚动：这一按已经被业务消费（用户 2026-12-12）。
            if (longPressFired_) break;
            const float slop = 8.0f * g_uiCtx.scale;
            if (std::fabs(m.y - touchDown_.y) > slop || std::fabs(m.x - touchDown_.x) > slop) {
                mode_ = MODE_TOUCH_SCROLL;
                touchLast_ = m;   // 从越阈那一刻起算，否则内容会先跳一下
            }
            break;
        }
        case MODE_TOUCH_SCROLL: {
            // 内容跟着手指走：手指上移（y 变小）→ scrollY 变大（内容向上滚）
            g_regions.scrollBy(w->id, touchHoldRegion_.c_str(), 0.0f, touchLast_.y - m.y);
            touchLast_ = m;
            break;
        }
        case MODE_DROPDOWN: {
            // 展开的下拉列表：越过阈值改滚列表，滚动量按「按下那一刻的手位」现算（跟手）
            g_dropdowns.touchDrag(m);
            touchLast_ = m;
            break;
        }
        case MODE_CONTENT: {
            // 内容拖拽：系统转发给窗口处理器（滑条/SV区等，扩展代码不写事件路由）
            const WinHandler* h = w->config() ? g_handlers.find(w->config()->handlerName) : nullptr;
            if (h && h->drag) h->drag(*w, m);
            break;
        }
        default:
            break;
        }
        return;  // 拖拽中不刷新 hover
    }

    // ---- 空闲：刷新全部窗口 hover 态（命中窗更新，其余清除） ----
    if (anyButtonDown) return;  // 主界面拖拽中不刷新
    WindowInstance* hit = g_layerStack.hitTest(m);
    if (hit && g_layerStack.isBelowBarrier(hit)) hit = nullptr;   // 屏障之下不亮 hover
    for (WindowInstance* w : g_layerStack.allWindows()) {
        bool inThis = (w == hit);
        wbtn::updateHover(*w, inThis ? m : Vec2(-99999, -99999));
        g_regions.updateHover(*w, inThis ? m : Vec2(-99999, -99999));
        const WinHandler* h = w->config() ? g_handlers.find(w->config()->handlerName) : nullptr;
        if (h && h->hover) h->hover(*w, inThis ? m : Vec2(-99999, -99999));
    }
}

// ============================================================
// 释放路由
// ============================================================
void WindowManager::onMouseReleased(const Vec2& m) {
    // 悬浮球释放：拖动 → 靠边吸附；未拖动 → 点击恢复窗口（或唤醒半隐藏球）
    if (mode_ == MODE_BALL) {
        if (WindowInstance* w = g_layerStack.findWindow(activeId_)) {
            w->ball.dragging = false;
            if (ballMoved_) {
                // 靠边吸附（对照参考 ui_input.cpp L2062-2075）：球心落在屏幕
                // 边缘 margin(40*scale) 内 → 松手吸到该边；取消半隐藏与闲置计时
                float r = w->ball.r;
                float margin = 40.0f * g_uiCtx.scale;
                float W = (float)g_uiCtx.winW, H = (float)g_uiCtx.winH;
                bool atLeft = w->ball.x < margin;
                bool atRight = w->ball.x > W - margin;
                bool atTop = w->ball.y < margin;
                bool atBottom = w->ball.y > H - margin;
                if (atLeft) w->ball.x = r;
                else if (atRight) w->ball.x = W - r;
                if (atTop) w->ball.y = r;
                else if (atBottom) w->ball.y = H - r;
                w->ball.hidden = false;
                w->ball.alpha = 1.0f;
                w->ball.idleTime = 0;
                w->syncBallRel(W, H);   // 吸附结果回写相对坐标
            } else if (w->ball.hidden) {
                // 点击半隐藏球 → 唤醒：恢复显示并夹回屏幕内（对照参考 L2076-2083）
                w->ball.hidden = false;
                w->ball.alpha = 1.0f;
                float r = w->ball.r;
                float W = (float)g_uiCtx.winW, H = (float)g_uiCtx.winH;
                if (w->ball.x <= r) w->ball.x = r;
                else if (w->ball.x >= W - r) w->ball.x = W - r;
                if (w->ball.y <= r) w->ball.y = r;
                else if (w->ball.y >= H - r) w->ball.y = H - r;
                w->ball.idleTime = 0;
                w->syncBallRel(W, H);   // 唤醒夹回结果回写相对坐标
            } else {
                // 点击球恢复窗口（对齐参考 ui_input.cpp L2085-2099）：
                // 球在左半屏 → 窗口贴球右侧；右半屏 → 窗口贴球左侧；
                // 窗口垂直中心对齐球心；整体 clamp 屏幕内；恢复时从 0 淡入
                w->ball.active = false;
                float nx, ny;
                if (w->ball.x < (float)g_uiCtx.winW * 0.5f)
                    nx = w->ball.x + w->ball.r;
                else
                    nx = w->ball.x - w->ball.r - w->w;
                ny = w->ball.y - w->h * 0.5f;
                nx = std::max(0.0f, std::min(nx, (float)g_uiCtx.winW - w->w));
                ny = std::max(0.0f, std::min(ny, (float)g_uiCtx.winH - w->h));
                w->x = nx;
                w->y = ny;
                w->syncRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);  // 恢复位置回写相对坐标
                w->alpha = 0.0f;
                w->targetAlpha = 1.0f;
            }
        }
    }
    if (mode_ == MODE_SCROLLBAR) g_regions.endDrag();
    // 触屏容器内：没越过滑动阈值 = 轻点 → 补发一次内容点击（按下时被挂起了）
    if (mode_ == MODE_TOUCH_HOLD) {
        WindowInstance* w = g_layerStack.findWindow(activeId_);
        const Vec2 down = touchDown_;
        // 长按已经消费过这次按下：松手只收尾，不再补点击（否则长按完又触发一次轻点）
        const bool longFired = longPressFired_;
        longPressFired_ = false;
        mode_ = MODE_NONE;
        const int id = activeId_;
        activeId_ = -1;
        mouseConsumed_ = true;
        if (longFired) { (void)w; (void)down; (void)id; return; }
        if (w) replayTouchClick(*w, down);
        else (void)id;
        return;   // 点击链已在 replayTouchClick 里收尾（可能已进入 MODE_SCROLLBAR）
    }
    if (mode_ == MODE_TOUCH_SCROLL) {
        // 滑动结束：只收尾，不当点击
        mouseConsumed_ = true;
        mode_ = MODE_NONE;
        activeId_ = -1;
        return;
    }
    if (mode_ == MODE_DROPDOWN) {
        // 下拉列表收尾：没滑动过 = 轻点 → 选中按下项并收起；滑动过 = 只结束
        g_dropdowns.touchEnd(m);
        mouseConsumed_ = true;
        mode_ = MODE_NONE;
        activeId_ = -1;
        return;
    }
    if (mode_ == MODE_CONTENT) {
        // 内容释放：系统转发给窗口处理器（复位模块内拖拽标志）
        if (WindowInstance* w = g_layerStack.findWindow(activeId_)) {
            const WinHandler* h = w->config() ? g_handlers.find(w->config()->handlerName) : nullptr;
            if (h && h->release) h->release(*w, m);
        }
    }
    if (mode_ == MODE_RESIZE) {
        // 拖手柄结束：像素尺寸记回逻辑尺寸（缩放基准单源）。不记的话下次
        // 缩放只能按「被屏幕压过的像素」做比例，窗口大小会越缩越偏。
        if (WindowInstance* w = g_layerStack.findWindow(activeId_)) {
            const float s = g_uiCtx.scale > 0.0001f ? g_uiCtx.scale : 1.0f;
            w->baseW = w->w / s;
            w->baseH = w->h / s;
        }
    }
    mode_ = MODE_NONE;
    activeId_ = -1;
}

// ============================================================
// 滚轮路由（穿透语义 + 区域滚动，规范 §2.7/§9.4）
// ============================================================
bool WindowManager::onWheel(const Vec2& m, float delta) {
    // 从栈顶向栈底找第一个命中的窗口
    WindowInstance* hit = g_layerStack.hitTest(m);
    if (hit && g_layerStack.isBelowBarrier(hit)) hit = nullptr;   // 屏障之下不滚
    if (!hit) {
        // 未命中任何面板：有遮罩屏障 → 吸收；否则穿透到主界面
        return g_layerStack.topOverlayBarrier() != nullptr;
    }
    // handler 滚轮回调优先（模块内自绘滚动容器：下拉列表等，浮层盖在区域系统之上）
    if (!hit->disposed && hit->config()) {
        const WinHandler* h = g_handlers.find(hit->config()->handlerName);
        if (h && h->wheel && h->wheel(*hit, m, delta)) return true;
    }
    // 区域系统次之（滚动容器滚轮，扩展代码零参与）；Shift+滚轮 = 该区域横向滚动
    if (g_regions.handleWheel(*hit, m, delta, wheelShift_)) return true;
    // 沙盘最后（系统默认：光标缩放 + kDefaultWheelZoomStep 档；Shift+滚轮=横移）。
    // 业务要改倍率/改锚点/禁用缩放请在自己的 begin 里声明 wheelZoomStep 或调
    // applyWheelZoom，禁止在页面 wheel 回调里再调一次（会双倍缩放）。
    if (g_sandboxes.handleWheel(*hit, m, delta, wheelCtrl_, wheelShift_)) return true;
    // 命中的窗口有遮罩 → 吸收（不穿透）；无遮罩 → 穿透到主界面
    return hit->hasOverlay();
}

// ============================================================
// 键盘路由（只剩「文本输入内部机械」：Esc 放弃编辑 + 光标/删除键状态机）
// 全局热键由 KeyRouter 在 AppWindow::buildKeyBindings() 统一注册：
// F2 调试设置 / F3 主题循环 / F4 设置窗 / F11 截图 / Esc 关栈顶窗。
// 页面与处理器代码不处理热键（禁止散写 keyPressed）。
// ============================================================
void WindowManager::onKeys(Input& in) {
    // 文本编辑中：Esc 优先给输入框（放弃编辑恢复原值，不关窗）；
    // 方向键/Home/End/Delete 走 caretKeys 状态机（单击 1 格/双击跳首尾/
    // 长按 0.8s 连发，GLFW 键码非可打印无 Char 流；真实时间驱动）
    if (textInput_.hasFocus()) {
        if (in.keyPressed(256 /*GLFW_KEY_ESCAPE*/)) textInput_.cancelFocus();
        // 编辑器通用热键（Ctrl+A 全选 / Ctrl+C 复制选中）：只认修饰键按下，不抢单键
        EditText* ft = textInput_.focusedText();
        if (ft) {
            if (in.keyPressed(65 /*A*/) && (in.keyMods(65) & 1)) {
                textInput_.selectAll(*ft);
                in.clearChars();                 // 别让 'a' 当正文再打进来
            }
            if (in.keyPressed(67 /*C*/) && (in.keyMods(67) & 1)) {
                const std::string sel = textInput_.selectedText(*ft);
                if (!sel.empty()) plat::createFileSystem()->setClipboardText(sel);
                in.clearChars();
            }
            if (in.keyPressed(88 /*X*/) && (in.keyMods(88) & 1)) {
                const std::string sel = textInput_.selectedText(*ft);
                if (!sel.empty()) {                       // 剪切 = 复制 + 删选区（无选区不发车）
                    plat::createFileSystem()->setClipboardText(sel);
                    textInput_.eraseSelection(*ft);
                }
                in.clearChars();
            }
            if (in.keyPressed(86 /*V*/) && (in.keyMods(86) & 1)) {
                std::string clip;
                if (plat::createFileSystem()->getClipboardText(clip) && !clip.empty())
                    textInput_.insertText(*ft, clip);      // 有选区自动替换，单行框换行转空格
                in.clearChars();
            }
            // 焦点内容的字号缩放（Ctrl + 加号 / 减号，主键盘 =/- 与小键盘 +/- 都认）：
            // 系统只翻译成动作码，由最上层窗的处理器决定接不接（它自己知道焦点在不在它身上）
            if ((in.keyPressed(334) && (in.keyMods(334) & 1)) ||
                (in.keyPressed(61)  && (in.keyMods(61)  & 1))) {
                dispatchClipAction(3);
            } else if ((in.keyPressed(333) && (in.keyMods(333) & 1)) ||
                       (in.keyPressed(45)  && (in.keyMods(45)  & 1))) {
                dispatchClipAction(4);
            }
        }
        textInput_.caretKeys(in);
        return;
    }

    // 无文本焦点：Ctrl+C / Ctrl+X / Ctrl+V 交给最上层窗的处理器（文件树锁定行这类场景）。
    // 系统只报动作码，业务自己判断「有没有锁定项」，没有就返回 false 原样放过。
    if ((in.keyPressed(67) && (in.keyMods(67) & 1)) ||
        (in.keyPressed(88) && (in.keyMods(88) & 1)) ||
        (in.keyPressed(86) && (in.keyMods(86) & 1))) {
        int action = -1;
        if (in.keyPressed(67) && (in.keyMods(67) & 1)) action = 0;        // 复制
        else if (in.keyPressed(88) && (in.keyMods(88) & 1)) action = 1;   // 剪切
        else if (in.keyPressed(86) && (in.keyMods(86) & 1)) action = 2;   // 粘贴
        if (action >= 0 && dispatchClipAction(action)) in.clearChars();
    }

    // 内容保存/打开（Ctrl+S=83 / Ctrl+O=79）：系统只翻译成语义动作码 5/6，
    // 交给最上层窗的处理器——它自己知道当前有没有可存的内容。引擎层不认业务名。
    if (in.keyPressed(83) && (in.keyMods(83) & 1)) {
        if (dispatchClipAction(5)) in.clearChars();
    } else if (in.keyPressed(79) && (in.keyMods(79) & 1)) {
        if (dispatchClipAction(6)) in.clearChars();
    }
}

// 剪辑板/字号动作派发：给最上层窗的处理器一次机会（配置声明，系统不认识业务）
bool WindowManager::dispatchClipAction(int action) {
    WindowInstance* top = g_layerStack.topWindow();
    if (!top || top->disposed) return false;
    const WindowConfig* cfg = top->config();
    if (!cfg) return false;
    const WinHandler* h = g_handlers.find(cfg->handlerName);
    return (h && h->clipAction && h->clipAction(*top, action));
}

// ============================================================
// 标题栏按钮动作执行（统一按钮系统的动作枚举 → 系统动作）
// ============================================================
void WindowManager::execBtnAction(WindowInstance& win, int action, const Vec2& m) {
    switch ((wbtn::BtnAction)action) {
    case wbtn::BtnAction::Close:
        g_layerStack.closeWindow(win.id);
        break;
    case wbtn::BtnAction::FloatBall: {
        // 激活悬浮球：窗口收起为球，球出现在窗口右上角
        // 半径 = FloatBallState::kBaseR × scale（单源；禁止此处另写数字）
        win.ball.active = true;
        win.ball.dragging = false;
        win.ball.r = FloatBallState::kBaseR * g_uiCtx.scale;
        win.ball.x = win.x + win.w - win.ball.r - 8.0f * g_uiCtx.scale;
        win.ball.y = win.y + wbtn::titleBarHeight(win) * 0.5f;
        win.ball.hidden = false;
        win.ball.alpha = 1.0f;
        win.ball.idleTime = 0;
        win.syncBallRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);  // 球初始位回写相对坐标
        break;
    }
    case wbtn::BtnAction::PinTop: {
        // 置顶唯一：同一时刻仅一个窗口 topmost，
        // 启用新置顶时强制取消其他所有窗口的旧置顶
        if (!win.topmost)
            for (WindowInstance* w : g_layerStack.allWindows())
                if (w != &win) w->topmost = false;
        win.topmost = !win.topmost;
        g_layerStack.bringToFront(win.id);
        break;
    }
    case wbtn::BtnAction::FixSize:
        win.fixedSize = !win.fixedSize;
        break;
    case wbtn::BtnAction::Collapse:
        win.collapsed = !win.collapsed;
        break;
    case wbtn::BtnAction::Resize:
        activeId_ = win.id;
        mode_ = MODE_RESIZE;
        offX_ = (int)(win.x + win.w - m.x);  // 手柄内侧偏移
        offY_ = (int)(win.y + win.h - m.y);
        break;
    case wbtn::BtnAction::DragTitle:
        // 拖动前置判据：movable（WIN_DRAGGABLE）为假 → 直接不动；locked（fixedSize）同理
        if (!win.isDraggable() || win.fixedSize) break;
        activeId_ = win.id;
        mode_ = MODE_MOVE;
        offX_ = (int)(m.x - win.x);
        offY_ = (int)(m.y - win.y);
        break;
    default:
        break;
    }
}

// ============================================================
// 帧尾：完整帧时序（规范 §9.5）
// ============================================================
void WindowManager::frame(RenderDevice* dev, float dt) {
    if (framedThisFrame_) return;        // 本帧内容页已驱动 → 宿主补调跳过
    framedThisFrame_ = true;
    // 子窗口禁悬浮窗：显示侧全停（悬浮窗/悬浮球不渲染、待打开队列不创建、
    // 颜色选择器不注入）；但淡出推进/区域收帧/物理回收保留——万一栈内
    // 有残留窗口（快照迁移带入/将来动态切换许可），清理时序照常推进，
    // 不会卡死在「看不见但占着」状态（无状态删除铁律）
    if (appSuspendWindows()) {
        g_layerStack.updateFade(dt);
        orbMenu_.update(dt);       // 冻结渲染但时间连续（切回时状态自然推进）
        g_regions.endFrame();
        g_dropdowns.endFrame();
        g_splitters.endFrame();
        g_sandboxes.endFrame();
        g_sliders.endFrame();      // 滑条系统同样收帧，避免暂停期间拖动状态卡住
        g_layerStack.flushDisposed();
        return;
    }
    dev->setAAEnabled(g_uiCtx.sdfAA);  // 0. SDF 软边 AA 总开关（主题工作室实时切换）
    dev->setAAStrength(g_uiCtx.sdfAAStrength);         // 矢量图软边强度
    dev->setTextureAA(g_uiCtx.texAA, g_uiCtx.texAAStrength,
                      g_uiCtx.fontAA, g_uiCtx.fontAAStrength);  // 图片 / 字体抗锯齿（开关 + 强度）
    g_layerStack.followContent(currentContentName());  // 0.5 底页绑定生效（换底即整组隐藏/重现）
    g_layerStack.updateFade(dt);   // 1. 淡入淡出推进
    g_layerStack.openPending();    // 2. 待打开队列统一创建

    // 2.5 整页独占：配置声明 WIN_EXCLUSIVE_PAGE 的页开着（且未收成球）时，
    //     压掉常驻 HUD 面板（WIN_HUD_PANEL，如开发工具条）并置 hideHud。
    //     系统只认声明位，不认识 "mod_page" 这类业务名。
    //     注意：只在独占页真的开着时压；关掉后由 followContent 的底页绑定恢复，
    //     **不许**在这里写 visible=true —— 那会整帧覆盖 0.5 步的绑定判定，
    //     表现为「退出沙盒回主菜单，工具条还赖在屏幕上」。
    {
        bool exclusive = false;
        for (WindowInstance* w : g_layerStack.allWindows()) {
            if (!w || w->disposed || !w->visible) continue;
            if (!w->hasFlag(WIN_EXCLUSIVE_PAGE)) continue;
            if (w->ball.active) continue;    // 收成球 = 不占屏，世界要能玩（HUD 也得留着）
            exclusive = true;
            break;
        }
        if (exclusive) {
            for (WindowInstance* w : g_layerStack.allWindows()) {
                if (w && !w->disposed && w->hasFlag(WIN_HUD_PANEL)) w->visible = false;
            }
        }
        g_businessCtx.hideHud = exclusive;
    }
    PollColorPickerBinding();      // 3. 颜色选择器目标注入（模块间参数传递）
    orbMenu_.update(dt);           //    环形菜单：弹簧/展开/光钮/呼吸/睡眠推进
    g_layerStack.updateAll(dt);    // 3.5 窗口内容逻辑更新（handler update，宿主 dt）
    // 控件抓取区清零：下面渲染时滑条/步进器会重新登记（触摸仲裁用，看 wctl::grab）
    wctl::grab::beginFrame();
    g_layerStack.renderAll(dev);   // 4. 分层渲染（chrome+内容+滚动条+按钮）
    g_layerStack.renderBalls(dev); // 5. 悬浮球最后画（位于一切之上）
    orbMenu_.render(dev);          //    环形菜单悬浮球：盘+图标+光钮+球+引导/toast（最上层）
    g_regions.endFrame();          // 6. 区域系统收帧（未续期区域失活+clamp）
    g_dropdowns.endFrame();        //    下拉系统收帧（未续期失活+关闭展开）
    g_splitters.endFrame();        //    分割器系统收帧（未续期失活+复位拖拽）
    g_sandboxes.endFrame();        //    沙盘系统收帧（未续期失活+复位平移）
    g_sliders.endFrame();          //    滑条系统收帧（未续期失活+清拖动）
    g_layerStack.flushDisposed();  // 7. 物理回收淡出完成的窗口
}

} // namespace ui