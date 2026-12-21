// AI生成
// 崩溃报告实现（见头文件说明）。全部走 Win32/CRT 原生 API，
// 不触碰引擎任何全局状态——崩溃现场里引擎对象不可信。
//
// 落盘整段按「不重入、不依赖 CRT 流」重写（2026-11-13）：
//   旧实现用 CRT Unicode 流打开日志却用窄字符格式化写入 → CRT 触发
//   invalid parameter → 非法参数处理器重入落盘 → 同一把非递归互斥量
//   自死锁 → 主线程在 SEH 过滤器的等待调用上永久阻塞（AppHang），
//   crash.log 只剩 BOM。
//   现在：① 纯 Win32 CreateFileW/WriteFile 直写 UTF-8 字节，不碰 CRT 流；
//         ② 报告流程由原子标志一次性领用，重入者直接返回，不再加锁；
//         ③ 日志正文全走栈缓冲，零堆分配（堆可能已损坏）；
//         ④ 栈回溯与异常摘要合并为单次落盘，只有一份写入实现。
#include "../../core/CrashReporter.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <exception>
#include <signal.h>

namespace ui {
namespace {

// ---- 一次性领用：任何时刻只允许一条路径做「落盘 + 弹窗」 ----
// 崩溃线程、CRT 非法参数处理器、terminate/abort 可能同时或重入到达。
// 原先用非递归互斥量串行化，处理器在持锁期间重入即自死锁。
// 改用 Win32 原子 API：崩溃现场不依赖 C++ 标准库运行时状态，
// 也不在业务侧引入任何线程原语（《线程系统规范》§8）。
volatile LONG g_reportClaimed = 0;
bool claimReport() {
    return InterlockedCompareExchange(&g_reportClaimed, 1, 0) == 0;
}

// 崩溃面包屑：主线程关键路径上的短标签（栈静态区，不分配堆、不加锁）
char g_stage[96] = "";

// ---- 落盘路径：exe 同目录 crash.log（写不进退 %TEMP%\sbx_crash.log）----
void crashLogPath(wchar_t* buf, DWORD cap) {
    DWORD n = GetModuleFileNameW(nullptr, buf, cap);
    if (n == 0 || n >= cap) { buf[0] = L'\0'; return; }
    wchar_t* slash = wcsrchr(buf, L'\\');
    if (slash) *(slash + 1) = L'\0'; else buf[0] = L'\0';
    wcscat_s(buf, cap, L"crash.log");

    // 探测可写：打不开（只读目录等）退系统临时目录
    HANDLE probe = CreateFileW(buf, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (probe != INVALID_HANDLE_VALUE) { CloseHandle(probe); return; }
    wchar_t tmp[MAX_PATH + 32] = L"";
    if (GetTempPathW(MAX_PATH, tmp) != 0) {
        // 重建整条路径：原实现把临时目录追加到 exe 路径尾部，回退永不生效
        _snwprintf_s(buf, cap, _TRUNCATE, L"%lssbx_crash.log", tmp);
    }
}

const char* exceptionName(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:      return "ACCESS_VIOLATION";
    case EXCEPTION_ILLEGAL_INSTRUCTION:   return "ILLEGAL_INSTRUCTION";
    case EXCEPTION_STACK_OVERFLOW:        return "STACK_OVERFLOW";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:    return "INT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:    return "FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_PRIV_INSTRUCTION:      return "PRIVILEGED_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR:         return "IN_PAGE_ERROR";
    case EXCEPTION_BREAKPOINT:            return "BREAKPOINT";
    default:                              return "UNKNOWN";
    }
}

// 模块名：某地址属于哪个 exe/dll（定位崩溃在自家代码还是三方库）
bool moduleNameAt(void* addr, wchar_t* out, DWORD cap) {
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)addr, &mod) || mod == nullptr)
        return false;
    return GetModuleFileNameW(mod, out, cap) != 0;
}

// ---- 全栈行缓冲：崩溃现场不分配堆内存 ----
struct LineBuffer {
    static constexpr size_t kCap = 8192;
    char data[kCap];
    size_t used = 0;

    void add(const char* fmt, ...) {
        if (used + 1 >= kCap) return;
        va_list ap;
        va_start(ap, fmt);
        int n = std::vsnprintf(data + used, kCap - used, fmt, ap);
        va_end(ap);
        if (n <= 0) return;
        size_t written = static_cast<size_t>(n);
        if (written >= kCap - used) written = kCap - used - 1;
        used += written;
    }
    void raw(const char* text) {
        size_t n = std::strlen(text);
        if (used + n >= kCap) n = kCap - used - 1;
        std::memcpy(data + used, text, n);
        used += n;
    }
};

// 宽字符串 → UTF-8 栈缓冲（模块名写日志前唯一转换点）
void wideToUtf8(const wchar_t* wide, char* out, int cap) {
    out[0] = '\0';
    if (!wide || !wide[0] || cap <= 0) return;
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, cap, nullptr, nullptr);
    out[cap - 1] = '\0';
}

// UTF-8 → 宽字符串（弹窗用）。源码里的中文/异常摘要都是 UTF-8 字节，
// 之前直接拿 %hs 塞进宽格式串：MinGW 下 %hs 走的是本机 ANSI 代码页转换，
// 弹窗里就成了「错误类型：3ca44%4SEH34」这样的乱码。这里统一显式转换。
void utf8ToWide(const char* narrow, wchar_t* out, int cap) {
    out[0] = L'\0';
    if (!narrow || !narrow[0] || cap <= 0) return;
    MultiByteToWideChar(CP_UTF8, 0, narrow, -1, out, cap);
    out[cap - 1] = L'\0';
}

// 全项目唯一的崩溃日志写入：Win32 追加写 UTF-8 字节，
// 文件为空时补 BOM（Windows 记事本正确显示中文）。无 CRT 流、无锁。
void appendCrashBytes(const LineBuffer& buf) {
    wchar_t path[MAX_PATH + 64] = L"";
    crashLogPath(path, (DWORD)(sizeof(path) / sizeof(wchar_t)));
    if (!path[0] || buf.used == 0) return;
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart == 0) {
        static const unsigned char kBom[] = { 0xEF, 0xBB, 0xBF };
        DWORD written = 0;
        WriteFile(file, kBom, (DWORD)sizeof(kBom), &written, nullptr);
    }
    DWORD written = 0;
    WriteFile(file, buf.data, (DWORD)buf.used, &written, nullptr);
    CloseHandle(file);
}

// 崩溃日志归档：把 crash.log 复制到 errors\，文件名加时间戳，
// 每次崩溃单独一份，便于集中查看和对比。归档失败不影响主流程。
void archiveCrashLog() {
    wchar_t src[MAX_PATH + 64] = L"";
    crashLogPath(src, (DWORD)(sizeof(src) / sizeof(wchar_t)));

    wchar_t dirBuf[MAX_PATH + 64] = L"";
    if (GetModuleFileNameW(nullptr, dirBuf,
                           (DWORD)(sizeof(dirBuf) / sizeof(wchar_t))) == 0) return;
    wchar_t* slash = wcsrchr(dirBuf, L'\\');
    if (slash) *slash = L'\0';

    wchar_t archiveDir[MAX_PATH + 64] = L"";
    _snwprintf_s(archiveDir, _TRUNCATE, L"%ls\\errors", dirBuf);
    CreateDirectoryW(archiveDir, nullptr);

    time_t t = time(nullptr);
    struct tm lt = {};
    localtime_s(&lt, &t);
    char stamp[32] = "";
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &lt);
    wchar_t wstamp[32] = L"";
    utf8ToWide(stamp, wstamp, (int)(sizeof(wstamp) / sizeof(wstamp[0])));
    wchar_t archivePath[MAX_PATH + 64] = L"";
    _snwprintf_s(archivePath, _TRUNCATE, L"%ls\\crash-%ls.log", archiveDir, wstamp);
    CopyFileW(src, archivePath, FALSE);
}

// 统一报告：领用 → 组装 → 一次落盘 → 归档。返回值表示本次是否领用成功，
// 调用方据此决定是否弹窗（重入路径不重复落盘、不重复弹窗）。
bool writeCrashLog(const char* kind, const char* detail,
                   EXCEPTION_POINTERS* ep,
                   void* const* frames, USHORT frameN) {
    if (!claimReport()) return false;

    char stamp[64] = "";
    time_t t = time(nullptr);
    struct tm lt = {};
    localtime_s(&lt, &t);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &lt);

    LineBuffer out{};
    out.add("===== %s =====\n[%s] %s\n", stamp, kind, detail);
    if (g_stage[0]) out.add("stage=%s\n", g_stage);

    if (ep && ep->ExceptionRecord && ep->ContextRecord) {
        const EXCEPTION_RECORD& er = *ep->ExceptionRecord;
        const CONTEXT& ctx = *ep->ContextRecord;
        out.add("code=0x%08lX (%s) addr=0x%p\n",
                er.ExceptionCode, exceptionName(er.ExceptionCode),
                er.ExceptionAddress);
        if (er.ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
            er.NumberParameters >= 2) {
            out.add("access=%s target=0x%p\n",
                    er.ExceptionInformation[0] ? "WRITE" : "READ",
                    (void*)er.ExceptionInformation[1]);
        }
        out.add("rip=0x%llX rsp=0x%llX rax=0x%llX rbx=0x%llX rcx=0x%llX rdx=0x%llX\n",
                (unsigned long long)ctx.Rip, (unsigned long long)ctx.Rsp,
                (unsigned long long)ctx.Rax, (unsigned long long)ctx.Rbx,
                (unsigned long long)ctx.Rcx, (unsigned long long)ctx.Rdx);
        wchar_t mod[MAX_PATH] = L"";
        char modA[MAX_PATH * 3] = "";
        if (moduleNameAt(er.ExceptionAddress, mod, MAX_PATH)) {
            wideToUtf8(mod, modA, (int)sizeof(modA));
            out.add("module=%s\n", modA);
        }
        // 主模块装载基址：地址 = 基址 + 静态符号地址 → 事后可直接
        // addr2line / nm 反查（此前只记 rip，ASLR 之下等于一堆废地址）。
        out.add("base=%p\n", (void*)GetModuleHandleW(nullptr));
        if (er.ExceptionAddress) {
            out.add("rva=0x%llX\n",
                    (unsigned long long)((uintptr_t)er.ExceptionAddress -
                                         (uintptr_t)GetModuleHandleW(nullptr)));
        }
    }
    if (frames && frameN > 0) {
        out.raw("backtrace:\n");
        for (USHORT i = 0; i < frameN; ++i) {
            wchar_t m[MAX_PATH] = L"";
            char mA[MAX_PATH * 3] = "";
            if (moduleNameAt(frames[i], m, MAX_PATH)) {
                wideToUtf8(m, mA, (int)sizeof(mA));
                out.add("  #%02u 0x%p  %s\n", (unsigned)i, frames[i], mA);
            } else {
                out.add("  #%02u 0x%p\n", (unsigned)i, frames[i]);
            }
        }
    }
    out.raw("\n");
    appendCrashBytes(out);
    archiveCrashLog();
    return true;
}

// 统一弹窗：用户可见的报错窗口（置顶、错误图标、显示异常摘要 + 日志路径）
void showCrashBox(const char* kind, const char* detail) {
    wchar_t path[MAX_PATH + 64] = L"";
    crashLogPath(path, (DWORD)(sizeof(path) / sizeof(wchar_t)));
    wchar_t kw[256] = L"";
    wchar_t dw[512] = L"";
    utf8ToWide(kind, kw, (int)(sizeof(kw) / sizeof(kw[0])));
    utf8ToWide(detail, dw, (int)(sizeof(dw) / sizeof(dw[0])));
    wchar_t msg[1600] = L"";
    _snwprintf_s(msg, (DWORD)(sizeof(msg) / sizeof(wchar_t)), _TRUNCATE,
                 L"程序遇到致命错误，即将退出。\n\n"
                 L"错误类型：%ls\n"
                 L"详情：%ls\n\n"
                 L"详细信息已写入日志：\n%ls\n\n"
                 L"若反复出现，请把该日志发给开发者。",
                 kw, dw, path);
    MessageBoxW(nullptr, msg, L"Plume-UI · 崩溃报告",
                MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND |
                MB_DEFAULT_DESKTOP_ONLY);
}

// ---- 各路兜底 ----
// SEH 过滤器：栈溢出时当前栈已耗尽，任何函数调用都可能二次崩溃
// （这正是「只有 BOM 没内容」的静默死法）→ 摘要抄到栈下静态区，
// 换新线程（新栈）执行落盘 + 弹窗，过滤器只等它结束。
struct SehReport {
    char       kind[32];
    char       detail[256];
    EXCEPTION_POINTERS* ep;                 // 仅过滤器存活期有效
    void*      frames[24];                  // 主线程回溯（过滤器里抓好）
    USHORT     frameN;
};
static SehReport g_seh;

static DWORD WINAPI sehReportThread(LPVOID) {
    if (writeCrashLog(g_seh.kind, g_seh.detail, g_seh.ep,
                      g_seh.frames, g_seh.frameN))
        showCrashBox("原生异常（SEH）", g_seh.detail);
    return 0;
}

LONG WINAPI sehFilter(EXCEPTION_POINTERS* ep) {
    strcpy_s(g_seh.kind, "SEH");
    if (ep && ep->ExceptionRecord) {
        const EXCEPTION_RECORD& er = *ep->ExceptionRecord;
        bool overflow = (er.ExceptionCode == EXCEPTION_STACK_OVERFLOW);
        _snprintf_s(g_seh.detail, _TRUNCATE, "code=0x%08lX (%s)%s",
                    er.ExceptionCode, exceptionName(er.ExceptionCode),
                    overflow ? " —— 栈溢出（递归/超大栈对象）" : "");
        g_seh.ep = ep;
        g_seh.frameN = 0;
        if (!overflow) {
            // 回溯在过滤器（崩溃线程）里抓：新线程抓到的是自己的栈
            g_seh.frameN = CaptureStackBackTrace(1, 24, g_seh.frames, nullptr);
        }
    } else {
        strcpy_s(g_seh.detail, "unknown structured exception");
        g_seh.ep = nullptr;
        g_seh.frameN = 0;
    }
    HANDLE h = CreateThread(nullptr, 0, sehReportThread, nullptr, 0, nullptr);
    if (h) { WaitForSingleObject(h, INFINITE); CloseHandle(h); }
    return EXCEPTION_EXECUTE_HANDLER;
}

void terminateHandler() {
    const char* detail = "std::terminate 被调用（未捕获的 C++ 异常/noexcept 逸出）";
    if (writeCrashLog("TERMINATE", detail, nullptr, nullptr, 0))
        showCrashBox("C++ 异常终止", "std::terminate：未捕获异常或 noexcept 函数抛出");
    _exit(3);
}

void abortHandler(int) {
    const char* detail = "abort() 被调用（断言失败/CRT 致命错误）";
    if (writeCrashLog("ABORT", detail, nullptr, nullptr, 0))
        showCrashBox("程序中止", "abort()：断言失败或 CRT 致命错误");
    _exit(3);
}

void invalidParamHandler(const wchar_t*, const wchar_t*, const wchar_t* file,
                         unsigned line, uintptr_t) {
    char fileA[MAX_PATH] = "";
    if (file) WideCharToMultiByte(CP_UTF8, 0, file, -1, fileA, MAX_PATH, nullptr, nullptr);
    char detail[512] = "";
    _snprintf_s(detail, _TRUNCATE, "CRT 非法参数 %s:%u", fileA, line);
    if (writeCrashLog("CRT", detail, nullptr, nullptr, 0))
        showCrashBox("CRT 非法参数", detail);
    // 未领用成功 = 已有报告在途（或已报告过）：交给它收尾，不抢占退出。
    else
        return;
    _exit(3);
}

} // namespace

void crashBreadcrumb(const char* tag) {
    const char* s = tag ? tag : "";
    size_t n = 0;
    while (s[n] && n < (sizeof(g_stage) - 1)) { g_stage[n] = s[n]; ++n; }
    g_stage[n] = '\0';
}

void installCrashReporter() {
    static bool done = false;
    if (done) return;
    done = true;
    SetUnhandledExceptionFilter(sehFilter);
    std::set_terminate(terminateHandler);
    signal(SIGABRT, abortHandler);
    _set_invalid_parameter_handler(invalidParamHandler);
    // 纯虚调用等运行期错误也走 terminate（MinGW 需显式开启捕获）
    _set_abort_behavior(_CALL_REPORTFAULT, _CALL_REPORTFAULT);
}

} // namespace ui
