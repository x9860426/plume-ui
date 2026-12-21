// 安卓平台：APK 自带资源包的自解压。
//
// 为什么要有这一层：
//   · 引擎全部按相对路径读 assets/ themes/ engine/ res/ scripts/ userdata/，安卓上
//     资源根 = 应用外部私有目录（/sdcard/Android/data/<pkg>/files）。以前这些资源只能
//     靠 adb push，于是每换一台设备都要重导一次 130MB，还要额外修目录权限。
//   · 现在打包时把同一批目录塞进 APK 的 assets/bundle/ 下（见 android/build_apk.ps1），
//     首启由这里按大小比对同步到数据根：已有且大小一致的文件直接跳过，缺的补、变了的覆盖。
//     于是「装上就能跑」，adb push 只剩改资源时提速用的可选项。
//
// 为什么靠 MANIFEST.txt 而不是枚举目录：
//   AAssetManager 的目录枚举（AAssetDir_getNextFileName）只列「文件」，不把子目录
//   项吐出来（显式写成 "xxx/" 的目录条目也当文件处理）。我们的 assets/ 下全是子目录，
//   靠枚举只能建出空目录（2026-12-12 平板实测：files/assets 建出来了但是空的）。
//   所以打包时生成 bundle/MANIFEST.txt（每行一个相对路径），这里照清单逐个 open —— 
//   不依赖任何目录语义，中文文件名也走 UTF-8 正路。
//
// 边界：
//   · 只做「文件搬运」：大小相同即视为同一份，不解释内容、不做版本逻辑；
//   · userdata 也走同一条，但「存在且大小相同就跳过」意味着不会冲掉存档
//     （真撞上同大小也只是还原成出厂默认档）。
#include "AndroidPlatform.h"

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr const char* kLogTag = "vastbox";
constexpr const char* kBundleRoot = "bundle";   // APK assets 下的资源包根

// 整读一个 asset（清单文件很小，一次读完）
std::string readAssetAll(AAssetManager* mgr, const std::string& path) {
    AAsset* a = AAssetManager_open(mgr, path.c_str(), AASSET_MODE_BUFFER);
    if (!a) return std::string();
    const long long n = (long long)AAsset_getLength64(a);
    std::string s;
    if (n > 0) {
        s.resize((size_t)n);
        const int got = AAsset_read(a, &s[0], (int)n);
        if (got != (int)n) s.clear();
    }
    AAsset_close(a);
    return s;
}

// 逐级建父目录（清单给的是相对路径，父目录可能还没建）
void ensureParentDirs(const std::string& root, const std::string& rel) {
    std::string cur = root;
    size_t pos = 0;
    while (true) {
        const size_t slash = rel.find('/', pos);
        if (slash == std::string::npos) break;      // 最后一段是文件名
        cur += "/";
        cur.append(rel, pos, slash - pos);
        ::mkdir(cur.c_str(), 0777);                 // 已存在则失败，无妨
        pos = slash + 1;
    }
}

// 单个 asset 文件 → 本地：目标已存在且大小一致就跳过（升级时只搬变化的文件）
bool copyAssetFile(AAssetManager* mgr, const std::string& apath, const std::string& dst) {
    AAsset* a = AAssetManager_open(mgr, apath.c_str(), AASSET_MODE_STREAMING);
    if (!a) return false;
    const long long total = (long long)AAsset_getLength64(a);
    struct stat st{};
    if (::stat(dst.c_str(), &st) == 0 && (long long)st.st_size == total) {
        AAsset_close(a);
        return true;                                // 幂等：同大小不重写
    }
    FILE* out = std::fopen(dst.c_str(), "wb");
    if (!out) {
        AAsset_close(a);
        return false;
    }
    char buf[64 * 1024];
    long long left = total;
    bool ok = true;
    while (left > 0) {
        const int want = (int)((left < (long long)sizeof(buf)) ? left : (long long)sizeof(buf));
        const int got = AAsset_read(a, buf, want);
        if (got <= 0) { ok = false; break; }
        if (std::fwrite(buf, 1, (size_t)got, out) != (size_t)got) { ok = false; break; }
        left -= (long long)got;
    }
    std::fclose(out);
    AAsset_close(a);
    return ok && left == 0;
}

} // namespace

namespace vb {

void syncBundleFromApk() {
    android_app* a = app();
    if (!a || !a->activity || !a->activity->assetManager) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "bundle: no asset manager, skip");
        return;
    }
    const char* root = dataDir();
    if (!root || !root[0]) return;
    AAssetManager* mgr = a->activity->assetManager;

    const std::string manPath = std::string(kBundleRoot) + "/MANIFEST.txt";
    const std::string man = readAssetAll(mgr, manPath);
    if (man.empty()) {
        // 没打进 APK（用老流程打包 / 只 adb push）就走开，不报错
        __android_log_print(ANDROID_LOG_INFO, kLogTag, "bundle: not embedded, skip");
        return;
    }

    int copied = 0, failed = 0;
    const std::string base = root;
    size_t pos = 0;
    while (pos < man.size()) {
        size_t eol = man.find('\n', pos);
        if (eol == std::string::npos) eol = man.size();
        std::string rel = man.substr(pos, eol - pos);
        pos = eol + 1;
        if (!rel.empty() && rel.back() == '\r') rel.pop_back();
        if (rel.empty() || rel[0] == '#') continue;
        for (char& c : rel) if (c == '\\') c = '/';

        ensureParentDirs(base, rel);
        if (copyAssetFile(mgr, std::string(kBundleRoot) + "/" + rel, base + "/" + rel)) copied++;
        else failed++;
    }
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "bundle: synced %d file(s), %d failed", copied, failed);
}

} // namespace vb

#endif // __ANDROID__
