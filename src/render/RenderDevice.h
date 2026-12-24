#pragma once
#include "RenderTypes.h"
#include "FramePacket.h"
#include <cstdint>
#include <vector>

namespace ui {

// Abstract render device. UI engine is fully decoupled from the backend
// through this interface. Two backends provided:
//   * OpenGL 3.3 core (render/gl/GLDevice)  -- fully working
//   * Vulkan         (render/vk/VKDevice)  -- skeleton, needs Vulkan SDK
class RenderDevice {
public:
    virtual ~RenderDevice() = default;

    // ---- 多线程录制/回放（RenderThread 架构）----
    // setRecording(pkt)：进入录制模式——后续所有接口调用只写 packet
    //   （主线程/计算线程），不执行任何 GL/VK 调用；
    // setRecording(nullptr)：退出录制模式（直通模式，接口直接执行）；
    // replay(pkt)：回放一帧命令流（渲染线程；直通模式不用）。
    // 默认空实现：后端不支持时录制请求被忽略（安全降级为直通）。
    virtual void setRecording(FramePacket* pkt) { (void)pkt; }
    virtual bool isRecording() const { return false; }
    virtual void replay(const FramePacket& pkt) { (void)pkt; }
    // 释放「渲染线程粘性绑定」的上下文（线程调度器挂起前调用）。
    // 背景：GL 后端 replay 采用粘性绑定（同窗口连续包不再重复
    // makeCurrent——WGL 跨线程上下文迁移有可观测驱动开销，逐包迁移
    // 会使双线程模式零收益）；代价是挂起前必须显式解绑，否则主线程
    // 无法安全接管 GL（设备创建/销毁/模式切回直通）。
    // 默认空实现：VK 等无线程亲和上下文的后端无需处理。
    virtual void releaseThreadContext() {}

    // nativeHandle: GLFWwindow* (platform-specific). w/h in pixels.
    virtual bool init(void* nativeHandle, int w, int h) = 0;
    virtual void shutdown() = 0;
    virtual BackendType type() const = 0;

    virtual void resize(int w, int h) = 0;

    // Frame lifecycle. UI engine fills a vertex/index buffer between
    // beginFrame/endFrame; present swaps to screen.
    virtual void beginFrame() = 0;
    virtual void endFrame()   = 0;
    virtual void present()    = 0;

    virtual void clear(const Color& c) = 0;
    virtual void setViewport(int x, int y, int w, int h) = 0;

    virtual void setScissorRect(int x, int y, int w, int h) = 0;
    virtual void resetScissorRect() = 0;

    // 嵌套裁剪栈：push 后所有绘制被限制，pop 恢复上一级（栈空则禁用）。
    // 默认空实现（后端不支持时退化为无裁剪，语义安全）。
    virtual void pushScissorRect(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
    virtual void popScissorRect() {}

    // ---- 圆角裁剪（SDF 圆角矩形内才允许绘制；逻辑坐标 + 像素半径）----
    // 与矩形 scissor 相互独立、同时生效 = 取交集；在片元着色器里按圆角矩形 SDF 覆盖率乘 alpha
    // （弧线抗锯齿，不是矩形台阶）。默认关闭 = 不裁；调用方用完必须 clearRoundClip()。
    // 用途：圆润的滚轮容器把子元素按容器圆角裁掉（编辑器布局页）。
    virtual void setRoundClip(float x, float y, float w, float h, float radius) {
        (void)x; (void)y; (void)w; (void)h; (void)radius;
    }
    virtual void clearRoundClip() {}

    // ---- 裁剪矩形平移（嵌入子窗口用：分割区里画一份「底」时，内容按本地坐标设裁剪，
    //   需平移到区域内的屏幕坐标；顶点/SDF 由 setVertexProjector + setPageTransform 平移）。
    //   (0,0) = 不偏移（默认，其他窗口零影响）；作用域用完必须复位 (0,0)。----
    void setScissorOffset(float dx, float dy) { scissorOffX_ = dx; scissorOffY_ = dy; }
    float scissorOffsetX() const { return scissorOffX_; }
    float scissorOffsetY() const { return scissorOffY_; }

    // SDF 软边抗锯齿总开关（主题工作室实时切换；默认开）
    virtual void setAAEnabled(bool on) {}
    // 当前 AA 状态（默认开）。业务要对单个图元临时关 AA 时先读它、画完再恢复，
    // 禁止硬写 true（会把主题工作室的总开关冲掉）。
    virtual bool aaEnabled() const { return true; }

    // 全屏抗锯齿（FSAA）：present 前对整帧做一趟后处理边缘平滑（FXAA 算法，
    // 一遍全屏 9 次采样，成本与元素数无关）。逐帧由 AppWindow 下发：
    //   on       = g_uiCtx.fsaa &&（范围是「全部」或在游戏画面里）
    //   strength = g_uiCtx.fsaaStrength 0..1，后处理结果与原图的混合比例
    // 两个值随 Present 命令快照进帧包（录制/回放两端一致）。默认空实现（后端不支持则无效果）。
    virtual void setFSAA(bool on, float strength) { (void)on; (void)strength; }

    // 窗口外角 SDF 圆角遮罩（GL 后端消费；VK 后端默认 no-op → 走平台层窗圆角兜底）：
    //   radius = 圆角半径、winW/winH = 窗口逻辑宽高（与 Window::setRoundCorner 的 radiusPx 同空间）。
    //   present 上屏时整帧乘「圆角矩形 SDF 覆盖率」并预乘 alpha（输出 rgb*cov, cov），
    //   配合逐像素透明窗口由 DWM 与桌面合成 → 0..128px 任意半径都是矢量抗锯齿边。
    //   radius<=0 = 关闭遮罩（输出 alpha=1 不透明，与未启用前逐位一致）。
    virtual void setWindowCornerMask(float radius, float winW, float winH) {
        (void)radius; (void)winW; (void)winH;
    }

    // ---- 窗口截图（引擎内拍照，测试/渲染对比基建）----
    // 替代系统级 CopyFromScreen：直读帧缓冲——无任务栏/其他窗口/光标/
    // 遮挡/DPI 换算噪声；窗口最小化或被遮挡时同样可拍（读的是帧缓冲
    // 而非屏幕）。请求-消费模式（迁移自 999 引擎 AutoScreenshotModule
    // 的 queue/flush 设计，适配多线程）：
    //   requestScreenshot(tag)：任意线程置请求（线程安全，tag 短名）；
    //   设备在下一次 present（直通=主线程 / 录制=渲染线程回放）swap
    //   前读回帧缓冲 → 翻转 Y → PNG 写当前工作目录 shot-<tag>.png
    //   → 打日志（测试脚本轮询文件出现即可）。
    // 默认空实现：后端未支持时安全降级（无文件产出，脚本超时可见）。
    virtual void requestScreenshot(const char* tag) { (void)tag; }

    // 截图落盘公共函数（GL/VK 共用）：RGB888 顶部左上序像素 →
    // shot-<tag>.png（当前工作目录）→ 成功打 info 日志。
    // 实现位于 GLDevice.cpp（PNG 编码 stb_image_write 唯一编译单元）。
    static bool writeScreenshotPNG(const char* tag, const uint8_t* rgb, int w, int h);

    // ---- 渲染目标尺寸（真·画质：布局逻辑尺寸 与 光栅像素尺寸 分离）----
    // setTargetSize：布局逻辑尺寸。顶点/SDF/裁剪/命中全部在这个坐标系里，
    //   字体烘焙与 UI 布局只认它；改它等于改「显示」，画质不该动它。
    // setPixelSize：离屏 framebuffer 的实际像素尺寸。所有绘制按 NDC
    //   （基准=逻辑尺寸）映射到这块离屏目标上光栅化，GPU 真实处理
    //   pixelW x pixelH 个像素；present 时一次性 blit 到窗口/交换链。
    //   未调用时默认与逻辑尺寸相等（跟随窗口档，逐位一致）。
    // 因此选 720p/1080p/2K/4K 改的是**真实渲染像素数**，不是把窗口
    // 画面拉伸/压缩，也不是先按窗口渲染再降采样；布局与字号零感知。
    // 多线程纪律：两者实现内只写纯数据（尺寸 + dirty 标记），离屏资源
    // 创建延迟到持上下文/渲染线程的帧路径（GL=beginFrame/replay，
    // VK=presentImpl）——与 resizePending_ 同模式。
    virtual void setTargetSize(int w, int h) { (void)w; (void)h; }
    virtual void setPixelSize(int w, int h)  { (void)w; (void)h; }

    // Texture (RGBA8, 1 byte per channel). Returns 0 on failure.
    virtual uint32_t createTexture(int w, int h, const uint8_t* rgba) = 0;
    virtual void destroyTexture(uint32_t id) = 0;

    // 抗锯齿纹理：着色器按覆盖率场做软边。
    //   kind = 1 图片（受「图片抗锯齿」开关控制）/ 2 字体（受「字体抗锯齿」开关控制）
    // 默认实现 = createTexture（后端不支持时退化为普通纹理）。
    virtual uint32_t createSdfTexture(int w, int h, const uint8_t* rgba, int kind = 1) {
        (void)kind;
        return createTexture(w, h, rgba);
    }
    // 后端是否支持 SDF 纹理采样（着色器有覆盖率场分支）。GL / VK 均为 true。
    // 调用方据此决定是否走 createSdfTexture（类型标记），否则退回普通纹理。
    virtual bool supportsSdfTexture() const { return false; }

    // 纹理抗锯齿开关 + 强度（图片 / 字体各自独立，逐帧下发）。
    // 强度 = 软边宽度倍数（1 = 默认，0 = 关，越大越柔）。
    virtual void setTextureAA(bool imgAA, float imgStr, bool fontAA, float fontStr) {
        (void)imgAA; (void)imgStr; (void)fontAA; (void)fontStr;
    }
    // 矢量图（SDF 图元）软边强度倍数：1 = 默认，0 = 硬边，越大越柔。
    virtual void setAAStrength(float s) { (void)s; }

    // 纹理采样过滤：linear=true 双线性（放大平滑/抗锯齿），false 最近邻（像素画锐利）。
    // 默认空实现，后端不支持时无副作用（GL 系后端 override）。
    virtual void setTextureFilter(uint32_t id, bool linear) { (void)id; (void)linear; }

    // 动态纹理原地更新（尺寸不变，像素整块替换）。不支持的后端返回 false，调用方走重建。
    virtual bool supportsTextureUpdate() const { return false; }
    virtual bool updateTexture(uint32_t id, int w, int h, const uint8_t* rgba) {
        (void)id; (void)w; (void)h; (void)rgba;
        return false;
    }

    // Register an externally-created OpenGL texture (e.g. game engine's FBO color attachment)
    // into this device's texture map. Returns a logical texture ID usable with drawTriangles.
    // The caller retains ownership of the GL texture; destroyTexture will NOT delete it.
    virtual uint32_t registerExternalTexture(uint32_t glTexId, int w, int h) { (void)glTexId; (void)w; (void)h; return 0; }

    // ---- 顶点投影钩子（UI 内「倾斜页面」的唯一系统入口，Plume-UI 同步）----
    // 非空时：drawTriangles 的顶点副本先经 fn 变换（只改 pos，uv/颜色保留），
    //   再交给后端。用途：把一段按「平面坐标」绘制的界面整体投影到倾斜平面
    //   （见 ui/win/WinHandlers_TiltPage.cpp 的 2D 模拟 3D 窗口）。
    // 约束：SDF 图元按屏幕坐标求距离场，投影作用域内只能画普通三角图元；
    //   作用域用完必须 setVertexProjector(nullptr, nullptr) 复位。
    using VertexProjectFn = void (*)(void* user, Vertex* verts, int count);
    void setVertexProjector(VertexProjectFn fn, void* user) {
        project_ = fn;
        projectUser_ = user;
    }
    VertexProjectFn vertexProjector() const { return project_; }

    // 统一入口：无投影时零拷贝直通；有投影时拷到线程私有暂存再变换。
    // 业务/元素层只调本函数，禁止直接调 drawTrianglesRaw（后端实现细节）。
    void drawTriangles(const Vertex* verts, int vcount,
                       const uint32_t* indices, int icount,
                       uint32_t textureId, bool textured) {
        if (!project_) {
            drawTrianglesRaw(verts, vcount, indices, icount, textureId, textured);
            return;
        }
        if (!verts || vcount <= 0) return;
        static thread_local std::vector<Vertex> scratch;
        scratch.assign(verts, verts + vcount);
        project_(projectUser_, scratch.data(), vcount);
        drawTrianglesRaw(scratch.data(), vcount, indices, icount, textureId, textured);
    }

    // 后端实现位（GL/VK 各自提交；投影与暂存已由统一入口处理）
    virtual void drawTrianglesRaw(const Vertex* verts, int vcount,
                                  const uint32_t* indices, int icount,
                                  uint32_t textureId, bool textured) = 0;

    // ---- 页面坐标变换（倾斜页面的 SDF 通道）----
    // on 时 SDF 图元在「页面坐标系」求距离场：片元先把屏幕像素经 invRows
    //   （行主序 3×3：page = M * vec3(screen,1)，齐次除 z）变回页面坐标，
    //   再与 setSDFParams 的页面矩形比较；顶点由 setVertexProjector 投影。
    // 状态随 Draw 命令逐条快照（录制/回放两线程一致）。默认关闭，其他窗口零影响。
    void setPageTransform(bool on, const float invRows[9]) {
        pageOn_ = on;
        if (on && invRows)
            for (int i = 0; i < 9; ++i) pageInv_[i] = invRows[i];
    }
    bool pageTransformOn() const { return pageOn_; }
    const float* pageInvRows() const { return pageInv_; }

    // Immediate draw of a triangle list. Backends may upload a transient
    // VBO/IBO each call (UI batches are small). `textured=false` uses a
    // 1x1 white internal texture so the same shader path applies.
    // （实现位已在上方 drawTrianglesRaw；本注释保留是给后端实现参考）

    // 纹理整屏 FSAA 采样（仅游戏画面）：把一张「铺满画布」的纹理按全屏 FXAA 写入当前目标，
    // 只平滑这一层（3D 场景），叠在上面的 UI 文字/控件保持原样。
    // 默认 false = 后端不支持，调用方退回普通四边形（VK 属此列）。
    virtual bool drawTextureFSAA(uint32_t texId, int texW, int texH, float strength) {
        (void)texId; (void)texW; (void)texH; (void)strength; return false;
    }

    // ---- 世界离屏目标（3D 引擎渲进这张目标，UI 当底图采样）----
    // GL 后端：创建 FBO + colorTex + depthRb，begin/end 保存恢复宿主 GL 状态
    // VK 后端：创建 VkImage/VkView（已有实现），begin/end 空操作
    virtual bool ensureWorldTarget(int w, int h) { return false; }
    virtual uint32_t worldTexId() const { return 0; }
    virtual bool beginWorldRender(int w, int h) { return false; }
    virtual void endWorldRender() {}

    // ---- 外部纹理全屏底图（阶段 D/E · 渲染系统能力）----
    // 3D 引擎把画面渲到外部 GL 纹理，UI 把它当底图铺满逻辑画布再叠加 2D。
    // 纹理映射与尺寸变化检测由系统持有；扩展只声明「哪张纹理 + 多大 + 画布多大」。
    // fsaaStrength > 0 时这一层改走全屏 FXAA（仅游戏画面模式；后端不支持则退回普通四边形）。
    // 默认实现只走 RenderDevice 虚接口，GL/VK 后端自动继承，零后端改动。
    void drawExternalFullscreen(uint32_t glTexId, int texW, int texH,
                                float logicW, float logicH, float fsaaStrength = 0.0f) {
        if (glTexId == 0 || texW <= 0 || texH <= 0 || logicW <= 0.0f || logicH <= 0.0f) return;
        if (glTexId != lastExternalTex_ || texW != lastExternalW_ || texH != lastExternalH_) {
            if (externalTexId_) destroyTexture(externalTexId_);
            externalTexId_ = registerExternalTexture(glTexId, texW, texH);
            lastExternalTex_ = glTexId;
            lastExternalW_ = texW;
            lastExternalH_ = texH;
        }
        if (fsaaStrength > 0.0f && drawTextureFSAA(externalTexId_, texW, texH, fsaaStrength))
            return;                                  // 该层已按全屏 FXAA 落地
        Vertex v[4] = {
            { Vec2(0.0f, 0.0f),    Vec2(0.0f, 1.0f), Color(1, 1, 1, 1) },
            { Vec2(logicW, 0.0f),  Vec2(1.0f, 1.0f), Color(1, 1, 1, 1) },
            { Vec2(logicW, logicH), Vec2(1.0f, 0.0f), Color(1, 1, 1, 1) },
            { Vec2(0.0f, logicH),   Vec2(0.0f, 0.0f), Color(1, 1, 1, 1) },
        };
        const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
        drawTriangles(v, 4, idx, 6, externalTexId_, true);
    }

    virtual void setSDFParams(int mode, float x, float y, float w, float h,
                              float rTL, float rTR, float rBR, float rBL, float thickness) {}

    // SDF 图元整体旋转角（度，绕图元中心）：只给「四角圆角矩形」这类本身不带旋转参数的
    // 模式用（模式 1/3）；默认 0 = 不转，画完必须归零，别的图元不吃这个值。
    virtual void setSDFRotation(float deg) { (void)deg; }


protected:
    VertexProjectFn project_ = nullptr;   // 当前顶点投影（空 = 直通）
    void* projectUser_ = nullptr;         // 投影参数（业务模块私有）
    bool  pageOn_ = false;                // 页面坐标系 SDF 开关
    float pageInv_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // 屏幕 → 页面 逆单应（行主序）
    float scissorOffX_ = 0.0f, scissorOffY_ = 0.0f;   // 裁剪矩形平移（嵌入子窗口用；0 = 不偏移）
    uint32_t externalTexId_   = 0;   // 本设备持有的逻辑纹理 id（GL 纹理归调用者）
    uint32_t lastExternalTex_ = 0;
    int      lastExternalW_   = 0;
    int      lastExternalH_   = 0;
};

} // namespace ui