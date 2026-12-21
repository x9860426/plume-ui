#pragma once
// ============================================================
// 时间单源：steady_clock 秒（double，time_since_epoch）
//
// 规则（对应 LayerStack.h「模块禁止自建时间源」）：
//   凡是「过一会儿再做」「按住多久算长按」这种**真实时间**判断，一律用这里的 nowSec()。
//   不要各自再写一份 —— 清理前全仓散落 7 份同款一行函数
//   （WinHandlers_Map 里同时存在 mapNow 与 nowSec 两份，其余 5 个文件各一份）。
//
// 与帧步长的区别：动画/弹簧用的 dt 由宿主传入（AppWindow::dt / WinHandler::update 的 dt），
// 那是「本帧走了多久」，会被钳 0~0.1s；本头给的是「现在几点」，不受帧率影响，也不钳。
// ============================================================
#include <chrono>

namespace ui {

// 提示类信息的标准停留时长（秒，全工程单源，2026-12-14 收编）：
// 全局 toast、模组页/编辑器/背包页的内联提示、「再点一次」确认态，一律读这一个值；
// 各处不许再写自己的 2.0 / 2.4 / 3.0 / 4.0 停留秒数（同一种「提示停多久」只允许一份）。
constexpr float kHintStaySec = 2.4f;

// 真实时间秒（steady_clock，单调、不受系统改时影响）
inline double nowSec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

} // namespace ui
