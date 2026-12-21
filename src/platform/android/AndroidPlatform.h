// 万象沙盒 · Android 平台层内部共享声明（只给 src/platform/android/*.cpp 用）
#pragma once

#include <android/input.h>
#include <android/native_window.h>

struct android_app;

namespace vb {

// ---- 进程级环境（AndroidEntry.cpp 落地，其余模块只读）----
void            setApp(android_app* app);
android_app*    app();

// 资源/数据根（外部私有目录；资源按 adb push 到这一层）
void        setDataDir(const char* dir);
const char* dataDir();

// APK 自带资源包（assets/bundle/）→ 数据根：按大小比对增量同步，幂等。
// 启动早期调一次即可（见 AndroidEntry.cpp）；没打进 APK 时直接返回。
void        syncBundleFromApk();

// ---- 窗口表面（AndroidGlfw.cpp 落地）----
bool            surfaceReady();
ANativeWindow*  nativeWindow();
int             screenW();
int             screenH();

// ---- 输入（WindowAndroid.cpp 落地）----
// 事件泵抓到 AInputEvent 后调这里；返回 true = 已消费
bool dispatchInput(AInputEvent* e);
// 系统要求关闭（返回键）：派一条 Close 给引擎
void requestClose();
// P3.7 生命周期派发：kind = LifecycleKind（1 Pause / 2 Resume / 3 LowMemory / 4 ConfigChanged / 5 Back）
void dispatchLifecycle(int kind);

} // namespace vb
