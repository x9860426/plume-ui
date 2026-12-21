#include "IFileDialog.hpp"

#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>

namespace plat {

class FileDialogWin : public IFileDialog {
public:
    bool pickOpen(std::string& outPath,
                  const char* title,
                  const FileDialogFilter& filter) override {
        wchar_t file[MAX_PATH] = L"";
        std::wstring wfilter = widen(filter.description);
        wfilter.push_back(L'\0');
        wfilter += widen(filter.pattern);
        wfilter.push_back(L'\0');
        std::wstring wtitle = widen(title);
        OPENFILENAMEW ofn = {0};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = GetActiveWindow();
        ofn.lpstrFilter = wfilter.c_str();
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = wtitle.c_str();
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&ofn)) return false;
        outPath = narrow(file);
        return true;
    }

    // 多选：Windows 资源管理器多选（用户口径：「导入就调用系统，win 就打开文件管理器」）。
    // 返回的是一批**绝对路径**，直接喂给 IFileSystem::copyPath 即可。
    bool pickOpenMulti(std::vector<std::string>& outPaths,
                       const char* title,
                       const FileDialogFilter& filter) override {
        outPaths.clear();
        std::vector<wchar_t> buf(32768, L'\0');   // 多选缓冲区按路径长度成倍增长，给足
        std::wstring wfilter = buildFilter(filter.description, filter.pattern);
        std::wstring wtitle = widen(title);
        OPENFILENAMEW ofn = {0};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = GetActiveWindow();
        ofn.lpstrFilter = wfilter.c_str();
        ofn.lpstrFile = buf.data();
        ofn.nMaxFile = (DWORD)buf.size();
        ofn.lpstrTitle = wtitle.c_str();
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                    OFN_ALLOWMULTISELECT | OFN_EXPLORER;
        if (!GetOpenFileNameW(&ofn)) return false;

        // 返回格式（OFN_EXPLORER）：
        //   单选 = 一个完整路径；
        //   多选 = 目录 \0 文件名1 \0 文件名2 \0 \0
        const std::wstring dir(buf.data());
        const wchar_t* p = buf.data() + dir.size() + 1;
        if (*p == L'\0') {                        // 单选：整串就是完整路径
            outPaths.push_back(narrow(dir.c_str()));
            return true;
        }
        while (*p) {
            const std::wstring name(p);
            const std::wstring joined = dir + L"\\" + name;
            wchar_t full[4096] = L"";
            const DWORD n = GetFullPathNameW(joined.c_str(), 4096, full, nullptr);
            outPaths.push_back(narrow(n ? full : joined.c_str()));
            p += name.size() + 1;
        }
        return !outPaths.empty();
    }

    bool pickSave(std::string& outPath,
                  const char* title,
                  const FileDialogFilter& filter,
                  const char* defaultExt,
                  const char* defaultName) override {
        wchar_t file[MAX_PATH] = L"";
        if (defaultName && defaultName[0]) {
            std::wstring w = widen(defaultName);
            wcsncpy(file, w.c_str(), MAX_PATH - 1);
            file[MAX_PATH - 1] = 0;
        }
        std::wstring wfilter = widen(filter.description);
        wfilter.push_back(L'\0');
        wfilter += widen(filter.pattern);
        wfilter.push_back(L'\0');
        std::wstring wtitle = widen(title);
        std::wstring wext = widen(defaultExt);
        OPENFILENAMEW ofn = {0};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = GetActiveWindow();
        ofn.lpstrFilter = wfilter.c_str();
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = wtitle.c_str();
        ofn.lpstrDefExt = wext.c_str();
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&ofn)) return false;
        outPath = narrow(file);
        return true;
    }

    bool pickFolder(std::string& outPath, const char* title) override {
        BROWSEINFOW bi = {0};
        wchar_t dispName[MAX_PATH] = {0};
        bi.hwndOwner = GetActiveWindow();
        bi.pszDisplayName = dispName;
        std::wstring wtitle = widen(title);
        bi.lpszTitle = wtitle.c_str();
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_USENEWUI;
        LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
        if (!pidl) return false;
        wchar_t path[MAX_PATH] = {0};
        bool ok = SHGetPathFromIDListW(pidl, path) != FALSE;
        CoTaskMemFree(pidl);
        if (!ok) return false;
        outPath = narrow(path);
        return !outPath.empty();
    }

private:
    // 系统过滤器串：描述 \0 通配 \0 \0（多后缀用 ';' 分隔，如 "*.ttf;*.otf"）
    static std::wstring buildFilter(const char* desc, const char* pattern) {
        std::wstring f = widen(desc);
        f.push_back(L'\0');
        f += widen(pattern);
        f.push_back(L'\0');
        f.push_back(L'\0');
        return f;
    }
    static std::wstring widen(const char* s) {
        if (!s || !s[0]) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
        std::wstring w((size_t)(n > 1 ? n - 1 : 0), L'\0');
        if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
        return w;
    }
    static std::string narrow(const wchar_t* s) {
        if (!s || !s[0]) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
        std::string u((size_t)(n > 1 ? n - 1 : 0), '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, s, -1, &u[0], n, nullptr, nullptr);
        return u;
    }
};

} // namespace plat
plat::IFileDialog* plat::createFileDialog() {
    static FileDialogWin instance;
    return &instance;
}