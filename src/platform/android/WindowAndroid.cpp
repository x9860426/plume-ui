// Android 版 ui::Window：把「一块 ANativeWindow + 触摸/按键」折算成引擎要的
// 单光标事件流。桌面版 Window.cpp（GLFW + Win32 WM_TOUCH）在 Android 上不参与编译。
//
// 折算口径与桌面版逐条对齐：
//   单指按下 → Move + Down(左键)，成为主触点；后按的手指只登记不抢光标；
//   主触点抬起 → Up；若还有手指按着，自动交接给它（Move + Down）；
//   ≥2 指 → TouchPan 手势（pan/pinch/fingers），手势期间不模拟鼠标；
//   手势退成 1 指 → 先发 fingers=0 收尾，再把剩下的手指扶正成主触点。
#include "Window.h"

#include "../core/Log.h"
#include "AndroidPlatform.h"
#include "core/platform/GlfwHost.hpp"

#include <android/input.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cmath>
#include <cstring>

namespace ui {

namespace {

Window* g_win = nullptr;   // 安卓只有一个窗口

int mapKeyCode(int32_t code) {
    switch (code) {
        case AKEYCODE_ESCAPE:      return GLFW_KEY_ESCAPE;
        case AKEYCODE_ENTER:       return GLFW_KEY_ENTER;
        case AKEYCODE_NUMPAD_ENTER:return GLFW_KEY_KP_ENTER;
        case AKEYCODE_DEL:         return GLFW_KEY_BACKSPACE;
        case AKEYCODE_FORWARD_DEL: return GLFW_KEY_DELETE;
        case AKEYCODE_TAB:         return GLFW_KEY_TAB;
        case AKEYCODE_SPACE:       return GLFW_KEY_SPACE;
        case AKEYCODE_DPAD_LEFT:   return GLFW_KEY_LEFT;
        case AKEYCODE_DPAD_RIGHT:  return GLFW_KEY_RIGHT;
        case AKEYCODE_DPAD_UP:     return GLFW_KEY_UP;
        case AKEYCODE_DPAD_DOWN:   return GLFW_KEY_DOWN;
        case AKEYCODE_MOVE_HOME:   return GLFW_KEY_HOME;
        case AKEYCODE_MOVE_END:    return GLFW_KEY_END;
        case AKEYCODE_GRAVE:       return GLFW_KEY_GRAVE_ACCENT;
        case AKEYCODE_MINUS:       return GLFW_KEY_MINUS;
        case AKEYCODE_EQUALS:      return GLFW_KEY_EQUAL;
        case AKEYCODE_LEFT_BRACKET:  return GLFW_KEY_LEFT_BRACKET;
        case AKEYCODE_RIGHT_BRACKET: return GLFW_KEY_RIGHT_BRACKET;
        case AKEYCODE_BACKSLASH:   return GLFW_KEY_BACKSLASH;
        case AKEYCODE_SEMICOLON:   return GLFW_KEY_SEMICOLON;
        case AKEYCODE_APOSTROPHE:  return GLFW_KEY_APOSTROPHE;
        case AKEYCODE_COMMA:       return GLFW_KEY_COMMA;
        case AKEYCODE_PERIOD:      return GLFW_KEY_PERIOD;
        case AKEYCODE_SLASH:       return GLFW_KEY_SLASH;
        case AKEYCODE_SHIFT_LEFT:  return GLFW_KEY_LEFT_SHIFT;
        case AKEYCODE_SHIFT_RIGHT: return GLFW_KEY_RIGHT_SHIFT;
        case AKEYCODE_CTRL_LEFT:   return GLFW_KEY_LEFT_CONTROL;
        case AKEYCODE_CTRL_RIGHT:  return GLFW_KEY_RIGHT_CONTROL;
        case AKEYCODE_ALT_LEFT:    return GLFW_KEY_LEFT_ALT;
        case AKEYCODE_ALT_RIGHT:   return GLFW_KEY_RIGHT_ALT;
        default: break;
    }
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z)
        return GLFW_KEY_A + (code - AKEYCODE_A);
    if (code >= AKEYCODE_0 && code <= AKEYCODE_9)
        return GLFW_KEY_0 + (code - AKEYCODE_0);
    if (code >= AKEYCODE_F1 && code <= AKEYCODE_F12)
        return GLFW_KEY_F1 + (code - AKEYCODE_F1);
    return -1;
}

} // namespace

// ============================================================
// 构造/析构
// ============================================================
Window::Window(int w, int h, const char* title, bool /*useVulkan*/, bool customFrame)
    : customFrame_(customFrame), w_(w), h_(h) {
    if (!wx::shared::platform::initGlfw()) {
        UI_LOG_ERROR("android: EGL/GLES 初始化失败");
        return;
    }
    if (g_win) {
        UI_LOG_ERROR("android: 只支持一个应用窗口");
        return;
    }
    glfw_ = glfwCreateWindow(w, h, title, nullptr, nullptr);
    if (!glfw_) {
        UI_LOG_ERROR("android: 创建窗口失败（表面未就绪？）");
        return;
    }
    glfwSetWindowUserPointer(glfw_, this);
    glfwGetFramebufferSize(glfw_, &w_, &h_);
    g_win = this;
    UI_LOG_INFO("android window: %dx%d (customFrame=%d)", w_, h_, customFrame_ ? 1 : 0);
}

Window::~Window() {
    if (g_win == this) g_win = nullptr;
    if (glfw_) glfwDestroyWindow(glfw_);
    glfw_ = nullptr;
}

void Window::terminateGLFW() { wx::shared::platform::terminateGlfw(); }

bool Window::shouldClose() const {
    return glfw_ ? glfwWindowShouldClose(glfw_) != 0 : true;
}

void Window::pollAll() {
    // 全局泵：Android looper 走一遍（生命周期 + 输入），事件直接进本窗口队列
    wx::shared::platform::pollEvents();
}

void Window::drainEvents(std::vector<Event>& out) {
    if (!glfw_) return;
    if (!pending_.empty()) {
        out.insert(out.end(), pending_.begin(), pending_.end());
        pending_.clear();
    }
    if (pendingResize_) {
        pendingResize_ = false;
        Event e;
        e.kind = EventKind::Resize;
        e.width = w_;
        e.height = h_;
        out.push_back(e);
    }
}

void* Window::nativeHandle() const { return glfw_; }

void Window::setPos(int, int) {}   // 全屏单窗口：位置无意义

void Window::setDecorated(bool decorated) {
    // 安卓没有系统边框：自绘/系统边框两态都按全屏自绘处理，只补一条 Resize
    if (customFrame_ == !decorated) return;
    customFrame_ = !decorated;
    pendingResize_ = true;
}

void Window::setSize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    glfwSetWindowSize(glfw_, w, h);
    pendingResize_ = true;
}

void Window::toggleFullscreen() { pendingResize_ = true; }   // 本来就全屏
void Window::minimize() {}
bool Window::isMaximized() const { return false; }
void Window::toggleMaximize() { pendingResize_ = true; }
bool Window::isFullscreen() const { return true; }
void Window::setRoundCorner(int) {}
void Window::setResizeCursor(int) {}
void Window::setCursorShape(int) {}
void Window::releaseCursorCapture() {}
void Window::setImeEnabled(bool) {}
// P3.2 IME：Android 输入法由系统软键盘/输入连接走输入框事件，不接 Win32 IMM32；
// 组合串事件永远为空 → 引擎按逐字符退化路径工作（drawInput 行为与旧版一致）。
void Window::setImeFocus(bool) {}
void Window::setImeCaretPos(int, int, int) {}
void Window::imeTestComposition(const char*, const char*, int) {}
void Window::imeTestEndComposition() {}
void Window::updateTouchGesture() {}
// P3.6 高 DPI：Android 由系统密度控制（Activity 配置变化经 Java 层反馈），这里仅留自测入口
void Window::setDpiScaleForTest(float) {}
// P3.7 生命周期：推一条 Lifecycle 事件（APP_CMD_PAUSE/RESUME/LOW_MEMORY/CONFIG_CHANGED / BACK 走这里）
void Window::postLifecycleForTest(int kind) {
    Event e; e.kind = EventKind::Lifecycle; e.life = kind;
    pending_.push_back(e);
}
void Window::androidLifecycleEvent(int kind) {
    Event e; e.kind = EventKind::Lifecycle; e.life = kind;
    pending_.push_back(e);
}

int Window::touchCount() const { return (int)touches_.size(); }

bool Window::touchPoint(int i, unsigned long long& id, float& x, float& y) const {
    if (i < 0 || i >= (int)touches_.size()) return false;
    const TouchPoint& t = touches_[(size_t)i];
    id = t.id;
    x = t.x;
    y = t.y;
    return true;
}

size_t Window::takeDroppedFiles(char*, size_t) { return 0; }   // 安卓没有文件拖放

void Window::touchMessage(unsigned long long, unsigned long long) {}

// ============================================================
// 输入：AInputEvent → 事件队列
// ============================================================
void Window::androidMotionEvent(const void* ev) {
    const AInputEvent* e = static_cast<const AInputEvent*>(ev);
    if (!e) return;
    const int32_t action  = AMotionEvent_getAction(e);
    const int32_t masked  = action & AMOTION_EVENT_ACTION_MASK;
    const int32_t pidx    = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
                            >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    const size_t  n       = AMotionEvent_getPointerCount(e);

    // ---- 触点表更新：MotionEvent 带着当前所有按着的手指 ----
    std::vector<TouchPoint> now;
    now.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (masked == AMOTION_EVENT_ACTION_POINTER_UP && (int32_t)i == pidx) continue;
        if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_CANCEL) continue;
        TouchPoint tp;
        tp.id = (unsigned long long)AMotionEvent_getPointerId(e, i);
        tp.x  = AMotionEvent_getX(e, i);
        tp.y  = AMotionEvent_getY(e, i);
        now.push_back(tp);
    }
    touches_.swap(now);
    touchTime_ = glfwGetTime();
    touchStale_ = false;

    auto emitMove = [this](const Vec2& p) {
        Event mv; mv.kind = EventKind::MouseMove; mv.mouse = p; mv.touch = true;
        pending_.push_back(mv);
    };
    auto emitDown = [this](const Vec2& p) {
        Event dn; dn.kind = EventKind::MouseDown; dn.button = 0; dn.mouse = p; dn.touch = true;
        pending_.push_back(dn);
    };
    auto emitUp = [this](const Vec2& p) {
        Event up; up.kind = EventKind::MouseUp; up.button = 0; up.mouse = p; up.touch = true;
        pending_.push_back(up);
    };

    // ---- ≥2 指：手势（TouchPan），不模拟鼠标 ----
    if (touches_.size() >= 2) {
        const TouchPoint& a = touches_[0];
        const TouchPoint& b = touches_[1];
        const float cx = (a.x + b.x) * 0.5f;
        const float cy = (a.y + b.y) * 0.5f;
        const float dist = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        touchActive_ = true;
        if (!gestureMode_) {
            gestureMode_ = true;
            if (touchHeld_) { emitUp(touchLast_); touchHeld_ = false; }   // 掐断单指链
            primaryTouch_ = 0;
            gestureCX_ = cx; gestureCY_ = cy; gestureDist_ = dist;
            Event begin;
            begin.kind = EventKind::TouchPan;
            begin.mouse = Vec2(cx, cy);
            begin.pan = Vec2(0.0f, 0.0f);
            begin.pinch = 1.0f;
            begin.fingers = (int)touches_.size();
            begin.touch = true;
            pending_.push_back(begin);
            touchLast_ = Vec2(cx, cy);
            return;
        }
        const float dx = cx - gestureCX_;
        const float dy = cy - gestureCY_;
        gestureCX_ = cx; gestureCY_ = cy;
        float pinch = 1.0f;
        if (gestureDist_ > 24.0f && dist > 24.0f && std::fabs(dist - gestureDist_) > 12.0f)
            pinch = dist / gestureDist_;
        gestureDist_ = dist;
        touchLast_ = Vec2(cx, cy);
        if (dx == 0.0f && dy == 0.0f && pinch == 1.0f) return;
        Event p;
        p.kind = EventKind::TouchPan;
        p.mouse = Vec2(cx, cy);
        p.pan = Vec2(dx, dy);
        p.pinch = pinch;
        p.fingers = (int)touches_.size();
        p.touch = true;
        pending_.push_back(p);
        return;
    }

    // ---- 手势退成 <2 指 ----
    if (gestureMode_) {
        gestureMode_ = false;
        Event end;
        end.kind = EventKind::TouchPan;
        end.mouse = touchLast_;
        end.fingers = 0;
        end.touch = true;
        pending_.push_back(end);
        primaryTouch_ = 0;
        touchHeld_ = false;
        if (touches_.size() == 1) {          // 剩下的手指扶正成主触点
            const TouchPoint& p0 = touches_.front();
            primaryTouch_ = p0.id;
            touchLast_ = Vec2(p0.x, p0.y);
            emitMove(touchLast_);
            emitDown(touchLast_);
            touchHeld_ = true;
        }
        return;
    }

    // ---- 0 指：抬起收尾 ----
    if (touches_.empty()) {
        if (touchHeld_) { emitUp(touchLast_); touchHeld_ = false; }
        primaryTouch_ = 0;
        return;
    }

    // ---- 恰好 1 指 ----
    const TouchPoint& p0 = touches_.front();
    const Vec2 pos(p0.x, p0.y);
    if (primaryTouch_ == 0) {                // 第一根手指：接管光标
        primaryTouch_ = p0.id;
        touchLast_ = pos;
        touchActive_ = true;
        emitMove(pos);
        emitDown(pos);
        touchHeld_ = true;
        return;
    }
    if (p0.id != primaryTouch_) {            // 主触点换了：先补 Up 再交接
        if (touchHeld_) { emitUp(touchLast_); touchHeld_ = false; }
        primaryTouch_ = p0.id;
        touchLast_ = pos;
        emitMove(pos);
        emitDown(pos);
        touchHeld_ = true;
        touchActive_ = true;
        return;
    }
    if (pos.x != touchLast_.x || pos.y != touchLast_.y) {
        touchLast_ = pos;
        touchActive_ = true;
        emitMove(pos);
    }
}

void Window::androidKeyEvent(const void* ev) {
    const AInputEvent* e = static_cast<const AInputEvent*>(ev);
    if (!e) return;
    const int32_t code   = AKeyEvent_getKeyCode(e);
    const int32_t action = AKeyEvent_getAction(e);
    const bool down = (action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_MULTIPLE);

    if (code == AKEYCODE_BACK) {
        if (down) {
            // P3.7 生命周期对齐：返回键不再直接关窗，改走统一 Lifecycle::Back 钩子
            // （有文本焦点→失焦；有顶层窗→关窗；否则回主界面）
            Event ev2; ev2.kind = EventKind::Lifecycle; ev2.life = 5;
            pending_.push_back(ev2);
        }
        return;
    }

    const int key = mapKeyCode(code);
    if (key >= 0) {
        Event ke;
        ke.kind = down ? EventKind::KeyDown : EventKind::KeyUp;
        ke.key = key;
        ke.scancode = code;
        ke.mods = AKeyEvent_getMetaState(e);
        pending_.push_back(ke);

        if (down && (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)) {
            Event ce; ce.kind = EventKind::Char; ce.codepoint = 13;
            pending_.push_back(ce);
        } else if (down && key == GLFW_KEY_BACKSPACE) {
            Event ce; ce.kind = EventKind::Char; ce.codepoint = 8;
            pending_.push_back(ce);
        }
    }

    if (!down) return;
    // Android 的 AInputEvent 不暴露 unicode 字符（只有键码），所以可打印字符
    // 由「键码 + Shift」自己算——够覆盖物理键盘/带实体键的外接键盘。
    const int32_t meta = AKeyEvent_getMetaState(e);
    const bool shift = (meta & AMETA_SHIFT_ON) != 0;
    unsigned int ch = 0;
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z) {
        ch = (unsigned int)('a' + (code - AKEYCODE_A));
        if (shift) ch -= 32;
    } else if (code >= AKEYCODE_0 && code <= AKEYCODE_9) {
        static const char* kShifted = ")!@#$%^&*";
        ch = shift ? (unsigned char)kShifted[code - AKEYCODE_0]
                   : (unsigned int)('0' + (code - AKEYCODE_0));
    } else if (code == AKEYCODE_SPACE) {
        ch = ' ';
    } else if (code == AKEYCODE_MINUS) {
        ch = shift ? '_' : '-';
    } else if (code == AKEYCODE_EQUALS) {
        ch = shift ? '+' : '=';
    } else if (code == AKEYCODE_COMMA) {
        ch = shift ? '<' : ',';
    } else if (code == AKEYCODE_PERIOD) {
        ch = shift ? '>' : '.';
    } else if (code == AKEYCODE_SLASH) {
        ch = shift ? '?' : '/';
    } else if (code == AKEYCODE_SEMICOLON) {
        ch = shift ? ':' : ';';
    } else if (code == AKEYCODE_APOSTROPHE) {
        ch = shift ? '"' : '\'';
    } else if (code == AKEYCODE_GRAVE) {
        ch = shift ? '~' : '`';
    }
    if (ch >= 0x20 && ch != 0x7f) {
        Event ce; ce.kind = EventKind::Char; ce.codepoint = ch;
        pending_.push_back(ce);
    }
}

void Window::androidRequestClose() {
    Event e; e.kind = EventKind::Close;
    pending_.push_back(e);
}

// 给 vb 命名空间搭桥（g_win 是 ui 内部状态）
bool androidDispatchInputGlobal(AInputEvent* e) {
    if (!e) return false;
    switch (AInputEvent_getType(e)) {
        case AINPUT_EVENT_TYPE_MOTION:
            if (!g_win) return false;
            g_win->androidMotionEvent(e);
            return true;
        case AINPUT_EVENT_TYPE_KEY:
            if (AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_MULTIPLE) return true;
            if (!g_win) return false;
            g_win->androidKeyEvent(e);
            return true;
        default:
            return false;
    }
}

void androidRequestCloseGlobal() {
    if (g_win) g_win->androidRequestClose();
    vbAndroidWindowClose();
}

// P3.7：Android 生命周期全局分发（APP_CMD_* 经 vb::dispatchLifecycle → 这里 → 窗口事件队列）
void androidDispatchLifecycleGlobal(int kind) {
    if (!g_win) return;
    g_win->androidLifecycleEvent(kind);
    UI_LOG_INFO("[lifecycle] android dispatch kind=%d", kind);
}

} // namespace ui

// ============================================================
// vb 输入分发（AndroidGlfw.cpp 的事件泵调这里）
// ============================================================
namespace vb {

bool dispatchInput(AInputEvent* e) { return ui::androidDispatchInputGlobal(e); }

void requestClose() { ui::androidRequestCloseGlobal(); }

// P3.7：Activity 生命周期（AndroidGlfw pumpOnce 的 APP_CMD_* 调这里）
void dispatchLifecycle(int kind) { ui::androidDispatchLifecycleGlobal(kind); }

} // namespace vb
