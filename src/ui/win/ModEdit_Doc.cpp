// 模组编辑页 · 读写卡：注册表数据 ↔ 控件状态（loadCard / saveCardFromState）
// （由原 WinHandlers_ModEdit.cpp 拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include "WinHandlers_ModPage.h"     // modpage::wsModNames：工作区序号 → 模组目录名
#include <cstdio>
#include <cstring>

namespace ui {

namespace moded {

// 当前编辑页所在工作区 → 模组包相对目录（空 = 内核框架）。
// 开发引擎里编条目必须靠它决定「写到哪儿」：非空 = 只写模组包，内核一个字节都不动。
std::string devBaseModRel(const State& st) {
    if (st.devBaseWs_ <= 0) return std::string();
    const std::vector<std::string> names = modpage::wsModNames();
    const int k = st.devBaseWs_ - 1;
    if (k < 0 || k >= (int)names.size()) return std::string();
    return "userdata/mods/" + names[(size_t)k];
}

// 打开时把注册表数据灌进编辑页的控件状态（反过来见 saveCardFromState）
void loadCard(State& st) {
    st.editLoaded_ = true;
    st.saveTip_.clear();
    st.saveTipT_ = 0.0f;
    st.cardAutosaveT_ = -1.0f;      // 换了一条 → 丢掉上一条待落盘的颜色
    st.faces_.clearAll();
    st.texSrcName_.clear();

    if (st.editKind_ == 2) {
        // 3D 方块：开发引擎里从模组包读（注册表只扫内核）
        const std::string rel3d = devBaseModRel(st);
        content::Block3DEntry b3FromMod;
        const bool modHit3d = !rel3d.empty() &&
                              content::loadBlock3DFrom(rel3d, st.editId_, b3FromMod);
        const content::Block3DEntry* src = modHit3d ? &b3FromMod : content::findBlock3D(st.editId_);
        st.b3_ = src ? *src : content::makeDefaultBlock3D(
                     rel3d.empty() ? content::nextBlock3DId() : content::nextBlock3DIdIn(rel3d),
                     "新3D方块");
        st.editId_ = st.b3_.id;

        setEditText(st.itemEditName_, st.b3_.name);
        setEditText(st.itemEditId_, st.b3_.id);
        setEditText(st.itemEditDesc_, st.b3_.desc);
        st.itemEditIconColor_ = Color(st.b3_.color[0], st.b3_.color[1], st.b3_.color[2], st.b3_.color[3]);
        st.iconColorSaved_ = st.itemEditIconColor_;
        // 注意：「渲染」下拉是预览模式（默认/模拟），与 modelType 不是一回事，不能互相覆盖
        st.itemEditRenderMode_ = 0;
        st.itemEditRotX_ = st.b3_.handRot[0];
        st.itemEditRotY_ = st.b3_.handRot[1];
        st.itemEditRotZ_ = st.b3_.handRot[2];
        st.itemEditOffX_ = st.b3_.handOff[0];
        st.itemEditOffY_ = st.b3_.handOff[1];
        st.itemEditOffZ_ = st.b3_.handOff[2];
        st.itemEditScale_ = st.b3_.handScale;
        st.itemEditFov_ = st.b3_.handFov;
        st.itemEditThickness_ = st.b3_.handThickness;
        st.itemEditBumpMode_ = st.b3_.handBump;
        st.itemEditShadingMode_ = st.b3_.handShading;
        itemApplyModel(st, st.b3_.modelPath, st.b3_.srcPath, st.b3_.modelType, st.b3_.id);
        return;
    }

    if (st.editKind_ == 1) {
        // 开发引擎：条目住在模组包里，从包里的 lua 读（注册表只扫内核，读不到）
        const std::string rel = devBaseModRel(st);
        content::ItemEntry fromMod;
        const bool modHit = !rel.empty() && content::loadItemFrom(rel, st.editId_, fromMod);
        const content::ItemEntry* src = modHit ? &fromMod : content::findItem(st.editId_);
        st.itm_ = src ? *src : content::makeDefaultItem(
                      rel.empty() ? content::nextItemId(0) : content::nextItemIdIn(rel, 0),
                      "新道具");
        st.editId_ = st.itm_.id;

        setEditText(st.itemEditName_, st.itm_.name);
        setEditText(st.itemEditId_, st.itm_.id);
        setEditText(st.itemEditDesc_, st.itm_.desc);
        st.itemEditIconColor_ = Color(st.itm_.color[0], st.itm_.color[1], st.itm_.color[2], st.itm_.color[3]);
        st.iconColorSaved_ = st.itemEditIconColor_;
        st.itemEditTypeIdx_ = (st.itm_.type >= 1 && st.itm_.type <= 7) ? (st.itm_.type - 1) : 5;
        // 注意：「渲染」下拉是预览模式（默认/模拟），与 modelType 不是一回事
        st.itemEditRenderMode_ = 0;
        st.itemEditRotX_ = st.itm_.handRot[0];
        st.itemEditRotY_ = st.itm_.handRot[1];
        st.itemEditRotZ_ = st.itm_.handRot[2];
        st.itemEditOffX_ = st.itm_.handOff[0];
        st.itemEditOffY_ = st.itm_.handOff[1];
        st.itemEditOffZ_ = st.itm_.handOff[2];
        st.itemEditScale_ = st.itm_.handScale;
        st.itemEditFov_ = st.itm_.handFov;
        st.itemEditThickness_ = st.itm_.handThickness;
        st.itemEditBumpMode_ = st.itm_.handBump;
        st.itemEditShadingMode_ = st.itm_.handShading;
        // 模型：和方块/3D 方块走同一套解析（lua 里只有 --@modelType 时按磁盘上的
        // engine/models/items/<id>.glb、<id>_src.png 自动判，否则老道具全是立方体）
        itemApplyModel(st, st.itm_.modelPath, st.itm_.srcPath, st.itm_.modelType, st.itm_.id);
        return;
    }

    // 方块：开发引擎里条目住在模组包里（lua + 贴图都在包内），内核只在内核框架下读写
    const std::string relBlk = devBaseModRel(st);
    content::BlockEntry blkFromMod;
    const bool blkModHit = !relBlk.empty() && content::loadBlockFrom(relBlk, st.editId_, blkFromMod);
    const content::BlockEntry* src = blkModHit ? &blkFromMod : content::findBlock(st.editId_);
    st.blk_ = src ? *src : content::makeDefaultBlock(
                  relBlk.empty() ? content::nextBlockId() : content::nextBlockIdIn(relBlk),
                  "");   // 名字留空：用户经常不起名，显示时一律用 ID 顶替（不再塞「新方块」）
    st.editId_ = st.blk_.id;

    setEditText(st.devBaseEditNameEdit_, st.blk_.name);
    // 名字可空：空着就一律用 ID 显示（用户口径）。提示里写清楚，别让人以为漏填。
    st.devBaseEditNameEdit_.placeholder = u8"可空 — 空则用 ID";
    setEditText(st.devBaseEditIdEdit_, st.blk_.id);
    setEditText(st.devBaseEditDescEdit_, st.blk_.desc);
    st.devBaseEditBaseColor_ = Color(st.blk_.color[0], st.blk_.color[1], st.blk_.color[2], st.blk_.color[3]);
    st.baseColorSaved_ = st.devBaseEditBaseColor_;
    st.devBaseEditTransparency_ = (float)st.blk_.transparency / 100.0f;
    st.devBaseEditBlockType_ = blockTypeIdx(st.blk_.type);
    st.devBaseEditGlowMode_ = st.blk_.glowMode;
    st.devBaseEditGlowHandMode_ = st.blk_.glowHandMode;
    st.devBaseEditGlowThrough_ = (st.blk_.glowThrough != 0);
    st.devBaseEditGlowHandEmit_ = (st.blk_.glowHandEmit != 0);
    st.devBaseEditGlowRange_ = st.blk_.glowRange / 20.0f;                 // 显示 ×20
    st.devBaseEditGlowEnd_ = st.blk_.glowEnd;
    st.devBaseEditGlowCurve_ = (st.blk_.glowCurve - 0.5f) / 2.5f;          // 显示 0.5~3.0
    st.devBaseEditGlowFade_ = st.blk_.glowFade / 4.0f;                    // 显示 ×4
    st.devBaseEditCollisionMode_ = st.blk_.collision;
    st.devBaseEditSupportMode_ = st.blk_.support;
    st.devBaseEditCullMode_ = st.blk_.cullMode;
    st.devBaseEditSolidSpeed_ = (st.blk_.solidSpeed - 0.1f) / 9.9f;       // 显示 0.1~10
    st.devBaseEditSolidInertia_ = st.blk_.solidInertia / 10.0f;           // 显示 0~10
    st.devBaseEditReplaceable_ = (st.blk_.replaceable != 0);
    st.devBaseEditLimitPlacementFace_ = (st.blk_.limitPlacementFace != 0);
    st.devBaseEditLiquidUpSpeed_ = (st.blk_.liquidUp - 0.1f) / 9.9f;
    st.devBaseEditLiquidFlowSpeed_ = (st.blk_.liquidFlow - 0.1f) / 9.9f;
    st.devBaseEditLiquidSinkSpeed_ = (st.blk_.liquidSink - 0.1f) / 9.9f;
    // 流动距离与流动速度的滑条范围必须和引擎一致，否则滑条拉到一半就全顶格：
    // 距离 1~128 格（液位 0..127），速度 0.1~10.0 秒/格
    st.devBaseEditLiquidFlowDist_ = std::clamp(((float)st.blk_.liquidFlowDist - 1.0f) / 127.0f, 0.0f, 1.0f);
    st.devBaseEditLiquidFlowTime_ = std::clamp((st.blk_.liquidFlowTime - 0.1f) / 9.9f, 0.0f, 1.0f);
    st.devBaseEditLiquidPush_ = std::clamp(st.blk_.liquidPush / 3.0f, 0.0f, 1.0f);   // 显示 0~3

    // 六面贴图：从当前作用域的 textures/blocks 读回（61 同一套 <id>_<res>_<ref>.png + <id>.texmeta）
    // texmeta 缺失时回落到 lua 里的 --@tex 六条路径
    // 编辑页只认当前作用域（false = 不吃「启用模组」的叠加层）：
    // 否则在内核框架里会看到包里的图、一保存就把包贴图写进内核目录。
    content::setTexScope(relBlk);
    st.faces_ = content::loadFaces(st.blk_.id, false);
    if (st.faces_.countValid() == 0)
        st.faces_ = content::loadFacesFromPaths(st.blk_.tex);
    content::setTexScope(std::string());
    st.facesId_ = st.blk_.id;
    st.facesVer_++;
    st.previewTexKey_ = -1;                       // 强制重建预览纹理
    memcpy(st.faceRot_, st.blk_.faceRot, sizeof(int) * 6);   // 面 UV 旋转档位（0~7）
}

// 把控件状态写回注册表（只覆盖 UI 暴露的字段，其余保留在 blk_/itm_ 里）
bool saveCardFromState(State& st) {
    if (st.editKind_ == 2) {
        content::Block3DEntry& b3 = st.b3_;
        const std::string oldId = b3.id;
        if (!st.itemEditId_.buf.empty()) b3.id = st.itemEditId_.buf;
        b3.name = st.itemEditName_.buf;
        b3.desc = st.itemEditDesc_.buf;
        b3.color[0] = st.itemEditIconColor_.r;
        b3.color[1] = st.itemEditIconColor_.g;
        b3.color[2] = st.itemEditIconColor_.b;
        b3.color[3] = st.itemEditIconColor_.a;
        b3.modelType = st.itemModelKind_;   // 0 无 / 1 glb / 2 图片转体素
        b3.handRot[0] = st.itemEditRotX_;
        b3.handRot[1] = st.itemEditRotY_;
        b3.handRot[2] = st.itemEditRotZ_;
        b3.handOff[0] = st.itemEditOffX_;
        b3.handOff[1] = st.itemEditOffY_;
        b3.handOff[2] = st.itemEditOffZ_;
        b3.handScale = st.itemEditScale_;
        b3.handFov = st.itemEditFov_;
        b3.handThickness = st.itemEditThickness_;
        b3.handBump = st.itemEditBumpMode_;
        b3.handShading = st.itemEditShadingMode_;
        b3.modelPath = (st.itemModelKind_ == 1) ? st.itemModelGlbRel_ : std::string();
        b3.srcPath = (st.itemModelKind_ == 2) ? st.itemModelSrcRel_ : std::string();

        // 写进模组包（开发引擎）或内核（内核框架）：作用域由 devBaseModRel 单点决定
        const std::string sc3d = devBaseModRel(st);
        content::setWriteScope(sc3d);
        const bool ok3d = content::saveBlock3D(b3);
        if (ok3d && !oldId.empty() && oldId != b3.id) content::removeBlock3D(oldId);
        content::setWriteScope(std::string());
        if (!ok3d) return false;
        st.editId_ = b3.id;
        return true;
    }

    if (st.editKind_ == 1) {
        content::ItemEntry& it = st.itm_;
        const std::string oldId = it.id;
        if (!st.itemEditId_.buf.empty()) it.id = st.itemEditId_.buf;
        it.name = st.itemEditName_.buf;
        it.desc = st.itemEditDesc_.buf;
        it.color[0] = st.itemEditIconColor_.r;
        it.color[1] = st.itemEditIconColor_.g;
        it.color[2] = st.itemEditIconColor_.b;
        it.color[3] = st.itemEditIconColor_.a;
        it.type = st.itemEditTypeIdx_ + 1;
        it.modelType = st.itemModelKind_;   // 0 无 / 1 glb / 2 图片转体素
        it.handRot[0] = st.itemEditRotX_;
        it.handRot[1] = st.itemEditRotY_;
        it.handRot[2] = st.itemEditRotZ_;
        it.handOff[0] = st.itemEditOffX_;
        it.handOff[1] = st.itemEditOffY_;
        it.handOff[2] = st.itemEditOffZ_;
        it.handScale = st.itemEditScale_;
        it.handFov = st.itemEditFov_;
        it.handThickness = st.itemEditThickness_;
        it.handBump = st.itemEditBumpMode_;
        it.handShading = st.itemEditShadingMode_;
        it.modelPath = (st.itemModelKind_ == 1) ? st.itemModelGlbRel_ : std::string();
        it.srcPath = (st.itemModelKind_ == 2) ? st.itemModelSrcRel_ : std::string();

        // 保存落在哪：开发引擎 = 模组包；内核 = engine/items（老行为）。
        // 作用域在这里设一次、存完立即复位，避免之后别处的保存误写进模组包。
        const std::string modRel = devBaseModRel(st);
        content::setWriteScope(modRel);
        const bool saved = content::saveItem(it);
        content::setWriteScope(std::string());
        if (!saved) return false;
        if (!modRel.empty()) {
            // 改了 id：旧文件在模组包里，跟着删掉，别留下孤儿条目
            if (!oldId.empty() && oldId != it.id)
                plat::createFileSystem()->removePath(
                    assetPath((modRel + "/items/" + oldId + ".lua").c_str()));
            st.editId_ = it.id;
            return true;
        }
        if (!oldId.empty() && oldId != it.id) content::removeItem(oldId);
        st.editId_ = it.id;
        return true;
    }

    content::BlockEntry& b = st.blk_;
    const std::string oldId = b.id;
    if (!st.devBaseEditIdEdit_.buf.empty()) b.id = st.devBaseEditIdEdit_.buf;
    b.name = st.devBaseEditNameEdit_.buf;
    b.desc = st.devBaseEditDescEdit_.buf;
    b.type = kBlockTypeNames[(st.devBaseEditBlockType_ >= 0 && st.devBaseEditBlockType_ < 7)
                                 ? st.devBaseEditBlockType_ : 5];
    b.color[0] = st.devBaseEditBaseColor_.r;
    b.color[1] = st.devBaseEditBaseColor_.g;
    b.color[2] = st.devBaseEditBaseColor_.b;
    b.color[3] = st.devBaseEditBaseColor_.a;
    b.transparency = (int)(st.devBaseEditTransparency_ * 100.0f + 0.5f);
    b.glowMode = st.devBaseEditGlowMode_;
    b.glowHandMode = st.devBaseEditGlowHandMode_;
    b.glowThrough = st.devBaseEditGlowThrough_ ? 1 : 0;
    b.glowHandEmit = st.devBaseEditGlowHandEmit_ ? 1 : 0;
    b.glowRange = st.devBaseEditGlowRange_ * 20.0f;
    b.glowEnd = st.devBaseEditGlowEnd_;
    b.glowCurve = 0.5f + st.devBaseEditGlowCurve_ * 2.5f;
    b.glowFade = st.devBaseEditGlowFade_ * 4.0f;
    b.collision = st.devBaseEditCollisionMode_;
    b.support = st.devBaseEditSupportMode_;
    b.cullMode = st.devBaseEditCullMode_;
    b.solidSpeed = 0.1f + st.devBaseEditSolidSpeed_ * 9.9f;
    b.solidInertia = st.devBaseEditSolidInertia_ * 10.0f;
    b.replaceable = st.devBaseEditReplaceable_ ? 1 : 0;
    b.limitPlacementFace = st.devBaseEditLimitPlacementFace_ ? 1 : 0;
    b.liquidUp = 0.1f + st.devBaseEditLiquidUpSpeed_ * 9.9f;
    b.liquidFlow = 0.1f + st.devBaseEditLiquidFlowSpeed_ * 9.9f;
    b.liquidSink = 0.1f + st.devBaseEditLiquidSinkSpeed_ * 9.9f;
    b.liquidFlowDist = (int)(1.0f + st.devBaseEditLiquidFlowDist_ * 127.0f + 0.5f);  // 1~128 格
    b.liquidFlowTime = 0.1f + st.devBaseEditLiquidFlowTime_ * 9.9f;                   // 0.1~10.0 秒/格
    b.liquidPush = st.devBaseEditLiquidPush_ * 3.0f;   // 0~3 格/秒（并进移动目标速度，不是每帧加速度）

    // 六面贴图先落盘（<id>_<res>_<ref>.png + <id>.texmeta），再把路径写进 --@tex
    // 作用域 = devBaseModRel：开发引擎写包内 textures/blocks，内核框架写 engine/textures/blocks
    const std::string scBlk = devBaseModRel(st);
    content::setWriteScope(scBlk);
    content::setTexScope(scBlk);
    // 六面贴图在「保存」这一下才落盘；面全删光了就把旧目录整个清掉（不留历史贴图）
    if (st.faces_.countValid() > 0) content::saveFaces(b.id, st.faces_);
    else                            content::removeFacesFiles(b.id);
    // --@tex 一律按「现在的六面」重写：没有面的那一格必须清空。
    // （以前整段挂在 countValid()>0 里，六面全空时会把 lua 里上一版的老路径原样留着，
    //   读盘再按 --@tex 兜底就去找那些早就不存在的 png。）
    for (int i = 0; i < 6; i++) {
        if (st.faces_.f[i].valid()) {
            int ref = content::refFaceOf(st.faces_, i);
            b.tex[i] = content::facePngRel(b.id, st.faces_.f[i].res, ref < 0 ? i : ref);
        } else {
            b.tex[i].clear();
        }
    }
    // 面 UV 旋转档位（0~7 每档 45°）
    for (int i = 0; i < 6; i++) b.faceRot[i] = st.faceRot_[i];

    // 伪 3D 图标：61 保存时无条件重生成（<scope>/icons/blocks/<id>.png），列表卡片吃这张
    {
        const std::string iconRel = writeIsoIconPng(b.id, st);
        if (!iconRel.empty()) b.icon = iconRel;
    }

    const bool okBlk = content::saveBlock(b);
    if (okBlk && !oldId.empty() && oldId != b.id) {
        content::removeBlock(oldId);
        content::removeFacesFiles(oldId);          // 贴图跟着 id 走：旧文件删掉，上面已按新 id 重写
    }
    content::setTexScope(std::string());
    content::setWriteScope(std::string());
    if (!okBlk) return false;
    g_images.releaseAll();                          // 贴图文件可能被覆盖 → 清图片缓存
    st.facesId_ = b.id;
    st.editId_ = b.id;
    return true;
}

}  // namespace moded

}  // namespace ui

