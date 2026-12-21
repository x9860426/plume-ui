// 桌面平台：没有陀螺仪。能力恒 false —— 业务侧读到 false 就整段跳过，
// 设置页那几行照常显示（标题标「仅安卓」），调了不会有任何副作用。
#include "../PlatSensor.h"

namespace plat {

bool gyroSupported() { return false; }
void gyroSetActive(bool) {}
bool gyroRate(float&, float&, float&) { return false; }
void sensorPump() {}

} // namespace plat
