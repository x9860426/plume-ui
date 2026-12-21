// AI生成
#pragma once
// ============================================================
// 引擎违规自检系统（两层防线之运行期层 · 系统层，进程唯一）
//
// 目标：业务「不规范瞎调用」时程序自己报出来，不必靠人事后检查：
//   · 日志打 [VIOLATION][CODE] 文件:行 原因 → 正确做法（一次/去重，不刷屏）
//   · 屏幕顶部红色违规条（HUD 最高层，toast 之上）显示最新一条 + 累计次数
//   · F2 调试窗「违规」页列出全部去重违规（累计 xN）
//   · 环境变量 PLUME_NO_VIOLATION_TOAST=1 可关屏幕条（发货场景），日志照记
//
// 用法（引擎内部各调用点已埋）：
//   if (bad) { UI_VIOLATION("CODE", u8"做了什么错事 → 应该怎么写", args...); }
//   也可主动调用：::ui::violation::report("CODE", __FILE__, __LINE__, u8"…");
//
// 规则：
//   · 同一条（code+file:line+文案）只记一条去重记录 + hits 累加；累计次数 total 每次都加
//   · 日志只对「首次出现」打 [VIOLATION] 行（不刷屏）；TOAST 只显示最新一次触发
//   · 自测入口 --violationtest S：依次触发各类违规并打印 logState
// ============================================================
#include <string>
#include <vector>

namespace ui {
class RenderDevice;

namespace violation {

constexpr int kRecentMax = 16;

struct Record {
    std::string code;
    std::string where;      // file:line
    std::string msg;
    int         hits = 1;   // 该项累计触发次数
};

// 上报一条违规（printf 风格文案）。可在任意线程/位置调用（内部加锁）。
void report(const char* code, const char* file, int line, const char* fmt, ...);

int  totalCount();                          // 累计违规次数（含重复）
int  uniqueCount();                         // 去重后条目数
const std::vector<Record>& records();       // 全部去重记录（F2 违规页用）
void clear();                               // 清空记录与计数（测试/重置用）

void setToastEnabled(bool on);              // 屏幕红条开关（默认开；环境变量 PLUME_NO_VIOLATION_TOAST=1 关闭）
bool toastEnabled();
void setLogEnabled(bool on);                // 日志开关（默认开）
bool logEnabled();

// 帧末 HUD 绘制（AppWindow::frame 在 toast 之上调用）；有可见违规返回 true
bool renderOverlay(RenderDevice* dev, float scale);
void logState(const char* tag);

} // namespace violation
} // namespace ui

#define UI_VIOLATION(code, ...) ::ui::violation::report((code), __FILE__, __LINE__, __VA_ARGS__)