#pragma once
// ============================================================
// Screen 骨架 · 数据模型（《设计-骨架爆改计划》§3.2 / 《UI骨架规范》§1 §4 §7）
//
// 层级：Screen（一页布局）→ Area（矩形视口）→ Strip（条带）/ Space（渲染内容）
// 本头只放纯数据（可序列化的部分）+ 单位/手势常量单源；运行时状态见 Screen.h。
// 契约：结构体字段只末尾追加（新字段加在末尾并写注释）；存档带 version + migrateScreen。
// ============================================================
#include "../../core/Math.h"
#include "../Units.h"
#include <string>
#include <vector>

namespace ui {
namespace screen {

using AreaId = int;
constexpr AreaId kAreaNone = -1;

// .layout 存档格式版本（读档先走 migrateScreen）
constexpr int kScreenLayoutVersion = 1;

// 分割方向（与设计文档 §8.2 例子一致）：
//   DIR_VERTICAL   = 竖线左右分（第一侧在左，第二侧在右）
//   DIR_HORIZONTAL = 横线上下分（第一侧在上，第二侧在下）
enum SplitDir { DIR_VERTICAL = 0, DIR_HORIZONTAL = 1 };

// 触屏热区（dp，常量单源，禁止散写数字）：分割线命中带宽 / 拖线抓取范围（§3 要求 ≥24dp）
constexpr Dp kSplitHitDp{ 24.0f };
// 单块最小占比（拖线夹取，防一侧被拖成 0 宽）
constexpr float kSplitMinRatio = 0.08f;
// 分割线视觉由系统分割器 SplitterSystem::drawSplitterVisual 唯一绘制（Screen 不自画）

// ---- 手势阈值（§7.1：长按 / 双击 / 拖拽启动阈值集中在输入系统一处；按平台在此分支）----
constexpr float kLongPressSec = 0.5f;           // 长按阈值（保留；分割线触屏拖拽已改为按下即起拖，不再等长按）
constexpr Dp    kGestureSlopDp{ 8.0f };         // 长按 / 双击的位移容差（逻辑像素）
constexpr float kDoubleClickSec = 0.30f;        // 双击间隔（秒）
constexpr float kMergeCollapseRatio = 0.04f;    // 拖线到边（≤4% 或 ≥96%）松手 = 合并两侧

// ---- 绘制尺寸 / 字号（dp 或逻辑像素；收口裸值：Screen 系统与内置 Space 只用这些常量）----
constexpr Dp    kStripPadDp{ 10.0f };           // 条带文字左右内边距
constexpr Dp    kFocusRingDp{ 2.0f };           // 键盘焦点环粗细
// 分割线拖线预览 / 合并预览的视觉常量归系统 SplitterSystem.cpp（唯一实现），ScreenTypes 不再持有
constexpr float kStripTitlePx = 12.5f;          // 条带标题字号（逻辑像素；wctl 内部 ×scale）
constexpr float kEmptyTextPx = 13.0f;           // 空区域提示字号
constexpr Dp    kFloatPadDp{ 6.0f };            // 悬浮窗内容区内边距

// ---- 分割线操作菜单（系统派发；菜单项操作码 = ScreenMenuOp）----
// 右键命中分割线 / 外缘留白 → 弹通用 ctxmenu 窗；菜单项全部「选中即直接触发」（无预览态）
enum ScreenMenuOp {
    kScreenOpNone = 0,
    kScreenOpSplitVertical = 1,    // 垂直分割：进入选区域态（点击/抬指选一个区域直接对半 50% 拆）
    kScreenOpSplitHorizontal = 2,  // 水平分割：进入选区域态（点击/抬指选一个区域直接对半 50% 拆）
    kScreenOpMergeSecond = 3,      // 向右合并 / 向下合并（横线时）：贴线两区域合并，第二侧并入第一侧
    kScreenOpMergeFirst = 4,       // 向左合并 / 向上合并（横线时）：贴线两区域合并，第一侧并入第二侧
    kScreenOpSwap = 5,             // 互换区域（分割线两侧子树对调）
};
constexpr float kSplitDefaultRatio = 0.5f;      // 选区域态拆分比例：固定对半 50%
// ---- 分割选区域态（垂直/水平分割 选中后进入）：移动/按住高亮指针所在区域，点击/抬指直接对半 50% 拆该区 ----
// 取消：光标模式 = 鼠标右键（不画按钮）；触屏模式 = 屏幕底部中间绘制的圆圈 × 按钮，按住它取消 ----
constexpr float kPlaceAreaAlpha = 0.14f;        // 目标区高亮填充透明度（accent）
constexpr float kPlaceEdgeAlpha = 0.85f;        // 目标区高亮描边透明度（accent）
constexpr Dp    kPlaceBorderDp{ 1.5f };         // 目标区高亮描边粗细（dp）
constexpr Dp    kPlaceCloseDp{ 56.0f };         // 触屏取消按钮（圆圈 + 中间 ×）直径（dp；够大好按）
constexpr Dp    kPlaceCancelBottomDp{ 28.0f };  // 触屏取消按钮距屏幕底边距离（dp；水平居中）
constexpr float kPlaceCrossW = 3.0f;            // 取消按钮 × 线宽（逻辑像素）
constexpr Dp    kAreaRadiusDp{ 10.0f };         // Area 面板圆角半径（dp；Screen 系统统一画，页面不自画）
// ---- 分割线新模式（工作/开发用，默认关；Screen.splitEditMode 开启才生效）----
constexpr Dp    kAreaGapDp{ 4.0f };             // Area 面板四边内缩留白（相邻面板间 = 2×gap，露出白底）
constexpr Dp    kEdgeNewSplitDp{ 12.0f };       // 屏幕外缘留白带宽度（右键 = 新建分割；单区域时即四周边缘）

// 条带：Area 边缘的固定厚度区域（header / toolbar / sidebar / statusbar / hud）
struct StripDef {
    std::string kind;        // 条带类型（语义名：header / toolbar / sidebar / statusbar / hud）
    int   align = 0;         // 0 上 1 下 2 左 3 右
    float size = 0.0f;       // 厚度（dp）
    std::string title;       // 可选文字（header / statusbar 显示）
    bool  visible = true;
};

struct AreaDef {
    int id = -1;
    std::string name;
    std::string spaceType;              // SpaceType::id（空 = 空页）
    std::vector<StripDef> strips;
};

// BSP 分割记录（序列化用；运行时树见 Screen.h 的 SplitNode）
// firstArea = 分割前的旧区域（留第一侧），secondArea = 拆出的新区域（第二侧）
struct SplitDef {
    int id = -1;
    int dir = DIR_VERTICAL;
    float ratio = 0.5f;                 // 第一侧占比 0..1
    int firstArea = -1;
    int secondArea = -1;
};

// 预留：2.2 共享顶点 / 边拓扑（运行时由 BSP 树派生为 Screen.edges / Screen.verts）
struct EdgeDef {
    std::string id;
    int a = -1;
    int b = -1;
    int dir = DIR_VERTICAL;
};

struct ScreenDef {
    int version = kScreenLayoutVersion;
    std::string id;
    std::vector<AreaDef> areas;
    std::vector<SplitDef> splits;
    std::vector<EdgeDef> edges;         // 末尾追加：2.2 拓扑预留（运行时拓扑见 Screen.edges）
};

// ---- 统一指针事件（《UI骨架规范》§7.1）----
// 阶段：Down / Move / Up / Cancel；hover 成对用 Enter / Leave（末尾追加，不改旧值）
enum PointerPhase {
    PointerDown = 0, PointerMove = 1, PointerUp = 2, PointerCancel = 3,
    PointerEnter = 4, PointerLeave = 5,
};

struct PointerEvent {
    int   id = 0;             // 指针 id（鼠标 = 0，触摸 = 触点 id + 1，多指各自独立）
    Vec2  pos;                // 屏幕绝对坐标 = 窗口客户区绝对坐标（逻辑像素；与 Input::mouse() 同一坐标系，非 Area 局部）
    int   button = 0;         // 0 主键 / 主触点
    int   phase = PointerDown;
    int   mods = 0;           // 1 Ctrl 2 Shift 4 Alt
    int   areaId = kAreaNone; // 来源宿主 Area（ScreenSystem 命中后填）
    float time = 0.0f;        // 事件时间（秒，宿主帧时钟）
    float scroll = 0.0f;      // 末尾追加：滚轮 / 缩放增量（仅 wheel 回调有意义）
    int   pointerType = 0;    // 末尾追加：0 鼠标 / 1 触摸
    int   fingerCount = 1;    // 末尾追加：当前同时按下的触点数（多指并发）
    Vec2  local;              // 末尾追加：相对命中 Area.content 左上角的局部坐标（系统换算后填）
    int   host = 0;           // 末尾追加：来源宿主 id（0 = 底内容层；>0 = 悬浮窗实例 id）
};

// 键盘焦点链 · Space 内可聚焦控件（P3.1；由 SpaceType::collectFocus 填写，FocusManager 统一收集）
struct FocusEntry {
    std::string id;           // Space 内唯一（如 "props.grid" / "view3d"）
    std::string label;        // 显示 / 日志名（如「显示网格」）
    Rect rect;                // 控件矩形：屏幕绝对坐标（窗口客户区逻辑像素；与 PointerEvent.pos 同口径）
    bool enabled = true;      // false = 暂不可聚焦（跳过）
};

} // namespace screen
} // namespace ui