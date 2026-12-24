#pragma once
#include "../RenderDevice.h"
#include <array>
#include <atomic>
#include <set>
#include <unordered_map>
#include <vector>

namespace ui {

class GLDevice : public RenderDevice {
public:
    GLDevice();
    ~GLDevice() override;

    bool init(void* nativeHandle, int w, int h) override;
    void shutdown() override;
    BackendType type() const override { return BackendType::OpenGL; }

    // ---- 多线程录制/回放（RenderThread 架构）----
    void setRecording(FramePacket* pkt) override { rec_ = pkt; }
    bool isRecording() const override { return rec_ != nullptr; }
    void replay(const FramePacket& pkt) override;
    // 渲染线程粘性上下文释放（线程调度器挂起前调用；见
    // RenderDevice.h 契约注释——粘性绑定消除逐包跨线程迁移开销）
    void releaseThreadContext() override;

    // ---- 窗口截图（引擎内拍照，见 RenderDevice.h 契约注释）----
    void requestScreenshot(const char* tag) override;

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
    // 圆角裁剪（SDF 圆角矩形内才画；逻辑坐标 + 像素半径；片元着色器乘覆盖率，弧线 AA）
    void setRoundClip(float x, float y, float w, float h, float radius) override;
    void clearRoundClip() override;

    uint32_t createTexture(int w, int h, const uint8_t* rgba) override;
    uint32_t createSdfTexture(int w, int h, const uint8_t* rgba, int kind = 1) override;
    bool supportsSdfTexture() const override { return true; }
    void setTextureAA(bool imgAA, float imgStr, bool fontAA, float fontStr) override {
        aaTex_ = imgAA; aaTexStr_ = imgStr; aaFont_ = fontAA; aaFontStr_ = fontStr;
    }
    void setAAStrength(float s) override { aaStr_ = s; }
    void destroyTexture(uint32_t id) override;
    void setTextureFilter(uint32_t id, bool linear) override;
    bool supportsTextureUpdate() const override { return true; }
    bool updateTexture(uint32_t id, int w, int h, const uint8_t* rgba) override;
    uint32_t registerExternalTexture(uint32_t glTexId, int w, int h) override;

    void drawTrianglesRaw(const Vertex* verts, int vcount,
                       const uint32_t* indices, int icount,
                       uint32_t textureId, bool textured) override;

    void setSDFParams(int mode, float x, float y, float w, float h,
                      float rTL, float rTR, float rBR, float rBL, float thickness) override;
    void setSDFRotation(float deg) override { sdfRot_ = deg; }

    void setAAEnabled(bool on) override;
    bool aaEnabled() const override { return aaOn_ > 0.5f; }
    // 全屏抗锯齿（FSAA）：present 前整帧一趟 FXAA（见 RenderDevice.h 契约注释）
    void setFSAA(bool on, float strength) override { fsaaOn_ = on; fsaaStrength_ = strength; }
    // 窗口外角 SDF 圆角遮罩（present 上屏时乘覆盖率 + 预乘 alpha；见 RenderDevice.h 契约注释）
    void setWindowCornerMask(float radius, float winW, float winH) override {
        cornerR_ = radius; cornerWinW_ = winW; cornerWinH_ = winH;
    }
    // 渲染目标尺寸（逻辑尺寸 / 光栅像素尺寸分离，见 RenderDevice.h 契约注释）
    void setTargetSize(int w, int h) override;
    void setPixelSize(int w, int h)  override;

    // ---- 世界离屏目标（见 RenderDevice.h 契约注释）----
    bool ensureWorldTarget(int w, int h) override;
    uint32_t worldTexId() const override { return worldTexId_; }
    bool beginWorldRender(int w, int h) override;
    void endWorldRender() override;

private:
    bool compileShaders();
    // ---- 帧内合批（SDFMode=0 纯色/纹理路径）----
    // 连续相同纹理的绘制合并为一次缓冲上传 + 一次 draw call；批内
    // 顶点/索引按提交顺序追加（渲染效果与逐元素绘制逐位一致——
    // 相同数据、相同顺序、相同混合栈）。SDF 路径（uniform 逐绘制）
    // 与裁剪/视口/清屏状态变化时强制拆批保序。
    void flushBatch();
    std::vector<Vertex>    batchV_;   // 批累积顶点（clear 保容量跨帧复用）
    std::vector<uint32_t>  batchI_;   // 批累积索引（偏移=追加时批内顶点数）
    uint32_t batchTex_ = 0;           // 当前批纹理 id（0=纯色 whiteTex）
    bool     batchValid_ = false;     // 批状态已初始化（batchTex_ 有效）

    // 多线程录制目标（计算线程持有；nullptr=直通模式）。不拥有指针，
    // 生命周期由 RenderThread 池管理（acquire→setRecording→submit）
    FramePacket* rec_ = nullptr;

    void*  native_ = nullptr;
    int    w_ = 0, h_ = 0;          // 物理窗口尺寸（blit 目标区域/截图尺寸）
    bool   ready_ = false;
    int    swapInterval_ = -1;      // 已下发的 glfwSwapInterval（帧率单源变化时重下发）

    // ---- 离屏渲染目标（真·画质：逻辑尺寸 / 光栅像素尺寸分离）----
    // 所有绘制按 NDC（基准=逻辑尺寸 tw_ x th_）光栅化到 pw_ x ph_ 的
    // MSAA FBO，present 时 blit 到默认帧缓冲（1:1=NEAREST；缩放=先
    // NEAREST resolve 到单样本 FBO、再 LINEAR 缩放——MSAA read fb 的
    // blit 规范要求 NEAREST）。GPU 真实负载 = pw_ x ph_，布局零感知。
    // targetDirty_ 跨线程置位（两个 set*Size 纯数据写入），FBO 重建延迟
    // 到持上下文线程（直通 beginFrame / 回放 replay BeginFrame）。
    int    tw_ = 0, th_ = 0;              // 布局逻辑尺寸（NDC/裁剪基准）
    int    pw_ = 0, ph_ = 0;              // 离屏光栅像素尺寸（画质档）
    float pixelSx() const { return (tw_ > 0 && pw_ > 0) ? (float)pw_ / tw_ : 1.0f; }
    float pixelSy() const { return (th_ > 0 && ph_ > 0) ? (float)ph_ / th_ : 1.0f; }
    bool   targetDirty_ = true;           // 首帧必建
    unsigned msaaFbo_ = 0;                // MSAA 离屏帧缓冲（renderbuffer 附件）
    unsigned msaaColorRB_ = 0;            // MSAA 颜色 renderbuffer（tw_ x th_ x samples）
    int     msaaSamplesGL_ = 0;           // 窗口默认帧缓冲实际样本数（init 查询）
    unsigned resolveFbo_ = 0;             // 单样本中间 FBO（非 1:1 放大路径用）
    unsigned resolveTex_ = 0;             // 单样本纹理附件（tw_ x th_）

    unsigned program_  = 0;
    unsigned vao_      = 0;
    unsigned vbo_      = 0;
    unsigned ibo_      = 0;
    int     locResolution_ = -1;
    int     locTex_        = -1;
    int     locSDFMode_    = -1;
    int     locRectPos_    = -1;
    int     locRectSize_   = -1;
    int     locRadiusTL_   = -1;
    int     locRadiusTR_   = -1;
    int     locRadiusBR_   = -1;
    int     locRadiusBL_   = -1;
    int     locBorderThk_  = -1;

    int     locAAOn_       = -1;
    // 倾斜页面的页面坐标 SDF（屏幕 → 页面 逆单应，行主序 3×3）
    int     locPageOn_     = -1;
    int     locSDFRot_     = -1;
    int     locPageInv0_   = -1;
    int     locPageInv1_   = -1;
    int     locPageInv2_   = -1;
    int     locClipOn_     = -1;      // uClipOn：圆角裁剪开关
    int     locClipRect_   = -1;      // uClipRect：圆角裁剪矩形 x,y,w,h（逻辑坐标）
    int     locClipRadius_ = -1;      // uClipRadius：圆角半径
    bool    rClipOn_       = false;   // 圆角裁剪状态（每帧 beginFrame 复位；批级 uniform → 换状态先拆批）
    float   rClipX_ = 0, rClipY_ = 0, rClipW_ = 0, rClipH_ = 0, rClipR_ = 0;

    int     sdfMode_      = 0;
    float   sdfX_ = 0, sdfY_ = 0, sdfW_ = 0, sdfH_ = 0;
    float   sdfRadiusTL_ = 0, sdfRadiusTR_ = 0, sdfRadiusBR_ = 0, sdfRadiusBL_ = 0;
    float   sdfThickness_ = 0;
    float   sdfRot_       = 0;        // SDF 图元整体旋转角（度，模式 1/3 用；画完归零）
    int     locSdfTex_    = -1;       // uSdfTex uniform 位置
    int     locSdfKind_   = -1;       // uSdfKind：0 普通 / 1 图片 / 2 字体
    int     locTexAA_     = -1;       // uTexAA：图片抗锯齿开关
    int     locFontAA_    = -1;       // uFontAA：字体抗锯齿开关
    int     locTexAAStr_  = -1;       // uTexAAStr：图片软边强度
    int     locFontAAStr_ = -1;       // uFontAAStr：字体软边强度
    bool    batchSdf_     = false;    // 当前批是否覆盖率场纹理（与普通纹理拆批）
    int     batchSdfKind_ = 0;        // 当前批纹理类型：0 普通 / 1 图片 / 2 字体
    bool    aaTex_        = true;     // 图片抗锯齿开关
    bool    aaFont_       = true;     // 字体抗锯齿开关
    float   aaStr_        = 1.0f;     // 矢量图软边强度倍数
    float   aaTexStr_     = 1.0f;     // 图片软边强度倍数
    float   aaFontStr_    = 1.0f;     // 字体软边强度倍数

    float   aaOn_ = 1.0f;             // SDF 软边 AA（1=开 0=硬边）


    unsigned whiteTex_ = 0;
    uint32_t nextId_   = 1;
    std::unordered_map<uint32_t, unsigned> textures_;
    std::set<uint32_t> externalTexIds_;
    std::unordered_map<uint32_t, uint8_t> sdfTexKind_;   // 覆盖率场纹理：id → 1 图片 / 2 字体
    std::vector<std::array<int, 4>> scissorStack_;

    // ---- 截图请求（请求-消费模式，跨线程安全）----
    // tag 写读序：主线程先写 tag_ 再 shotReq_.store(release)；消费侧
    // （直通=主线程 present / 回放=渲染线程 Present 命令）load(acquire)
    // 后读 tag_——acquire/release 配对保证 tag 可见性，无需锁。
    void captureSnapshotGL();        // swap 前读帧缓冲 + 翻 Y + 落盘 PNG
    // 离屏 FBO 按需重建（tw_/th_ 或样本数变化时；调用方须持 GL 上下文）
    void ensureOffscreenMSAA();
    // 离屏画面 blit 到默认帧缓冲（MSAA resolve + 缩放；调用方须持上下文）
    // fsaa=true 时改走「resolve 到纹理 → 全屏 FXAA 一趟 → 上屏」（同一趟顺带做缩放）
    // cornerR>0（且 cornerW/H>0）时同一趟再乘窗口外角 SDF 圆角覆盖率并预乘 alpha
    // （FSAA 关/强度 0 也会走这趟程序路——只做遮罩；参数由 Present 命令快照传入）
    void blitToScreen(bool fsaa, float strength, float cornerR, float cornerW, float cornerH);
    bool ensureFsaaProgram();        // FSAA 专用程序（懒编译，持上下文线程调用）
    // 单层全屏 FSAA：把「铺满画布」的纹理按 FXAA 写进当前目标（仅游戏画面模式用）
    bool drawTextureFSAA(uint32_t texId, int texW, int texH, float strength) override;
    // ---- 全屏抗锯齿（FSAA）资源 ----
    // 独立程序 + 空 VAO（全屏三角形由 gl_VertexID 生成，不需要顶点缓冲）；
    // 开关/强度逐帧由 AppWindow 从 g_uiCtx.fsaa / fsaaStrength 下发，随 Present 命令快照进帧包。
    bool     fsaaOn_ = true;
    float    fsaaStrength_ = 1.0f;   // 0..1：后处理结果与原图混合比例
    unsigned fsaaProg_ = 0;
    unsigned fsaaVao_  = 0;
    int      locFsaaTex_   = -1;
    int      locFsaaTexel_ = -1;
    int      locFsaaStr_   = -1;
    int      locFsaaWin_    = -1;   // uWinSize：窗口逻辑尺寸（圆角遮罩坐标空间）
    int      locFsaaCorner_ = -1;   // uCornerR：窗口外角圆角半径（<=0 = 不遮罩）
    int      locFsaaAA_     = -1;   // uCornerAA：遮罩过渡宽（同空间 = 1 物理像素）
    // 窗口外角圆角遮罩参数（AppWindow 帧边界下发；Present 命令快照进帧包）
    float    cornerR_ = 0.0f, cornerWinW_ = 0.0f, cornerWinH_ = 0.0f;
    std::atomic<bool> shotReq_{ false };
    char shotTag_[64] = { 0 };

    // ---- 世界离屏目标（3D 引擎渲进这里，UI 当底图）----
    unsigned worldFbo_ = 0;
    unsigned worldColorTex_ = 0;
    unsigned worldDepthRb_ = 0;
    int worldW_ = 0, worldH_ = 0;
    uint32_t worldTexId_ = 0;
    int worldPrevFbo_ = 0;
    int worldPrevViewport_[4] = {0, 0, 0, 0};
    unsigned char worldPrevScissorOn_ = 0;
};

} // namespace ui