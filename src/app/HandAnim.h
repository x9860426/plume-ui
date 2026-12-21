#pragma once
// ============================================================
// 手持挖/放动作（第三代 28-开发 renderer.cpp 的 hand_action_rotation /
// hand_action_offset 原样搬运）
//
//   起止姿态：(-100°,120°,-100°) → (80°,30°,100°)，env = sin(π·phase)，
//   用四元数 slerp 插值后取相对量，再按 scale 缩放 —— minetest camera.cpp 同口径。
//   平移：x = -0.15·sin(phase^0.8·π)，y = +0.08·sin(phase·1.8π)，z = +0.15（固定前推）。
//   type：1 = 挖掘（全幅），2 = 放置（振幅减半）。
//
// 方块手持（世界通道）与道具手持（UI 投影）必须读同一份，否则两边动作对不上。
// ============================================================
#include "core/Math.h"
#include "mathx.h"

#include <cmath>

namespace ui {
namespace handanim {

struct Quat {
    float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Quat mul(const Quat& a, const Quat& b) {
    Quat r;
    r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return r;
}

// glm::quat(vec3) 同式（XYZ 顺序）——源里 qBegin / qEnd 就是这么造的
inline Quat euler(const vx::Vec3& e) {
    const float cx = std::cos(e.x * 0.5f), sx = std::sin(e.x * 0.5f);
    const float cy = std::cos(e.y * 0.5f), sy = std::sin(e.y * 0.5f);
    const float cz = std::cos(e.z * 0.5f), sz = std::sin(e.z * 0.5f);
    Quat q;
    q.w = cx * cy * cz + sx * sy * sz;
    q.x = sx * cy * cz - cx * sy * sz;
    q.y = cx * sy * cz + sx * cy * sz;
    q.z = cx * cy * sz - sx * sy * cz;
    return q;
}

inline Quat slerp(Quat a, Quat b, float t) {
    float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    if (d < 0.0f) {   // 取短弧
        b.w = -b.w; b.x = -b.x; b.y = -b.y; b.z = -b.z;
        d = -d;
    }
    if (d > 0.9995f) {   // 太近：线性混合再归一化
        Quat r;
        r.w = a.w + (b.w - a.w) * t;
        r.x = a.x + (b.x - a.x) * t;
        r.y = a.y + (b.y - a.y) * t;
        r.z = a.z + (b.z - a.z) * t;
        const float l = std::sqrt(r.w * r.w + r.x * r.x + r.y * r.y + r.z * r.z);
        if (l > 1e-6f) { r.w /= l; r.x /= l; r.y /= l; r.z /= l; }
        return r;
    }
    const float th = std::acos(d), st = std::sin(th);
    const float wa = std::sin((1.0f - t) * th) / st;
    const float wb = std::sin(t * th) / st;
    Quat r;
    r.w = a.w * wa + b.w * wb;
    r.x = a.x * wa + b.x * wb;
    r.y = a.y * wa + b.y * wb;
    r.z = a.z * wa + b.z * wb;
    return r;
}

// 四元数 → 3×3（行主：m[行][列]）
inline void mat3(const Quat& q, float m[3][3]) {
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    m[0][0] = 1.0f - 2.0f * (y * y + z * z);
    m[0][1] = 2.0f * (x * y - w * z);
    m[0][2] = 2.0f * (x * z + w * y);
    m[1][0] = 2.0f * (x * y + w * z);
    m[1][1] = 1.0f - 2.0f * (x * x + z * z);
    m[1][2] = 2.0f * (y * z - w * x);
    m[2][0] = 2.0f * (x * z - w * y);
    m[2][1] = 2.0f * (y * z + w * x);
    m[2][2] = 1.0f - 2.0f * (x * x + y * y);
}

// 动作旋转矩阵（行主）。type 0 或走完（phase >= 1）→ 单位阵
inline void rotation(int type, float phase, float scale, float A[3][3]) {
    A[0][0] = 1.0f; A[0][1] = 0.0f; A[0][2] = 0.0f;
    A[1][0] = 0.0f; A[1][1] = 1.0f; A[1][2] = 0.0f;
    A[2][0] = 0.0f; A[2][1] = 0.0f; A[2][2] = 1.0f;
    if (type == 0 || phase >= 1.0f) return;
    const float act = (type == 2) ? 0.5f : 1.0f;
    const float env = std::sin(phase * kPi);
    const Quat qb = euler(vx::Vec3(-100.0f * kDegToRad, 120.0f * kDegToRad, -100.0f * kDegToRad));
    const Quat qe = euler(vx::Vec3(  80.0f * kDegToRad,  30.0f * kDegToRad,  100.0f * kDegToRad));
    const Quat qs = slerp(qb, qe, env);
    const Quat qInvB{qb.w, -qb.x, -qb.y, -qb.z};   // 单位四元数：逆 = 共轭
    const Quat qRel = mul(qs, qInvB);
    const Quat qScaled = slerp(Quat{}, qRel, scale * act);
    mat3(qScaled, A);
}

// 动作平移（相机局部坐标系：X 右 / Y 上 / Z 前）
inline vx::Vec3 offset(int type, float phase, float scale) {
    if (type == 0 || phase >= 1.0f) return vx::Vec3(0.0f, 0.0f, 0.0f);
    const float act = (type == 2) ? 0.5f : 1.0f;
    const float t = phase;
    const float x = -0.15f * std::sin(std::pow(t, 0.8f) * kPi);
    const float y =  0.08f * std::sin(t * 1.8f * kPi);
    const float z =  0.15f;   // 固定前推
    return vx::Vec3(x, y, z) * (scale * act);
}

} // namespace handanim
} // namespace ui
