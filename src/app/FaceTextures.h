#pragma once
// ============================================================
// 方块六面贴图（存储：engine/textures/blocks/<id>/）
//
// 2026-12-09 起：存储与「快捷选择」分开，这里是程序内部数据，不进素材库。
//   <id>/f<ref>.png    同一张图被多个面共用时只存一份（ref = 首个使用它的面号）
//   <id>/faces.txt     首行 6，之后 6 行 `面号 分辨率 参考面号`（无效面写 `f 0 -1`）
// 旧平铺格式（<id>_<res>_<ref>.png + <id>.texmeta）只读兼容，保存时顺手迁移掉。
// 面号：0 顶 / 1 底 / 2 前 / 3 后 / 4 左 / 5 右
//
// 口径：像素是权威数据（rgba），png 是落盘表示；编辑页改完调 saveFaces 一次写齐。
// ============================================================
#include <string>
#include <vector>

namespace ui {
namespace content {

struct FacePixels {
    int res = 0;                        // 正方形边长（0 = 无图）
    std::vector<unsigned char> rgba;    // res*res*4
    bool valid() const { return res > 0 && (int)rgba.size() == res * res * 4; }
};

struct FaceSet {
    FacePixels f[6];
    int countValid() const {
        int n = 0;
        for (int i = 0; i < 6; i++) if (f[i].valid()) n++;
        return n;
    }
    void clearOne(int i) { f[i].res = 0; f[i].rgba.clear(); }
    void clearAll() { for (int i = 0; i < 6; i++) clearOne(i); }
};

// ---- 贴图目录作用域（2026-12-09：模组包里的方块六面贴图不能写进内核）----
// 空 = engine/textures/blocks（默认，老行为）；非空 = "<模组目录>/textures/blocks"。
// 六面贴图读写全部走 texScope 决定目录：编辑页保存前与加载前各设一次、用完复位。
void setTexScope(const std::string& modRel);
const std::string& texScope();

// ---- 启用即生效（2026-12-10 用户口径）----
// 启用名单里的模组，它们的 textures/blocks 作为「叠加层」参与读取：
// 读取顺序 = 当前作用域 → 叠加层（按启用顺序）→ 内核，谁有该 id 的 faces.txt 就用谁。
// 只影响「读」：saveFaces / importFacePng 仍然只写当前作用域，不会把图扩散进别的包。
// 名单本身不在这里解析，由 ContentRegistry::refreshTexOverlays 灌进来（读点唯一）。
void setTexOverlays(const std::vector<std::string>& modRels);
const std::vector<std::string>& texOverlays();

// 读 <id>/faces.txt + png（没有就读旧 <id>.texmeta；都没有返回全空）
// withOverlays=false：只认当前作用域（编辑页用这个，免得启用包的图被当成内核现状）
FaceSet loadFaces(const std::string& blockId, bool withOverlays = true);

// 从 lua 的 --@tex 六条相对路径读（既没 faces.txt 也没旧 texmeta 时的兜底）
FaceSet loadFacesFromPaths(const std::string texRel[6]);

// 写 png + faces.txt（整块方块目录重建；同内容面自动合并为一份文件）
bool saveFaces(const std::string& blockId, const FaceSet& fs);

// 删该 id 的全部贴图（新版整个方块目录 + 旧版 <id>_*.png / <id>.texmeta）；改 id 时用
void removeFacesFiles(const std::string& blockId);

// 从任意 png 导入到某面（超过 256 缩到 256；非正方形返回 false 并写 err）
bool importFacePng(const std::string& blockId, int face, const std::string& absSrcPath,
                   FaceSet& fs, std::string& err);

// 把 face 那张复制到全部 6 面；删除某面
void applyFaceToAll(FaceSet& fs, int face);
void removeFace(const std::string& blockId, int face, FaceSet& fs);

// 内容去重后的参考面（同 61 getRefFace：同分辨率 + 字节全等 → 取最小面号）
int refFaceOf(const FaceSet& fs, int face);

// 把一张面的像素导出成 png（图标保存用）
bool exportFacePng(const std::string& absPath, const FacePixels& px);

// 相对资源根的目录/文件名
// 两个目录各一个单点，别再各处硬编码：
//   texDirRel()              = engine/textures/blocks   程序生成的六面图（<id>/f<面>.png + faces.txt）
//   blockTexLibraryDirRel()  = assets/素材库/方块贴图     用户丢原图的素材库（只读导入，程序不写）
std::string texDirRel();
std::string blockTexLibraryDirRel();
std::string facePngRel(const std::string& blockId, int res, int refFace);

} // namespace content
} // namespace ui


