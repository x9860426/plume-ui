// Android 平台层：进程入口（NativeActivity / android_main）
//
// 与桌面版 main.cpp 的差别：
//   · 工作目录 = 应用私有目录（外部私有目录优先，adb 能直接推资源进去）；
//   · stdout/stderr 重定向到私有目录下 ui_log.txt（Android 上 stdout 默认丢进 /dev/null）；
//   · 必须等 ANativeWindow 就绪才能建 GL 上下文，所以先泵事件等表面，再进引擎主循环。
#include "AndroidPlatform.h"

#include <android/log.h>
#include <android_native_app_glue.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#define VB_LOG(...) __android_log_print(ANDROID_LOG_INFO, "vastbox", __VA_ARGS__)

int uiengine_main(int argc, char** argv);

namespace {

std::string g_dataDir;
android_app* g_app = nullptr;

} // namespace

namespace vb {

void setApp(android_app* a) { g_app = a; }
android_app* app() { return g_app; }

void setDataDir(const char* dir) { g_dataDir = dir ? dir : ""; }
const char* dataDir() { return g_dataDir.c_str(); }

} // namespace vb

static void makeDirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) mkdir(cur.c_str(), 0777);
    }
    mkdir(path.c_str(), 0777);
}

void android_main(struct android_app* app) {
    vb::setApp(app);
    app->onAppCmd = nullptr;      // 命令在 AndroidGlfw.cpp 的泵里统一处理

    // ---- 1. 数据根 ----
    const char* base = (app->activity && app->activity->externalDataPath)
                           ? app->activity->externalDataPath
                           : (app->activity ? app->activity->internalDataPath : nullptr);
    if (!base) {
        VB_LOG("no data dir");
        return;
    }
    vb::setDataDir(base);
    makeDirs(base);
    makeDirs(std::string(base) + "/user");
    makeDirs(std::string(base) + "/errors");

    // ---- 2. 日志落盘（stdout → ui_log.txt）----
    const std::string logPath = std::string(base) + "/ui_log.txt";
    if (FILE* f = freopen(logPath.c_str(), "w", stdout)) {
        setvbuf(f, nullptr, _IOLBF, 0);
        dup2(fileno(f), fileno(stderr));
    }
    VB_LOG("data dir = %s", base);

    // ---- 3. 工作目录 = 资源根（引擎全部按相对路径取 assets/、themes/、engine/）----
    if (chdir(base) != 0) VB_LOG("chdir failed: %d", errno);

    // ---- 3.5 APK 自带资源包 → 数据根（幂等增量：同大小跳过）----
    // 有了这一步，换设备/清零数据都不必再 adb push 130MB 资源。
    // 放在等表面之前：这几十毫秒到几秒的拷贝本来就在黑屏期，用户看不到。
    vb::syncBundleFromApk();

    // ---- 4. 等表面就绪（INIT_WINDOW 是异步来的）----
    while (!app->destroyRequested && !vb::surfaceReady()) {
        glfwPollEvents();
        usleep(20000);   // 20ms
    }
    if (app->destroyRequested) {
        VB_LOG("destroyed before surface ready");
        return;
    }
    VB_LOG("surface %dx%d, starting engine", vb::screenW(), vb::screenH());

    // ---- 5. 引擎主循环（阻塞直到用户关掉全部应用）----
    char arg0[] = "vastbox";
    char* argv[] = { arg0, nullptr };
    uiengine_main(1, argv);
    VB_LOG("engine returned");

    if (app->activity) ANativeActivity_finish(app->activity);
    while (!app->destroyRequested) {
        glfwPollEvents();
        usleep(20000);
    }
}
