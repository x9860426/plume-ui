// ============================================================
// 六面贴图读写（格式见 FaceTextures.h）
// ============================================================
#include "FaceTextures.h"

#include "ContentRegistry.h"   // bumpContentRev：贴图落盘也算内容改动
#include "core/Assets.h"
#include "core/Log.h"
#include "platform/iface/IFileSystem.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>


#include "stb_image_write.h"

namespace ui {
namespace content {
namespace {

const char* kTexDir = "engine/textures/blocks";
// 素材库：用户自己丢原图的目录，程序只读不写（编辑器的「快捷选择」只看这里）。
// 与 kTexDir 彻底分开：一个是原图素材，一个是程序按方块生成的六面图。
const char* kTexLibraryDir = "assets/素材库/方块贴图";
std::string g_texScope;   // 空 = 内核；非空 = 模组目录
std::vector<std::string> g_texOverlays;   // 启用名单里的模组目录（"userdata/mods/<dir>"，按启用顺序）

// 当前贴图目录（相对资源根）：内核 or 模组包
std::string texDirNow() {
    return g_texScope.empty() ? std::string(kTexDir) : (g_texScope + "/textures/blocks");
}

// 存储布局（2026-12-09 改）：每方块一个目录，程序内部数据，不跟素材库混在一起
//   <texDir>/<id>/f<ref>.png     一张图 = 一个内容（同内容的面共用 ref 那张）
//   <texDir>/<id>/faces.txt      首行 6，之后每行 "face res ref"
// 旧平铺格式（<id>_<res>_<ref>.png + <id>.texmeta）只读兼容，保存时顺手清掉。
std::string blockDirRel(const std::string& id) { return texDirNow() + "/" + id; }
std::string blockMetaRel(const std::string& id) { return blockDirRel(id) + "/faces.txt"; }

plat::IFileSystem* platFs() {
    static plat::IFileSystem* s = nullptr;
    if (!s) s = plat::createFileSystem();
    return s;
}

std::string stemOf(const std::string& name) {
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".lua") == 0)
        return name.substr(0, name.size() - 4);
    return name;
}

// PNG 编码后按 UTF-8 路径落盘（stbi_write_png 内部 fopen 是 ANSI，中文路径会失败）
static void pngCollect(void* ctx, void* data, int size) {
    if (data && size > 0) ((std::string*)ctx)->append((const char*)data, (size_t)size);
}
bool writePngUtf8(const std::string& absPath, int w, int h, const unsigned char* rgba) {
    std::string bytes;
    if (!stbi_write_png_to_func(pngCollect, &bytes, w, h, 4, rgba, w * 4)) return false;
    if (bytes.empty()) return false;
    return writeFileUtf8(absPath.c_str(), bytes);
}

// 最近邻缩放到 size（像素贴图放大用最近邻，避免糊）
void resizeNearest(const unsigned char* src, int sw, int sh, unsigned char* dst, int size) {
    for (int y = 0; y < size; y++) {
        int sy = (int)((float)y * sh / size);
        if (sy >= sh) sy = sh - 1;
        for (int x = 0; x < size; x++) {
            int sx = (int)((float)x * sw / size);
            if (sx >= sw) sx = sw - 1;
            memcpy(dst + (y * size + x) * 4, src + (sy * sw + sx) * 4, 4);
        }
    }
}

// 相对资源根的 png → FacePixels（非正方形/读不到返回 false）
bool decodeFacePngRel(const std::string& rel, FacePixels& out) {
    out.res = 0;
    out.rgba.clear();
    if (rel.empty()) return false;
    std::string bytes;
    if (!readFileUtf8(assetPath(rel.c_str()).c_str(), bytes) || bytes.empty()) return false;
    int w = 0, h = 0;
    if (!decodeImageBytes(bytes.data(), (int)bytes.size(), w, h, out.rgba)) return false;
    if (w != h || w <= 0) { out.rgba.clear(); return false; }
    out.res = w;
    return true;
}

// 目录显式传进来的两个文件名构造：读要按顺序试多个目录，不能再隐式吃 texDirNow()
std::string facePngIn(const std::string& texDir, const std::string& blockId, int refFace) {
    char buf[320];
    snprintf(buf, sizeof(buf), "%s/%s/f%d.png", texDir.c_str(), blockId.c_str(),
             refFace < 0 ? 0 : refFace);
    return buf;
}

std::string legacyFacePngIn(const std::string& texDir, const std::string& blockId, int res,
                            int refFace) {
    char buf[320];
    snprintf(buf, sizeof(buf), "%s/%s_%d_%d.png", texDir.c_str(), blockId.c_str(), res, refFace);
    return buf;
}

// 读一张面（新布局优先，旧平铺兜底）；读不到就返回 false，由调用方继续试下一个目录
bool readFacePng(const std::string& texDir, const std::string& blockId, bool isNew,
                 int res, int refFace, FacePixels& out) {
    out.res = 0;
    out.rgba.clear();
    const std::string rel = isNew ? facePngIn(texDir, blockId, refFace)
                                  : legacyFacePngIn(texDir, blockId, res, refFace);
    return decodeFacePngRel(rel, out);
}

} // namespace

std::string texDirRel() { return texDirNow(); }
std::string blockTexLibraryDirRel() { return kTexLibraryDir; }

void setTexScope(const std::string& modRel) { g_texScope = modRel; }
const std::string& texScope() { return g_texScope; }
void setTexOverlays(const std::vector<std::string>& modRels) { g_texOverlays = modRels; }
const std::vector<std::string>& texOverlays() { return g_texOverlays; }

std::string facePngRel(const std::string& blockId, int res, int refFace) {
    (void)res;   // 分辨率写进 faces.txt，不再进文件名（改分辨率不再产生新文件、也不会留旧图）
    return facePngIn(texDirNow(), blockId, refFace);
}

// 解析 meta 文本（新 faces.txt 与旧 .texmeta 同一套格式：首行面数，之后 "face res ref"）
static int parseFaceMeta(const std::string& meta, int face[6], int res[6], int ref[6]) {
    int declared = 0;
    if (sscanf(meta.c_str(), "%d", &declared) != 1) return 0;
    int count = 0;
    size_t pos = meta.find('\n');
    if (pos == std::string::npos) return 0;
    while (pos < meta.size() && count < 6) {
        size_t e = meta.find('\n', pos + 1);
        if (e == std::string::npos) e = meta.size();
        const std::string line = meta.substr(pos + 1, e - pos - 1);
        int f = 0, r = 0, rf = 0;
        if (sscanf(line.c_str(), "%d %d %d", &f, &r, &rf) == 3 && f >= 0 && f < 6) {
            face[count] = f; res[count] = r; ref[count] = rf;
            count++;
        }
        pos = e;
    }
    return count;
}

FaceSet loadFaces(const std::string& blockId, bool withOverlays) {
    FaceSet out;
    out.clearAll();
    if (blockId.empty()) return out;

    // 目录顺序（2026-12-10「启用即生效」）：当前作用域 → 启用的模组（按启用顺序）→ 内核。
    // 谁有该 id 的 faces.txt / 旧 .texmeta 就用谁，后面的目录不再看（先命中的赢）。
    std::vector<std::string> dirs;
    if (!g_texScope.empty()) dirs.push_back(g_texScope + "/textures/blocks");
    if (withOverlays) {
        for (const std::string& m : g_texOverlays) {
            if (m.empty()) continue;
            const std::string dir = m + "/textures/blocks";
            if (dir == texDirNow()) continue;          // 同一个目录不重复试
            dirs.push_back(dir);
        }
    }
    dirs.push_back(kTexDir);

    std::string meta, hitDir;
    bool isNew = true;
    for (const std::string& dir : dirs) {
        meta.clear();
        isNew = true;
        if (!readFileUtf8(assetPath((dir + "/" + blockId + "/faces.txt").c_str()).c_str(), meta)) {
            isNew = false;
            if (!readFileUtf8(assetPath((dir + "/" + blockId + ".texmeta").c_str()).c_str(), meta))
                continue;
        }
        hitDir = dir;
        break;
    }
    if (hitDir.empty()) return out;

    int face[6], res[6], ref[6];
    const int metaCount = parseFaceMeta(meta, face, res, ref);
    if (metaCount <= 0) return out;

    std::set<int> loadedRefs;
    for (int i = 0; i < metaCount; i++) {
        const int rf = ref[i];
        if (rf < 0 || rf >= 6 || res[i] <= 0) continue;
        if (loadedRefs.count(rf)) continue;
        loadedRefs.insert(rf);
        if (!readFacePng(hitDir, blockId, isNew, res[i], rf, out.f[rf])) continue;
    }
    // 参考面复制到真正使用的面
    for (int i = 0; i < metaCount; i++) {
        const int fi = face[i], rf = ref[i];
        if (fi < 0 || fi >= 6 || rf < 0 || fi == rf) continue;
        if (out.f[rf].valid()) {
            out.f[fi].res = out.f[rf].res;
            out.f[fi].rgba = out.f[rf].rgba;
        }
    }
    return out;
}

bool saveFaces(const std::string& blockId, const FaceSet& fs) {
    if (blockId.empty()) return false;
    const std::string dirAbs = assetPath(texDirNow().c_str());
    const std::string blkDirAbs = assetPath(blockDirRel(blockId).c_str());
    platFs()->ensureDir(dirAbs);

    // 1) 本方块目录整块重建（f0..f5 每面最多一张，删干净再写，不会留旧面）
    //    顺手清掉旧平铺格式的残留：<id>_<res>_<ref>.png 与 <id>.texmeta
    if (platFs()->exists(blkDirAbs)) platFs()->removePath(blkDirAbs);
    platFs()->ensureDir(blkDirAbs);
    std::vector<plat::FsEntry> list;
    if (platFs()->listDir(dirAbs, list)) {
        const std::string prefix = blockId + "_";
        const std::string legacyMeta = blockId + ".texmeta";
        for (const plat::FsEntry& e : list) {
            if (e.dir) continue;
            const bool isLegacyPng = e.name.compare(0, prefix.size(), prefix) == 0 &&
                                     e.name.size() > 4 &&
                                     e.name.compare(e.name.size() - 4, 4, ".png") == 0;
            if (isLegacyPng || e.name == legacyMeta)
                platFs()->removePath(dirAbs + "/" + e.name);
        }
    }

    // 2) 同内容面合并：ref = 首个字节相同且同分辨率的面
    int refOf[6] = {-1, -1, -1, -1, -1, -1};
    std::set<int> written;
    for (int f = 0; f < 6; f++) {
        if (!fs.f[f].valid()) continue;
        int ref = f;
        for (int i = 0; i < f; i++) {
            if (!fs.f[i].valid()) continue;
            if (fs.f[i].res != fs.f[f].res) continue;
            if (fs.f[i].rgba.size() == fs.f[f].rgba.size() &&
                memcmp(fs.f[i].rgba.data(), fs.f[f].rgba.data(), fs.f[i].rgba.size()) == 0) {
                ref = i;
                break;
            }
        }
        refOf[f] = ref;
        if (written.count(ref)) continue;
        written.insert(ref);
        const std::string rel = facePngRel(blockId, fs.f[ref].res, ref);
        if (!writePngUtf8(assetPath(rel.c_str()), fs.f[ref].res, fs.f[ref].res, fs.f[ref].rgba.data())) {
            UI_LOG_WARN("saveFaces: write png failed %s", rel.c_str());
            return false;
        }
    }

    // 3) faces.txt（写进本方块目录，与图片同一处；程序内部数据，不进素材库）
    std::string meta = "6\n";
    char line[64];
    for (int f = 0; f < 6; f++) {
        if (refOf[f] < 0) snprintf(line, sizeof(line), "%d 0 -1\n", f);
        else               snprintf(line, sizeof(line), "%d %d %d\n", f, fs.f[f].res, refOf[f]);
        meta += line;
    }
    const bool metaOk = writeFileUtf8(assetPath(blockMetaRel(blockId).c_str()).c_str(), meta);
    if (metaOk) bumpContentRev();   // 世界侧据版本号重建调色板 + 重网格
    return metaOk;
}

bool importFacePng(const std::string& blockId, int face, const std::string& absSrcPath,
                   FaceSet& fsOut, std::string& err) {
    (void)blockId;
    if (face < 0 || face >= 6) { err = "面号越界"; return false; }

    std::string bytes;
    if (!readFileUtf8(absSrcPath.c_str(), bytes) || bytes.empty()) { err = "读不到图片文件"; return false; }
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;
    if (!decodeImageBytes(bytes.data(), (int)bytes.size(), w, h, rgba)) { err = "不是能解开的 PNG/JPG"; return false; }
    if (w != h) { err = "贴图必须是正方形（当前不是）"; return false; }

    int size = w;
    if (size > 256) size = 256;
    std::vector<unsigned char> dst((size_t)size * size * 4);
    if (size == w) memcpy(dst.data(), rgba.data(), dst.size());
    else resizeNearest(rgba.data(), w, h, dst.data(), size);

    fsOut.f[face].res = size;
    fsOut.f[face].rgba = std::move(dst);
    return true;
}

void applyFaceToAll(FaceSet& fsOut, int face) {
    if (face < 0 || face >= 6 || !fsOut.f[face].valid()) return;
    for (int i = 0; i < 6; i++) {
        if (i == face) continue;
        fsOut.f[i].res = fsOut.f[face].res;
        fsOut.f[i].rgba = fsOut.f[face].rgba;
    }
}

void removeFace(const std::string& blockId, int face, FaceSet& fsOut) {
    (void)blockId;
    if (face < 0 || face >= 6) return;
    fsOut.clearOne(face);
}

void removeFacesFiles(const std::string& blockId) {
    if (blockId.empty()) return;
    const std::string dirAbs = assetPath(texDirNow().c_str());
    // 新布局：整块方块目录删掉
    const std::string blkDirAbs = assetPath(blockDirRel(blockId).c_str());
    if (platFs()->exists(blkDirAbs)) platFs()->removePath(blkDirAbs);
    // 旧平铺格式的残留一并清
    std::vector<plat::FsEntry> list;
    if (!platFs()->listDir(dirAbs, list)) { bumpContentRev(); return; }
    const std::string pngPrefix = blockId + "_";
    const std::string metaName = blockId + ".texmeta";
    for (const plat::FsEntry& e : list) {
        if (e.dir) continue;
        bool isPng = e.name.size() > 4 && e.name.compare(e.name.size() - 4, 4, ".png") == 0 &&
                     e.name.compare(0, pngPrefix.size(), pngPrefix) == 0;
        if (isPng || e.name == metaName) platFs()->removePath(dirAbs + "/" + e.name);
    }
    bumpContentRev();
}

int refFaceOf(const FaceSet& fs, int face) {
    if (face < 0 || face >= 6 || !fs.f[face].valid()) return -1;
    for (int i = 0; i < face; i++) {
        if (!fs.f[i].valid() || fs.f[i].res != fs.f[face].res) continue;
        if (fs.f[i].rgba.size() == fs.f[face].rgba.size() &&
            memcmp(fs.f[i].rgba.data(), fs.f[face].rgba.data(), fs.f[i].rgba.size()) == 0)
            return i;
    }
    return face;
}

FaceSet loadFacesFromPaths(const std::string texRel[6]) {
    FaceSet out;
    out.clearAll();
    for (int i = 0; i < 6; i++) {
        if (texRel[i].empty()) continue;
        decodeFacePngRel(texRel[i], out.f[i]);
    }
    return out;
}

bool exportFacePng(const std::string& absPath, const FacePixels& px) {
    if (!px.valid() || absPath.empty()) return false;
    return writePngUtf8(absPath, px.res, px.res, px.rgba.data());
}

} // namespace content
} // namespace ui



