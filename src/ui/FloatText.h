#pragma once
// ============================================================
// 悬浮式文本（多条并发的屏幕浮字）—— 2026-12-14 新增
//
// 归属：**UI 引擎层**（`src/ui/FloatText.*`，编进 `ui_engine`）。
// 不写在沙盒/游戏业务（`src/app`、`src/game`）里：这是「屏幕文字」的通用能力，
// 主引擎 Plume-UI 与 Vastbox 都该用同一份；宿主（AppWindow）只负责调用与 collect 后的绘制。
//
// 与「浮层提示-下 / 浮层提示-中」（app/AppContent.h 的 showToast 系列）**分工不同**：
//   浮层提示：单条、覆盖式，只表达「刚才那件事办成了/没办成」；
//   悬浮式文本：多条并发，每条纹有自己的时间线参数，可在同一屏里同时看到
//                「刚出现的 / 停留中的 / 上移淡出中的」三种状态。
// 落位固定：屏幕高度 25% 处（文本胶囊中心线压在这条线上），向上平滑位移并淡出。
//
// 单源契约：
//   · 计时只读 ui::nowSec()（ui/win/UiTime.h），每条只存 born，不自己攒 dt；
//   · 生命周期与位移/透明度由本模块算，页面/业务不许自己再算一份；
//   · 绘制由宿主唯一一处 AppWindow::drawFloatTextOverlay 做，别的模块不许自画。
// ============================================================
#include <string>
#include <vector>

namespace ui {

// 一条悬浮式文本的时间线参数（秒 / 逻辑像素 / 比例）
// 默认值 = 用户 2026-12-14 定稿的「25% 线」口径：
//   不停留（hold=0）→ 从 25% 线立刻出发，上移 20% 屏高（25% → 距顶 5% 那条线），3 秒走完
//   → 1 秒后才开始降透明（fadeDelay=1.0），到第 3 秒透明度归 0（fade=2.0）
struct FloatTextSpec {
    float delaySec   = 0.0f;    // 延迟出现（0 = 立即可见）
    float holdSec    = 0.0f;    // 停留时长（0 = 出现即上移，默认不停留）
    float risePct    = 0.20f;   // 上移距离 = 屏幕高度 × 该比例（0.20 = 从 25% 线走到距顶 5%）
    float riseDist   = 0.0f;    // 上移距离（逻辑像素，risePct=0 时才用它）
    float riseSec    = 3.0f;    // 位移用时（0 = 瞬间到位）
    float fadeDelaySec = 1.0f;  // 出现后多久才开始降透明
    float fadeSec    = 2.0f;    // 透明度 1→0 用时（0 = 立刻消失）
    // 字号（逻辑像素，与 win 字体同口径）：胶囊高度与左右内边、字宽全按它派生，
    // 不写死像素，改这一个数就是整条放大/缩小。默认 20（比浮层提示的 12.5 大一档，
    // 悬浮式文本是「屏幕焦点文字」，需要一眼读到）。
    float fontPx     = 20.0f;
};

// 触发：条数不限制，同时在场多条互不覆盖状态；返回 id（用于单独清除）
unsigned floatText(const char* msg);
unsigned floatText(const char* msg, const FloatTextSpec& spec);

// 清除：单条 / 全部
void floatTextClear(unsigned id);
void floatTextClearAll();

// 当前在册条数（诊断与自测用；含「延迟未出现」的条目）
int floatTextCount();

// 宿主每帧调一次：只做过期回收（时间由 nowSec 推，不在这里累加 dt）
void floatTextTick();

// 绘制快照（宿主唯一读口）：按出现顺序排列，新条目在末尾 → 画在后面 = 压在上面
struct FloatTextItem {
    std::string msg;
    float dy01   = 0.0f;  // 上移进度 0..1（宿主按自己的屏高/像素换算成距离）
    float alpha  = 1.0f;  // 当前透明度
    float risePct  = 0.0f; // >0：按屏高比例换算上移距离
    float riseDist = 0.0f; // =0 且 risePct=0 时不动
    float fontPx = 20.0f; // 这条的字号（逻辑像素）
};
void floatTextCollect(std::vector<FloatTextItem>& out);

} // namespace ui
