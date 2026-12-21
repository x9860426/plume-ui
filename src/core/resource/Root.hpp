#pragma once
// 全项目唯一的 exe 目录推导（阶段 C · C2）。
//
// 底层只调用一次 GetModuleFileNameW，按调用方 API 需要提供两个编码视图：
//   exeDirUtf8() → UTF-8，给 Wide API / ui::assetsRoot() / UTF-8 资源路径
//   exeDirAnsi() → 系统 ACP(GBK)，给 SetCurrentDirectoryA 与游戏侧 ANSI 文件 IO
// 强行把 UTF-8 路径喂给期望 ACP 的 CRT 文件 IO，会让中文用户名/中文目录
// 下资源加载失败（《代码规范.md》§2 路径编码红线），因此两个视图都保留，
// 但「推导 exe 目录」这件事全项目只此一处。
//
// 依据：《规范总纲.md》计算系统「状态单源」、收编信号；《代码规范.md》§2。
// header-only，共享层不依赖任一引擎，两侧都只依赖它，独立壳仍可各自编译。

#include <string>
#include <vector>

#if defined(_WIN32)
// 不定义 WIN32_LEAN_AND_MEAN / NOMINMAX：共享头不应改变包含它的 TU 的
// <windows.h> 行为（PlatformSystem.cpp 需要 TIMECAPS / ShellExecuteW，
// 这类声明会被 LEAN 精简掉）。本头只用到核心 API，完整头即可。
#  include <windows.h>
#endif

namespace wx::shared {

#if defined(_WIN32)

// 宽字符 exe 完整路径（含文件名），进程内只取一次 ——
// 全项目唯一的 GetModuleFileNameW 调用点。
inline const std::wstring& modulePathWide() {
    static const std::wstring path = []() -> std::wstring {
        // 固定 MAX_PATH(260) 的坑：GetModuleFileNameW 超长时「返回 cap、内容被截断」，
        // 不会报错 —— exe 放在深目录/长中文用户名下时，之后所有资源路径推导全错。
        // 做法：给够就收，返回长度 == cap 说明可能截断，翻倍重试（上限 32768 = 长路径上限）。
        std::vector<wchar_t> buf(MAX_PATH);
        for (;;) {
            const DWORD n = GetModuleFileNameW(nullptr, buf.data(),
                                               static_cast<DWORD>(buf.size()));
            if (n == 0) return std::wstring();
            if (static_cast<size_t>(n) < buf.size())
                return std::wstring(buf.data(), static_cast<size_t>(n));
            if (buf.size() >= 32768) return std::wstring();   // 真到上限还不收 = 放弃
            buf.resize(buf.size() * 2);
        }
    }();
    return path;
}

// 去掉文件名后的目录（资源根）
inline const std::wstring& moduleDirWide() {
    static const std::wstring dir = []() -> std::wstring {
        const std::wstring& full = modulePathWide();
        size_t pos = full.find_last_of(L"\\/");
        return (pos != std::wstring::npos) ? full.substr(0, pos) : std::wstring(L".");
    }();
    return dir;
}

inline std::string widenToCodepage(const std::wstring& src, UINT codepage) {
    if (src.empty()) return ".";
    int len = WideCharToMultiByte(codepage, 0, src.c_str(), (int)src.size(),
                                  nullptr, 0, nullptr, nullptr);
    if (len <= 0) return ".";
    std::string out((size_t)len, '\0');
    WideCharToMultiByte(codepage, 0, src.c_str(), (int)src.size(),
                        &out[0], len, nullptr, nullptr);
    return out;
}

inline const std::string& exeDirUtf8() {
    static const std::string dir = widenToCodepage(moduleDirWide(), CP_UTF8);
    return dir;
}

inline const std::string& exeDirAnsi() {
    static const std::string dir = widenToCodepage(moduleDirWide(), CP_ACP);
    return dir;
}

// 完整 exe 路径的 UTF-8 视图：供 wx::sys::executablePath() 启动新实例用
// （原 PlatformSystem.cpp 自己调 GetModuleFileNameW + narrowOf，已收编）。
inline const std::string& modulePathUtf8() {
    static const std::string path = widenToCodepage(modulePathWide(), CP_UTF8);
    return path;
}

// 运行时用户数据根（exe 旁，ACP 视图）。
// 资源根 "engine_res" 随游戏内核删除（2026-11-17）：UI 侧资源就是 exe 旁的
// assets / themes / res 三个目录，路径由 ui::assetPath 直接拼。
inline const std::string& userDataDirAnsi() {
    static const std::string dir = exeDirAnsi() + "/user";
    return dir;
}

#else  // 类 Unix：工作目录即资源根

inline const std::string& exeDirUtf8() { static const std::string dir("."); return dir; }
inline const std::string& exeDirAnsi() { return exeDirUtf8(); }
inline const std::string& modulePathUtf8() { return exeDirUtf8(); }
inline const std::string& userDataDirAnsi() { static const std::string dir("./user"); return dir; }

#endif

// 进程启动时把工作目录切到 exe 所在目录（Windows 用 ACP 视图，
// 供 SetCurrentDirectoryA 与游戏侧 ANSI 文件 IO）；类 Unix 无操作。
inline void chdirToExeDir() {
#if defined(_WIN32)
    SetCurrentDirectoryA(exeDirAnsi().c_str());
#endif
}

} // namespace wx::shared
