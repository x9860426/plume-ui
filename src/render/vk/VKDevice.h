#pragma once
#include "../RenderDevice.h"
#include <atomic>
#include <vector>
#include <unordered_map>

#if defined(UIENGINE_HAS_VULKAN) && UIENGINE_HAS_VULKAN
#define UI_VK_ON 1
#include <vulkan/vulkan.h>
#else
#define UI_VK_ON 0
#endif

namespace ui {

class VKDevice : public RenderDevice {
public:
    VKDevice();
    ~VKDevice() override;

    bool init(void* nativeHandle, int w, int h) override;
    void shutdown() override;
    BackendType type() const override { return BackendType::Vulkan; }

    // ---- 多线程录制/回放（RenderThread 架构）----
    void setRecording(FramePacket* pkt) override;
    bool isRecording() const override { return rec_ != nullptr; }
    void replay(const FramePacket& pkt) override;

    void resize(int w, int h) override;
    void beginFrame() override;
    void endFrame()   override;
    void present()    override;

    void clear(const Color& c) override;
    void setViewport(int x, int y, int w, int h) override;
    void setScissorRect(int x, int y, int w, int h) override;
    void resetScissorRect() override;
    void pushScissorRect(int x, int y, int w, int h) override;
    void popScissorRect() override;
    // 圆角裁剪（SDF 圆角矩形内才画；逻辑坐标 + 像素半径；push 常量随每条命令快照）
    void setRoundClip(float x, float y, float w, float h, float radius) override;
    void clearRoundClip() override;

    uint32_t createTexture(int w, int h, const uint8_t* rgba) override;
    void destroyTexture(uint32_t id) override;

    // ---- 覆盖率场纹理（图片 / 字体抗锯齿）----
    // CPU 侧（SdfGen）已把像素整理成覆盖率场，后端只负责「按原样上传 + 记住类型」；
    // 片元着色器按类型决定受哪个开关/强度控制。
    uint32_t createSdfTexture(int w, int h, const uint8_t* rgba, int kind = 1) override;
    bool     supportsSdfTexture() const override { return true; }
    void     setTextureAA(bool imgAA, float imgStr, bool fontAA, float fontStr) override {
        aaTex_ = imgAA; aaTexStr_ = imgStr; aaFont_ = fontAA; aaFontStr_ = fontStr;
    }
    void     setAAStrength(float s) override { aaStr_ = s; }
    void     setSDFRotation(float deg) override { sdfRot_ = deg; }
    // 全屏 FSAA（FXAA）：逐帧由 AppWindow 从 g_uiCtx.fsaa / fsaaStrength 下发。
    // 关闭或强度 0 时不建资源、不跑后处理，present 直接 blit（零额外开销）。
    void     setFSAA(bool on, float strength) override { fsaaOn_ = on; fsaaStr_ = strength; }

    void drawTrianglesRaw(const Vertex* verts, int vcount,
                       const uint32_t* indices, int icount,
                       uint32_t textureId, bool textured) override;

    void setSDFParams(int mode, float x, float y, float w, float h,
                      float rTL, float rTR, float rBR, float rBL, float thickness) override;

    void setAAEnabled(bool on) override;
    bool aaEnabled() const override { return aaOn_ > 0.5f; }
    // 渲染目标尺寸（逻辑尺寸 / 光栅像素尺寸分离，见 RenderDevice.h 契约注释）
    void setTargetSize(int w, int h) override;
    void setPixelSize(int w, int h)  override;

    // ---- 窗口截图（引擎内拍照，见 RenderDevice.h 契约注释）----
    void requestScreenshot(const char* tag) override;


    // ============================================================
    // 3D 世界背景目标（VU 下体素世界渲进这里，UI 当底图采样合成）
    //
    // 为什么需要：世界渲染器不能另开子窗口（会盖住 UI 且吃掉鼠标输入）。
    // 正确做法（第一代参考项目的同一套）：世界与 UI 共用同一个 VkDevice，
    // 世界渲到一张离屏彩色纹理，UI 在同一个交换链里把它当背景画出来，
    // 悬浮窗/开发工具条自然叠加在世界之上，输入也照常归主窗口。
    //
    // 宿主用法：进世界时 ensureWorldTarget(w,h) 建目标 → 把 image/view 交给
    // 世界渲染器（render_vk）当渲染目标 → 每帧世界渲完，UI 用
    // drawTrianglesRaw(..., worldTexId(), true) 铺一张全屏四边形当底图。
    // ============================================================
#if UI_VK_ON
    bool     ensureWorldTarget(int w, int h) override;
    uint32_t worldTexId() const override { return worldTexId_; }
    bool     beginWorldRender(int, int) override { return true; }
    void     endWorldRender() override {}

    // 设备访问（世界渲染器复用本设备；只读句柄，生命周期归 VKDevice）
    VkDevice         vkDevice()       const { return device_; }
    VkPhysicalDevice vkPhysical()     const { return physical_; }
    VkInstance       vkInstanceHandle() const { return instance_; }
    VkQueue          vkQueueHandle()  const { return queue_; }
    uint32_t         vkQueueFamily()  const { return queueFamily_; }
    VkFormat         vkColorFormat()  const { return VK_FORMAT_R8G8B8A8_UNORM; }
    VkImage          worldColorImage() const { return worldColor_; }
    VkImageView      worldColorView()  const { return worldColorView_; }
    VkImage          worldDepthImage() const { return worldDepth_; }
    VkImageView      worldDepthView()  const { return worldDepthView_; }
#else
    bool     ensureWorldTarget(int, int) override { return false; }
    uint32_t worldTexId() const override { return 0; }
    bool     beginWorldRender(int, int) override { return true; }
    void     endWorldRender() override {}
#endif

private:
#if UI_VK_ON
    // 物理设备内存类型查找（核心/世界目标/FSAA/纹理/截图共用，定义在 VKDevice.cpp）
    static uint32_t findMemoryType(VkPhysicalDevice pd, uint32_t typeFilter,
                                   VkMemoryPropertyFlags props);
    VkInstance               instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice         physical_ = VK_NULL_HANDLE;
    VkDevice                 device_ = VK_NULL_HANDLE;
    VkQueue                  queue_ = VK_NULL_HANDLE;
    uint32_t                 queueFamily_ = 0;
    VkSurfaceKHR             surface_ = VK_NULL_HANDLE;
    VkSwapchainKHR           swapchain_ = VK_NULL_HANDLE;
    VkFormat                 format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D               extent_ = {};
    VkRenderPass             renderPass_ = VK_NULL_HANDLE;
    VkCommandPool            cmdPool_ = VK_NULL_HANDLE;
    VkCommandBuffer          cmd_ = VK_NULL_HANDLE;
    VkSemaphore              imageAvailable_ = VK_NULL_HANDLE;
    VkSemaphore              renderFinished_ = VK_NULL_HANDLE;
    VkFence                  fence_ = VK_NULL_HANDLE;
    // ---- 离屏渲染目标（真·分辨率降档；尺寸=逻辑尺寸 tw_ x th_）----
    // renderPass 渲染到 msaaImage_（MSAA）→ resolve 到 offscreenImage_（单样本），
    // presentImpl 末尾 blit 到交换链 image（1:1=NEAREST / 缩放=LINEAR）。
    // 交换链 image 仅作 blit 目标 + present（fbs_/views_ 随之消亡）。
    VkImage                  msaaImage_ = VK_NULL_HANDLE;
    VkDeviceMemory           msaaMem_ = VK_NULL_HANDLE;
    VkImageView              msaaView_ = VK_NULL_HANDLE;
    VkSampleCountFlagBits    msaaSamples_ = VK_SAMPLE_COUNT_1_BIT;
    VkImage                  offscreenImage_ = VK_NULL_HANDLE;   // resolve 目标 + blit 源
    VkDeviceMemory           offscreenMem_ = VK_NULL_HANDLE;
    VkImageView              offscreenView_ = VK_NULL_HANDLE;
    VkFramebuffer            fb_ = VK_NULL_HANDLE;               // 唯一 fb（离屏，不绑交换链）
    int                      tw_ = 0, th_ = 0;                   // 布局逻辑尺寸（NDC/裁剪基准）
    int                      pw_ = 0, ph_ = 0;                   // 离屏光栅像素尺寸（画质档）
    int pixelW() const { return pw_ > 0 ? pw_ : tw_; }
    int pixelH() const { return ph_ > 0 ? ph_ : th_; }
    uint32_t                 offscreenW_ = 0, offscreenH_ = 0;   // 已建离屏尺寸（幂等判据）
    std::vector<VkImage>     images_;

    // ---- 全屏 FSAA（FXAA）后处理通道 ----
    // 通路：主 renderPass 渲进 offscreen → 采样 offscreen 跑 FXAA 到 fsaaImage_
    //      → blit fsaaImage_ 到交换链。关闭/强度 0 时整条通道不建不跑。
    // 开关/强度两个标量声明在 #if 之外（见「与后端无关的标量状态」），这里只有 Vk 资源。
    VkImage                  fsaaImage_ = VK_NULL_HANDLE;
    VkDeviceMemory           fsaaMem_ = VK_NULL_HANDLE;
    VkImageView              fsaaView_ = VK_NULL_HANDLE;
    VkFramebuffer            fsaaFb_ = VK_NULL_HANDLE;
    VkRenderPass             fsaaPass_ = VK_NULL_HANDLE;
    VkPipeline               fsaaPipe_ = VK_NULL_HANDLE;
    VkPipelineLayout         fsaaPL_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout    fsaaDsl_ = VK_NULL_HANDLE;
    VkDescriptorSet          fsaaDset_ = VK_NULL_HANDLE;
    uint32_t                 fsaaW_ = 0, fsaaH_ = 0;   // 已建尺寸（幂等判据）

    VkPipeline               pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout         pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout    descLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool         descPool_ = VK_NULL_HANDLE;
    VkSampler                sampler_ = VK_NULL_HANDLE;

    VkBuffer                 vbo_ = VK_NULL_HANDLE;
    VkDeviceMemory           vboMem_ = VK_NULL_HANDLE;
    VkBuffer                 ibo_ = VK_NULL_HANDLE;
    VkDeviceMemory           iboMem_ = VK_NULL_HANDLE;
    void*                    vboMapped_ = nullptr;
    void*                    iboMapped_ = nullptr;
    VkDeviceSize             vboCapacity_ = 0;
    VkDeviceSize             iboCapacity_ = 0;

    struct Texture {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkDescriptorSet dset = VK_NULL_HANDLE;
    };
    std::unordered_map<uint32_t, Texture> textures_;
    std::vector<Texture>     retired_;   // 帧内销毁的纹理（延迟到 present 后释放，
                                         // 避免本帧 cmds_ 中悬垂的 dset 导致驱动崩溃）
    // 覆盖率场纹理类型表（1 图片 / 2 字体）：录制侧（UI 线程）记录，随每条
    // VKCmd 的 sdfKind 快照下发给片元着色器；回放侧不查此表。
    std::unordered_map<uint32_t, uint8_t> sdfTexKind_;
    uint32_t nextTexId_ = 1;
    uint32_t whiteTexId_ = 0;

    // ---- 3D 世界背景目标（见 ensureWorldTarget 契约注释）----
    // 独立于 textures_ 管理（不被纹理回收路径误删）；presentImpl 里对
    // worldTexId_ 走专用 dset 分支。worldColor_ 每帧被世界渲染器当
    // COLOR_ATTACHMENT 写、被 UI 当 SHADER_READ_ONLY 采样：
    //   世界 render pass: COLOR_ATTACHMENT → SHADER_READ_ONLY
    //   UI 采样期间保持 SHADER_READ_ONLY（UI 不改它的布局）
    //   下一帧世界 render pass 再转回 COLOR_ATTACHMENT（内容整帧重画）
    VkImage          worldColor_ = VK_NULL_HANDLE;
    VkDeviceMemory   worldColorMem_ = VK_NULL_HANDLE;
    VkImageView      worldColorView_ = VK_NULL_HANDLE;
    VkImage          worldDepth_ = VK_NULL_HANDLE;
    VkDeviceMemory   worldDepthMem_ = VK_NULL_HANDLE;
    VkImageView      worldDepthView_ = VK_NULL_HANDLE;
    VkDescriptorSet  worldDset_ = VK_NULL_HANDLE;
    int              worldW_ = 0, worldH_ = 0;
    uint32_t         worldTexId_ = 0;   // 保留的固定 id（不与 nextTexId_ 冲突）

    std::vector<Vertex>   verts_;
    std::vector<uint32_t> indices_;
    // VK 命令结构移至 FramePacket::VKCmd（跨线程 POD；录制侧记逻辑
    // 纹理 id，dset 查找挪到回放时进行——计算线程不读 textures_ 映射）
    std::vector<FramePacket::VKCmd> cmds_;
#endif  // UI_VK_ON

    // ---- 与后端无关的标量状态 ----
    // setTextureAA / setAAStrength / setSDFRotation / setFSAA 这些接口的 inline 实现在本头里
    // 是「无条件」存在的（它们写的就是这份状态），所以字段也必须无条件声明 ——
    // 否则 UI_VK_ON=0 的构建（Android 关 Vulkan）一到这儿就 undeclared identifier。
    // 裁剪栈当前状态（VK 帧缓冲原点在左上，与 UI 坐标一致，无需翻转）
    struct ScRect { int x, y, w, h; };
    std::vector<ScRect>  scStack_;
    ScRect               scCur_{0, 0, 0, 0};
    bool                 scOn_ = false;
    float                aaOn_ = 1.0f;   // SDF 软边 AA（1=开 0=硬边）
    float                aaStr_ = 1.0f;  // 矢量图软边强度倍数（uAAOn 实际下发值）
    float                sdfRot_ = 0.0f; // SDF 图元整体旋转角（度）
    // 圆角裁剪状态（逻辑坐标 + 半径；rClipR_<=0 = 不裁；随每条 VKCmd 快照）
    float                rClipX_ = 0, rClipY_ = 0, rClipW_ = 0, rClipH_ = 0, rClipR_ = 0;
    // 全屏 FSAA 开关/强度：只有 GL 后端真正消费，但接口 inline 实现在本头里无条件存在
    bool                 fsaaOn_ = false;
    float                fsaaStr_ = 0.0f;
    // 纹理抗锯齿（图片 / 字体各自独立开关 + 强度）
    bool                 aaTex_ = true;
    bool                 aaFont_ = true;
    float                aaTexStr_ = 1.0f;
    float                aaFontStr_ = 1.0f;


    int    sdfMode_ = 0;
    float  sdfX_ = 0, sdfY_ = 0, sdfW_ = 0, sdfH_ = 0;
    float  sdfRadiusTL_ = 0, sdfRadiusTR_ = 0, sdfRadiusBR_ = 0, sdfRadiusBL_ = 0;
#if UI_VK_ON
    float  sdfThickness_ = 0;

    void*                    native_ = nullptr;
    bool                     ready_  = false;

    bool recreate();
    void destroySwapchainDeps();
    // FSAA 资源（render pass / 管线布局 / 管线 / 目标图 / fb / dset）按需建，
    // 尺寸变化重建目标图与 fb；presentImpl 在 GPU 空闲点调用。
    bool ensureFsaa();
    // 三段「缺就建」：常驻对象（render pass/dsl/layout/pipeline）、目标图与 fb、描述符集
    bool buildFsaaStatics();
    bool buildFsaaTarget(uint32_t w, uint32_t h);
    bool buildFsaaSet();
    void destroyFsaa();
    // 离屏目标（msaa/offscreen image+view+fb）按需重建：tw_/th_ 变化或
    // 首次（renderPass_ 已存在前提）；调用方须在渲染线程/设备空闲点
    void ensureOffscreen();
    bool createPipeline();
    // forceId 非 0 时用指定 id 注册（回放路径：id 由录制侧分配，不推进
    // nextTexId_）；为 0 时自增分配（直通路径）
    uint32_t createTextureInternal(int w, int h, const uint8_t* rgba,
                                   uint32_t forceId = 0);
    void freeTexture(const Texture& t);
    void flushRetired();
    // 帧提交实现（数据源参数化：直通=成员，回放=帧包；渲染线程执行）
    void presentImpl(const std::vector<Vertex>& verts,
                     const std::vector<uint32_t>& indices,
                     const std::vector<FramePacket::VKCmd>& cmds,
                     const Color& clearColor);
    VkCommandBuffer beginOneShot();
    void endOneShot(VkCommandBuffer cmd);
    void transitionImageLayout(VkCommandBuffer cmd, VkImage image,
                               VkImageLayout oldLayout, VkImageLayout newLayout);
    void ensureBuffers(VkDeviceSize vbytes, VkDeviceSize ibytes);
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkMemoryPropertyFlags props, VkBuffer& buf, VkDeviceMemory& mem);
#endif
    // ---- 多线程渲染：交换链重建请求（跨线程） ----
    // 多线程模式下渲染线程可能正在回放本设备（presentImpl 执行中），
    // 主线程 resize 不能立即重建（vkDeviceWaitIdle/销毁交换链与回放
    // 竞争）——只挂请求，presentImpl 开头由渲染线程串行消费；
    // 单线程直通路径 resize() 内立即重建，此标志恒 false 零开销
    std::atomic<bool> resizePending_{false};

    // ---- 渲染目标尺寸变更请求（跨线程）----
    // setTargetSize 主线程只写纯数据（tw_/th_ + 此标记），presentImpl
    // 开头（渲染线程）waitFence 后消费——GPU 空闲点重建离屏资源
    std::atomic<bool> targetDirty_{true};   // 首帧必建

    // ---- 多线程录制状态（无条件编译：setRecording/isRecording 接口签名
    //      依赖 rec_，stub 构建也必须可编译；stub 实现为空置 nullptr）----
    // 录制目标（计算线程持有；nullptr=直通）。几何数据录制时直写 rec_
    //（零拷贝、包池容量跨帧复用），present 打包纹理命令。
    FramePacket* rec_ = nullptr;
    // 帧内外累积的纹理创建/销毁命令（present 时移交包；跨帧不清——
    // 两帧之间的图集烘焙命令随下一个包走，不丢失）
    std::vector<FramePacket::VKTexCmd> texCmdsRec_;

    Color  clearColor_{0.10f, 0.11f, 0.14f, 1.f};
    bool   drawWarned_ = false;

    // ---- 窗口截图（请求-消费，跨线程安全；同 GLDevice 语义）----
    // tag 先写后 store-release；presentImpl（渲染线程/主线程直通）
    // renderPass 后 blit 到 staging，present 完成等 fence 读回调 PNG
    void ensureShotStaging();          // 懒创建/尺寸变化重建 host-visible staging
    std::atomic<bool> shotReq_{false};
    char shotTag_[64] = {0};
#if UI_VK_ON
    VkImage        shotImg_ = VK_NULL_HANDLE;      // 线性平铺读回目标
    VkDeviceMemory shotMem_ = VK_NULL_HANDLE;
    VkExtent2D     shotExtent_ = {};               // staging 建立时尺寸（≠extent_ 时重建）
#endif
};

} // namespace ui