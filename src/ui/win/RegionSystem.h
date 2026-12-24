// AI生成
#pragma once
// ============================================================
// 区域申请系统（规范核心重写：统一参数申请 + 系统派发）
//
// 扩展代码只做三件事：
//   1. RegionHandle h = regions.begin(dev, win, req);   // 申请区域+系统设裁剪
//   2. 在 h 内绘制内容（内容坐标可超出区域，系统自动裁剪；
//      纵向用 h.scrollY 平移；总高 > 区域高时系统自动生成滚动容器）
//   3. regions.end(dev, h, contentH);                   // 系统恢复裁剪+提交高度
//
// 系统自动处理（扩展代码禁止自写）：
//   滚轮滚动 / 滚动条绘制与拖拽 / 区域裁剪 / scrollY 维护与 clamp /
//   标签切换整组隐藏（非当前 tab 的区域不激活）/ 窗口缩放自适应
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"
#include "UiEngineContext.h"
#include <string>
#include <vector>

namespace ui {

// 区域申请请求：x/y 是**相对窗口左上角的屏幕像素**（系统内部直接 win.x + req.x，不再乘 scale）。
// 旧注释写「逻辑像素，系统乘 scale」与实现相反 —— 以实现为准（RegionSystem.cpp begin 的 view 计算）。
// 正确写法：win 内 40 逻辑像素处 → x = 40.0f * g_uiCtx.scale；w/h 同样是屏幕像素（要自己 ×scale）。
struct RegionRequest {
    float x = 0, y = 0;     // 相对窗口左上角的屏幕像素偏移
    float w = 0, h = 0;     // 申请的区域大小（屏幕像素）
    int tabId = 0;          // 所属标签（非当前标签时区域不激活）
    const char* id = "";    // 区域逻辑名（窗口内唯一，滚动状态按此续期复用）
    int axis = 0;           // 主轴：0=纵向（默认，旧行为不变）/ 1=横向（横栏标签这种「一行排开」）
    // ---- 双轴（axis=0 附加底部横向条；代码块/长行编辑器这类「横竖都能滚」的容器用）----
    float contentW = 0.0f;      // 横向内容宽（屏幕像素；>0 且超出可用宽 → 生成底部细轨；0 = 不做横向）
    bool reserveTrack = false;  // 本帧必留主轴轨道位（内容必然溢出）——避免首帧没留位、文字被条压住
    float barThick = 0.0f;      // 轨道厚度覆盖（逻辑像素；0 = 跟随滚动条模板；编辑器这类可要更细）
    // 不画滚动条：仍可滚（滚轮 / 内容拖动），但不留轨道位、不裁窄内容、不出条。
    // 用于「手指/鼠标拖动直接拖内容」的容器（背包格子、细分列这类要干净边界的版面）；
    // 留轨会把内容区裁窄，边缘格子（圆形按钮）就会被硬切一条。
    bool hideBar = false;
    // 只做裁剪的辅助区域（编辑器容器裁剪用）：不参与触摸的「区域滚动」拦截。
    // 否则编辑器里手指按在容器内会被当成区域滚内容，元素/滚动条都收不到按下（2026-12-25）。
    bool noInput = false;
};

// 系统返回的区域句柄（全部为屏幕绝对坐标）
struct RegionHandle {
    bool valid = false;
    int winId = 0;
    int regionSeq = 0;              // 区域序号（同窗口内递增）
    float clipX = 0, clipY = 0;     // 可视区起点（裁剪后）
    float clipW = 0, clipH = 0;     // 可视区大小
    float scrollY = 0;              // 当前滚动偏移（系统维护，绘制内容时用 clipY - scrollY 起排）
    float contentW = 0;             // 可用内容宽度（系统预留滚动条宽度后自动扣除）
    bool hasScrollbar = false;      // 本帧是否生成滚动条（内容超出自适应）
    int axis = 0;                   // 主轴（回填 req.axis）
    float scrollX = 0;              // 横向主轴偏移（axis=1 主轴，或 axis=0 的附加横条）
    bool hasXBar = false;           // 是否生成了底部横向条（axis=0 附加）
    float contentH = 0;             // 可用内容高度（扣除底部横条后）
};

// 区域持久状态（滚动位置跨帧保留；标签切换只是失活不删除）
struct RegionState {
    int winId = 0;
    std::string id;
    int tabId = 0;
    int seq = 0;                    // 窗口内分配序号
    Rect view;                      // 本帧视口（屏幕绝对）
    float scrollY = 0;
    float contentH = 0;             // 纵向：内容总高；横向（axis=1）：内容总宽
    bool active = false;            // 本帧是否激活（begin 续期）
    bool hasScrollbar = false;
    Rect scrollbarTrack;            // 滚动条轨道（屏幕绝对；带按钮模板时为中间段）
    Rect scrollbarSlider;           // 滚动条滑块
    Rect btnUp, btnDown;            // 两端箭头按钮（模板带按钮时有效；无按钮=零矩形）
    int hoverBtn = 0;               // 箭头按钮 hover：0=无 1=上 2=下
    int holdDir = 0;                // 箭头按钮长按连滚方向：0=无 +1=下 -1=上
    float holdNext = 0.0f;          // 下次连滚触发时刻（steady_clock 秒）
    bool hoverScrollbar = false;
    bool draggingScrollbar = false;
    float scrollbarDragOffY = 0;
    float contentW = 0;             // 可用内容宽（= view.w − 轨道预留；样式感知，供内容让位）
    uint64_t frameStamp = 0;
    // ---- 横向主轴（axis=1）：一行排开的容器（横栏标签、标签条…）----
    int axis = 0;
    float scrollX = 0;              // 横向偏移（clamp 到 0..contentH - view.w）
    float scrollbarDragOffX = 0;
    // ---- axis=0 的附加底部横条（长行不折行的编辑器用）----
    bool hasXBar = false;
    Rect trackX, sliderX;
    bool draggingScrollbarX = false;
    bool hoverScrollbarX = false;
    float wantContentW = 0.0f;      // 调用方给的横向内容宽（end 判溢出用）
    float barThick = 0.0f;          // 轨道厚度覆盖（逻辑像素；0 = 跟随滚动条模板单源）
    bool hideBar = false;           // 不画条（仍可滚；见 RegionRequest::hideBar）
    bool noInput = false;           // 只做裁剪、不参与触摸区域拦截（见 RegionRequest::noInput）
    int  parentSeq = -1;            // 嵌套裁剪：begin 时正开着的上一层区域（-1 = 顶层）；滚动条/命中都裁在祖先可视区里
};

class RegionSystem {
public:
    // 渲染期：申请区域并设置裁剪（begin 语义）
    RegionHandle begin(RenderDevice* dev, WindowInstance& win, const RegionRequest& req);
    // 渲染期：恢复裁剪并提交内容总高（end 语义；contentH > 视口高 → 自动滚动容器）
    void end(RenderDevice* dev, const RegionHandle& h, float contentH);

    // 交互期：滚轮（返回 true = 已消费）；horizHint = Shift 按下，把竖向区域的滚轮转成横向
    bool handleWheel(WindowInstance& win, const Vec2& m, float delta, bool horizHint = false);
    // 交互期：按下命中滚动条（返回 true = 已消费并进入拖拽）
    bool handlePress(WindowInstance& win, const Vec2& m);
    // 交互期：滚动条拖拽更新（拖拽中每帧调用）
    void handleDrag(WindowInstance& win, const Vec2& m);
    // 交互期：更新滚动条 hover 态
    void updateHover(WindowInstance& win, const Vec2& m);
    // 拖拽结束（统一复位；箭头按钮长按连滚一并停止）
    void endDrag() { for (auto& r : regions_) { r.draggingScrollbar = false; r.draggingScrollbarX = false; r.holdDir = 0; } }

    // 查询：模块内容回调用（读取区域内滚动偏移做命中测试）
    const RegionState* findRegion(int winId, const char* id) const;
    // 交互期：点落在哪个**激活**区域内（返回区域 id；不在任何区域返回 nullptr）。
    // 系统派发用：单指拖动滚内容 / 双指平移，都靠它区分「容器内部」与「外围空白」，
    // 业务代码不许自己维护一份「这块是不是容器」的矩形。
    const char* regionIdAt(int winId, const Vec2& m) const;
    float getScroll(int winId, const char* id) const;
    // 查询：横向容器（axis=1）的偏移；纵向区域返回 0
    float getScrollX(int winId, const char* id) const;
    // 查询：该区域系统让位后的可用内容宽（滚动条模板感知；未找到=0）
    float getContentW(int winId, const char* id) const;
    // 交互期：直接改滚动偏移（内容拖动/看图平移用；dx/dy 为内容位移，内部 clamp 到合法范围）
    void scrollBy(int winId, const char* id, float dx, float dy);

    // 渲染期：绘制某窗口全部激活区域的滚动条（窗口内容渲染完由系统调用）
    void renderScrollbars(RenderDevice* dev, WindowInstance& win, float alpha);

    // 帧末：未续期区域失活 + scrollY clamp
    void endFrame();
    // 窗口物理删除时清理其全部区域状态
    void removeWindow(int winId);

private:
    RegionState* findOrCreate(WindowInstance& win, const char* id);
    void layoutScrollbar(RegionState& r);
    void stepScroll(RegionState& r, int dir);   // 箭头按钮/滚轮单步滚动（clamp+重排）
    // ---- 嵌套区域（滚轮容器里再套滚轮容器）：祖先链（begin 时正开着的那层 seq）----
    //   滚动条的绘制裁剪 / 命中判定都要落在所有祖先区域可视区之内（外层滚出可视区 = 内层条不再画、不再收输入）。
    std::vector<int> openSeq_;                  // begin/end 配对栈（记录当前打开的区域 seq）
    bool pointInRegionView(const RegionState& r, const Vec2& m) const;
    Rect nestedVisibleClip(const RegionState& r) const;
    std::vector<RegionState> regions_;
    uint64_t frame_ = 0;
    int nextSeq_ = 1;
};

// 旧全局单例 g_regions：多应用架构后由 AppFwd.h 宏转发到当前应用的
// regions 成员（每应用独立区域滚动状态，彻底分离）

} // namespace ui