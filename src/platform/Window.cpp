// AI生成
// 触摸（WM_TOUCH / TOUCHINPUT / GetTouchInputInfo）要求 _WIN32_WINNT >= 0x0601；
// 必须在任何 windows.h（含 glfw3native.h）之前定义，否则 MinGW 的默认值偏低时
// 这些符号不存在、编不过。
#ifdef _WIN32
  #ifndef _WIN32_WINNT
  #define _WIN32_WINNT 0x0601
  #endif
#endif
#include "Window.h"
#include "../core/Log.h"
#include <cmath>
#include <cstdint>
#include <cstring>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "platform/GlfwHost.hpp"

// ---- 平台原生存取（自绘圆角窗口区域；仅 Windows 生效）----
// GLFW_EXPOSE_NATIVE_WIN32 让 glfw3native.h 暴露 glfwGetWin32Window，
// 用于 SetWindowRgn 把无边框窗口外角按「圆润值」裁圆（跨平台时为 no-op）。
#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #define GLFW_EXPOSE_NATIVE_WIN32
  #include <GLFW/glfw3native.h>
  #include <windowsx.h>   // GET_X_LPARAM / GET_Y_LPARAM（WM_NCHITTEST 取点）
  #include <imm.h>        // ImmAssociateContext：控制玩家时摘掉 IME 上下文
#endif

#ifdef _WIN32
// ---- Win11 DWM 圆角偏好（抗锯齿圆角）----
// 为什么不用 SetWindowRgn：窗口区域是 1-bit 二值蒙版，圆角弧线只能整像素台阶地切
// → 锯齿；而且 MS 文档写明「挂了 Window regions 的窗口 DWM 拒绝再给圆角」。
// Win11（build 22000+）改用 DWMWA_WINDOW_CORNER_PREFERENCE：由 DWM 画抗锯齿圆角
// （与系统窗口同一条渲染），无边框 WS_POPUP 窗口按文档可 opt-in（菜单弹窗同例）。
static bool win11DwmCorners() {
    static int cached = -1;
    if (cached < 0) {
        cached = 0;
        typedef LONG (WINAPI *RtlGetVersionFn)(OSVERSIONINFOW*);
        if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
            auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
            if (fn) {
                OSVERSIONINFOW vi;
                std::memset(&vi, 0, sizeof(vi));
                vi.dwOSVersionInfoSize = sizeof(vi);
                if (fn(&vi) == 0 && vi.dwMajorVersion >= 10 && vi.dwBuildNumber >= 22000) cached = 1;
            }
        }
    }
    return cached == 1;
}
// DWMWINDOWATTRIBUTE.DWMWA_WINDOW_CORNER_PREFERENCE = 33（MinGW 头未必带新枚举，直接写值）
// DWM_WINDOW_CORNER_PREFERENCE：0 默认 / 1 不圆 / 2 圆角 / 3 小圆角
enum : int { kDwmCornerDefault = 0, kDwmCornerNone = 1, kDwmCornerRound = 2, kDwmCornerSmall = 3 };
static HRESULT dwmSetCornerPref(HWND hwnd, int pref) {
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll"))
            fn = reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    }
    if (!fn) return (HRESULT)0x80004005L;   // E_FAIL：dwmapi 不可用 → 调用方落回区域裁圆
    return fn(hwnd, 33u, &pref, sizeof(pref));
}
// ---- 窗口逐像素透明：DwmEnableBlurBehindWindow（与 GLFW 透明帧缓冲同一条路）----
// 打开后 DWM 把窗口帧缓冲的 alpha 当覆盖率与桌面合成（Win8+ 无窗纱模糊，纯逐像素
// 透明）——引擎在 present 里按 SDF 圆角覆盖率预乘 alpha，圆角弧线即矢量抗锯齿。
// 结构体与 dwmapi.h 的 DWM_BLURBEHIND 逐字段一致（头文件未必带，自己声明免依赖）。
struct UiDwmBlurBehind { DWORD dwFlags; BOOL fEnable; HRGN hRgnBlur; BOOL fTransitionOnMaximized; };
static BOOL uiDwmEnableBlur(HWND hwnd, bool on) {
    typedef HRESULT (WINAPI *DwmEnableBlurBehindWindowFn)(HWND, const UiDwmBlurBehind*);
    static DwmEnableBlurBehindWindowFn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll"))
            fn = reinterpret_cast<DwmEnableBlurBehindWindowFn>(GetProcAddress(dwm, "DwmEnableBlurBehindWindow"));
    }
    if (!fn) return FALSE;
    UiDwmBlurBehind bb;
    std::memset(&bb, 0, sizeof(bb));
    if (on) {
        HRGN region = CreateRectRgn(0, 0, -1, -1);   // 整窗（-1,-1）= 全客户区逐像素透明
        bb.dwFlags = 0x1 /*DWM_BB_ENABLE*/ | 0x2 /*DWM_BB_BLURREGION*/;
        bb.fEnable = TRUE;
        bb.hRgnBlur = region;
        HRESULT hr = fn(hwnd, &bb);
        DeleteObject(region);
        return SUCCEEDED(hr);
    }
    bb.dwFlags = 0x1 /*DWM_BB_ENABLE*/;
    bb.fEnable = FALSE;
    return SUCCEEDED(fn(hwnd, &bb));
}
#endif

namespace ui {

// ---- 自绘标题栏「原生拖动」WndProc 钩子 ----
// 拦截 WM_NCHITTEST：把屏幕坐标转客户端后交 winHitTest 裁定 HT 码。
// 返 0 = 平台层不干预（落回原 WndProc 的默认 HTCLIENT）；其余消息一律
// 经 CallWindowProc 转发给 GLFW 的原 WndProc（GLFW 用 GWLP_USERDATA 存
// 自身句柄，故本窗口实例经 SetPropW 另存，避免踩它的坑）。
#ifdef _WIN32
static LRESULT CALLBACK uiWindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    Window* self = static_cast<Window*>(GetPropW(hwnd, L"ui_window_self"));
    // ---- P3.2 IME（自绘输入框）：WM_IME_* 由平台层自己接，不转 GLFW / DefWindowProc ----
    // 转给 DefWindowProc 会由系统画默认组合窗并把结果写成 WM_IME_CHAR/WM_CHAR；
    // 这里自己取组合串/上屏串推成引擎事件（组合串由 drawInput 自绘），候选窗
    // 用 ImmSetCandidateWindow / IMECHARPOSITION 定位到光标。
    if (self) {
        if (msg == WM_IME_STARTCOMPOSITION) { self->imeOnStartComposition(); return 0; }
        if (msg == WM_IME_COMPOSITION)      { self->imeOnComposition((unsigned int)lparam); return 0; }
        if (msg == WM_IME_ENDCOMPOSITION)   { self->imeOnEndComposition(); return 0; }
        if (msg == WM_IME_REQUEST && self->imeOnRequest((unsigned int)wparam, (long long)lparam))
            return TRUE;   // 已回报字符位置（微软拼音等按它定位候选窗）
    }
    // 触摸：本窗已 RegisterTouchWindow，系统不再把手摸提升成鼠标消息，
    // 这里自己折算成 MouseMove / MouseDown / MouseUp 入事件队列（支持多指）。
    if (self && msg == WM_TOUCH) {
        self->touchMessage((unsigned long long)wparam, (unsigned long long)lparam);
        return 0;   // 已消费（不要再转给 GLFW：它只认鼠标消息）
    }
    if (self && msg == WM_NCHITTEST) {
        POINT pt;
        pt.x = GET_X_LPARAM(lparam);
        pt.y = GET_Y_LPARAM(lparam);
        if (ScreenToClient(hwnd, &pt)) {
            int r = self->winHitTest((int)pt.x, (int)pt.y);
            if (r != 0) return r;   // 1=HTCLIENT 自绘 / 2=HTCAPTION 系统原生拖动…
        }
    }
    // P3.6 高 DPI：窗口跨显示器 DPI 变化 → 记倍率 + 按建议矩形 SetWindowPos + 推 DpiChange
    if (self && msg == WM_DPICHANGED) {
        self->dpiOnChanged((unsigned int)HIWORD(wparam), (long long)lparam);
        return 0;
    }
    if (self) {
        if (WNDPROC prev = reinterpret_cast<WNDPROC>(self->origWndProc()))
            return CallWindowProcW(prev, hwnd, msg, wparam, lparam);
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}
#endif

// 按窗口分流：GLFW 回调的 window 参数定位本窗口实例，事件入各自队列
static Window* selfOf(GLFWwindow* w) {
    return static_cast<Window*>(glfwGetWindowUserPointer(w));
}

Window::Window(int w, int h, const char* title, bool useVulkan, bool customFrame)
    : customFrame_(customFrame), w_(w), h_(h) {
    // glfwInit 幂等：已初始化时直接返回（多窗口场景安全）
    if (!wx::shared::platform::initGlfw()) {
        UI_LOG_ERROR("glfwInit failed");
        return;
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    // 无边框自绘：去掉系统标题栏/边框（- 口 X 由引擎自己画）。
    // 这里只定「创建瞬间」的初始形态；运行期切换走 setDecorated
    // （glfwSetWindowAttrib），不再销毁重建窗口。
    glfwWindowHint(GLFW_DECORATED, customFrame_ ? GLFW_FALSE : GLFW_TRUE);
    if (useVulkan) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    } else {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    }

    // 每窗口独立 GL 上下文（share=nullptr）：应用间彻底隔离，
    // 无跨上下文对象生命周期陷阱；默认单应用行为与旧版完全一致
    glfw_ = glfwCreateWindow(w, h, title, nullptr, nullptr);
    if (!glfw_) {
        UI_LOG_ERROR("glfwCreateWindow failed");
        return;
    }
    glfwSetWindowUserPointer(glfw_, this);
    glfwSetCursorPosCallback(glfw_, onMove);
    glfwSetMouseButtonCallback(glfw_, onMouse);
    glfwSetScrollCallback(glfw_, onWheel);
    glfwSetKeyCallback(glfw_, onKey);
    glfwSetCharCallback(glfw_, onChar);
    glfwSetFramebufferSizeCallback(glfw_, onResize);
    glfwSetWindowCloseCallback(glfw_, onClose);
    glfwSetDropCallback(glfw_, onDrop);
    glfwGetFramebufferSize(glfw_, &w_, &h_);

#ifdef _WIN32
    // 自绘标题栏原生拖动：挂 WndProc 钩子（WM_NCHITTEST 分流 caption/客户区）。
    // 系统边框模式下 AppWindow 不设 hitTest_ → winHitTest 返 0 → 平台层不干预，
    // 行为与未挂钩无异（默认 HTCLIENT），故对所有窗口统一安装。
    {
        HWND hwnd = glfwGetWin32Window(glfw_);
        if (hwnd) {
            SetPropW(hwnd, L"ui_window_self", this);
            origWndProc_ = reinterpret_cast<void*>(SetWindowLongPtrW(
                hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(uiWindowProc)));
            // 触摸屏：注册 WM_TOUCH。注册后系统不再把手摸「提升」成鼠标消息，
            // 触摸事件全部走 uiWindowProc → touchMessage 自己折算（否则多指/拖动
            // 全丢：GLFW 3.3 根本不处理 WM_TOUCH，触摸屏上表现为整窗无反应）。
            RegisterTouchWindow(hwnd, 0);
            dpiInitFromWindow(hwnd);   // P3.6 初始 DPI 探测（96dpi=1.0）
        }
    }
#endif
}

Window::~Window() {
#ifdef _WIN32
    if (glfw_ && origWndProc_) {
        HWND hwnd = glfwGetWin32Window(glfw_);
        if (hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origWndProc_));
            RemovePropW(hwnd, L"ui_window_self");
        }
        origWndProc_ = nullptr;
    }
#endif
    if (glfw_) glfwDestroyWindow(glfw_);
}

void Window::terminateGLFW() { wx::shared::platform::terminateGlfw(); }

bool Window::shouldClose() const {
    return glfw_ ? glfwWindowShouldClose(glfw_) != 0 : true;
}

void Window::pollAll() {
    // 全局泵：本轮全部窗口的回调触发，事件按 userPointer 分入各自
    // pending_（互不串扰）。主循环每帧只调一次，之后各窗口 drainEvents。
    wx::shared::platform::pollEvents();
}

void Window::drainEvents(std::vector<Event>& out) {
    if (!glfw_) return;
    // 触摸看门狗：系统吞掉 Up / 窗口失去触摸捕获时，触点表会一直非空，
    // 而「触摸活跃期忽略提拔鼠标事件」的保护会让鼠标永久失效（界面像冻住）。
    // 超过 1.5s 没有 WM_TOUCH 消息就判定触点表已失效：只解除保护、不硬清触点，
    // 这样鼠标立刻能恢复，手指再动一下又会把保护接回去。
    if (!touches_.empty() && glfwGetTime() - touchTime_ > 1.5) touchStale_ = true;
    // 取走本窗口队列（其余窗口的事件留在各自队列，轮到它们 drain 时取）
    if (!pending_.empty()) {
        out.insert(out.end(), pending_.begin(), pending_.end());
        pending_.clear();
    }
    // F11 全屏切换发生在 pollEvents 之外：glfwSetWindowMonitor 内部同步触发的
    // onResize 回调（事件已入 pending_，此处统一随队列取走）之外，还存在
    // w_/h_ 已更新但事件因窗口失焦等被丢弃的路径——标记补发，走
    // device->resize / setRenderScale / mainUI.resize 统一适配链路
    // （否则全屏后布局/命中测试仍用旧尺寸，交互全部错位失效）
    if (pendingResize_) {
        pendingResize_ = false;
        Event e; e.kind = EventKind::Resize; e.width = w_; e.height = h_;
        out.push_back(e);
    }
}

void* Window::nativeHandle() const { return glfw_; }

void Window::setPos(int x, int y) {
    if (glfw_) glfwSetWindowPos(glfw_, x, y);
}

void Window::setDecorated(bool decorated) {
    if (!glfw_) return;
    // 已是目标形态：幂等返回（frameMode 每帧比对，不能每帧重发样式）
    if (customFrame_ == !decorated) return;
    // 回系统边框前先清自绘圆角：SetWindowRgn 残留会让系统边框被裁掉角。
    // 先更新 customFrame_ 再改样式——改样式期间系统可能同步派 WM_NCHITTEST，
    // 命中裁定必须与新形态一致（否则标题栏按钮/拖动会用旧形态的几何）。
    if (decorated) {
        setTranslucent(false);   // 回系统边框：关掉逐像素透明（圆角交还系统）
#ifdef _WIN32
        // Win11：DWM 圆角偏好交还「系统默认」——带系统边框的窗口由系统自己圆角，
        // 留着自绘偏好（不圆）会把系统窗口按成直角。同时确保没有残留区域。
        if (win11DwmCorners()) {
            if (HWND hwnd = glfwGetWin32Window(glfw_)) {
                if (dwmSetCornerPref(hwnd, kDwmCornerDefault) == 0) dwmCornerPref_ = kDwmCornerDefault;
                if (rgnActive_) { SetWindowRgn(hwnd, nullptr, TRUE); rgnActive_ = false; }
            }
        } else
#endif
        setRoundCorner(0);
    } else {
#ifdef _WIN32
        dwmCornerPref_ = -1;   // 回到自绘形态：偏好缓存作废，下帧 applyRoundCorner 按圆润值重下发
#endif
    }
    customFrame_ = !decorated;
    glfwSetWindowAttrib(glfw_, GLFW_DECORATED,
                        decorated ? GLFW_TRUE : GLFW_FALSE);
    // 装饰变化改变客户区尺寸：与 setSize 同协议补发 Resize，
    // 保证设备/悬浮窗/字体/嵌入式世界 extent 走统一适配链
    pendingResize_ = true;
}

void Window::setSize(int w, int h) {
    if (!glfw_ || w <= 0 || h <= 0) return;
    glfwSetWindowSize(glfw_, w, h);
    // 回调可能在 glfwSetWindowSize 内同步触发（事件已入 pending_），
    // 也可能迟至下轮 pollEvents——标记补发兜底，双路径不丢 Resize
    pendingResize_ = true;
}

void Window::toggleFullscreen() {
    if (!glfw_) return;
    GLFWmonitor* mon = glfwGetWindowMonitor(glfw_);
    if (mon) {
        // 全屏 → 窗口化：还原进入全屏前的位置与尺寸
        glfwSetWindowMonitor(glfw_, nullptr,
                             restoreX_, restoreY_, restoreW_, restoreH_, 0);
    } else {
        // 窗口化 → 全屏：主显示器当前视频模式；窗口位置尺寸留档用于还原
        glfwGetWindowPos(glfw_, &restoreX_, &restoreY_);
        glfwGetWindowSize(glfw_, &restoreW_, &restoreH_);
        GLFWmonitor* primary = glfwGetPrimaryMonitor();
        if (!primary) return;
        const GLFWvidmode* mode = glfwGetVideoMode(primary);
        if (!mode) return;
        glfwSetWindowMonitor(glfw_, primary, 0, 0,
                             mode->width, mode->height, mode->refreshRate);
    }
    // 尺寸变更的 Resize 回调发生在本函数内（可能因 sink 时序被丢）→ 标记下帧补发
    pendingResize_ = true;
}

// ---- 无边框模式窗口动作（自绘 - 口 X 的统一落点）----

void Window::minimize() {
    if (glfw_) glfwIconifyWindow(glfw_);
}

bool Window::isMaximized() const {
    return glfw_ ? glfwGetWindowAttrib(glfw_, GLFW_MAXIMIZED) != 0 : false;
}

void Window::toggleMaximize() {
    if (!glfw_) return;
    if (isMaximized()) glfwRestoreWindow(glfw_);
    else               glfwMaximizeWindow(glfw_);
    // 最大化/还原改变窗口尺寸：WM 通路可能迟至下轮 pollEvents 才回调，
    // 标记补发兜底（与 setSize 同协议）
    pendingResize_ = true;
}

bool Window::isFullscreen() const {
    return glfw_ ? glfwGetWindowMonitor(glfw_) != nullptr : false;
}

// 应用窗口圆角（自绘模式）：无边框窗口的外角按 radiusPx 圆角。
// radiusPx<=0 = 直角（不圆角）。
// Win11：走 DWM 圆角偏好（系统抗锯齿圆角，无台阶锯齿）；不再挂 SetWindowRgn 区域
//        （1-bit 区域硬裁 = 之前引擎边框圆角锯齿的根因；且挂了区域 DWM 就不给圆角了）。
//        圆润值离散化：<=0 不圆 / <=8px 小圆角 / 其余圆角（DWM 只提供这两档）。
// Win10 及更早（或 DWM 偏好下发失败）：仍落回 SetWindowRgn 区域裁圆（无 AA，但可用）。
// 成功后区域所有权交系统（勿自行 DeleteObject）；非 Windows 平台 no-op。
void Window::setRoundCorner(int radiusPx) {
#ifdef _WIN32
    if (!glfw_) return;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!hwnd) return;
    if (win11DwmCorners()) {
        // 清残留区域（有 WindowRgn 的窗口 DWM 拒绝给圆角），之后全走 DWM 偏好
        if (rgnActive_) { SetWindowRgn(hwnd, nullptr, TRUE); rgnActive_ = false; }
        int pref = (radiusPx <= 0) ? kDwmCornerNone
                 : (radiusPx <= 8 ? kDwmCornerSmall : kDwmCornerRound);
        if (pref == dwmCornerPref_) return;   // 幂等：同偏好不重发
        if (dwmSetCornerPref(hwnd, pref) == 0) { dwmCornerPref_ = pref; return; }
        // DWM 圆角偏好不可用（dwmapi 缺失/被策略禁用）→ 落回区域裁圆兜底
    }
    if (radiusPx <= 0) {
        SetWindowRgn(hwnd, nullptr, TRUE);   // 直角
        rgnActive_ = false;
        return;
    }
    int ww = 0, wh = 0;
    glfwGetWindowSize(glfw_, &ww, &wh);
    if (ww <= 0 || wh <= 0) return;
    HRGN rgn = CreateRoundRectRgn(0, 0, ww + 1, wh + 1, radiusPx * 2, radiusPx * 2);
    if (!rgn) return;
    SetWindowRgn(hwnd, rgn, TRUE);
    rgnActive_ = true;
#else
    (void)radiusPx;
#endif
}

// 窗口逐像素透明开关（GL 引擎圆角遮罩的配套）：开 = DWM 按帧缓冲 alpha 合成；
// 关 = 还原普通不透明窗口。幂等；Windows 失败时下次再试（状态不更新）。
void Window::setTranslucent(bool on) {
#ifdef _WIN32
    if (!glfw_) return;
    if (translucent_ == on) return;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!hwnd) return;
    if (uiDwmEnableBlur(hwnd, on)) translucent_ = on;
#else
    (void)on;
#endif
}

// 自绘边角缩放光标：命中方向 → 标准缩放光标。
// 光标对象按「进程一份」缓存（同一形状没必要每个窗口各建一份），
// 只在 UI 线程调用（窗口命中/拖拽都在主循环里），所以不加锁；
// 生命周期到进程结束，交给 GLFW 在 glfwTerminate 时统一释放 —— 若在这里
// 自己析构，退出顺序一旦变成「先 terminate 后析构」，就会用已销毁的后端调
// glfwDestroyCursor（比泄漏更难查）。
namespace {
struct ResizeCursors {
    GLFWcursor* h    = nullptr;   // ↕ / ↔
    GLFWcursor* v    = nullptr;
    GLFWcursor* nwse = nullptr;   // ↘↖
    GLFWcursor* nesw = nullptr;   // ↙↗
};
ResizeCursors& resizeCursors() {
    static ResizeCursors r;
    return r;
}
GLFWcursor*& cursorSlot(ResizeCursors& r, int which) {
    switch (which) {
        case 0: return r.h;
        case 1: return r.v;
        case 2: return r.nwse;
        default: return r.nesw;
    }
}
} // namespace

void Window::setResizeCursor(int dir) {
    if (!glfw_) return;
    ResizeCursors& rc = resizeCursors();
    if (dir == 0) { glfwSetCursor(glfw_, nullptr); return; }   // 默认箭头
    const bool L = (dir & 1) != 0, R = (dir & 2) != 0;
    const bool T = (dir & 4) != 0, B = (dir & 8) != 0;
    // 四种形状进同一张表：取值与「首次创建」各只有一处
    constexpr int kH = 0, kV = 1, kNWSE = 2, kNESW = 3;
    const int shapeOf[2][2] = { { kNWSE, kNESW }, { kNESW, kNWSE } };   // [上/下][左/右]
    int which = kH;
    if ((L || R) && (T || B)) {
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
        which = shapeOf[B ? 1 : 0][R ? 1 : 0];
#else
        which = (L || R) ? kH : kV;      // 旧 GLFW 没有对角光标，退成单向
#endif
    } else if (L || R) {
        which = kH;
    } else {
        which = kV;
    }
    GLFWcursor*& slot = cursorSlot(rc, which);
    if (!slot) {
        const int native = (which == kH)   ? GLFW_HRESIZE_CURSOR
                         : (which == kV)   ? GLFW_VRESIZE_CURSOR
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
                         : (which == kNWSE) ? GLFW_RESIZE_NWSE_CURSOR
                                            : GLFW_RESIZE_NESW_CURSOR;
#else
                         : GLFW_VRESIZE_CURSOR;
#endif
        slot = glfwCreateStandardCursor(native);
    }
    glfwSetCursor(glfw_, slot);
}

namespace {
// P3.3 光标形状缓存（进程一份；与 resizeCursors 同生命周期约定：交给 glfwTerminate 释放）
GLFWcursor*& shapeCursorSlot(int shape) {
    static GLFWcursor* slots[4] = { nullptr, nullptr, nullptr, nullptr };
    return slots[shape & 3];
}
} // namespace

void Window::setCursorShape(int shape) {
    if (!glfw_) return;
    // 箭头 = 默认（glfwSetCursor(nullptr)）；其余用进程级缓存的 GLFW 标准光标。
    // 形状枚举与 ui/tip/TipSystem.h 的 tip::Shape 一一对应（0/1/2/3）。
    if (shape < 0 || shape > 3) shape = 0;
    if (shape == lastCursorShape_) return;   // 幂等：同形状不重复 glfwSetCursor
    lastCursorShape_ = shape;
    if (shape == 0) { glfwSetCursor(glfw_, nullptr); return; }
    GLFWcursor*& c = shapeCursorSlot(shape);
    if (!c) {
        const int native = (shape == 1) ? GLFW_IBEAM_CURSOR
                         : (shape == 2) ? GLFW_HAND_CURSOR
                                        : GLFW_CROSSHAIR_CURSOR;   // 拖拽（GLFW 3.3 无 move 光标）
        c = glfwCreateStandardCursor(native);
    }
    glfwSetCursor(glfw_, c);
}

void Window::releaseCursorCapture() {
    if (!glfw_) return;
    // 无条件归还：覆盖游戏侧绕过 UI 直接改宿主窗口输入模式的情形。
    wx::shared::platform::setCursorCaptured(glfw_, false);
}

// ---- 原始触点表（世界页多指）----
// 只读 touches_（touchMessage 维护，客户区像素）。UI 层不读它：
// 悬浮窗/控件永远只吃「合成鼠标」，多指是世界页自己的手势。
int Window::touchCount() const {
    return (int)touches_.size();
}

bool Window::touchPoint(int i, unsigned long long& id, float& x, float& y) const {
    if (i < 0 || i >= (int)touches_.size()) return false;
    const TouchPoint& t = touches_[(size_t)i];
    id = t.id;
    x = t.x;
    y = t.y;
    return true;
}

// ---- 输入法（IME）开关：让「控制玩家」时按键不被中文输入法截走 ----
// 中文输入法在合成态会把 WASD / ~ / 空格 吞进候选框，按键既不进游戏画面
// 还会弹出候选窗口。这里直接摘掉窗口的 IME 上下文（ImmAssociateContext 传 NULL），
// 归还时把原句柄装回去。非 Windows 平台 no-op。
//
// P3.2：摘/挂统一收进 imeSyncAttach_()（外部禁用 imeDisabled_ 与文本焦点
// imeUiFocus_ 两个条件联合判定）—— setImeEnabled 与 setImeFocus 只是改各自
// 的条件位再走同一实现，不允许出现第二处 ImmAssociateContext。
void Window::setImeEnabled(bool enabled) {
#ifdef _WIN32
    if (!glfw_) return;
    imeDisabled_ = !enabled;
    imeSyncAttach_();
#else
    (void)enabled;
#endif
}

// ---- P3.2 自绘输入框 IME 接入（Win32 IMM32）----
// 设计：平台层只做「Win32 消息 ⇄ 引擎 Event」翻译 + 候选窗定位；
// 组合串显示/上屏提交/取消恢复全在 TextInputSystem（唯一认知，见 TextInputSystem.h）。
#ifdef _WIN32

// UTF-16（IME 给的 WCHAR 串）→ UTF-8（引擎事件用的统一编码）；同时把
// 组合串内的光标（以 UTF-16 单元计，GCS_CURSORPOS 口径）换算成 UTF-8 字节偏移。
// 代理对按标准 4 字节 UTF-8 输出，光标落在代理对中间时取该字符起点字节。
namespace {
struct ImeUtf8 {
    std::string text;
    int cursorByte = 0;
};
ImeUtf8 imeWideToUtf8(const wchar_t* w, int units, int cursorUnits) {
    ImeUtf8 out;
    if (!w || units <= 0) return out;
    int cu = 0;
    int uw = 0;
    while (uw < units) {
        if (cu >= cursorUnits) out.cursorByte = (int)out.text.size();
        unsigned int cp = (unsigned int)w[uw++];
        cu++;
        if (cp >= 0xD800 && cp <= 0xDBFF && uw < units) {
            const unsigned int lo = (unsigned int)w[uw];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                uw++;
                cu++;
                cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
            }
        }
        if (cp < 0x80u) {
            out.text.push_back((char)cp);
        } else if (cp < 0x800u) {
            out.text.push_back((char)(0xC0u | (cp >> 6)));
            out.text.push_back((char)(0x80u | (cp & 0x3Fu)));
        } else if (cp < 0x10000u) {
            out.text.push_back((char)(0xE0u | (cp >> 12)));
            out.text.push_back((char)(0x80u | ((cp >> 6) & 0x3Fu)));
            out.text.push_back((char)(0x80u | (cp & 0x3Fu)));
        } else {
            out.text.push_back((char)(0xF0u | (cp >> 18)));
            out.text.push_back((char)(0x80u | ((cp >> 12) & 0x3Fu)));
            out.text.push_back((char)(0x80u | ((cp >> 6) & 0x3Fu)));
            out.text.push_back((char)(0x80u | (cp & 0x3Fu)));
        }
    }
    if (cursorUnits >= cu) out.cursorByte = (int)out.text.size();
    return out;
}
} // namespace

// 摘/挂 IME 上下文（唯一实现）：期望挂着 = 外部没禁用 && 文本输入框有焦点。
// 无文本焦点时摘掉 → 输入法不吞空格/字母、不弹系统组合窗（Tab/Space 焦点链
// 等按键照常到引擎）；点进输入框后装回并开始接收 WM_IME_*。
void Window::imeSyncAttach_() {
    if (!glfw_) return;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!hwnd) return;
    const bool wantAttached = !imeDisabled_ && imeUiFocus_;
    if (wantAttached == imeAttached_) return;   // 幂等：状态没变不碰系统
    if (wantAttached) {
        if (imeCtx_) {
            ImmAssociateContext(hwnd, static_cast<HIMC>(imeCtx_));
            imeCtx_ = nullptr;
        }
        imeAttached_ = true;
        UI_LOG_INFO("ime: attached (text focus)");
    } else {
        HIMC prev = ImmAssociateContext(hwnd, nullptr);
        if (prev) imeCtx_ = prev;
        imeAttached_ = false;
        imeComposing_ = false;
        UI_LOG_INFO("ime: detached (%s)", imeDisabled_ ? "disabled" : "no text focus");
    }
}

void Window::setImeFocus(bool focused) {
    imeUiFocus_ = focused;
    imeSyncAttach_();
}

void Window::setImeCaretPos(int clientX, int clientY, int clientH) {
    if (clientX == imePosX_ && clientY == imePosY_ && clientH == imePosH_) return;
    imePosX_ = clientX;
    imePosY_ = clientY;
    imePosH_ = clientH;
    if (clientX >= 0) {
        UI_LOG_INFO("[ime] caret client=(%d,%d) h=%d", clientX, clientY, clientH);
        if (imeComposing_) imeApplyPos();      // 组合中光标移动：候选窗即时跟随
    }
}

// 组合窗/候选窗定位：组合窗给 IME（CFS_POINT，光标底部），候选窗给光标矩形
// （CFS_EXCLUDE，系统据此自动上下翻转避免出屏）。
void Window::imeApplyPos() {
    if (!glfw_ || imePosX_ < 0) return;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!hwnd) return;
    HIMC hc = ImmGetContext(hwnd);
    if (!hc) return;
    COMPOSITIONFORM cf;
    std::memset(&cf, 0, sizeof(cf));
    cf.dwStyle = CFS_POINT;
    cf.ptCurrentPos.x = imePosX_;
    cf.ptCurrentPos.y = imePosY_ + imePosH_;
    ImmSetCompositionWindow(hc, &cf);
    CANDIDATEFORM cd;
    std::memset(&cd, 0, sizeof(cd));
    cd.dwIndex = 0;
    cd.dwStyle = CFS_EXCLUDE;
    cd.ptCurrentPos.x = imePosX_;
    cd.ptCurrentPos.y = imePosY_ + imePosH_;
    cd.rcArea.left = imePosX_;
    cd.rcArea.top = imePosY_;
    cd.rcArea.right = imePosX_ + 1;
    cd.rcArea.bottom = imePosY_ + imePosH_;
    ImmSetCandidateWindow(hc, &cd);
    ImmReleaseContext(hwnd, hc);
}

void Window::imeEmitPreedit(const std::string& utf8, int caretByte) {
    Event e;
    e.kind = EventKind::ImePreedit;
    e.text = utf8;
    e.imeCaret = caretByte;
    pending_.push_back(e);
    imeComposing_ = !utf8.empty();
}

void Window::imeOnStartComposition() {
    imeComposing_ = true;
    imeApplyPos();
    UI_LOG_INFO("[ime] start composition (caret client=(%d,%d) h=%d)", imePosX_, imePosY_, imePosH_);
}

void Window::imeOnComposition(unsigned int lparam) {
    if (!glfw_) return;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!hwnd) return;
    HIMC hc = ImmGetContext(hwnd);
    if (!hc) return;

    // ① 上屏结果（GCS_RESULTSTR）→ ImeCommit 事件（解码进 chars 字符流，与手打同一通路）
    const bool hasResult = (lparam & GCS_RESULTSTR) != 0;
    if (hasResult) {
        const LONG n = ImmGetCompositionStringW(hc, GCS_RESULTSTR, nullptr, 0);
        if (n > 0) {
            std::vector<wchar_t> w((size_t)(n / (LONG)sizeof(wchar_t)));
            const LONG got = ImmGetCompositionStringW(hc, GCS_RESULTSTR, w.data(), n);
            if (got > 0) w.resize((size_t)(got / (LONG)sizeof(wchar_t)));
            const ImeUtf8 u = imeWideToUtf8(w.data(), (int)w.size(), 0);
            if (!u.text.empty()) {
                Event e;
                e.kind = EventKind::ImeCommit;
                e.text = u.text;
                pending_.push_back(e);
                UI_LOG_INFO("[ime] result commit %d bytes", (int)u.text.size());
            }
        }
    }

    // ② 组合串（GCS_COMPSTR）→ ImePreedit 事件；结果上屏后若本消息没带组合串，
    //    按空串清旧组合（IME 确认后组合区清空）。
    if (lparam & GCS_COMPSTR) {
        const LONG n = ImmGetCompositionStringW(hc, GCS_COMPSTR, nullptr, 0);
        const LONG cur = ImmGetCompositionStringW(hc, GCS_CURSORPOS, nullptr, 0);
        ImeUtf8 u;
        if (n > 0) {
            std::vector<wchar_t> w((size_t)(n / (LONG)sizeof(wchar_t)));
            const LONG got = ImmGetCompositionStringW(hc, GCS_COMPSTR, w.data(), n);
            if (got > 0) w.resize((size_t)(got / (LONG)sizeof(wchar_t)));
            u = imeWideToUtf8(w.data(), (int)w.size(), (int)(cur & 0xFFFF));
        }
        imeEmitPreedit(u.text, u.cursorByte);
    } else if (hasResult) {
        imeEmitPreedit(std::string(), 0);
    }
    ImmReleaseContext(hwnd, hc);
    imeApplyPos();   // 组合/候选位置跟随最新光标
}

void Window::imeOnEndComposition() {
    // 组合结束 / 取消（Esc 取消组合等）：清组合串，EditText::buf 从未被改 → 自动恢复原显示
    if (imeComposing_) {
        imeComposing_ = false;
        imeEmitPreedit(std::string(), 0);
        UI_LOG_INFO("[ime] end composition -> preedit cleared");
    }
}

bool Window::imeOnRequest(unsigned int request, long long lparam) {
    // IMR_QUERYCHARPOSITION（微软拼音等）：问某个字符的屏幕位置用于候选窗定位。
    // 我们不知道组合串内逐字位置，回报当前光标位置（光标底部）+ 行高即可。
    if (request != IMR_QUERYCHARPOSITION) return false;
    if (!glfw_ || imePosX_ < 0) return false;
    IMECHARPOSITION* pos = reinterpret_cast<IMECHARPOSITION*>((intptr_t)lparam);
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!pos || !hwnd) return false;
    POINT pt{imePosX_, imePosY_ + imePosH_};
    ClientToScreen(hwnd, &pt);
    pos->pt = pt;
    pos->cLineHeight = (UINT)imePosH_;
    RECT rc;
    GetClientRect(hwnd, &rc);
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<LPPOINT>(&rc), 2);
    pos->rcDocument = rc;
    return true;
}

// ---- P3.6 高 DPI：初值探测 + WM_DPICHANGED 落地 ----
void Window::dpiInitFromWindow(void* hwnd) {
    // 动态取 GetDpiForWindow（Win10 1607+）；老系统回退 GetDeviceCaps(LOGPIXELSX)；96dpi = 1.0
    typedef UINT(WINAPI* GetDpiForWindowFn)(HWND);
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    GetDpiForWindowFn fn = u32 ? reinterpret_cast<GetDpiForWindowFn>(
                                     GetProcAddress(u32, "GetDpiForWindow"))
                               : nullptr;
    UINT dpi = 0;
    if (fn && hwnd) dpi = fn(static_cast<HWND>(hwnd));
    if (dpi == 0) {
        HDC dc = GetDC(nullptr);
        if (dc) { dpi = (UINT)GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc); }
    }
    if (dpi == 0) dpi = 96;
    // 基线 = 首建屏的绝对倍率；dpiScale_（进 uiScaleEff 的相对倍率）初值 1.0 → 启动行为与原版一致，
    // 跨到不同 DPI 的显示器时按「新屏 ÷ 首建屏」变化（高 DPI 适配只补差值，不叠加系统已缩放部分）
    dpiAbsInit_ = (float)dpi / 96.0f;
    if (dpiAbsInit_ < 0.25f) dpiAbsInit_ = 1.0f;
    dpiScale_ = 1.0f;
    UI_LOG_INFO("[dpi] initial dpi=%u abs=%.2f base; relative dpiScale=%.2f", dpi, dpiAbsInit_, dpiScale_);
}

void Window::dpiOnChanged(unsigned int dpi, long long lparam) {
    if (!glfw_ || dpi == 0) return;
    const float s = ((float)dpi / 96.0f) / (dpiAbsInit_ > 0.0f ? dpiAbsInit_ : 1.0f);
    const bool changed = std::fabs(s - dpiScale_) > 0.001f;
    dpiScale_ = s;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (lparam && hwnd) {
        // 系统建议矩形（物理像素）：按它 SetWindowPos，避免跨屏后窗口比例失调
        const RECT* r = reinterpret_cast<const RECT*>(static_cast<intptr_t>(lparam));
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (changed) {
        Event e;
        e.kind = EventKind::DpiChange;
        e.dpiScale = s;
        pending_.push_back(e);
    }
    UI_LOG_INFO("[dpi] WM_DPICHANGED dpi=%u scale=%.2f changed=%d", dpi, s, changed ? 1 : 0);
}

#else
void Window::setImeFocus(bool) {}
void Window::setImeCaretPos(int, int, int) {}
void Window::dpiInitFromWindow(void*) {}
void Window::dpiOnChanged(unsigned int, long long) {}
#endif

// ---- P3.6 高 DPI 与安全区（跨平台入口；平台探测/回调在 #ifdef _WIN32 分支）----
void Window::setDpiScaleForTest(float scale) {
    if (scale < 0.5f) scale = 0.5f;
    if (scale > 4.0f) scale = 4.0f;
    dpiScale_ = scale;
    Event e;
    e.kind = EventKind::DpiChange;
    e.dpiScale = scale;
    pending_.push_back(e);
    UI_LOG_INFO("[dpi] test inject DpiChange scale=%.2f", scale);
}

// ---- P3.7 生命周期对齐（PC 模拟入口；Android 由 AndroidGlfw 的 APP_CMD_*/BACK 直推）----
void Window::postLifecycleForTest(int kind) {
    Event e;
    e.kind = EventKind::Lifecycle;
    e.life = kind;
    pending_.push_back(e);
    UI_LOG_INFO("[lifecycle] test inject kind=%d", kind);
}

// 自测入口（--imetest）：与真实 IME 消息同一条事件通路（不经输入法，直接推
// ImeCommit / ImePreedit 事件）；跨平台可编（Android 版为 no-op stub）。
void Window::imeTestComposition(const char* commitUtf8, const char* preeditUtf8, int caretByte) {
    if (commitUtf8 && commitUtf8[0]) {
        Event e;
        e.kind = EventKind::ImeCommit;
        e.text = commitUtf8;
        pending_.push_back(e);
        UI_LOG_INFO("[ime] test commit sent (%d bytes)", (int)e.text.size());
    }
    if (preeditUtf8) {
        Event e;
        e.kind = EventKind::ImePreedit;
        e.text = preeditUtf8;
        e.imeCaret = caretByte;
        pending_.push_back(e);
#ifdef _WIN32
        imeComposing_ = e.text.size() > 0;
#endif
        UI_LOG_INFO("[ime] test preedit sent \"%s\" caret=%d", preeditUtf8, caretByte);
    }
}

void Window::imeTestEndComposition() {
    Event e;
    e.kind = EventKind::ImePreedit;
    e.imeCaret = 0;
    pending_.push_back(e);
#ifdef _WIN32
    imeComposing_ = false;
#endif
    UI_LOG_INFO("[ime] test end composition sent");
}

// ---- 触摸（多指）→ 虚拟鼠标 ----
// 只在 Windows 有实现：窗口注册了 WM_TOUCH，这里按触点 id 维护「按着的手指表」，
// 折算成引擎唯一的鼠标事件流（触摸屏上再不处理，界面就完全点不动）。
// 语义：
//   第一根手指按下 → Move + Down(左键)，成为主触点；后按下的手指只登记、不抢光标；
//   主触点移动 → Move；非主触点移动 → 丢弃（不打断拖动中的控件/容器）；
//   主触点抬起 → Up；若还有手指按着，立刻把主触点交给它（Move + Down），
//                否则「双指滚动时先松开一根、界面就再也拖不动了」。
#ifdef _WIN32
void Window::touchMessage(unsigned long long wparam, unsigned long long lparam) {
    if (!glfw_) return;
    HWND hwnd = glfwGetWin32Window(glfw_);
    if (!hwnd) return;
    const UINT count = LOWORD(wparam);
    if (count == 0) {
        // 系统收回全部触点（触摸被取消/切走焦点）：手指数归零并按「退手势」收尾
        touches_.clear();
        touchTime_ = glfwGetTime();
        touchStale_ = false;
        updateTouchGesture();
        return;
    }
    touchTime_ = glfwGetTime();   // 看门狗计时：有触摸消息 = 触点表仍然可信
    touchStale_ = false;
    TOUCHINPUT ti[32];
    if (count > 32) return;                    // 系统最多 10 点，纯保险
    if (!GetTouchInputInfo(reinterpret_cast<HTOUCHINPUT>(lparam), count, ti, sizeof(TOUCHINPUT)))
        return;

    // 触点按下顺序 = touches_ 顺序（主触点永远是最早按下的那一根）
    for (UINT i = 0; i < count; i++) {
        const TOUCHINPUT& t = ti[i];
        const bool isDown = (t.dwFlags & TOUCHEVENTF_DOWN) != 0;
        const bool isUp   = (t.dwFlags & TOUCHEVENTF_UP) != 0;
        const bool isMove = (t.dwFlags & TOUCHEVENTF_MOVE) != 0;
        if (!isDown && !isUp && !isMove) continue;

        // 百分之一像素的屏幕坐标 → 客户区像素（与 GLFW 的鼠标坐标同一口径）
        POINT pt;
        pt.x = t.x / 100;
        pt.y = t.y / 100;
        ScreenToClient(hwnd, &pt);
        const Vec2 pos((float)pt.x, (float)pt.y);
        const unsigned long long id = (unsigned long long)t.dwID;

        auto findTp = [&]() -> int {
            for (int k = 0; k < (int)touches_.size(); k++)
                if (touches_[(size_t)k].id == id) return k;
            return -1;
        };

        if (isDown && findTp() < 0) {
            TouchPoint tp; tp.id = id; tp.x = pos.x; tp.y = pos.y;
            touches_.push_back(tp);
            touchActive_ = true;
            // 手势态里新按下的手指只登记：不接管光标、不补 Down
            // （否则三指变四指时会突然冒出一串点击）
            if (primaryTouch_ == 0 && !gestureMode_) {
                // 没有主触点（第一根手指，或上一轮移窗结束后残留的手指已清空）→ 接管光标
                primaryTouch_ = id;
                touchLast_ = pos;
                // 自绘标题栏的「原生拖动区」（winHitTest 返 2=HTCAPTION）：
                // 系统原生拖动只认真实鼠标消息，触摸这里由平台层按屏幕位移移动窗口。
                if (winHitTest((int)pt.x, (int)pt.y) == 2) {
                    touchDragWin_ = true;
                    touchDragSX_ = (float)(t.x / 100);   // 屏幕坐标（移动量用，不受客户区变化影响）
                    touchDragSY_ = (float)(t.y / 100);
                    touchDragWX_ = 0; touchDragWY_ = 0;
                    glfwGetWindowPos(glfw_, &touchDragWX_, &touchDragWY_);
                } else {
                    Event mv; mv.kind = EventKind::MouseMove; mv.mouse = pos; mv.touch = true;
                    pending_.push_back(mv);
                    Event dn; dn.kind = EventKind::MouseDown; dn.button = 0; dn.mouse = pos;
                    dn.touch = true;
                    pending_.push_back(dn);
                    touchHeld_ = true;
                }
            }
            continue;
        }
        if (isMove) {
            const int k = findTp();
            if (k >= 0) { touches_[(size_t)k].x = pos.x; touches_[(size_t)k].y = pos.y; }
            if (id != primaryTouch_) continue;     // 非主触点移动：不抢光标
            touchLast_ = pos;
            touchActive_ = true;
            if (touchDragWin_) {                   // 拖标题栏：移窗（Aero 贴靠交给系统）
                const float dx = (float)(t.x / 100) - touchDragSX_;
                const float dy = (float)(t.y / 100) - touchDragSY_;
                glfwSetWindowPos(glfw_, touchDragWX_ + (int)std::lround(dx),
                                 touchDragWY_ + (int)std::lround(dy));
                continue;
            }
            Event mv; mv.kind = EventKind::MouseMove; mv.mouse = pos; mv.touch = true;
            pending_.push_back(mv);
            continue;
        }
        if (isUp) {
            const int k = findTp();
            if (k >= 0) touches_.erase(touches_.begin() + k);
            if (id != primaryTouch_) continue;      // 非主触点抬起：不影响光标
            if (touchDragWin_) {                    // 移窗结束：不当点击，也不交接
                touchDragWin_ = false;
                primaryTouch_ = 0;
                continue;
            }

            // 主触点抬起：先补 Up（用最后位置，避免坐标飘到界外）
            if (touchHeld_) {
                Event up; up.kind = EventKind::MouseUp; up.button = 0; up.mouse = touchLast_;
                up.touch = true;
                pending_.push_back(up);
                touchHeld_ = false;
            }
            primaryTouch_ = 0;
            if (!touches_.empty() && !gestureMode_) {
                // 交接：把主触点交给还按着的那根手指，拖动/点击链不断
                const TouchPoint& nx = touches_.front();
                primaryTouch_ = nx.id;
                touchLast_ = Vec2(nx.x, nx.y);
                Event mv; mv.kind = EventKind::MouseMove; mv.mouse = touchLast_;
                mv.touch = true;
                pending_.push_back(mv);
                Event dn; dn.kind = EventKind::MouseDown; dn.button = 0; dn.mouse = touchLast_;
                dn.touch = true;
                pending_.push_back(dn);
                touchHeld_ = true;
            }
        }
    }
    CloseTouchInputHandle(reinterpret_cast<HTOUCHINPUT>(lparam));

    // 多指仲裁：≥2 指 = 手势（移窗），<2 指 = 鼠标模拟（内容交互）。
    // 放在整批 TOUCHINPUT 处理完之后，保证同一帧内「放下第二根手指」立刻生效。
    updateTouchGesture();
}

// ---- 双指手势（≥2 指）→ TouchPan ----
// 两指质心的位移就是「整窗平移」的唯一来源：不进内容、不看控件，所以
// 内容吃满整个窗口（阅读页、设置页滚动区）也能拖着走。
// 手势期间单指点击链被掐断（补 Up），否则「先点到控件、再落下第二根手指」
// 会让控件一边跟着单指走、窗口一边跟着质心走。
void Window::updateTouchGesture() {
    if (touches_.empty() && touchHeld_) {
        // 触点被系统整批收回（WM_TOUCH 计数为 0 / 触摸取消）：补一条 Up，
        // 否则引擎会停在「左键一直按着」的状态，拖动链接不下来。
        Event up;
        up.kind = EventKind::MouseUp; up.button = 0; up.mouse = touchLast_;
        up.touch = true;
        pending_.push_back(up);
        touchHeld_ = false;
        primaryTouch_ = 0;
    }
    if (touches_.size() < 2) {
        if (gestureMode_) {
            gestureMode_ = false;
            // 收尾：告诉系统「手势结束，解锁移窗目标」。fingers=0 是唯一判据。
            Event end;
            end.kind = EventKind::TouchPan;
            end.mouse = touchLast_;
            end.fingers = 0;
            end.touch = true;
            pending_.push_back(end);
            // 手势结束仍留着一根手指：把它重新扶正成主触点并补 Down，
            // 否则这只手从此不再产生事件 —— 表现为「双指之后单指怎么滑都没反应」。
            if (!touches_.empty()) {
                const TouchPoint& nx = touches_.front();
                primaryTouch_ = nx.id;
                touchLast_ = Vec2(nx.x, nx.y);
                Event mv; mv.kind = EventKind::MouseMove; mv.mouse = touchLast_;
                mv.touch = true;
                pending_.push_back(mv);
                Event dn; dn.kind = EventKind::MouseDown; dn.button = 0;
                dn.mouse = touchLast_; dn.touch = true;
                pending_.push_back(dn);
                touchHeld_ = true;
            }
        }
        return;
    }

    const TouchPoint& a = touches_[0];
    const TouchPoint& b = touches_[1];
    const float cx = (a.x + b.x) * 0.5f;
    const float cy = (a.y + b.y) * 0.5f;
    const float dist = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));

    if (!gestureMode_) {
        gestureMode_ = true;
        touchActive_ = true;
        if (touchHeld_) {                    // 掐断进行中的单指点击链
            Event up;
            up.kind = EventKind::MouseUp; up.button = 0; up.mouse = touchLast_;
            up.touch = true;
            pending_.push_back(up);
            touchHeld_ = false;
        }
        primaryTouch_ = 0;                   // 手势期间不接管光标
        touchDragWin_ = false;
        gestureCX_ = cx; gestureCY_ = cy;
        gestureDist_ = dist;
        Event begin;                         // 进手势：零位移那条只用来锁定目标容器
        begin.kind = EventKind::TouchPan;
        begin.mouse = Vec2(cx, cy);
        begin.pan = Vec2(0.0f, 0.0f);
        begin.pinch = 1.0f;
        begin.fingers = (int)touches_.size();
        begin.touch = true;
        pending_.push_back(begin);
        return;
    }

    const float dx = cx - gestureCX_;
    const float dy = cy - gestureCY_;
    gestureCX_ = cx; gestureCY_ = cy;
    // 捏合比（两指间距变化）：小于 12px 的抖动忽略，避免松手瞬间噪声缩放
    float pinch = 1.0f;
    if (gestureDist_ > 24.0f && dist > 24.0f && std::fabs(dist - gestureDist_) > 12.0f)
        pinch = dist / gestureDist_;
    gestureDist_ = dist;
    if (dx == 0.0f && dy == 0.0f && pinch == 1.0f) return;   // 没动就不发
    Event e;
    e.kind = EventKind::TouchPan;
    e.mouse = Vec2(cx, cy);
    e.pan = Vec2(dx, dy);
    e.pinch = pinch;
    e.fingers = (int)touches_.size();
    e.touch = true;
    pending_.push_back(e);
}
#else
void Window::touchMessage(unsigned long long, unsigned long long) {}
void Window::updateTouchGesture() {}
#endif

// ---- callbacks（事件按 userPointer 分入本窗口队列） ----

void Window::onMove(GLFWwindow* w, double x, double y) {
    auto* s = selfOf(w);
    if (!s) return;
    // 触摸活跃期：Windows 会把触摸「提拔」成鼠标消息（WM_MOUSEMOVE），
    // 这类合成事件会在同一帧里把 pointerTouch 清掉，导致系统把单指判成
    // 「鼠标拖动内容」（改值/拖元素），滚轮容器就再也收不到单指滑动。
    // 触摸期间一律忽略提拔鼠标事件；手指抬起（触点清空）后自动恢复。
    if (!s->touchStale_ && (s->touchHeld_ || !s->touches_.empty())) return;
    s->touchActive_ = false;      // 真鼠标动了：最近输入不再是触摸
    Event e; e.kind = EventKind::MouseMove; e.mouse = Vec2(float(x), float(y));
    s->pending_.push_back(e);
}
void Window::onMouse(GLFWwindow* w, int button, int action, int mods) {
    auto* s = selfOf(w);
    if (!s) return;
    if (!s->touchStale_ && (s->touchHeld_ || !s->touches_.empty())) return;   // 同上：忽略提拔鼠标按键
    s->touchActive_ = false;
    double x, y; glfwGetCursorPos(w, &x, &y);
    Event e;
    e.kind = action == GLFW_PRESS ? EventKind::MouseDown : EventKind::MouseUp;
    e.button = button; e.mods = mods; e.mouse = Vec2(float(x), float(y));
    s->pending_.push_back(e);
}
void Window::onWheel(GLFWwindow* w, double /*dx*/, double dy) {
    auto* s = selfOf(w);
    if (!s) return;
    Event e; e.kind = EventKind::MouseWheel; e.wheel = float(dy);
    s->pending_.push_back(e);
}
void Window::onKey(GLFWwindow* w, int key, int sc, int action, int mods) {
    auto* s = selfOf(w);
    if (!s) return;
    Event e;
    // GLFW action 三态：PRESS=按下 REPEAT=按住自动重复 RELEASE=松开。
    // REPEAT 必须按 KeyDown 处理（保持 keyHeld_ 置位）：旧实现
    // `action == PRESS ? KeyDown : KeyUp` 把 REPEAT 误判成 KeyUp，
    // 按住键 500ms 后 keyHeld_ 被错误清零 → keyDown() 状态错乱
    e.kind = (action == GLFW_RELEASE) ? EventKind::KeyUp : EventKind::KeyDown;
    e.key = key; e.scancode = sc; e.mods = mods;
    s->pending_.push_back(e);
    // GLFW char 回调只发可打印字符：回车/退格由 key 回调补充注入字符流
    // （PRESS + REPEAT 均注入，支持按住退格连续删除；输入框统一从 chars() 取）
    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        unsigned int cp = 0;
        if (key == 257 /*GLFW_KEY_ENTER*/ || key == 335 /*GLFW_KEY_KP_ENTER*/) cp = 13;
        else if (key == 259 /*GLFW_KEY_BACKSPACE*/) cp = 8;
        if (cp) {
            Event ce; ce.kind = EventKind::Char; ce.codepoint = cp;
            s->pending_.push_back(ce);
        }
    }
}
void Window::onChar(GLFWwindow* w, unsigned int cp) {
    auto* s = selfOf(w);
    if (!s) return;
    Event e; e.kind = EventKind::Char; e.codepoint = cp;
    s->pending_.push_back(e);
}
void Window::onResize(GLFWwindow* w, int wdt, int hgt) {
    auto* s = selfOf(w);
    if (!s) return;
    // 无效几何不入事件流（最小化防护）：Windows 下窗口最小化（iconified）
    // 时帧缓冲尺寸变 0×0，GLFW 照常回调——若放行，下游 devSx_=0/0 变 NaN、
    // g_uiCtx.winW/H=0、LayerStack::rescale 的位置映射比 kx=0/旧宽=0 把
    // 全部悬浮窗堆到左上角；恢复时 rescale 的 oldW>0.5 保护使位置不再
    // 映射，窗口永远回不来。此处单点丢弃，w_/h_ 保持上个有效值；
    // 恢复窗口时 GLFW 会再发真实尺寸事件，适配链路自然愈合。
    if (wdt <= 0 || hgt <= 0) return;
    s->w_ = wdt; s->h_ = hgt;
    Event e; e.kind = EventKind::Resize; e.width = wdt; e.height = hgt;
    s->pending_.push_back(e);
}
void Window::onClose(GLFWwindow* w) {
    auto* s = selfOf(w);
    if (!s) return;
    Event e; e.kind = EventKind::Close;
    s->pending_.push_back(e);
}

// ---------------- 文件拖放 ----------------

void Window::onDrop(GLFWwindow* w, int count, const char** paths) {
    // GLFW 保证 paths 各项以 UTF-8 编码且回调线程 = 主线程；
    // 按 userPointer 分流入本窗口队列（与事件分流同模式）
    if (Window* s = selfOf(w)) {
        for (int i = 0; i < count; i++) {
            if (paths[i] && paths[i][0]) s->dropped_.emplace_back(paths[i]);
        }
    }
}

size_t Window::takeDroppedFiles(char* buf, size_t cap) {
    if (dropped_.empty()) return 0;   // 没东西可取：不动 buf
    // 需要的字节 = 每条路径 + 之间的 '\n' + 结尾 0
    size_t need = 1;
    for (size_t i = 0; i < dropped_.size(); i++) {
        need += dropped_[i].size();
        if (i + 1 < dropped_.size()) need += 1;
    }
    // 装不下就不消费，回报所需字节（调用方扩容后重取，绝不截断）
    if (!buf || cap < need) return need;
    size_t at = 0;
    for (size_t i = 0; i < dropped_.size(); i++) {
        const std::string& path = dropped_[i];
        std::memcpy(buf + at, path.data(), path.size());
        at += path.size();
        if (i + 1 < dropped_.size()) buf[at++] = '\n';
    }
    buf[at] = '\0';
    dropped_.clear();                 // 取走即清空本批
    return at + 1;
}

} // namespace ui