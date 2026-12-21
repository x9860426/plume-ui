// 安卓平台：陀螺仪（NDK Sensor API，不需要 Java 侧配合）。
//
// 为什么不用 JNI 注册 SensorEventListener：那需要在 Java 里写一个监听类，
// 而本工程 APK 侧只有 Manifest + so，没有 Java 源码。NDK 的 ASensorManager
// 直接挂在 native_app_glue 的 looper 上，事件由 sensorPump() 从队列取走，
// 一条路走完，不引入第二套 Java 生命周期。
//
// 事件率的量纲：ASensorEventQueue_setEventRate 收「采样周期（微秒）」，
// 这里 60Hz ≈ 一帧一个样本，与渲染节奏对齐（取最新一条，不排队）。
#include "../PlatSensor.h"

#if defined(__ANDROID__)
#include <android/sensor.h>
#include <android/log.h>
#include <android_native_app_glue.h>

#include "AndroidPlatform.h"   // vb::app()

namespace {

constexpr const char* kLogTag = "vastbox";
constexpr int kGyroPeriodUs = 16667;   // ≈60Hz：一帧一个样本，多了也是白丢

ASensorManager*    g_mgr   = nullptr;
ASensorEventQueue* g_queue = nullptr;
const ASensor*     g_gyro  = nullptr;
bool  g_inited = false;
bool  g_active = false;
bool  g_hasData = false;
float g_rx = 0.0f, g_ry = 0.0f, g_rz = 0.0f;

// 第一次用到才建队列：早期（窗口还没建）拿不到 looper 就下次再试
void initOnce() {
    if (g_inited) return;
    android_app* a = vb::app();
    if (!a || !a->looper) return;                 // 还没到初始化时机
    g_inited = true;

    g_mgr = ASensorManager_getInstance();
    if (!g_mgr) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "gyro: no ASensorManager");
        return;
    }
    g_gyro = ASensorManager_getDefaultSensor(g_mgr, ASENSOR_TYPE_GYROSCOPE);
    if (!g_gyro) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag, "gyro: device has no gyroscope");
        return;
    }
    g_queue = ASensorManager_createEventQueue(g_mgr, a->looper, LOOPER_ID_USER, nullptr, nullptr);
    if (!g_queue) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "gyro: createEventQueue failed");
        return;
    }
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "gyro: ready (%s)", ASensor_getName(g_gyro));
}

} // namespace

namespace plat {

bool gyroSupported() {
    initOnce();
    return g_gyro != nullptr;
}

void gyroSetActive(bool on) {
    initOnce();
    if (!g_queue || !g_gyro) return;
    if (on == g_active) return;
    g_active = on;
    if (on) {
        ASensorEventQueue_enableSensor(g_queue, g_gyro);
        ASensorEventQueue_setEventRate(g_queue, g_gyro, kGyroPeriodUs);
    } else {
        ASensorEventQueue_disableSensor(g_queue, g_gyro);
        g_hasData = false;                        // 关掉就不留旧值，重开从头攒
        g_rx = g_ry = g_rz = 0.0f;
    }
}

bool gyroRate(float& rx, float& ry, float& rz) {
    if (!g_active || !g_hasData) return false;
    rx = g_rx; ry = g_ry; rz = g_rz;
    return true;
}

void sensorPump() {
    if (!g_queue) return;
    ASensorEvent evs[8];
    for (;;) {
        const ssize_t n = ASensorEventQueue_getEvents(g_queue, evs, 8);
        if (n <= 0) break;                        // 0 = 本帧没有新样本（非阻塞）
        for (ssize_t i = 0; i < n; i++) {
            if (evs[i].type != ASENSOR_TYPE_GYROSCOPE) continue;
            g_rx = evs[i].vector.x;
            g_ry = evs[i].vector.y;
            g_rz = evs[i].vector.z;
            g_hasData = true;
        }
    }
}

} // namespace plat

#endif // __ANDROID__
