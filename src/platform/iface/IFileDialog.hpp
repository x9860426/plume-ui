#pragma once
#include <string>
#include <vector>

namespace plat {

struct FileDialogFilter {
    const char* description = "";
    const char* pattern     = "";
};

class IFileDialog {
public:
    virtual ~IFileDialog() = default;
    virtual bool pickOpen(std::string& outPath,
                          const char* title,
                          const FileDialogFilter& filter) = 0;
    // 多选：桌面 = 系统文件管理器（资源管理器）多选；不支持多选的平台退回单选一次。
    // 返回 false = 用户取消 或 平台没有系统选择器（安卓 SAF 未接时即此），调用方别当成「没文件」。
    virtual bool pickOpenMulti(std::vector<std::string>& outPaths,
                               const char* title,
                               const FileDialogFilter& filter) {
        outPaths.clear();
        std::string one;
        if (!pickOpen(one, title, filter)) return false;
        if (!one.empty()) outPaths.push_back(one);
        return !outPaths.empty();
    }
    virtual bool pickSave(std::string& outPath,
                          const char* title,
                          const FileDialogFilter& filter,
                          const char* defaultExt,
                          const char* defaultName) = 0;
    virtual bool pickFolder(std::string& outPath,
                            const char* title) = 0;
};

IFileDialog* createFileDialog();

} // namespace plat