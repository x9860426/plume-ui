// AI生成
#pragma once
#include "../core/Event.h"
#include <vector>
#include <functional>

struct GLFWwindow;

namespace ui {

// 平台窗口封装（多应用架构：每 AppWindow 各持一个）。
// 事件分流：GLFW 回调按窗口 userPointer 把事件 push 进各自
// pending_ 队列；pollEvents 只取走本窗口的事件（glfwPollEvents
// 为全局泵，一次调用全部窗口的回调都会入各自队列，互不串扰）。
// 每窗口独立 GL 上下文（不共享——彻底隔离，代价是字体图集/
// shader 每应用一份；默认单应用无额外开销）。
class Window {
public:
    // customFrame=true：去掉系统标题栏/边框（GLFW_DECORATED=FALSE），
    // 窗口 chrome 全部由引擎自绘（见 AppWindow 应用标题栏）。
    // 创建期由 GLFW hint 定初始形态；运行期由 setDecorated 改属性——
    // 两条路径都归平台层，GL/VK 后端共用同一条窗口通路，双渲染天然一致。
    Window(int w, int h, const char* title, bool useVulkan, bool customFrame = false);
    ~Window();

    bool valid() const { return glfw_ != nullptr; }
    bool shouldClose() const;

    bool customFrame() const { return customFrame_; }

    // 运行期切换系统装饰（外壳形态的唯一落地口）：
    // GLFW 3.3+ 的 glfwSetWindowAttrib(GLFW_DECORATED) 可在窗口存活期间改样式，
    // 窗口句柄 / GL 上下文 / 已上传纹理全部保持有效——嵌入式世界不会被重启打断。
    // decorated=true 系统边框（同时清掉自绘圆角区域）；false 无边框自绘。
    // 客户区尺寸随之变化：按 setSize 同协议补发 Resize，走完整适配链。
    void setDecorated(bool decorated);

    // ---- 自绘标题栏「原生拖动」（跟随 Windows 系统，不再自写一套拖动）----
    // 平台层挂 WndProc 钩子拦截 WM_NCHITTEST：把客户端像素坐标交给回调裁定，
    // 回调返回 Win32 HT 码（1=HTCLIENT 交引擎自绘；2=HTCAPTION 交系统原生
    // 移动——自带 Aero 贴靠/拖到顶最大化的系统手感）。未设置回调时平台层
    // 不干预（默认 HTCLIENT）。仅无边框自绘模式有意义。
    void setHitTest(std::function<int(int, int)> fn) { hitTest_ = std::move(fn); }
    int  winHitTest(int cx, int cy) const { return hitTest_ ? hitTest_(cx, cy) : 0; }
    void* origWndProc() const { return origWndProc_; }   // 原 WndProc（钩子供转发）

    // ---- 无边框模式下的窗口动作（自绘 - 口 X 的落点）----
    // 系统边框模式下同样可用（GLFW 与 WM 通路一致，双后端无差异）
    void minimize();                       // 最小化
    void toggleMaximize();                 // 最大化 ⇄ 还原
    bool isMaximized() const;              // 当前是否最大化（自绘 □ 双态用）

    // ---- 应用窗口圆角（自绘模式；系统边框模式无效）----
    // >0 = 圆角像素半径；<=0 = 直角。Win11 走 DWM 圆角偏好（抗锯齿圆角），
    // Win10 及更早落回 SetWindowRgn 区域裁圆。跨平台：非 Windows no-op。
    void setRoundCorner(int radiusPx);

    // ---- 窗口逐像素透明（present 帧缓冲 alpha 交 DWM 合成；GL 引擎圆角遮罩用）----
    // on=true：DwmEnableBlurBehindWindow 让 DWM 按帧缓冲 alpha 与桌面逐像素合成；
    // on=false：关掉（系统边框/直角时恢复不透明窗口）。
    // 由 AppWindow 帧内与圆角遮罩同源开关；非 Windows 平台 no-op。
    void setTranslucent(bool on);
    bool isFullscreen() const;             // 当前是否全屏（圆角须在全屏时让位）

    // ---- 自绘边角缩放的光标反馈（位掩码：1=左 2=右 4=上 8=下；0=默认箭头）----
    // 无边框模式无系统缩放边，缩放热区在客户区内侧由引擎命中；
    // 悬停到边/角时切标准缩放光标（GLFW 标准光标，双后端一致），提升精准手感。
    void setResizeCursor(int dir);
    // P3.3 光标形状唯一入口（tip::Shape 枚举：0 箭头 / 1 文本工字 / 2 手型 / 3 拖拽）
    // 由统一 TipSystem 判定命中控件后经 AppWindow 每帧写入（幂等：同形状不重设）。
    void setCursorShape(int shape);

    // ---- P3.6 高 DPI 与安全区 ----
    // DPI 倍率（96dpi = 1.0）：构造时 GetDpiForWindow（失败回退 GetDeviceCaps）初值；
    // 变化由 WM_DPICHANGED 推 EventKind::DpiChange，AppWindow 写入 ctx.dpiScale 参与 uiScaleEff。
    float dpiScale() const { return dpiScale_; }
    // 自测模拟 DPI 变化（--dpitest S）：推一条 DpiChange 事件（与真实 WM_DPICHANGED 同通路）
    void setDpiScaleForTest(float scale);
    // 安全区 inset（逻辑像素；Windows 全 0；Android 预留刘海屏/挖孔 hook，WindowAndroid 实现）
    void safeArea(float& l, float& t, float& r, float& b) const {
        l = safeL_; t = safeT_; r = safeR_; b = safeB_;
    }
    // 模拟安全区（自测/未来平台）：写 inset 后宿主布局自动避开
    void setSafeAreaForTest(float l, float t, float r, float b) {
        safeL_ = l; safeT_ = t; safeR_ = r; safeB_ = b;
    }
    // ---- P3.7 生命周期对齐 ----
    // 推一条 EventKind::Lifecycle 事件（PC 模拟入口，--lifetest S 用；Android 由 APP_CMD_*/BACK 直推）
    void postLifecycleForTest(int kind);

    // ---- 光标捕获所有权（嵌入式 3D 会话）----
    // 宿主窗口归 UI 所有：内容页退出时无条件归还光标输入模式。游戏侧可能
    // 直接把窗口设成 CURSOR_DISABLED，因此这里不能用「状态相同就跳过」的
    // 幂等判断——必须无条件设回 NORMAL，否则鼠标会遗留为隐藏/锁死状态。
    void releaseCursorCapture();

    // ---- 输入法开关（嵌入式 3D 会话）----
    // 控制玩家时摘掉窗口 IME 上下文：中文输入法合成态会吞掉 WASD / ~ / 空格，
    // 还会弹候选窗。归还光标时务必 enabled=true，否则 UI 里无法输入中文。
    void setImeEnabled(bool enabled);

    // ---- P3.2 自绘输入框 IME 接入（Win32 IMM32；其余平台退化为逐字符）----
    // 文本焦点同步（每帧由 AppWindow 调；幂等）：无文本焦点时摘掉 IME 上下文
    // （输入法不再吞空格/字母、不弹系统组合窗），有焦点时装回并接收 WM_IME_*。
    void setImeFocus(bool focused);
    // 输入光标位置（客户区像素；x < 0 = 无焦点/隐藏）。组合中位置变化即时刷新
    // 候选窗定位（ImmSetCompositionWindow / ImmSetCandidateWindow）。
    void setImeCaretPos(int clientX, int clientY, int clientH);
    // 自测入口（--imetest）：与真实 WM_IME_COMPOSITION / WM_IME_ENDCOMPOSITION
    // 同一条事件通路（不走真实输入法）：commitUtf8 上屏文本（可空）/ preeditUtf8
    // 组合串（可空）/ caretByte 组合串内光标（UTF-8 字节偏移）。
    void imeTestComposition(const char* commitUtf8, const char* preeditUtf8, int caretByte);
    void imeTestEndComposition();
#ifdef _WIN32
    // 窗口过程（uiWindowProc）转发入口：返回 true = 消息已消费（不再转 GLFW/DefWindowProc）
    void imeOnStartComposition();
    void imeOnComposition(unsigned int lparam);
    void imeOnEndComposition();
    bool imeOnRequest(unsigned int request, long long lparam);
    // P3.6 高 DPI：窗口过程 WM_DPICHANGED 入口 / 构造初始探测（hwnd = Win32 HWND）
    void dpiInitFromWindow(void* hwnd);
    void dpiOnChanged(unsigned int dpi, long long lparam);
#endif

    // Terminates the platform library (GLFW). Call once at process exit;
    // do NOT call per-window, otherwise re-initialization churns the
    // graphics driver and can stall on rapid backend switches.
    static void terminateGLFW();

    // 全局事件泵一次（主循环每帧仅调一次）：所有窗口的回调触发，
    // 事件经 userPointer 分入各自 pending_。多应用窗口务必只泵一次
    // （N 窗口各自调 glfwPollEvents 会 N 倍空转，拖低帧率）。
    static void pollAll();

    // 只取走本窗口队列（不泵全局事件；须先 pollAll），追加到 out。
    // 含 F11 全屏切换的 Resize 补发。
    void drainEvents(std::vector<Event>& out);

    void* nativeHandle() const;   // GLFWwindow*
    GLFWwindow* handle() const { return glfw_; }

    // F11 全屏切换（全屏→主显示器桌面分辨率；还原→回进入前位置尺寸）
    void toggleFullscreen();

    // 多应用窗口级联摆放（新窗口错位显示，避免完全重叠）
    void setPos(int x, int y);

    // 逻辑（屏幕坐标）尺寸调整：glfwSetWindowSize 内部走系统 WM 通路
    // （与用户拖拽边缘同源，framebufferSize 回调驱动完整 Resize 适配
    // 链——设备 resize/渲染缩放/字体重烘焙）。测试验证入口用
    // （--winsize）：绕开外部 SetWindowPos 的 DPI 二次缩放陷阱。
    void setSize(int w, int h);

    int width()  const { return w_; }
    int height() const { return h_; }

    // ---- 触摸屏（多指）：把手摸折算成「虚拟鼠标」事件 ----
    // 平台层构造时对窗口 RegisterTouchWindow，系统就不再把手摸提升成鼠标消息；
    // 触摸事件（WM_TOUCH）在这里自己折成本窗的 MouseMove / MouseDown / MouseUp：
    //   · 先按下的那根手指 = 主触点，驱动唯一光标（引擎是单光标 UI，鼠标/触摸同一条通路）；
    //   · 后按下的手指只登记，不抢光标 —— 多指同时按不会打断正在拖的控件/容器；
    //   · 主触点抬起时若还有别的手指按着，自动把主触点交给它（先补 Up 再补按下的 Move+Down），
    //     避免「一根手指松开整窗就废了」。
    // 触摸不产生右键与滚轮（滚轮仍靠鼠标；容器滚动用按住拖）。
    // 非 Windows 平台 no-op（事件由平台各自的触摸回调直接进队列）。
    void touchMessage(unsigned long long wparam, unsigned long long lparam);

    // 双指手势折算（≥2 指时由 touchMessage 末尾调用）：
    //   进手势 → 掐断已开始的单指点击链（补 Up），此后不再模拟鼠标；
    //   手势中 → 按两指质心位移发 EventKind::TouchPan（系统只喂沙盘/滚轮容器，
    //            绝不拿双指移窗）；
    //   退手势 → 发一条 fingers=0 的收尾事件（系统据此解锁目标容器）；
    //            若还剩一根手指，把它重新扶正成主触点并补 Move+Down，
    //            免得「双指之后单指怎么滑都没反应」。
    void updateTouchGesture();

    // 拖动/点击是否来自触摸（业务需要区分「手指」和「鼠标」时用）
    bool lastInputWasTouch() const { return touchActive_ || touchHeld_; }

    // ---- 原始触点表（世界页多指手势用；UI 层不要用，UI 只吃合成鼠标）----
    // 坐标 = 客户区像素（与 GLFW 鼠标坐标同口径，逻辑换算由 AppWindow 做）。
    int  touchCount() const;
    bool touchPoint(int i, unsigned long long& id, float& x, float& y) const;

    // ---- 文件拖放（glfwSetDropCallback 跨平台；路径 UTF-8） ----
    // 窗口拖入文件累积进队列；业务帧内轮询取走（取走即清空本批）
    // 取走全部路径（'\n' 分隔写入 buf）。
    // cap 不足（含结尾 0）不消费、返回所需字节数——调用方扩容后重取，防截断；
    // 成功返回写入字节数（含结尾 0）；队列为空返回 0
    size_t takeDroppedFiles(char* buf, size_t cap);

#if defined(__ANDROID__)
    // ---- Android 平台层入口（实现见 src/platform/android/WindowAndroid.cpp）----
    // 触摸/按键由 AndroidGlfw.cpp 的事件泵抓到后直接投到这里：AInputEvent 是
    // 平台结构，不进公共头（前向声明即可）。触摸折算口径与桌面 WM_TOUCH 一致：
    // 单指 = 虚拟鼠标，≥2 指 = TouchPan 手势。
    void androidMotionEvent(const void* ainputEvent);
    void androidKeyEvent(const void* ainputEvent);
    void androidRequestClose();
    void androidLifecycleEvent(int kind);   // P3.7 生命周期事件入队（APP_CMD_*/BACK 经 vb::dispatchLifecycle）
#endif

private:
    static void onMove(GLFWwindow*, double x, double y);
    static void onMouse(GLFWwindow*, int button, int action, int mods);
    static void onWheel(GLFWwindow*, double dx, double dy);
    static void onKey(GLFWwindow*, int key, int sc, int action, int mods);
    static void onChar(GLFWwindow*, unsigned int cp);
    static void onResize(GLFWwindow*, int w, int h);
    static void onClose(GLFWwindow*);
    static void onDrop(GLFWwindow*, int count, const char** paths);

    GLFWwindow* glfw_ = nullptr;
    void* imeCtx_ = nullptr;      // IME 上下文（HIMC），关闭时暂存、归还时装回
    bool imeDisabled_ = false;
    bool customFrame_ = false;    // 无系统边框（自绘 chrome）模式
    std::function<int(int, int)> hitTest_;   // WM_NCHITTEST 裁定（见 setHitTest）
    void* origWndProc_ = nullptr;            // 钩子链上的原 WndProc（转发用）
    int w_ = 0, h_ = 0;
    int restoreX_ = 0, restoreY_ = 0, restoreW_ = 1280, restoreH_ = 720;  // 全屏前窗口档案
    bool pendingResize_ = false;  // pollEvents 之外的尺寸变更（F11 全屏切换）：下帧 pollEvents 补发 Resize
    std::vector<Event> pending_;  // 本窗口事件队列（GLFW 回调按 userPointer 分流）
    std::vector<std::string> dropped_;  // 拖入文件路径队列（UTF-8；takeDroppedFiles 消费）

    // ---- 触摸状态（WM_TOUCH 折算用；见 touchMessage）----
    struct TouchPoint { unsigned long long id = 0; float x = 0.0f, y = 0.0f; };
    std::vector<TouchPoint> touches_;         // 当前按着的手指（按按下顺序）
    unsigned long long primaryTouch_ = 0;     // 主触点 id（0 = 无）
    bool touchHeld_ = false;                  // 已经向引擎发过 MouseDown
    bool touchActive_ = false;                // 最近一次输入是触摸（鼠标消息会清掉）
    Vec2 touchLast_{0.0f, 0.0f};              // 主触点最后位置（抬起/交接时补点用）
    // 触摸拖动整窗（自绘标题栏的 HTCAPTION 区）：系统原生拖动只认真实鼠标消息，
    // 触摸不产生 WM_NCLBUTTONDOWN，所以由平台层按屏幕位移自己 glfwSetWindowPos。
    bool touchDragWin_ = false;
    float touchDragSX_ = 0.0f, touchDragSY_ = 0.0f;   // 按下点（屏幕像素）
    int   touchDragWX_ = 0, touchDragWY_ = 0;         // 按下时窗口位置
    // 双指手势态（见 updateTouchGesture）：手势期间不模拟鼠标，只发 TouchPan
    bool  gestureMode_ = false;
    float gestureCX_ = 0.0f, gestureCY_ = 0.0f;       // 上一帧两指质心（客户区像素）
    float gestureDist_ = 0.0f;                        // 上一帧两指间距（捏合比用）
    // 触摸时间戳 + 失效标记（见 drainEvents 看门狗）：
    // Windows 会把触摸「提拔」成鼠标消息，触摸期间必须忽略这些提拔事件，
    // 但若系统吞了 Up、触点表清不掉，保护会让鼠标永久失效，所以超时后
    // 只解除保护（touchStale_），收到新的 WM_TOUCH 再恢复。
    double touchTime_ = 0.0;
    bool   touchStale_ = false;

    // ---- P3.2 IME 状态（Win32 IMM32；见 setImeFocus / setImeCaretPos）----
    bool imeAttached_ = true;         // IME 上下文当前是否挂在窗口上（初始系统默认挂着）
    bool imeUiFocus_ = false;         // 文本输入框有焦点（无焦点摘上下文：防 IME 吞键/弹系统组合窗）
    bool imeComposing_ = false;       // 正在组合（WM_IME_STARTCOMPOSITION..ENDCOMPOSITION 之间）
    int  imePosX_ = -1;               // 输入光标：客户区像素 x（<0 = 无焦点/未知）
    int  imePosY_ = -1;               // 输入光标：文本区顶 y
    int  imePosH_ = 0;                // 输入光标：输入框高
    int  lastCursorShape_ = 0;        // P3.3 当前光标形状（0 箭头 / 1 文本 / 2 手型 / 3 拖拽；幂等比对）
    // ---- P3.6 / P3.7 末尾追加 ----
    float dpiScale_ = 1.0f;           // 相对 DPI 倍率（相对首建窗口所在屏：1.0 = 原始行为；跨屏变化 / 自测更新）
    float dpiAbsInit_ = 1.0f;         // 首建窗口所在屏的绝对倍率（dpi/96；跨屏时算相对倍率的基线）
    float safeL_ = 0.0f, safeT_ = 0.0f, safeR_ = 0.0f, safeB_ = 0.0f;   // 安全区 inset（Win 全 0）
#ifdef _WIN32
    void imeSyncAttach_();            // 摘/挂 IME 上下文的唯一实现（外部禁用 + 文本焦点 两条件联合）
    void imeApplyPos();               // 把 imePos 写给组合窗/候选窗（ImmSetCompositionWindow / ImmSetCandidateWindow）
    void imeEmitPreedit(const std::string& utf8, int caretByte);   // 推 ImePreedit 事件（组合串更新/清空）
    // ---- 窗口圆角状态（见 setRoundCorner：Win11 走 DWM 圆角偏好，Win10 走 SetWindowRgn 区域）----
    bool rgnActive_ = false;          // 当前窗口上挂着 SetWindowRgn 区域（Win10 路径；有区域 DWM 就不给圆角）
    int  dwmCornerPref_ = -1;         // 已下发的 DWMWA_WINDOW_CORNER_PREFERENCE 值（-1 = 未下发；幂等比对）
    bool translucent_ = false;        // 窗口逐像素透明（DwmEnableBlurBehindWindow）当前是否开着
#endif
};

} // namespace ui