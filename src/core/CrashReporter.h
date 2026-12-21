// AI生成
// ============================================================
// 崩溃报告（Windows）：致命错误不再静默消失
//   - SetUnhandledExceptionFilter 接住原生崩溃（访问违例/除零/非法指令）
//   - std::terminate / abort / CRT 非法参数 各路兜底
//   每条路径都做三件事：
//   1) 在 exe 目录写 crash.log（时间/异常码/地址/寄存器/栈回溯/模块）
//   2) 归档到 errors\crash-YYYYMMDD-HHMMSS.log（每次崩溃单独一份）
//   3) 弹置顶 MessageBox 告知用户（错误码 + 日志路径）
// 纯 Win32 实现，不依赖引擎内部（Log/字体/分配器都可能已损坏）。
// 全项目唯一崩溃报告器——禁止其他代码调用 SetUnhandledExceptionFilter。
// ============================================================
#pragma once

namespace ui {

// 进程启动时调用一次（幂等：重复调用无副作用）
void installCrashReporter();

// 崩溃现场面包屑：主线程在关键路径上打个短标签（栈缓冲，不分配堆），
// 崩溃时随日志落 stage= 行 —— 回溯只剩 ntdll 时，这一行能定位到
// 「崩在画文本 / 崩在属性面板点击」这种粒度。
void crashBreadcrumb(const char* tag);

} // namespace ui
