// AI生成
#pragma once
// ============================================================
// 环形菜单悬浮球系统（OrbMenuSystem）—— 应用内全局悬浮层
//
// 存在根因：网页版「甜甜圈悬浮球」把弹簧物理、环形布局、光钮滑动、
// 贴边吸附、睡眠淡出、遮罩、toast 全写在业务脚本里。移植进引擎时若
// 照搬「一个窗口一个处理器各写一遍」，第二个类似菜单就要再抄一份——
// 正是规范要消灭的重复实现。故按系统派发收编：
//
//   扩展声明（一张菜单项表 ORB_MENU_ITEMS[]）
//     → 系统唯一实现（本文件：物理/动画/命中/绘制/交互）
//     → 打包返回（选中项、展开态、toast 全部系统内部维护）
//
// 与 LayerStack 的「窗口收拢球」区别（两套语义，互不干扰）：
//   窗口收拢球 FloatBallState：某窗口收起成球，点球 = 恢复该窗口；
//   本系统 orb：应用窗口内全局唯一一个球，点球 = 展开环形菜单。
//
// 动画时间铁律：弹簧/展开/光钮/呼吸/睡眠一律用 update(dt) 传入的
//   steady_clock 真实秒（MainUI::frameDt_ 已钳制 0~0.1s），禁止帧计数。
// 数值铁律：所有可调参数集中在 ORB_MENU_CONFIG，代码内零裸值。
// 颜色铁律：ThemeColors 只在 makeOrbPalette 里派生一次，render* 全部只认
//   调色板（OrbPalette）——换主题/改配色不必碰任何绘制代码。
// ============================================================
#include "WinCommon.h"
#include "ImageSystem.h"
#include "WindowConfig.h"
#include <string>

namespace ui {

// ============================================================
// 菜单项声明（加功能 = 加一行；零引擎改动）
//   icon   ：相对资源根（assets/…）的白色 PNG —— 白色才能被 tint 染色，
//            解码/缩放抗锯齿由 ImageSystem 面积平均重采样统一负责
//   label  ：提示文案（toast / 选中播报）
//   target ：点击后要打开的窗口配置名（WindowConfig.id）；
//            留空 = 只弹提示不打开窗口（外部功能尚未接入时的安全默认）
// ============================================================
struct OrbMenuItemDef {
    const char* icon;
    const char* label;
    const char* target;
};

inline const OrbMenuItemDef ORB_MENU_ITEMS[] = {
    { "assets/images/orb/setting.png",    u8"设置",   "settings" },
    { "assets/images/orb/shop.png",       u8"商店",   ""         },
    { "assets/images/orb/video.png",      u8"录制",   ""         },
    { "assets/images/orb/screenshot.png", u8"截图",   ""         },
    { "assets/images/orb/feedback.png",   u8"反馈",   ""         },
    { "assets/images/orb/help.png",       u8"帮助",   ""         },
};
inline const int ORB_MENU_ITEM_COUNT =
    (int)(sizeof(ORB_MENU_ITEMS) / sizeof(ORB_MENU_ITEMS[0]));

// ============================================================
// 系统参数（逻辑像素 / 毫秒；全系统唯一数值源）
//
// 用「具名赋值」而非聚合初始化：结构体中间插字段不会让旧值整体错位
// （《失败经验》聚合初始化错位条目的预防措施）。
// ============================================================
struct OrbMenuConfig {
    // ---- 球体与屏幕边界 ----
    float ballSize;          // 球直径（逻辑像素）
    float edgeGap;           // 贴边留白
    float safeTop;           // 顶部安全区（避开主界面 HUD）
    float safeBottom;        // 底部安全区
    bool  snap;              // 松手是否自动吸附左右边缘
    float dormantDelayMs;    // 静止多久转入「不使用态」（毫秒，与窗口球 idle 3s 同口径）
    float dormantOpacity;    // 不使用态统一不透明度（唯一值：球体/三横线共用，窗口球 hidden 同值）
    float dormantDockInset;  // 不使用态贴边内缩量（× 球半径；0 = 球心正好在屏沿，只露一半）
    float sleepLerp;         // 睡眠过渡速度（每秒趋近系数）
    float initYRatio;        // 首次摆位纵向比例（屏幕高 × 该值）

    // ---- 拖拽判定 ----
    float dragThreshold;     // 位移超过该值判定为拖动（逻辑像素）
    float clickMaxMs;        // 按下时长上限（超过则不算轻点）

    // ---- 弹簧物理（k=刚度 damp=阻尼，与网页版同构）----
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
    float ballOpenScale;     // 展开时球放大倍率（网页 1.74）
    float ballRingGap;       // 展开球与图标圈的最小空隙（自动压上限用）
    float ballPressScale;    // 按下时球缩放（网页 .94）
    float ringPad;           // 展开让位时环形区距屏幕边缘的余量

    // ---- 小屏布局（逻辑宽 < smallScreenW 时换一套尺寸）----
    float smallScreenW;
    float plateSizeSmall;
    float slotRadiusSmall;
    float slotSizeSmall;
    float iconSizeSmall;
    float puckSizeSmall;

    // ---- 动画时长（毫秒；全部由真实 dt 推进）----
    float expandTotalMs;     // 展开总时长（由下面各项推导，此处给兜底上限）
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

    // ---- 球体绘制比例（屏幕像素派生基准 / 强度）----
    float ballBorderPx;      // 球边框线宽（逻辑像素）
    float ballBorderAlpha;   // 球边框不透明度
    float ballLitMix;        // 受光面 = 表面色向页面色靠拢的比例（体积感）
    float highlightAlpha;    // 左上偏心高光强度
    float highlightScale;    // 高光半径 / 球半径
    float highlightDx;       // 高光中心横向偏移 / 球半径（负=左）
    float highlightDy;       // 高光中心纵向偏移 / 球半径（负=上）
    float haloScale;         // 展开态内环半径 / 球半径
    float haloAlpha;         // 展开态内环不透明度
    float haloThick;         // 展开态内环线宽（× 球边框线宽）
    float lineLen;           // 三横线长度（逻辑像素）
    float lineThick;         // 三横线粗细（逻辑像素）
    float lineSpread;        // 折叠态上下横线纵向偏移
    float lineAlpha;         // 三横线不透明度

    // ---- 盘面 / 图标 ----
    float plateCenterAlpha;  // 盘面中心不透明度
    float plateEdgeAlpha;    // 盘面边缘不透明度
    float plateEdgeMix;      // 盘沿色 = cardBg1 → cardBg2 混合比例
    float plateEdgeInk;      // 盘沿再向正文色靠拢比例（亮主题下给盘一道边，否则白盘融进白页）
    float itemHoverAlpha;    // 图标 hover 底色强度
    float itemHoverScale;    // hover 圆半径 / 图标点击区半径

    // ---- 墨色气泡（引导气泡 / toast 共用底）----
    float inkPanelAlpha;     // 气泡底不透明度（底色 = 正文色 → 任何主题都与页面高对比）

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
    c.snap             = true;
    // 不使用态：与 LayerStack 窗口收拢球（FloatBallState::hidden）完全同口径——
    // 静止 3s → 球心推到屏沿只露一半 + 统一不透明度 0.5。全系统只此一个值，
    // 睡眠时不再有「球体 0.34 / 描边 0.42 / 三横线 0.95」各自衰减的叠层脏感。
    c.dormantDelayMs   = 3000.0f;
    c.dormantOpacity   = 0.50f;
    c.dormantDockInset = 0.0f;
    c.sleepLerp        = 6.0f;
    c.initYRatio      = 0.58f;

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
    // 间距口径：6 项时相邻图标圆心弦长 = slotRadius，图标圈外沿到盘沿留 ~15px。
    // 网页原值（98/48/27）留给图标的空档过大、图标本身偏小 → 盘面显空；
    // 这里把「环半径收窄 + 点击区放大 + 图标放大」一起调，密度才立得住。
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
    c.backOvershoot   = 1.36f;   // 网页 BACK = 1.36
    c.puckScaleFrom   = 0.55f;

    // 球体绘制比例
    c.ballBorderPx    = 1.0f;
    c.ballBorderAlpha = 0.42f;
    c.ballLitMix      = 0.20f;
    c.highlightAlpha  = 0.16f;
    c.highlightScale  = 0.72f;
    c.highlightDx     = -0.30f;
    c.highlightDy     = -0.34f;
    c.haloScale       = 0.55f;
    c.haloAlpha       = 0.40f;
    c.haloThick       = 1.4f;
    c.lineLen         = 19.0f;
    c.lineThick       = 2.0f;
    c.lineSpread      = 6.0f;
    c.lineAlpha       = 0.95f;

    // 盘面 / 图标
    c.plateCenterAlpha = 0.98f;
    c.plateEdgeAlpha   = 0.94f;
    c.plateEdgeMix     = 0.16f;
    c.plateEdgeInk     = 0.06f;
    c.itemHoverAlpha   = 0.10f;
    c.itemHoverScale   = 0.50f;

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
// 系统主体
// ============================================================
class OrbMenuSystem {
public:
    // ---- 帧首输入路由（WindowManager::handleInput 最优先调用）----
    // 只在「命中球 / 展开态」时接管；返回 true = 本帧输入已被消费，
    // 调用方应跳过窗口/悬浮球路由（输入命中唯一消费，规范 §2.2）。
    bool handleInput(Input& in);

    // ---- 动画与弹簧推进（dt = steady_clock 真实秒，已钳制 0~0.1）----
    void update(float dt);

    // ---- 绘制（WindowManager::frame 在 renderBalls 之后调用）----
    void render(RenderDevice* dev);

    // ---- 主窗口尺寸/缩放变化跟随（位置按比例映射并 clamp）----
    void rescale(int oldW, int oldH, int newW, int newH);

    bool consumed() const { return consumed_; }
    bool isOpen()  const { return open_; }
    void close() { setOpen(false); }

    // ---- 验证入口（--orbopen：启动即展开）----
    // 与点击展开走同一条 setOpen 状态机（动画量/弹簧/盘面淡入全部照常推进），
    // 只是免掉人工点击——截图/自动化核对「展开态」用，与宿主既有
    // --open <configId>「免人工点击」验证入口同一约定。
    // 注意：CLI 阶段画布尺寸尚未注入（g_uiCtx.winW/H 仍是 0），此处只置
    // 请求位，由首帧 update() 在 placeFirstTime 之后真正展开——否则目标位
    // 会按 0 画布算出（球跑到左上、展开位错乱）
    void openNow() { wantOpen_ = true; }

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

    // ---- 布局 ----
    void  placeFirstTime();              // 首次按屏幕摆位（右侧、中偏下）
    void  clampToBounds(float& px, float& py) const;
    float dockX(int side, float r) const;
    float edgeX(float r) const;          // 完整贴边位（球沿与屏沿齐平，唤醒后停这里）
    float dormantDockX(float r) const;   // 不使用态贴边位置（球心逼近/越过屏沿）
    void  fitRing();                     // 展开时整体让位，保证环形不出屏

    // ---- 命中 ----
    bool hitBall(const Vec2& m) const;
    bool hitPlate(const Vec2& m) const;  // 盘面（含图标圈）——菜单自身范围
    int  hitItem(const Vec2& m) const;   // -1 = 未命中

    // ---- 交互动作 ----
    void setOpen(bool v);
    void wakeUp();                       // 不使用态 → 换出（对齐窗口球 hidden 唤醒）
    void settle();                       // 松手吸附
    void activate(int index);            // 点项：切换选中 / 执行
    void showToast(const char* text);

    // ---- 动画派生量 ----
    float expandMs() const { return openAmt_ * ORB_MENU_CONFIG.expandTotalMs; }
    float itemProgress(int index) const; // 单项弹出 0..1
    float plateAlpha() const;
    float plateScale() const;
    float ballScale() const;
    float easeOutBack(float t) const;
    float easeOutCubic(float t) const;
    float angleOf(int index) const;      // 第 index 项在圆周上的角度（度，-90 起）

    // ---- 绘制分步（render 按序调用，顺序即层序）----
    // 无全屏遮罩：悬浮层不是模态弹窗，展开时页面照常可见、照常可点
    // （与窗口收拢球同一语义——它也从不让窗口内容变暗）。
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
    bool  dormant_ = false;          // 不使用态（贴边 + 统一半透明；任何按下即唤醒）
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
    float ballAlpha_ = 1.0f;         // 球独立透明度（睡眠 0.34）
    float coachOffAt_ = -1.0f;       // 引导气泡关闭时刻（<0 = 仍显示）
    float toastAt_ = -1.0f;          // toast 出现时刻（<0 = 无）
    std::string toast_;              // toast 文案
    int   active_ = 0;               // 当前选中项
    float angCur_ = -90.0f;          // 光钮当前角度（度）
    float angFrom_ = -90.0f, angTo_ = -90.0f; // 滑动起止角
    float switchAt_ = -1.0f;         // 滑动开始时刻（<0 = 无滑动）
    float bump_ = 1.0f;              // 滑动鼓包缩放
    bool  placed_ = false;           // 是否已摆位
    bool  wantOpen_ = false;         // 延后展开请求（openNow：等首帧几何就绪再展开）
    int   lastW_ = 0, lastH_ = 0;    // 上一帧画布尺寸（变化时自动跟随，自包含）
    bool  consumed_ = false;         // 本次输入是否被消费
    Vec2  mouse_;                    // 最近鼠标位置（hover 用）
};

} // namespace ui
