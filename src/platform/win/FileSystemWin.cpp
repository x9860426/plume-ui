#include "IFileSystem.hpp"

#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <shellapi.h>

#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cstring>

namespace plat {

class FileSystemWin : public IFileSystem {
public:
    std::string exeDir() const override {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        std::wstring wpath(buf);
        size_t pos = wpath.find_last_of(L"\\/");
        if (pos != std::wstring::npos) wpath = wpath.substr(0, pos);
        return wideToUtf8(wpath);
    }

    std::string userDataDir() const override {
        return exeDir() + "\\user";
    }

    void chdirToExeDir() override {
        SetCurrentDirectoryW(utf8ToWide(exeDir()).c_str());
    }

    std::string wideToUtf8(const std::wstring& src) const override {
        if (src.empty()) return {};
        int len = WideCharToMultiByte(CP_UTF8, 0, src.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string out(len - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, src.c_str(), -1, out.data(), len, nullptr, nullptr);
        return out;
    }

    std::wstring utf8ToWide(const std::string& src) const override {
        if (src.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, src.c_str(), -1, nullptr, 0);
        std::wstring out(len - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, src.c_str(), -1, out.data(), len);
        return out;
    }

    bool readFile(const std::string& path, std::string& out) override {
        std::ifstream f(std::filesystem::path(utf8ToWide(path)), std::ios::binary);
        if (!f) return false;
        out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        return true;
    }

    bool exists(const std::string& path) const override {
        return std::filesystem::exists(std::filesystem::path(utf8ToWide(path)));
    }

    bool writeFile(const std::string& path, const std::string& data) override {
        std::ofstream f(std::filesystem::path(utf8ToWide(path)), std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(data.data(), (std::streamsize)data.size());
        return f.good();
    }

    bool ensureDir(const std::string& path) override {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(utf8ToWide(path)), ec);
        return !ec;
    }

    bool listDir(const std::string& path, std::vector<FsEntry>& out) const override {
        out.clear();
        std::error_code ec;
        std::filesystem::directory_iterator it(std::filesystem::path(utf8ToWide(path)), ec);
        if (ec) return false;
        for (const auto& entry : it) {
            std::error_code sub;
            FsEntry e;
            e.name = wideToUtf8(entry.path().filename().wstring());
            e.dir  = entry.is_directory(sub);
            out.push_back(e);
        }
        std::sort(out.begin(), out.end(), [](const FsEntry& a, const FsEntry& b) {
            if (a.dir != b.dir) return a.dir;
            return a.name < b.name;
        });
        return true;
    }

    bool removePath(const std::string& path) override {
        std::error_code ec;
        std::filesystem::remove_all(std::filesystem::path(utf8ToWide(path)), ec);
        return !ec;
    }

    bool renamePath(const std::string& from, const std::string& to) override {
        std::error_code ec;
        std::filesystem::rename(std::filesystem::path(utf8ToWide(from)),
                                std::filesystem::path(utf8ToWide(to)), ec);
        return !ec;
    }

    bool copyPath(const std::string& from, const std::string& to) override {
        std::error_code ec;
        const auto st = std::filesystem::status(std::filesystem::path(utf8ToWide(from)), ec);
        if (ec) return false;
        if (std::filesystem::is_directory(st))
            std::filesystem::copy(std::filesystem::path(utf8ToWide(from)),
                                  std::filesystem::path(utf8ToWide(to)),
                                  std::filesystem::copy_options::recursive, ec);
        else
            std::filesystem::copy_file(std::filesystem::path(utf8ToWide(from)),
                                       std::filesystem::path(utf8ToWide(to)),
                                       std::filesystem::copy_options::overwrite_existing, ec);
        return !ec;
    }

    bool createDir(const std::string& path) override {
        if (path.empty()) return false;
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::path(utf8ToWide(path)), ec)) return false;
        return std::filesystem::create_directory(std::filesystem::path(utf8ToWide(path)), ec) && !ec;
    }

    bool createFile(const std::string& path) override {
        if (path.empty()) return false;
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::path(utf8ToWide(path)), ec)) return false;
        std::ofstream f(std::filesystem::path(utf8ToWide(path)), std::ios::out | std::ios::trunc);
        return static_cast<bool>(f);
    }

    bool setClipboardText(const std::string& utf8) override {
        const std::wstring w = utf8ToWide(utf8);
        if (!OpenClipboard(nullptr)) return false;
        EmptyClipboard();
        const HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
        bool ok = false;
        if (mem) {
            if (wchar_t* dst = static_cast<wchar_t*>(GlobalLock(mem))) {
                if (!w.empty()) std::memcpy(dst, w.c_str(), w.size() * sizeof(wchar_t));
                dst[w.size()] = L'\0';
                GlobalUnlock(mem);
                ok = (SetClipboardData(CF_UNICODETEXT, mem) != nullptr);
            }
            if (!ok) GlobalFree(mem);
        }
        CloseClipboard();
        return ok;
    }

    bool getClipboardText(std::string& out) override {
        out.clear();
        if (!OpenClipboard(nullptr)) return false;
        bool ok = false;
        if (const HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
            if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h))) {
                out = wideToUtf8(std::wstring(w));
                GlobalUnlock(h);
                ok = true;
            }
        }
        CloseClipboard();
        return ok;
    }

    bool openInShell(const std::string& path) override {
        if (path.empty()) return false;
        const std::wstring w = utf8ToWide(path);
        return ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL) != nullptr;
    }
};

} // namespace plat
plat::IFileSystem* plat::createFileSystem() {
    static FileSystemWin instance;
    return &instance;
}