// AI生成
// GLDevice 全屏 FSAA（FXAA 后处理程序/绘制/blit 上屏）
#include "GLDevice.h"
#include "GLDevice_util.h"
#include "core/Log.h"
#include "gl_ui_luma.h"
#include "../GlslCompat.h"
#include <string>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

namespace ui {

// ============================================================
// 全屏抗锯齿（FSAA）：present 前整帧一趟边缘平滑（FXAA 算法）
//
// 为什么用后处理而不是逐元素：#1 与元素数量无关——一遍全屏 9 次采样，
//   不论画面里有多少图/矢量/文字，成本恒定；#2 对所有边缘一视同仁——
//   图内容、字形、矢量轮廓、窗口圆角都能吃到，不需要每类图元各做一套。
// 只取 FXAA 3.11 的核心三段（对角 4 采样求梯度 → 沿梯度方向细搜 →
//   亮度过界的回退），去掉不必要的 loop/early-out 分级，9~10 次采样封顶。
// 插值全部在「源像素」空间（uTexel = 1/pw_,1/ph_），缩放档位不影响强度。
// ============================================================
static const char* kFsaaVS = R"(
#version 330 core
out vec2 vUV;
void main(){
    // 全屏三角形：顶点坐标由 gl_VertexID 生成，不需要顶点缓冲
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = (p + 1.0) * 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)";
static const char* kFsaaFS = R"(
#version 330 core
in vec2 vUV;
out vec4 frag;
uniform sampler2D uTex;
uniform vec2 uTexel;          // 源纹理一个像素（边缘检测与混合步长按源像素走）
uniform float uStrength;      // 强度 0..1：平滑结果与原图混合比例（0 = 等于关）
uniform vec2  uWinSize;       // 窗口外角遮罩：窗口逻辑尺寸（uCornerR>0 时才用）
uniform float uCornerR;       // 窗口外角遮罩：圆角半径（同空间；<=0 = 不做遮罩）
uniform float uCornerAA;      // 窗口外角遮罩：过渡宽（同空间 = 1 物理像素）
)" GL_UI_LUMA_TEXT R"(
// 窗口外角 SDF 圆角覆盖率：四角同半径的圆角矩形距离场（与全引擎矢量图同一套
// SDF 软边口径）。输出按覆盖率预乘 alpha：DWM 逐像素合成时圆角外透出桌面。
float cornerCov(){
    if (uCornerR <= 0.0) return 1.0;
    float rr = min(uCornerR, min(uWinSize.x, uWinSize.y) * 0.5);   // 半径封顶半短边（SDF 合法域）
    vec2 p = vUV * uWinSize;
    vec2 q = abs(p - uWinSize * 0.5) - (uWinSize * 0.5 - vec2(rr));
    float d = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - rr;
    return clamp(0.5 - d / max(uCornerAA, 1e-4), 0.0, 1.0);
}
void main(){
    float cov = cornerCov();
    vec3 m  = texture(uTex, vUV).rgb;
    vec3 nw = texture(uTex, vUV + vec2(-uTexel.x, -uTexel.y)).rgb;
    vec3 ne = texture(uTex, vUV + vec2( uTexel.x, -uTexel.y)).rgb;
    vec3 sw = texture(uTex, vUV + vec2(-uTexel.x,  uTexel.y)).rgb;
    vec3 se = texture(uTex, vUV + vec2( uTexel.x,  uTexel.y)).rgb;
    float lM  = luma(m);
    float lNW = luma(nw), lNE = luma(ne), lSW = luma(sw), lSE = luma(se);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    // 平坦区（对比度不足）原样输出：省掉后两次采样，也不动纯色/渐变面
    if (lMax - lMin < max(0.0312, lMax * 0.125)) { frag = vec4(m * cov, cov); return; }
    // 梯度方向：对角亮度差在 x/y 上的分量
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.125, 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, -8.0, 8.0) * uTexel;      // 步长上限 8 源像素，防长边拖尾
    // 沿边方向两点取中，再用更近的两点修正（3/4 权重落在边中线上）
    vec3 a = 0.5 * (texture(uTex, vUV + dir * (1.0 / 3.0 - 0.5)).rgb +
                    texture(uTex, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uTex, vUV - dir * 0.5).rgb +
                               texture(uTex, vUV + dir * 0.5).rgb);
    float lB = luma(b);
    // 修正值越过原图亮度区间 = 采到了别的边，退回保守解 a
    vec3 filt = ((lB < lMin) || (lB > lMax)) ? a : b;
    // 强度=0 时原图原样；0..1 夹取与 VK 侧一致；预乘圆角覆盖率（cov=1 = 原样不透明）
    vec3 o = mix(m, filt, clamp(uStrength, 0.0, 1.0));
    frag = vec4(o * cov, cov);
}
)";

bool GLDevice::ensureFsaaProgram() {
    if (fsaaProg_) return true;
    const std::string fsaaVs = ui::prepareGlsl(kFsaaVS);
    const std::string fsaaFs = ui::prepareGlsl(kFsaaFS);
    unsigned vs = compile(GL_VERTEX_SHADER, fsaaVs.c_str());
    unsigned fs = compile(GL_FRAGMENT_SHADER, fsaaFs.c_str());
    if (!vs || !fs) {
        UI_LOG_ERROR("FSAA: shader compile failed（回退到无 FSAA 上屏）");
        return false;
    }
    fsaaProg_ = glCreateProgram();
    glAttachShader(fsaaProg_, vs);
    glAttachShader(fsaaProg_, fs);
    glLinkProgram(fsaaProg_);
    int ok = 0; glGetProgramiv(fsaaProg_, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) {
        char log[1024]; glGetProgramInfoLog(fsaaProg_, 1024, nullptr, log);
        UI_LOG_ERROR("FSAA: program link failed: %s（回退到无 FSAA 上屏）", log);
        glDeleteProgram(fsaaProg_);
        fsaaProg_ = 0;
        return false;
    }
    locFsaaTex_   = glGetUniformLocation(fsaaProg_, "uTex");
    locFsaaTexel_ = glGetUniformLocation(fsaaProg_, "uTexel");
    locFsaaStr_   = glGetUniformLocation(fsaaProg_, "uStrength");
    locFsaaWin_    = glGetUniformLocation(fsaaProg_, "uWinSize");
    locFsaaCorner_ = glGetUniformLocation(fsaaProg_, "uCornerR");
    locFsaaAA_     = glGetUniformLocation(fsaaProg_, "uCornerAA");
    if (!fsaaVao_) glGenVertexArrays(1, &fsaaVao_);   // 空 VAO：顶点全由 gl_VertexID 生成
    glTrace("FSAA program ready");
    return true;
}

// ---- 单层全屏 FSAA（范围「仅游戏画面」）----
// 只平滑「铺满画布」的那一层纹理（3D 场景底图），随后叠上去的 UI 保持锐利。
// 顶点由 gl_VertexID 生成（整屏 NDC 三角），所以只对铺满画布的底图成立；
// 混合关闭（整层替换），绘制后恢复混合状态。录制模式（计算线程）不能发 GL——
// 此时返回 false，调用方退回普通纹理四边形（该模式只在 VK/多线程下出现）。
bool GLDevice::drawTextureFSAA(uint32_t texId, int texW, int texH, float strength) {
    if (!ready_ || rec_ || !ensureFsaaProgram()) return false;
    auto it = textures_.find(texId);
    if (it == textures_.end()) return false;
    flushBatch();                          // 保序：先前累积的批次先画完（场景底图本来就在最前）
    if (msaaFbo_) glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);
    glViewport(0, 0, pw_, ph_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);                   // 整层替换，不叠色
    glUseProgram(fsaaProg_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, it->second);
    glUniform1i(locFsaaTex_, 0);
    if (locFsaaTexel_ >= 0)
        glUniform2f(locFsaaTexel_, 1.0f / (float)texW, 1.0f / (float)texH);
    if (locFsaaStr_ >= 0)
        glUniform1f(locFsaaStr_, strength < 0.0f ? 0.0f : (strength > 1.0f ? 1.0f : strength));
    if (locFsaaCorner_ >= 0) glUniform1f(locFsaaCorner_, 0.0f);   // 单层 FSAA 不做窗口圆角遮罩
    glBindVertexArray(fsaaVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glTrace("FSAA layer tex=%u %dx%d str=%.2f", texId, texW, texH, strength);
    return true;
}

// ---- 离屏画面 → 默认帧缓冲（present 前调用）----
// fsaa=false（且无圆角遮罩）：原样 blit（1:1 NEAREST 逐位一致；缩放档先 resolve 再 LINEAR 放大）。
// fsaa=true 或 cornerR>0：先 NEAREST resolve 到单样本纹理（MSAA read fb 的 blit 规定），
//   再用全屏三角形跑一趟（FXAA strength>0 才混合，否则原图）直接写默认帧缓冲——这一趟
//   顺带承担缩放（纹理 LINEAR 采样 + 窗口尺寸视口），并在 cornerR>0 时乘窗口外角
//   SDF 圆角覆盖率、预乘 alpha（配合逐像素透明窗口让圆角弧线矢量抗锯齿）。
void GLDevice::blitToScreen(bool fsaa, float strength, float cornerR, float cornerW, float cornerH) {
    if (pw_ <= 0 || ph_ <= 0 || w_ <= 0 || h_ <= 0) return;
    const bool mask = (cornerR > 0.0f && cornerW > 0.0f && cornerH > 0.0f);
    const float str = (fsaa && strength > 0.0f)
                    ? (strength > 1.0f ? 1.0f : strength) : 0.0f;
    if ((!mask && str <= 0.0f) || !resolveFbo_ || !resolveTex_ || !ensureFsaaProgram()) {
        const bool same = (pw_ == w_ && ph_ == h_);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        if (same) {
            glBlitFramebuffer(0, 0, pw_, ph_, 0, 0, w_, h_,
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
        } else {
            // 第一步：MSAA resolve（规范要求 NEAREST）
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo_);
            glBlitFramebuffer(0, 0, pw_, ph_, 0, 0, pw_, ph_,
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
            // 第二步：单样本纹理 LINEAR 缩放到窗口
            glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFbo_);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, pw_, ph_, 0, 0, w_, h_,
                              GL_COLOR_BUFFER_BIT, GL_LINEAR);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);   // 归位（截图读默认 fb）
        return;
    }
    // 第一步：MSAA resolve 到单样本纹理（NEAREST，规范要求；不缩放）
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo_);
    glBlitFramebuffer(0, 0, pw_, ph_, 0, 0, pw_, ph_,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    // 第二步：全屏 FXAA / 圆角遮罩一趟，直接写默认帧缓冲（视口=窗口像素，顺带缩放）
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w_, h_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);                       // 后处理是替换整帧，不叠色
    glUseProgram(fsaaProg_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, resolveTex_);
    glUniform1i(locFsaaTex_, 0);
    if (locFsaaTexel_ >= 0)
        glUniform2f(locFsaaTexel_, 1.0f / (float)pw_, 1.0f / (float)ph_);
    if (locFsaaStr_ >= 0)
        glUniform1f(locFsaaStr_, str);
    // 窗口外角圆角遮罩：坐标空间 = 窗口逻辑像素（cornerW/H = 窗口逻辑宽高，
    // cornerR = 该空间里的圆角半径）；过渡宽 = 1 物理像素 = cornerW / w_ 逻辑像素。
    if (locFsaaWin_ >= 0)
        glUniform2f(locFsaaWin_, mask ? cornerW : 1.0f, mask ? cornerH : 1.0f);
    if (locFsaaCorner_ >= 0)
        glUniform1f(locFsaaCorner_, mask ? cornerR : 0.0f);
    if (locFsaaAA_ >= 0)
        glUniform1f(locFsaaAA_, mask ? (cornerW / (float)w_) : 1.0f);
    glBindVertexArray(fsaaVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
    // 恢复帧内默认状态（下帧 beginFrame 也会重设，此处保证截图/异常路径不残留）
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, pw_, ph_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);      // 归位（截图读默认 fb）
    glTrace("FSAA %dx%d -> %dx%d str=%.2f cornerR=%.1f", pw_, ph_, w_, h_, str, mask ? cornerR : 0.0f);
}

} // namespace ui
