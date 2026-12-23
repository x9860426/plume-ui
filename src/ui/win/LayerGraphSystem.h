// AI生成
#pragma once
// ============================================================
// 层级图系统（F2 → 层级页）：横排序布局
//
//   → 从左到右一排栏目（每栏内部竖排行）：
//   ┌警告隐藏─┐┌软件隐藏─┐┌────正在使用层级────┐┌当前使用底┐┌底1┐┌底2┐…
//   │1 警告弹窗││  （缺少） ││ 警告层级            ││sandbox·当前││…  ││…  │
//   │  警告 #2││          ││  1 警告弹窗   #2   ││content:…   ││   ││   │
//   │         ││          ││ 软件层级            ││ 游戏菜单#3 ││   ││   │
//   │         ││          ││  3 开发工具条 #1   ││ · 隐藏     ││   ││   │
//   │         ││          ││ 底层级悬浮窗        ││ 2 窗        ││   ││   │
//   │         ││          ││ 底层级 底级·content ││            ││   ││   │
//   └─────────┘└──────────┘└────────────────────┘└────────────┘└───┘└───┘
//
// 口径（2026-11-20 用户定版，四分法）：
//   · 栏目横排（原话「横排序不要竖的」「警告隐藏|软件隐藏（缺少）|正在使用层级|
//     当前使用底（固定第一位，换底快速更新）|（横排序）底1....」）：
//     警告隐藏 / 软件隐藏 / 正在使用层级 / 当前使用底 / 其余底…；
//     当前底固定排第一位，数据每帧重建，换底下一帧即刷新；空栏标「缺少」；
//     每行带栈序号（1 = 该层最底，越大越靠上）。
//   · 「正在使用层级」栏内四组，一组对一个渲染层（禁止再把中间两层合并）：
//       警告层级     = LAYER_GLOBAL(3)
//       软件层级     = LAYER_DEV(2)      工具窗
//       底层级悬浮窗 = LAYER_PLAYER(1)   绑定底的悬浮窗（切底整组隐藏）
//       底层级       = LAYER_SCENE(0)    底图/底页本身
//     SCENE 从不放窗口实例，底页那一行由 buildLayerPage 合成
//     「底级 · content:<当前底>」，否则该组永远「本层无窗口」。
//   · 每行只看三件事：层级 / 悬浮窗ID（注册id #实例号）/ 是否隐藏（显示·隐藏·未打开）；
//     不画异常判断，不画尺寸与所属底参数。
// ============================================================
#include <string>
#include <vector>
#include "WinCommon.h"

namespace ui {

class WindowInstance;   // 只按引用使用（定义在 LayerStack，cpp 内可见）
struct SandboxHandle;   // 只按引用使用（定义在 SandboxSystem.h）

// ---- 窗口行 ----
struct LayerGraphRow {
    int id = 0;               // 实例号
    int order = 0;            // 栈序（1 = 该层最底，越大越靠上）
    std::string nickname;     // 昵称（窗口标题）
    std::string regId;        // 注册表逻辑名（cfg->id）
    int layer = 2;            // 0=SCENE 1=PLAYER 2=DEV 3=GLOBAL
    std::string layerName;    // 层名文字（警告 / 工具 / 玩家 / 底）
    std::string base;         // 打开时所在底页（右栏按它归到对应底；仅分组用，不上行绘制）
    std::string state;        // 显示 / 隐藏 / 未打开
    std::string intro;        // 介绍（怎么打开 / 怎么关；来自 WindowConfig::intro）
    std::string params;       // 参数（可拖/可缩/默认尺寸/关闭方式，配置推导）
    bool active = true;
    bool shown = true;
};

// ---- 底页牌（右栏；一底一牌，注册几个画几个） ----
struct LayerGraphBase {
    std::string name;                    // 底页名
    std::string baseId;                  // 底ID（content:<name>）
    bool current = false;                // 是否当前底
    std::vector<LayerGraphRow> windows;   // 绑定到该底的悬浮窗（显示/隐藏全列）
};

struct LayerGraphPage {
    std::vector<LayerGraphRow> shown;       // 「正在使用层级」栏（按层分组渲染）
    std::vector<LayerGraphRow> hiddenWarn;  // 「警告隐藏」栏（GLOBAL 层没显示的）
    std::vector<LayerGraphRow> hiddenSoft;  // 「软件隐藏」栏（DEV+PLAYER 层没显示的）
    std::vector<LayerGraphBase> bases;      // 底页栏：当前底固定第一位，其余按注册序横排
};

struct LayerGraphRequest {
    Rect viewRect;
    const char* id = "layergraph";
    float initZoom = 1.0f;
    float minZoom = 0.3f;
    float maxZoom = 2.0f;
};

class LayerGraphSystem {
public:
    void render(RenderDevice* dev, WindowInstance& win, const LayerGraphPage& page,
                const LayerGraphRequest& req, float alpha = 1.0f);

    // 单栏平铺页（2026-12-13）：F2 →「游戏渲染层级」用。
    // 一张卡 + 若干行，走同一套沙盘（可缩放/平移）+ 同一套行卡，与层级页同感；
    // 行数据由调用方从 vx::worldLayerTable() 映射过来，这里不认识世界渲染。
    void renderFlat(RenderDevice* dev, WindowInstance& win, const char* title,
                    const std::vector<LayerGraphRow>& rows,
                    const LayerGraphRequest& req, float alpha = 1.0f);

    bool handlePress(WindowInstance& win, const Vec2& m);
    void handleDrag(WindowInstance& win, const Vec2& m);
    void endDrag();
    bool handleWheel(WindowInstance& win, const Vec2& m, float delta);
    void updateHover(WindowInstance& win, const Vec2& m);

    bool resetView(WindowInstance& win, const char* id = nullptr);

    // ---- 单行卡片绘制（跨面板复用：玩家侧「查看」面板截取同一套绘制）----
    // cell 屏幕像素矩形；z = 逻辑→屏幕倍率（含缩放）；fontZoom = 字号的世界倍率
    // （调试页传沙盘 zoom，普通悬浮窗传 1）；alpha 透传。
    void drawRowCard(RenderDevice* dev, const Rect& cell, const LayerGraphRow& r,
                     float z, float fontZoom, float alpha);

    // 行距 / 卡片高（逻辑像素）：面板排版要跟调试页一致就读这两个，别再写裸值
    static constexpr float rowPitch() { return 68.0f; }
    static constexpr float cellBox()  { return 64.0f; }

private:
    // 滑条拖动 → zoom（以视口中心锚定，经 SandboxSystem::setZoom）
    void applyZoomFromY(WindowInstance& win, float screenY);
    // 右侧 chrome（刷新/归位钮 + 竖向缩放滑条 + 百分比）：两个页签共用
    void drawZoomChrome(RenderDevice* dev, WindowInstance& win, const SandboxHandle& h,
                        const LayerGraphRequest& req, float alpha);

    const char* id_ = "layergraph";

    // 右侧 chrome 的渲染快照（命中侧拿不到 req，用上帧渲染写入的这段）——**按 win.id 各存一份**：
    //   同一帧可有多个窗口各画一张层级图（如 screen_demo 分割区里每区一个「调试」Space 内嵌窗），
    //   以前单份快照会被最后渲染的窗覆盖 → 其它窗的「刷/归/滑条」命中错位（点到别的区坐标）拖不动。
    struct ChromeSnap {
        int    winId = 0;
        std::string id;          // req.id（沙盘状态键）
        Rect   viewRect{};
        float  minZoom = 0.3f;
        float  maxZoom = 2.0f;
    };
    std::vector<ChromeSnap> chrome_;            // 按 win.id 线性查（窗口数量极少）
    ChromeSnap* chromeOf(int winId);
    int   zoomDragWin_ = 0;      // 正在拖滑条的窗口 id（0=无）
};

LayerGraphSystem& appLayerGraph();

} // namespace ui
