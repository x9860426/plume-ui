// AI生成
#pragma once
// ============================================================
// 全局 UI 上下文（字体 / 缩放 / 屏幕尺寸 / 全局视觉参数）
// 初始化时由主界面注入一次；全局视觉参数由设置面板实时写入，
// 系统 chrome（底板/标题栏/阴影）只从这里读取——单源计算，
// 任何窗口模块禁止自存这些参数（规范：零硬编码、系统统一）。
//
// 视觉参数公式逐行对照参考 ui_core.cpp L236-239（原三档厚度等级已删除，
// 公式按中档基准"厚度=1"固化常量；粗细连续调节由 thicknessUser 滑条负责）：
//   BorderWidth() = (0.5 + 1×0.5) × thicknessUser × scale = 1.0 × thicknessUser × scale
//   ShadowBlur()  = 1 + 1 = 2                    （多层叠层阴影层数）
//   ShadowAlpha() = (15 + 1×15)/255 × 强度        （叠层阴影基准透明度）
//   RadiusScale() = 0.7 + 1×0.3 = 1.0 × 圆润强度  （所有圆角 = 基准值 × 该系数）
// ============================================================
// ---- 单位契约（全引擎唯一约定，改代码前先读这一段）----
//   scale           : 逻辑像素 → 屏幕像素的倍率（唯一换算因子）
//   winW / winH     : 画布尺寸（屏幕像素）
//   WindowInstance.x/y/w/h   : 屏幕像素（绘制与命中同用，禁止当逻辑像素累加）
//   WindowConfig 的 x/y/w/h  : 逻辑像素（建窗时经 scale 换算成屏幕像素）
//   RegionRequest / 扩展绘制 : 屏幕绝对坐标（系统不做 scale 换算）
//   pageScale(h)    : 页面布局基准缩放单源（逻辑高/600 × 生效缩放 uiScaleEff）
//   违反契约的典型症状：缩放后右列控件飘出窗口、滚动条压住控件。
#include "WinCommon.h"

#include <string>

namespace ui {

struct UiContext {
    Font* font = nullptr;        // 常规字体
    Font* smallFont = nullptr;   // 小字体
    Font* bigFont = nullptr;     // 大字体
    float scale = 1.0f;          // 系统缩放系数（逻辑像素 → 屏幕像素）
    int winW = 1280, winH = 720; // 当前屏幕/画布尺寸（像素）


    // ---- 视觉增强参数（主题工作室"按钮"页实时调节，全引擎即时生效；F1 重置为默认） ----
    bool  sdfAA = true;            // 矢量图抗锯齿开关（SDF 图元软边）
    // 纹理抗锯齿（独立开关）：图片 / 字体各自决定走不走覆盖率场软边。
    // 关掉 = 按普通纹理双线性采样（与原位图完全一致），不影响矢量图 SDF。
    bool  texAA = true;            // 图片（PNG 图标/贴图）抗锯齿
    bool  fontAA = true;           // 字体抗锯齿
    // 像素画（方块贴图最近邻）：默认开 = 16px 贴图放大后是硬像素，不糊；
    // 关 = 双线性平滑。只管「方块贴图 / 伪3D 预览」这一条上传入口，
    // UI 图标与字体仍按各自的抗锯齿走。
    bool  pixelArt = true;
    // 三项抗锯齿强度（软边宽度倍数，1.0 = 默认；0 等价于关，越大越柔）
    float sdfAAStrength  = 1.0f;   // 矢量图（SDF 图元 aaWidth 倍数）
    float texAAStrength  = 1.0f;   // 图片（覆盖率场过渡宽度倍数）
    float fontAAStrength = 1.0f;   // 字体（覆盖率场过渡宽度倍数）
    bool  baseAA = true;           // 底级（主界面）层抗锯齿独立开关（关=主界面硬边，悬浮窗不受影响）
    bool  floatWinAA = true;       // 悬浮窗系统层抗锯齿全局开关（关=所有悬浮窗+悬浮球硬边；单窗可用实例 aaDisabled 覆盖）
    // 全屏抗锯齿（FSAA）：present 前对整帧做一趟边缘平滑（FXAA，成本与元素数无关）
    bool  fsaa = true;
    int   fsaaScope = 1;             // 作用范围：0 = 全部（含菜单/开发窗），1 = 仅游戏画面
                                     //   「游戏画面」= 当前内容页为 game（游戏主页/世界/开发页/白板）
    float fsaaStrength = 0.6f;       // 强度 0..1：后处理结果与原图混合的比例（1 = 全量 FXAA）

    float radiusScaleUser = 1.0f;  // 圆润强度（0=直角，1=默认，2=极圆；乘进派生圆角）
    float shadowStrength = 1.0f;   // 阴影强度乘子（0=无阴影，1=默认）
    float thicknessUser = 1.0f;    // 厚度百分比乘子（0=无线框，1=默认，2=极粗；乘进边框线宽）

    // ---- 其他UI 风格参数（主题工作室"其他UI"页配置；F1 重置为默认） ----
    bool  checkboxShowTick = true;    // 复选框显示勾（开=绘制 SDF 对勾，关=仅色块）
    int   switchStyle = 0;            // 开关按钮风格（内部 0基：0=系统圆润 胶囊+圆滑块，1=方形 直角+方块，2=半圆润 小圆角+圆角方块，对照使命.py）
                                      // 3..4 = 「特别绘制」2 模板（游戏ID 4..5：机械/渐变）
                                      // 游戏ID：0=跟随 1=系统默认 2..5 对应上列；见 StyleTpl.h sw
    int   switchExtra = 0;            // 开关扩展绘制（0=无 1=中心微光 2=花朵 3=雪花 4=齿轮 5=星月 6=宝石变色 7=蝙蝠标记 8=星辉 9=太阳光芒 10=金属拨杆 11=猫爪印 12=镜面光泽，对照轮回/春天/冬天/时间/塔罗牌/王国/吸血鬼/星空/潮汐/工业化/猫2/液体金属.py）
    int   sliderStyle = 0;            // 滑动条绘制（内部 0 基：0=默认 1=霓虹细轨 2=竖柄霓虹 3=春意描边 4=像素霓虹 5=圆润 6=值-圆柄 7=值-分段）
                                      // 7..10 = 「中间带值」4 模板（游戏ID 8..11：值-圆柄/分段/霓虹/大圆），值文字整框居中
                                      // 游戏ID：0=跟随 1=系统默认 2..11 对应上列；见 StyleTpl.h slider。填充统一 accent→accent2 渐变
    int   ringStyle = 0;              // 环形进度绘制（0=系统默认进度环 1=加载环；对照 pctl::drawCircularProgress；「圆形的单独模板」）
    int   splitterStyle = 0;          // 分割线绘制（0=默认胶囊 1=细线 2=双线 3=点状 4=渐变，参考滑动条风格；SplitterSystem.draw 按此分支）
    int   ballStyle = 0;              // 悬浮球绘制（内部 0基渲染值：0=默认圆形 1=方形（圆角随 radiusScale）2..3=「特别绘制」2 模板）
                                      // 3..4 = 「特别绘制」2 模板（游戏ID 3..4：玻璃/渐变）
                                      // 游戏ID：0=跟随 1=系统默认（圆形）2=方形 3..4 对应上列；见 StyleTpl.h ball
    int   orbStyle = 0;               // 环形菜单悬浮球绘制（内部 0 基：0=系统默认甜甜圈；见 StyleTpl.h orb）
    int   scrollbarStyle = 2;         // 滚动条绘制模板（默认胶囊·无按钮；内部 0 基渲染值：0=系统默认细轨 1=胶囊·带上下按钮 2=胶囊·无按钮；
                                      // 游戏ID：0=系统跟随 1=系统默认 2=胶囊带按钮 3=胶囊无按钮，见 StyleTpl.h scrollbar；
                                      // RegionSystem 按此单源取轨道宽度/按钮，并据此为内容自动让位 contentW）
    int   btnStyle = 0;               // 按钮绘制模板（内部 0基渲染值：0=系统默认 1=方形 2=圆润）
                                      // 游戏ID：0=系统跟随 1=系统默认 2=方形 3=圆润（内部=ID-1，见 StyleTpl.h）
    int   checkStyle = 0;             // 复选框勾绘制模板（内部 0基：0=系统默认（原折线勾）1=参考帧勾）
                                      // 游戏ID：0=系统跟随 1=系统默认 2=参考帧勾（见 StyleTpl.h check）
    int   dropdownStyle = 0;          // 下拉按钮绘制模板（内部 0基：0=系统默认（单块+三角）1=圆角胶囊 2=空心描边）          // 下拉按钮绘制模板（内部 0基：0=系统默认（单块+三角）1=圆角胶囊 2=空心描边）
                                      // 游戏ID：0=系统跟随 1=系统默认 2=圆角胶囊 3=空心描边（见 StyleTpl.h dropdown）
                                      // DropdownSystem 按此单源分支；扩展代码禁止自绘下拉按钮。
    // 「其余控件」绘制模板（区域⑤ 行尾下拉写回；当前均单一样式，体系预留：新变体只加常量、不改旧号）
    int   tabStyle = 0;               // 页签项（pctl::drawTabItem）游戏ID：0=跟随 1=系统默认
    int   sideStyle = 0;              // 侧栏项（pctl::drawSideItem）
    int   segStyle = 0;               // 分段按钮（pctl::drawSegItem）
    int   stepperStyle = 0;           // 计数器（pctl::drawStepper）
    int   inputStyle = 0;             // 输入框（wctl::drawInput）
    int   progressStyle = 0;          // 条形进度（wctl::drawProgress 单源分发）：内部 0=默认胶囊 1..3=「特别绘制」3 模板
                                      // 游戏ID：0=跟随 1=系统默认 2..4 对应上列（分段/霓虹/斜纹）；见 StyleTpl.h progress

    // ---- 文本系统兜底（系统派发：字体行高超出控件可用高 → 自动等比缩小）----
    // 由 wctl::uiTextFit 单一实现消费；wctl/pctl 全部文本原语统一走它。
    bool  textAutoFit    = true;      // 文本超界自动缩小总开关（关 = 按原样绘制，可能超界）
    bool  textAutoFitLog = true;      // 自动缩小时在终端报告"哪里字体超了、系统已暴力兜底"
    float uiScaleUser = 1.0f;         // 用户页面缩放档位（0.8=80% ~ 1.5=150%，滑条松手提交；乘进 scale_，主界面/悬浮窗/字号/悬浮球全等比跟随）
    // ---- 生效倍率（唯一读入口）----
    // 不做「屏幕装不下就降档」：缩放要多大给多大，窗口允许一直放大到铺满屏幕；
    // 超出屏幕的部分由 LayerStack 的可见性钳制把窗口矩形压回屏内（内容按实际
    // w/h 重排），保证「绘制永远不出屏幕」而不是「提前封顶」。
    static constexpr float kUiScaleMin = 0.8f;   // 用户档位下限（滑条同源）
    static constexpr float kUiScaleMax = 1.5f;   // 用户档位上限
    float uiScaleEff() const {
        float v = uiScaleUser;
        if (v < kUiScaleMin) v = kUiScaleMin;
        if (v > kUiScaleMax) v = kUiScaleMax;
        // P3.6：乘 DPI 倍率（AppWindow 帧首从 Window::dpiScale 同步；96dpi = 1.0 时与原值一致）
        return v * dpiScale;
    }
    bool  circGrad = true;            // 圆形进度条渐变色（开=沿弧 accent→accent2 渐变，关=纯 accent）
    // 画质档位不在这里：src/core/config/FpsQualityApi.hpp 的
    // wx::shared::quality 是唯一真源（两档状态 + 钳制 + 尺寸派生）。
    // 渲染系统按它给设备下发离屏光栅像素尺寸，布局逻辑尺寸恒定。
    // ---- 多线程渲染（进程级 RenderThread 单例，帧末生效） ----
    // 0=单线程直通（计算+渲染同线程，最稳）
    // 1=双线程：计算线程（事件/逻辑/录制）+ 渲染线程（回放+present）
    // 2=四线程：双线程 + 2 工作线程（可并行 CPU 密集段）
    // 3=全部线程：双线程 + (硬件核心-2) 工作线程
    // dirty 电平语义：主题工作室置位 → main 帧末
    // pause 段内 configure 生效（排空管线后切换，无半途帧）
    int   threadMode = 0;
    bool  threadModeDirty = false;

    // ---- 应用窗口外壳形态（唯一状态源）----
    // 底层两字段：windowFrame=0 系统装饰 / 1 无系统装饰；windowNoBar 决定是否画引擎顶栏。
    // 对外只暴露 frameMode()/setFrameMode() 三档映射，页面与处理器不再各写一份。
    // 切换由 AppWindow 在帧边界调 Window::setDecorated 运行期改 GLFW_DECORATED
    // （GLFW 3.3+ 支持）：窗口与 GL 上下文全程不销毁重建，嵌入式 3D 世界
    // 持有的宿主窗口句柄与 GL 资源始终有效 → 进世界后切换不再崩/卡死。
    int   windowFrame = 0;
    // 0 = win边框（系统原生标题栏）
    // 1 = 完全无边框（无系统装饰 + 不画引擎顶栏）
    // 2 = 引擎边框（无系统装饰 + AppWindow 自绘 - 口 X/标题）
    int frameMode() const {
        return windowFrame == 0 ? 0 : (windowNoBar ? 1 : 2);
    }
    void setFrameMode(int mode) {
        windowFrame = (mode == 0) ? 0 : 1;
        windowNoBar = (mode == 1);
    }
    // 自绘标题栏占位高（逻辑像素）：由 AppWindow 按当前 scale 写入，
    // MainUI 布局整体下移让位（单源：只有这里定义"内容从哪里开始"）；
    // 0 = 系统边框模式（内容从 0 开始，与原行为完全一致）
    float appTitleBarH = 0.0f;

    // ---- 双模式（F2 调试窗「双模式」页 · 标记模式）----
    // 0 = 游戏模式，1 = 3d模式（默认游戏模式）。
    int dualModeMark = 0;

    // ---- 应用窗口圆润值（其他页「应用窗口」区滑条；自绘模式下落地）----
    // 0 = 直角，1 = 默认（= WINDOW_ROUND_BASE 逻辑像素 = 16px），WINDOW_ROUND_MAX = 极圆（128px）。
    // AppWindow 帧内把无边框窗口外角按此圆角（×基准×物理/逻辑比）：
    //   GL 后端 = 引擎 SDF 圆角遮罩（present 乘 alpha + DWM 逐像素合成）→ 任意半径都带矢量抗锯齿；
    //   VK 后端 = 平台层窗圆角兜底（Win11 DWM 圆角偏好 / Win10 区域）。
    // 随应用快照迁移（切换/重启后保持）。
    float windowRound = 1.0f;
    static constexpr float WINDOW_ROUND_BASE = 16.0f;  // 圆润值 1.0 对应的逻辑像素半径
    static constexpr float WINDOW_ROUND_MAX  = 8.0f;   // 滑条上限（8.0 × 16 = 128px）

    // ---- 全屏（F11）隐藏顶部 UI（其他页「应用窗口」区开关）----
    // 开启后：F11 全屏状态下自绘标题栏（- □ X）让位为 0 → 内容铺满整屏，
    // 顶部不再压着一层 UI。仅无边框自绘模式有意义（系统边框模式本就无自绘顶栏）。
    // 随应用快照迁移；一开一关即时生效（AppWindow 每帧同步 appTitleBarH）。
    bool fullscreenHideBar = false;

    // ---- 自绘模式下隐藏引擎标题栏（「无边框」外观）----
    // true = 自绘模式也不画顶部标题栏（内容从 0 开始），用于「无边框」窗口形态；
    // 与 windowFrame 一起随应用快照迁移；appBarH 每帧读取，开关即时生效。
    bool windowNoBar = false;

    bool  rememberLayout = false;     // 悬浮窗布局记忆总开关（默认关：启动不恢复、退出不保存，悬浮窗统统默认关闭；
                                      // 仅代码显式开启时 layout.json 读写生效——重启后自动开窗属极少需求）

    // ---- 运行时统计（主循环每秒采样写入，调试窗读取展示） ----
    unsigned frameId = 0;       // 帧号（WindowManager::handleInput 帧首自增；
                                // 调试/录制序号用。周期相位请走真实时间 dt，勿用帧号）
    int fps = 0;                  // 每秒帧率（参考 g_fps）
    float frameMs = 0.0f;         // 本帧耗时（毫秒，主循环实测）
    float frameMsHist[64] = {};   // 帧耗时历史（环形缓冲，调试窗性能页曲线）
    int frameMsHead = 0;          // 环形写指针
    int frameMsCount = 0;         // 已积累样本数（≤64，均值只算已写入部分）

    // ---- 输入/主界面状态镜像（调试窗「输入」页展示；WindowManager/MainUI 每帧写入单源） ----
    float mouseX = 0, mouseY = 0; // 最近鼠标位置（屏幕像素，参考 GetCursorPos）
    int mainTabSel = 0;           // 主界面当前标签页（参考 g_tabSel）
    // 正在渲染的窗口 id（-1 = 不在窗口渲染期）：控件绘制时据此登记
    // 「按下要交给控件的抓取区」（wctl::grab），触摸仲裁靠它区分控件拖动 / 容器滚动
    int renderWinId = -1;
    

    // ---- 派生视觉参数（全引擎唯一计算点，公式对照参考 ui_core.cpp，
    //      中档基准"厚度=1"已固化进常量；连续调节走 thicknessUser/radiusScaleUser） ----
    // 边框线宽：基准 1.0 逻辑像素 × 厚度百分比乘子 × 系统缩放
    float borderWidth()  const { return 1.0f * thicknessUser * scale; }
    // 阴影层数：多层叠层阴影的层数（中档基准 1+1）
    float shadowBlur()   const { return 2.0f; }
    // 阴影基准透明度（0-1）：中档基准 30/255 × 阴影强度
    float shadowAlpha()  const { return (30.0f / 255.0f) * shadowStrength; }
    // 圆角系数：中档基准 1.0 × 圆润强度，所有圆角 = 基准值 × 该系数
    float radiusScale()  const { return radiusScaleUser; }
    // 页面基准缩放：逻辑高/600（下限 0.5）× 用户页面缩放倍率。
    // MainUI / GameHome / StartPage 三视图布局统一取此单源；快照重启时
    // 用旧尺寸调用一次即得旧 scale（悬浮窗 rescale 基准），不重复手算。
    float pageScale(int h) const {
        float base = (float)h / 600.0f;
        if (base < 0.5f) base = 0.5f;
        return base * uiScaleEff();   // 生效倍率（含系统兜底），不是用户档位
    }

    // ============================================================
    // ---- P3.6 / P3.7 / P3.8 末尾追加字段（字段只末尾追加；旧代码不感知） ----
    // P3.6 高 DPI 与安全区：dpiScale 来自 Window::dpiScale（WM_DPICHANGED 同步）；
    //      safe* = 安全区 inset（逻辑像素，Win 全 0；宿主内容区布局避开）
    float dpiScale = 1.0f;
    float safeL = 0.0f, safeT = 0.0f, safeR = 0.0f, safeB = 0.0f;
    // P3.7 生命周期：Pause 时置 true → AppWindow::frame 跳过渲染（事件泵与输入仍跑，等 Resume）
    bool  renderPaused = false;
    // P3.8 性能门限与超预算告警（AppWindow 每帧写；F2 性能页读）
    float frameBudgetMs = 0.0f;        // 本帧预算（按目标帧率派生；0 = 无预算/无上限）
    float segContentMs = 0.0f;         // 内容层 + 顶栏（prepareFrame 计入总帧时、不单列分项）
    float segFloatMs = 0.0f;           // 悬浮窗层（winMgr.frame）
    float segHudMs = 0.0f;             // HUD（焦点环/tooltip/toast/浮字）
    float segPresentMs = 0.0f;         // 后端 endFrame/present
    int   frameOverrunItem = 0;        // 最近一次超预算最慢分项：0 无 / 1 内容 / 2 悬浮窗 / 3 HUD / 4 字体烘焙 / 5 present
    int   frameOverrunCount = 0;       // 累计超预算帧数
    int   overdrawLayers = 0;          // 层叠粗估（内容 1 + 顶栏 + 可见悬浮窗数）
    float frameBudgetForceMs = 0.0f;   // 自测强制预算（--perftest；>0 时覆盖派生预算）
    float segFontMs = 0.0f;            // 字体烘焙段（bakeFontsIfNeeded）
    // ---- 末尾追加：悬浮窗边界夹取（WindowManager 拖窗/缩放、LayerStack 建窗兜底读）----
    // true（默认）= 按 winW/winH 当屏幕边界把窗夹回屏内 / 限最大尺寸；
    // false = 不夹（嵌入子窗「模拟底」：虚拟屏不是边界限制 → 窗口自由摆放；见 AppWindow::createEmbedded 置 false）
    bool  clampWindows = true;
};

// 旧全局单例 g_uiCtx：多应用架构后由 AppFwd.h 宏转发到当前应用的
// ctx 成员（每应用独立的尺寸/缩放/视觉参数，彻底分离）

} // namespace ui