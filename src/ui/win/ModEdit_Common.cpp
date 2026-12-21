// 模组编辑页 · 公共块：打开前指定状态 + Win32 文件对话框 + 贴图浏览/预览
// （由原 WinHandlers_ModEdit.cpp 拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include "core/Text.h"
#include "app/IsoIcon.h"          // content::rotateFaceUV：面旋转八档唯一一份
#include "core/Assets.h"         // ui::listFiles：读目录唯一入口
#include "platform/iface/IFileDialog.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>



namespace ui {

namespace moded {

const float kCtlA = 0.55f;

// 打开前指定的编辑类型（0=标准方块 1=道具 2=特色方块 3=生物）
int g_pendingType = 0;
// 打开前指定的工作区（0=内核 1=我的模组 2=下载模组）
int g_pendingWS = 0;
// 打开方（模组页）指定的「编哪一条」：kind 0=方块 1=道具；id 空 = 新建
int         g_pendingKind = 0;
std::string g_pendingId;
int         g_seedVer = 0;   // 每次指定目标 +1：窗口 State 复用也能正确重载

// 编辑页状态：编辑页并进了模组页那一扇窗里 → 一份静态实例（同屏只会有一个编辑页）
State g_state;

// 方块 7 个类型组（顺序与外观页下拉一致）
const char* kBlockTypeNames[7] = {
    "自然组", "植物组", "液体组", "光源组", "建筑组", "固体组", "其他组"
};
int blockTypeIdx(const std::string& t) {
    for (int i = 0; i < 7; i++) if (t == kBlockTypeNames[i]) return i;
    return 5;   // 未知 → 固体组
}

bool pickImageFileUtf8(std::string& outAbs) {
    plat::FileDialogFilter filter;
    filter.description = "图片文件";
    filter.pattern = "*.png;*.jpg;*.jpeg;*.bmp;*.gif";
    return plat::createFileDialog()->pickOpen(outAbs, "选择方块贴图", filter);
}

bool pickGlbFileUtf8(std::string& outAbs) {
    plat::FileDialogFilter filter;
    filter.description = "glTF 模型";
    filter.pattern = "*.glb;*.gltf";
    return plat::createFileDialog()->pickOpen(outAbs, "选择道具模型", filter);
}

bool pickFolderUtf8(std::string& outAbs) {
    return plat::createFileDialog()->pickFolder(outAbs, "选择贴图文件夹");
}

void shellOpenPath(const std::string& absPath) {
    if (absPath.empty()) return;
    plat::createFileSystem()->openInShell(absPath);
}

// 快捷选择 = 素材库浏览：只负责看素材、把一张图导进当前面；
// 导入后拷进存储目录（engine/textures/blocks/<id>/），素材原图不动。
// 素材库 = content::blockTexLibraryDirRel()。
// 只有这一个目录，不再列一串候选往上退 —— 存储是 engine/textures/blocks/<id>/，
// 素材库是 assets/素材库/方块贴图/，两边互不嵌套、互不混放。
// 目录不存在就建一个空的（列表空着 = 素材库还没放图，比偷偷跳到别的目录可解释）。
std::string quickDefaultDir() {
    const std::string abs = assetPath(content::blockTexLibraryDirRel().c_str());
    plat::createFileSystem()->ensureDir(abs);
    return abs;
}

// 扫目录（61 scanQuickTexDir）：只收图片，按名排序
void scanQuickTex(State& st) {
    if (st.quickDirAbs_.empty()) st.quickDirAbs_ = quickDefaultDir();
    st.quickNames_.clear();
    st.quickPaths_.clear();
    // 读目录统一走 ui::listFiles（绝对路径直通，后缀过滤在那里做）
    const std::vector<std::string> files =
        ui::listFiles(st.quickDirAbs_, ".png,.jpg,.jpeg,.bmp,.gif,.tga", 0);
    for (const std::string& p : files) {
        const size_t slash = p.find_last_of("/\\");
        st.quickNames_.push_back(slash == std::string::npos ? p : p.substr(slash + 1));
        st.quickPaths_.push_back(p);
    }
    std::sort(st.quickNames_.begin(), st.quickNames_.end());
    // 路径按名字顺序重排（同名靠名排序，简化为同序重建）
    st.quickPaths_.clear();
    for (const std::string& n : st.quickNames_) st.quickPaths_.push_back(st.quickDirAbs_ + "/" + n);
    st.quickScanPending_ = false;
}

// 贴图属性区 80×80 预览纹理（只留 3D：2D 模式已删除，没有独立信息量）
//   3D = renderIsoIcon 等距投影三面（顶/前/右）；当前面不在三面里就摆到「前」位
// 缓存键 = **面像素指纹** + 当前面 + 该面旋转 + 基本色。
//   以前只吃 facesVer_，谁改面时忘了 ++ 或先 releaseAll 再改，图标就停在旧图上
//   （用户：「伪装3D图标更换贴图怎么没有同步」）。现在直接对 st.faces_ 采样算指纹，
//   不管走哪条路（导入 / 删除 / 应用到全部面 / 图片编辑器回写 / 快捷格子），
//   只要像素变了键就变，图标必定重算。
uint32_t previewTexture(RenderDevice* dev, State& st) {
    if (!dev) return 0;
    const int fi = (st.devBaseEditFaceIdx_ >= 0 && st.devBaseEditFaceIdx_ < 6)
                 ? st.devBaseEditFaceIdx_ : 0;
    // 面像素指纹（FNV-1a，每面采样 13 个字节，代价可忽略）
    unsigned int fh = 2166136261u;
    for (int i = 0; i < 6; i++) {
        const content::FacePixels& p = st.faces_.f[i];
        fh = (fh ^ (unsigned int)p.res) * 16777619u;
        if (!p.rgba.empty() && p.res > 1) {
            const size_t n = p.rgba.size();
            const size_t step = n / 13 > 0 ? n / 13 : 1;
            for (size_t k = 0; k + 3 < n; k += step)
                fh = (fh ^ (unsigned int)p.rgba[k] ^ ((unsigned int)p.rgba[k + 1] << 8)) * 16777619u;
            fh = (fh ^ (unsigned int)p.rgba[n - 1]) * 16777619u;
        }
    }
    const unsigned int colorKey = ((unsigned int)(st.devBaseEditBaseColor_.r * 255.0f) << 16) |
                                  ((unsigned int)(st.devBaseEditBaseColor_.g * 255.0f) << 8) |
                                   (unsigned int)(st.devBaseEditBaseColor_.b * 255.0f);
    // 64 位拼接后再折叠，避免 colorKey*4096 那种 int 溢出（旧键就是这么撞的）
    const unsigned long long hk =
        ((unsigned long long)fh << 32) ^ ((unsigned long long)colorKey << 16) ^
        ((unsigned long long)(fi & 7) << 8) ^ (unsigned long long)(st.faceRot_[fi] & 7) ^
        ((unsigned long long)(st.devBaseEditAutoRotate_ ? 1 : 0));
    const int key = (int)(hk & 0x7fffffffULL);
    if (st.previewTex_ && st.previewTexKey_ == key) return st.previewTex_;
    // 旧纹理不在这里 destroy：uploadRgba 用固定 key 覆盖，句柄归 ImageSystem 持有
    st.previewTex_ = 0;

    const int size = 128;
    std::vector<unsigned char> px;
    {
        const float baseC[3] = {st.devBaseEditBaseColor_.r, st.devBaseEditBaseColor_.g, st.devBaseEditBaseColor_.b};
        // 等距三面默认 顶/前/右；当前面不在这三面里（后/左/底）就把它摆到「前」的位置，
        // 否则选了后面再切 3D 永远看不到自己在编辑的那一面 = 「没反应」
        int order[3] = {0, 2, 5};
        if (fi != 0 && fi != 2 && fi != 5) order[1] = fi;
        content::renderIsoIcon(px, size, size, st.faces_, baseC, st.faceRot_, true, order);
    }
    if (px.empty()) { st.previewTexKey_ = key; return 0; }
    // 纹理上传走 ImageSystem.uploadRgba（唯一入口）：同 key 覆盖旧纹理、随设备重建整体释放。
    // 业务不再自己 create/destroyTexture（那种写法切后端/改分辨率会留悬空 id）。
    st.previewTex_ = g_images.uploadRgba(dev, "modedit_preview", px.data(), size, size).tex;
    st.previewTexKey_ = key;
    return st.previewTex_;
}

// 快捷选择：导入当前面（草稿态）。按下边沿、按住首个命中格两个入口共用。
bool applyQuickTexture(State& st, int qi) {
    if (qi < 0 || qi >= (int)st.quickPaths_.size()) return false;
    static const char* const kFaceName[6] = {
        u8"顶面", u8"底面", u8"前面", u8"后面", u8"左面", u8"右面"};
    const int faceNow = st.devBaseEditFaceIdx_;
    const std::string src = st.quickPaths_[qi];
    std::string err;
    content::setTexScope(devBaseModRel(st));       // importFacePng 落盘也走当前贴图目录
    const bool imported = content::importFacePng(st.editId_, faceNow, src, st.faces_, err);
    content::setTexScope(std::string());
    if (imported) {
        const size_t sl = src.find_last_of("\\/");
        st.texSrcName_ = (sl == std::string::npos) ? src : src.substr(sl + 1);
        // 只改内存：保存时统一写 f<面>.png + faces.txt
        g_images.releaseAll();
        st.facesVer_++;
        st.previewTexKey_ = -1;
        st.saveTip_ = std::string("已导入 ") +
                      kFaceName[(faceNow >= 0 && faceNow < 6) ? faceNow : 0] +
                      u8"（按「保存」才写入磁盘）";
    } else {
        st.saveTip_ = "导入失败：" + err;
    }
    st.saveTipT_ = ui::kHintStaySec;
    return imported;
}

// 六面预览纹理：内存 → 纹理（不碰磁盘）
// 贴图导入/删除/应用全部面现在只是改 st.faces_（草稿），保存时才写 faces.txt + f<面>.png，
// 所以 3D 预览不能再去 g_images.load(磁盘路径)：没保存就没有文件，会一直显示"无贴图"。
uint32_t facePreviewTex(RenderDevice* dev, State& st, int face) {
    if (!dev || face < 0 || face >= 6) return 0;
    const content::FacePixels& px = st.faces_.f[face];
    if (!px.valid()) return 0;
    // 键固定到「方块 id + 面号」：内容变了走 g_images.releaseAll() 重传，
    // 不带版本号，避免每改一次就在图片系统里堆一张新纹理。
    const std::string key = ui::fmt("modedit_face|%s|%d", st.facesId_.c_str(), face);
    return g_images.uploadRgba(dev, key.c_str(), px.rgba.data(), px.res, px.res).tex;
}

// 透视四边形贴图：按 N×N 小格提交（61 renderAppearanceTab3 的逐网格 quad）
// 大三角形直接贴 4 角 UV 在透视投影下会仿射扭曲，分格后误差降到 1/N 边长
void drawFaceTexturedGrid(RenderDevice* dev, const Vec2 pts[4], const Vec2 uvc[4],
                          uint32_t tex, int n, float bright, int rot) {
    if (!dev || !tex) return;
    if (n < 1) n = 1;
    if (n > 32) n = 32;
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> inds;
    verts.clear();
    inds.clear();
    const Color cc(bright, bright, bright, 1.0f);
    // (s,t)：s 沿 pts0→pts1，t 沿 pts0→pts3，双线性插值几何（61 lerpPt 同口径）。
    //   uv 不直接等于 (s,t)：每个角的贴图坐标由调用方按世界渲染的面 UV 基准给出
    //   （uvc[4]），这里按同样的权重插值，再乘面旋转档位。
    auto posOf = [&](float s, float t) {
        const float u = s, v = t;
        return Vec2((1.0f-u)*(1.0f-v)*pts[0].x + u*(1.0f-v)*pts[1].x + u*v*pts[2].x + (1.0f-u)*v*pts[3].x,
                    (1.0f-u)*(1.0f-v)*pts[0].y + u*(1.0f-v)*pts[1].y + u*v*pts[2].y + (1.0f-u)*v*pts[3].y);
    };
    // 面旋转：与伪 3D 图标 / 世界渲染共用 content::rotateFaceUV，八档全走同一份换算。
    // V 轴翻转：立方体的投影是屏幕坐标（y 向下），贴图 v=0 在图像顶行，
    // 所以采样时要取 1-v —— 61 renderAppearanceTab3 的 ty=(1.0f-vc)*res 正是这个翻转。
    // 上一轮我把它当「镜像 bug」删掉了，结果六面贴图整体上下反（草方块侧面草在下、土在上）。
    auto uvOf = [&](float s, float t, float& ru, float& rv) {
        const float u = (1.0f-s)*(1.0f-t)*uvc[0].x + s*(1.0f-t)*uvc[1].x + s*t*uvc[2].x + (1.0f-s)*t*uvc[3].x;
        const float v = (1.0f-s)*(1.0f-t)*uvc[0].y + s*(1.0f-t)*uvc[1].y + s*t*uvc[2].y + (1.0f-s)*t*uvc[3].y;
        float r0 = u, v0 = v;
        content::rotateFaceUV(u, v, rot, r0, v0);
        ru = r0;
        rv = 1.0f - v0;
    };
    verts.reserve((size_t)(n + 1) * (n + 1) * 4);
    for (int gy = 0; gy < n; gy++) {
        for (int gx = 0; gx < n; gx++) {
            const float s0 = (float)gx / n, s1 = (float)(gx + 1) / n;
            const float t0 = (float)gy / n, t1 = (float)(gy + 1) / n;
            float u00, v00, u10, v10, u11, v11, u01, v01;
            uvOf(s0, t0, u00, v00);
            uvOf(s1, t0, u10, v10);
            uvOf(s1, t1, u11, v11);
            uvOf(s0, t1, u01, v01);
            const uint32_t base = (uint32_t)verts.size();
            verts.push_back(Vertex{posOf(s0, t0), Vec2(u00, v00), cc});
            verts.push_back(Vertex{posOf(s1, t0), Vec2(u10, v10), cc});
            verts.push_back(Vertex{posOf(s1, t1), Vec2(u11, v11), cc});
            verts.push_back(Vertex{posOf(s0, t1), Vec2(u01, v01), cc});
            inds.push_back(base + 0); inds.push_back(base + 1); inds.push_back(base + 2);
            inds.push_back(base + 0); inds.push_back(base + 2); inds.push_back(base + 3);
        }
    }
    dev->drawTriangles(verts.data(), (int)verts.size(), inds.data(), (int)inds.size(), tex, true);
}

// 透视正确版：P 是四个角的**3D 坐标**（未旋转的模型空间），函数内部
//   1) 在面内按 (s,t) 双线性插值出 3D 点；
//   2) 用和主渲染完全相同的「偏航 → 俯仰 → 透视」公式投影到屏幕；
//   3) UV 仍按 uvc 四角双线性 + 面旋转（与世界渲染同一口径）。
// 为什么需要它：drawFaceTexturedGrid 是对**投影之后的 4 个屏幕点**做双线性插值，
// 那是仿射近似 —— 透视越强（放大、拖到正面），面中间就越是往里塌，
// 看上去像「内凹」。在 3D 里细分再投影就不会有这个问题。
void drawFaceTexturedGridPersp(RenderDevice* dev, const float P[4][3], const Vec2 uvc[4],
                               uint32_t tex, int n, float bright, int rot,
                               float cyR, float syR, float cp, float sp,
                               float cd, float cx0, float cy0, float psc) {
    if (!dev || !tex) return;
    if (n < 1) n = 1;
    if (n > 32) n = 32;
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> inds;
    verts.clear();
    inds.clear();
    const Color cc(bright, bright, bright, 1.0f);
    auto posOf = [&](float s, float t) {
        float p3[3];
        for (int a = 0; a < 3; a++) {
            p3[a] = (1.0f-s)*(1.0f-t)*P[0][a] + s*(1.0f-t)*P[1][a]
                  + s*t*P[2][a]           + (1.0f-s)*t*P[3][a];
        }
        const float x1 =  p3[0]*cyR + p3[2]*syR;
        const float z1 = -p3[0]*syR + p3[2]*cyR;
        const float y2 =  p3[1]*cp + z1*sp;
        const float z2 = -p3[1]*sp + z1*cp;
        float zc = cd - z2;
        if (zc < 0.05f) zc = 0.05f;          // 顶点越过相机就夹住，避免除出翻转
        return Vec2(cx0 + x1 / zc * psc, cy0 - y2 / zc * psc);
    };
    auto uvOf = [&](float s, float t, float& ru, float& rv) {
        const float u = (1.0f-s)*(1.0f-t)*uvc[0].x + s*(1.0f-t)*uvc[1].x + s*t*uvc[2].x + (1.0f-s)*t*uvc[3].x;
        const float v = (1.0f-s)*(1.0f-t)*uvc[0].y + s*(1.0f-t)*uvc[1].y + s*t*uvc[2].y + (1.0f-s)*t*uvc[3].y;
        float r0 = u, v0 = v;
        content::rotateFaceUV(u, v, rot, r0, v0);
        ru = r0;
        rv = 1.0f - v0;
    };
    verts.reserve((size_t)(n + 1) * (n + 1) * 4);
    for (int gy = 0; gy < n; gy++) {
        for (int gx = 0; gx < n; gx++) {
            const float s0 = (float)gx / n, s1 = (float)(gx + 1) / n;
            const float t0 = (float)gy / n, t1 = (float)(gy + 1) / n;
            float u00, v00, u10, v10, u11, v11, u01, v01;
            uvOf(s0, t0, u00, v00);
            uvOf(s1, t0, u10, v10);
            uvOf(s1, t1, u11, v11);
            uvOf(s0, t1, u01, v01);
            const uint32_t base = (uint32_t)verts.size();
            verts.push_back(Vertex{posOf(s0, t0), Vec2(u00, v00), cc});
            verts.push_back(Vertex{posOf(s1, t0), Vec2(u10, v10), cc});
            verts.push_back(Vertex{posOf(s1, t1), Vec2(u11, v11), cc});
            verts.push_back(Vertex{posOf(s0, t1), Vec2(u01, v01), cc});
            inds.push_back(base + 0); inds.push_back(base + 1); inds.push_back(base + 2);
            inds.push_back(base + 0); inds.push_back(base + 2); inds.push_back(base + 3);
        }
    }
    dev->drawTriangles(verts.data(), (int)verts.size(), inds.data(), (int)inds.size(), tex, true);
}

// 生成并落盘伪 3D 图标 png（61 saveIsoIconPng）：<scope>/icons/blocks/<id>.png
// scope 为空写引擎内核，非空写模组包（与 lua 的写入作用域一致）
// 返回相对资源根路径（失败返回空）。写 lua 的 --@icon 由调用方负责
std::string writeIsoIconPng(const std::string& id, const State& st) {
    if (id.empty()) return std::string();
    const int size = 128;
    std::vector<unsigned char> px;
    const float baseC[3] = {st.devBaseEditBaseColor_.r, st.devBaseEditBaseColor_.g, st.devBaseEditBaseColor_.b};
    content::renderIsoIcon(px, size, size, st.faces_, baseC, st.faceRot_, true);
    if (px.empty()) return std::string();

    content::FacePixels fp;
    fp.res = size;
    fp.rgba = std::move(px);

    const std::string scope = content::writeScope();
    const std::string rel = (scope.empty() ? std::string("engine/icons/blocks/")
                                           : scope + "/icons/blocks/") + id + ".png";
    if (!content::exportFacePng(assetPath(rel.c_str()), fp)) return std::string();
    return rel;
}

}  // namespace moded

}  // namespace ui


