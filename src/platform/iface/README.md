# src/platform/iface — 平台抽象接口

- `IFileSystem.hpp` — 路径、读写文件、目录枚举（`listDir/ensureDir/createFile/removePath/renamePath/copyPath`）、剪贴板
- `ILogSink.hpp` — 日志初始化 / 写入 / 轮转
- `IMessageBox.hpp` — 致命错误弹窗

接口头禁止 include `windows.h` 或任何平台专属头。
新增平台能力先在这里加接口，禁止业务直接调系统 API。
