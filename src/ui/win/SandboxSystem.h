// AI生成
#pragma once
// 沙盘系统（重写版 2026-11-30）：世界几何、视图变换、网格、边界、原点、坐标轴的唯一实现。
//
// 坐标口径（全系统唯一，没有第二种）：
//   世界坐标以 (0,0) 为显示区中心；x 向右为正、向左为负；y 向下为正、向上为负。
//   有限世界 = [-W/2,W/2] × [-H/2,H/2]（W/H 由业务声明；0 = 该轴无限）。
//   无限世界：不设边界，网格铺满视口，靠 pan/zoom 移动（地图）；有限世界：成就系统/大表格这类固定画幅。
//   业务只声明世界与内容，禁止在页面里另写 zoom/pan/灰边/网格公式。
#include "WinCommon.h"
#include "WindowInstance.h"
#include <string>
#include <vector>

namespace ui {

// 滚轮缩放的系统默认档（全系统唯一默认值）：
//   system 派发 = 默认行为；业务要改倍率/改锚点/禁用，走 applyWheelZoom 或
//   SandboxRequest::wheelZoomStep 申请，不要在页面里自己乘 zoom。
static constexpr float kDefaultWheelZoomStep = 1.1f;

struct SandboxRequest {
    Rect viewRect;
    const char* id = "";
    float minZoom = 0.2f;          // 业务地板；系统按「全貌」再向下让位
    float maxZoom = 5.0f;
    float initZoom = 1.0f;
    bool  panEnabled = true;
    bool  zoomEnabled = true;
    bool  showGrid = true;
    bool  showZoomHud = true;
    float worldW = 0;              // 0 = 无限；>0 = 该轴世界边长（以 0 为中心对称）
    float worldH = 0;
    bool  showWorldBounds = true;  // 有限世界画世界底/压暗/红边界
    bool  wheelZooms = false;      // 历史字段（聚合初始化位序不能动）：滚轮缩放已统一由
                                   // 系统默认开启（见 SandboxState::wheelZoomOn），本字段不再参与判定；
                                   // 要禁用请调 applyWheelZoom(win, id, false)
    Color worldFill = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool  showOrigin = false;      // 画 (0,0) 十字 + x/y 轴方向（-x 左 / x 右 / -y 上 / y 下）
    bool  showAxes = true;         // 与 showOrigin 搭配：轴线是否贯穿视口
    // 滚轮缩放锚点：false = 鼠标位置（地图类，指哪缩哪）；true = 视口中心（沙盘类，
    // 缩放永远围绕 (0,0)，缩完 0,0 还在显示区中心 —— 用户口径 2026-11-30）。
    bool  zoomAtCenter = false;
    // 显示区白底（世界坐标矩形，size 0 = 不单独铺，退回 worldW/H 的世界矩形）。
    // 无限沙盘（世界 0）也必须有这块白底：它就是「显示区域」，不是世界边界。
    Rect  board{};
    // 每档滚轮倍率（追加字段，只能加在末尾）：0 = 用系统默认 kDefaultWheelZoomStep。
    // 想要更细腻/更粗暴的缩放节奏在这里声明，不要改 handleWheel 里的常量。
    float wheelZoomStep = 0.0f;
    // 自由平移（追加字段，只能加在末尾）：不按世界边钳 pan、缩到全貌也不强制居中。
    //   沙盘内嵌编辑画布用 —— 用户口径 2026-12-25：滑动就能平移沙盘视图，不被世界边夹住。
    bool  panFree = false;
};

struct SandboxHandle {
    bool  valid = false;
    int   winId = 0;
    const char* id = nullptr;
    Rect  viewRect;
    float zoom = 1.0f;
    Vec2  pan;                     // 世界坐标 (0,0) 的屏幕位置
    bool  panning = false;
    float worldW = 0, worldH = 0;
    bool  showWorldBounds = true;
    bool  showZoomHud = true;
};

struct SandboxNode {
    Vec2  world;
    const char* label = nullptr;
    int   mode = 0;                // 0 跟随缩放 / 1 固定屏幕尺寸 / 2 LOD
    int   colorMode = 0;
    float size = 28.0f;
    float lodHigh = 0.5f;
    float lodLow = 0.2f;
};

struct SandboxState {
    int winId = 0;
    std::string id;
    Rect viewRect;
    float zoom = 1.0f;
    Vec2 pan;
    float minZoom = 0.2f, maxZoom = 5.0f;
    bool panEnabled = true, zoomEnabled = true, showGrid = true;
    float worldW = 0, worldH = 0;
    bool showWorldBounds = true;
    bool wheelZooms = false;
    Color worldFill = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool showOrigin = false;
    bool showAxes = true;
    bool zoomAtCenter = false;     // 滚轮缩放围绕视口中心（沙盘类）
    // 滚轮缩放（系统默认开；业务可申请改档/改锚点/禁用）
    bool  wheelZoomOn = true;                        // false = 滚轮不缩放（退化为平移）
    float wheelZoomStep = kDefaultWheelZoomStep;     // 每档倍率
    Rect board;                    // 显示区白底（世界坐标）；size 0 = 不单独铺
    bool panFree = false;          // 自由平移：不钳 pan、全貌不强制居中（见 SandboxRequest::panFree）
    bool panning = false;
    Vec2 panDragOff;
    bool hover = false;
    bool inited = false;
    Vec2 lastViewPos;
    Vec2 lastViewSize;
    bool viewInited = false;
    bool outWarned = false;
    uint64_t frameStamp = 0;
    bool active = false;
};

class SandboxSystem {
public:
    SandboxHandle begin(RenderDevice* dev, WindowInstance& win, const SandboxRequest& req);
    void end(RenderDevice* dev, const SandboxHandle& h, float alpha);

    bool handleWheel(WindowInstance& win, const Vec2& m, float delta, bool ctrl, bool shift);
    // 滚轮缩放申请（业务唯一入口；不调用 = 用系统默认「光标缩放 + 1.1 档」）：
    //   enabled=false → 滚轮不再缩放（panEnabled 时退化为平移）
    //   step          → 每档倍率（<=0 视为默认 kDefaultWheelZoomStep）
    //   atCenter=true → 围绕视口中心缩（沙盘类）；false → 跟随光标（地图/画布类）
    bool applyWheelZoom(WindowInstance& win, const char* id, bool enabled,
                        float step = kDefaultWheelZoomStep, bool atCenter = false);
    // 查询某点所在沙盘的每档倍率（双指捏合用它换算档数，保持与滚轮同一口径）
    float wheelZoomStepAt(const WindowInstance& win, const Vec2& m) const;
    bool handlePress(WindowInstance& win, const Vec2& m, bool panModifier);
    void handleDrag(WindowInstance& win, const Vec2& m);
    void endDrag();
    void updateHover(WindowInstance& win, const Vec2& m);

    bool resetView(WindowInstance& win, const char* id);
    bool setZoom(WindowInstance& win, const char* id, float zoom);
    bool fitWorldRect(WindowInstance& win, const char* id,
                      const Vec2& worldPos, const Vec2& worldSize, float padPct = 0.92f);
    // 全貌单源：有限轴连同两端相对灰边一起装进视口并居中；无限轴不限制缩放。
    bool fitWorld(WindowInstance& win, const char* id, float padPct = 0.92f);
    // 把世界 (0,0) 放回视口中心（不动倍率）。布局/窗口变化后由调用方逐帧对齐用。
    bool centerWorldView(WindowInstance& win, const char* id);
    // 把**世界某一点**放到视口中心（不动倍率、不改缩放）：
    //   滚轮容器内嵌编辑拖容器自己的滚动条用 —— 只把视图沿内容范围挪，不重排、不缩放。
    //   centerWorldView 钉的是原点，容器画布不在原点用它就会被拽走，别混用。
    bool centerWorldPoint(WindowInstance& win, const char* id, const Vec2& worldCenter);

    void endFrame();
    void removeWindow(int winId);
    const SandboxState* find(int winId, const char* id) const;

    Vec2  worldToScreen(const SandboxHandle& h, const Vec2& world) const;
    // 只读视图（运行时页面等）：按「世界矩形完整装进视口」建一个 handle，
    // 不参与输入/持久状态；zoom↔像素的具体换算仍走本系统 worldScale。
    SandboxHandle makeFitView(const Rect& view, const Vec2& worldSize) const;    Rect  worldToScreenRect(const SandboxHandle& h, const Vec2& world,
                            const Vec2& worldSize) const;
    float worldToScreenSize(const SandboxHandle& h, float worldLen) const;
    const Rect& viewRect(const SandboxHandle& h) const;
    float nodeFontPx(const SandboxHandle& h, float worldPx) const;
    void drawNode(RenderDevice* dev, const SandboxHandle& h,
                  const SandboxNode& n, float alpha);

private:
    SandboxState* findOrCreate(WindowInstance& win, const char* id);
    void drawGrid(RenderDevice* dev, const SandboxState& st, float alpha);
    // 世界视觉分两层画（用户口径 2026-11-30：红线 < 白底 < 内容）：
    //   drawWorldEdge = 视口边缘灰 / 世界外压暗（最底）
    //   drawWorldFill = 世界白底 + 边界红线（压在轴线上，内容再压在它上面）
    void drawWorldEdge(RenderDevice* dev, const SandboxState& st, float alpha);
    void drawWorldFill(RenderDevice* dev, const SandboxState& st, float alpha);
    void drawOriginAxes(RenderDevice* dev, const SandboxState& st, float alpha);   // 轴线（最上层）
    std::vector<SandboxState> items_;
    uint64_t frame_ = 0;
};

} // namespace ui
