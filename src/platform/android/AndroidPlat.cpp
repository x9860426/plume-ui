// Android 平台层：文件系统 / 日志 / 崩溃 / 消息框 / 文件选择
//
// 桌面版这些各自一个 Win32 实现（src/platform/win/*）。Android 没有对话框那套
// 系统控件（要 Java 层），所以：
//   · 文件系统 = POSIX 直做（UTF-8 原生，不需要宽字符转换）；
//   · 文件选择/剪贴板/打开目录 = 返回 false（界面会走「没有选中」分支，不会崩）；
//   · 日志控制台 = 空实现（stdout 已在入口重定向到 ui_log.txt）；
//   · 崩溃报告 = 空实现（Android 崩溃由系统 tombstone 记录）。
#include "../iface/ICrashReporter.hpp"
#include "../iface/IFileDialog.hpp"
#include "../iface/IFileSystem.hpp"
#include "../iface/ILogSink.hpp"
#include "../iface/IMessageBox.hpp"

#include "AndroidPlatform.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace plat {

namespace {

std::string rootDir() {
    const char* d = vb::dataDir();
    return (d && d[0]) ? std::string(d) : std::string(".");
}

bool isDir(const std::string& path) {
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool existsPath(const std::string& path) {
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0;
}

bool copyTree(const std::string& from, const std::string& to) {
    struct stat st{};
    if (::stat(from.c_str(), &st) != 0) return false;
    if (S_ISDIR(st.st_mode)) {
        ::mkdir(to.c_str(), st.st_mode & 0777);
        DIR* d = ::opendir(from.c_str());
        if (!d) return false;
        bool ok = true;
        while (dirent* ent = ::readdir(d)) {
            if (!std::strcmp(ent->d_name, ".") || !std::strcmp(ent->d_name, "..")) continue;
            if (!copyTree(from + "/" + ent->d_name, to + "/" + ent->d_name)) ok = false;
        }
        ::closedir(d);
        return ok;
    }
    FILE* in = std::fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE* out = std::fopen(to.c_str(), "wb");
    if (!out) { std::fclose(in); return false; }
    char buf[8192];
    size_t n = 0;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) {
        if (std::fwrite(buf, 1, n, out) != n) { ok = false; break; }
    }
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    return ok;
}

bool removeTree(const std::string& path) {
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) return ::unlink(path.c_str()) == 0;
    DIR* d = ::opendir(path.c_str());
    if (!d) return ::rmdir(path.c_str()) == 0;
    bool ok = true;
    while (dirent* ent = ::readdir(d)) {
        if (!std::strcmp(ent->d_name, ".") || !std::strcmp(ent->d_name, "..")) continue;
        if (!removeTree(path + "/" + ent->d_name)) ok = false;
    }
    ::closedir(d);
    if (::rmdir(path.c_str()) != 0) ok = false;
    return ok;
}

class AndroidFileSystem final : public IFileSystem {
public:
    std::string exeDir() const override { return rootDir(); }
    std::string userDataDir() const override { return rootDir() + "/user"; }
    void chdirToExeDir() override { ::chdir(rootDir().c_str()); }

    std::string wideToUtf8(const std::wstring& src) const override {
        std::string out;
        out.reserve(src.size());
        for (wchar_t wc : src) {
            const unsigned int c = (unsigned int)wc;
            if (c < 0x80) {
                out.push_back((char)c);
            } else if (c < 0x800) {
                out.push_back((char)(0xC0 | (c >> 6)));
                out.push_back((char)(0x80 | (c & 0x3F)));
            } else if (c < 0x10000) {
                out.push_back((char)(0xE0 | (c >> 12)));
                out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
                out.push_back((char)(0x80 | (c & 0x3F)));
            } else {
                out.push_back((char)(0xF0 | (c >> 18)));
                out.push_back((char)(0x80 | ((c >> 12) & 0x3F)));
                out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
                out.push_back((char)(0x80 | (c & 0x3F)));
            }
        }
        return out;
    }

    std::wstring utf8ToWide(const std::string& src) const override {
        std::wstring out;
        out.reserve(src.size());
        for (size_t i = 0; i < src.size();) {
            const unsigned char c = (unsigned char)src[i];
            unsigned int cp = c;
            int extra = 0;
            if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
            else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
            else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
            ++i;
            for (int k = 0; k < extra && i < src.size(); ++k, ++i)
                cp = (cp << 6) | ((unsigned char)src[i] & 0x3F);
            out.push_back((wchar_t)cp);
        }
        return out;
    }

    bool readFile(const std::string& path, std::string& out) override {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        out.clear();
        char buf[8192];
        size_t n = 0;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
        const bool ok = std::ferror(f) == 0;
        std::fclose(f);
        return ok;
    }

    bool writeFile(const std::string& path, const std::string& data) override {
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        bool ok = true;
        if (!data.empty()) ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
        if (std::fclose(f) != 0) ok = false;
        return ok;
    }

    bool exists(const std::string& path) const override { return existsPath(path); }

    bool ensureDir(const std::string& path) override {
        if (path.empty()) return false;
        std::string cur;
        if (path[0] == '/') cur = "/";
        for (size_t i = 0; i < path.size(); ++i) {
            if (path[i] == '/' && cur.size() > 1) ::mkdir(cur.c_str(), 0777);
            cur.push_back(path[i]);
        }
        if (isDir(cur)) return true;
        return ::mkdir(cur.c_str(), 0777) == 0 || errno == EEXIST;
    }

    bool listDir(const std::string& path, std::vector<FsEntry>& out) const override {
        out.clear();
        DIR* d = ::opendir(path.c_str());
        if (!d) return false;
        std::vector<FsEntry> dirs, files;
        while (dirent* ent = ::readdir(d)) {
            if (!std::strcmp(ent->d_name, ".") || !std::strcmp(ent->d_name, "..")) continue;
            FsEntry e;
            e.name = ent->d_name;
            e.dir = isDir(path + "/" + e.name);
            (e.dir ? dirs : files).push_back(std::move(e));
        }
        ::closedir(d);
        auto byName = [](const FsEntry& a, const FsEntry& b) { return a.name < b.name; };
        std::sort(dirs.begin(), dirs.end(), byName);
        std::sort(files.begin(), files.end(), byName);
        out.reserve(dirs.size() + files.size());
        out.insert(out.end(), dirs.begin(), dirs.end());
        out.insert(out.end(), files.begin(), files.end());
        return true;
    }

    bool removePath(const std::string& path) override { return removeTree(path); }
    bool renamePath(const std::string& from, const std::string& to) override {
        return ::rename(from.c_str(), to.c_str()) == 0;
    }
    bool copyPath(const std::string& from, const std::string& to) override {
        return copyTree(from, to);
    }

    bool createDir(const std::string& path) override {
        if (existsPath(path)) return false;
        return ::mkdir(path.c_str(), 0777) == 0;
    }

    bool createFile(const std::string& path) override {
        if (existsPath(path)) return false;
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        std::fclose(f);
        return true;
    }

    bool setClipboardText(const std::string&) override { return false; }
    bool getClipboardText(std::string& out) override { out.clear(); return false; }
    bool openInShell(const std::string&) override { return false; }
};

class AndroidLogSink final : public ILogSink {
public:
    void initConsoleUtf8() override {}   // stdout 已是 UTF-8 文件
};

class AndroidCrashReporter final : public ICrashReporter {
public:
    void install() override {}
    void breadcrumb(const char*) override {}
};

class AndroidMessageBox final : public IMessageBox {
public:
    MsgBoxResult show(const std::string&, const std::string&,
                      MsgBoxIcon, MsgBoxButtons buttons) override {
        return buttons == MsgBoxButtons::Ok ? MsgBoxResult::Ok : MsgBoxResult::Cancel;
    }
};

class AndroidFileDialog final : public IFileDialog {
public:
    bool pickOpen(std::string&, const char*, const FileDialogFilter&) override { return false; }
    bool pickSave(std::string&, const char*, const FileDialogFilter&,
                  const char*, const char*) override { return false; }
    bool pickFolder(std::string&, const char*) override { return false; }
};

} // namespace

IFileSystem* createFileSystem() {
    static AndroidFileSystem fs;
    return &fs;
}

ILogSink* createLogSink() {
    static AndroidLogSink sink;
    return &sink;
}

ICrashReporter* createCrashReporter() {
    static AndroidCrashReporter r;
    return &r;
}

IMessageBox* createMessageBox() {
    static AndroidMessageBox b;
    return &b;
}

IFileDialog* createFileDialog() {
    static AndroidFileDialog d;
    return &d;
}

} // namespace plat
