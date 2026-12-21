#pragma once
#include <string>
#include <vector>

namespace plat {

// 一条目录项（目录 or 文件）：文件管理页的树就吃这个，不再自己判类型
struct FsEntry {
    std::string name;   // UTF-8 文件名（不含父路径）
    bool dir = false;    // true = 目录（可展开），false = 文件（叶子）
};

class IFileSystem {
public:
    virtual ~IFileSystem() = default;
    virtual std::string exeDir() const = 0;
    virtual std::string userDataDir() const = 0;
    virtual void chdirToExeDir() = 0;
    virtual std::string wideToUtf8(const std::wstring& src) const = 0;
    virtual std::wstring utf8ToWide(const std::string& src) const = 0;
    virtual bool readFile(const std::string& path, std::string& out) = 0;
    // 整文件写入（UTF-8 文本；内容全由调用方给，平台层不做任何转码/拼接）
    virtual bool writeFile(const std::string& path, const std::string& data) = 0;
    virtual bool exists(const std::string& path) const = 0;
    // 目录能力（UTF-8 路径口径，与上面一致）：全项目只此一处枚举磁盘，
    // 业务层（如文件管理页）不得自己开 Win32/标准库目录遍历。
    // ensureDir：逐级创建（已存在视为成功）；listDir：直接子项（目录在前，同类按名升序）。
    virtual bool ensureDir(const std::string& path) = 0;
    virtual bool listDir(const std::string& path, std::vector<FsEntry>& out) const = 0;
    // 文件系统变更（文件管理页的删除/重命名/复制；目录递归处理，UTF-8 路径口径）
    virtual bool removePath(const std::string& path) = 0;
    virtual bool renamePath(const std::string& from, const std::string& to) = 0;
    virtual bool copyPath(const std::string& from, const std::string& to) = 0;
    // 新建（**不覆盖**：同名已存在一律返回 false，由业务层决定提示/换名）
    virtual bool createDir(const std::string& path) = 0;    // 只建最后一级，父目录必须已存在
    virtual bool createFile(const std::string& path) = 0;   // 建空文件
    // 系统剪贴板写文本（UTF-8；「复制相对路径 / 绝对路径」、编辑器 Ctrl+C/X 用）
    virtual bool setClipboardText(const std::string& utf8) = 0;
    // 读系统剪贴板文本（UTF-8；无文本内容 / 剪贴板被占用 → false，out 置空。编辑器 Ctrl+V 用）
    virtual bool getClipboardText(std::string& out) = 0;
    virtual bool openInShell(const std::string& path) = 0;
};

IFileSystem* createFileSystem();

} // namespace plat