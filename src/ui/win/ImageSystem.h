#pragma once
// ============================================================
// 图像系统（全引擎唯一图片绘制入口）
//
// 存在根因：同一件事（读 PNG → 建纹理 → 画贴图四角）原先在多个
// 处理器里各写一遍（二维码一处、图标一处必有第二处），字形与图标
// 缩小时还会因为「原图 256px 直接缩到 24px」产生锯齿——一次收编解决：
//
//   1) 解码   ：readFileUtf8 取字节 → stbi 内存解码（中文路径可用）
//   2) 抗锯齿 ：面积平均（box）重采样到目标像素，**预乘 alpha** 计算，
//               缩放前先滤波 = 真正消除缩小时的摩尔纹/锯齿与白边
//   3) 纹理   ：createTexture 上传并缓存（同图同尺寸只解码一次）
//   4) 绘制   ：贴图四角，vColor 乘算（主题着色 + 淡入淡出）
//
// 使用规则：任何页面/窗口需要显示图片一律走 g_images，禁止再自写
// stbi + createTexture + drawTriangles 三件套（规范：收编唯一实现）。
// ============================================================
#include "core/Math.h"
#include "render/RenderDevice.h"
#include <string>
#include <unordered_map>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {

// 图像句柄：纹理 + 烘焙尺寸（页面只持句柄，不持纹理 id）
struct ImageTex {
    uint32_t tex = 0;
    int w = 0;
    int h = 0;
    // uploadRgba 的像素指纹：内容没变就复用同一张 GPU 纹理，不再每帧销毁重建
    // （VK 每次重建 = 一次完整图像上传 + 一张新描述符；每帧 6 个面重传会把
    //   描述符池/显存顶爆，重建失败的那个 id 就永久回退白纹理 → 面变白）
    uint64_t hash = 0;
    bool ok() const { return tex != 0 && w > 0 && h > 0; }
};

class ImageSystem {
public:
    // relPath 相对资源根（如 UI_ICON("notice.png")）
    // maxPx   烘焙边长上限（像素）：建议 = 显示像素 × 2；0 = 保持原尺寸。
    //         缩小时按面积平均抗锯齿，放大不模糊（不超过原图）
    const ImageTex& load(RenderDevice* dev, const char* relPath, int maxPx = 96);

    // 上传一块现成 RGBA（软件光栅化预览等动态图）。同 key 再次调用会替换旧纹理，
    // 句柄生命周期由本系统持有 —— 调用方不要再自己 create/destroyTexture。
    const ImageTex& uploadRgba(RenderDevice* dev, const std::string& key,
                               const uint8_t* rgba, int w, int h);

    // 释放某个动态 key 的纹理。只给「有上限的缓存」用（如地图瓦片：超过上限必须真释放显存）。
    // 普通页面不要调 —— 缓存与设备重建归本系统兜底。释放后该 key 的句柄失效，下次 uploadRgba 重新上传。
    void release(RenderDevice* dev, const std::string& key);

    // 只读图片原始宽高（不建纹理、不解全像素）：画板「按图片真实大小摆元素」用
    bool probeSize(const char* relPath, int& w, int& h);

    // 只读图片不透明内容的包围盒（归一化 0~1，按 alpha 扫）。
    // 工具栏「图标可见边长 = 钮径 × 占比」要反折算纹理边长：图换了一套、
    // 四周留白变了，写死的占比就会让图标撑出圆底 —— 所以按图实测，结果会缓存。
    bool probeAlphaBox(const char* relPath, float& x0, float& y0, float& x1, float& y1);

    // 画到 dst（拉伸铺满）。tint 乘算：白色图标 → tint 即图标颜色（主题单源）
    void draw(RenderDevice* dev, const ImageTex& img, const Rect& dst,
              float alpha = 1.0f, const Color& tint = Color(1, 1, 1, 1));

    // 设备重建 / 内容切换整体释放纹理（缓存随之清空，下次访问重新解码）
    void releaseAll();

private:
    std::unordered_map<std::string, ImageTex> cache_;
};

extern ImageSystem g_images;

} // namespace ui
