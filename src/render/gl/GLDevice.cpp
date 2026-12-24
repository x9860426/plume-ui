// AI生成
// GLDevice 生命周期 / 着色器编译 / 离屏目标 / 帧主流程 / 清屏视口裁剪
#include "GLDevice.h"
#include "GLDevice_util.h"
#include "core/Diag.h"
#include "core/Log.h"
#include "config/FpsQualityApi.hpp"   // 帧率单源（垂直同步）
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// 共享 GLSL 函数体（生成物）：VK 侧 #include 同一份 .glsl，这里用相邻字面量拼进来，
// 改数学只改 src\render\shaders\*.glsl，再跑 tools\gen_gl_shader_header.ps1。
#include "gl_ui_sdf.h"
// 着色器同源（桌面 GLSL 330 core / Android GLES 300 es 的差异只在这里收口）
#include "../GlslCompat.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

namespace ui {

static const char* kVS = R"(
#version 330 core
uniform vec2 uResolution;
in vec2 aPos;
in vec2 aUV;
in vec4 aColor;
out vec2 vUV;
out vec4 vColor;
out vec2 vPos;   // 顶点逻辑坐标（与 uRectPos/uRectSize 同空间），供 SDF 片元算距离
void main(){
    vec2 ndc = vec2(aPos.x / uResolution.x * 2.0 - 1.0,
                   1.0 - aPos.y / uResolution.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
    vColor = aColor;
    vPos = aPos;
}
)";
static const char* kFS = R"(
#version 330 core
in vec2 vUV;
in vec4 vColor;
in vec2 vPos;    // 顶点逻辑坐标插值（不随离屏光栅像素尺寸缩放）
out vec4 frag;
uniform sampler2D uTex;
uniform vec2 uResolution;
uniform int  uSDFMode = 0;
uniform int  uSdfTex = 0;   // 1 = 当前纹理是覆盖率场（A 存原始抗锯齿覆盖度）
uniform int  uSdfKind = 0;  // 1 = 图片 / 2 = 字体（决定受哪个开关控制）
uniform int  uTexAA = 1;    // 图片抗锯齿开关
uniform int  uFontAA = 1;   // 字体抗锯齿开关
uniform float uTexAAStr = 1.0;   // 图片软边强度倍数
uniform float uFontAAStr = 1.0;  // 字体软边强度倍数
uniform vec2 uRectPos;
uniform vec2 uRectSize;
uniform float uRadiusTL;
uniform float uRadiusTR;
uniform float uRadiusBR;
uniform float uRadiusBL;
uniform float uBorderThickness;
uniform float uAAOn = 1.0;
// SDF 图元整体旋转角（度）：只给「四角圆角矩形」这类自身不带旋转参数的模式用（1/3），
// 其余模式恒为 0；画完必须归零（Element.cpp 的 fillCornerRect 负责）。
uniform float uSDFRot = 0.0;

// 页面坐标系 SDF（倾斜页面，Plume-UI 同步）：屏幕 → 页面 逆单应（行主序 3×3）
uniform int  uPageOn = 0;
uniform vec3 uPageInv0;
uniform vec3 uPageInv1;
uniform vec3 uPageInv2;

// 圆角裁剪（圆润容器裁子元素）：uClipOn=1 时只有 uClipRect 的圆角矩形内才画（覆盖率乘 alpha，弧线 AA）
uniform int   uClipOn = 0;
uniform vec4  uClipRect = vec4(0.0);   // x, y, w, h（逻辑坐标）
uniform float uClipRadius = 0.0;

)" GL_UI_SDF_TEXT R"(

void main(){
    float clipA = 1.0;
    if (uClipOn == 1) {
        vec2 cc = uClipRect.xy + uClipRect.zw * 0.5;
        float cd = sdfRoundedBox4(vPos - cc, uClipRect.zw * 0.5,
                                  uClipRadius, uClipRadius, uClipRadius, uClipRadius);
        clipA = clamp(0.5 - cd, 0.0, 1.0);
    }
    if (uSDFMode == 0) {
        vec4 tex = texture(uTex, vUV);
        if (uSdfTex == 1) {
            // 覆盖率场软边：屏幕空间定宽模糊（与矢量图 SDF 的 1~2px 软边同观感）。
            // 偏移量 = UV 的一阶导数 × 强度 —— 即「一个屏幕像素对应多少 UV」，
            // 所以放大/缩小时柔边宽度恒为约 str 个屏幕像素，不随纹理分辨率变化。
            // 强度 0 → 五个采样点重合，结果与原位图逐像素一致（等效关闭）。
            // 混合在预乘空间做：PNG 透明区 RGB 常为黑，直接模糊会带出黑边。
            float str = (uSdfKind == 2) ? (uFontAA != 0 ? uFontAAStr : 0.0)
                                        : (uTexAA != 0 ? uTexAAStr : 0.0);
            if (str <= 0.001) {
                frag = vColor * tex;
            } else {
                vec2 d = fwidth(vUV) * (1.2 * str);
                vec4 p = vec4(tex.rgb * tex.a, tex.a) * 0.4;
                vec4 s1 = texture(uTex, vUV + vec2(d.x, 0.0));
                vec4 s2 = texture(uTex, vUV - vec2(d.x, 0.0));
                vec4 s3 = texture(uTex, vUV + vec2(0.0, d.y));
                vec4 s4 = texture(uTex, vUV - vec2(0.0, d.y));
                p += (vec4(s1.rgb * s1.a, s1.a) + vec4(s2.rgb * s2.a, s2.a) +
                      vec4(s3.rgb * s3.a, s3.a) + vec4(s4.rgb * s4.a, s4.a)) * 0.15;
                vec3 rgb = p.rgb / max(p.a, 1e-4);
                frag = vec4(rgb * vColor.rgb, vColor.a * p.a);
            }
        } else {
            frag = vColor * tex;
        }
    } else {
        // 关键：SDF 距离必须在「逻辑坐标」空间计算（uRectPos/uRectSize 即逻辑坐标）。
        // 不能用 gl_FragCoord——它是离屏 FBO 的真实像素坐标（0..光栅像素），只有在
        // 「光栅像素 == 逻辑尺寸」(1:1) 时才与逻辑坐标重合；一旦选了 720p/1080p/2K/4K
        // 等画质档，pw_≠tw_ 就会把圆角矩形/描边算到错误距离，导致卡片底色、复选框、
        // 下拉框、滑条轨道整体消失（文字是纹理四边形、不走 SDF，故不受影响）。
        // 改用顶点逻辑坐标插值 vPos：任何像素尺寸下都与 uRectPos/uRectSize 同空间。
        vec2 pixelPos = vPos;
        if (uPageOn == 1) {
            // 倾斜页面：vPos 是投影后的屏幕坐标，经逆单应变回页面坐标再求 SDF
            vec3 sp = vec3(vPos, 1.0);
            vec3 pg = vec3(dot(uPageInv0, sp), dot(uPageInv1, sp), dot(uPageInv2, sp));
            if (abs(pg.z) > 1e-6) pixelPos = pg.xy / pg.z;
        }
        vec2 center = uRectPos + uRectSize * 0.5;
        vec2 p = pixelPos - center;
        if (abs(uSDFRot) > 1e-4) {          // 图元整体旋转：先把点转回图元自身坐标
            float srot = radians(uSDFRot);
            float crot = cos(srot), srot2 = sin(srot);
            p = vec2(p.x * crot + p.y * srot2, -p.x * srot2 + p.y * crot);
        }
        vec2 halfSize = uRectSize * 0.5;
        // uAAOn = 软边强度倍数（0 = 硬边，1 = 默认 ≈2px，>1 更柔）
        float aaWidth = 0.51 + 1.49 * clamp(uAAOn, 0.0, 2.5);

        if (uSDFMode == 1) {
            float dist = sdfRoundedBox4(p, halfSize, uRadiusTL, uRadiusTR, uRadiusBR, uRadiusBL);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 3) {
            float dist = sdfRoundedBox4(p, halfSize, uRadiusTL, uRadiusTR, uRadiusBR, uRadiusBL);
            float alpha = clamp(1.0 - max(dist, 0.0) / uBorderThickness, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 4) {
            // 椭圆填充：内切于 uRectPos/uRectSize 包围矩形（halfSize = 半径）
            float dist = (length(p / halfSize) - 1.0) * min(halfSize.x, halfSize.y);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 5) {
            // 椭圆描边：uBorderThickness = 线宽
            float dist = abs((length(p / halfSize) - 1.0) * min(halfSize.x, halfSize.y))
                       - uBorderThickness * 0.5;
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 6) {
            // 线段（平端点）：uRectPos=端点A uRectSize=端点B uBorderThickness=线宽
            vec2 pa = pixelPos - uRectPos;
            vec2 ba = uRectSize - uRectPos;
            float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
            float dist = length(pa - ba * h) - uBorderThickness * 0.5;
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 7) {
            // 椭圆弧描边：uRadiusTR=起始角 uRadiusBR=扫过角（度，屏幕坐标顺时针）
            float dist = abs((length(p / halfSize) - 1.0) * min(halfSize.x, halfSize.y))
                       - uBorderThickness * 0.5;
            float aDeg = mod(degrees(atan(p.y, p.x)) - uRadiusTR + 720.0, 360.0);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0) * step(aDeg, uRadiusBR);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 8) {            // 三角形填充：p0=uRectPos p1=uRectSize p2=(uRadiusTL,uRadiusTR)
            vec2 p2 = vec2(uRadiusTL, uRadiusTR);
            vec2 e0 = uRectSize - uRectPos, e1 = p2 - uRectSize, e2 = uRectPos - p2;
            vec2 v0 = pixelPos - uRectPos, v1 = pixelPos - uRectSize, v2 = pixelPos - p2;
            vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / dot(e0, e0), 0.0, 1.0);
            vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / dot(e1, e1), 0.0, 1.0);
            vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / dot(e2, e2), 0.0, 1.0);
            float s = sign(e0.x * e2.y - e0.y * e2.x);
            vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                             vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                         vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
            float dist = -sqrt(d.x) * sign(d.y);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else         if (uSDFMode == 9) {
            // 圆角正 n 边形（白板矢量图）：uRadiusTL=边数 uRadiusTR=起始角(度)
            // uRadiusBR=圆润半径(像素) uRadiusBL=元素旋转角(度)
            float dist = sdfRoundPolygon(p, halfSize, uRadiusTL, uRadiusTR, uRadiusBR, uRadiusBL);
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 10) {
            // 圆角正 n 边形阴影（白板矢量图专用）：参数同模式 9，uBorderThickness=blur。
            // alpha = 内部0 / 边缘外 blur 像素渐变到0 —— 与模式3（圆角矩形阴影）同口径，
            // 但距离场用 sdfRoundPolygon，阴影形状与矢量图实体一致（不再露出圆角矩形黑底）。
            float dist = sdfRoundPolygon(p, halfSize, uRadiusTL, uRadiusTR, uRadiusBR, uRadiusBL);
            float alpha = clamp(1.0 - max(dist, 0.0) / max(uBorderThickness, 0.001), 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 11) {
            // 「星形 / 箭头」填充与阴影（白板新增矢量图形）：uRadiusTL=圆润半径(px)
            //   uRadiusTR=元素旋转角(度) uRadiusBR=形状码(1 星形 / 2 箭头)
            //   uBorderThickness > 0 → 阴影口径（同模式 10 的渐变），否则实体填充
            float rot = radians(uRadiusTR);
            float cr = cos(rot), sr = sin(rot);
            vec2 pr = vec2(p.x * cr + p.y * sr, -p.x * sr + p.y * cr);   // 转回元素自身坐标
            float code = clamp(uRadiusBR, 1.0, 2.0);
            int  nv = (code < 1.5) ? 10 : 7;
            float rp = max(uRadiusTL, 0.0);
            vec2 rv = max(halfSize - vec2(rp), vec2(0.5));               // 内缩后的半轴（铺满用）
            vec2 vs[10];
            for (int i = 0; i < 10; i++) vs[i] = presetVert(int(code), i) * rv;
            float dist = sdPolygonN(pr, vs, nv) - rp;
            float alpha = (uBorderThickness > 0.0)
                ? clamp(1.0 - max(dist, 0.0) / max(uBorderThickness, 0.001), 0.0, 1.0)
                : clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(vColor.rgb, vColor.a * alpha);
        } else if (uSDFMode == 12) {
            // SDF 纹理采样：纹理 A 通道存有符号距离（128 = 边界，0 = 最远外部，255 = 最深内部）。
            //   RGB 保留原图颜色（字体图集 RGB=255，PNG 保留原色）。
            //   与模式 1/4/8 等同一插值公式，边缘软边与 SDF 矢量图完全一致。
            //   aaWidth 由 uAAOn 控制（同其他 SDF 模式）。
            vec4 tex = texture(uTex, vUV);
            float dist = tex.a * 255.0 - 128.0;   // 还原有符号距离（像素）
            float alpha = clamp(0.5 - dist / aaWidth, 0.0, 1.0);
            frag = vec4(tex.rgb * vColor.rgb, vColor.a * alpha);
        } else {
            float outerDist = sdfRoundedBox4(p, halfSize, uRadiusTL, uRadiusTR, uRadiusBR, uRadiusBL);
            vec2 innerHalf = halfSize - vec2(uBorderThickness);
            float innerRadiusTL = max(0.0, uRadiusTL - uBorderThickness);
            float innerRadiusTR = max(0.0, uRadiusTR - uBorderThickness);
            float innerRadiusBR = max(0.0, uRadiusBR - uBorderThickness);
            float innerRadiusBL = max(0.0, uRadiusBL - uBorderThickness);
            float innerDist = sdfRoundedBox4(p, innerHalf, innerRadiusTL, innerRadiusTR, innerRadiusBR, innerRadiusBL);
            float outerAlpha = clamp(0.5 - outerDist / aaWidth, 0.0, 1.0);
            float innerAlpha = clamp(0.5 + innerDist / aaWidth, 0.0, 1.0);
            float alpha = outerAlpha * innerAlpha;
            frag = vec4(vColor.rgb, vColor.a * alpha);
        }
    }
    frag.a *= clipA;   // 圆角裁剪：圆角矩形外的片元 alpha 归零（边缘按 SDF 覆盖率软边）
}
)";
GLDevice::GLDevice() = default;
GLDevice::~GLDevice() { shutdown(); }

bool GLDevice::init(void* nativeHandle, int w, int h) {
    native_ = nativeHandle;
    w_ = w; h_ = h;
    glfwMakeContextCurrent((GLFWwindow*)nativeHandle);
    // ---- 垂直同步由帧率单源决定（默认 30 档 = 不锁刷新率）----
    // 旧实现读进程环境变量：设置窗改不到、也不随运行时档位变化。
    // 现统一读 src/core 单源，present 每帧比对并重下发，改滑条即时生效。
    swapInterval_ = wx::shared::fps::isVSync(wx::shared::fps::state().uiCap) ? 1 : 0;
    glfwSwapInterval(swapInterval_);
    int version = gladLoadGL(glfwGetProcAddress);
    if (!version) {
        UI_LOG_ERROR("gladLoadGL failed");
        return false;
    }
    UI_LOG_INFO("OpenGL %d.%d loaded", GLAD_VERSION_MAJOR(version),
                GLAD_VERSION_MINOR(version));

    if (!compileShaders()) return false;

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ibo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glBindVertexArray(0);

    // 1x1 white texture for solid-color draws
    uint8_t white[4] = {255, 255, 255, 255};
    glGenTextures(1, &whiteTex_);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_MULTISAMPLE);

    // 离屏 MSAA 样本数与窗口默认帧缓冲一致（视觉行为不变）；
    // 默认目标尺寸=物理尺寸（跟随窗口档；setTargetSize 后按需重建）
    glGetIntegerv(GL_SAMPLES, &msaaSamplesGL_);
    if (msaaSamplesGL_ < 0) msaaSamplesGL_ = 0;
    tw_ = w; th_ = h;
    pw_ = w; ph_ = h;      // 默认：光栅像素=逻辑像素（跟随窗口档）
    targetDirty_ = true;
    ensureOffscreenMSAA();

    ready_ = true;
    return true;
}

bool GLDevice::compileShaders() {
    // 桌面=原样 330 core；Android=换 300 es 头 + 去 uniform 初值（见 GlslCompat.h）
    const std::string vsSrc = ui::prepareGlsl(kVS);
    const std::string fsSrc = ui::prepareGlsl(kFS);
    unsigned vs = compile(GL_VERTEX_SHADER, vsSrc.c_str());
    unsigned fs = compile(GL_FRAGMENT_SHADER, fsSrc.c_str());
    if (!vs || !fs) return false;
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glBindAttribLocation(program_, 0, "aPos");
    glBindAttribLocation(program_, 1, "aUV");
    glBindAttribLocation(program_, 2, "aColor");
    glLinkProgram(program_);
    int ok = 0; glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024]; glGetProgramInfoLog(program_, 1024, nullptr, log);
        UI_LOG_ERROR("program link failed: %s", log);
        return false;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    locResolution_ = glGetUniformLocation(program_, "uResolution");
    locTex_        = glGetUniformLocation(program_, "uTex");
    locSDFMode_    = glGetUniformLocation(program_, "uSDFMode");
    locRectPos_    = glGetUniformLocation(program_, "uRectPos");
    locRectSize_   = glGetUniformLocation(program_, "uRectSize");
    locRadiusTL_   = glGetUniformLocation(program_, "uRadiusTL");
    locRadiusTR_   = glGetUniformLocation(program_, "uRadiusTR");
    locRadiusBR_   = glGetUniformLocation(program_, "uRadiusBR");
    locRadiusBL_   = glGetUniformLocation(program_, "uRadiusBL");
    locBorderThk_  = glGetUniformLocation(program_, "uBorderThickness");
    locAAOn_       = glGetUniformLocation(program_, "uAAOn");
    locSDFRot_     = glGetUniformLocation(program_, "uSDFRot");
    locSdfTex_     = glGetUniformLocation(program_, "uSdfTex");
    locSdfKind_    = glGetUniformLocation(program_, "uSdfKind");
    locTexAA_      = glGetUniformLocation(program_, "uTexAA");
    locFontAA_     = glGetUniformLocation(program_, "uFontAA");
    locTexAAStr_   = glGetUniformLocation(program_, "uTexAAStr");
    locFontAAStr_  = glGetUniformLocation(program_, "uFontAAStr");

    // 倾斜页面的页面坐标 SDF（缺失时由 -1 守卫跳过，不影响普通窗口）
    locPageOn_     = glGetUniformLocation(program_, "uPageOn");
    locPageInv0_   = glGetUniformLocation(program_, "uPageInv0");
    locPageInv1_   = glGetUniformLocation(program_, "uPageInv1");
    locPageInv2_   = glGetUniformLocation(program_, "uPageInv2");
    locClipOn_     = glGetUniformLocation(program_, "uClipOn");
    locClipRect_   = glGetUniformLocation(program_, "uClipRect");
    locClipRadius_ = glGetUniformLocation(program_, "uClipRadius");
    return true;
}

void GLDevice::shutdown() {
    if (!ready_) return;
    flushBatch();                     // 待机批清空（纹理/缓冲即将销毁）
    for (auto& kv : textures_) glDeleteTextures(1, &kv.second);
    textures_.clear();
    batchV_.clear(); batchV_.shrink_to_fit();
    batchI_.clear(); batchI_.shrink_to_fit();
    if (whiteTex_) glDeleteTextures(1, &whiteTex_);
    if (resolveFbo_) glDeleteFramebuffers(1, &resolveFbo_);
    if (resolveTex_) glDeleteTextures(1, &resolveTex_);
    if (msaaFbo_) glDeleteFramebuffers(1, &msaaFbo_);
    if (msaaColorRB_) glDeleteRenderbuffers(1, &msaaColorRB_);
    resolveFbo_ = resolveTex_ = msaaFbo_ = msaaColorRB_ = 0;
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ibo_) glDeleteBuffers(1, &ibo_);
    if (program_) glDeleteProgram(program_);
    if (fsaaProg_) glDeleteProgram(fsaaProg_);
    if (fsaaVao_) glDeleteVertexArrays(1, &fsaaVao_);
    fsaaProg_ = fsaaVao_ = 0;
    if (worldDepthRb_) glDeleteRenderbuffers(1, &worldDepthRb_);
    if (worldColorTex_) glDeleteTextures(1, &worldColorTex_);
    if (worldFbo_) glDeleteFramebuffers(1, &worldFbo_);
    if (worldTexId_) { destroyTexture(worldTexId_); worldTexId_ = 0; }
    worldFbo_ = worldColorTex_ = worldDepthRb_ = 0;
    worldW_ = worldH_ = 0;
    ready_ = false;
}

// ---- 离屏 FBO 重建（pw_/ph_ 或样本数变化时；调用方须持 GL 上下文）----
// 尺寸只认光栅像素尺寸 pw_ x ph_：画质档位改的就是这里分配的真实像素数。
// MSAA renderbuffer 附件（样本数=窗口默认帧缓冲实际值，视觉一致）；
// 单样本 resolve 纹理 FBO 供非 1:1 缩放路径使用（MSAA read fb 的 blit
// 规范要求 NEAREST，无法直接 LINEAR 缩放——先 NEAREST resolve 再缩放）。
void GLDevice::ensureOffscreenMSAA() {
    if (!targetDirty_) return;
    targetDirty_ = false;
    if (pw_ <= 0 || ph_ <= 0) { pw_ = tw_; ph_ = th_; }
    if (pw_ <= 0 || ph_ <= 0) return;
    // 硬件上限保护：8K 档（7680x4320）在部分驱动上超过 renderbuffer 上限，
    // 直接建会静默失败成黑屏 —— 按 GL_MAX_RENDERBUFFER_SIZE 夹住并留日志
    int maxRB = 0;
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxRB);
    if (maxRB > 0) {
        const int capW = pw_ > maxRB ? maxRB : pw_;
        const int capH = ph_ > maxRB ? maxRB : ph_;
        if (capW != pw_ || capH != ph_) {
            UI_LOG_WARN("offscreen %dx%d 超过硬件上限 %d，已夹到 %dx%d",
                        pw_, ph_, maxRB, capW, capH);
            pw_ = capW; ph_ = capH;
        }
    }
    // 先销毁旧资源再建新（尺寸/样本变化）
    if (resolveFbo_) glDeleteFramebuffers(1, &resolveFbo_);
    if (resolveTex_) glDeleteTextures(1, &resolveTex_);
    if (msaaFbo_) glDeleteFramebuffers(1, &msaaFbo_);
    if (msaaColorRB_) glDeleteRenderbuffers(1, &msaaColorRB_);

    glGenRenderbuffers(1, &msaaColorRB_);
    glBindRenderbuffer(GL_RENDERBUFFER, msaaColorRB_);
    if (msaaSamplesGL_ > 0)
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaaSamplesGL_,
                                         GL_RGBA8, pw_, ph_);
    else
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, pw_, ph_);
    glGenFramebuffers(1, &msaaFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_RENDERBUFFER, msaaColorRB_);
    // resolve 纹理（LINEAR 过滤，非 1:1 放大路径的中间站）
    glGenTextures(1, &resolveTex_);
    glBindTexture(GL_TEXTURE_2D, resolveTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pw_, ph_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &resolveFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, resolveFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, resolveTex_, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);   // 恢复渲染目标
    glTrace("OFFSCREEN %dx%d samples=%d", pw_, ph_, msaaSamplesGL_);
}
void GLDevice::resize(int w, int h) { w_ = w; h_ = h; }

void GLDevice::beginFrame() {
    if (!ready_) return;
    flushBatch();                     // 帧级防御：上帧残留批不得跨帧（上帧 endFrame 已收尾，此处兜底）
    rClipOn_ = false;                 // 圆角裁剪帧首复位（调用方漏 clear 也不跨帧残留）
    ensureOffscreenMSAA();            // 离屏目标按需重建（尺寸变化时）
    if (msaaFbo_) glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);
    if (rec_) {                       // 录制模式：清屏/视口复位命令化（回放线程执行）
        scissorStack_.clear();        // 裁剪栈录制侧维护（帧级防御同直通）
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::BeginFrame;
        c.w = pw_; c.h = ph_;         // 视口=真实光栅像素尺寸（回放侧绑 FBO）
        rec_->cmds.push_back(c);
        glTraceR("BEGIN %d %d", pw_, ph_);
        return;
    }
    glViewport(0, 0, pw_, ph_);
    scissorStack_.clear();            // 帧级防御：裁剪栈失衡不跨帧累积
    glDisable(GL_SCISSOR_TEST);
    // 帧首收回 GL 混合状态所有权：嵌入式 3D 每帧会改全局 GL 状态，
    // UI 文字/图片全靠 alpha 混合，不能只依赖 init() 里启用过一次。
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glTrace("BEGIN %d %d", pw_, ph_);
}

void GLDevice::endFrame() {
    flushBatch();                     // 帧尾收尾：最后一批必须画出来（present 前）
    if (rec_) {
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::EndFrame;
        rec_->cmds.push_back(c);
    }
}

void GLDevice::present() {
    // 每个 GL 上下文各自同步单源档位：多应用窗口、运行中改滑条都生效。
    // 放在最前面（录制分支之前），直通 / 回放两条呈现路径都不漏。
    const int want = wx::shared::fps::isVSync(wx::shared::fps::state().uiCap) ? 1 : 0;
    if (want != swapInterval_) { glfwSwapInterval(want); swapInterval_ = want; }
    flushBatch();                     // 三重保险（endFrame 已 flush，异常路径兜底）
    if (rec_) {
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::Present;
        c.fsaa = fsaaOn_ ? 1 : 0;           // 开关随 Present 命令快照（回放线程同一帧同值）
        c.fstr = fsaaStrength_;             // 强度同样快照
        c.cmR = cornerR_; c.cmW = cornerWinW_; c.cmH = cornerWinH_;   // 窗口圆角遮罩同样快照
        rec_->cmds.push_back(c);
        glTraceR("SWAP");
        return;
    }
    blitToScreen(fsaaOn_, fsaaStrength_, cornerR_, cornerWinW_, cornerWinH_);   // 离屏画面 → 默认帧缓冲（resolve + FSAA + 圆角遮罩 + 缩放）
    captureSnapshotGL();              // swap 前读帧缓冲（blit 后=最终画面）
    if (native_) glfwSwapBuffers((GLFWwindow*)native_);
    glTrace("SWAP");
}
void GLDevice::clear(const Color& c) {
    flushBatch();                     // 清屏前必须画完已累积批（否则被清掉）
    if (rec_) {
        FramePacket::Cmd k{}; k.kind = FramePacket::Cmd::Clear;
        k.cr = c.r; k.cg = c.g; k.cb = c.b; k.ca = c.a;
        rec_->cmds.push_back(k);
        glTraceR("CLEAR %.3f %.3f %.3f %.3f", c.r, c.g, c.b, c.a);
        return;
    }
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT);
    glTrace("CLEAR %.3f %.3f %.3f %.3f", c.r, c.g, c.b, c.a);
}

void GLDevice::setViewport(int x, int y, int w, int h) {
    flushBatch();                     // 视口变化拆批（批内视口必须恒定）
    // 逻辑坐标 → 离屏光栅像素坐标（画质档比例换算；1:1 时逐位不变）
    const float sx = pixelSx(), sy = pixelSy();
    const int px = (int)(x * sx + 0.5f), py = (int)(y * sy + 0.5f);
    const int vw = (int)(w * sx + 0.5f), vh = (int)(h * sy + 0.5f);
    if (rec_) {
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::Viewport;
        c.x = px; c.y = py; c.w = vw; c.h = vh;
        rec_->cmds.push_back(c);
        glTraceR("VIEW %d %d %d %d", px, py, vw, vh);
        return;
    }
    glViewport(px, py, vw, vh);
    glTrace("VIEW %d %d %d %d", px, py, vw, vh);
}

void GLDevice::setScissorRect(int x, int y, int w, int h) {
    flushBatch();                     // 裁剪状态变化拆批（GL 全局状态，批内必须恒定）
    // 逻辑坐标 → 离屏光栅像素坐标 + GL 左下原点 Y 翻转（基准=光栅高 ph_）
    // 嵌入子窗口：裁剪矩形按 scissorOffset 平移到区域内屏幕坐标（默认 0 零影响）
    const float sx = pixelSx(), sy = pixelSy();
    const float fx = (float)x + scissorOffX_;
    const float fy = (float)y + scissorOffY_;
    const int px = (int)(fx * sx + 0.5f);
    const int pw = (int)(w * sx + 0.5f);
    const int ph = (int)(h * sy + 0.5f);
    const int py = (int)((float)ph_ - (fy + (float)h) * sy + 0.5f);
    if (rec_) {
        // 变换在录制侧完成，回放器直接 glScissor——两路径参数逐位一致
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::SetScissor;
        c.x = px; c.y = py;
        c.w = pw; c.h = ph;
        rec_->cmds.push_back(c);
        glTraceR("SCIS %d %d %d %d", px, py, pw, ph);
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(px, py, pw, ph);
    glTrace("SCIS %d %d %d %d", px, py, pw, ph);
}

// ---- 圆角裁剪（SDF 圆角矩形内才画；片元着色器乘覆盖率）----
// 状态是批级 uniform（与 uSdfKind 同性质）：换状态必须先拆批，否则已累积批会用新状态画。
// 录制模式下状态随每条 Draw 命令快照进帧包（回放侧原样下发 uniform），两路径逐位一致。
void GLDevice::setRoundClip(float x, float y, float w, float h, float radius) {
    const bool on = (radius > 0.0f && w > 0.0f && h > 0.0f);
    const float rr = std::max(0.0f, radius);
    if (rClipOn_ == on && (!on || (rClipX_ == x && rClipY_ == y && rClipW_ == w &&
                                   rClipH_ == h && rClipR_ == rr)))
        return;                       // 状态没变：不拆批
    flushBatch();
    rClipOn_ = on;
    rClipX_ = x; rClipY_ = y; rClipW_ = w; rClipH_ = h; rClipR_ = rr;
}

void GLDevice::clearRoundClip() {
    if (!rClipOn_) return;
    flushBatch();
    rClipOn_ = false;
}

void GLDevice::resetScissorRect() {
    flushBatch();
    if (rec_) {
        FramePacket::Cmd c{}; c.kind = FramePacket::Cmd::ResetScissor;
        rec_->cmds.push_back(c);
        glTraceR("SCIS OFF");
        return;
    }
    glDisable(GL_SCISSOR_TEST);
    glTrace("SCIS OFF");
}

void GLDevice::pushScissorRect(int x, int y, int w, int h) {
    flushBatch();
    // 嵌套裁剪求交（系统层）：glScissor 是"置位"而非"求交"，若不手动相交，
    // 嵌套区域（如页面内嵌滚动容器）会覆盖外层裁剪、把内容画到外层可视区之外。
    // 与栈顶取交集后再入栈，保证嵌套区域永远不越出父区域。
    if (!scissorStack_.empty()) {
        const int px = scissorStack_.back()[0], py = scissorStack_.back()[1];
        const int pw = scissorStack_.back()[2], ph = scissorStack_.back()[3];
        int x1 = x > px ? x : px;
        int y1 = y > py ? y : py;
        int x2 = (x + w) < (px + pw) ? (x + w) : (px + pw);
        int y2 = (y + h) < (py + ph) ? (y + h) : (py + ph);
        if (x2 < x1) x2 = x1;
        if (y2 < y1) y2 = y1;
        x = x1; y = y1; w = x2 - x1; h = y2 - y1;
    }
    scissorStack_.push_back({x, y, w, h});   // 栈两模式共用（录制侧维护）
    setScissorRect(x, y, w, h);              // 录制模式内部展开为 SetScissor 命令
}

void GLDevice::popScissorRect() {
    flushBatch();
    if (!scissorStack_.empty()) scissorStack_.pop_back();
    if (scissorStack_.empty()) {
        resetScissorRect();                  // 录制模式展开为 ResetScissor 命令
    } else {
        const auto& t = scissorStack_.back();
        setScissorRect(t[0], t[1], t[2], t[3]);
    }
}


} // namespace ui
