// AI生成
#pragma once
// ============================================================
// 触点绑定系统（系统派发：多指并发的唯一实现）
//
// 收编根源：世界页要「一根手指推摇杆走、另一根手指滑画面转视角」，可平台层
// 只合成「一根主触点 = 鼠标」，第二根手指一落就切手势态 —— 谁要用多指，就
// 得自己直读触点表、自己存触点 id、自己判点按/拖动。同一套仲裁抄成几份，
// 后面「滚轮容器单指滚 / 沙盘双指缩放 / 外围单指拖窗」全都会各自再写一遍。
// 现在触点归属只在这里判一次：
//   ① 宿主每帧喂触点表：ui::g_touch.beginFrame(contacts, count);
//   ② 业务声明区域：     g_touch.declare(key, rect, priority);
//   ③ 业务读指针（只读）：const TouchPointer& p = g_touch.pointer(key);
//
// 系统自动做（扩展禁止自写）：
//   触点 ↔ 区域绑定（优先级高的先挑；一个触点只归一个区域，其余区域拿不到）、
//   按下 began / 抬起 ended / 拖动 moved / 点按 tap 判定、
//   触点消失即解绑、区域停用（矩形清空）即解绑且不结算点按、未续期区域帧末失活。
//
// 契约：
//   · key 是业务自定的整数，同一时刻唯一；同 key 跨帧续绑同一根手指。
//   · 矩形是逻辑坐标（与 WindowManager / RegionSystem 同一口径）。
//   · 优先级：叠在上面的小控件区（按钮/摇杆）给高值，整屏区给低值 —— 低值只能
//     捡高值没占的触点，所以「点按钮」永远不会顺带甩视角。
//   · 区域矩形在 beginFrame 之后声明，下一帧才参与绑定（几何逐帧稳定，感知不到）。
// ============================================================
#include "WinCommon.h"
#include <cstdint>
#include <vector>

namespace ui {

// 系统默认：最多同时跟踪的触点数（超出丢弃）
static constexpr int kTouchMaxContacts = 10;
// 系统默认：点按阈值（逻辑像素，系统内部乘 g_uiCtx.scale）。累计位移小于它 = 点按
static constexpr float kTouchTapSlop = 7.0f;
// 系统默认：伪触点 id。没有触摸设备时宿主用鼠标扮演「一根手指」走同一套逻辑
static constexpr unsigned long long kPseudoTouchId = ~0ull;
// 系统契约：**触点 id 一律非 0，0 是系统内部的「没绑定」哨兵**（TouchPointer::id /
// Zone::bound 都用 0 表示空闲）。平台侧的 id 不受这个约束 —— 安卓的 pointerId 就从
// 0 开始编号 —— 所以宿主入账时必须先偏移成非 0（AppWindow::touchContacts 统一做）。
// 不偏移的后果（安卓实测）：绑定写进去的是 0 → 下一帧被当成「没绑定」→ 每帧重新
// 绑定 → began 每帧为真、prev/pos 每帧重置 → 跟随摇杆圆心永远等于手指当前位置、
// 单指拖动 delta 恒 0（转不了视角）。
static constexpr unsigned long long kTouchIdOffset = 1;

// 触点（逻辑坐标）—— 宿主从平台窗口换算好再喂进来
struct TouchContact {
    std::uint64_t id = 0;
    Vec2 pos;
};

// 系统回填给业务的指针（只读快照，每帧刷新）
struct TouchPointer {
    bool  active = false;   // 本帧有触点绑在这个区域
    bool  began  = false;   // 本帧刚按下（开始绑定的那一帧）
    bool  ended  = false;   // 本帧刚抬起（只活一帧）
    bool  moved  = false;   // 自按下起累计位移超过阈值（= 拖动，不是点按）
    bool  tap    = false;   // 本帧启用「没拖过就抬起」= 点按
    Vec2  start;            // 按下位置
    Vec2  pos;              // 当前位置
    Vec2  prev;             // 上一帧位置
    Vec2  delta;            // pos - prev（本帧位移，拖动用）
    std::uint64_t id = 0;   // 绑定的触点 id（0 = 没绑定）

    void reset() {
        active = began = ended = moved = tap = false;
        start = pos = prev = delta = Vec2();
        id = 0;
    }
};

class TouchSystem {
public:
    // 宿主每帧一次：喂触点表（逻辑坐标）。触点为 0 根也要调（用来结算抬起）。
    void beginFrame(const TouchContact* contacts, int count);
    // 业务声明区域（每帧调用；不声明的区域本帧结束即失活）
    //   rect.size 任一轴 <= 0 → 视为停用：立刻解绑，且不结算点按
    void declare(int key, const Rect& rect, int priority = 0);
    // 读结果（未声明/未绑定 → 全 false 的静态空指针）
    const TouchPointer& pointer(int key) const;
    // 宿主每帧末一次：丢掉本帧未续期的区域
    void endFrame();
    // 整表清空（换应用/换内容页时可调，非必需）
    void clear();

    int  contactCount() const { return (int)contacts_.size(); }
    // 前两根触点的跨度（像素）；不足两根 = 0。双指缩放/平移取这一个口径
    float pinchSpan() const;

private:
    struct Zone {
        int  key = 0;
        Rect rect;
        int  priority = 0;
        std::uint64_t bound = 0;   // 绑定的触点 id（0 = 空闲）
        std::uint64_t stamp = 0;   // 本帧是否被声明续期
        TouchPointer p;
    };

    Zone*       findZone(int key);
    const Zone* findZone(int key) const;
    int         contactIndex(std::uint64_t id) const;
    void        assignFree();

    std::vector<Zone>         zones_;
    std::vector<TouchContact> contacts_;
    std::vector<int>          order_;      // 分配用的临时序（复用，不每帧分配）
    std::uint64_t             frame_ = 0;
    TouchPointer              none_;
};

// 进程级唯一实例（与 g_sliders / g_regions 同档：键是业务 key，不串页）
extern TouchSystem g_touch;

} // namespace ui
