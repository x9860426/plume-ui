#pragma once
// ============================================================
// 临时 3D 预览扩展补丁（不进游戏内核）
//
// 背景：61 的 glb 预览依赖引擎 glb::loadGLB，引擎删除后它是桩实现，
// 所以「导入/更改」只能存盘、预览无模型。这里在 UI 侧单独做一套
// 最小闭环（cgltf 解析 + stb 纹理解码 + 软件光栅化），只服务于
// 编辑页的 3D 区域，不碰渲染后端/世界内核；内核稳定后整体替换即可。
//
// 流程：
//   loadGlbModel()       GLB → 世界空间三角形 + base color 纹理
//   renderGlbToRgba()    投影 + z-buffer + 透视校正 UV + 面法线光照 → RGBA
//   （调用方把 RGBA 上传成纹理，按预览矩形贴图绘制）
// ============================================================
#include <string>
#include <vector>

namespace ui {
namespace content {

// 调参唯一入口：所有裸值集中在这里（规范：零硬编码，单源）
namespace tune {
// —— 投影 / 相机（与体素预览同一套，改一处两边一起变）——
inline constexpr float kScreenScale  = 0.4f;    // 自由预览：min(w,h) 的占比系数
inline constexpr float kCamDist      = 2.5f;    // 自由预览：相机距离
inline constexpr float kSimScale     = 0.24f;   // 模拟手持：整体缩放
inline constexpr float kSimHandOX    = 0.3f;    // 模拟手持：X 偏移基准
inline constexpr float kSimHandOY    = -0.25f;  // 模拟手持：Y 偏移基准
// —— 光照 ——
inline constexpr float kLightX       = 0.42f;
inline constexpr float kLightY       = 0.68f;
inline constexpr float kLightZ       = 0.60f;
inline constexpr float kAmbient      = 0.34f;   // 环境光下限
inline constexpr float kDiffuse      = 0.66f;   // 法线漫反射强度
// —— 光栅化 ——
inline constexpr int   kMaxPixels    = 1024;    // 单边上限（防误传巨幅）
inline constexpr float kMinDepth     = 0.01f;   // 近裁剪
inline constexpr float kAlphaCut     = 16.0f;   // 透明像素阈值（0..255）
inline constexpr float kZeroArea     = 0.01f;   // 屏幕空间退化三角形阈值
inline constexpr float kBaryEps      = -1e-4f;  // 重心内点容差（负数=允许贴边）
// —— 编辑页侧（WinHandlers_ModEdit 用）——
inline constexpr int   kPreviewMaxEdge  = 360;  // 预览光栅最长边
inline constexpr int   kPreviewMinEdge  = 32;
inline constexpr float kPreviewZoomRate = 0.42f; // 共用 0~25 滑条时的折算
inline constexpr float kPreviewMinZoom  = 0.2f;
inline constexpr float kPreviewYawBase  = 45.0f; // 薄片模型起始视角补偿
} // namespace tune

struct GlbTex {
    std::vector<unsigned char> rgba;   // w*h*4
    int w = 0, h = 0;
    bool ok() const { return w > 0 && h > 0 && rgba.size() == (size_t)w * h * 4; }
};

struct GlbTriangle {
    float p[3][3] = {};                // 三个顶点（世界空间，节点变换已应用）
    float uv[3][2] = {};               // 纹理坐标
    float n[3] = {0.0f, 0.0f, 1.0f};   // 面法线（世界空间）
    int   tex = -1;                    // GlbModel::texs 下标；-1 = 无贴图
    float color[3] = {1.0f, 1.0f, 1.0f};
};

struct GlbModel {
    std::vector<GlbTriangle> tris;
    std::vector<GlbTex> texs;
    float aabb[6] = {0, 0, 0, 0, 0, 0};
    float maxDim = 1.0f;
    int meshCount = 0;
    bool valid() const { return !tris.empty(); }
    void clear();
    void center(float& cx, float& cy, float& cz) const;
};

// 读 GLB（中文路径安全：内部 readFileUtf8 → cgltf_parse 内存解析）
bool loadGlbModel(const std::string& absPath, GlbModel& out, std::string& err);

// 与体素预览同一套相机参数（自由预览 / 模拟手持）
struct GlbView {
    float yawDeg = 30.0f, pitchDeg = 0.0f, rollDeg = 0.0f;
    float zoomSize = 1.0f;       // 自由预览：61 itemZoomSize
    bool  simulate = false;      // 模拟：按 renderHandItem 矩阵
    float scale = 1.0f, fovDeg = 72.0f;
    float offX = 0.0f, offY = 0.0f, offZ = 0.0f;
    bool  lighting = true;
};

// 软件光栅化到 w*h RGBA（背景透明；返回 false = 没有可见三角形）
bool renderGlbToRgba(const GlbModel& m, int w, int h, const GlbView& v,
                     std::vector<unsigned char>& rgba);

} // namespace content
} // namespace ui
