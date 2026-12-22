// AI生成
// ============================================================
// 环形菜单悬浮球实现（设计口径 / 对外接口见 OrbMenuSystem.h）
//
// 目录：
//   1. 小工具 + 调色板     —— 颜色混合 / 缓动曲线 / 主题 → 调色板一次派生
//   2. 几何与布局           —— geom / 摆位 / 让位 / 重排
//   3. 命中                 —— 球 / 盘面+光钮 / 图标项
//   4. 交互动作             —— setOpen / wakeUp / settle / activate / toast
//   5. 输入状态机           —— handleInput
//   6. 动画推进             —— update：展开量、弹簧、光钮滑动、睡眠、重排自检
//   7. 绘制                 —— 盘 → 图标 → 光钮 → 球 → 引导 → toast
//   8. 画布变化重排         —— rescale
//
// 所有时间量都来自 update(dt) 的真实秒；不出现帧计数、不假设 60fps。
// 所有设计数值都来自 ORB_MENU_CONFIG；不出现魔法像素/魔法毫秒。
// ============================================================
#include "OrbMenuSystem.h"
#include "UiContext.h"
#include "WinControls.h"
#include "StyleTpl.h"
#include "LayerStack.h"      // g_layerStack.pendingOpen / FindWindowConfigIndex 配套
#include "../../core/Log.h"
#include "../Element.h"     // fillRadialDiscWithHole / fillCircle / drawCircle / drawLine ...
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace ui {

namespace {

constexpr float orbPi    = 3.14159265358979f;
constexpr float orbTwoPi = 6.28318530717959f;

// 覆盖 alpha（保留原 rgb）
inline Color withA(const Color& c, float a) { return Color(c.r, c.g, c.b, a); }

// 线性插值（含 alpha）
inline Color mix(const Color& a, const Color& b, float t) {
    return Color(a.r + (b.r - a.r) * t,
                 a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t,
                 a.a + (b.a - a.a) * t);
}

inline float deg2rad(float d) { return d * orbPi / 180.0f; }

// ---- 亮度 / 对比：主题适配的唯一判据 ----
// 主题只保证「正文色 vs 页面色」「按钮字 vs 按钮底」这两对可读；
// 悬浮球用到的其它配对（图标 vs 盘面、光钮图标 vs 光钮底）在这里现算。
inline float lum(const Color& c) {
    return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
}

// 取与底色亮度差更大的候选色（亮/暗主题各自动落到正确的一侧）
inline Color pickContrast(const Color& bg, const Color& a, const Color& b) {
    return (std::fabs(lum(a) - lum(bg)) >= std::fabs(lum(b) - lum(bg))) ? a : b;
}

// ============================================================
// 调色板（渲染唯一颜色源；颜色全部从当前主题语义色派生，不写死色值）
//
// 为什么不再是「cardBg1 + text」那套：
//   · cardBg1 在默认亮主题是 #E0E0E0 —— 拿它当盘面，白盘直接变灰盘；
//   · 拿 text 当球体再混 20% 页面色当受光面 —— 亮主题下球体成了 #5a5a5a
//     灰球（用户口径是「黑色圆 + 三横线」）。
// 现在：盘面走系统卡片面单源 surfaceCard（亮主题纯白 / 暗主题深灰面），
//   图标按盘面亮度挑对比侧；球体/气泡统一墨黑（主题底端色压 92%），
//   亮暗主题都不反转；暗主题靠 accent 描边 / 脉冲环与页面区分。
// ============================================================
struct OrbPalette {
    Color plate;      // 盘面（surfaceCard）
    Color plateRim;   // 盘沿描边
    Color glyph;      // 盘上图标（与盘面对比）
    Color hover;      // 图标 hover 底
    Color puck;       // 光钮底（accent）
    Color puckRim;    // 光钮边缘（accent2）
    Color puckGlyph;  // 光钮图标（与 accent 对比）
    Color ink;        // 墨黑：球体 / 气泡底
    Color onInk;      // 墨上前景：三横线 / × / 内环 / 气泡字
    Color gloss;      // 球顶微光（白）
    Color accent;     // 折叠态描边 / 脉冲环 / 气泡描边
};

inline OrbPalette makeOrbPalette(const ThemeColors& t) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    OrbPalette pal{};

    // 盘面：系统卡片面单源（亮主题 = 纯白，暗主题 = 浮起一档的深面）；
    // 盘沿向正文色靠一点，亮主题白盘在浅页上也能看出轮廓。
    pal.plate    = surfaceCard(t);
    pal.plateRim = mix(pal.plate, t.text, C.plateRimMix);

    // 图标 / hover：按盘面亮度挑对比强的一侧（text ↔ bg1 是主题保证可读的一对）
    pal.glyph = pickContrast(pal.plate, t.text, t.bg1);
    pal.hover = pal.glyph;

    // 光钮：accent 实心 + accent2 边缘；图标挑与 accent 对比强的一侧
    pal.puck      = t.accent;
    pal.puckRim   = t.accent2;
    pal.puckGlyph = pickContrast(t.accent, t.btnText, t.bg1);

    // 墨黑：口径「黑色圆 + 三横线」，不随明暗主题反转。
    // 取主题页面底向黑压 92%（亮主题近白 → 墨黑；暗主题本就近黑 → 仍墨黑）。
    pal.ink    = mix(t.bg1, uiShadowColor(1.0f), 0.92f);
    pal.onInk  = uiInverseColor(1.0f);
    pal.gloss  = uiInverseColor(1.0f);
    pal.accent = t.accent;
    return pal;
}

} // namespace

// ============================================================
// 2. 基础取值 / 几何与布局
// ============================================================
float OrbMenuSystem::scale() const {
    return g_uiCtx.scale > 0.0f ? g_uiCtx.scale : 1.0f;
}

int OrbMenuSystem::effectiveStyle() const {
    // 0 = 系统跟随 → 落到系统默认；内部渲染值 = 游戏ID - 1
    return tpl::internalOf(g_uiCtx.orbStyle, tpl::orb::I_DEFAULT);
}

float OrbMenuSystem::topInset() const {
    return (ORB_MENU_CONFIG.safeTop + g_uiCtx.safeT) * scale();
}

float OrbMenuSystem::bottomInset() const {
    return (ORB_MENU_CONFIG.safeBottom + g_uiCtx.safeB) * scale();
}

float OrbMenuSystem::leftInset() const {
    return g_uiCtx.safeL * scale();
}

float OrbMenuSystem::rightInset() const {
    return g_uiCtx.safeR * scale();
}

OrbMenuSystem::Geom OrbMenuSystem::geom() const {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    // 小屏判定按「逻辑宽」比较（winW 是逻辑画布尺寸）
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

Vec2 OrbMenuSystem::polar(float radius, float angleDeg) const {
    const float a = deg2rad(angleDeg);
    return Vec2(x_ + std::cos(a) * radius, y_ + std::sin(a) * radius);
}

Vec2 OrbMenuSystem::puckPos() const {
    return polar(geom().primR, angCur_);
}

void OrbMenuSystem::placeFirstTime() {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const Geom g = geom();
    const float H = (float)g_uiCtx.winH;

    const float lo = topInset() + g.ballR;
    float hi = H - bottomInset() - g.ballR;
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
    return (side > 0) ? (W - rightInset() - gap - r) : (leftInset() + gap + r);
}

// 完整贴边位：球沿与屏沿齐平（不留 edgeGap）——半隐藏球唤醒后停这里
float OrbMenuSystem::edgeX(float r) const {
    const float W = (float)g_uiCtx.winW;
    return (side_ > 0) ? (W - rightInset() - r) : (leftInset() + r);
}

// 不使用态贴边：球心逼近屏沿（inset=0 时正好落在屏沿 → 屏内只露半个球）。
// 只动横向：用户拖出来的纵向高度保留，睡醒后仍在同一高度。
float OrbMenuSystem::dormantDockX(float r) const {
    const float inset = ORB_MENU_CONFIG.dormantDockInset * r;
    const float W = (float)g_uiCtx.winW;
    return (side_ > 0) ? (W - rightInset() - inset) : (leftInset() + inset);
}

void OrbMenuSystem::clampToBounds(float& px, float& py) const {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Geom g = geom();
    const float W = (float)g_uiCtx.winW;
    const float H = (float)g_uiCtx.winH;

    const float minX = leftInset() + C.edgeGap * s + g.ballR;
    const float maxX = W - rightInset() - C.edgeGap * s - g.ballR;
    const float minY = topInset() + g.ballR;
    const float maxY = H - bottomInset() - g.ballR;

    px = clampf(px, minX, maxX > minX ? maxX : minX);
    py = clampf(py, minY, maxY > minY ? maxY : minY);
}

void OrbMenuSystem::fitRing() {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Geom g = geom();
    const float W = (float)g_uiCtx.winW;
    const float H = (float)g_uiCtx.winH;

    // 环形区所需半径：光钮外沿 + 余量
    const float need = g.primR + g.puckR + C.ringPad * s;

    const float loX = leftInset() + need, hiX = W - rightInset() - need;
    menuX_ = (hiX > loX) ? clampf(x_, loX, hiX) : (leftInset() + W - rightInset()) * 0.5f;

    const float loY = topInset() + need;
    const float hiY = H - bottomInset() - need;
    menuY_ = (hiY > loY) ? clampf(y_, loY, hiY)
                         : (topInset() + H - bottomInset()) * 0.5f;
}

// ============================================================
// 3. 命中
// ============================================================
bool OrbMenuSystem::hitBall(const Vec2& m) const {
    const Geom g = geom();
    const float r = g.ballR * ballScale();   // 展开时球放大，命中范围同步
    const float dx = m.x - x_, dy = m.y - y_;
    return dx * dx + dy * dy <= r * r;
}

bool OrbMenuSystem::hitMenuArea(const Vec2& m) const {
    // 展开态「菜单自身」的范围：盘面（随出现缩放）+ 光钮圆（光钮中心在盘沿外
    // 1.5px、半径又大于盘沿，必须把光钮圆并进来，否则点光钮外半圈会被当成菜单外）。
    const Geom g = geom();
    const float r = g.plateR * plateScale();
    const float dx = m.x - x_, dy = m.y - y_;
    if (dx * dx + dy * dy <= r * r) return true;
    const Vec2 p = puckPos();
    const float px = m.x - p.x, py = m.y - p.y;
    return px * px + py * py <= g.puckR * g.puckR;
}

int OrbMenuSystem::hitItem(const Vec2& m) const {
    if (openAmt_ < 0.5f) return -1;          // 动画过半才开始可点，避免误触
    const Geom g = geom();
    for (int i = 0; i < ORB_MENU_ITEM_COUNT; ++i) {
        Vec2 c;
        float rr;
        if (i == active_) {
            // 当前项的图标画在盘沿光钮上（槽位不重复画）→ 它的命中区 = 光钮圆。
            // 旧实现按槽位圆判 → 点光钮（外半圈还落在盘外）被当成「点菜单外」直接收起。
            c = puckPos();
            rr = g.puckR;
        } else {
            c = polar(g.slotR, angleOf(i));
            rr = g.slotSize * 0.5f;
        }
        const float dx = m.x - c.x, dy = m.y - c.y;
        if (dx * dx + dy * dy <= rr * rr) return i;
    }
    return -1;
}

// ============================================================
// 4. 交互动作
// ============================================================
void OrbMenuSystem::setOpen(bool v) {
    if (open_ == v) return;
    open_ = v;
    const Geom g = geom();
    if (v) {
        dormant_ = false;            // 展开即唤醒
        dockY_ = y_;                 // 记住展开前高度，收起回原位
        fitRing();
        tx_ = menuX_;
        ty_ = menuY_;
    } else {
        tx_ = dockX(side_, g.ballR);
        ty_ = dockY_;
    }
    lastActive_ = time_;
    UI_LOG_INFO("[orb] %s", v ? "expand" : "collapse");
}

// 不使用态 → 换出：立即恢复不透明、球夹回屏内完整可见、重置闲置计时。
// 本次点击到此为止（先换出，再点一下才展开）——避免球还贴在屏沿时被让位逻辑拽走。
void OrbMenuSystem::wakeUp() {
    if (!dormant_) { lastActive_ = time_; return; }
    dormant_ = false;
    const Geom g = geom();
    ballAlpha_ = 1.0f;
    x_  = edgeX(g.ballR);
    tx_ = x_;
    ty_ = y_;
    down_ = false;                   // 本次按下不进入拖拽/点击判定
    dragging_ = false;
    itemDown_ = -1;
    lastActive_ = time_;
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
    const OrbMenuItemDef& it = ORB_MENU_ITEMS[index];

    // 非当前项：只切换选中，光钮沿盘沿滑过去（点一次切换、再点执行）
    if (index != active_) {
        active_ = index;
        angFrom_ = angCur_;
        const float to = angleOf(index);
        // 走最近的弧：把角度差折到 (-180, 180]
        const float d = std::fmod(to - angFrom_ + 540.0f, 360.0f) - 180.0f;
        angTo_ = angFrom_ + d;
        switchAt_ = time_;
        char buf[128];
        std::snprintf(buf, sizeof(buf), u8"已切换到：%s", it.label);
        showToast(buf);
        UI_LOG_INFO("[orb] switch -> %s (item %d)", it.label, index);
        return;
    }

    // 当前项：执行。target 配了窗口配置 → 走待打开队列（帧末统一创建）；
    // 未配 → 只提示（外部功能尚未接入时的安全默认，不改系统代码即可接功能）
    char buf[160];
    if (it.target && it.target[0]) {
        const int ci = FindWindowConfigIndex(it.target);
        if (ci >= 0) {
            g_layerStack.pendingOpen(ci);
            std::snprintf(buf, sizeof(buf), u8"已打开：%s", it.label);
            UI_LOG_INFO("[orb] execute %s -> open '%s' (config #%d)", it.label, it.target, ci);
        } else {
            std::snprintf(buf, sizeof(buf), u8"未找到窗口：%s", it.label);
            UI_LOG_WARN("[orb] execute %s: target '%s' not found in WINDOW_CONFIGS", it.label, it.target);
        }
    } else {
        std::snprintf(buf, sizeof(buf), u8"已触发：%s", it.label);
        UI_LOG_INFO("[orb] execute %s (no target)", it.label);
    }
    showToast(buf);
    setOpen(false);
}

void OrbMenuSystem::showToast(const char* text) {
    toast_ = text ? text : "";
    toastAt_ = time_;
}

// ============================================================
// 5. 输入状态机
// ============================================================
bool OrbMenuSystem::handleInput(Input& in) {
    if (!enabled_) return false;          // 默认禁用（测试入口）：不接管任何输入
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
            // 不使用态（贴边半隐藏）：本次点击只负责「换出」，不直接展开。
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
            // 展开态：命中图标项 = 待松开判定；盘面/光钮 = 收起；菜单外 = 收起但透传。
            const int it = hitItem(m);
            if (it >= 0) {
                itemDown_ = it;
                down_ = false;
                downPos_ = m;
                downTime_ = time_;
                consumed_ = true;
            } else if (hitMenuArea(m)) {
                setOpen(false);          // 盘面/光钮外圈：orb 自己的范围，收起并消费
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
            if (open_) setOpen(false);   // 拖动即收起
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

    // Esc 收起：走 KeyRouter 统一热键表（UiHotkeys.cpp 的 Esc 绑定先收 orb 再关窗），
    // 此处不读键盘（禁止散写 keyPressed）。
    return consumed_;
}

// ============================================================
// 6. 动画推进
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
    if (!enabled_) return;                // 默认禁用（测试入口）：不推进、不摆位
    if (!(dt > 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;          // 双保险（宿主已钳制，防断点跳变）
    time_ += dt;

    const float s = scale();
    if (!placed_) placeFirstTime();

    // 画布尺寸 / 页面缩放变化 → 统一重排（自包含：宿主不必记得调 rescale）
    if (lastW_ > 0 && lastH_ > 0 &&
        (lastW_ != g_uiCtx.winW || lastH_ != g_uiCtx.winH ||
         std::fabs(lastScale_ - s) > 1e-4f)) {
        relayout(lastW_, lastH_, lastScale_, g_uiCtx.winW, g_uiCtx.winH, s);
    }
    lastW_ = g_uiCtx.winW;
    lastH_ = g_uiCtx.winH;
    lastScale_ = s;

    // 验证入口的延后展开：此处 placeFirstTime/relayout 已完成，画布尺寸可信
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
            bump_ = 1.0f + C.bumpAmount * std::sin(orbPi * p);
        }
    }

    // ---- 4. 不使用态（对齐 LayerStack 窗口收拢球 hidden 语义）----
    // ① 位置：球心推到屏沿（只露一半）；② 透明度：统一 C.dormantOpacity；
    // ③ 唤醒：任何按下立即回位。只在状态翻转那一帧改目标位，其余帧交给弹簧。
    const bool idle = !open_ && !down_ && !dragging_ &&
                      ((time_ - lastActive_) * 1000.0f > C.dormantDelayMs);
    if (idle != dormant_) {
        dormant_ = idle;
        if (idle && coachOffAt_ < 0.0f) coachOffAt_ = time_;   // 入睡即收起引导气泡
        tx_ = idle ? dormantDockX(geom().ballR) : dockX(side_, geom().ballR);
        // ty_ 不动：贴边只改横向，保留用户拖出来的高度
    }
    const float targetAlpha = idle ? C.dormantOpacity : 1.0f;
    ballAlpha_ += (targetAlpha - ballAlpha_) * clampf(dt * C.sleepLerp, 0.0f, 1.0f);
}

// ---- 展开时间轴派生量（全部 0..1 或像素，供绘制使用）----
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

    // 展开倍率上限：球不得顶到图标圈（小屏自动收小，派生 > 并列配置）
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
// 7. 绘制（整段重写：平涂墨黑球 + 白盘 + 对比色图标 + accent 光钮）
//   色源只认 makeOrbPalette；数值只认 ORB_MENU_CONFIG；层序：
//   盘 → 图标 → 光钮 → 球 → 引导气泡 → toast
// ============================================================
void OrbMenuSystem::render(RenderDevice* dev) {
    if (!enabled_ || !dev) return;        // 默认禁用（测试入口）：不绘制
    if (!placed_) placeFirstTime();
    // 与悬浮窗 / 窗口球同一套 AA 开关（orb 是独立 overlay，不走 LayerStack，
    // 故在此显式套用，画完恢复全局，不泄漏给之后绘制的 HUD）。
    dev->setAAEnabled(g_uiCtx.sdfAA && g_uiCtx.floatWinAA);
    renderPlate(dev);
    renderItems(dev);
    renderPuck(dev);
    renderBall(dev);
    renderCoach(dev);
    renderToast(dev);
    dev->setAAEnabled(g_uiCtx.sdfAA);
}

void OrbMenuSystem::renderPlate(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float pa = plateAlpha();
    if (pa <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const float R = g.plateR * plateScale();
    const float s = scale();

    // 1) 盘面：盘内 ∩ 洞外（洞 = 光钮当前位、半径 holeR；洞不吃 plateScale，
    //    盘缩放出场时洞在盘外，长到位后自然在盘沿咬出缺口）
    const Vec2 puck = polar(g.primR, angCur_);
    fillRadialDiscWithHole(dev, x_, y_, R, puck.x, puck.y, g.holeR,
                           withA(pal.plate, C.plateOpacity * pa));

    // 2) 盘沿：只描「没被洞咬掉」的那段外圆。洞圆与盘外圆交点相对洞心方向的半角 φ：
    //    cosφ = (primR² + R² − holeR²) / (2·primR·R)；无实数解（洞整圆在盘外）→ 整圈。
    const float cosPhi = (g.primR * g.primR + R * R - g.holeR * g.holeR) /
                         (2.0f * g.primR * R);
    float startDeg = 0.0f, sweepDeg = 360.0f;
    if (cosPhi < 1.0f && cosPhi > -1.0f) {
        const float phi = std::acos(cosPhi) * 180.0f / orbPi;
        startDeg = angCur_ + phi;
        sweepDeg = 360.0f - 2.0f * phi;
    }
    const float rw = C.plateRimPx * s;
    if (sweepDeg > 0.5f && rw > 0.0f) {
        drawArc(dev, x_, y_, R - rw * 0.5f, rw, startDeg, sweepDeg,
                withA(pal.plateRim, C.plateRimAlpha * pa), false);
    }
}

void OrbMenuSystem::renderItems(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float pa = plateAlpha();
    if (pa <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const int hovered = hitItem(mouse_);

    for (int i = 0; i < ORB_MENU_ITEM_COUNT; i++) {
        if (i == active_) continue;                  // 当前项画在光钮上，槽位不重复画
        const float pr = itemProgress(i);
        if (pr <= 0.001f) continue;

        const Vec2 c = polar(g.slotR, angleOf(i));
        const float sc = 0.5f + 0.5f * easeOutBack(pr);
        const float alpha = pr * pa;

        // hover 底：与图标同色的低透明圆，亮/暗主题都淡而可见
        if (hovered == i) {
            fillCircle(dev, c.x, c.y, g.slotSize * C.itemHoverScale,
                       withA(pal.hover, C.itemHoverAlpha * alpha));
        }

        // 白色 PNG 图标 × 对比色染色（ImageSystem tint 乘算）
        const ImageTex& tex = g_images.load(dev, ORB_MENU_ITEMS[i].icon,
                                            (int)(g.iconSize * 2.0f));
        const float s2 = g.iconSize * sc;
        g_images.draw(dev, tex,
                      Rect(c.x - s2 * 0.5f, c.y - s2 * 0.5f, s2, s2),
                      alpha, withA(pal.glyph, 1.0f));
    }
}

void OrbMenuSystem::renderPuck(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float pa = plateAlpha();
    if (pa <= 0.001f) return;

    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const Vec2 p = puckPos();

    const float pop = clampf(C.puckPopMs > 0.0f ? expandMs() / C.puckPopMs : 1.0f, 0.0f, 1.0f);
    const float grow = C.puckScaleFrom + (1.0f - C.puckScaleFrom) * easeOutBack(pop);
    const float r = g.puckR * bump_ * grow;
    const float a = pa;

    // 1) accent2 边缘：比本体略大的一圈（accent 底 + accent2 边，层次一眼可辨）
    fillCircle(dev, p.x, p.y, r, withA(pal.puckRim, a));
    // 2) accent 本体（略内缩，让边缘露出一圈 accent2）
    fillCircle(dev, p.x, p.y, r - g.puckR * 0.10f * grow, withA(pal.puck, a));
    // 3) 呼吸：叠一层低强度白光（中性白，不偏色）
    if (C.breatheGain > 0.0f && C.breathePeriodMs > 0.0f) {
        const float phase = std::fmod(time_ * 1000.0f, C.breathePeriodMs) / C.breathePeriodMs;
        const float breathe = 0.5f + 0.5f * std::sin(phase * orbTwoPi);
        fillCircle(dev, p.x, p.y, r - g.puckR * 0.10f * grow,
                   withA(pal.gloss, C.breatheGain * breathe * a));
    }
    // 4) 当前项图标（调色板已按 accent 亮度挑好对比侧）
    const ImageTex& tex = g_images.load(dev, ORB_MENU_ITEMS[active_].icon,
                                        (int)(g.iconSize * 2.0f));
    const float s2 = g.iconSize * grow;
    g_images.draw(dev, tex,
                  Rect(p.x - s2 * 0.5f, p.y - s2 * 0.5f, s2, s2),
                  a, withA(pal.puckGlyph, 1.0f));
}

void OrbMenuSystem::renderBall(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    if (effectiveStyle() != tpl::orb::I_DEFAULT) return;
    const OrbPalette pal = makeOrbPalette(currentColors());
    const Geom g = geom();
    const float s  = scale();
    const float oa = openAmt_;
    const float bs = ballScale();
    const float br = g.ballR * bs;
    const float a  = ballAlpha_;
    // 待机态：只留「墨黑球 + 三横线」，共用同一个 alpha；投影/微光/描边/脉冲全停
    //（这些强调件各自半透明叠在一起就是一团「脏灰」——用户要的是干净的黑球）。
    const bool sleeping = dormant_ && oa <= 0.001f;

    // ---- 1) 投影（仅活跃态；待机连投影一起收掉）----
    if (!sleeping && C.ballShadowAlpha > 0.0f && C.ballShadowBlur > 0.0f) {
        drawShadow(dev, Rect(Vec2(x_ - br, y_ - br), Vec2(br * 2.0f, br * 2.0f)),
                   C.ballShadowBlur * s, C.ballShadowDy * s,
                   uiShadowColor(C.ballShadowAlpha * a), br);
    }

    // ---- 2) 球体：平涂墨黑（不叠中心提亮：那种画法在亮主题下就是一颗灰球）----
    fillCircle(dev, x_, y_, br, withA(pal.ink, a));

    // ---- 3) 折叠态顶部微光：极低强度的一弯白，只给一点体积暗示，不改变「黑」----
    if (!sleeping && oa < 0.999f && C.ballGlossAlpha > 0.0f) {
        fillEllipse(dev, x_, y_ - br * 0.42f, br * 0.52f, br * 0.20f,
                    withA(pal.gloss, C.ballGlossAlpha * (1.0f - oa) * a));
    }

    // ---- 4) 折叠态描边：accent 细环（暗主题靠它把墨球从页面里拎出来）----
    if (!sleeping && oa < 0.999f && C.ballRimPx > 0.0f) {
        drawCircle(dev, x_, y_, br - C.ballRimPx * s * 0.5f, C.ballRimPx * s,
                   withA(pal.accent, C.ballRimAlpha * (1.0f - oa) * a));
    }

    // ---- 5) 展开态内环：白细环压在墨球上（让球心成为「关闭」靶心）----
    if (oa > 0.001f && C.haloThick > 0.0f) {
        drawCircle(dev, x_, y_, br * C.haloRadiusRatio, C.ballRimPx * C.haloThick * s,
                   withA(pal.onInk, C.haloAlpha * oa * a));
    }

    // ---- 6) 折叠态脉冲环（仅正常折叠态；待机/展开都停）----
    if (oa <= 0.001f && !sleeping && C.pulsePeriodMs > 0.0f) {
        const float t = std::fmod(time_ * 1000.0f, C.pulsePeriodMs) / C.pulsePeriodMs;
        const float q = clampf(C.pulseDoneRatio > 0.0f ? t / C.pulseDoneRatio : 1.0f, 0.0f, 1.0f);
        const float rr = br * (C.pulseStart + (C.pulseExpand - C.pulseStart) * q);
        drawCircle(dev, x_, y_, rr, C.ballRimPx * s,
                   withA(pal.accent, C.pulseAlpha * (1.0f - q) * a));
    }

    // ---- 7) 三横线 → ×（同一组线：上下绕心转 ±45°、中间淡出；白）----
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
        const float lineA = sleeping ? a : (C.lineAlpha * a);
        drawLine(dev, x_ - dx, y_ + offY - dy, x_ + dx, y_ + offY + dy, thick,
                 withA(pal.onInk, lineA * aa));
    }
}

void OrbMenuSystem::renderCoach(RenderDevice* dev) {
    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    if (openAmt_ > 0.001f) return;                     // 展开后不再显示
    if (dormant_) return;                              // 待机态不画引导气泡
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
    const float rad = C.bubbleRadius * s * g_uiCtx.radiusScale();
    const float w = C.coachW * s;
    const float h = C.coachH * s;
    const float gap = C.coachGap * s;
    // 贴在球的「屏幕内侧」：贴右球 → 气泡在球左；贴左球 → 气泡在球右
    const float bx = (side_ > 0) ? (x_ - g.ballR - gap - w) : (x_ + g.ballR + gap);
    const float by = y_ - h * 0.5f;

    drawShadow(dev, Rect(bx, by, w, h), C.ballShadowBlur * s, C.ballShadowDy * s,
               uiShadowColor(C.ballShadowAlpha * a), rad);
    drawRoundedRect(dev, Rect(bx, by, w, h), withA(pal.ink, C.inkPanelAlpha * a), rad);
    drawRoundedBorder(dev, Rect(bx, by, w, h),
                      withA(pal.accent, 0.30f * a), C.bubbleBorderPx * s, rad);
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

    drawShadow(dev, Rect(bx, by, w, h), C.ballShadowBlur * s, C.ballShadowDy * s,
               uiShadowColor(C.ballShadowAlpha * a), rad);
    drawRoundedRect(dev, Rect(bx, by, w, h), withA(pal.ink, C.inkPanelAlpha * a), rad);
    drawRoundedBorder(dev, Rect(bx, by, w, h),
                      withA(pal.accent, 0.30f * a), C.bubbleBorderPx * s, rad);
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, toast_.c_str(),
                         Rect(bx, by, w, h), withA(pal.onInk, a), C.toastFontPx, 1);
}

// ============================================================
// 8. 画布变化重排
// ============================================================
void OrbMenuSystem::relayout(int oldW, int oldH, float oldScale,
                             int newW, int newH, float newScale) {
    if (!placed_) { placeFirstTime(); return; }
    if (newW <= 0 || newH <= 0) return;

    const OrbMenuConfig& C = ORB_MENU_CONFIG;
    const float s = scale();
    const Geom g = geom();

    // 位置按新旧尺寸比例映射（与其他窗口 rescale 同一语义）
    if (oldW > 0 && oldH > 0) {
        x_ *= (float)newW / (float)oldW;
        y_ *= (float)newH / (float)oldH;
    }
    vx_ = 0.0f;
    vy_ = 0.0f;

    const float minY = topInset() + g.ballR;
    const float maxY = (float)newH - bottomInset() - g.ballR;
    y_ = clampf(y_, minY, maxY > minY ? maxY : minY);

    if (open_) {
        fitRing();
        tx_ = menuX_;
        ty_ = menuY_;
    } else if (dormant_) {
        // 待机态球心本就允许越过屏沿（只露一半），不能拉回常驻活动区
        x_ = dormantDockX(g.ballR);
        tx_ = x_;
        ty_ = y_;
    } else {
        const float minX = leftInset() + C.edgeGap * s + g.ballR;
        const float maxX = (float)newW - rightInset() - C.edgeGap * s - g.ballR;
        x_ = clampf(x_, minX, maxX > minX ? maxX : minX);
        tx_ = dockX(side_, g.ballR);
        ty_ = y_;
        dockY_ = y_;
    }
    UI_LOG_INFO("[orb] relayout %dx%d@%.2f -> %dx%d@%.2f", oldW, oldH, oldScale, newW, newH, newScale);
}

void OrbMenuSystem::rescale(int oldW, int oldH, int newW, int newH) {
    if (!enabled_) return;
    const float s = scale();
    relayout(oldW, oldH, s, newW, newH, s);
    lastW_ = newW;
    lastH_ = newH;
    lastScale_ = s;
}

} // namespace ui