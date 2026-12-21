#include "Input.h"
#include <cstring>

namespace ui {

// P3.2 IME 上屏文本（UTF-8）→ 码点流：走与键盘 Char 同一条 chars() 字符流，
// 过滤/选区/maxBytes 全由 TextInputSystem::feedChar_ 复用，不另开输入通路。
static void appendUtf8AsCodepoints(std::vector<unsigned int>& out, const std::string& s) {
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = (unsigned char)s[i];
        unsigned int cp = c;
        size_t n = 1;
        if (c >= 0xF0 && i + 3 < s.size()) {
            cp = ((unsigned int)(c & 0x07u) << 18) |
                 ((unsigned int)((unsigned char)s[i + 1] & 0x3Fu) << 12) |
                 ((unsigned int)((unsigned char)s[i + 2] & 0x3Fu) << 6) |
                 (unsigned int)((unsigned char)s[i + 3] & 0x3Fu);
            n = 4;
        } else if (c >= 0xE0 && i + 2 < s.size()) {
            cp = ((unsigned int)(c & 0x0Fu) << 12) |
                 ((unsigned int)((unsigned char)s[i + 1] & 0x3Fu) << 6) |
                 (unsigned int)((unsigned char)s[i + 2] & 0x3Fu);
            n = 3;
        } else if (c >= 0xC0 && i + 1 < s.size()) {
            cp = ((unsigned int)(c & 0x1Fu) << 6) |
                 (unsigned int)((unsigned char)s[i + 1] & 0x3Fu);
            n = 2;
        }
        if (cp > 0 && cp < 0x110000) out.push_back(cp);
        i += n;
    }
}

void Input::beginFrame() {
    std::memcpy(mousePrev_, mouseHeld_, sizeof(mouseHeld_));
    std::memcpy(keyPrev_,  keyHeld_,  sizeof(keyHeld_));
    wheelDelta_ = 0.f;
    chars_.clear();
    // 手势：位移与「本帧有无事件」每帧清零；质心/手指数保留到最后一条事件，
    // 让系统在没事件的帧里也能读到当前手势状态。
    touchPanning_ = false;
    touchPan_ = Vec2(0.0f, 0.0f);
    touchZoom_ = 1.0f;

    // 上一帧「同帧按下并抬起」的点击：在这一帧开头补发松开
    // （prev 已拷成上一帧的 held=true → released() 本帧成立，点击链收尾）
    for (int b = 0; b < 3; b++) {
        downThisFrame_[b] = false;
        if (pendingUp_[b] > 0) {
            pendingUp_[b] = 0;          // 连点合并成一次（同一帧内的多次点击按一次算）
            mouseHeld_[b] = false;
        }
    }
}

void Input::apply(const Event& e) {
    // 指针来源标记：触摸折算出来的鼠标事件会把 pointerTouch_ 置真，真鼠标
    // 按下/抬起（平台层不置 touch）把它清掉 —— 单指/双指策略据此分流。
    // 注意：普通 MouseMove 只「置真」不清除。Windows 触摸提拔出来的鼠标移动
    // 会把标记清掉，单指就会被判成鼠标拖动内容（滚轮容器收不到上下滑）。
    if (e.kind == EventKind::MouseMove || e.kind == EventKind::MouseDown ||
        e.kind == EventKind::MouseUp || e.kind == EventKind::TouchPan) {
        if (e.touch) pointerTouch_ = true;
        else if (e.kind != EventKind::MouseMove) pointerTouch_ = false;
    }

    switch (e.kind) {
    case EventKind::TouchPan:
        // 双指平移：位移累计；fingers=0 只作为「手势结束」的收尾信号
        touchPanning_ = true;
        touchCentroid_ = e.mouse;
        touchFingers_ = e.fingers;
        touchPan_.x += e.pan.x;
        touchPan_.y += e.pan.y;
        if (e.pinch > 0.0f) touchZoom_ *= e.pinch;
        break;
    case EventKind::MouseMove:
        mouse_ = e.mouse;
        break;
    case EventKind::MouseDown:
        if (e.button >= 0 && e.button < 3) {
            mouseHeld_[e.button] = true;
            downThisFrame_[e.button] = true;
        }
        mouse_ = e.mouse;
        break;
    case EventKind::MouseUp:
        if (e.button >= 0 && e.button < 3) {
            // 同一帧内按下又抬起：把松开推迟到下一帧开头补发，
            // 否则这一下点击会被 beginFrame 的 prev 拷贝吃掉（快点击无反应）
            if (downThisFrame_[e.button] && mouseHeld_[e.button]) {
                if (pendingUp_[e.button] == 0) pendingUp_[e.button] = 1;
            } else {
                mouseHeld_[e.button] = false;
            }
        }
        mouse_ = e.mouse;
        break;
    case EventKind::MouseWheel:
        wheelDelta_ += e.wheel;
        break;
    case EventKind::KeyDown:
        if (e.key >= 0 && e.key < kKeyCap) {
            keyHeld_[e.key] = true;
            // 修饰位随按下记录并归一（只留 Ctrl/Shift/Alt 三位）：
            // GLFW 的 mods 还含 CAPS LOCK / NUM LOCK 等状态位，原样存进去
            // 会让「开着大写锁定按 Ctrl+Z」匹配失败
            const int kMask = 0x0001 | 0x0002 | 0x0004;   // SHIFT | CTRL | ALT
            const int m = e.mods & kMask;
            keyMods_[e.key] = (m & 0x0002 ? 1 : 0) |    // CTRL  → 1
                              (m & 0x0001 ? 2 : 0) |    // SHIFT → 2
                              (m & 0x0004 ? 4 : 0);     // ALT   → 4
        }
        break;
    case EventKind::KeyUp:
        if (e.key >= 0 && e.key < kKeyCap) keyHeld_[e.key] = false;
        break;
    case EventKind::Char:
        chars_.push_back(e.codepoint);
        break;
    case EventKind::ImePreedit:
        // 组合串更新（空串 = 组合结束/取消）：存最新值 + 版本号，由文本系统消费
        imePreedit_ = e.text;
        imePreeditCaret_ = e.imeCaret;
        if (imePreeditCaret_ < 0) imePreeditCaret_ = 0;
        if (imePreeditCaret_ > (int)imePreedit_.size()) imePreeditCaret_ = (int)imePreedit_.size();
        imePreeditVersion_++;
        break;
    case EventKind::ImeCommit:
        // 上屏：解码成码点追加进字符流（与手打同一条通路）；另记最近一次文本供日志
        appendUtf8AsCodepoints(chars_, e.text);
        imeLastCommit_ = e.text;
        imeCommitVersion_++;
        break;
    case EventKind::Close:
        closeRequested_ = true;
        break;
    default: break;
    }
}

bool Input::mouseDown(int btn) const {
    return btn >= 0 && btn < 3 && mouseHeld_[btn];
}
bool Input::mousePressed(int btn) const {
    return btn >= 0 && btn < 3 && mouseHeld_[btn] && !mousePrev_[btn];
}
bool Input::mouseReleased(int btn) const {
    return btn >= 0 && btn < 3 && !mouseHeld_[btn] && mousePrev_[btn];
}
bool Input::keyDown(int key) const {
    return key >= 0 && key < kKeyCap && keyHeld_[key];
}
bool Input::keyPressed(int key) const {
    return key >= 0 && key < kKeyCap && keyHeld_[key] && !keyPrev_[key];
}
bool Input::keyReleased(int key) const {
    return key >= 0 && key < kKeyCap && !keyHeld_[key] && keyPrev_[key];
}
int Input::keyMods(int key) const {
    return (key >= 0 && key < kKeyCap) ? keyMods_[key] : 0;
}

} // namespace ui