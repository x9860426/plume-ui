#pragma once
// ============================================================
// 道具/3D方块 模型（61 UIManagerItemEdit.inl 的体素路线原样搬运）
//
// 61 的 glb 预览依赖引擎里的 glb::loadGLB —— 引擎删除后它是桩实现
// （inline bool loadGLB(...) { return false; }），所以 61 里真正能出图
// 的只有「图片转体素」这条链路。这里把那条链路完整搬过来：
//   buildItemModelFromPng  ← buildItemVoxelsFromImage
//   drawItemModel          ← 体素分支（自由预览 / 模拟手持两种投影）
//
// 数据分两层，与 61 一致：
//   voxels  每个像素 1~maxLayers 个（z 正负双份镜像）
//   faces   6 方向面剔除后的外部面（渲染只遍历这一层）
// ============================================================
#include "core/Math.h"
#include "render/RenderTypes.h"

#include <string>
#include <vector>

namespace ui {

class RenderDevice;

namespace content {

struct ItemVoxel {
    float x = 0.0f, y = 0.0f, z = 0.0f;   // 模型坐标（未归一化）
    float r = 1.0f, g = 1.0f, b = 1.0f;
    int ix = 0, iy = 0, iz = 0;           // 整数网格（面剔除用）
};

struct ItemVoxelFace {
    float cx = 0.0f, cy = 0.0f, cz = 0.0f; // 体素中心
    float r = 1.0f, g = 1.0f, b = 1.0f;
    int dir = 0;                          // 0 +x / 1 -x / 2 +y / 3 -y / 4 +z / 5 -z
};

struct ItemModel {
    std::vector<ItemVoxelFace> faces;
    float aabb[6] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float maxDim = 1.0f;
    float pixelSize = 0.1f;
    int srcW = 0, srcH = 0;
    int voxelCount = 0;

    bool valid() const { return !faces.empty(); }
    void clear();
    // 中心（渲染时做居中偏移）
    void center(float& cx, float& cy, float& cz) const;
};

// 图片转体素（61 buildItemVoxelsFromImage 原样）：
//   pixelSize     每像素世界尺寸（61 固定 0.1）
//   maxLayers     亮度厚度上限（61 用「厚度」输入）
//   alphaThreshold 透明阈值（61 用 128）
//   bumpMode      0 完全平面 / 1 暗则凹 / 2 暗则凸
// 失败时 err 带原因（无文件 / 解码失败 / 全透明）。
bool buildItemModelFromPng(const std::string& absPath, float pixelSize, int maxLayers,
                           int alphaThreshold, int bumpMode, ItemModel& out, std::string& err);

// 预览绘制参数（自由预览 / 模拟手持）
struct ItemViewParams {
    Rect  view;                       // 画布区域（顶点坐标）
    float yawDeg = 0.0f, pitchDeg = 0.0f, rollDeg = 0.0f;
    float zoomSize = 1.0f;            // 61 itemZoomSize（0.1~25）
    bool  lighting = true;
    bool  wireframe = false;
    // simulate=true 时按 61「模拟」的 renderHandItem 矩阵投影
    bool  simulate = false;
    float scale = 1.0f;               // g_editHandScale
    float fovDeg = 72.0f;             // g_editHandFov
    float offX = 0.0f, offY = 0.0f, offZ = 0.0f;
    // 挖/放动作（61 handActionType/Phase）：1 挖 / 2 放，走到 1 归零
    int   animType = 0;
    float animPhase = 1.0f;
    float animScale = 1.0f;
};

// 画家算法 + 顶点色光照 + 可选线框（一次 drawTriangles 提交）
void drawItemModel(RenderDevice* dev, const ItemModel& m, const ItemViewParams& p);

// 相对资源根的存储目录（61：assets/item_models / item_src；本项目沿用 engine/models/items）
std::string itemModelDirRel();
std::string itemSrcDirRel();
std::string itemGlbRel(const std::string& id);       // engine/models/items/<id>.glb
std::string itemSrcPngRel(const std::string& id);    // engine/models/items/<id>_src.png

// 复制外部文件到资源根下的相对路径（UTF-8 安全；已存在则覆盖）
bool copyToAsset(const std::string& absSrc, const std::string& relDst);

// 任意图片 → size×size 方图（比 contain，等比装入，四周透明），存到相对路径
// 图标导入用：61 saveItemIcon（128×128）同一口径
bool writeSquareIconPng(const std::string& absSrc, const std::string& relDst, int size);

} // namespace content
} // namespace ui
