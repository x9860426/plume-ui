// AI生成
#pragma once
// ============================================================
// 滑动条系统（系统派发：统一收编「调一个 0..1 值」的滑条绘制与交互）
//
// 收编根源：之前每个页面各自持有「槽矩形 + 按住的是哪个 + 自己 clamp 值」，
// 同一个滑条被抄成好几套；设置页调透明度时又要在模组页手接 drag。
// 现在业务只做两件事：
//   1. render 期：g_sliders.draw(dev, win, req, alpha);   // 声明滑条 + 画
//   2. click/drag/release/hover 各转发一次（系统遍历判断命中与写值）
//
// 系统自动处理（扩展代码禁止自写）：
//   槽/填充/手柄绘制（走 wctl::drawSlider，风格随 g_uiCtx.sliderStyle）/
//   hover 态 / 按下即跳值 / 按住拖动跟随（鼠标移出槽也继续）/
//   值 clamp 到 0..1 / 写 target / 帧末未续期失活。
//
// 契约：id 在「同一窗口」内唯一（状态按 winId+id 跨帧续期）；
//       SliderRequest 聚合初始化，新字段只能追加到末尾。
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"
#include <string>
#include <vector>

namespace ui {

struct SliderRequest {
    Rect groove;                     // 槽矩形（屏幕绝对坐标，与 RegionSystem 一致）
    float value = 0.0f;              // 当前值 0..1（读取展示；拖动时业务值由 target 回写后再传）
    float* target = nullptr;         // 值落点：按下/拖动时系统直接写（null = 只画不响应）
    const char* id = "";             // 逻辑名（窗口内唯一，跨帧续期 hover/拖动）
    float zoom = 1.0f;               // 局部缩放场景（沙盘等）整体等比；默认 1
    bool disabled = false;           // 灰置：只画不响应（内部仍用系统绘制）
    int style = -1;                  // 本控件指定绘制风格（-1 = 跟随 g_uiCtx.sliderStyle）
};

struct SliderHandle {
    bool valid = false;              // 本帧是否命中登记成功
    bool hover = false;
    bool dragging = false;
    float t = 0.0f;                  // 系统算出的当前值（0..1）
};

class SliderSystem {
public:
    // 渲染期：登记一条滑条并画出（返回本帧状态，业务可拿去画值文字）
    SliderHandle draw(RenderDevice* dev, WindowInstance& win,
                      const SliderRequest& req, float alpha);

    // 交互期：按下（命中即接住拖动并写值；返回 true = 已消费）
    bool handlePress(WindowInstance& win, const Vec2& m);
    // 交互期：按住移动（只跟随正在拖的那条，鼠标移出槽也继续）
    bool handleDrag(WindowInstance& win, const Vec2& m);
    // 交互期：松开（清拖动，不清 hover）
    void handleRelease(WindowInstance& win, const Vec2& m);
    // 交互期：hover 更新（m = (-1e9,-1e9) 时自动全清）
    void updateHover(WindowInstance& win, const Vec2& m);

    // 帧末：未续期（frameStamp 停在旧帧）的条目失活、拖动态清零
    void endFrame();
    // 窗口物理删除时清理它的全部滑条状态
    void removeWindow(int winId);

    // 只读查询（交互期若业务需要当前值）
    float valueOf(int winId, const char* id) const;

    // 「哪一条正被按住」只归系统判定：业务别自己再拿矩形 hit 一遍
    //   （两边判定带不同 → 系统接住了拖动、业务却没置拖动标志，值会回弹）
    bool isActive(int winId, const char* id) const;
    const char* activeId(int winId) const;   // 该窗口没有在拖的返回 ""

private:
    struct Entry {
        int winId = 0;
        std::string id;
        Rect groove;
        float* target = nullptr;
        float zoom = 1.0f;
        bool disabled = false;
        bool hover = false;
        bool dragging = false;
        uint64_t frameStamp = 0;
        bool active = false;
    };
    Entry* findOrCreate(WindowInstance& win, const char* id);
    static void writeValue(Entry& e, const Vec2& m);
    std::vector<Entry> items_;
    uint64_t frame_ = 1;              // 本帧戳：draw 续期用，endFrame 后 +1
    int activeWin_ = 0;               // 当前按住的那一条（唯一）：窗口 + id，不存裸指针（vector 会重排）
    std::string activeKey_;
};

// 进程级唯一实例（与既有多应用架构隔离：状态键是 winId+id，不会串窗）
extern SliderSystem g_sliders;

} // namespace ui
