// AI生成
#pragma once
// ============================================================
// 窗口配置表（零硬编码核心）
// 规范铁律：所有窗口由配置表声明，引擎不写死任何窗口类型。
// 新增窗口 = 追加一条 WINDOW_CONFIGS 条目 + 注册渲染处理器。
// 禁止任何 if(config->id == "xxx") 式分支。
// ============================================================
#include <cstdint>
#include <cstring>
#include <deque>

namespace ui {

// ====== 层级（渲染顺序：数字大的层画在上面） ======
// LayerStack 按此分层渲染/命中测试；配置表 layer 字段声明归属层。
// 对 Lua 暴露的编号（玩家心智模型）：
//   -1 = 玩家级（LAYER_PLAYER）
//    0 = 开发级（LAYER_DEV）
//    1 = 警告级（LAYER_GLOBAL）
enum LayerId {
    LAYER_SCENE  = 0,  // 场景底：游戏画面/主视图（最先绘制，不参与浮窗命中）
    LAYER_PLAYER = 1,  // 玩家级（Lua 插件悬浮窗）：绑定场景 context，
                        //   切场景整组隐藏、切回重现（显示/隐藏语义，非销毁，
                        //   实例/位置/状态全保留）；层内可叠放（bringToFront 有效），
                        //   但永远压不过开发级/警告级（层序硬保证）
    LAYER_DEV    = 2,  // 开发级：一般 Lua / 硬编码工具窗（当前大部分悬浮窗）
    LAYER_GLOBAL = 3,  // 警告级：全局警告，永远最上
    LAYER_COUNT  = 4,
};

// ====== 关闭策略 ======
enum ClosePolicy {
    CLOSE_BUTTON_ONLY   = 0,  // 仅关闭按钮/快捷键关闭
    CLOSE_OUTSIDE_CLICK = 1,  // 点击窗口外部也关闭（仅栈顶生效）
    CLOSE_MODAL         = 2,  // 模态：外部点击被遮罩吸收
};

// ====== 九宫格锚点（相对坐标系统：视口 X/Y 归一化 0~1，0.5 = 正中） ======
// 悬浮窗位置不再按窗口像素计算：位置 = relX/relY（归一化）绑定九宫格锚点，
// 窗口大小/分辨率/最大化变化时按相对坐标重排，拖拽结果也回写相对坐标。
// 锚点语义：relX/relY 表示「窗口上与锚点同名的那一点」在视口中的归一化位置。
//   例：ANCHOR_CENTER + (0.5,0.5) = 窗口中心钉在视口正中；
//       ANCHOR_TL    + (0.1,0.1) = 窗口左上角钉在视口 10%,10% 处。
enum GridAnchor : int {
    ANCHOR_TL     = 0,  // 左上角
    ANCHOR_TOP    = 1,  // 上（水平居中）
    ANCHOR_TR     = 2,  // 右上角
    ANCHOR_LEFT   = 3,  // 左（垂直居中）
    ANCHOR_CENTER = 4,  // 最中间
    ANCHOR_RIGHT  = 5,  // 右（垂直居中）
    ANCHOR_BL     = 6,  // 左下角
    ANCHOR_BOTTOM = 7,  // 下（水平居中）
    ANCHOR_BR     = 8,  // 右下角
    ANCHOR_FREE   = -1, // 申请制：沿用旧绝对像素定位（不参与相对重排）。
                        //   申请时必须就近写理由注释（对齐图片抗锯齿 opt-out 精神）
};

// ====== 窗口属性位标志（替代 FloatWinType 枚举） ======
enum WindowFlags : uint64_t {
    WIN_NONE            = 0,
    WIN_DRAGGABLE       = 1ULL << 0,   // 可拖拽（标题栏）
    WIN_RESIZABLE       = 1ULL << 1,   // 可缩放（右下角手柄）
    WIN_FLOATING        = 1ULL << 2,   // 悬浮窗样式（圆角+阴影+内边距）
    WIN_FULLSCREEN      = 1ULL << 3,   // 全屏
    WIN_TRANSPARENT     = 1ULL << 4,   // 透明背景（不画窗口底板，内容全自绘）
    WIN_NO_TITLE_BAR    = 1ULL << 5,   // 无标题栏
    WIN_AUTO_ZORDER     = 1ULL << 6,   // 聚焦即置顶
    WIN_CLICK_THROUGH   = 1ULL << 7,   // 点击穿透
    WIN_PINNED          = 1ULL << 8,   // 固定最上层（最后绘制）
    WIN_HAS_CLOSE       = 1ULL << 9,   // 显示关闭按钮
    WIN_HAS_PIN_TOP     = 1ULL << 10,  // 显示置顶按钮
    WIN_HAS_FIX_SIZE    = 1ULL << 11,  // 显示固定大小按钮
    WIN_HAS_FLOAT_BALL  = 1ULL << 12,  // 显示悬浮球按钮
    WIN_HAS_COLLAPSE    = 1ULL << 13,  // 显示折叠按钮
    WIN_MODAL           = 1ULL << 14,  // 模态窗口（带全屏遮罩，下方窗口不可交互）
    WIN_GAME_VIEW       = 1ULL << 15,  // 游戏画面窗口
    WIN_DOCK_HORIZONTAL = 1ULL << 16,  // 水平停靠窗口
    WIN_DOCK_VERTICAL   = 1ULL << 17,  // 垂直停靠窗口
    WIN_SIDE_TABS       = 1ULL << 18,  // 侧边标签栏
    WIN_NO_SCALE_SYNC   = 1ULL << 19,  // 窗口尺寸不跟随系统缩放
    WIN_MULTI_INSTANCE  = 1ULL << 20,  // 允许多实例（默认单例：已存在则置顶复显）
    WIN_BLOCK_BELOW     = 1ULL << 21,  // 拦截下层交互（不画遮罩）：露在屏上也算屏障，
                                       //   点它以外的空白与更低层的窗一律不吃点击
    WIN_PAGE_BOUND      = 1ULL << 22,  // 挂在底/页上的浮窗（声明式）：建窗才记 openedIn，
                                       //   换底跟着隐藏/重现、层级页归「底层级悬浮窗」。
                                       //   设置/跳转这类工具窗别声明这一位 = 常驻
    WIN_NO_FOCUS_RAISE  = 1ULL << 23,  // 聚焦不置顶：点它（含拖动/点它内部）= 照常响应，
                                       //   但不执行 bringToFront，层级完全由声明位决定。
                                       //   取色器/临时浮层这类「必须一直压在父窗上」的窗用它，
                                       //   别靠调用方手写「点外面别抬层级」
    // ---- 以下三位把「系统层认识业务名」换成声明（2026-11-26 收编）----
    WIN_EXCLUSIVE_PAGE  = 1ULL << 24,  // 整页独占：打开且没收成球时，隐藏游戏 HUD 与 WIN_HUD_PANEL 窗。
                                       //   系统只认这一位，不认 "mod_page" 这种名字
    WIN_HUD_PANEL       = 1ULL << 25,  // 常驻 HUD 一族（开发工具条）：独占页在场时被系统隐藏，
                                       //   页关掉由底页绑定(followContent)恢复，系统不替它置回 true
    WIN_CONTEXT_MENU    = 1ULL << 26,  // 右键上下文菜单：右键点空白时系统收起它（取最上面那枚），
                                       //   替代原来 findWindowByConfig("file_menu")
    // （原 WIN_CENTER_ON_OPEN 已删除：居中改由九宫格锚点 ANCHOR_CENTER
    //  在配置表声明——同一能力两套机制 = 残留半套，收编进锚点系统）
};

inline bool hasFlag(uint64_t flags, WindowFlags f) { return (flags & (uint64_t)f) != 0; }
inline uint64_t operator|(WindowFlags a, WindowFlags b) { return (uint64_t)a | (uint64_t)b; }

// ====== 四角独立圆角（规范：不强制四角统一，0 = 直角） =====
struct CornerRadii {
    float topLeft = 8.0f;
    float topRight = 8.0f;
    float bottomLeft = 8.0f;
    float bottomRight = 8.0f;
};

// ====== 窗口配置表条目 ======
struct WindowConfig {
    const char* id;             // 窗口逻辑名（snake_case，全局唯一）
    const char* title;          // 标题文字（UTF-8）
    uint64_t flags;             // WindowFlags 组合
    float defaultW, defaultH;   // 默认尺寸（逻辑像素，运行时乘 scale）
    float minW, minH;           // 最小尺寸（逻辑像素）
    int closePolicy;            // 关闭策略 ClosePolicy
    int contextId;              // 上下文ID（原子分组，切场景整组销毁）
    const char* handlerName;    // 渲染处理器名（注册表键，配置驱动分发）
    float overlayAlpha;         // 遮罩透明度 0~255（0=无遮罩可穿透，>0=全屏屏障）
    CornerRadii cornerRadii;    // 四角独立圆角（逻辑像素）
    int layer = LAYER_DEV;     // 归属层级 LayerId（渲染/命中顺序）
    // 点下层窗行为（规范 §2.4）：false=仅聚焦（bringToFront+消费事件）
    //                            true=穿透响应（聚焦且本次点击直达内部控件）
    bool clickThroughToFront = false;
    float titleBarH = 36.0f;    // 标题栏高度（逻辑像素；参考标准窗36、调试窗32）
    bool dynamicTitle = false;  // 动态标题：创建时追加 " #实例id"（多实例窗如"调试 #3"）
    float panelAlpha = 235.0f;  // 底板透明度 0~255（参考：标准235/设置230/调试240）
    float borderAlpha = 100.0f; // 外框描边透明度 0~255（参考：标准100/设置60；0=不画）
    // ---- 阴影参数（参考 DrawShadow(g,.., ShadowBlur()+N, ShadowAlpha()+M) 各窗差异） ----
    float shadowBlurAdd = 2.0f;   // 阴影层数加值（警告+3 / 设置+2 / 调试+2 / 停靠0）
    float shadowAlphaAdd = 20.0f; // 阴影透明度加值 0~255（警告+30 / 设置+20 / 调试+15）
    // ---- 标题栏细节（参考：警告标题14px@240 / 调试标题13px@245按钮20px） ----
    float titleBarAlpha = 240.0f; // 标题栏底透明度 0~255（标准240 / 调试245）
    float titleFontPx = 14.0f;    // 标题字号（逻辑像素：标准14 / 调试13）
    float titleBtnSize = 22.0f;   // 标题栏按钮边长（标准22 / 调试20）
    // ---- 相对坐标锚点（九宫格，见 GridAnchor）----
    // 契约（失败经验：聚合初始化插字段会整体错位）：新字段只能追加在末尾，
    // 禁止插入中间。默认 ANCHOR_TL（相对级联）；模态族显式声明 ANCHOR_CENTER；
    // ANCHOR_FREE = 申请制旧路径（绝对像素，rescale 按比例映射——旧行为）。
    int anchor = ANCHOR_TL;
    // 介绍文本（F2 层级页行内第三行）：一句话说明「怎么打开 / 怎么关」。
    // 只在层级页显示，不参与任何逻辑；留空则层级页退回展示参数行。
    const char* intro = nullptr;
};

// ====== 窗口配置表（新增窗口只需在此追加条目） ======
// 条目尾字段（位置初始化顺序）：clickThroughToFront, titleBarH, dynamicTitle,
//   panelAlpha, borderAlpha, shadowBlurAdd, shadowAlphaAdd,
//   titleBarAlpha, titleFontPx, titleBtnSize, anchor
inline const WindowConfig WINDOW_CONFIGS[] = {
    // ---- 开发级 LAYER_DEV（一般 Lua / 硬编码工具窗，当前大部分悬浮窗） ----

    // 主题工作室（原 FW_COLOR_CUSTOM；参考 fullRadius=12、阴影+2/+20、遮罩特判0）
    { "theme_studio", "主题工作室",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE |
      WIN_HAS_PIN_TOP | WIN_HAS_FIX_SIZE | WIN_HAS_FLOAT_BALL,
      480, 460, 300, 300, CLOSE_BUTTON_ONLY, 0, "handler_theme_studio", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },

    // 颜色选择器（原 FW_COLOR_PICKER；参考 minW/H=140/180 可缩很小、遮罩特判0）
    // 高度 470（原值）：三页签版式 —— 页签 24 + 内容区 + 底部当前色/之前色，
    // 主题色不再往页面下沿挤（它自己占「系统配色」一整页）
    { "color_picker", "颜色选择器",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE | WIN_PINNED | WIN_NO_FOCUS_RAISE,
      360, 470, 140, 240, CLOSE_BUTTON_ONLY, 0, "handler_color_picker", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },

    // 图片编辑器（模态，可整窗拖动，全屏遮罩，点击外部不关闭）
    { "image_editor", "图片编辑",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      620, 500, 620, 500, CLOSE_MODAL, 0, "handler_image_editor", 140,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 数字键盘（与调色板同构：独立悬浮窗 + 显示区 + 按键）
    { "keypad_numeric", "数字键盘",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE,
      320, 380, 200, 260, CLOSE_BUTTON_ONLY, 0, "handler_keypad_numeric", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },

    // 身份证输入器（0-9 / X / 退格；上限 18 位）
    { "keypad_idcard", "身份证输入器",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE,
      320, 320, 200, 240, CLOSE_BUTTON_ONLY, 0, "handler_keypad_idcard", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },

    // 设置面板（原 FW_SETTINGS；参考无标题栏，表单+底部确定/取消，整窗可拖）
    { "settings", "设置",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      420, 360, 300, 250, CLOSE_BUTTON_ONLY, 0, "handler_settings", 80,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },


    // 关于窗口（handler_about：与设置共用布局，变体由处理器名分派）
    { "about", "关于",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      420, 360, 300, 250, CLOSE_BUTTON_ONLY, 0, "handler_about", 80,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 警告窗口（原 FW_WARNING，全局最上层；参考阴影+3/+30、标题14px）
    { "warning", "警告",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_HAS_CLOSE | WIN_MODAL,
      360, 220, 200, 150, CLOSE_BUTTON_ONLY, 0, "handler_warning", 120,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 235.0f, 100.0f,
      3.0f, 30.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 退出确认（自注册，层级同警告模板 LAYER_GLOBAL；标题+感谢语+游玩时长+确认/取消）
    { "exit_confirm", "退出确认",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      440, 280, 440, 280, CLOSE_BUTTON_ONLY, 0, "handler_exit_confirm", 140,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 235.0f, 100.0f,
      3.0f, 30.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 未保存确认（文件内容标签按 X 关闭时弹：保存 / 不保存 / 取消；层级同警告模板）
    { "file_confirm", "未保存的修改",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      440, 220, 440, 220, CLOSE_BUTTON_ONLY, 0, "handler_file_confirm", 140,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 235.0f, 100.0f,
      3.0f, 30.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 页面改名（handler_page_rename）：【页面】页卡片「更多 → 重命名」打开。
    // 用户口径 2026-12-02：「重命名用注册独立重命名浮窗」——不再把输入条压进卡片名字区。
    // 正文 = 一行说明 + 输入框 + 一行错误提示（74 = 18+34+2+18 够放）；
    // 按钮行贴底 56，窗高 208 → 按钮 152..188，正文 66..140 不压按钮。
    { "page_rename", "重命名页面",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      420, 208, 420, 208, CLOSE_BUTTON_ONLY, 0, "handler_page_rename", 140,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 235.0f, 100.0f,
      3.0f, 30.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 页面删除确认（handler_page_delete）：卡片刻度「更多 → 删除」/「删除选中(N)」打开。
    // 删除按钮**连点两次**才执行（第一次只武装，文案变「再点一次，确认删除」）。
    { "page_delete", "删除页面",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      460, 236, 460, 236, CLOSE_BUTTON_ONLY, 0, "handler_page_delete", 140,
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 235.0f, 100.0f,
      3.0f, 30.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 图标选择（handler_icon_pick）：属性面板槽位【选…】打开，独立窗、绘制自成一版。
    // 页签【元件】【矢量图】：元件扫多个项目的图（assets/config/icon_roots.txt），
    // 矢量图给矢量形状 + 内置字形 png；选中即写回槽位并关窗。
    // 图标选择窗：**必须 PINNED**（最后绘制）。
    // 触发它的属性面板活在全屏独占页 mod_page 里（WIN_FULLSCREEN + WIN_EXCLUSIVE_PAGE），
    // 没 PINNED 的窗会被这层全屏页压在下面 —— 表现就是「点了【选…】没反应」。
    // 与 color_picker 同一套（它能在这页上正常弹出）：PINNED + NO_FOCUS_RAISE。
    { "icon_pick", "选择图标",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE | WIN_PINNED | WIN_NO_FOCUS_RAISE,
      640, 520, 420, 320, CLOSE_BUTTON_ONLY, 0, "handler_icon_pick", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 运行时页面窗（handler_ui_page）：脚本 ui.page(id) 打开，读 assets/ui/pages/<id>.lua。
    // 与背包(inv)同口径：WIN_TRANSPARENT + 无标题栏 → 系统不画阴影/底板/标题栏/边框，
    // 页面表里有什么元素就画什么，不额外套底；点窗外关闭（无 ✕，页面自己的 winbtns 由页面表决定）。
    // 只读展示：布局/绘制/命中与编辑器同源（wiLayoutResolve + wiDrawLayerContent）。
    { "ui_page", "页面",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR,
      960, 540, 320, 240, CLOSE_OUTSIDE_CLICK, 0, "handler_ui_page", 0,
      {12,12,12,12}, LAYER_GLOBAL, false, 0.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 文件操作上下文菜单（右键弹出）。申请 ANCHOR_FREE 的理由：必须弹在右键点处，
    // 不能按九宫格摆；落点由打开方走 pendingOpenAt 在建窗时钉死（主手册 §5.4）。
    // WIN_TRANSPARENT：系统不画底板，菜单底（可调的模组页背景色）与黑/白文字由通用菜单 ctxmenu 自绘，
    // 这样用户把「背景色」调成白时菜单就是白底黑字，不会出现系统白底板 + 白字看不清。
    // 注意：flags 里**不要**写 CLOSE_OUTSIDE_CLICK —— 它是 ClosePolicy 枚举值（=1），
    // 位或进 flags 会变成 WIN_RESIZABLE（1<<1 之外的 1 号位），菜单会长出缩放手柄。
    { "file_menu", "文件操作",
      WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR | WIN_CONTEXT_MENU,
      240, 312, 240, 312, CLOSE_OUTSIDE_CLICK, 0, "handler_file_menu", 60,
      {8,8,8,8}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_FREE, nullptr },

    // 同一个 handler 的第二份配置：右键落在**目录**上时少三项（没有「在 N 分割区域打开」）。
    // 用户口径：「如果是按文件夹右击：新建文件夹 新建文件 删除 重命名 复制 粘贴 打开
    //   复制相对路径 复制绝对路径」= 9 项。行高与 file_menu 一致（234/9 = 312/12 = 26）。
    { "file_menu_dir", "文件夹操作",
      WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR | WIN_CONTEXT_MENU,
      240, 234, 240, 234, CLOSE_OUTSIDE_CLICK, 0, "handler_file_menu", 60,
      {8,8,8,8}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_FREE, nullptr },

    // 页面卡片右键菜单（handler_page_menu）：7 项（ID 只读行 / 打开布局 / 重命名 / 复制一份 / 复制 ID / 多选 / 删除）。
    // 与 file_menu 同一套 ctxmenu 画法与命中；7 × 26 = 182 高。
    // ANCHOR_FREE 同理：必须弹在右键点处，落点走 pendingOpenAt。
    { "page_menu", "页面操作",
      WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR | WIN_CONTEXT_MENU,
      200, 182, 200, 182, CLOSE_OUTSIDE_CLICK, 0, "handler_page_menu", 60,
      {8,8,8,8}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_FREE, nullptr },

    // 侧边设置（原 FW_SETTINGS_SIDE 480×380；参考无标题栏，CLOSE_OUTSIDE_CLICK→遮罩80）
    { "side_settings", "侧边设置",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_SIDE_TABS,
      480, 380, 300, 250, CLOSE_OUTSIDE_CLICK, 0, "handler_side_settings", 80,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },

    // 水平停靠窗口（原 FW_DOCK LR；透明窗：侧栏按钮+内容面板全自绘 420×340）
    // 关闭按钮走主线统一按钮系统（矢量X），不再模块自绘
    { "dock_lr", "停靠-LR",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR |
      WIN_DOCK_HORIZONTAL | WIN_HAS_CLOSE,
      420, 340, 120, 80, CLOSE_BUTTON_ONLY, 0, "handler_dock", 0,
      {14,14,14,14}, LAYER_DEV, false, 36.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f },

    // 垂直停靠窗口（原 FW_DOCK TB）
    { "dock_tb", "停靠-TB",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_TRANSPARENT | WIN_NO_TITLE_BAR |
      WIN_DOCK_VERTICAL | WIN_HAS_CLOSE,
      420, 340, 80, 120, CLOSE_BUTTON_ONLY, 0, "handler_dock", 0,
      {14,14,14,14}, LAYER_DEV, false, 36.0f, false, 0.0f, 0.0f,
      0.0f, 0.0f, 240.0f, 14.0f, 22.0f },

    // 调试窗口（原 FW_DEBUG 可多实例；参考标题栏32高@245、标题13px、按钮20px、圆角8）
    { "debug", "调试",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE |
      WIN_HAS_COLLAPSE | WIN_HAS_FIX_SIZE | WIN_HAS_FLOAT_BALL | WIN_MULTI_INSTANCE,
      300, 280, 200, 150, CLOSE_BUTTON_ONLY, 0, "handler_debug", 0,
      {8,8,8,8}, LAYER_DEV, false, 32.0f, true, 240.0f, 100.0f,
      2.0f, 15.0f, 245.0f, 13.0f, 20.0f },

    // 分割器测试窗口（SplitterSystem 系统派发验收：垂直条 + 嵌套水平条）
    { "splitter_demo", "分割器测试",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE | WIN_HAS_FIX_SIZE,
      420, 320, 280, 220, CLOSE_BUTTON_ONLY, 0, "handler_splitter", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },

    // 沙盘测试窗口（SandboxSystem 系统派发验收：pan+zoom 无限画布）
    { "sandbox_demo", "沙盘测试",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE | WIN_HAS_FIX_SIZE,
      460, 360, 300, 240, CLOSE_BUTTON_ONLY, 0, "handler_sandbox", 0,
      {8,8,8,8}, LAYER_DEV, false, 32.0f, false, 235.0f, 100.0f,
      2.0f, 16.0f, 240.0f, 13.0f, 20.0f },

    // 悬浮球测试窗口（LayerStack 悬浮球系统派发验收：自带悬浮球按钮，
    // 可把窗口收成球；点击球再展开——「UI模板」页悬浮球点击即打开本窗）
    { "ball_demo", "悬浮球测试",
      WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE |
      WIN_HAS_FLOAT_BALL | WIN_HAS_FIX_SIZE,
      380, 300, 260, 200, CLOSE_BUTTON_ONLY, 0, "handler_ball_demo", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f },


    // 调试设置（F2；与「设置」同款侧边导航大窗 713×486，三页只读诊断）
    // 第四代这里是 kDebugVariant 的 430×320 小窗，用户口径要「跟设置差不多」，故取设置窗尺寸。
    { "debug_settings", "调试",
      WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_SIDE_TABS | WIN_HAS_CLOSE |
      WIN_DRAGGABLE | WIN_RESIZABLE,
      713, 486, 430, 320, CLOSE_BUTTON_ONLY, 0, "handler_debug_settings", 0,
      // 2026-11-20：F2 调试窗升到「警告层级」——它是维护入口，必须永远压在最上，
      // 否则被常驻 dev_panel 等开发窗盖住，第一次点页签只做「聚焦」不切换（用户：
      // 「切好像不更新」）。LAYER_GLOBAL 是层序最高的层，点击直达内容。
      {12,12,12,12}, LAYER_GLOBAL, false, 36.0f, false, 230.0f, 60.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER, u8"F2 开关；ESC 也可关" },
    { "base_copyright", "版权",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      520, 380, 400, 300, CLOSE_OUTSIDE_CLICK, 0, "handler_text_card", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 支持（底页「更多」的支持按钮打开；QQ/邮箱 + 微信/支付宝二维码）
    { "base_support", "支持",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      520, 470, 400, 400, CLOSE_OUTSIDE_CLICK, 0, "handler_text_card", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 公告（启动页右上角「公告」打开；暂无内容 → 只留标题卡片，高度收紧）
    { "base_notice", "公告",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      520, 150, 420, 150, CLOSE_OUTSIDE_CLICK, 0, "handler_text_card", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 下载（启动页右上角「下载」打开；渠道 + 安装说明）
    { "base_download", "下载",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      560, 380, 420, 320, CLOSE_OUTSIDE_CLICK, 0, "handler_text_card", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 开源协议（启动页「我已阅读并同意」入口打开；文字卡片，12 行）
    { "base_license", "开源协议",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      560, 500, 420, 360, CLOSE_OUTSIDE_CLICK, 0, "handler_text_card", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 言论规范（与开源协议同一行入口打开；文字卡片，10 行）
    { "base_speech", "言论规范",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_NO_TITLE_BAR | WIN_MODAL,
      560, 440, 420, 340, CLOSE_OUTSIDE_CLICK, 0, "handler_text_card", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // UI 引擎设置（底页「更多」的引擎设置按钮打开）
    // 窗口 chrome（标题栏 + 带底色/悬停的矢量 X）全部交引擎统一系统绘制
    { "ui_engine_settings", "UI引擎设置",
      WIN_DRAGGABLE | WIN_FLOATING | WIN_HAS_CLOSE | WIN_MODAL,
      760, 470, 480, 360, CLOSE_OUTSIDE_CLICK, 0, "handler_ui_engine", 120,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // 3D 倾斜页面（2D 模拟 3D；参考引擎 Plume-UI 移植）
    // 拖拽倾倒 / 方向键倾倒 / 松手回弹；逻辑更新走 handler update(win, dt)（宿主 dt）。
    { "tilt_page", "3D 倾斜页面",
      WIN_DRAGGABLE | WIN_TRANSPARENT | WIN_FLOATING | WIN_NO_TITLE_BAR |
      WIN_SIDE_TABS,
      520, 460, 420, 400, CLOSE_BUTTON_ONLY, 0, "handler_tilt_page", 0,
      {12,12,12,12}, LAYER_DEV, false, 36.0f, false, 235.0f, 100.0f,
      2.0f, 20.0f, 240.0f, 14.0f, 22.0f, ANCHOR_CENTER },

    // HUD 布局编辑器（hud_layout）随体素世界的 hud:hotbar 一并剥离（Plume-UI 移植）。

    };

inline const int WINDOW_CONFIG_COUNT = (int)(sizeof(WINDOW_CONFIGS) / sizeof(WINDOW_CONFIGS[0]));

// ====== 动态窗口配置注册（运行时新增窗口类型，零引擎改动） ======
// 场景：嵌入宿主按需注入窗口（如"关于宿主"窗），不动静态表。
// deque 持有：扩容不搬迁，返回的指针跨注册稳定（vector 会悬空）。
// 索引约定：静态表 0..WINDOW_CONFIG_COUNT-1，动态区紧接其后。
inline std::deque<WindowConfig> g_dynamicConfigs;

// 注册新窗口配置：id 与静态表/动态区重复返回 -1；成功返回全局索引
inline int RegisterWindowConfig(const WindowConfig& cfg) {
    if (!cfg.id || !cfg.id[0] || !cfg.handlerName || !cfg.handlerName[0]) return -1;
    for (int i = 0; i < WINDOW_CONFIG_COUNT; i++)
        if (strcmp(WINDOW_CONFIGS[i].id, cfg.id) == 0) return -1;
    for (const auto& d : g_dynamicConfigs)
        if (strcmp(d.id, cfg.id) == 0) return -1;
    g_dynamicConfigs.push_back(cfg);
    return WINDOW_CONFIG_COUNT + (int)g_dynamicConfigs.size() - 1;
}

// 按逻辑名查找配置表条目（静态表 + 动态区；返回 nullptr 表示不存在）
inline const WindowConfig* FindWindowConfig(const char* id) {
    for (int i = 0; i < WINDOW_CONFIG_COUNT; i++) {
        if (strcmp(WINDOW_CONFIGS[i].id, id) == 0) return &WINDOW_CONFIGS[i];
    }
    for (const auto& d : g_dynamicConfigs) {
        if (strcmp(d.id, id) == 0) return &d;
    }
    return nullptr;
}

// 按配置表索引查找（静态区 + 动态区统一索引空间）
inline const WindowConfig* FindWindowConfigByIndex(int idx) {
    if (idx < 0) return nullptr;
    if (idx < WINDOW_CONFIG_COUNT) return &WINDOW_CONFIGS[idx];
    int d = idx - WINDOW_CONFIG_COUNT;
    if (d < (int)g_dynamicConfigs.size()) return &g_dynamicConfigs[(size_t)d];
    return nullptr;
}

// 按配置名查配置表索引（返回 -1 表示不存在）
inline int FindWindowConfigIndex(const char* id) {
    for (int i = 0; i < WINDOW_CONFIG_COUNT; i++) {
        if (strcmp(WINDOW_CONFIGS[i].id, id) == 0) return i;
    }
    for (size_t i = 0; i < g_dynamicConfigs.size(); i++) {
        if (strcmp(g_dynamicConfigs[i].id, id) == 0)
            return WINDOW_CONFIG_COUNT + (int)i;
    }
    return -1;
}

} // namespace ui