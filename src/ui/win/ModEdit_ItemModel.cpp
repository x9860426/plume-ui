// 模组编辑页 · 道具/3D方块 模型：图片转体素（61 buildItemVoxelsFromImage）+ glb 预览
// （由原 WinHandlers_ModEdit.cpp 拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include "core/Assets.h"         // ui::listFiles：读目录唯一入口
#include <cctype>
#include <cmath>
#include <cstdio>

namespace ui {

namespace moded {

// ============================================================
// 道具/3D方块 模型：图片转体素（61 buildItemVoxelsFromImage）+ glb 预览
// ============================================================

int itemLayersFromThickness(float thickness) {
    int layers = (int)(thickness + 0.5f);
    if (layers < 1) layers = 1;
    if (layers > 32) layers = 32;
    return layers;
}

// 重建体素模型（厚度/凹凸变了才重建；force 强制）
void itemModelRebuild(State& st, bool force) {
    if (st.itemModelKind_ != 2) { st.itemModel_.clear(); st.itemModelBuildKey_ = -1.0f; return; }
    if (st.itemModelSrcRel_.empty()) return;
    const float key = st.itemEditThickness_ * 100.0f + (float)st.itemEditBumpMode_ * 1.0f;
    if (!force && st.itemModel_.valid() && fabsf(key - st.itemModelBuildKey_) < 0.01f) return;

    std::string err;
    content::ItemModel m;
    const bool ok = content::buildItemModelFromPng(assetPath(st.itemModelSrcRel_.c_str()),
                                                   0.1f, itemLayersFromThickness(st.itemEditThickness_),
                                                   128, st.itemEditBumpMode_, m, err);
    if (ok) {
        st.itemModel_ = std::move(m);
        st.itemModelBuildKey_ = key;
        UI_LOG_INFO("item model built: %s voxels=%d faces=%d src=%dx%d", st.itemModelSrcRel_.c_str(),
                    st.itemModel_.voxelCount, (int)st.itemModel_.faces.size(),
                    st.itemModel_.srcW, st.itemModel_.srcH);
    } else {
        st.itemModel_.clear();
        // 记下指纹：失败不每帧重试（改厚度/凹凸或重新导入才会再试）
        st.itemModelBuildKey_ = key;
        st.saveTip_ = err.empty() ? "模型转换失败" : ("模型转换失败：" + err);
        st.saveTipT_ = ui::kHintStaySec;
    }
}

// 导入图片 → 存 engine/models/items/<id>_src.png → 转体素（61 导入图片转换）
bool itemSetModelFromPng(State& st, const std::string& absSrc) {
    if (st.editId_.empty()) {
        st.saveTip_ = "请先填写ID再导入";
        st.saveTipT_ = ui::kHintStaySec;
        return false;
    }
    const std::string rel = content::itemSrcPngRel(st.editId_);
    if (!content::copyToAsset(absSrc, rel)) {
        st.saveTip_ = "源图复制失败（检查文件权限）";
        st.saveTipT_ = ui::kHintStaySec;
        return false;
    }
    st.itemModelSrcRel_ = rel;
    st.itemModelKind_ = 2;
    size_t sl = absSrc.find_last_of("\\/");
    st.itemModelName_ = (sl == std::string::npos) ? absSrc : absSrc.substr(sl + 1);
    st.itemModelGlbRel_.clear();
    itemModelRebuild(st, true);
    if (st.itemModel_.valid()) {
        char b[128];
        snprintf(b, sizeof(b), "模型已生成：%d 体素 / %d 面", st.itemModel_.voxelCount,
                 (int)st.itemModel_.faces.size());
        st.saveTip_ = b;
    }
    st.saveTipT_ = ui::kHintStaySec;
    return true;
}

// 导入 glb → 存 engine/models/items/<id>.glb（61「导入/更改」）
bool itemSetModelFromGlb(State& st, const std::string& absSrc) {
    if (st.editId_.empty()) {
        st.saveTip_ = "请先填写ID再导入";
        st.saveTipT_ = ui::kHintStaySec;
        return false;
    }
    const std::string rel = content::itemGlbRel(st.editId_);
    if (!content::copyToAsset(absSrc, rel)) {
        st.saveTip_ = "模型复制失败（检查文件权限）";
        st.saveTipT_ = ui::kHintStaySec;
        return false;
    }
    st.itemModelGlbRel_ = rel;
    st.itemModelKind_ = 1;
    st.itemModelSrcRel_.clear();
    st.itemModel_.clear();
    st.itemModelBuildKey_ = -1.0f;
    size_t sl = absSrc.find_last_of("\\/");
    st.itemModelName_ = (sl == std::string::npos) ? absSrc : absSrc.substr(sl + 1);
    // 临时扩展补丁：UI 侧 cgltf 解析 + 软件光栅化，不依赖引擎内核
    if (itemGlbLoad(st)) {
        char b[160];
        snprintf(b, sizeof(b), "glb 已载入：%d 三角形 / %d 网格", (int)st.itemGlb_.tris.size(), st.itemGlb_.meshCount);
        st.saveTip_ = b;
    } else if (st.saveTip_.empty()) {
        st.saveTip_ = "glb 已保存，但载入失败";
    }
    st.saveTipT_ = ui::kHintStaySec;
    return true;
}

// 道具快捷选择：扫目录里的图片（61 renderItemQuickSelection）
// 读目录统一走 ui::listFiles（绝对路径直通，后缀过滤在那里做）
std::string itemQuickDefaultDir() {
    return assetPath(content::itemModelDirRel().c_str());
}

void itemQuickScan(State& st) {
    if (st.itemQuickDirAbs_.empty()) st.itemQuickDirAbs_ = itemQuickDefaultDir();
    st.itemQuickPaths_.clear();
    st.itemQuickNames_.clear();
    st.itemQuickThumbRects_.clear();
    st.itemQuickImportBtns_.clear();
    const std::vector<std::string> files =
        ui::listFiles(st.itemQuickDirAbs_, ".png,.jpg,.jpeg,.bmp,.tga,.gif,.webp", 0);
    for (const std::string& p : files) {
        const size_t slash = p.find_last_of("/\\");
        st.itemQuickPaths_.push_back(p);
        st.itemQuickNames_.push_back(slash == std::string::npos ? p : p.substr(slash + 1));
    }
    st.itemQuickHover_ = -1;
    st.itemQuickScanPending_ = false;
}

// 载入 glb（临时扩展补丁）：只走 UI 侧解析，不依赖引擎内核
bool itemGlbLoad(State& st) {
    st.itemGlb_.clear();
    st.itemGlbHash_ = 0;
    if (st.itemModelGlbRel_.empty()) return false;
    std::string err;
    const bool ok = content::loadGlbModel(assetPath(st.itemModelGlbRel_.c_str()), st.itemGlb_, err);
    if (!ok) {
        st.saveTip_ = err.empty() ? "glb 载入失败" : ("glb 载入失败：" + err);
        st.saveTipT_ = ui::kHintStaySec;
    }
    return ok;
}

// 图像系统按 GL 约定（第 0 行 = 底）上传，而光栅缓冲第 0 行 = 顶 → 上传前翻转一次
void flipRowsForGl(std::vector<unsigned char>& px, int w, int h) {
    if (w <= 0 || h <= 0 || px.size() != (size_t)w * h * 4) return;
    const size_t row = (size_t)w * 4;
    for (int y = 0; y < h / 2; y++) {
        unsigned char* a = px.data() + (size_t)y * row;
        unsigned char* b = px.data() + (size_t)(h - 1 - y) * row;
        for (size_t i = 0; i < row; i++) {
            const unsigned char t = a[i];
            a[i] = b[i];
            b[i] = t;
        }
    }
}

// 按当前相机参数把 glb 光栅化成纹理（参数不变就复用，避免每帧重算）
void itemGlbEnsureTexture(RenderDevice* dev, State& st, float w, float h) {
    if (!dev || !st.itemGlb_.valid() || w < 8.0f || h < 8.0f) return;

    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f, zoom = 1.0f;
    bool sim = (st.itemEditRenderMode_ == 1);
    float scale = st.itemEditScale_, fov = st.itemEditFov_;
    float ox = st.itemEditOffX_, oy = st.itemEditOffY_, oz = st.itemEditOffZ_;
    if (sim) {
        yaw = st.itemEditRotY_; pitch = st.itemEditRotX_; roll = st.itemEditRotZ_;
    } else {
        // glb 这批道具多是「薄片」卡面（厚度远小于长宽），完全按方块预览的 30° 起始角看是
        // 一条线，看着像没渲染；起始角偏到接近正视，拖拽依旧直接改 devBase 值，不会跳
        yaw = st.devBaseEditPreviewYaw_ + content::tune::kPreviewYawBase;
        pitch = st.devBaseEditPreviewPitch_;
        // glb 已归一化到 maxDim=1（体素是 0.1 一格的世界单位），所以放大系数按比例缩小，
        // 否则同一个 0~25 的滑条会把模型放大十几倍直接糊满画布
        zoom = (0.1f + st.itemEditZoom_ * 24.9f) * content::tune::kPreviewZoomRate;
        if (zoom < content::tune::kPreviewMinZoom) zoom = content::tune::kPreviewMinZoom;
    }

    // 参数指纹（fnv1a 逐字段混入，避免 xor 撞车导致「拖了不刷新」）
    uint32_t key = 2166136261u;
    auto fb = [&key](float f) {
        union { float f; uint32_t u; } u;
        u.f = f;
        key = (key ^ u.u) * 16777619u;
    };
    fb(w); fb(h); fb(yaw); fb(pitch); fb(roll); fb(zoom); fb(scale);
    fb(fov); fb(ox); fb(oy); fb(oz); fb(sim ? 1.0f : 0.0f);
    if (st.itemGlbTex_ && key == st.itemGlbHash_) return;

    // 光栅分辨率：跟着预览矩形比例，最长边固定（够看又不卡）
    int tw = (int)w, th = (int)h;
    const float maxSide = (float)content::tune::kPreviewMaxEdge;
    if (tw > th) {
        if (tw > maxSide) { th = (int)(th * maxSide / tw); tw = (int)maxSide; }
    } else {
        if (th > maxSide) { tw = (int)(tw * maxSide / th); th = (int)maxSide; }
    }
    if (tw < content::tune::kPreviewMinEdge) tw = content::tune::kPreviewMinEdge;
    if (th < content::tune::kPreviewMinEdge) th = content::tune::kPreviewMinEdge;

    content::GlbView gv;
    gv.yawDeg = yaw; gv.pitchDeg = pitch; gv.rollDeg = roll;
    gv.zoomSize = zoom;
    gv.simulate = sim;
    gv.scale = scale; gv.fovDeg = fov;
    gv.offX = ox; gv.offY = oy; gv.offZ = oz;
    gv.lighting = true;

    std::vector<unsigned char> rgba;
    if (!content::renderGlbToRgba(st.itemGlb_, tw, th, gv, rgba)) return;
    flipRowsForGl(rgba, tw, th);
    // 纹理句柄交给图像系统（唯一图片入口），旧纹理由它负责销毁
    const ui::ImageTex& img = ui::g_images.uploadRgba(dev, "glbpreview|" + st.itm_.id,
                                                      rgba.data(), tw, th);
    if (!img.ok()) return;
    st.itemGlbTex_ = img.tex;
    st.itemGlbTexW_ = tw; st.itemGlbTexH_ = th;
    st.itemGlbHash_ = key;
    dev->setTextureFilter(st.itemGlbTex_, true);
}

// 把光栅结果贴到预览矩形（后台透明，叠在深灰底上）
void itemGlbDraw(RenderDevice* dev, const State& st, const Rect& dst) {
    if (!dev || !st.itemGlbTex_) return;
    ui::ImageTex img;
    img.tex = st.itemGlbTex_;
    img.w = st.itemGlbTexW_;
    img.h = st.itemGlbTexH_;
    ui::g_images.draw(dev, img, dst, 1.0f, Color(1, 1, 1, 1));
}

// 从注册表/磁盘恢复道具模型（61：modelType 1=glb，2=图片转体素）
bool assetExistsRel(const std::string& rel) {
    if (rel.empty()) return false;
    return plat::createFileSystem()->exists(assetPath(rel.c_str()));
}

void itemApplyModel(State& st, const std::string& modelPath, const std::string& srcPath,
                   int modelType, const std::string& id) {
    st.itemGlb_.clear();
    st.itemGlbHash_ = 0;
    st.itemModel_.clear();
    st.itemModelBuildKey_ = -1.0f;
    st.itemModelSrcRel_.clear();
    st.itemModelGlbRel_.clear();
    st.itemModelName_.clear();
    st.itemModelKind_ = 0;
    if (id.empty()) return;

    const std::string glbRel = modelPath.empty() ? content::itemGlbRel(id) : modelPath;
    const std::string srcRel = srcPath.empty() ? content::itemSrcPngRel(id) : srcPath;
    const bool hasSrc = assetExistsRel(srcRel);
    const bool hasGlb = assetExistsRel(glbRel);

    bool useSrc = (modelType == 2 && hasSrc);
    bool useGlb = (modelType == 1 && hasGlb);
    if (!useSrc && !useGlb) {            // lua 没写 modelType 或文件缺 → 看磁盘有什么
        if (hasSrc && !hasGlb) useSrc = true;
        else if (hasGlb && !hasSrc) useGlb = true;
        else if (hasSrc) useSrc = true;
    }
    if (useSrc) {
        st.itemModelKind_ = 2;
        st.itemModelSrcRel_ = srcRel;
        st.itemModelName_ = srcRel;
        itemModelRebuild(st, true);
        return;
    }
    if (useGlb) {
        st.itemModelKind_ = 1;
        st.itemModelGlbRel_ = glbRel;
        st.itemModelName_ = glbRel;
        itemGlbLoad(st);
    }
}

}  // namespace moded

}  // namespace ui
