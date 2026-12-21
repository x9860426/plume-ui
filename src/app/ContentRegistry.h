#pragma once
// ============================================================
// 内容注册表（方块 / 道具）—— engine/blocks、engine/items 的唯一读取与回写口
//
// 数据格式 = 旧工程（第三代/61）的 `--@key value` 头注释 + 3 个脚本钩子，一个条目一个 lua：
//   engine/blocks/<id>.lua   见 engine/blocks/README.md（字段字典）
//   engine/items/<id>.lua    见 engine/items/README.md
//
// 口径：
//   · 只解析 `--@` 头；钩子原样保留，不在这里执行。
//   · 扫描结果缓存；文件被外部改过时调 invalidate() 再取。
//   · 读写一律走 core/Assets（UTF-8 路径），不直接 fopen。
// ============================================================
#include <string>
#include <vector>

#include "core/Math.h"   // Color

namespace ui {
namespace content {

struct BlockEntry {
    std::string id;          // --@block  （= 文件名去 .lua）
    std::string name;        // --@name
    std::string type;        // --@type（7 组）
    std::string desc;        // --@desc
    std::string icon;        // --@icon（相对 exe；Vastbox 扩展键）
    int   idnum = 0;         // --@idnum（Vastbox 扩展键）
    float color[4] = {0.50f, 0.50f, 0.52f, 1.00f};
    int   transparency = 100;
    float glowColor[3] = {1.00f, 1.00f, 0.80f};
    float glowRange = 0.0f, glowEnd = 0.20f, glowCurve = 1.50f, glowFade = 1.00f;
    int   glowThrough = 0, glowMode = 0, glowHandEmit = 1, glowHandMode = 1;
    int   collision = 1, support = 0;
    float solidSpeed = 1.00f, solidInertia = 1.00f;
    int   replaceable = 0, limitPlacementFace = 0;
    // --@cullMode：面剔除模式（0 默认：同种相邻剔面 / 1 可选：树叶，重叠面照画）
    int   cullMode = 0;
    float liquidUp = 0.70f, liquidFlow = 0.70f, liquidSink = 0.70f;
    int   liquidFlowDist = 8;
    float liquidFlowTime = 1.00f;
    float liquidPush = 0.00f;   // --@physLiquidPush 站在流动水里的推力（格/秒²）
    // 液体（2026-12-11 一比一移植第四代 FluidFlowEngine 的 Block 字段）：
    //   源与流动是两个不同的方块 ID，互相指向对方；族号决定谁和谁合并。
    int   liquidType = 0;            // --@physLiquidType  0 非液体 / 1 源 / 2 流动
    int   liquidFamily = 0;          // --@physLiquidFamily 水 1 / 岩浆 2 …
    std::string liquidFlowingBlock;  // --@physLiquidFlowingBlock  源块指向流动块 id
    std::string liquidSourceBlock;   // --@physLiquidSourceBlock   流动块指向源块 id
    int   liquidViscosity = 1;       // --@physLiquidViscosity  >1 时液位逐格逼近
    int   liquidRenewable = 1;       // --@physLiquidRenewable  两个源夹着可再生
    int   floodable = 0;             // --@physFloodable  能被液体灌满的空腔块
    int   faceRot[6] = {0, 0, 0, 0, 0, 0};
    std::string tex[6];      // top/bottom/front/back/left/right（空 = 用 color 平色）
    std::string scriptTail;  // 原始钩子文本（保存时原样写回）
    std::string iconPath;    // 扫描时解析好的图标相对路径（空 = 无图）；避免每帧 stat 磁盘
};

struct ItemEntry {
    std::string id;          // --@item
    std::string name;
    std::string desc;
    float color[4] = {0.50f, 0.50f, 0.52f, 1.00f};
    int   maxStack = 64;
    int   type = 0;          // 0普通/1工具/2武器/3食物/4材料/5发射器/6弹药/7道具
    int   durability = 0;
    int   modelType = 0;     // 0无 / 1 glb / 2 图片转体素
    std::string useEffect;
    float handRot[3] = {0.0f, 0.0f, 0.0f};
    float handOff[3] = {0.10f, 0.00f, 0.00f};
    float handScale = 2.00f, handFov = 72.0f, handThickness = 3.00f;
    int   handBump = 1, handShading = 0;
    std::string modelPath;   // --@model  模型文件（相对资源根，61：assets/item_models/<id>.glb）
    std::string srcPath;     // --@srcImg 图片转体素的源图（相对资源根，61：assets/item_src/<id>.png）
    std::string scriptTail;
    std::string iconPath;    // 扫描时解析好的图标相对路径（空 = 无图）
};

// 3D 方块（61 的「3D方块」档）：modelType 0 无 / 1 glb / 2 源图转体素
struct Block3DEntry {
    std::string id;          // --@3dblock（block3dN）
    std::string name;
    std::string desc;
    float color[4] = {0.50f, 0.50f, 0.52f, 1.00f};
    int   modelType = 0;
    float handRot[3] = {0.0f, 0.0f, 0.0f};
    float handOff[3] = {0.0f, 0.00f, 0.00f};
    float handScale = 1.00f, handFov = 72.0f, handThickness = 3.00f;
    int   handBump = 1, handShading = 0;
    std::string modelPath;   // --@model
    std::string srcPath;     // --@srcImg
    std::string scriptTail;
    std::string iconPath;    // 扫描时解析（engine/icons/3dblocks/<id>.png）
};

// 扫描（首次调用自动扫；invalidate() 后下次重扫）
const std::vector<BlockEntry>& blocks();
const std::vector<ItemEntry>& items();
const std::vector<Block3DEntry>& blocks3d();
void invalidate();

const BlockEntry* findBlock(const std::string& id);
const ItemEntry* findItem(const std::string& id);
const Block3DEntry* findBlock3D(const std::string& id);

// 液体的「流动块」= 源液派生的子产物，由引擎写格子、按父块参数跑，
// 不进玩家可见的方块列表、不当独立内容编辑（2026-12-13 用户口径）。
// 判据只看脚本里的 physLiquidType==2，不看 id 名字。
inline bool isLiquidChild(const BlockEntry& b) { return b.liquidType == 2; }
// 父块：流动块用 physLiquidSourceBlock 指的源液；找不到返回 nullptr
const BlockEntry* liquidParentOf(const BlockEntry& b);

// 回写单个条目（按 61 格式整文件重写；钩子尾部原样保留）
bool saveBlock(const BlockEntry& b);
bool saveItem(const ItemEntry& it);
bool saveBlock3D(const Block3DEntry& b3);

// 删除条目（lua + 图标）
bool removeBlock(const std::string& id);
bool removeItem(const std::string& id);
bool removeBlock3D(const std::string& id);

// 新建默认数据（id/name 已填，其余 61 默认值）
BlockEntry makeDefaultBlock(const std::string& id, const std::string& name);
ItemEntry  makeDefaultItem(const std::string& id, const std::string& name);
Block3DEntry makeDefaultBlock3D(const std::string& id, const std::string& name);

// 图标相对路径：优先 --@icon；没有就试 engine/icons/blocks|items/<id>.png；都不存在返回空
std::string blockIconPath(const BlockEntry& b);
std::string itemIconPath(const ItemEntry& it);
std::string block3DIconPath(const Block3DEntry& b3);

// 下一个可用编号（block21 起 / item 按类型前缀 + 编号 / block3dN）
std::string nextBlockId();
std::string nextItemId(int typeIdx);
std::string nextBlock3DId();

// ---- 写入作用域（2026-12-09：开发引擎里编模组，写到模组包，不落内核）----
// 空 = 内核 engine/*（默认，与以前完全一致）；
// 非空 = 模组包目录（如 "userdata/mods/test_pack"），保存时写到 <scope>/items 等子目录。
// 模组页进编辑页前 setWriteScope(模组目录)，离开时 setWriteScope("") 复位。
void setWriteScope(const std::string& modRel);
const std::string& writeScope();
// 从模组包里读一条道具（不动注册表；开发引擎打开模组条目 / 判重名用）
bool loadItemFrom(const std::string& modRel, const std::string& id, ItemEntry& out);
// 方块 / 3D 方块同样有「包内读一条」（贴图另走 FaceTextures::setTexScope）
bool loadBlockFrom(const std::string& modRel, const std::string& id, BlockEntry& out);
bool loadBlock3DFrom(const std::string& modRel, const std::string& id, Block3DEntry& out);
// 模组包里的下一个可用 id（与 nextItemId 同前缀规则，避开包内已占用）
std::string nextItemIdIn(const std::string& modRel, int typeIdx);
std::string nextBlockIdIn(const std::string& modRel);
std::string nextBlock3DIdIn(const std::string& modRel);

// ---- 内容改动版本号（2026-12-09）----
// 任何一次落盘（方块/道具/3D方块/六面贴图）都 +1；世界每帧比一次，
// 变了就重建体素调色板 + 全部区块重网格，编辑器里改的贴图立刻反映到世界里。
// 以前调色板只在进世界时建一次，编辑后进世界看还是旧面 —— 这就是「导入的面不对」。
unsigned long long contentRev();
void bumpContentRev();

// ---- 启用名单（userdata/mods/_enabled.txt）的**唯一读点**（2026-12-10）----
// 「启用即生效」：启用名单里带 textures/blocks 的模组，作为贴图叠加层参与 loadFaces 的读取；
// 启停一变就 refreshTexOverlays()（灌进 FaceTextures + bumpRev → 世界逐帧重建调色板）。
// 界面那边判启停走 modEnabledDir，禁止再各读一遍这个文件（第二处实现 = 分叉）。
std::vector<std::string> enabledModDirs();   // 名单原始顺序（谁先启用谁优先）
bool modEnabledDir(const std::string& dir);
// 名单按「目录名」存，脚本按 mod.lua 里的 id 归属（scripts/mod/sky_light.lua ↔ id "sky_light"）。
// 这条是 id → 目录 的反查：脚本要在 tick 里判自己有没有被停用，所以走缓存、不读盘。
bool modEnabledById(const char* id);
std::string modDirOfId(const char* id);      // 反查目录（空 = 没有这个 id 的模组）
void refreshTexOverlays(bool force = false);
const char* enabledListRel();   // 名单文件路径单源（界面写入也用它，别再各写一份）
// 启用名单的**唯一写点**（2026-12-13）：界面启停、脚本都走这里。
// 写盘后 refreshTexOverlays(true) 让叠加层与内容版本号跟上（脚本的启停比对也靠它）。
// 多光影模组允许同时启用、效果叠加；这里不做互斥停用。
bool setModEnabledDir(const std::string& dir, bool on);

// ---- 模组效果开关（2026-12-13）：模组声明的「有什么效果」+ 各自启停状态 ----
// 声明写在 mod.lua：
//   effects = {
//       { id = "skybox", name = "天空盒" },
//       { id = "clouds", name = "云朵" },
//   }
// 状态落 userdata/mods/<目录>/effects.txt（id=0 / id=1，缺行 = 开）。
// 「模组参数」页按这张表自动生成开关；脚本读它决定这一项做不做。
// 读点唯一：脚本走 mods.effect(id, 效果id)，界面走 modEffectsOfDir/modEffectOn。
struct ModEffect {
    std::string id;
    std::string name;
    bool on = true;
};
std::vector<ModEffect> modEffectsOfDir(const std::string& dir);
bool modEffectOn(const std::string& dir, const std::string& effectId);
// 唯一写点：改一项、按声明整表回写；不动启用名单。
bool setModEffectDir(const std::string& dir, const std::string& effectId, bool on);

} // namespace content
} // namespace ui
