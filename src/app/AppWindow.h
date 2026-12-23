// AI生成
#pragma once
// ============================================================
// 应用窗口（多应用架构核心，升级于 2026-10-19）
//
// 一个 AppWindow = 一个完整独立的 UI 应用实例：
//   平台窗口(Window) + 渲染设备(RenderDevice) + 输入状态(Input)
//   + 三档字体 + 内容处理器(AppContentHandler，见 AppContent.h)
//   + ★独立悬浮窗架构：LayerStack / WindowManager / RegionSystem / UiContext
//
// 内容处理器（父子应用窗口 / 绘制单独 / 名字单独）：
//   内容不再是硬编码 MainUI，而是按名分发的 AppContentHandler
//   （对齐悬浮窗 HandlerRegistry 的配置驱动思想）。
//   - 默认 "main" = 复用主绘制 MainUI（「调用主绘制偷懒」，打开即完整 UI）
//   - "test" = 子窗口测试内容（居中一行「测试win窗口」，不绘制主界面按钮）
//   - 注册新处理器 → 不同应用窗口绘制不同内容（绘制单独）
//   - 窗口标题名字由 createApp 的 title 单独指定（名字单独）
//
// ★主子级应用窗口（本轮升级）：
//   - createApp 可指定 parentId：子窗口绑定父窗口（父子语义）
//   - 父关子关：AppManager::destroyApp 级联递归销毁全部子孙窗口
//   - 子窗口大小由 createApp(w,h) 单独设置；
//     渲染位置（屏幕摆放）由宿主 setWindowPos 设置（NewAppRequest.x/y
//     显式指定，或默认 = 父窗口位置 + 级联偏移）
//   - 子窗口可禁止悬浮窗（allowSuspendWindows=false）：
//     WindowManager::handleInput / frame 检测 appSuspendWindows() 直接
//     短路 → 该应用内所有悬浮窗/悬浮窗不显示、不交互（快照迁移时若
//     栈内已有悬浮窗，仅本应用内不可见，不影响其他应用）
//   - 父子关系跨重启保持：AppSnapshot 记录 content/allowSuspendWindows/
//     parentIdx（快照数组内下标），F2 切后端重启后按序重建重绑
//
// 分离语义（用户需求：每个应用窗口支持单独的悬浮窗架构）：
//   - 应用 A 的悬浮窗栈与应用 B 完全隔离，互不可见互不影响
//   - 输入路由(WindowManager)按应用独立：A 拖拽不影响 B
//   - 区域系统(RegionSystem)滚动状态按应用独立
//   - UiContext 尺寸/缩放按应用独立（视觉参数亦独立：设置面板
//     在哪个应用里调，就只影响哪个应用）
//   - 每应用独立 GL 上下文（不共享，彻底隔离零跨上下文陷阱；
//     代价：字体图集/shader 每应用一份，默认单应用无额外开销）
//
// 帧驱动（单线程逐应用）：
//   for app : apps { app->frame(); }   // 内部设置 currentApp
//   所有旧全局单例引用（AppFwd.h 宏）在栈帧内自动指向本应用。
//
// 生命周期请求（帧末由宿主循环统一处理，遍历中不改容器）：
//   shouldClose()          X 按钮/请求关闭 → 帧末销毁（级联子窗口）
//   backendSwitchRequested()  快照重建切后端（当前无按键触发，保留外壳能力）
//   newAppRequest()        F4/扩展按钮 → 帧末按请求参数新建应用窗口
//
// 快照迁移（AppSnapshot）：悬浮窗实例不含 GL 资源（纯绘制数据），
// 跨上下文/跨后端整体 move 安全——重启不丢用户的悬浮窗布局。
// ============================================================

#include "../core/Input.h"
#include "../platform/Window.h"
#include "../render/RenderDevice.h"
#include "../ui/win/UiContext.h"
#include "../ui/win/BusinessCtx.h"
#include "../ui/win/LayerStack.h"
#include "../ui/win/WindowManager.h"
#include "../ui/win/RegionSystem.h"
#include "../ui/win/DropdownSystem.h"
#include "../ui/win/SplitterSystem.h"
#include "../ui/win/SandboxSystem.h"
#include "../ui/win/KeyRouter.h"
#include "AppContent.h"
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace ui {

// ====== 新建应用窗口请求（帧末由宿主统一消费，遍历中不改容器铁律） ======
// 语义：业务代码（调试窗按钮/F4/未来任意入口）在帧内任意时刻填好请求
// 调 requestNewApp()；宿主主循环帧末统一 createApp——请求参数完整描述
// 「开一个什么样的窗口」，不硬编码在主循环里（扩展优先）。
struct NewAppRequest {
    bool valid = false;                // 请求有效位（requestNewApp 统一置位；帧首复位）
    int w = 1280, h = 720;             // 窗口大小（子窗口可单独指定）
    int x = -1, y = -1;                // 屏幕渲染位置（-1 = 默认级联偏移；
                                       //   有父 = 父窗口位置+40 偏移，无父 = 80+40*i）
    int parentId = -1;                 // 父应用 id（-1 = 独立窗口；父关子关）
    bool allowSuspendWindows = true;   // 是否允许悬浮窗（子窗口可禁）
    std::string content = "main";      // 内容处理器名（"main"/"test"/...注册表按名分发）
};

// ====== 应用快照：F2 切后端重启时整体迁移 ======
struct AppSnapshot {
    bool valid = false;
    LayerStack layerStack;    // 悬浮窗栈整体迁移（含待打开队列/悬浮球态）
    RegionSystem regions;     // 区域滚动状态迁移
    DropdownSystem dropdowns; // 下拉展开/滚动状态迁移
    SplitterSystem splitters; // 分割条 hover/拖拽状态迁移
    SandboxSystem sandboxes;  // 沙盘 zoom/pan 状态迁移
    UiContext ctx;            // 视觉参数 + 旧尺寸（新窗口 rescale 基准）
    int winW = 1280, winH = 720;  // 物理窗口尺寸（重建沿用）
    // ---- 主子级属性迁移（重启后保持同内容/同限制/同父子关系） ----
    std::string content = "main";      // 内容处理器名（重建按名分发同内容）
    bool allowSuspendWindows = true;   // 悬浮窗许可（子窗口禁悬浮窗状态保持）
    int parentIdx = -1;                // 父应用在快照数组中的下标（宿主打快照时填；
                                       //   重建按下标顺序先父后子 → 重绑新 id）
    std::string title;                 // 窗口标题（空 = 宿主默认生成）
};

// ====== 应用窗口 ======
class AppWindow {
public:
    ~AppWindow();

    int  id() const { return id_; }
    Backend backend() const { return backend_; }
    const std::string& title() const { return title_; }
    bool shouldClose() const { return closeRequested_; }

    double appElapsedSec() const {  // 游玩时长（秒，退出确认面板显示）
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - appStartTime_).count();
    }

    // ---- 主子级属性 ----
    int  parentId() const { return parentId_; }              // -1 = 无父（独立窗口）
    void setParentId(int id) { parentId_ = id; }             // 宿主重建后重绑（父 id 会变）
    bool allowSuspendWindows() const { return allowSuspendWindows_; }  // false = 禁悬浮窗

    // ---- 每应用独立的悬浮窗架构子系统（public：宿主/调试直查） ----
    UiContext      ctx;         // 尺寸/缩放/视觉参数（旧 g_uiCtx）
    BusinessCtx    businessCtx; // 业务上下文（hideHud/autoOpenModPage/账号登录态）
    LayerStack     layerStack;  // 悬浮窗栈（旧 g_layerStack）
    WindowManager  winMgr;      // 输入路由 + 帧时序（旧 g_winMgr）
    RegionSystem   regions;     // 区域系统（旧 g_regions）
    DropdownSystem dropdowns;   // 下拉选择系统（系统派发：全引擎下拉唯一实现）
    SplitterSystem splitters;   // 分割器系统（系统派发：全引擎分割条唯一实现）
    SandboxSystem sandboxes;    // 沙盘系统（系统派发：可平移可缩放无限画布）
    KeyRouter      keys;        // 键路由（系统派发：热键唯一实现，见 KeyRouter.h）

    // ---- 帧驱动（内部：设置 currentApp → 泵事件 → update → render） ----
    void frame();
    // 本帧真实步长（秒）：宿主帧首 steady_clock 采样并钳制 0~0.1s，
    // 悬浮窗帧时序（淡入淡出/弹出动画）用这一个值；与帧率解耦，禁止二次累计。
    float frameDt() const { return frameDt_; }

    // ---- 生命周期请求（宿主帧末处理） ----
    bool backendSwitchRequested() const { return backendSwitch_; }
    // 新建窗口请求（电平语义：帧内任意时刻置位 → 帧首复位 → 帧末宿主消费；
    // 默认参数 = 独立 main 窗口，即 F4 快捷键语义）
    const NewAppRequest& newAppRequest() const { return newAppReq_; }
    void requestNewApp(NewAppRequest r = NewAppRequest()) {
        r.valid = true;
        newAppReq_ = std::move(r);
    }
    // 内容处理器切换（同窗口内换页）：帧内任意时刻请求，update 之后统一生效
    // （先 shutdown 旧视图再 init 新视图，避免在旧视图回调内析构自身）
    void requestContentSwitch(const std::string& name) {
        pendingContent_ = name;
        contentSwitchPending_ = true;
    }
    // 切渲染后端（F4 设置「渲染后端」下拉）：置「待生效」位 → 下一帧帧首转成
    // backendSwitch_ 供宿主消费 → 宿主帧末 takeSnapshot、换 Backend 重建、applySnapshot。
    // 为什么两级：frame() 帧首会复位 backendSwitch_（电平语义），直接置它会被同帧清掉。
    // 只置位、不在这里碰设备：设备生命周期只能在宿主结构段里动。
    void requestBackendSwitch() { backendSwitchPending_ = true; }
    void requestClose() { closeRequested_ = true; }
    // X按钮关闭：1次打开退出确认窗，2次强制关闭（自绘标题栏X和GLFW X共用）
    void requestExitOrClose();

    // ---- 快照迁移（重启不丢悬浮窗） ----
    AppSnapshot takeSnapshot();          // 移出（本应用随即销毁；含内容/限制/标题）
    void applySnapshot(AppSnapshot&& s); // 注入新应用（内容 init 前调用）

    // ---- 平台/资源访问（内容处理器基元） ----
    Window& window() { return *window_; }
    Input&  input()  { return input_; }
    RenderDevice* device() { return device_.get(); }
    Font* font()      { return font_.get(); }
    Font* smallFont() { return smallFont_.get(); }
    Font* bigFont()   { return bigFont_.get(); }
    Font* fallbackFont() { return fallbackFont_.get(); }   // P3.5 回退字体（自测 --i18ntest 用）
    // 布局逻辑尺寸 = 宿主窗口客户区物理尺寸（画质只改光栅像素，不改布局）
    void logicSize(int& lw, int& lh) const;

    // ---- 嵌入子窗口（「模拟底」：分割区 Space 里跑一份独立 AppContent，见 ui/screen/SpaceAppContent.cpp）----
    // 不建平台窗口/设备/字体：共用宿主设备与字体指针，自带一份 ctx / 悬浮窗栈 / 区域系统 / 内容状态；
    // 逻辑尺寸 = 区域内尺寸（logicSize 覆盖 + logicW_/logicH_），渲染由宿主 Space 平移进区域矩形、
    // 输入由宿主 Space 合成一份本地 Input（见 SpaceAppContent.cpp）。不进 AppManager。
    static AppWindow* createEmbedded(AppWindow* host, const char* contentName, int w, int h);
    static void destroyEmbedded(AppWindow* app);     // 先内容 shutdown 再释放
    bool isEmbedded() const { return embedded_; }
    AppWindow* embedHost() const { return embedHost_; }   // 嵌入子窗的宿主（openWindow 直接开宿主那层，不嵌套）
    void setEmbeddedSize(int w, int h);              // 区域尺寸变化：改逻辑尺寸并通知内容 resize
    void setFrameDt(float dt) { frameDt_ = dt; }     // 嵌入子窗帧步长（宿主 Space 每帧下发）

    // 世界页多指：原始触点表（客户区像素 → 逻辑坐标，与 Input::mouse 同一口径）。
    // 返回本帧按着的手指数；pos/ids 可为空（只数数量）。世界页靠它做
    // 「一根手指推摇杆 + 另一根手指转视角」这类并发手势，UI 层仍走合成鼠标。
    int touchContacts(Vec2* pos, unsigned long long* ids, int cap) const;

    // 内容处理器私有态（AppContent 处理器 init 创建 / shutdown 释放）
    const AppContentHandler* content() const { return content_; }
    void* contentData() const { return contentData_; }
    void  setContentData(void* d) { contentData_ = d; }

    void setWindowPos(int x, int y);            // 屏幕摆放位置（子窗口渲染位置）
    void windowPos(int& x, int& y) const;       // 查询屏幕位置（父级联偏移基准）

    // 按当前逻辑高 + UI 缩放重烘焙三档字体（窗口缩放后保清晰；
    // Resize 后帧内去抖触发；force=true 绕 2px 防抖——UI 缩放离散
    // 提交单次调用，微小档位差也须烘焙到位）
    void refreshFonts(bool force = false);

    // 就地换全局字体文件（F4「默认字体」用）：三档字体对象地址不变，
    // 只重读文件 + 按当前逻辑高/UI 缩放重新烘焙。字体已坏的档不拆旧的。
    void reloadFontsFrom(const std::string& absPath);

    // 创建应用窗口（完整初始化：窗口→设备→快照恢复→字体→内容处理器）。
    // content 内容处理器名（默认 "main" 复用主绘制）；snap 非空时从快照恢复；
    // parentId 父应用 id（-1 = 独立）；allowSuspendWindows 是否允许悬浮窗；
    // frameMode 建窗初始外壳形态（0=系统边框 1=无系统装饰；见 UiContext::frameMode）。
    // 运行期切换不重建窗口：由 syncWindowFrame 在帧边界调 Window::setDecorated 生效。
    // 失败返回 nullptr。
    static AppWindow* createApp(int w, int h, const char* title, Backend backend,
                                AppSnapshot* snap = nullptr,
                                const char* content = "main",
                                int parentId = -1,
                                bool allowSuspendWindows = true,
                                int frameMode = 0);

private:
    AppWindow(int id, int w, int h, const char* title, Backend backend,
              int parentId, bool allowSuspendWindows, int frameMode);
    AppWindow(int embedId, int w, int h);   // 嵌入子窗口构造（不建平台窗口；embedded_=true，逻辑尺寸 w×h）

    // ---- 应用级自绘标题栏（frameMode=2 引擎边框时生效；单一实现，零页面改动） ----
    float appChromeScale() const;              // 顶栏布局缩放单源（与 MainUI 同基准）
    float appBarH() const;                     // 当前逻辑像素高度（按声明形态计算，0 = 未显示顶栏）
    void  drawAppTitleBar(RenderDevice* dev);  // 底板 + - 口 X + 标题文字
    bool  handleAppChrome();                   // 命中/拖动/双击最大化（先于内容消费）
    // 自绘标题栏原生命中裁定（挂到 Window::setHitTest，经 WM_NCHITTEST 生效）：
    // 客户端像素坐标 → 1=HTCLIENT（自绘按钮/贴边缩放自行处理）/ 2=HTCAPTION
    // （交系统原生拖动：自带 Aero 贴靠、拖到顶最大化的系统手感）。0=不干预。
    int   appChromeHitTest(int cx, int cy) const;

    void initDevice();      // VK 尝试 → GL 回退
    void initFonts();       // 三档字体（fontScale = 逻辑高/720）
    // 外壳形态帧边界同步（唯一消费点）：ctx.frameMode() 变化 →
    // Window::setDecorated 运行期改装饰；同时按声明形态重算顶栏占位高，
    // 占位变化时统一通知内容层重排（三档形态中途互切都走这一条路）。
    // 不销毁窗口、不重建 GL 上下文（嵌入式世界持有宿主窗口与 GL 资源）。
    void syncWindowFrame();
    // 画质帧边界同步（唯一消费点）：画质单源 → 离屏光栅像素尺寸。
    // 运行期即时下发，不重启窗口、不改逻辑布局/字体/命中（嵌入式 3D
    // 世界持有宿主窗口与 GL 资源，任何重建都属高危）。
    void syncQuality();
    int  id_ = 0;
    Backend backend_;
    // ---- 嵌入子窗口（无平台窗口；见 createEmbedded / SpaceAppContent.cpp）----
    bool embedded_ = false;
    int  logicW_ = 0, logicH_ = 0;   // 逻辑尺寸覆盖（0 = 用平台窗口尺寸）
    AppWindow* embedHost_ = nullptr; // 嵌入子窗的宿主（createEmbedded 写；见 appEmbeddedOpenWindow）

    std::unique_ptr<Window> window_;
    std::unique_ptr<RenderDevice> device_;
    Input input_;
    // 帧事件缓冲复用（性能优化）：drainEvents 每帧高频调用，
    // 成员 clear() 保容量零堆分配——旧实现每帧局部构造/析构 vector
    std::vector<Event> events_;
    // 字体预热文案缓冲复用（性能优化）：同 events_ 理由，
    // collectText 拼接每帧高频，clear 保容量零堆分配
    std::string allText_;
    std::unique_ptr<Font> font_, smallFont_, bigFont_;
    const AppContentHandler* content_ = nullptr;  // 内容处理器（默认 "main"）
    void* contentData_ = nullptr;                 // 处理器私有视图实例
    // 统一键注册表（唯一键表）：每行 = 一个键 + 作用域 + 动作。
    // 作用域三档都是同一字段：KSCOPE_ALL（全局）/ KSCOPE_ONLY + 白名单
    // （1 个底或 N 个底）。想全局就登记全局档并写 reason；想换作用域，
    // 只改这一行数据，不改判定代码、不往各内容页抄表。
    std::vector<KeyBinding> keyBindings_;
    void buildKeyBindings();                     // 建表一次（createApp 内调用）

    // ---- 悬浮窗随窗口缩放（系统接缝，唯一实现）----
    // 内容页不再各写一份：历史有 4 份重复（MainUI/GameHome/BasePage/StartPage），
    // 3D 世界页漏写 → 「游戏页调窗口大小，已开的悬浮窗不跟随」。
    // 基准取 contentLw_/contentLh_（上一次下发内容页的逻辑尺寸）——ctx.winW/winH
    // 在帧首已被归一为当前值，不能当 rescale 旧尺寸用。
    void relayoutOverlays(int lw, int lh);
    int  contentLw_ = 0, contentLh_ = 0;

    // ---- 一帧的九步（原 357 行单函数按阶段拆开，声明顺序即调用顺序）----
    // frame() 只留「先干什么、后干什么」，每步的细节各自成函数。
    void frameBegin();      // 帧步长 / 画布尺寸 / 字体指针 / 悬浮窗帧首 / 请求复位
    void pumpEvents();      // 本窗口事件队列 + 输入状态机
    void applyResize(int wpx, int hpx, std::chrono::steady_clock::time_point now);
    void syncTouchContacts();   // 触点表入账（鼠标当伪触点）
    bool pollLifecycle();       // 关闭请求/画质同步/标题栏占位；返回 false = 本帧中止
    void applyRoundCorner();    // 自绘模式圆角下发
    void routeKeys();           // 键路由 + 悬浮窗帧首输入
    void syncImeFocus();        // P3.2：文本焦点/光标几何 → 平台 IME（上下文开关 + 候选窗定位）
    void handleLifecycle();     // P3.7：Android 生命周期钩子（Pause/Resume/LowMemory/ConfigChanged/Back）
    void applyContentSwitch();  // 同窗口换页
    struct FramePacket* beginRecording();          // 多线程取包进录制（单线程返回空）
    void bakeFontsIfNeeded();   // 字体重烘焙（去抖 / UI 缩放立即）
    void prepareFrame();        // FSAA + beginFrame + 清屏 + 字体图集预热
    void drawToastOverlay();    // 全局 toast（浮层提示-下 / -中）
    void drawFloatTextOverlay(); // 悬浮式文本（多条并发，屏幕 25% 线起上移淡出）
    void endRecording(struct FramePacket* pkt);    // 结束录制并提交渲染线程
    void samplePerf(std::chrono::steady_clock::time_point frameStart);
    std::string pendingContent_;                  // 待切换的内容处理器名
    bool contentSwitchPending_ = false;           // 换页请求电平（update 后统一生效）
    std::string title_;

    // 主子级属性（-1 = 无父；false = 禁悬浮窗）
    int  parentId_ = -1;
    bool allowSuspendWindows_ = true;

    // 渲染缩放（逻辑分辨率 → 实际窗口）
    float devSx_ = 1.0f, devSy_ = 1.0f;

    // 字体动态重烘焙（Resize 置 dirty + 记时戳；渲染前距末次 Resize ≥100ms
    // 或本轮鼠标已松开才重建——拖拽边缘每帧 Resize 不触发 pack+上传，
    // 停手/松手后一次转清晰；250ms 时能看出明显糊感）
    bool fontsDirty_ = false;
    std::chrono::steady_clock::time_point lastResizeT_;

    // UI 缩放烘焙对齐（initFonts 末尾置初值；frame 内检测 ctx.uiScaleEff
    // 变化 → 立即 force 重烘焙：字号密度含 uiScale，密度不跟上则 UI 缩放
    // 只能顶点拉伸旧位图 → 糊（"字体没有缩放"根因）。用生效倍率比较：
    // 用户档位被屏幕兜底压低时也要重烘焙）
    float lastUiScaleApp_ = 1.0f;
    // 上一次真正生效的页面缩放（relayoutOverlays 的新旧基准）。UI 缩放提交时
    // 画布尺寸不变，必须靠它比较出「缩放变了」，否则悬浮窗永不重排（旧 bug）。
    float lastPageScale_ = 0.0f;

    // 生命周期请求标记（帧首复位 + 帧末由宿主处理）
    bool closeRequested_ = false;
    int  exitXCount_ = 0;       // X按钮关闭计数（0=未触发，1=已打开警告窗，≥2=强制关闭）
    std::chrono::steady_clock::time_point appStartTime_;  // 应用启动时间（游玩时长）
    bool backendSwitch_  = false;
    bool backendSwitchPending_ = false;   // 切后端请求（帧首转成 backendSwitch_，见 requestBackendSwitch）
    NewAppRequest newAppReq_;    // 新窗口请求（valid=true 才有待消费请求）

    // 已下发到设备的光栅像素尺寸（帧边界比对，避免每帧重复下发）
    int appliedPixelW_ = 0, appliedPixelH_ = 0;

    // 已落地到平台窗口的外壳形态（帧边界比对用；-1 = 尚未落地）
    int appliedFrameMode_ = -1;

    // ---- 自绘标题栏拖动态（frameMode=1；绝对屏坐标锚定，防每帧回弹闪烁） ----
    // 自绘标题栏拖动改由 Windows 系统原生接管（Window::setHitTest →
    // WM_NCHITTEST 返 HTCAPTION），不再自写拖动状态机（原 barDragging_* /
    // lastBarClickT_ 已移除）。

    // ---- 应用窗口圆角（自绘模式；值/宽高/最大化/后端 变化才重下发）----
    // GL = 引擎 SDF 圆角遮罩（device->setWindowCornerMask + 逐像素透明窗口）；
    // VK = 平台层 Window::setRoundCorner 兜底；lastRoundSdf_ = 上次是否走 SDF 遮罩
    int lastRoundPx_ = -1, lastRoundW_ = -1, lastRoundH_ = -1;
    bool lastRoundSdf_ = false;

    // ---- 自绘边框缩放（frameMode=1；无系统边框后由引擎接管 8 向缩放）----
    int   barResizeDir_ = 0;                 // 位掩码 1左 2右 4上 8下（0=未在缩放）
    float barResizeMouseX_ = 0, barResizeMouseY_ = 0;   // 按下时窗口内逻辑坐标
    int   barResizeWinX_ = 0, barResizeWinY_ = 0;        // 按下时窗口屏幕矩形
    int   barResizeWinW_ = 0, barResizeWinH_ = 0;
    float barResizeDevX_ = 1.0f, barResizeDevY_ = 1.0f;  // 按下时 物理/逻辑 比（锚定）
    int   barResizeLastX_ = 0, barResizeLastY_ = 0, barResizeLastW_ = 0, barResizeLastH_ = 0;
    bool  barResizeValid_ = false;

    // ---- 帧步长单源（宿主 frame 帧首采样；悬浮窗帧时序/动画共用） ----
    float frameDt_ = 0.f;
    std::chrono::steady_clock::time_point lastFrameT_;
    bool hasLastFrameT_ = false;

    // FPS 统计（帧率/帧时实测值归 src/core 帧率单源，这里只留分布日志的窗口）
    std::chrono::steady_clock::time_point lastFpsTime_;
    // 每秒帧耗时分布（性能观测：日志输出 avg/min/max，定位波动尖峰来源）
    float secMinMs_ = 1e9f, secMaxMs_ = 0.f, secSumMs_ = 0.f;
    int   secN_ = 0;

    // ---- P3.5 末尾追加：字体回退字体（主字体缺字形时兜底；按主字体同档 pxNormal 烘）----
    std::unique_ptr<Font> fallbackFont_;
    // ---- P3.6 末尾追加：已落地 DPI 倍率（变化才打日志/重烘焙）----
    float appliedDpiScale_ = 1.0f;
    // ---- P3.7 末尾追加：本帧待处理的 Android 生命周期事件（LifecycleKind 值队列）----
    std::vector<int> pendingLifecycle_;
    // ---- P3.8 末尾追加：超预算告警节流（≥2s 一条）与计数 ----
    std::chrono::steady_clock::time_point lastPerfWarnT_;
    bool hasPerfWarnT_ = false;
};

// ====== 应用管理器（多应用容器 + 当前应用指针） =====
class AppManager {
public:
    // 创建并接管一个应用窗口（转发 AppWindow::createApp）
    static AppWindow* createApp(int w, int h, const char* title, Backend backend,
                                AppSnapshot* snap = nullptr,
                                const char* content = "main",
                                int parentId = -1,
                                bool allowSuspendWindows = true,
                                int frameMode = 0);

    static void destroyApp(AppWindow* app);            // 帧末安全销毁（父级联子）
    static void destroyAll();                          // 进程退出清理
    static const std::vector<std::unique_ptr<AppWindow>>& apps();
    static AppWindow* current() { return current_; }
    static void setCurrent(AppWindow* a) { current_ = a; }
    static AppWindow* first();                         // 首应用（兜底/空判）
    static AppWindow* findById(int id);                // 按 id 查找（父子绑定校验）
    static int  count();
    static int  nextAppId();                           // 应用 id 分配器（现存最大 id+1，防复用冲突）

private:
    static std::vector<std::unique_ptr<AppWindow>> apps_;
    static AppWindow* current_;
};

// 全局换字体（F4 设置「默认字体」/ 文本快捷面板「设为系统字体」共用）：
// rel = 相对资源根的字体路径（空 = 不做）。所有应用窗口的三档字体就地
// 重载 —— 对象地址不变，页面里缓存的 Font* / g_uiCtx.font 不会悬垂。
bool applyGlobalFont(const std::string& rel);

} // namespace ui