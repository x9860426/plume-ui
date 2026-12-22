// AI生成
#pragma once
// ============================================================
// 环形菜单悬浮球（OrbMenuSystem）—— 应用内全局悬浮层
//
// 形态：屏幕边上常驻一颗「黑圆 + 三横线」悬浮球（可拖、贴边吸附、静止 3s
//   睡眠成半隐藏半透明）；轻点球 → 弹簧让位展开环形菜单（盘面 + 6 个图标
//   + 沿盘沿滑动的光钮 + 引导气泡 / toast），再点球（中间变 ×）= 收起。
//   菜单项全部来自 ORB_MENU_ITEMS[]（加功能 = 加一行，零系统改动）。
//
// 默认禁用（enabled_ = false）：用户口径「功能悬浮球就是个测试」——不是常驻功能。
//   禁用时 handleInput / update / render 全部短路，屏上不出现球、不抢输入；
//   只有 --orbopen（或显式 setEnabled(true)）才启用。
//
// 与 LayerStack 的「窗口收拢球」是两套语义，互不干扰：
//   窗口收拢球 FloatBallState：某个窗口自己收起成球，点球 = 恢复该窗口；
//   本系统 orb：每个应用窗口只有一颗全局球，点球 = 展开功能环形菜单。
//
// 规范口径：
//   · 时间：全部来自 update(dt) 的真实秒（宿主已钳制 0~0.1s），无帧计数；
//   · 数值：全部集中在 ORB_MENU_CONFIG（唯一数值源），绘制/命中不写裸值；
//   · 颜色：ThemeColors 只在 makeOrbPalette 里派生一次，render* 只认调色板；
//   · 缩放/尺寸：每帧自检 g_uiCtx.scale / winW / winH，变了走 relayout()
//     统一重排（宿主不需要记得调 rescale）；
//   · 热键：Esc 收起走 KeyRouter（UiHotkeys.cpp 的 Esc 绑定），本类不读键盘。
// ============================================================
#include "WinCommon.h"
#include "ImageSystem.h"
#include "WindowConfig.h"
#include <string>

namespace ui {

// ============================================================
// 菜单项声明（加功能 = 加一行；零引擎改动）
//   icon   ：相对资源根（assets/…）的白色 PNG —— 白色才能被 tint 染色，
//            解码/缩放/抗锯齿由 ImageSystem 统一负责
//   label  ：提示文案（toast / 选中播报）
//   target ：执行时打开的窗口配置 id（WindowConfig.id，查 FindWindowConfigIndex）；
//            留空 = 只弹提示不打开窗口（功能尚未接入时的安全默认）
// ============================================================
struct OrbMenuItemDef {
    const char* icon;
    const char* label;
    const char* target;
};

inline const OrbMenuItemDef ORB_MENU_ITEMS[] = {
    { "assets/images/orb/setting.png",    u8"设置",   "game_settings" },
    { "assets/images/orb/shop.png",       u8"商店",   ""              },
    { "assets/images/orb/video.png",      u8"录制",   ""              },
    { "assets/images/orb/screenshot.png", u8"截图",   ""              },
    { "assets/images/orb/feedback.png",   u8"反馈",   ""              },
    { "assets/images/orb/help.png",       u8"帮助",   ""              },
};
inline const int ORB_MENU_ITEM_COUNT =
    (int)(sizeof(ORB_MENU_ITEMS) / sizeof(ORB_MENU_ITEMS[0]));

// ============================================================
// 系统参数（逻辑像素 / 毫秒；全系统唯一数值源）
// 用「具名赋值」而非聚合初始化：结构体中间插字段不会让旧值整体错位。
// ============================================================
struct OrbMenuConfig {
    // ---- 球体与屏幕边界 ----
    float ballSize;          // 球直径（逻辑像素）
    float edgeGap;           // 贴边留白
    float safeTop;           // 顶部安全区（避开主界面 HUD；叠加 g_uiCtx.safeT）
    float safeBottom;        // 底部安全区（叠加 g_uiCtx.safeB）
    bool  snap;              // 松手是否自动吸附左右边缘
    float dormantDelayMs;    // 静止多久转入「不使用态」（毫秒，与窗口球 idle 3s 同口径）
    float dormantOpacity;    // 不使用态统一不透明度（球体/三横线共用）
    float dormantDockInset;  // 不使用态贴边内缩量（× 球半径；0 = 球心正好在屏沿，只露一半）
    float sleepLerp;         // 睡眠过渡速度（每秒趋近系数）
    float initYRatio;        // 首次摆位纵向比例（屏幕高 × 该值）

    // ---- 拖拽判定 ----
    float dragThreshold;     // 位移超过该值判定为拖动（逻辑像素）
    float clickMaxMs;        // 按下时长上限（超过则不算轻点）

    // ---- 弹簧物理（k=刚度 damp=阻尼）----
    float springK, springDamp;   // 常态回位
    float ringK,   ringDamp;     // 展开让位（更硬，收放更快）
    float dragK,   dragDamp;     // 拖动跟手

    // ---- 环形盘布局 ----
    float plateSize;         // 盘直径
    float plateScaleFrom;    // 盘出现时的初始缩放
    float slotRadius;        // 图标离球心距离
    float slotSize;          // 图标点击区直径
    float primOutset;        // 光钮中心比盘沿再往外几像素
    float holeGap;           // 光钮与盘上挖洞之间的空档
    float puckSize;          // 光钮直径
    float iconSize;          // 图标绘制边长
    float ballOpenScale;     // 展开时球放大倍率
    float ballRingGap;       // 展开球与图标圈的最小空隙（自动压上限用）
    float ballPressScale;    // 按下时球缩放
    float ringPad;           // 展开让位时环形区距屏幕边缘的余量

    // ---- 小屏布局（逻辑宽 < smallScreenW 时换一套尺寸）----
    float smallScreenW;
    float plateSizeSmall;
    float slotRadiusSmall;
    float slotSizeSmall;
    float iconSizeSmall;
    float puckSizeSmall;

    // ---- 动画时长（毫秒；全部由真实 dt 推进）----
    float expandTotalMs;     // 展开总时长（兜底上限）
    float plateFadeMs;       // 盘透明度
    float plateScaleMs;      // 盘缩放
    float ballScaleMs;       // 球缩放
    float itemDelayMs;       // 首个图标延迟
    float itemStepMs;        // 每个图标的递增延迟
    float itemDurMs;         // 单个图标弹出时长
    float puckPopMs;         // 光钮弹出
    float switchDurMs;       // 光钮沿盘沿滑动

    // ---- 视觉强度 ----
    float backOvershoot;     // easeOutBack 回弹系数（越大越弹）
    float puckScaleFrom;     // 光钮弹出起始缩放

    // ---- 球体绘制 ----
    float ballShadowAlpha;   // 球投影不透明度（黑）
    float ballShadowBlur;    // 球投影模糊宽度（逻辑像素）
    float ballShadowDy;      // 球投影向下偏移（逻辑像素）
    float ballRimPx;         // 折叠态 accent 描边线宽（逻辑像素）
    float ballRimAlpha;      // 折叠态 accent 描边不透明度
    float ballGlossAlpha;    // 折叠态球顶微光（白，极低强度；不叠灰阶渐变）
    float haloRadiusRatio;   // 展开态内环半径 / 球半径
    float haloAlpha;         // 展开态内环不透明度
    float haloThick;         // 展开态内环线宽（× ballRimPx）
    float lineLen;           // 三横线长度（逻辑像素）
    float lineThick;         // 三横线粗细（逻辑像素）
    float lineSpread;        // 折叠态上下横线纵向偏移
    float lineAlpha;         // 三横线不透明度

    // ---- 盘面 / 图标 ----
    float plateOpacity;      // 盘面不透明度
    float plateRimMix;       // 盘沿色 = 盘面向正文色混合比例
    float plateRimPx;        // 盘沿描边线宽（逻辑像素）
    float plateRimAlpha;     // 盘沿描边不透明度
    float itemHoverAlpha;    // 图标 hover 底色强度
    float itemHoverScale;    // hover 圆半径 / 图标点击区半径

    // ---- 墨色气泡（引导气泡 / toast 共用底）----
    float inkPanelAlpha;     // 气泡底不透明度

    // ---- 光钮 ----
    float breathePeriodMs;   // 光钮呼吸周期
    float breatheGain;       // 呼吸叠加白光强度
    float bumpAmount;        // 光钮切换途中的鼓包幅度

    // ---- 脉冲环（折叠态）----
    float pulsePeriodMs;     // 周期
    float pulseStart;        // 起始缩放（0.9 = 缩小 10%）
    float pulseExpand;       // 最大缩放（1.32 = 放大 32%）
    float pulseAlpha;        // 起始不透明度
    float pulseDoneRatio;    // 扩散在周期的多少比例内完成（0.7 = 前 70%）

    // ---- 引导气泡 / Toast ----
    float coachHoldMs;       // 首次引导气泡停留
    float coachFadeMs;       // 引导气泡淡出时长
    float coachW;            // 引导气泡宽（逻辑像素）
    float coachH;            // 引导气泡高
    float coachGap;          // 气泡与球的间距
    float coachFontPx;       // 引导气泡字号（逻辑像素）
    float toastHoldMs;       // toast 停留
    float toastFadeMs;       // toast 淡出时长
    float toastW;            // toast 宽
    float toastH;            // toast 高
    float toastFontPx;       // toast 字号
    float toastBottomGap;    // toast 距屏幕底部
    float bubbleRadius;      // 气泡圆角（逻辑像素，再乘 radiusScale）
    float bubbleBorderPx;    // 气泡边框线宽（逻辑像素）
};

inline OrbMenuConfig makeOrbMenuConfig() {
    OrbMenuConfig c{};

    // 球体与边界
    c.ballSize        = 56.0f;
    c.edgeGap         = 16.0f;
    c.safeTop         = 76.0f;
    c.safeBottom      = 72.0f;
    c.snap            = true;
    // 不使用态：与 LayerStack 窗口收拢球 hidden 同口径——
    // 静止 3s → 球心推到屏沿只露一半 + 统一不透明度 0.5。
    c.dormantDelayMs   = 3000.0f;
    c.dormantOpacity   = 0.50f;
    c.dormantDockInset = 0.0f;
    c.sleepLerp        = 6.0f;
    c.initYRatio       = 0.58f;

    // 拖拽判定
    c.dragThreshold   = 6.0f;
    c.clickMaxMs      = 620.0f;

    // 弹簧
    c.springK         = 14.0f;
    c.springDamp      = 5.5f;
    c.ringK           = 26.0f;
    c.ringDamp        = 8.0f;
    c.dragK           = 34.0f;
    c.dragDamp        = 9.0f;

    // 环形盘
    c.plateSize       = 270.0f;
    c.plateScaleFrom  = 0.55f;
    c.slotRadius      = 90.0f;
    c.slotSize        = 60.0f;
    c.primOutset      = 1.5f;
    c.holeGap         = 10.0f;
    c.puckSize        = 70.0f;
    c.iconSize        = 33.0f;
    c.ballOpenScale   = 1.62f;
    c.ballRingGap     = 6.0f;
    c.ballPressScale  = 0.94f;
    c.ringPad         = 9.0f;

    // 小屏
    c.smallScreenW    = 480.0f;
    c.plateSizeSmall  = 216.0f;
    c.slotRadiusSmall = 72.0f;
    c.slotSizeSmall   = 48.0f;
    c.iconSizeSmall   = 26.0f;
    c.puckSizeSmall   = 56.0f;

    // 动画时长
    c.expandTotalMs   = 740.0f;
    c.plateFadeMs     = 260.0f;
    c.plateScaleMs    = 520.0f;
    c.ballScaleMs     = 320.0f;
    c.itemDelayMs     = 80.0f;
    c.itemStepMs      = 40.0f;
    c.itemDurMs       = 460.0f;
    c.puckPopMs       = 460.0f;
    c.switchDurMs     = 520.0f;

    // 视觉强度
    c.backOvershoot   = 1.36f;
    c.puckScaleFrom   = 0.55f;

    // 球体绘制
    c.ballShadowAlpha = 0.20f;
    c.ballShadowBlur  = 10.0f;
    c.ballShadowDy    = 3.0f;
    c.ballRimPx       = 1.4f;
    c.ballRimAlpha    = 0.55f;
    c.ballGlossAlpha  = 0.05f;
    c.haloRadiusRatio = 0.55f;
    c.haloAlpha       = 0.35f;
    c.haloThick       = 1.4f;
    c.lineLen         = 19.0f;
    c.lineThick       = 2.0f;
    c.lineSpread      = 6.0f;
    c.lineAlpha       = 0.95f;

    // 盘面 / 图标
    c.plateOpacity   = 0.98f;
    c.plateRimMix    = 0.10f;
    c.plateRimPx     = 1.2f;
    c.plateRimAlpha  = 0.55f;
    c.itemHoverAlpha = 0.10f;
    c.itemHoverScale = 0.50f;

    // 墨色气泡
    c.inkPanelAlpha   = 0.90f;

    // 光钮
    c.breathePeriodMs = 2800.0f;
    c.breatheGain     = 0.06f;
    c.bumpAmount      = 0.07f;

    // 脉冲环
    c.pulsePeriodMs   = 2900.0f;
    c.pulseStart      = 0.90f;
    c.pulseExpand     = 1.32f;
    c.pulseAlpha      = 0.50f;
    c.pulseDoneRatio  = 0.70f;

    // 引导气泡 / Toast
    c.coachHoldMs     = 8000.0f;
    c.coachFadeMs     = 400.0f;
    c.coachW          = 152.0f;
    c.coachH          = 30.0f;
    c.coachGap        = 14.0f;
    c.coachFontPx     = 11.5f;
    c.toastHoldMs     = 1500.0f;
    c.toastFadeMs     = 240.0f;
    c.toastW          = 200.0f;
    c.toastH          = 32.0f;
    c.toastFontPx     = 12.0f;
    c.toastBottomGap  = 66.0f;
    c.bubbleRadius    = 11.0f;
    c.bubbleBorderPx  = 1.0f;
    return c;
}

inline const OrbMenuConfig ORB_MENU_CONFIG = makeOrbMenuConfig();

// ============================================================
// 系统主体（每个应用窗口一份，归 WindowManager 持有）
// ============================================================
class OrbMenuSystem {
public:
    // ---- 总开关：默认禁用（用户口径：功能悬浮球就是个测试，不是常驻功能）----
    // 禁用时 handleInput / update / render 全部短路：屏上不出现球、不抢任何输入。
    // 只有验证入口 --orbopen 或显式 setEnabled(true) 才启用。
    void setEnabled(bool v) {
        enabled_ = v;
        if (!v) {                       // 关掉即清交互态，复活时从「未按下」开始
            open_ = false;
            dormant_ = false;
            down_ = false;
            dragging_ = false;
            itemDown_ = -1;
        }
    }
    bool isEnabled() const { return enabled_; }

    // ---- 帧首输入路由（WindowManager::handleInput 在文本输入之后最先调用）----
    // 只在「命中球 / 展开态」时接管；返回 true = 本帧输入已被消费，
    // 调用方应跳过窗口 / 悬浮球路由（输入命中唯一消费）。
    bool handleInput(Input& in);

    // ---- 动画与弹簧推进（dt = steady_clock 真实秒，宿主已钳制 0~0.1）----
    void update(float dt);

    // ---- 绘制（WindowManager::frame 在 renderAll / 窗口球之后调用，最上层）----
    void render(RenderDevice* dev);

    // ---- 画布尺寸变化（兼容旧入口；正常由 update 自检后走同一 relayout）----
    void rescale(int oldW, int oldH, int newW, int newH);

    bool isOpen() const { return open_; }
    void close()          { setOpen(false); }

    // ---- 验证入口（--orbopen：启用并自动展开，与点击展开同一条 setOpen 状态机）----
    // 先打开总开关，再置展开请求位（CLI 阶段画布尺寸尚未注入，g_uiCtx.winW/H
    // 还是 0），由首帧 update() 在 placeFirstTime 之后真正展开。
    void openNow() { enabled_ = true; wantOpen_ = true; }

private:
    // 环形几何（屏幕像素；由配置 × g_uiCtx.scale 一次算出，绘制/命中共用）
    struct Geom {
        float ballR;      // 球半径
        float plateR;     // 盘半径
        float slotR;      // 图标离球心距离
        float slotSize;   // 图标点击区直径
        float primR;      // 光钮中心离球心距离
        float puckR;      // 光钮半径
        float holeR;      // 盘上洞半径
        float iconSize;   // 图标绘制边长
    };
    Geom  geom() const;
    float scale() const;                 // g_uiCtx.scale 安全取值
    int   effectiveStyle() const;        // 0=跟随 → 落到系统默认（StyleTpl orb 族）
    float topInset() const;              // (safeTop + g_uiCtx.safeT) × scale
    float bottomInset() const;           // (safeBottom + g_uiCtx.safeB) × scale
    float leftInset() const;             // g_uiCtx.safeL × scale（Win 为 0）
    float rightInset() const;            // g_uiCtx.safeR × scale（Win 为 0）

    // ---- 布局 ----
    void  placeFirstTime();              // 首次按屏幕摆位（右侧、中偏下）
    void  clampToBounds(float& px, float& py) const;
    float dockX(int side, float r) const;
    float edgeX(float r) const;          // 完整贴边位（球沿与屏沿齐平）
    float dormantDockX(float r) const;   // 不使用态贴边位置（半隐藏）
    void  fitRing();                     // 展开时整体让位，保证环形不出屏
    void  relayout(int oldW, int oldH, float oldScale,
                   int newW, int newH, float newScale);   // 尺寸/缩放变化唯一重排点

    // ---- 命中（全部以「当前球心 x_,y_」为圆心）----
    Vec2  polar(float radius, float angleDeg) const;
    Vec2  puckPos() const;               // 光钮当前位置（角度 angCur_）
    bool  hitBall(const Vec2& m) const;
    bool  hitMenuArea(const Vec2& m) const;  // 盘面（当前出现缩放）+ 光钮圆
    int   hitItem(const Vec2& m) const;      // -1 = 未命中；当前项按光钮圆算

    // ---- 交互动作 ----
    void setOpen(bool v);
    void wakeUp();                       // 不使用态 → 换出（对齐窗口球 hidden 唤醒）
    void settle();                       // 松手吸附
    void activate(int index);            // 点项：切换选中 / 执行
    void showToast(const char* text);

    // ---- 动画派生量 ----
    float expandMs() const { return openAmt_ * ORB_MENU_CONFIG.expandTotalMs; }
    float itemProgress(int index) const;
    float plateAlpha() const;
    float plateScale() const;
    float ballScale() const;
    float easeOutCubic(float t) const;
    float easeOutBack(float t) const;
    float angleOf(int index) const;      // 第 index 项在圆周上的角度（度，-90 起）

    // ---- 绘制分步（render 按序调用，顺序即层序）----
    // 无全屏遮罩：悬浮层不是模态弹窗，展开时页面照常可见。
    void renderPlate(RenderDevice* dev);
    void renderItems(RenderDevice* dev);
    void renderPuck(RenderDevice* dev);
    void renderBall(RenderDevice* dev);
    void renderCoach(RenderDevice* dev);
    void renderToast(RenderDevice* dev);

    // ---- 状态（全部屏幕像素 / 秒；跨帧只存值，不存指针）----
    float x_ = 0.0f, y_ = 0.0f;      // 球心当前
    float tx_ = 0.0f, ty_ = 0.0f;    // 弹簧目标
    float vx_ = 0.0f, vy_ = 0.0f;    // 弹簧速度
    int   side_ = 1;                 // +1 贴右 / -1 贴左
    bool  open_ = false;             // 展开目标态
    bool  dormant_ = false;          // 不使用态（贴边半隐藏 + 统一半透明）
    bool  down_ = false;             // 球按下中
    bool  dragging_ = false;         // 正在拖动
    int   itemDown_ = -1;            // 按下的菜单项索引（-1 = 无）
    Vec2  downPos_;                  // 按下点
    float downTime_ = 0.0f;          // 按下时刻（秒）
    float dockY_ = 0.0f;             // 收起后回位的 y
    float menuX_ = 0.0f, menuY_ = 0.0f; // 展开让位后的球心
    float openAmt_ = 0.0f;           // 展开量 0..1（线性推进，缓动在派生处）
    float time_ = 0.0f;              // 系统时间（真实 dt 累加）
    float bornAt_ = 0.0f;            // 首次摆位时刻（引导气泡超时基准）
    float lastActive_ = 0.0f;        // 最近交互时刻（睡眠判定）
    float ballAlpha_ = 1.0f;         // 球独立透明度（睡眠 0.5）
    float coachOffAt_ = -1.0f;       // 引导气泡关闭时刻（<0 = 仍显示）
    float toastAt_ = -1.0f;          // toast 出现时刻（<0 = 无）
    std::string toast_;              // toast 文案
    int   active_ = 0;               // 当前选中项
    float angCur_ = -90.0f;          // 光钮当前角度（度）
    float angFrom_ = -90.0f, angTo_ = -90.0f; // 滑动起止角
    float switchAt_ = -1.0f;         // 滑动开始时刻（<0 = 无滑动）
    float bump_ = 1.0f;              // 滑动鼓包缩放
    bool  enabled_ = false;          // 总开关（默认禁用：这是测试入口，非常驻功能）
    bool  placed_ = false;           // 是否已摆位
    bool  wantOpen_ = false;         // 延后展开请求（openNow）
    int   lastW_ = 0, lastH_ = 0;    // 上一帧画布逻辑尺寸（变化时重排）
    float lastScale_ = 0.0f;         // 上一帧 g_uiCtx.scale（变化时重排）
    bool  consumed_ = false;         // 本次输入是否被消费
    Vec2  mouse_;                    // 最近鼠标位置（hover 用）
};

} // namespace ui