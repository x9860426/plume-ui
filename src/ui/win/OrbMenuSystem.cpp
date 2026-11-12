// AI生成
// ============================================================
// 环形菜单悬浮球系统实现
//
// 目录（与网页版一一对应，便于对照移植）：
//   1. 小工具       —— 颜色混合 / 缓动曲线
//   2. 布局与命中   —— geom / bounds / fitRing / hit*
//   3. 交互         —— handleInput 状态机（按下→拖拽/点击→吸附/展开）
//   4. 动画推进     —— update：展开量、弹簧、光钮滑动、睡眠
//   5. 绘制         —— 遮罩→盘→图标→光钮→球→引导→toast
//
// 所有时间量都来自 update(dt) 的真实秒；本文件不出现帧计数、不假设 60fps。
// 所有设计数值都来自 ORB_MENU_CONFIG；本文件不出现"魔法像素/魔法毫秒"。
// ============================================================
#include "OrbMenuSystem.h"
#include "UiContext.h"
#include "WinControls.h"
#include "StyleTpl.h"
#include "LayerStack.h"      // g_layerStack 需要完整类型（AppFwd 只是前向声明）
#include "../../core/Log.h"
#include "../Element.h"
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace ui {

namespace {

constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

// 覆盖 alpha（保留原 rgb）
inline Color withA(const Color& c, float a) { return Color(c.r, c.g, c.b, a); }

// 线性插值（含 alpha）
inline Color mix(const Color& a, const Color& b, float t) {
    return Color(a.r + (b.r - a.r) * t,
                 a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t,
                 a.a + (b.a - a.a) * t);
}

inline float deg2rad(float d) { return d * kPi / 180.0f; }

// ---- 亮度 / 对比：主题适配的唯一判据 ----
// 主题只保证「正文色 vs 页面色」「按钮字 vs 按钮底」这两对可读，
// 悬浮球要用的其它配对（图标 vs 盘面、光钮图标 vs 光钮底）都由这里现算。
inline float lum(const Color& c) {
    return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
}

// 取与底色亮度差更大的候选色（亮主题/暗主题各自动落到正确的一侧）
inline Color pickContrast(const Color& bg, const Color& a, const Color& b) {
    return (std::fabs(lum(a) - lum(bg)) >= std::fabs(lum(b) - lum(bg))) ? a : b;
}

// ============================================================
// 调色板（渲染唯一颜色源）
//
// 存在根因：主题只给语义色（bg/text/accent/card/btn…），不给「悬浮球色」。
// 旧写法把颜色算式散在 7 个 render* 里，同一个语义在三处用三种取法——
// 于是亮主题下球体取 btnBg 变浅灰（融进页面）、气泡取 menuBg 变白底白字。
// 现在把「语义色 → 控件固定色位」一次收口：render* 只认调色板，
// 换主题/改配色只动 makeOrbPalette 一处，不会再出现某一处漏适配。
// ============================================================
struct OrbPalette {
    Color plateCore;   // 盘心
    Color plateRim;    // 盘沿（比盘心压一档，给圆盘一道轮廓）
    Color glyph;       // 盘上图标
    Color hover;       // 图标 hover 底
    Color puck;        // 光钮（选中项）单一底色
    Color puckGlyph;   // 光钮图标
    Color ink;         // 墨色表面：球体底 / 气泡底
    Color inkLit;      // 墨面受光侧（体积感）
    Color onInk;       // 墨面前景：三横线 / × / halo / 气泡字
    Color ballRim;     // 折叠态球描边
    Color ballRing;    // 展开态内环
    Color pulse;       // 折叠态脉冲环
    Color stroke;      // 气泡描边
};

inline OrbPalette makeOrbPalette(const ThemeColors& t) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    OrbPalette pal{};

    // 盘面：卡片底（与页面天然分层）；盘沿向正文色压一档——
    // 亮主题下卡底几乎等于页面底色，不压边则白盘没有轮廓。
    pal.plateCore = t.cardBg1;
    pal.plateRim  = mix(mix(t.cardBg1, t.cardBg2, 1.0f - C.plateEdgeMix),
                        t.text, C.plateEdgeInk);

    // 盘上图标 / 悬停：正文色（「正文 vs 卡底」是主题保证的可读对）；
    // hover 用正文色的低不透明度圆，亮暗主题都淡淡可见（旧版用 bg1，白盘上等于没画）。
    pal.glyph = t.text;
    pal.hover = t.text;

    // 光钮：单一 accent 实心（选中项只要一个可辨的纯色块，不叠任何渐变）；
    // 图标自动挑对比强的一侧。
    pal.puck      = t.accent;
    pal.puckGlyph = pickContrast(t.accent, t.btnText, t.bg1);

    // 墨色面：正文色 —— 主题保证正文与页面可读，于是球体在任何主题下
    // 都与页面互为背景；受光侧向页面色靠拢（亮主题提亮、暗主题压暗，方向天然正确）。
    pal.ink    = t.text;
    pal.inkLit = mix(t.text, t.bg1, C.ballLitMix);
    pal.onInk  = t.bg1;

    pal.ballRim  = t.accent;   // 网页 .fab-ball 那圈青光
    pal.ballRing = t.bg1;      // 展开内环压在墨球上，只有页面色看得见
    pal.pulse    = t.accent;
    pal.stroke   = t.accent;   // 气泡描边沿用 accent（网页 rgba(150,225,255,.2) 同语义）
    return pal;
}

} // namespace

// ============================================================
// 基础取值
// ============================================================
float OrbMenuSystem::scale() const {
    return g_uiCtx.scale > 0.0f ? g_uiCtx.scale : 1.0f;
}

int OrbMenuSystem::effectiveStyle() const {
    // 0 = 系统跟随 → 落到系统默认；内部渲染值 = 游戏ID - 1
    return tpl::internalOf(g_uiCtx.orbStyle, tpl::orb::I_DEFAULT);
}

OrbMenuSystem::Geom OrbMenuSystem::geom() const {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    // 小屏判定按「逻辑宽」比较（winW 是屏幕像素）
    const bool small = (s > 0.0f) && ((float)g_uiCtx.winW / s < C.smallScreenW);

    Geom g{};
    const float plate = (small ? C.plateSizeSmall : C.plateSize) * s;
    g.plateR   = plate * 0.5f;
    g.slotR    = (small ? C.slotRadiusSmall : C.slotRadius) * s;
    g.slotSize = (small ? C.slotSizeSmall : C.slotSize) * s;
    g.primR    = g.plateR + C.primOutset * s;
    g.puckR    = (small ? C.puckSizeSmall : C.puckSize) * 0.5f * s;
    g.holeR    = g.puckR + C.holeGap * s;
    g.ballR    = C.ballSize * 0.5f * s;
    g.iconSize = (small ? C.iconSizeSmall : C.iconSize) * s;
    return g;
}

float OrbMenuSystem::angleOf(int index) const {
    const float n = (float)ORB_MENU_ITEM_COUNT;
    if (n <= 0.0f) return -90.0f;
    return -90.0f + 360.0f / n * (float)index;
}

// ============================================================
// 布局
// ============================================================
void OrbMenuSystem::placeFirstTime() {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Geom g = geom();
    const float H = (float)g_uiCtx.winH;

    const float lo = C.safeTop * s + g.ballR;
    float hi = H - C.safeBottom * s - g.ballR;
    if (hi < lo) hi = lo;

    x_ = tx_ = dockX(1, g.ballR);                      // 首次贴右
    y_ = ty_ = clampf(H * C.initYRatio, lo, hi);
    dockY_ = y_;
    if (!placed_) bornAt_ = time_;                     // 引导气泡超时基准
    placed_ = true;
}

float OrbMenuSystem::dockX(int side, float r) const {
    const float s = scale();
    const float gap = ORB_MENU_CONFIG.edgeGap * s;
    const float W = (float)g_uiCtx.winW;
    return (side > 0) ? (W - gap - r) : (gap + r);
}

// 完整贴边位：球沿与屏沿齐平（不留 edgeGap）——半隐藏球唤醒后停这里，
// 与窗口球「点击半隐藏球 → 夹回屏内」的落位口径一致。
float OrbMenuSystem::edgeX(float r) const {
    const float W = (float)g_uiCtx.winW;
    return (side_ > 0) ? (W - r) : r;
}

// 不使用态贴边：球心逼近屏沿（inset=0 时正好落在屏沿 → 屏内只露半个球），
// 与 LayerStack 窗口收拢球 hidden 时 x=0 / x=W 同一口径。
// 只动横向：用户拖出来的纵向高度保留，睡醒后仍在同一高度。
float OrbMenuSystem::dormantDockX(float r) const {
    const float inset = ORB_MENU_CONFIG.dormantDockInset * r;
    const float W = (float)g_uiCtx.winW;
    return (side_ > 0) ? (W - inset) : inset;
}

void OrbMenuSystem::clampToBounds(float& px, float& py) const {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Geom g = geom();
    const float W = (float)g_uiCtx.winW;
    const float H = (float)g_uiCtx.winH;

    const float minX = C.edgeGap * s + g.ballR;
    const float maxX = W - C.edgeGap * s - g.ballR;
    const float minY = C.safeTop * s + g.ballR;
    const float maxY = H - C.safeBottom * s - g.ballR;

    px = clampf(px, minX, maxX > minX ? maxX : minX);
    py = clampf(py, minY, maxY > minY ? maxY : minY);
}

void OrbMenuSystem::fitRing() {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Geom g = geom();
    const float W = (float)g_uiCtx.winW;
    const float H = (float)g_uiCtx.winH;

    // 环形区所需半径：光钮外沿 + 余量（网页 ringNeed 同构）
    const float need = g.primR + g.puckR + C.ringPad * s;

    const float loX = need, hiX = W - need;
    menuX_ = (hiX > loX) ? clampf(x_, loX, hiX) : W * 0.5f;

    const float loY = C.safeTop * s + need;
    const float hiY = H - C.safeBottom * s - need;
    menuY_ = (hiY > loY) ? clampf(y_, loY, hiY)
                         : (C.safeTop * s + H - C.safeBottom * s) * 0.5f;
}

// ============================================================
// 命中
// ============================================================
bool OrbMenuSystem::hitBall(const Vec2& m) const {
    const Geom g = geom();
    const float r = g.ballR * ballScale();   // 展开时球放大，命中范围同步
    const float dx = m.x - x_, dy = m.y - y_;
    return dx * dx + dy * dy <= r * r;
}

bool OrbMenuSystem::hitPlate(const Vec2& m) const {
    // 展开态菜单自身的范围：盘面（含图标圈与光钮）。
    // 只有落在这里才由 orb 消费输入；盘外一律透传给窗口层——
    // 悬浮层不是模态弹窗，不该把整屏点击都吃掉。
    const Geom g = geom();
    const float r = g.plateR * plateScale();
    const float dx = m.x - x_, dy = m.y - y_;
    return dx * dx + dy * dy <= r * r;
}

int OrbMenuSystem::hitItem(const Vec2& m) const {
    if (openAmt_ < 0.5f) return -1;          // 动画过半才开始可点，避免误触
    const Geom g = geom();
    const float rr = g.slotSize * 0.5f;
    for (int i = 0; i < ORB_MENU_ITEM_COUNT; i++) {
        const float ang = deg2rad(angleOf(i));
        const float ix = x_ + std::cos(ang) * g.slotR;
        const float iy = y_ + std::sin(ang) * g.slotR;
        const float dx = m.x - ix, dy = m.y - iy;
        if (dx * dx + dy * dy <= rr * rr) return i;
    }
    return -1;
}

// ============================================================
// 交互状态机
// ============================================================
void OrbMenuSystem::setOpen(bool v) {
    if (open_ == v) return;
    open_ = v;
    const Geom g = geom();
    if (v) {
        dormant_ = false;            // 展开即唤醒（不使用态 → 正常态）
        dockY_ = y_;                 // 记住展开前高度，收起回原位
        fitRing();
        tx_ = menuX_;
        ty_ = menuY_;
    } else {
        tx_ = dockX(side_, g.ballR);
        ty_ = dockY_;
    }
    lastActive_ = time_;
}

// 不使用态 → 换出：照搬窗口收拢球的唤醒语义（WindowManager::onMouseReleased
// 「点击半隐藏球」分支）——立即恢复不透明、球夹回屏内完整可见、重置闲置计时。
// 本次点击到此为止，不进入按下/展开状态机：先换出、再点一下才展开（两段式），
// 避免球还贴在屏沿时就被环形菜单的让位逻辑一把拽到屏幕中间。
void OrbMenuSystem::wakeUp() {
    if (!dormant_) { lastActive_ = time_; return; }
    dormant_ = false;
    const Geom g = geom();
    ballAlpha_ = 1.0f;               // 立即恢复：待机是待机，唤醒要一眼看见球回来了
    x_  = edgeX(g.ballR);            // 球沿与屏沿齐平（完整可见，不再半隐藏）
    tx_ = x_;
    ty_ = y_;
    down_ = false;                   // 本次按下不进入拖拽/点击判定
    dragging_ = false;
    itemDown_ = -1;
    lastActive_ = time_;             // 闲置计时清零，不会刚换出又立刻睡回去
}

void OrbMenuSystem::settle() {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const Geom g = geom();
    const float W = (float)g_uiCtx.winW;

    clampToBounds(x_, y_);
    ty_ = y_;
    if (C.snap) {
        side_ = (x_ < W * 0.5f) ? -1 : 1;   // 就近贴边
        tx_ = dockX(side_, g.ballR);
    } else {
        tx_ = x_;
    }
    lastActive_ = time_;
}

void OrbMenuSystem::activate(int index) {
    if (index < 0 || index >= ORB_MENU_ITEM_COUNT) return;

    // 非当前项：只切换选中，光钮沿盘沿滑过去（网页「点一次切换、再点执行」）
    if (index != active_) {
        active_ = index;
        angFrom_ = angCur_;
        const float to = angleOf(index);
        // 走最近的弧：把角度差折到 (-180, 180]
        const float d = std::fmod(to - angFrom_ + 540.0f, 360.0f) - 180.0f;
        angTo_ = angFrom_ + d;
        switchAt_ = time_;
        char buf[128];
        std::snprintf(buf, sizeof(buf), u8"已切换到：%s", ORB_MENU_ITEMS[index].label);
        showToast(buf);
        return;
    }

    // 当前项：执行。target 配了窗口名 → 走待打开队列（帧末统一创建）；
    // 未配 → 只提示（外部功能未接入时的安全默认，不改系统代码即可接功能）
    const OrbMenuItemDef& it = ORB_MENU_ITEMS[index];
    char buf[128];
    if (it.target && it.target[0]) {
        const int ci = FindWindowConfigIndex(it.target);
        if (ci >= 0) g_layerStack.pendingOpen(ci);
        std::snprintf(buf, sizeof(buf), u8"已打开：%s", it.label);
    } else {
        std::snprintf(buf, sizeof(buf), u8"已触发：%s", it.label);
    }
    showToast(buf);
    setOpen(false);
}

void OrbMenuSystem::showToast(const char* text) {
    toast_ = text ? text : "";
    toastAt_ = time_;
}

bool OrbMenuSystem::handleInput(Input& in) {
    consumed_ = false;
    mouse_ = in.mouse();
    if (!placed_) placeFirstTime();

    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Vec2 m = in.mouse();
    const bool pressed  = in.mousePressed(0);
    const bool released = in.mouseReleased(0);
    const bool held     = in.mouseDown(0);

    // ---- 按下 ----
    if (pressed) {
        if (hitBall(m)) {
            // 不使用态（贴边半隐藏）：本次点击只负责「换出」——恢复完整可见并
            // 贴回屏内，不直接展开。与窗口球一致：先唤醒，再点一次才执行动作。
            if (dormant_) {
                wakeUp();
                consumed_ = true;
                return true;
            }
            // 球：进入按下态（点击=展开/收起，拖动=移动）
            down_ = true;
            itemDown_ = -1;
            dragging_ = false;
            downPos_ = m;
            downTime_ = time_;
            lastActive_ = time_;
            if (coachOffAt_ < 0.0f) coachOffAt_ = time_;   // 首次按下即隐藏引导
            consumed_ = true;
        } else if (open_) {
            // 展开态：命中图标 = 待松开判定；点盘面 = 收起；点盘外 = 收起但透传。
            // 关键：盘外不再吞点击——悬浮层不是模态弹窗，底下的 UI 必须一次点中
            // （旧版这里无条件 consumed_=true + 全屏遮罩，导致整屏都点不动）。
            const int it = hitItem(m);
            if (it >= 0) {
                itemDown_ = it;
                down_ = false;
                downPos_ = m;
                downTime_ = time_;
                consumed_ = true;
            } else if (hitPlate(m)) {
                setOpen(false);          // 盘面是 orb 自己的范围，收起并消费
                consumed_ = true;
            } else {
                setOpen(false);          // 菜单外：只收起，点击留给窗口层继续派发
                consumed_ = false;
            }
            lastActive_ = time_;
        }
    }

    // ---- 拖动推进 ----
    if (down_ && held) {
        const float dx = m.x - downPos_.x, dy = m.y - downPos_.y;
        if (!dragging_ && std::sqrt(dx * dx + dy * dy) > C.dragThreshold * s) {
            dragging_ = true;
            if (open_) setOpen(false);   // 拖动即收起（与网页一致）
        }
        if (dragging_) {
            float nx = m.x, ny = m.y;
            clampToBounds(nx, ny);
            tx_ = nx;
            ty_ = ny;
            lastActive_ = time_;
        }
        consumed_ = true;
    }

    // ---- 释放 ----
    if (released) {
        if (down_) {
            const bool wasDragging = dragging_;
            const float dtMs = (time_ - downTime_) * 1000.0f;
            const float dx = m.x - downPos_.x, dy = m.y - downPos_.y;
            const float dist = std::sqrt(dx * dx + dy * dy);
            down_ = false;
            dragging_ = false;
            if (wasDragging) {
                settle();                                   // 松手吸附
            } else if (dtMs < C.clickMaxMs && dist < C.dragThreshold * s) {
                setOpen(!open_);                            // 轻点：展开/收起
            }
            consumed_ = true;
        } else if (itemDown_ >= 0) {
            const int it = hitItem(m);
            const int pressedItem = itemDown_;
            itemDown_ = -1;
            if (it >= 0 && it == pressedItem) activate(it);
            consumed_ = true;
        }
    }

    // 注：Esc 收起由键路由系统（KeyRouter）统一处理（AppWindow::buildKeyBindings
    // ④ 号绑定：悬浮球展开时优先 close()），此处不再散写 keyPressed，避免违反
    // 「热键必须进统一注册表」铁律。
    return consumed_;
}

// ============================================================
// 动画推进
// ============================================================
float OrbMenuSystem::easeOutCubic(float t) const {
    const float u = 1.0f - clampf(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

float OrbMenuSystem::easeOutBack(float t) const {
    const float k = ORB_MENU_CONFIG.backOvershoot;
    const float u = clampf(t, 0.0f, 1.0f) - 1.0f;
    return 1.0f + (k + 1.0f) * u * u * u + k * u * u;
}

void OrbMenuSystem::update(float dt) {
    if (!(dt > 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;          // 双保险（宿主已钳制，防断点跳变）
    time_ += dt;
    if (!placed_) placeFirstTime();

    // 画布尺寸变化（缩放/改分辨率）自动跟随：位置按比例映射并重新贴边。
    // 自包含实现——宿主不必记得调用 rescale（少一处接线 = 少一处漏接线）。
    if (lastW_ > 0 && (lastW_ != g_uiCtx.winW || lastH_ != g_uiCtx.winH))
        rescale(lastW_, lastH_, g_uiCtx.winW, g_uiCtx.winH);
    lastW_ = g_uiCtx.winW;
    lastH_ = g_uiCtx.winH;

    // 验证入口的延后展开：此处 placeFirstTime/rescale 已完成，画布尺寸可信
    if (wantOpen_) {
        wantOpen_ = false;
        if (!open_) setOpen(true);
    }

    const OrbMenuConfig& C = ORB_MENU_CONFIG;

    // ---- 1. 展开量（线性推进；各视觉量在派生处各自缓动）----
    const float step = (C.expandTotalMs > 0.0f) ? (dt * 1000.0f / C.expandTotalMs) : 1.0f;
    const float target = open_ ? 1.0f : 0.0f;
    openAmt_ = clampf(openAmt_ + clampf(target - openAmt_, -step, step), 0.0f, 1.0f);

    // ---- 2. 弹簧（k/damp 随状态切换；真实 dt → 帧率无关）----
    const float k = dragging_ ? C.dragK : (open_ ? C.ringK : C.springK);
    const float d = dragging_ ? C.dragDamp : (open_ ? C.ringDamp : C.springDamp);
    vx_ += (tx_ - x_) * k * dt;
    vy_ += (ty_ - y_) * k * dt;
    const float decay = std::exp(-d * dt);
    vx_ *= decay;
    vy_ *= decay;
    x_ += vx_ * dt;
    y_ += vy_ * dt;

    // ---- 3. 光钮沿盘沿滑动（easeOutBack + 途中鼓包）----
    if (switchAt_ >= 0.0f) {
        const float t = (C.switchDurMs > 0.0f)
                      ? ((time_ - switchAt_) * 1000.0f / C.switchDurMs)
                      : 1.0f;
        if (t >= 1.0f) {
            angCur_ = angTo_;
            bump_ = 1.0f;
            switchAt_ = -1.0f;
        } else {
            const float p = clampf(t, 0.0f, 1.0f);
            angCur_ = angFrom_ + (angTo_ - angFrom_) * easeOutBack(p);
            bump_ = 1.0f + C.bumpAmount * std::sin(kPi * p);
        }
    }

    // ---- 4. 不使用态（对齐 LayerStack 窗口收拢球 hidden 语义）----
    // 语义三件套，缺一即「不靠边 / 透明度乱 / 层级脏」：
    //   ① 位置：球心推到屏沿（只露一半），不再是留 edgeGap 浮在版面里；
    //   ② 透明度：全球统一 C.dormantOpacity 一个值（渲染侧同步停高光/描边/脉冲）；
    //   ③ 唤醒：任何按下立即回位——睡眠只是待机表现，不是禁用。
    // 只在状态翻转那一帧改目标位，其余帧交给弹簧，避免覆盖拖拽/settle 目标。
    const bool idle = !open_ && !down_ && !dragging_ &&
                      ((time_ - lastActive_) * 1000.0f > C.dormantDelayMs);
    if (idle != dormant_) {
        dormant_ = idle;
        // 入睡即收起引导气泡（标记已关闭），否则睡醒后气泡会二次冒出闪一下
        if (idle && coachOffAt_ < 0.0f) coachOffAt_ = time_;
        tx_ = idle ? dormantDockX(geom().ballR) : dockX(side_, geom().ballR);
        // ty_ 不动：贴边只改横向，保留用户拖出来的高度
    }
    const float targetAlpha = idle ? C.dormantOpacity : 1.0f;
    ballAlpha_ += (targetAlpha - ballAlpha_) * clampf(dt * C.sleepLerp, 0.0f, 1.0f);
}

// ---- 展开时间轴派生量（全部 0..1 或像素，供绘制使用）----
// expandMs() 已在头文件内联（只读两个成员，无需出栈）
float OrbMenuSystem::plateAlpha() const {
    const float t = ORB_MENU_CONFIG.plateFadeMs > 0.0f
                  ? expandMs() / ORB_MENU_CONFIG.plateFadeMs : 1.0f;
    return clampf(t, 0.0f, 1.0f);
}

float OrbMenuSystem::plateScale() const {
    const float C = ORB_MENU_CONFIG.plateScaleMs;
    const float t = clampf(C > 0.0f ? expandMs() / C : 1.0f, 0.0f, 1.0f);
    const float from = ORB_MENU_CONFIG.plateScaleFrom;
    return from + (1.0f - from) * easeOutBack(t);
}

float OrbMenuSystem::ballScale() const {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float t = clampf(C.ballScaleMs > 0.0f ? expandMs() / C.ballScaleMs : 1.0f, 0.0f, 1.0f);

    // 展开倍率上限：球不得顶到图标圈。小屏盘小、图标圈窄时自动收小，
    // 不必为小屏再维护一套 ballOpenScale（派生 > 并列配置）。
    const Geom g = geom();
    float openScale = C.ballOpenScale;
    const float maxR = g.slotR - g.slotSize * 0.5f - C.ballRingGap * scale();
    if (maxR > 0.0f) openScale = clampf(maxR / g.ballR, 1.0f, openScale);

    float bs = 1.0f + (openScale - 1.0f) * easeOutCubic(t);
    if (down_ && !dragging_ && !open_) bs *= C.ballPressScale;  // 按下回缩
    return bs;
}

float OrbMenuSystem::itemProgress(int index) const {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float start = C.itemDelayMs + C.itemStepMs * (float)index;
    const float t = C.itemDurMs > 0.0f ? (expandMs() - start) / C.itemDurMs : 1.0f;
    return clampf(t, 0.0f, 1.0f);
}

// ============================================================
// 绘制
// ============================================================
void OrbMenuSystem::render(RenderDevice* dev) {
    if (!dev) return;
    if (!placed_) placeFirstTime();
    // 悬浮窗同款 AA：显式套用全局悬浮窗开关（floatWinAA），与 LayerStack::renderBalls
    // 一致。orb 是独立 overlay、不走 LayerStack，故此处补齐，避免脱离悬浮窗 AA 体系。
    dev->setAAEnabled(g_uiCtx.sdfAA && g_uiCtx.floatWinAA);
    // 层序即语义：盘 → 图标 → 光钮 → 球 → 引导 → toast
    // （没有全屏遮罩：悬浮层不压暗页面，也不阻断底层 UI 交互）
    renderPlate(dev);
    renderItems(dev);
    renderPuck(dev);
    renderBall(dev);
    renderCoach(dev);
    renderToast(dev);
    dev->setAAEnabled(g_uiCtx.sdfAA);   // 恢复全局，不泄漏到后续绘制
}

void OrbMenuSystem::renderPlate(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float pa = plateAlpha();
    if (pa <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const float ps = plateScale();
    const float R  = g.plateR * ps;

    // 洞：跟着光钮角度走，随盘一起缩放（网页 --hx/--hy/--hr 同构）
    const float ang = deg2rad(angCur_);
    const float hx = x_ + std::cos(ang) * g.primR * ps;
    const float hy = y_ + std::sin(ang) * g.primR * ps;
    const float hr = g.holeR * ps;

    fillRadialDiscWithHole(dev, x_, y_, R, hx, hy, hr,
                           withA(pal.plateRim, C.plateEdgeAlpha * pa));
}

void OrbMenuSystem::renderItems(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float pa = plateAlpha();
    if (pa <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const int hovered = hitItem(mouse_);

    for (int i = 0; i < ORB_MENU_ITEM_COUNT; i++) {
        const float pr = itemProgress(i);
        if (pr <= 0.001f) continue;
        const float ang = deg2rad(angleOf(i));
        const float ix = x_ + std::cos(ang) * g.slotR;
        const float iy = y_ + std::sin(ang) * g.slotR;
        const float sc = 0.5f + 0.5f * easeOutBack(pr);
        const float alpha = pr * pa;

        // hover 底：非选中项才画（选中项由光钮承载）
        if (i != active_ && hovered == i) {
            fillCircle(dev, ix, iy, g.slotSize * C.itemHoverScale,
                       withA(pal.hover, C.itemHoverAlpha * alpha));
        }
        if (i == active_) continue;

        // 白色图标 × 主题色染色：白色才能得到纯色结果（ImageSystem tint 乘算）
        const ImageTex& tex = g_images.load(dev, ORB_MENU_ITEMS[i].icon,
                                            (int)(g.iconSize * 2.0f));
        const float s2 = g.iconSize * sc;
        g_images.draw(dev, tex,
                      Rect(ix - s2 * 0.5f, iy - s2 * 0.5f, s2, s2),
                      alpha, withA(pal.glyph, 1.0f));
    }
}

void OrbMenuSystem::renderPuck(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float pa = plateAlpha();
    if (pa <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const float ang = deg2rad(angCur_);
    const float px = x_ + std::cos(ang) * g.primR;
    const float py = y_ + std::sin(ang) * g.primR;

    const float pop = clampf(C.puckPopMs > 0.0f ? expandMs() / C.puckPopMs : 1.0f, 0.0f, 1.0f);
    const float grow = C.puckScaleFrom + (1.0f - C.puckScaleFrom) * easeOutBack(pop);
    const float r = g.puckR * bump_ * grow;
    const float a = pa;

    // 本体：单一主题色实心（选中项要一眼可辨的纯色块，不做任何渐变）
    fillCircle(dev, px, py, r, withA(pal.puck, a));

    // 呼吸：叠一层白光模拟 brightness 1→1.1。这是「提亮」而非取色，
    // 故用中性白 + 低强度，任何主题的 accent 都只是亮一点、不偏色。
    if (C.breatheGain > 0.0f && C.breathePeriodMs > 0.0f) {
        const float phase = std::fmod(time_ * 1000.0f, C.breathePeriodMs) / C.breathePeriodMs;
        const float breathe = 0.5f + 0.5f * std::sin(phase * kTwoPi);
        fillCircle(dev, px, py, r, Color(1.0f, 1.0f, 1.0f, C.breatheGain * breathe * a));
    }

    // 选中图标（调色板已按 accent 亮度自动挑好对比侧）
    const ImageTex& tex = g_images.load(dev, ORB_MENU_ITEMS[active_].icon,
                                        (int)(g.iconSize * 2.0f));
    const float s2 = g.iconSize * grow;
    g_images.draw(dev, tex,
                  Rect(px - s2 * 0.5f, py - s2 * 0.5f, s2, s2),
                  a, withA(pal.puckGlyph, 1.0f));
}

void OrbMenuSystem::renderBall(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const int style = effectiveStyle();
    const float oa = openAmt_;
    const float bs = ballScale();
    const float br = g.ballR * bs;
    const float a = ballAlpha_;
    const float s = scale();
    // 不使用态：只保留「球体 + 三横线」两个元素、共用同一个 alpha（C.dormantOpacity）。
    // 高光/描边/脉冲环都是「吸引注意」的强调件，待机时留着会各自衰减成不同灰度，
    // 叠加后看着就是一团透明度不一致的脏球——正是要收掉的东西。
    const bool sleeping = dormant_ && oa <= 0.001f;

    // ---- 球体表面：墨色（展开时收敛成实心，网页 .fab.open 的 #24222f 同语义）----
    if (style == tpl::orb::I_DEFAULT) {
        if (sleeping) {
            // 待机态：纯墨色单色。半透明叠渐变会一块深一块浅，看着最脏的一处，
            // 统一成一个色（与三横线同一个 alpha）才干净。
            fillCircle(dev, x_, y_, br, withA(pal.ink, a));
        } else {
            fillRadialGradientCircle(dev, x_, y_, br,
                                     withA(mix(pal.inkLit, pal.ink, oa), a),
                                     withA(pal.ink, a));
        }

        // 左上偏心高光：折叠态的体积感来源，展开/待机时淡出
        if (oa < 0.999f && !sleeping) {
            const float hx = x_ + br * C.highlightDx;
            const float hy = y_ + br * C.highlightDy;
            fillRadialGradientCircle(dev, hx, hy, br * C.highlightScale,
                                     withA(pal.inkLit, C.highlightAlpha * (1.0f - oa) * a),
                                     Color(pal.inkLit.r, pal.inkLit.g, pal.inkLit.b, 0.0f));
        }
    }

    // ---- 描边（折叠态 accent 细边 = 网页那圈青光；展开/待机淡出）----
    if (oa < 0.999f && C.ballBorderAlpha > 0.0f && !sleeping) {
        drawCircle(dev, x_, y_, br - 0.5f * s, C.ballBorderPx * s * bs,
                   withA(pal.ballRim, C.ballBorderAlpha * (1.0f - oa) * a));
    }

    // ---- 展开态内环（网页 .halo：34px 圆环随球放大；压在墨球上才看得见）----
    if (oa > 0.001f) {
        drawCircle(dev, x_, y_, br * C.haloScale, C.ballBorderPx * C.haloThick * s * bs,
                   withA(pal.ballRing, C.haloAlpha * oa * a));
    }

    // ---- 脉冲环（仅正常折叠态；待机/展开都停，待机更不该有动效抢视线）----
    if (oa <= 0.001f && !sleeping && C.pulsePeriodMs > 0.0f) {
        const float t = std::fmod(time_ * 1000.0f, C.pulsePeriodMs) / C.pulsePeriodMs;
        const float q = clampf(C.pulseDoneRatio > 0.0f ? t / C.pulseDoneRatio : 1.0f, 0.0f, 1.0f);
        const float rr = br * (C.pulseStart + (C.pulseExpand - C.pulseStart) * q);
        drawCircle(dev, x_, y_, rr, C.ballBorderPx * s,
                   withA(pal.pulse, C.pulseAlpha * (1.0f - q) * ballAlpha_));
    }

    // ---- 三横线 → ×（同一组线：中间淡出、上下绕心旋转）----
    const float e = easeOutCubic(clampf(C.ballScaleMs > 0.0f ? expandMs() / C.ballScaleMs : 1.0f,
                                        0.0f, 1.0f));
    const float len   = C.lineLen * s * bs;
    const float thick = C.lineThick * s * bs;
    for (int i = 0; i < 3; i++) {
        // i=0 上横线（展开转 +45°）；i=1 中横线（展开淡出）；i=2 下横线（展开转 -45°）
        const float dir    = (i == 0) ?  1.0f : ((i == 2) ? -1.0f : 0.0f);
        const float angRad = deg2rad(dir * 45.0f * e);
        const float baseY  = (i == 0) ? -C.lineSpread : ((i == 2) ? C.lineSpread : 0.0f);
        const float offY   = baseY * s * bs * (1.0f - e);
        const float aa     = (i == 1) ? (1.0f - e) : 1.0f;
        if (aa <= 0.001f) continue;
        const float dx = std::cos(angRad) * len * 0.5f;
        const float dy = std::sin(angRad) * len * 0.5f;
        // 待机态与球体共用同一个 alpha（不再叠 lineAlpha 折减），整球只此一个值
        const float lineA = sleeping ? a : (C.lineAlpha * a);
        drawLine(dev, x_ - dx, y_ + offY - dy, x_ + dx, y_ + offY + dy, thick,
                 withA(pal.onInk, lineA * aa));
    }
}

void OrbMenuSystem::renderCoach(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    if (openAmt_ > 0.001f) return;                     // 展开后不再显示
    // 待机态不画引导气泡：球已半透明贴边，气泡仍是全亮墨块 → 层级看着最乱的一处
    if (dormant_) return;
    if (!g_uiCtx.smallFont || !g_uiCtx.smallFont->isReady()) return;

    // 可见性：未交互时从出现起停留 coachHoldMs（末尾淡出）；交互按下后立刻淡出
    float a = 1.0f;
    if (coachOffAt_ >= 0.0f) {
        const float el = (time_ - coachOffAt_) * 1000.0f;
        a = 1.0f - clampf(C.coachFadeMs > 0.0f ? el / C.coachFadeMs : 1.0f, 0.0f, 1.0f);
    } else {
        const float el = (time_ - bornAt_) * 1000.0f;
        if (el > C.coachHoldMs) return;                         // 超时自动消失
        const float remain = C.coachHoldMs - el;
        if (C.coachFadeMs > 0.0f && remain < C.coachFadeMs)
            a = clampf(remain / C.coachFadeMs, 0.0f, 1.0f);     // 最后一段淡出
    }
    if (a <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const float s = scale();
    const Geom g = geom();
    const float w = C.coachW * s;
    const float h = C.coachH * s;
    const float gap = C.coachGap * s;
    const float bx = (side_ > 0) ? (x_ - g.ballR - gap - w) : (x_ + g.ballR + gap);
    const float by = y_ - h * 0.5f;
    const float rad = C.bubbleRadius * s * g_uiCtx.radiusScale();

    drawRoundedRect(dev, Rect(bx, by, w, h),
                    withA(pal.ink, C.inkPanelAlpha * a), rad);
    drawRoundedBorder(dev, Rect(bx, by, w, h),
                      withA(pal.stroke, 0.30f * a), C.bubbleBorderPx * s, rad);
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, u8"拖动我 · 轻点展开",
                         Rect(bx, by, w, h), withA(pal.onInk, 0.92f * a), C.coachFontPx, 1);
}

void OrbMenuSystem::renderToast(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    if (toastAt_ < 0.0f || toast_.empty()) return;
    if (!g_uiCtx.smallFont || !g_uiCtx.smallFont->isReady()) return;

    const float el = (time_ - toastAt_) * 1000.0f;
    if (el > C.toastHoldMs + C.toastFadeMs) { toastAt_ = -1.0f; return; }
    float a = 1.0f;
    if (el > C.toastHoldMs && C.toastFadeMs > 0.0f)
        a = 1.0f - clampf((el - C.toastHoldMs) / C.toastFadeMs, 0.0f, 1.0f);

    const OrbPalette pal = makeOrbPalette(currentColors());
    const float s = scale();
    const float w = C.toastW * s;
    const float h = C.toastH * s;
    const float bx = ((float)g_uiCtx.winW - w) * 0.5f;
    const float by = (float)g_uiCtx.winH - C.toastBottomGap * s - h;
    const float rad = h * 0.5f;                        // 胶囊

    drawRoundedRect(dev, Rect(bx, by, w, h),
                    withA(pal.ink, C.inkPanelAlpha * a), rad);
    drawRoundedBorder(dev, Rect(bx, by, w, h),
                      withA(pal.stroke, 0.30f * a), C.bubbleBorderPx * s, rad);
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, toast_.c_str(),
                         Rect(bx, by, w, h), withA(pal.onInk, a), C.toastFontPx, 1);
}

// ============================================================
// 主窗尺寸/缩放变化跟随
// ============================================================
void OrbMenuSystem::rescale(int oldW, int oldH, int newW, int newH) {
    if (!placed_) { placeFirstTime(); return; }
    if (oldW <= 0 || oldH <= 0 || newW <= 0 || newH <= 0) return;

    // 位置按新旧尺寸比例映射（与其他窗口 rescanle 同一语义）
    x_ *= (float)newW / (float)oldW;
    y_ *= (float)newH / (float)oldH;
    vx_ = 0.0f;
    vy_ = 0.0f;

    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const Geom g = geom();
    const float s = scale();
    // 待机态球心本就允许越过屏沿（只露一半），不能拉回常驻活动区；
    // 其余状态照旧夹在安全区内。
    x_ = dormant_ ? dormantDockX(g.ballR)
                  : clampf(x_, C.edgeGap * s + g.ballR,
                           (float)newW - C.edgeGap * s - g.ballR);
    y_ = clampf(y_, C.safeTop * s + g.ballR,
                (float)newH - C.safeBottom * s - g.ballR);

    if (open_) {
        fitRing();
        tx_ = menuX_;
        ty_ = menuY_;
    } else {
        tx_ = dormant_ ? dormantDockX(g.ballR) : dockX(side_, g.ballR);
        ty_ = y_;
    }
    dockY_ = y_;
}

} // namespace ui
