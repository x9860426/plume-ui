// Android 版 GLFW 垫片：EGL（GLES3）+ ANativeWindow + 事件泵。
//
// 桌面版引擎里 GLFW 干三件事：建窗口/GL 上下文、泵事件、给光标与窗口状态。
// Android 没有「窗口」这层概念，只有一块 ANativeWindow（由 NativeActivity 给），
// 因此这里：
//   · 只有一个窗口对象，第二个 glfwCreateWindow 直接返回 nullptr（引擎会跳过它）；
//   · 上下文走 EGL/GLES3，glfwMakeContextCurrent → eglMakeCurrent；
//   · glfwPollEvents 就是「泵一次 Android looper」：生命周期（表面创建/销毁/尺寸）
//     + 输入事件（转给 vb::dispatchInput）。
#include "AndroidPlatform.h"
#include "../PlatSensor.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/log.h>
#include <android_native_app_glue.h>

#include <ctime>
#include <cstring>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#define VB_LOG(...) __android_log_print(ANDROID_LOG_INFO, "vastbox", __VA_ARGS__)

// ---- 唯一窗口对象（GLFWwindow 定义只在本编译单元可见）----
struct GLFWwindow {
    int  width  = 0;
    int  height = 0;
    int  shouldClose = 0;
    int  visible = 1;
    int  maximized = 0;
    int  cursorMode = GLFW_CURSOR_NORMAL;
    void* user = nullptr;
    GLFWcursorposfun       cursorPosCb = nullptr;
    GLFWmousebuttonfun     mouseBtnCb  = nullptr;
    GLFWscrollfun          scrollCb    = nullptr;
    GLFWkeyfun             keyCb       = nullptr;
    GLFWcharfun            charCb      = nullptr;
    GLFWframebuffersizefun fbSizeCb    = nullptr;
    GLFWwindowclosefun     closeCb     = nullptr;
    GLFWdropfun            dropCb      = nullptr;
};

namespace {

GLFWwindow  g_window;                 // 静态唯一窗口（地址稳定）
bool        g_windowLive = false;
bool        g_glfwInit   = false;

EGLDisplay  g_dpy = EGL_NO_DISPLAY;
EGLConfig   g_cfg = nullptr;
EGLContext  g_ctx = EGL_NO_CONTEXT;
EGLSurface  g_surf = EGL_NO_SURFACE;

ANativeWindow* g_pendingWindow = nullptr;   // 上一次处理过的 ANativeWindow
int  g_w = 0, g_h = 0;
int  g_swapInterval = 0;
GLFWwindow* g_current = nullptr;

double nowSeconds() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

void querySize(ANativeWindow* win) {
    if (!win) { g_w = g_h = 0; return; }
    g_w = ANativeWindow_getWidth(win);
    g_h = ANativeWindow_getHeight(win);
    if (g_w <= 0 || g_h <= 0) { g_w = g_h = 0; }
}

void destroySurface() {
    if (g_dpy != EGL_NO_DISPLAY && g_surf != EGL_NO_SURFACE) {
        eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroySurface(g_dpy, g_surf);
        g_surf = EGL_NO_SURFACE;
    }
    g_pendingWindow = nullptr;
    g_w = g_h = 0;
    g_current = nullptr;
}

// EGL 初始化（幂等）：显示 + 配置 + GLES3 上下文。
// 关键：入口线程要「先等到表面」才能进引擎，而表面创建又必须有 EGL 对象，
// 所以 EGL 初始化不能挂在这边的 glfwInit 上（那是窗口构造时才调的），
// 必须抽出来由事件泵自己触发。
bool ensureEgl() {
    if (g_glfwInit) return true;
    if (g_dpy == EGL_NO_DISPLAY) {
        g_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (g_dpy == EGL_NO_DISPLAY) { VB_LOG("eglGetDisplay failed"); return false; }
        if (!eglInitialize(g_dpy, nullptr, nullptr)) {
            VB_LOG("eglInitialize failed: 0x%x", eglGetError());
            g_dpy = EGL_NO_DISPLAY;
            return false;
        }
        eglBindAPI(EGL_OPENGL_ES_API);
    }
    if (!g_cfg) {
        const EGLint cfgAttrs[] = {
            EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
            EGL_NONE
        };
        EGLint numCfg = 0;
        if (!eglChooseConfig(g_dpy, cfgAttrs, &g_cfg, 1, &numCfg) || numCfg < 1) {
            VB_LOG("eglChooseConfig failed: 0x%x", eglGetError());
            return false;
        }
    }
    if (g_ctx == EGL_NO_CONTEXT) {
        const EGLint ctxAttrs[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
        g_ctx = eglCreateContext(g_dpy, g_cfg, EGL_NO_CONTEXT, ctxAttrs);
        if (g_ctx == EGL_NO_CONTEXT) {
            VB_LOG("eglCreateContext failed: 0x%x", eglGetError());
            return false;
        }
    }
    g_glfwInit = true;
    return true;
}

bool createSurface(ANativeWindow* win) {
    if (!win) return false;
    if (!ensureEgl()) return false;
    if (g_surf != EGL_NO_SURFACE && g_pendingWindow == win) return true;
    destroySurface();
    ANativeWindow_setBuffersGeometry(win, 0, 0, WINDOW_FORMAT_RGBA_8888);
    g_surf = eglCreateWindowSurface(g_dpy, g_cfg, win, nullptr);
    if (g_surf == EGL_NO_SURFACE) {
        VB_LOG("eglCreateWindowSurface failed: 0x%x", eglGetError());
        g_pendingWindow = nullptr;
        return false;
    }
    g_pendingWindow = win;
    querySize(win);
    if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) {
        VB_LOG("eglMakeCurrent failed: 0x%x", eglGetError());
    }
    eglSwapInterval(g_dpy, g_swapInterval);
    if (g_windowLive) {
        g_window.width  = g_w;
        g_window.height = g_h;
        if (g_window.fbSizeCb) g_window.fbSizeCb(&g_window, g_w, g_h);
    }
    VB_LOG("surface ready %dx%d", g_w, g_h);
    return true;
}

void notifyResize() {
    if (!g_pendingWindow) return;
    int w = ANativeWindow_getWidth(g_pendingWindow);
    int h = ANativeWindow_getHeight(g_pendingWindow);
    if (w <= 0 || h <= 0) return;
    if (w == g_w && h == g_h) return;
    g_w = w; g_h = h;
    g_window.width = w;
    g_window.height = h;
    if (g_windowLive && g_window.fbSizeCb) g_window.fbSizeCb(&g_window, w, h);
}

// ---- looper 泵：生命周期 + 输入 ----
void pumpOnce() {
    android_app* a = vb::app();
    if (!a || !a->looper) return;
    for (;;) {
        int events = 0;
        void* data = nullptr;
        int ident = ALooper_pollOnce(0, nullptr, &events, &data);
        if (ident < 0) break;                 // TIMEOUT / ERROR：本帧没事件了

        if (ident == LOOPER_ID_MAIN) {
            int8_t cmd = android_app_read_cmd(a);
            android_app_pre_exec_cmd(a, cmd);
            switch (cmd) {
                case APP_CMD_INIT_WINDOW:
                    if (a->window) createSurface(a->window);
                    break;
                case APP_CMD_TERM_WINDOW:
                    destroySurface();
                    break;
                case APP_CMD_WINDOW_RESIZED:
                case APP_CMD_CONFIG_CHANGED:
                    notifyResize();
                    if (cmd == APP_CMD_CONFIG_CHANGED) vb::dispatchLifecycle(4);   // P3.7 配置变化钩子
                    break;
                case APP_CMD_LOW_MEMORY:
                    VB_LOG("low memory");
                    vb::dispatchLifecycle(3);   // P3.7 低内存钩子（释放图片缓存）
                    break;
                case APP_CMD_PAUSE:
                    vb::dispatchLifecycle(1);   // P3.7 切后台：存布局 + 暂停渲染
                    break;
                case APP_CMD_RESUME:
                    vb::dispatchLifecycle(2);   // P3.7 回前台：恢复渲染
                    break;
                default:
                    break;
            }
            android_app_post_exec_cmd(a, cmd);
        } else if (ident == LOOPER_ID_INPUT) {
            AInputEvent* ev = nullptr;
            while (AInputQueue_getEvent(a->inputQueue, &ev) >= 0) {
                bool handled = vb::dispatchInput(ev);
                AInputQueue_finishEvent(a->inputQueue, ev, handled ? 1 : 0);
                ev = nullptr;
            }
        } else if (ident == LOOPER_ID_USER) {
            plat::sensorPump();               // 传感器样本（陀螺仪），由平台传感器层自己收
        } else {
        }
    }
}

} // namespace

// ============================================================
// GLFW API 实现
// ============================================================

extern "C" {

int glfwInit(void) {
    if (!ensureEgl()) return GLFW_FALSE;
    if (!g_glfwInit) VB_LOG("EGL 未就绪");
    return GLFW_TRUE;
}

void glfwTerminate(void) {
    destroySurface();
    if (g_dpy != EGL_NO_DISPLAY) {
        if (g_ctx != EGL_NO_CONTEXT) eglDestroyContext(g_dpy, g_ctx);
        eglTerminate(g_dpy);
    }
    g_ctx = EGL_NO_CONTEXT;
    g_dpy = EGL_NO_DISPLAY;
    g_glfwInit = false;
    g_windowLive = false;
}

void glfwPollEvents(void) { pumpOnce(); }
void glfwWaitEventsTimeout(double seconds) {
    (void)seconds;
    pumpOnce();
}

double glfwGetTime(void) { return nowSeconds(); }
void   glfwSetTime(double) {}

void glfwWindowHint(int, int) {}   // 全部忽略：形态由 manifest/系统决定

GLFWwindow* glfwCreateWindow(int width, int height, const char* title,
                             GLFWmonitor*, GLFWwindow* share) {
    (void)title; (void)share;
    if (g_windowLive) {
        VB_LOG("glfwCreateWindow: Android 只有一个窗口，第二个被拒绝");
        return nullptr;
    }
    if (g_surf == EGL_NO_SURFACE) {
        VB_LOG("glfwCreateWindow: 还没有 ANativeWindow");
        return nullptr;
    }
    g_window = GLFWwindow{};
    g_window.width  = g_w > 0 ? g_w : width;
    g_window.height = g_h > 0 ? g_h : height;
    g_windowLive = true;
    return &g_window;
}

void glfwDestroyWindow(GLFWwindow* w) {
    if (w == &g_window) {
        g_windowLive = false;
        g_window = GLFWwindow{};
    }
}

int  glfwWindowShouldClose(GLFWwindow* w) { return w ? w->shouldClose : 1; }
void glfwSetWindowShouldClose(GLFWwindow* w, int v) { if (w) w->shouldClose = v; }

void glfwGetFramebufferSize(GLFWwindow* w, int* width, int* height) {
    int cw = g_w, ch = g_h;
    if ((cw <= 0 || ch <= 0) && g_pendingWindow) {
        cw = ANativeWindow_getWidth(g_pendingWindow);
        ch = ANativeWindow_getHeight(g_pendingWindow);
    }
    if (w && (cw <= 0 || ch <= 0)) { cw = w->width; ch = w->height; }
    if (width)  *width  = cw > 0 ? cw : 1280;
    if (height) *height = ch > 0 ? ch : 720;
}

void glfwGetWindowSize(GLFWwindow* w, int* width, int* height) {
    glfwGetFramebufferSize(w, width, height);
}
void glfwSetWindowSize(GLFWwindow* w, int width, int height) {
    if (w) { w->width = width; w->height = height; }   // 系统窗口尺寸不可改：只记名义值
}
void glfwGetWindowPos(GLFWwindow*, int* xpos, int* ypos) {
    if (xpos) *xpos = 0;
    if (ypos) *ypos = 0;
}
void glfwSetWindowPos(GLFWwindow*, int, int) {}       // 全屏单窗口：位置无意义
void glfwGetCursorPos(GLFWwindow* w, double* xpos, double* ypos) {
    (void)w;
    if (xpos) *xpos = 0.0;
    if (ypos) *ypos = 0.0;
}

void glfwMakeContextCurrent(GLFWwindow* w) {
    if (!g_glfwInit) return;
    if (!w) {
        eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        g_current = nullptr;
        return;
    }
    if (g_surf == EGL_NO_SURFACE) return;
    if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) {
        VB_LOG("eglMakeCurrent failed: 0x%x", eglGetError());
        return;
    }
    g_current = w;
}
GLFWwindow* glfwGetCurrentContext(void) { return g_current; }

void glfwSwapBuffers(GLFWwindow*) {
    if (g_dpy == EGL_NO_DISPLAY || g_surf == EGL_NO_SURFACE) return;   // 表面没了：本帧丢弃
    if (!eglSwapBuffers(g_dpy, g_surf)) {
        EGLint err = eglGetError();
        if (err == EGL_BAD_SURFACE || err == EGL_BAD_NATIVE_WINDOW) {
            VB_LOG("eglSwapBuffers lost surface (0x%x)", err);
            destroySurface();
        }
    }
}

void glfwSwapInterval(int interval) {
    g_swapInterval = interval;
    if (g_dpy != EGL_NO_DISPLAY && g_surf != EGL_NO_SURFACE)
        eglSwapInterval(g_dpy, interval);
}

GLFWglproc glfwGetProcAddress(const char* name) {
    return (GLFWglproc)eglGetProcAddress(name);
}

void glfwSetWindowUserPointer(GLFWwindow* w, void* p) { if (w) w->user = p; }
void* glfwGetWindowUserPointer(GLFWwindow* w) { return w ? w->user : nullptr; }

void glfwSetCursorPosCallback(GLFWwindow* w, GLFWcursorposfun cb) { if (w) w->cursorPosCb = cb; }
void glfwSetMouseButtonCallback(GLFWwindow* w, GLFWmousebuttonfun cb) { if (w) w->mouseBtnCb = cb; }
void glfwSetScrollCallback(GLFWwindow* w, GLFWscrollfun cb) { if (w) w->scrollCb = cb; }
void glfwSetKeyCallback(GLFWwindow* w, GLFWkeyfun cb) { if (w) w->keyCb = cb; }
void glfwSetCharCallback(GLFWwindow* w, GLFWcharfun cb) { if (w) w->charCb = cb; }
void glfwSetFramebufferSizeCallback(GLFWwindow* w, GLFWframebuffersizefun cb) { if (w) w->fbSizeCb = cb; }
void glfwSetWindowCloseCallback(GLFWwindow* w, GLFWwindowclosefun cb) { if (w) w->closeCb = cb; }
void glfwSetDropCallback(GLFWwindow* w, GLFWdropfun cb) { if (w) w->dropCb = cb; }

void glfwSetWindowAttrib(GLFWwindow* w, int attrib, int value) {
    if (!w) return;
    if (attrib == GLFW_MAXIMIZED) w->maximized = value;
    if (attrib == GLFW_VISIBLE)   w->visible = value;
}
int glfwGetWindowAttrib(GLFWwindow* w, int attrib) {
    if (!w) return 0;
    if (attrib == GLFW_MAXIMIZED) return w->maximized;
    if (attrib == GLFW_VISIBLE)   return w->visible;
    if (attrib == GLFW_FOCUSED)   return 1;
    return 0;
}
void glfwMaximizeWindow(GLFWwindow* w) { if (w) w->maximized = 1; }
void glfwRestoreWindow(GLFWwindow* w)  { if (w) w->maximized = 0; }
void glfwIconifyWindow(GLFWwindow*)    {}
void glfwShowWindow(GLFWwindow* w)     { if (w) w->visible = 1; }

void glfwSetInputMode(GLFWwindow* w, int mode, int value) {
    if (w && mode == GLFW_CURSOR) w->cursorMode = value;
}
int glfwGetInputMode(GLFWwindow* w, int mode) {
    if (w && mode == GLFW_CURSOR) return w->cursorMode;
    return 0;
}

GLFWcursor* glfwCreateStandardCursor(int) { return nullptr; }
void glfwDestroyCursor(GLFWcursor*) {}
void glfwSetCursor(GLFWwindow*, GLFWcursor*) {}

GLFWmonitor* glfwGetPrimaryMonitor(void) { return nullptr; }
const GLFWvidmode* glfwGetVideoMode(GLFWmonitor*) {
    static GLFWvidmode m{2880, 1800, 8, 8, 8, 60};
    return &m;
}
GLFWmonitor* glfwGetWindowMonitor(GLFWwindow*) { return nullptr; }
void glfwSetWindowMonitor(GLFWwindow*, GLFWmonitor*, int, int, int, int, int) {}

const char** glfwGetRequiredInstanceExtensions(unsigned int* count) {
    if (count) *count = 0;
    return nullptr;
}
int glfwCreateWindowSurface(void*, GLFWwindow*, const void*, void**) { return 1; }

void vbAndroidWindowResized(int width, int height) {
    if (width <= 0 || height <= 0) return;
    g_w = width; g_h = height;
    g_window.width = width; g_window.height = height;
    if (g_windowLive && g_window.fbSizeCb) g_window.fbSizeCb(&g_window, width, height);
}

void vbAndroidWindowClose(void) {
    if (g_windowLive) {
        g_window.shouldClose = 1;
        if (g_window.closeCb) g_window.closeCb(&g_window);
    }
}

} // extern "C"

// ============================================================
// vb 接口（给入口与 WindowAndroid 用）
// ============================================================
namespace vb {

bool surfaceReady() { return g_surf != EGL_NO_SURFACE && g_w > 0 && g_h > 0; }
ANativeWindow* nativeWindow() { return g_pendingWindow; }
int screenW() { return g_w; }
int screenH() { return g_h; }

} // namespace vb
