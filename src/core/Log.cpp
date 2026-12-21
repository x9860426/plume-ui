#include "Log.h"
#include "ILogSink.hpp"       // 平台层控制台编码初始化
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace ui {

// 控制台编码 = UTF-8：实现归平台层（plat::ILogSink），全项目只此一处口径。
void InitConsoleUtf8() {
    plat::createLogSink()->initConsoleUtf8();
}

// 级别是跨线程读的（渲染线程/工作线程都写日志），必须原子：
// 普通 LogLevel 在多线程下是数据竞争（UB），表现是「偶尔一条日志该出没出」。
static std::atomic<LogLevel> g_level{LogLevel::Info};

void Log::setLevel(LogLevel l) { g_level.store(l, std::memory_order_relaxed); }
LogLevel Log::level() { return g_level.load(std::memory_order_relaxed); }

// 唯一写入实现：互斥 + 整行原子 + 一次 flush，多线程日志不交错粘连。
void logWriteLine(const char* line) {
    if (!line) return;
    static std::mutex mu;
    std::lock_guard<std::mutex> lk(mu);
    std::fputs(line, stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

// 前端格式单源（UI 侧）：[级别字][tag] 正文。
// 缓冲区不写死：一条日志可能带很长的路径/GLSL 报错，固定 4096 会静默截断
// （排错时最怕「日志看着正常但关键那半句没了」）。先量长度再分配。
void Log::raw(LogLevel l, const char* tag, const char* fmt, ...) {
    if (static_cast<int>(l) < static_cast<int>(level())) return;
    // 下标 = LogLevel（Trace=0 / Info=1 / Warn=2 / Error=3），四个字必须一一对上
    const char* mark = "TIWE";
    const char ch = mark[static_cast<int>(l) % 4];

    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    const int need = std::vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    std::string body;
    if (need > 0) {
        body.resize(static_cast<size_t>(need));
        std::vsnprintf(body.data(), body.size() + 1, fmt, ap2);
    }
    va_end(ap2);

    std::string line;
    line.reserve(body.size() + 32);
    line.push_back('[');
    line.push_back(ch);
    line += "][";
    line += (tag ? tag : "");
    line += "] ";
    line += body;
    logWriteLine(line.c_str());
}

} // namespace ui
