#pragma once
// ============================================================
// Screen 骨架 · 运行时（BSP 分割树 + 共享边/顶点拓扑 + Space 实例引用计数 +
//                        多指指针路由 + 布局序列化 + 共享窗口）
//
// 用法（3 步）：
//   1) 写一个 SpaceType 并 REGISTER_SPACE；
//   2) Screen scr; scr.bounds = 内容区矩形;
//      AreaId a = addArea(scr, 0, 0, w, h, "view.3d");
//      AreaId b = splitArea(scr, a, DIR_VERTICAL, 0.72f, "props");
//   3) 每帧 screenTick/screenUpdate/screenRender（或宿主自己代调 screenPointerEvent）。
// 拖分割线（虚线预览）/ 拖到边或双击线合并 / 拆分按钮 / 最大化按钮 / 触屏长按 /
// 裁剪 / 命中 / 存档全由本系统做；Space 内不写裁剪、不算分块矩形。
// ============================================================
#include "ScreenTypes.h"
#include "SpaceRegistry.h"
#include <string>
#include <vector>

namespace ui {
class RenderDevice;
class Input;
}

namespace ui {
namespace screen {

// BSP 节点：叶（area >= 0）或分割节点（area == -1，first / second 是子节点下标）
struct SplitNode {
    int   id = -1;          // 分割线 id（叶 = -1）
    int   area = -1;        // 叶：区域 id
    int   dir = DIR_VERTICAL;
    float ratio = 0.5f;     // 第一侧占比
    int   first = -1, second = -1;
    Rect  rect;             // 本节点分到的矩形（逻辑像素）
    Rect  bar;              // 分割线命中带（逻辑像素；宽度 = kSplitHitDp × scale）
};

// Space 实例：渲染内容与宿主解耦（§3.8）。refs = 绑定到本实例的宿主 Area 数：
//   共享模式关 → 每个 Area 一个 refs=1 的独立实例；共享模式开 → 多宿主指向同一实例（一份状态）。
struct SpaceInstance {
    int   id = 0;
    const SpaceType* type = nullptr;
    void* state = nullptr;
    int   refs = 0;         // 引用计数：最后一个宿主释放（refs 归零）才 shutdown
    bool  shared = false;   // 是否被共享绑定（≥2 宿主，或由共享模式绑定过）
};

// 运行时 Area（挂在 Screen.areas；state 由 SpaceType::init 创建、引用计数归零时 shutdown 释放）
struct Area {
    int   id = kAreaNone;
    std::string name;
    std::string spaceType;
    const SpaceType* space = nullptr;
    void* state = nullptr;              // = inst->state（缓存；共享实例时多宿主同值）
    std::vector<StripDef> strips;
    Rect  rect;                         // 完整矩形（含条带；逻辑像素）
    Rect  content;                      // 去掉条带后的内容矩形（Space::render 的视口）
    float scale = 1.0f;                 // 本帧 UI 缩放（screenUpdate / screenRender 前由系统写入）
    bool  visible = true;               // 单区最大化时其余 Area 为 false
    SpaceInstance* inst = nullptr;      // 末尾追加：所属 Space 实例（共享模式下多宿主指向同一实例）
};

// 共享顶点（相邻 Area 共用的边端点；同一坐标只存一份）
struct SharedVertex { float x = 0.0f, y = 0.0f; };

// 共享边：两相邻 Area 的分界线（端点 = Screen.verts 下标）——2.2 共享边/顶点拓扑
struct SharedEdge {
    int   id = -1;                      // = 产生它的分割线 id
    int   areaA = kAreaNone, areaB = kAreaNone;   // 第一侧 / 第二侧 Area
    int   dir = DIR_VERTICAL;
    int   v0 = -1, v1 = -1;             // 共享顶点下标
    float ratio = 0.5f;
};

// 单指针跨帧跟踪（多指并发：每根指针独立捕获 + 手势计时；index 按 id 查）
struct PointerTrack {
    int   id = 0;
    int   pointerType = 0;              // 0 鼠标 / 1 触摸
    bool  down = false;
    bool  present = false;              // 触摸触点表：本帧是否还在（新触点进来先置 true）
    Vec2  pos;
    Vec2  downPos;
    float downTime = 0.0f;
    int   pendingSplit = -1;            // 触屏：按在分割线热区，等长按计时起拖
    bool  longPressed = false;
    int   captureArea = kAreaNone;      // 按下命中的 Area（drag/release 成对送回）
    int   captureSplit = -1;            // 按下/长按命中的分割线（改比例 / 拖到边合并）
    float grab = 0.0f;                  // 按下点相对分割线中心的偏移（逻辑像素）
    int   lastSplit = -1;               // 上次按下的分割线（双击判定）
    float lastSplitTime = -10.0f;
    Vec2  lastSplitPos;
};

// Screen 运行时：def（可序列化数据）+ BSP 树 + Area 实例 + 拓扑 + 指针跟踪
struct Screen {
    ScreenDef def;
    std::vector<SplitNode> nodes;
    int   root = -1;
    std::vector<Area> areas;
    Rect  bounds;                 // 整页矩形（逻辑像素；内容层/宿主窗口客户区坐标系）
    float scale = 1.0f;           // 当前 UI 缩放
    int   maximized = kAreaNone;  // 单区最大化（kAreaNone = 无）
    std::vector<Rect> savedRects; // 最大化前各 Area 的矩形（还原用）
    // ---- 分割线拖拽 / 指针捕获态（主指针 id=0 的镜像；多指真值在 tracks 里）----
    int   dragSplit = -1;         // 正在拖的分割线 id（-1 = 空闲）
    float dragGrab = 0.0f;        // 按下点相对分割线中心的偏移（逻辑像素）
    int   hoverSplit = -1;        // 悬停的分割线 id
    int   captureArea = kAreaNone;// 指针捕获：按下命中谁，drag / release 就送回谁
    bool  layoutDirty = false;    // 比例被拖动 / 合并改过（宿主据此存盘）
    // ---- 诊断统计（日志/检查用）----
    int   drawCount = 0;          // 累计 screenRender 调用次数
    // ---- 以下为 P2.2 / P2.3 末尾追加字段 ----
    float timeSec = 0.0f;         // 宿主帧时钟累计（手势计时单源；screenTick 推进）
    std::vector<SharedVertex> verts;   // 共享顶点表
    std::vector<SharedEdge>   edges;   // 共享边拓扑（相邻 Area 分界）
    std::vector<PointerTrack> tracks;  // 多指指针跟踪（按 id）
    int   hoverArea = kAreaNone;  // 当前 hover 的 Area（Enter/Leave 成对用）
    int   focusArea = kAreaNone;  // P2 Area 级焦点兼容字段（P3.1 起由 ui::focus 统一管理，不再参与渲染；保留至 P4 API 分层清理）
    int   previewSplit = -1;      // 拖线预览：正在预览的分割线 id（-1 = 无）
    float previewRatio = 0.5f;    // 预览比例（0..1）
    bool  previewMerge = false;   // 预览「拖到边 → 松开合并」
    int   previewMergeArea = kAreaNone; // 预览将被吸收的 Area
    int   myHostId = 0;           // 宿主 id（0 = 底内容层；>0 = 悬浮窗实例 id；写进 PointerEvent.host）
};

// ---- 生命周期 ----
void   screenShutdown(Screen& scr);                          // 释放全部 Area 的实例引用并清空（引用计数归零才 shutdown）

// ---- 布局 API（《设计-骨架爆改计划》§8.2 对照表落点）----
AreaId addArea(Screen& scr, float x, float y, float w, float h, const char* spaceType);
AreaId splitArea(Screen& scr, AreaId target, int dir, float ratio, const char* spaceType); // 拆出新区，返回新 AreaId
bool   setSplitRatio(Screen& scr, int splitId, float ratio); // 夹到 [kSplitMinRatio, 1-kSplitMinRatio]
void   addStrip(Screen& scr, AreaId areaId, const StripDef& strip); // 条带（顶层菜单栏/状态栏类）
void   maximizeArea(Screen& scr, AreaId id);                 // 调一次最大化；再调一次还原
void   restoreMaximized(Screen& scr);
bool   mergeArea(Screen& scr, AreaId id);                    // 合并：把 id 并进相邻 Area（拖线到边 / 双击线收拢）
void   layoutScreen(Screen& scr, const Rect& bounds, float scale); // 按 BSP 树重算全部矩形 + 共享边/顶点拓扑
void   screenRebuildTopology(Screen& scr);                   // 由 BSP 树派生共享顶点 / 共享边
Area*  findArea(Screen& scr, AreaId id);
const Area* findArea(const Screen& scr, AreaId id);
const SplitNode* findSplit(const Screen& scr, int splitId);
const SplitDef*  findSplitDef(const Screen& scr, int splitId);
void   rebuildFromDef(Screen& scr);                          // 由 def（areas + splits）重建 BSP 树
Rect   screenStripRect(const Area& a, const StripDef& s, float scale); // 条带矩形（渲染/命中同一口径）

// ---- 序列化（.layout 文本；带 version + migrateScreen）----
bool saveScreenLayout(const Screen& scr, const std::string& relPath);
bool loadScreenLayout(Screen& scr, const std::string& relPath);
int  migrateScreen(ScreenDef& def, int fromVersion);         // 返回迁移后的版本号
// P3.4 用内存中的 ScreenDef 整体重建运行时（含 Space 实例重建；撤销合并快照用）。
// 保留调用前 bounds/scale；maximized ≠ kAreaNone 时重建后进入最大化态。
void applyScreenDef(Screen& scr, const ScreenDef& def, int maximized = -1);

// ---- 共享窗口（§3.8 共享模式开关 / 引用计数 / 多宿主）----
void  initAreaSpace(Area& a);                                // 给 Area 建独立 Space 实例（refs=1；查表找 SpaceType）
SpaceInstance* areaInstance(Area& a);
void  releaseAreaInstance(Area& a);                          // 引用计数 -1；归零才 shutdown + 回收实例
bool  bindShared(Area& host, Area& target);                  // 共享模式开：host 绑定 target 的同一实例（refs++，一份状态）
void  unshareArea(Area& host);                               // 共享模式关：host 拆成自己的独立实例
void  registerSharedHost(Screen& hostScr, AreaId hostArea);  // 登记共享宿主（悬浮窗 Area）：开时与主 Screen 同类型 Area 共用实例
void  unregisterSharedHost(Screen& hostScr, AreaId hostArea);
void  screenForgetSharedHost(Screen& scr);                   // 宿主 Screen 销毁时清掉登记（不改引用）
void  setPrimaryScreen(Screen* scr);                         // 登记主 Screen（底内容层；传 nullptr = 解除并让宿主拆回独立实例）
Screen* primaryScreen();
void  setSharedMode(bool on);                                // 共享模式开关（关 = 各宿主独立实例；开 = 同一实例同步渲染）
bool  sharedMode();
// 共享分支自动维护（splitArea / mergeArea / screenShutdown 内部自动调用；业务不直接调）
void  screenNotifyAreaCreated(Screen& scr, AreaId id);       // 新建同类型分支（底分支或悬浮窗分支）自动接入同类型共享实例并登记宿主
void  screenNotifyAreaRemoved(Screen& scr, AreaId id, const char* spaceType); // 被合并/移除的分支：摘宿主登记，曾绑它的宿主改绑其它同类型 Area
void  screenPrimaryGone(Screen& scr);                        // 主 Screen 关闭：宿主 boundArea 复位（引用随 releaseAreaInstance 递减）
// 渲染期改布局护栏（screenRender 进入/离开时置位；布局修改 API 检查到就报 [VIOLATION] 并拒绝修改）
void  screenSetRendering(bool on);
bool  screenIsRendering();
void  screenShareLog(const Screen& scr, const char* tag);    // 共享/拓扑诊断日志（检查证据）

// ---- 输入 / 渲染（统一指针路由 + 逐 Area 裁剪；P2.2/P2.3）----
// 单指针事件入口（悬浮窗宿主 / 外部宿主直接调；多指 = 多次调用，各自 id 独立捕获）
bool screenPointerEvent(Screen& scr, PointerEvent ev, float scale, float dt = 0.0f);
void screenTick(Screen& scr, float dt);                      // 推进手势时钟（长按计时 → 起拖）
// 底内容层适配器：鼠标/合成指针 + 可选触摸触点表；入口先判悬浮窗是否已消费/命中（层序优先）
// 防双派发：touchCount>0（触点表非空）时本帧跳过 id=0 合成鼠标指针，只走触点表（id = touchId+1）
bool screenUpdate(Screen& scr, Input& in, float scale, float dt,
                  const Vec2* touchPos = nullptr, const unsigned long long* touchIds = nullptr, int touchCount = 0);
void screenRender(Screen& scr, RenderDevice* dev, float scale);
void screenCollectText(Screen& scr, std::string& out);

// ---- 键盘焦点链（P2 Area 级 API — 兼容保留，勿在新代码使用）----
// P3.1 起键盘焦点由统一焦点管理器 ui::focus（src/ui/focus/FocusManager.h）接管：控件级遍历 + 跨悬浮窗 + 焦点环；
// KeyRouter 已不再绑定本组函数。保留期限：至 P4 API 分层清理批次删除（届时连同 screenRender 之外的调用点与 scr.focusArea 一并移除）。
bool focusStep(Screen& scr, int delta);   // [兼容·待删 P4] 在可见 Area 间移动焦点（旧 P2 Area 级）
bool focusStepActive(int delta);          // [兼容·待删 P4] 旧 P2 键盘热键表入口（现无绑定）

} // namespace screen
} // namespace ui