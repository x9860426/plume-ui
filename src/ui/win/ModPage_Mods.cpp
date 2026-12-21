// ModPage_Mods.cpp：磁盘上的模组清单（重扫 / 回收站 / 多选 / 切换工作区）。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {


// ---- 【模组】页：磁盘上全部模组（重扫 + 目录级操作 + 选择 + 几何）----
// 与上面「信息面板」那组分开：那组只认当前工作区（baseWS），页面要一次管所有人，
// 所以这里每个入口都带「目录名」，避免两套语义混在一处。
//
// 重扫：进页 / 每次操作完调一次，不每帧扫盘；同一份结果同时刷新 wsMods 下拉数据源，
// 并把 baseWS 按「目录名」重新对齐（目录顺序一变，旧下标就会指到别人身上）。
void modsRescan(State& st) {
    const std::string keep = wsModRel(st, st.baseWS);   // 当前编辑的模组目录（相对路径）

    st.modRows.clear();
    st.wsMods = wsModNames();

    int ws = 0;
    if (!keep.empty()) {
        for (size_t i = 0; i < st.wsMods.size(); i++)
            if ("userdata/mods/" + st.wsMods[i] == keep) { ws = (int)i + 1; break; }
    }
    if (ws != st.baseWS) {          // 换人 / 原来那个没了：相关缓存一律作废
        st.baseWS = ws;
        st.baseModPage = false;
        st.wsDropOpen = false;
        st.modMetaWs = -1;
        st.modOnWs = -1;
        st.modCntWs = -1;
        st.modCacheWs = -1;
    }

    for (const std::string& dir : st.wsMods) {
        ModRow r;
        r.dir = dir;
        const ModMeta m = modMetaOfDir(dir);
        r.name = m.name;
        r.version = m.version;
        r.type = m.type;
        r.desc = m.desc;
        r.cover = m.cover;
        r.on = modEnabledOfDir(dir);
        const std::string rel = modsDirRel(dir);
        for (int tab = 0; tab <= 2; tab++) {
            std::vector<std::string> ids;
            listLuaIds(rel + "/" + modSubDir(tab), ids);
            for (const std::string& id : ids) {
                const bool inKern = (tab == 0) ? (content::findBlock(id) != nullptr)
                                  : (tab == 1) ? (content::findItem(id) != nullptr)
                                               : (content::findBlock3D(id) != nullptr);
                if (inKern) r.coverN++;
                else        r.selfN++;
            }
        }
        st.modRows.push_back(r);
    }

    // 选择里已经消失的目录一并剔掉（删完还留着 = 计数与操作对象对不上）
    std::vector<std::string> keepSel;
    for (const std::string& d : st.modSel) {
        for (const ModRow& r : st.modRows)
            if (r.dir == d) { keepSel.push_back(d); break; }
    }
    st.modSel.swap(keepSel);
    if (st.modSel.empty()) st.modMulti = false;
}

// 删除 = 移到 userdata/mods/_trash/<目录>（用户口径 2026-12-09：先回收，不真删）。
// 重名就加 -2/-3 后缀，别覆盖上一次回收的同名目录。
bool modMoveToTrash(const std::string& dir, std::string& err) {
    err.clear();
    if (dir.empty() || dir[0] == '_' || dir[0] == '.') { err = u8"这个目录不能删"; return false; }
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) { err = u8"文件系统不可用"; return false; }
    const std::string src = assetPath(modsDirRel(dir).c_str());
    if (!fs->exists(src)) { err = u8"目录不存在"; return false; }

    const std::string trashRel = "userdata/mods/_trash";
    if (!fs->ensureDir(assetPath(trashRel.c_str()))) { err = u8"建不了回收目录"; return false; }
    std::string dstRel = trashRel + "/" + dir;
    for (int n = 2; n < 1000 && fs->exists(assetPath(dstRel.c_str())); n++)
        dstRel = trashRel + "/" + dir + "-" + std::to_string(n);

    if (!fs->renamePath(src, assetPath(dstRel.c_str()))) { err = u8"移动失败（目录被占用？）"; return false; }
    modSetEnabledDir(dir, false);   // 名单里也摘掉：否则加载器会去原路径找一个已经挪走的目录
    return true;
}

int modMoveManyToTrash(const std::vector<std::string>& dirs) {
    int ok = 0;
    for (const std::string& d : dirs) {
        std::string err;
        if (modMoveToTrash(d, err)) ok++;
    }
    return ok;
}

// 选择：单选 = 只留一个；多选 = 增删。两档共用一份 modSel，渲染只读它。
bool modSelHas(const State& st, const std::string& dir) {
    return std::find(st.modSel.begin(), st.modSel.end(), dir) != st.modSel.end();
}

void modSelToggle(State& st, const std::string& dir) {
    if (dir.empty()) return;
    auto it = std::find(st.modSel.begin(), st.modSel.end(), dir);
    if (it != st.modSel.end()) st.modSel.erase(it);
    else                       st.modSel.push_back(dir);
}

void modSelOnly(State& st, const std::string& dir) {
    st.modSel.clear();
    if (!dir.empty()) st.modSel.push_back(dir);
}

void modSelClear(State& st) {
    st.modSel.clear();
    st.modMulti = false;
}

int modSelCount(const State& st) { return (int)st.modSel.size(); }

std::vector<std::string> modSelDirs(const State& st) { return st.modSel; }   // 拷贝：删除过程会改 st.modSel

// 设为工作区：等价于工作区下拉里选它（同一套副作用，免得两条路走出两种状态）
bool modSetWorkspace(State& st, const std::string& dir) {
    if (dir.empty()) return false;
    st.wsMods = wsModNames();               // 以磁盘为准重新对一遍名次
    int k = -1;
    for (size_t i = 0; i < st.wsMods.size(); i++)
        if (st.wsMods[i] == dir) { k = (int)i; break; }
    if (k < 0) return false;                // 目录不在了（被外部删掉）
    const int ws = k + 1;
    if (st.baseWS == ws) return true;
    st.baseWS      = ws;
    st.baseGroup   = 0;                     // 换工作区一律回「模组新建」组
    st.baseModPage = false;
    if (st.baseTab > 2) st.baseTab = 0;      // 开发引擎只有 3 个内容类目
    st.modCacheWs  = -1;                     // 模组 id 缓存失效，下一帧重扫
    baseSelClear(st);
    st.tip  = std::string(u8"已切到「开发引擎：") + st.wsMods[(size_t)k] + u8"」";
    return true;
}

// 网格几何：标题行之下铺满，卡片宽按「一行塞满」均分（与道具页同一套算法，不自算裁剪）
ModGrid modGrid(const Rect& area) {
    const float s = g_uiCtx.scale;
    ModGrid g;
    const float pad    = 14.0f * s;
    const float titleH = 30.0f * s;
    g.gap = 10.0f * s;
    const float top  = area.pos.y + 12.0f * s + titleH + 10.0f * s;
    const float left = area.pos.x + pad;
    const float w    = std::max(0.0f, area.size.x - 2.0f * pad);
    const float bottom = area.pos.y + area.size.y - 12.0f * s;
    g.box = Rect(Vec2(left, top), Vec2(w, std::max(0.0f, bottom - top)));

    int perRow = (int)((w + g.gap) / (200.0f * s + g.gap));   // 目标卡宽 200（逻辑像素）
    if (perRow < 1) perRow = 1;
    float cardW = (w - (float)(perRow - 1) * g.gap) / (float)perRow;
    // 太宽就往多一列摊（宽屏上别出现一张 600 宽的怪卡）
    if (cardW > 260.0f * s) {
        perRow++;
        cardW = (w - (float)(perRow - 1) * g.gap) / (float)perRow;
    }
    g.perRow = perRow;
    g.cardW  = cardW;
    g.coverH = (cardW - 2.0f * kModPad * s) * 9.0f / 16.0f;   // 卡内 16:9 封面（左右各让 kModPad）
    g.cardH  = g.coverH + kModTextH * s;                     // 底板包住：封面 + 名称 + 简介 + 两枚按钮
    g.stepY  = g.cardH + g.gap;
    return g;
}

Rect modCardRect(const ModGrid& g, int i) {
    if (i < 0) return Rect{};
    const int col = i % g.perRow, row = i / g.perRow;
    return Rect(Vec2(g.box.pos.x + (float)col * (g.cardW + g.gap),
                     g.box.pos.y + (float)row * g.stepY),
                Vec2(g.cardW, g.cardH));
}

} // namespace modpage
} // namespace ui

