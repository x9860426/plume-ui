#pragma once
#include "Event.h"
#include <vector>

namespace ui {

class Input {
public:
    void beginFrame();
    void apply(const Event& e);

    Vec2 mouse() const { return mouse_; }
    bool mouseDown(int btn) const;   // held this frame
    bool mousePressed(int btn) const; // went down this frame
    bool mouseReleased(int btn) const;

    float wheelDelta() const { return wheelDelta_; }

    // ---- 触摸手势（双指平移）----
    // 本帧是否有手势事件（含「手势结束」那条：此时 touchFingers()==0）。
    bool touchPanning()    const { return touchPanning_; }
    Vec2 touchPan()        const { return touchPan_; }        // 本帧质心位移（逻辑像素）
    Vec2 touchCentroid()   const { return touchCentroid_; }   // 质心位置（逻辑像素）
    int  touchFingers()    const { return touchFingers_; }    // 0 = 手势结束
    // 本帧两指间距的缩放比（累积；1 = 没有缩放）。只给沙盘这类「容器内缩放」用。
    float touchZoom()      const { return touchZoom_; }
    // 最近一次指针事件是否来自触摸（鼠标移动/按下会清掉）。
    // 系统据此区分「手指单指拖动」与「鼠标拖动」，两者对窗口移动的策略不同。
    bool lastPointerWasTouch() const { return pointerTouch_; }

    bool keyDown(int key) const;
    bool keyPressed(int key) const;
    bool keyReleased(int key) const;

    // 该键「按下那一刻」的修饰位（1=Ctrl 2=Shift 4=Alt，已掩掉 CAPS/NUM 等
    // 状态位）。键路由（KeyRouter）按它区分 Ctrl+Z 与 Z，故必须随按键一起
    // 记录，不能事后读全局键盘状态——事后读会拿到「当前」而非「按下时」。
    int keyMods(int key) const;

    const std::vector<unsigned int>& chars() const { return chars_; }
    void clearChars() { chars_.clear(); }  // 窗口文本焦点消费后清空（防主界面重复处理）

    // ---- P3.2 IME 组合串（自绘输入框；平台窗口过程 → ImePreedit / ImeCommit）----
    // imePreedit 是当前组合串（未上屏，不写 EditText::buf），跨帧保持到收到空串
    // （组合结束/取消）或上屏；imePreeditCaret 是串内光标（UTF-8 字节偏移）。
    // version 每次 ImePreedit 事件自增：TextInputSystem 只消费「新事件」，
    // 焦点切换后不会把 Input 里残留的旧串重贴回来。
    const std::string& imePreedit() const { return imePreedit_; }
    int imePreeditCaret() const { return imePreeditCaret_; }
    int imePreeditVersion() const { return imePreeditVersion_; }
    // 最近一次 ImeCommit 上屏文本 + 版本（日志/自测用；上屏内容已解码进 chars() 字符流）
    const std::string& imeLastCommit() const { return imeLastCommit_; }
    int imeCommitVersion() const { return imeCommitVersion_; }

    bool closeRequested() const { return closeRequested_; }
    void setCloseRequested(bool v) { closeRequested_ = v; }

private:
    Vec2 mouse_{0, 0};
    bool mouseHeld_[3]   = {false, false, false};
    bool mousePrev_[3]   = {false, false, false};
    // ---- 同一帧内「按下→抬起」的点击补偿 ----
    // 手指/极快的点击可能在一帧的两个 poll 之间就走完 Down+Up：beginFrame 先把
    // held 拷成 prev，frame 内 Down 又把 held 置 true、Up 立刻置回 false，
    // 结果 mousePressed（held && !prev）与 mouseReleased（!held && prev）同时为假，
    // 这一次点击整帧丢失（触摸屏上表现为「必须长按才有效」）。
    // 处理：本帧按下的键如果同帧抬起，先把「松开」挂到下一帧开头补发——
    // 本帧按下成立（能触发点击），下一帧松开成立（拖动/点击链正常收尾）。
    bool downThisFrame_[3] = {false, false, false};
    int  pendingUp_[3]     = {0, 0, 0};

    float wheelDelta_    = 0.f;

    // ---- 触摸手势状态（每帧复位见 beginFrame）----
    bool touchPanning_   = false;      // 本帧收到手势事件
    Vec2 touchPan_{0, 0};              // 本帧质心位移累计
    Vec2 touchCentroid_{0, 0};         // 质心（最后一次手势事件的位置）
    int  touchFingers_   = 0;          // 手指数（0 = 手势结束）
    float touchZoom_     = 1.0f;       // 本帧捏合缩放比（累积）
    bool pointerTouch_   = false;      // 最近一次指针事件来自触摸

    static constexpr int kKeyCap = 512;
    bool keyHeld_[kKeyCap]  = {false};
    bool keyPrev_[kKeyCap]  = {false};
    int  keyMods_[kKeyCap]  = {0};   // 按下时的修饰位（KMOD_*，见 Input.cpp 归一）

    std::vector<unsigned int> chars_;
    bool closeRequested_ = false;

    // ---- P3.2 IME 组合状态（跨帧保持；beginFrame 不清）----
    std::string imePreedit_;        // 当前组合串（UTF-8；空 = 未组合）
    int  imePreeditCaret_ = 0;      // 组合串内光标（UTF-8 字节偏移）
    int  imePreeditVersion_ = 0;    // ImePreedit 事件版本号（每次事件自增）
    std::string imeLastCommit_;     // 最近一次上屏文本（UTF-8）
    int  imeCommitVersion_ = 0;     // ImeCommit 事件版本号（每次事件自增）
};

} // namespace ui