# src/platform/win — Windows 实现

- `FileSystemWin.cpp` — `IFileSystem` 的 Win32 实现
- `LogSinkWin.cpp` — `ILogSink` 的 Win32 实现
- `MessageBoxWin.cpp` — `IMessageBox` 的 Win32 实现
- 窗口 / GLFW 相关实现见 `src/platform/win/Window*.cpp`

本目录是唯一允许 `#include <windows.h>` / `HWND` / `COM` / `WIC` 的地方。
