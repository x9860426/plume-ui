#include "Assets.h"
#include "resource/Root.hpp"
#include "IFileSystem.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <cstring>

namespace ui {

// ---------------- 资源根定位 ----------------
// exe 目录的推导已收编到 wx::shared::exeDirUtf8()（GetModuleFileNameW → UTF-8），
// 全项目只此一处；这里只负责把它作为 UI 侧资源根对外暴露，编码口径不变。

const std::string& assetsRoot() {
    // 静态局部一次锁定：进程内所有资源路径共用同一根
    static const std::string root = []() -> std::string {
#ifdef _WIN32
        // exe 目录（assets/themes 拷贝到输出目录 = exe 旁）
        const std::string exeDir = wx::shared::exeDirUtf8();
        // 测试程序放在 <build>/tests 这类子目录（2026-12-13 起离线测试统一归到 tests/）：
        // exe 旁没有 engine/，资源在上一级 → 根部上溯一级。
        // 桌面主程序 exe 旁就有 engine/，第一个条件不成立，行为与原来完全一致。
        plat::IFileSystem* fs = plat::createFileSystem();
        if (!exeDir.empty() && !fs->exists(exeDir + "/engine")) {
            const size_t cut = exeDir.find_last_of("/\\");
            if (cut != std::string::npos && cut > 0) {
                const std::string up = exeDir.substr(0, cut);
                if (fs->exists(up + "/engine")) return up;
            }
        }
        return exeDir;
#else
        // 类 Unix（当前只有安卓）：**不许依赖 cwd**。
        // Android 15+ 的 SELinux 会拒绝普通 app 对 /storage/emulated/0/... 的目录搜索，
        // chdir 到外部私有目录直接失败 → 之后所有 "./assets/..." 都打不开（字体、图标、
        // 设置全片消失，2026-12-12 手机实测；Android 14 平板恰好放过，才没早暴露）。
        // 平台文件系统的 exeDir() 就是应用数据根（平台给的绝对路径），不经过 cwd。
        return plat::createFileSystem()->exeDir();
#endif
    }();
    return root;
}

std::string assetPath(const char* rel) {
    if (!rel || !rel[0]) return assetsRoot();
    // 绝对路径直通（Windows 盘符 / 两个平台的开头分隔符）
#ifdef _WIN32
    if ((rel[1] == ':' && (rel[2] == '\\' || rel[2] == '/')) ||
        rel[0] == '\\' || rel[0] == '/') return rel;
#else
    if (rel[0] == '/') return rel;
#endif
    return assetsRoot() + "/" + rel;
}

// ---------------- IO 实现 ----------------

FILE* openFileUtf8(const char* path, const char* mode) {
    if (!path || !mode || !path[0]) return nullptr;
#ifdef _WIN32
    std::wstring wpath = plat::createFileSystem()->utf8ToWide(path);
    std::wstring wmode;
    for (const char* p = mode; *p; ++p) wmode.push_back((wchar_t)*p);
    return _wfopen(wpath.c_str(), wmode.c_str());
#else
    return std::fopen(path, mode);
#endif
}

bool readFileUtf8(const char* path, std::string& out) {
    FILE* f = openFileUtf8(path, "rb");
    if (!f) return false;
    out.clear();
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    bool ok = (std::ferror(f) == 0);
    std::fclose(f);
    return ok;
}

bool writeFileUtf8(const char* path, const std::string& content) {
    FILE* f = openFileUtf8(path, "wb");
    if (!f) return false;
    bool ok = true;
    if (!content.empty()) {
        ok = (std::fwrite(content.data(), 1, content.size(), f) == content.size());
    }
    return (std::fclose(f) == 0) && ok;
}

// 后缀过滤：ext 支持逗号分隔多个（".ttf,.otf"），大小写不敏感；空 = 全部文件
static bool extMatches(const std::string& p, const char* ext) {
    if (!ext || !*ext) return true;
    size_t start = 0;
    const size_t total = std::strlen(ext);
    while (start <= total) {
        const char* comma = std::strchr(ext + start, ',');
        size_t len = comma ? (size_t)(comma - (ext + start)) : (total - start);
        while (len > 0 && (ext[start] == ' ' || ext[start] == '\t')) { ++start; --len; }
        while (len > 0 && (ext[start + len - 1] == ' ' || ext[start + len - 1] == '\t')) --len;
        if (len > 0 && p.size() >= len) {
            bool eq = true;
            for (size_t i = 0; i < len && eq; ++i) {
                const char a = (char)std::tolower((unsigned char)p[p.size() - len + i]);
                const char b = (char)std::tolower((unsigned char)ext[start + i]);
                if (a != b) eq = false;
            }
            if (eq) return true;
        }
        if (!comma) break;
        start = (size_t)(comma - ext) + 1;
    }
    return false;
}

bool extMatchCsv(const std::string& path, const std::string& extsCsv) {
    return extMatches(path, extsCsv.empty() ? nullptr : extsCsv.c_str());
}

void listFilesRecursive(const std::string& absDir, const char* ext,
                        std::vector<std::string>& out, int maxDepth) {
    if (maxDepth < 0 || absDir.empty()) return;
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return;
    std::vector<plat::FsEntry> ents;
    if (!fs->listDir(absDir, ents)) return;      // 目录不存在 / 读不到：静默返回空
    for (const plat::FsEntry& e : ents) {
        const std::string p = absDir + "/" + e.name;
        if (e.dir) {
            listFilesRecursive(p, ext, out, maxDepth - 1);
            continue;
        }
        if (!extMatches(p, ext)) continue;
        out.push_back(p);
    }
}

// 目录参数解析：已是绝对路径（含盘符 / / 开头）就原样用，否则按资源相对路径拼运行根。
// 这样「资源目录」和「用户选过的绝对目录」（贴图快捷导入）能走同一个入口，不用再分两套。
static std::string resolveDirArg(const std::string& dir) {
    if (dir.empty()) return dir;
    if (dir[0] == '/' || dir[0] == '\\' || dir.find(':') != std::string::npos) return dir;
    return assetPath(dir.c_str());
}

std::vector<std::string> listFiles(const std::string& dir, const std::string& exts, int maxDepth) {
    std::vector<std::string> out;
    listFilesRecursive(resolveDirArg(dir), exts.empty() ? nullptr : exts.c_str(), out, maxDepth);
    return out;
}

bool openDirInShell(const std::string& dir) {
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return false;
    const std::string abs = resolveDirArg(dir);
    fs->ensureDir(abs);               // 目录还没建：先建一个空的再打开，别弹「找不到」
    return fs->openInShell(abs);
}

bool removeFile(const std::string& path) {
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return false;
    const std::string abs = resolveDirArg(path);   // 同一个路径解析：相对按运行根、绝对直通
    if (!fs->exists(abs)) return false;
    return fs->removePath(abs);
}

bool decodeImageBytes(const void* bytes, int size, int& w, int& h,
                      std::vector<unsigned char>& rgba) {
    w = 0; h = 0;
    rgba.clear();
    if (!bytes || size <= 0) return false;
    int ch = 0;
    unsigned char* data = stbi_load_from_memory((const unsigned char*)bytes, size, &w, &h, &ch, 4);
    if (!data || w <= 0 || h <= 0) { if (data) stbi_image_free(data); return false; }
    rgba.assign(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    return true;
}

bool probeImageSize(const void* bytes, int size, int& w, int& h) {
    w = 0; h = 0;
    if (!bytes || size <= 0) return false;
    int ch = 0;
    return stbi_info_from_memory((const unsigned char*)bytes, size, &w, &h, &ch) != 0;
}

} // namespace ui
