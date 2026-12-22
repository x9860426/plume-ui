#pragma once
// ============================================================
// 窗口管理器（统一输入路由 + 帧时序，规范 §六/§九）
//
// 职责（全部系统统一处理，扩展代码零参与）：
//   1. 输入路由：按下/移动/释放/滚轮/快捷键 → 正确的窗口/按钮/滚动条/悬浮球
//      - 悬浮球最高优先（规范 §9.1）
//      - 命中唯一消费：一次点击只归一个窗（规范 §2.2）
//      - 遮罩屏障：有遮罩窗打开时，遮罩区域点击被吸收（规范 §2.7）
//      - 外部关闭仅栈顶生效（规范 §2.3）
//      - 点下层窗聚焦：bringToFront + 消费（规范 §2.4）
//   2. id驱动跨帧交互：只存 activeId + 模式 + 偏移，每帧按 id 现查（规范 §9）
//   3. 帧时序（规范 §9.5）：
//      输入 → updateFade → openPending → renderAll → renderBalls
//      → RegionSystem.endFrame → flushDisposed
//   4. 快捷键 0-9：按配置表索引打开窗口（配置驱动，零硬编码）
//
// 帧驱动由宿主 AppWindow::frame 统一兜底（帧首 handleInput / 帧尾 frame）：
// 内容页可沿用历史两行接缝自行驱动，系统按帧幂等跳过宿主的补调；未接入的
// 内容页（3D 世界页等）由宿主补齐，悬浮窗能力仍是全项目唯一一份实现。
//   winMgr.beginHostFrame();    // 宿主帧首：复位本帧幂等标记
//   winMgr.handleInput(in);     // 帧首：全部输入路由（同帧重复调用自动跳过）
//   winMgr.frame(dev, dt);      // 帧尾：淡入淡出+渲染+回收（同帧重复调用自动跳过）
// ============================================================
#include "WinCommon.h"
#include "LayerStack.h"
#include "TextInputSystem.h"
#include "UiEngineContext.h"
#include "OrbMenuSystem.h"

#include <chrono>

namespace ui {

// ====== 跨帧交互模式（规范 §9：全局仅存 id + 模式 + 偏移，不存窗口指针） ======
enum InteractMode {
    MODE_NONE = 0,       // 空闲
    MODE_MOVE,           // 标题栏拖拽移动窗口
    MODE_RESIZE,         // 右下角手柄缩放窗口
    MODE_SCROLLBAR,      // 系统滚动条拖拽
    MODE_BALL,           // 悬浮球拖拽
    MODE_REGION_SCROLL,  // 系统区域滚动（滚轮在滚动容器内）
    MODE_TOUCH_HOLD,     // 触屏：容器内按下挂起（还没判定是"滑动"还是"轻点"）
    MODE_TOUCH_SCROLL,   // 触屏：容器内单指拖动 → 滚内容（系统派发，业务不参与）
    MODE_DROPDOWN,       // 触屏：展开的下拉列表内按下挂起（滑动滚列表 / 轻点才选中）
    MODE_CONTENT,        // 窗口内容拖拽（handler.click 消费后，系统转发 drag/release）
};

class WindowManager {
public:
    // ---- 初始化（宿主建窗时调用一次：注册全部窗口处理器，幂等） ----
    void init();

    // ---- 帧边界（宿主 AppWindow::frame 帧首唯一调用点） ----
    // 复位「本帧已驱动」标记：内容页仍可按历史接缝自行调 handleInput/frame，
    // 宿主在内容页之后补调时由系统幂等跳过；未自行接入的内容页（3D 世界页）
    // 由宿主兜底补齐——悬浮窗帧驱动全项目只有一份实现、一个兜底点。
    void beginHostFrame();

    // ---- 帧首：全部输入路由（幂等：同一帧只处理一次） ----
    void handleInput(Input& in);

    // ---- 帧尾：淡入淡出 → 待打开 → 分层渲染 → 悬浮球 → 区域收帧 → 物理回收（幂等） ----
    void frame(RenderDevice* dev, float dt);

    // ---- 便捷打开（配置驱动；遍历回调中请用 g_layerStack.pendingOpen） ----
    int  openWindow(const char* configId);

    // ---- 打开警告窗并注入内容（业务文本由打开方提供） ----
    int  openWarning(const char* title, const char* msg);

    // ---- 统一文本输入系统（输入框唯一认知：焦点/字符流/光标相位全系统管理） ----
    // 页面与悬浮窗处理器同协议接入（requestFocus / focused / caretOn）；
    // 字符流在 handleInput 帧首由系统统一消费，外部无需转发
    TextInputSystem& textInput() { return textInput_; }
    // ---- 环形菜单悬浮球（全局悬浮层：黑色三横线球 / 点击展开环形菜单） ----
    // 默认禁用（测试入口：--orbopen 启用并展开）；禁用时 handleInput/update/render 全短路
    OrbMenuSystem& orbMenu() { return orbMenu_; }

    // ---- 交互状态查询（调试/主界面判断点击是否被悬浮窗系统消费） ----
    bool consumedThisFrame() const { return mouseConsumed_; }
    int  activeId() const { return activeId_; }
    int  mode() const { return mode_; }
    // 本次指针是否来自手指（扩展代码按它区分「鼠标停留」与「触摸按住」两种提示口径）
    bool isPointerTouch() const { return pointerTouch_; }

    // ---- 本次滚轮的修饰键（系统旁路，业务禁止自己读键） ----
    // handler 的 wheel 回调签名只有 delta，拿不到 Input；而「Ctrl+滚轮缩放 /
    // 裸滚轮平移 / Shift+滚轮横移」是沙盘容器的既定语义，修饰键必须由系统给。
    bool wheelCtrl() const { return wheelCtrl_; }
    bool wheelShift() const { return wheelShift_; }
    // 本帧滚轮是否已被悬浮窗/区域/沙盘吃掉。业务（如快捷栏滚轮切格）只在
    // 它返回 false 时才用滚轮 —— 自己再 hitTest 一遍等于第二套判定，禁止。
    bool wheelConsumed() const { return wheelConsumed_; }

    // ---- 中键（系统派发：沙盘平移 / 滚轮容器平移滚内容；不参与控件命中、不抢左键状态机） ----
    // 业务不再自己读中键推进沙盘（否则系统与业务各推一次 = 双倍位移）。
    bool midDown() const { return midDown_; }
    const Vec2& midPos() const { return midPos_; }

private:
    // 按下路由（左键）
    bool onMousePressed(const Vec2& m);
    // 右键路由（上下文菜单唯一入口）：只派发 handler.rightClick，不改层级、不动文本焦点、
    // 不参与 drag/release 状态机（右键菜单是一次性动作，松手即结束）
    bool onMouseRightPressed(const Vec2& m);
    // 移动路由（拖拽推进 + hover 刷新）
    void onMouseMove(const Vec2& m, bool anyButtonDown);
    // 释放路由（结束当前模式）
    void onMouseReleased(const Vec2& m);
    // 长按轮询：按下后按住不动、位移没超过抖动阈值，超过阈值时长就派发 handler.longPress。
    // 计时归系统（业务不自己记按下时刻）；触发后触屏那次松手不再补发点击。
    void pollLongPress(const Vec2& m, bool buttonDown);
    // 滚轮路由（穿透语义 + 区域滚动）
    bool onWheel(const Vec2& m, float delta);
    // 双指平移（触摸手势的系统派发入口）：只作用于**容器内容**——
    // 沙盘 = 平移/捏合缩放；滚轮容器 = 平移滚内容；外围空白一律不响应（绝不移窗）。
    void onTwoFingerPan(const Vec2& centroid, const Vec2& delta, float zoom);
    // 手势结束：收尾沙盘拖拽 / 解锁目标容器
    void endTwoFingerPan();
    // 中键按下：起手探测（沙盘 → 平移；滚轮容器 → 平移=滚内容；空白 → 不响应）。
    // 与双指手势同一套口径：只喂容器，绝不移窗、绝不动层级。
    void beginMidPan(const Vec2& m);
    // 中键拖动推进
    void midPanDrag(const Vec2& m);
    // 中键松开：收尾沙盘拖拽
    void endMidPan();
    // 整窗移动的唯一落点（MODE_MOVE 与双指手势共用）：屏幕内 clamp + 回写相对坐标
    void applyWindowMove(WindowInstance& win, float nx, float ny);
    // 触屏"轻点"补发：按下时先挂起（容器内部要等「有没有滑动」），确认是点击后
    // 原样走一次内容派发（滚动条 → 处理器 click → 立刻 release）。
    void replayTouchClick(WindowInstance& win, const Vec2& m);
    // 快捷键路由（0-9 = 配置表索引，Escape = 关闭栈顶）
    void onKeys(Input& in);

    // 执行标题栏按钮动作（统一按钮系统返回的动作枚举）
    void execBtnAction(WindowInstance& win, int action, const Vec2& m);

    // 剪辑板/字号语义动作派发（给最上层窗的处理器一次机会；系统不认识业务名）
    bool dispatchClipAction(int action);

    // ---- id驱动交互状态（规范 §9，禁止存窗口指针） ----
    int  activeId_ = -1;       // 当前交互窗口实例 id
    int  mode_ = MODE_NONE;    // 当前交互模式
    int  offX_ = 0, offY_ = 0; // 按下时的偏移（拖拽/缩放/球）
    bool mouseConsumed_ = false; // 本帧按下是否被悬浮窗系统消费
    bool ballMoved_ = false;   // 悬浮球本次按下是否发生拖动（区分点击恢复）
    bool wheelCtrl_ = false;   // 本次滚轮按住 Ctrl（缩放语义）
    bool wheelShift_ = false;  // 本次滚轮按住 Shift（横移语义）
    bool wheelConsumed_ = false; // 本帧滚轮是否被窗口/区域/沙盘消费
    bool midDown_ = false;     // 中键按住中（系统派发平移；不参与左键拖拽状态机）
    Vec2 midPos_;              // 中键当前位置（窗口坐标）
    // ---- 中键平移（与双指手势同一套「只喂容器」口径） ----
    int  midWinId_ = -1;       // 本次中键平移作用的窗口（id 驱动）
    int  midKind_  = 0;        // 0=未命中 1=沙盘（平移） 2=滚轮容器（平移=滚内容）
    std::string midRegion_;    // midKind_==2 时的区域 id
    Vec2 midLast_{0, 0};       // 上一帧中键位置（滚轮容器要算位移）
    // ---- 触摸手势（双指）与单指容器滚动 ----
    int  panWinId_ = -1;       // 本次手势作用的窗口（id 驱动，跨帧不存指针）
    int  panKind_  = 0;        // 0=未起手 1=沙盘（平移/缩放） 2=滚轮容器（平移=滚内容）
    std::string panRegion_;    // panKind_==2 时的区域 id
    bool pointerTouch_ = false; // 本次指针来自手指（触屏才有"轻点/滑动"仲裁）
    // 单指按下先挂起：容器内滑动 = 滚内容，轻点 = 补一次点击（见 replayTouchClick）
    std::string touchHoldRegion_;   // 挂起时所在的区域 id（空 = 不在容器内）
    Vec2 touchDown_{0, 0}, touchLast_{0, 0};
    // 长按：按下时刻/按下点 + 是否已触发（计时归系统，业务只实现 handler.longPress）
    //   鼠标与触屏共用：按下后按住不动超过 kLongPressSec 就派发一次。
    //   触屏系统常把「按住」翻译成右键，所以右键那一侧业务另有入口（见背包处理器）。
    std::chrono::steady_clock::time_point pressAt_{};
    Vec2 pressPos_{0, 0};
    bool longPressFired_ = false;
    TextInputSystem textInput_; // 统一文本输入系统（每应用一份；焦点/字符流/光标单源）
    OrbMenuSystem   orbMenu_;   // 环形菜单悬浮球（每应用一份；物理/动画/命中/绘制单源）

    // ---- 帧驱动幂等标记（宿主每帧帧首经 beginHostFrame 复位） ----
    bool inputDrivenThisFrame_ = false;
    bool framedThisFrame_      = false;
};

// 旧全局单例 g_winMgr：多应用架构后由 AppFwd.h 宏转发到当前应用的
// winMgr 成员（每应用独立输入路由/交互状态，彻底分离）

} // namespace ui