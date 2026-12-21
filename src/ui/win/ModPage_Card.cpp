// ModPage_Card.cpp：模组卡片（分区命中 / 16:9 预览 / 封面 / 新建 / 分组切换）与道具页表。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// ---------------- 卡内分区（渲染 / 命中同源） ----------------
// 一张卡 = 一块圆角底板（modCardRect）把全部元素包在里面，内部自上而下：
//   封面 16:9（左右上各让 kModPad）→ 名称行 18 → 简介行 14 → 卡底两枚按钮 24（左右下各让 kModPad）
// 封面里除多选勾选框与「⋯」外不压东西；文字与按钮都在底板上，不在页面底色上悬空。
Rect modCardCoverRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float pad = kModPad * s;
    const float w = std::max(1.0f, card.size.x - pad * 2.0f);
    return Rect(Vec2(card.pos.x + pad, card.pos.y + pad), Vec2(w, w * 9.0f / 16.0f));
}

Rect modCardMoreRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const Rect cv = modCardCoverRect(card);
    return Rect(Vec2(cv.pos.x + cv.size.x - 26.0f * s, cv.pos.y + 2.0f * s),
                Vec2(24.0f * s, 20.0f * s));
}

Rect modCardToggleRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float pad = kModPad * s;
    const float w = std::max(1.0f, (card.size.x - pad * 2.0f - 6.0f * s) * 0.5f);
    return Rect(Vec2(card.pos.x + pad, card.pos.y + card.size.y - pad - 24.0f * s),
                Vec2(w, 24.0f * s));
}

Rect modCardWsRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float pad = kModPad * s;
    const float w = std::max(1.0f, (card.size.x - pad * 2.0f - 6.0f * s) * 0.5f);
    return Rect(Vec2(card.pos.x + card.size.x - pad - w,
                     card.pos.y + card.size.y - pad - 24.0f * s),
                Vec2(w, 24.0f * s));
}

// 工具条：非多选只有「多选」；多选 = 全选 / 启用 / 停用 / 删除(N) / 完成（右对齐）
// 新建不在这里 —— 它和另外两页一样是网格里的第一张卡。
int modBarCount(const State& st) { return st.modMulti ? 5 : 1; }

Rect modBarBtnRect(const Rect& area, const State& st, int i) {
    const float s = g_uiCtx.scale;
    const float w = 76.0f * s, h = 28.0f * s, gap = 8.0f * s;
    const int n = modBarCount(st);
    const float pad = 14.0f * s;
    const float total = (float)n * w + (float)(n - 1) * gap;
    const float x0 = area.pos.x + area.size.x - pad - total;
    const float y  = area.pos.y + 12.0f * s + (30.0f - 28.0f) * 0.5f * s;
    return Rect(Vec2(x0 + (float)i * (w + gap), y), Vec2(w, h));
}

// 命中：屏幕点 → 卡片下标 + 部位（0 卡片 1 勾选框 2 更多钮）。返回 -1 = 没点到卡。
int modCardHit(const State& st, const Vec2& m, int& part) {
    part = 0;
    for (size_t i = 0; i < st.modCardRects.size(); i++) {
        if (!st.modCardRects[i].contains(m)) continue;
        if (st.modMulti && itemCardChkRect(st.modCardRects[i]).contains(m)) part = 1;
        else if (i > 0 && modCardMoreRect(st.modCardRects[i]).contains(m))   part = 2;
        else if (!st.modMulti && i > 0 && modCardToggleRect(st.modCardRects[i]).contains(m))
            part = 3;   // 启用 / 停用
        else if (!st.modMulti && i > 0 && modCardWsRect(st.modCardRects[i]).contains(m))
            part = 4;   // 设为工作区
        return (int)i;
    }
    return -1;
}

// ---- 16:9 预览图（暂时测试版）----
// 槽位在模组设置卡右侧：宽按卡的 38%（120~200），高按 16:9；卡太矮就按高度反算，窄到 60 就不画。
Rect modCoverRect(const Rect& cont) {
    const float s = g_uiCtx.scale;
    const Rect p = modInfoRect(cont);
    if (p.size.y < 1.0f) return Rect{};
    float w = std::min(std::max(p.size.x * 0.38f, 120.0f * s), 200.0f * s);
    float h = w * 9.0f / 16.0f;
    const float maxH = p.size.y - 20.0f * s;
    if (h > maxH) { h = maxH; w = h * 16.0f / 9.0f; }
    if (w < 60.0f * s || h < 34.0f * s) return Rect{};
    return Rect(Vec2(p.pos.x + p.size.x - 10.0f * s - w, p.pos.y + 10.0f * s), Vec2(w, h));
}

const std::string& modCoverRel(State& st) {
    modMeta(st);                     // 顺带把 modCoverPath 算出来（缓存失效时才真读盘）
    return st.modCoverPath;
}

// 换预览图：把选中的图复制进模组目录，再把文件名写进 mod.lua 的 cover。
// 文件名必须带序号 —— ImageSystem 按「路径」缓存纹理，同名覆盖会一直显示旧图。
bool modCoverSet(const std::string& dir, const std::string& srcPath, std::string& err) {
    err.clear();
    if (dir.empty())    { err = u8"没有选中模组"; return false; }
    if (srcPath.empty()) { err = u8"没有选图";    return false; }
    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) { err = u8"文件系统不可用"; return false; }
    const std::string rel = modsDirRel(dir);

    // 后缀沿用源文件（png / jpg 都行，解码不看后缀只看内容）
    std::string ext = ".png";
    const size_t dot = srcPath.find_last_of('.');
    if (dot != std::string::npos && srcPath.size() - dot <= 5) ext = srcPath.substr(dot);

    std::string name;
    for (int n = 1; n < 1000; n++) {
        name = "cover_" + std::to_string(n) + ext;
        if (!fs->exists(assetPath((rel + "/" + name).c_str()))) break;
    }
    if (!fs->copyPath(srcPath, assetPath((rel + "/" + name).c_str()))) {
        err = u8"复制图片失败（文件被占用？）";
        return false;
    }
    return modMetaSetDir(dir, "cover", name, err);
}

// ---- 新建模组 ----
// 名称 → 目录名：只留 ASCII 小写字母/数字/-/_，中文等非 ASCII 一律丢掉（路径口子只收 ASCII），
// 全被丢光就退回 mod；撞名加 _2/_3（加载器按目录名认模组，必须唯一）。
std::string modSuggestDir(const std::string& name) {
    std::string out;
    for (unsigned char ch : name) {
        if (ch >= 'A' && ch <= 'Z')      out += (char)(ch - 'A' + 'a');
        else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out += (char)ch;
        else if (ch == '-' || ch == '_' || ch == ' ') out += '_';
    }
    while (!out.empty() && out.front() == '_') out.erase(out.begin());
    while (!out.empty() && out.back()  == '_') out.pop_back();
    if (out.empty()) out = "mod";
    if (out.size() > 32) out.resize(32);

    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) return out;
    if (!fs->exists(assetPath(("userdata/mods/" + out).c_str()))) return out;
    for (int n = 2; n < 1000; n++) {
        const std::string alt = out + "_" + std::to_string(n);
        if (!fs->exists(assetPath(("userdata/mods/" + alt).c_str()))) return alt;
    }
    return out;
}

// 建模组：目录 + 四个子目录 + mod.lua（可选预览图）+ 进启用名单。
// 只写模组自己的文件，内核目录一个都不碰。
std::string modCreate(const std::string& name, const std::string& dir,
                      const std::string& type, const std::string& version,
                      const std::string& desc, const std::string& coverSrc,
                      std::string& err) {
    err.clear();
    const std::string nm = trimSp(name);
    if (nm.empty()) { err = u8"名称不能为空"; return std::string(); }
    std::string d = trimSp(dir);
    if (d.empty()) d = modSuggestDir(nm);

    plat::IFileSystem* fs = plat::createFileSystem();
    if (!fs) { err = u8"文件系统不可用"; return std::string(); }
    const std::string rel = "userdata/mods/" + d;
    if (fs->exists(assetPath(rel.c_str()))) { err = u8"同名目录已存在"; return std::string(); }
    if (!fs->ensureDir(assetPath(rel.c_str()))) { err = u8"建不了目录"; return std::string(); }
    for (const char* sub : { "blocks", "items", "3d", "pages" })
        fs->ensureDir(assetPath((rel + "/" + sub).c_str()));

    // 单行字段统一转义（与 modMetaSet 同一口径）
    auto esc = [](const std::string& in) {
        std::string v;
        for (char ch : in) {
            if (ch == '\n' || ch == '\r') v += ' ';
            else if (ch == '"' || ch == '\\') { v += '\\'; v += ch; }
            else v += ch;
        }
        return trimSp(v);
    };

    std::string lua;
    lua += "id = \""      + esc(d)  + "\"\n";
    lua += "name = \""    + esc(nm) + "\"\n";
    lua += "version = \"" + esc(version.empty() ? std::string("0.1") : version) + "\"\n";
    if (!type.empty()) lua += "type = \"" + esc(type) + "\"\n";   // 模组是统称：默认不写类型
    const std::string dc = esc(desc);
    if (!dc.empty()) lua += "desc = \"" + dc + "\"\n";

    if (!coverSrc.empty()) {
        std::string ext = ".png";
        const size_t dot = coverSrc.find_last_of('.');
        if (dot != std::string::npos && coverSrc.size() - dot <= 5) ext = coverSrc.substr(dot);
        const std::string cname = "cover_1" + ext;
        if (fs->copyPath(coverSrc, assetPath((rel + "/" + cname).c_str())))
            lua += "cover = \"" + cname + "\"\n";
    }

    if (!writeFileUtf8(assetPath((rel + "/mod.lua").c_str()).c_str(), lua)) {
        err = u8"mod.lua 写入失败";
        return std::string();
    }
    modSetEnabledDir(d, true);       // 新建即可用：进启用名单
    return d;
}

// 按钮文案：内核框架 / 编辑模组（具体模组名太长，放到下拉项与右侧标题里，按钮不撑破左栏）
// 前缀三角用 ▼（U+25BC，字体里有）；▾(U+25BE) 字体没有，会变豆腐块
std::string wsLabel(const State& st) {
    return (st.baseWS <= 0) ? std::string(u8"内核框架") : std::string(u8"开发引擎");
}

// 当前工作区全称（右侧标题用：「标准方块 · 编辑模组：xxx」）
std::string wsFullName(const State& st) {
    if (st.baseWS <= 0) return std::string(u8"内核框架");
    const int k = st.baseWS - 1;
    if (k >= 0 && k < (int)st.wsMods.size())
        return std::string(u8"开发引擎：") + st.wsMods[(size_t)k];
    return std::string(u8"开发引擎");
}

// 下拉按钮（用户 2026-12-09 口径：「修改位置的是下拉按钮，移到右上角」）：
//   落在内容区标题行的右端，与标题同一行垂直居中；右边贴 14 内边。
//   左栏上方从此不再占一块，类型标签从栏顶直接排（见 itemTabRect）。
Rect itemWSDropRect(const Rect& a) {
    const float s = g_uiCtx.scale;
    const Rect cont = itemContRect(a);
    const float w = kItemWSBtnW * s;
    const float h = kItemWSRowH * s;
    return Rect(Vec2(cont.pos.x + cont.size.x - 14.0f * s - w,
                     cont.pos.y + 11.0f * s + (26.0f - kItemWSRowH) * 0.5f * s),
                Vec2(std::max(0.0f, w), h));
}

// 下拉列表：贴在按钮下方，右端与按钮对齐、向左伸（比按钮宽，长模组名不挤）
Rect itemWSListRect(const Rect& a, int n) {
    const float s = g_uiCtx.scale;
    const Rect b = itemWSDropRect(a);
    const float w = std::max(b.size.x, kItemWSListW * s);
    return Rect(Vec2(b.pos.x + b.size.x - w,
                     b.pos.y + b.size.y + kItemWSListGap * s),
                Vec2(w, (float)n * kItemWSItemH * s));
}

Rect itemWSItemRect(const Rect& a, int i) {
    const float s = g_uiCtx.scale;
    const Rect l = itemWSListRect(a, i + 1);
    return Rect(Vec2(l.pos.x, l.pos.y + (float)i * kItemWSItemH * s),
                Vec2(l.size.x, kItemWSItemH * s));
}

// ---- 模组页右上角分组切换：「模组新建」/「内核修改」----
// 位置：内容区标题行右端，但要让出最右一枚「工作区下拉」——排在它左边，
// 从右往左 = [▼ 工作区] [模组新建][内核修改]，与下拉间距 12。
// 只在 baseWS>0 时出现；内核框架页不画、不命中。
Rect itemGroupRowRect(const Rect& a) {
    const float s = g_uiCtx.scale;
    const Rect cont = itemContRect(a);
    const float titleH = 26.0f * s;
    const float w = (kItemGroupW * 2.0f + kItemGroupGap) * s;
    const float h = kItemGroupH * s;
    const float right = cont.pos.x + cont.size.x - 14.0f * s
                        - kItemWSBtnW * s - 12.0f * s;      // 让出右上角下拉按钮
    return Rect(Vec2(right - w, cont.pos.y + 12.0f * s + (titleH - h) * 0.5f),
                Vec2(std::max(0.0f, w), h));
}

// 两枚按钮等分整行（0 = 模组新建 在左，1 = 内核修改 在右）
Rect itemGroupBtnRect(const Rect& a, int i) {
    const float s = g_uiCtx.scale;
    const Rect row = itemGroupRowRect(a);
    const float gap = kItemGroupGap * s;
    const float w = std::max(0.0f, (row.size.x - gap) * 0.5f);
    return Rect(Vec2(row.pos.x + (float)i * (w + gap), row.pos.y), Vec2(w, row.size.y));
}

// 内容卡片右上角「⋯」更多钮：与【页面】卡片同一落点（右上 5 内边、22×22），
// 点它弹菜单（复制一份 / 复制 ID / 删除），点卡体才是进编辑页。
Rect itemCardMoreRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float d = 22.0f * s;
    return Rect(Vec2(card.pos.x + card.size.x - 5.0f * s - d, card.pos.y + 5.0f * s),
                Vec2(d, d));
}

// 内容卡片左上角勾选框：与【页面】卡片同一落点（5 内边、18×18），只在多选模式画
Rect itemCardChkRect(const Rect& card) {
    const float s = g_uiCtx.scale;
    const float d = 18.0f * s;
    return Rect(Vec2(card.pos.x + 5.0f * s, card.pos.y + 5.0f * s), Vec2(d, d));
}

// ---- 道具/3D方块多选（按内容 id 记；切标签 / 切工作区清空）----
bool baseSelHas(const State& st, const std::string& id) {
    return std::find(st.baseSel.begin(), st.baseSel.end(), id) != st.baseSel.end();
}

void baseSelToggle(State& st, const std::string& id) {
    if (id.empty()) return;
    auto it = std::find(st.baseSel.begin(), st.baseSel.end(), id);
    if (it == st.baseSel.end()) st.baseSel.push_back(id);
    else                        st.baseSel.erase(it);
}

void baseSelClear(State& st) {
    st.baseSel.clear();
    st.baseMulti = false;
}

int baseSelCount(const State& st) { return (int)st.baseSel.size(); }

std::vector<std::string> baseSelIds(const State& st) { return st.baseSel; }

// 道具页工具条：内核框架前三类，外加「开发引擎 → 模组新建」组。
// 模组新建组的条目是本模组目录里的 lua，删除只删那个文件；
// 「内核修改」组是内核条目 + 覆盖副本，语义上不属于这个模组，一律不给多选。
bool baseBarVisible(const State& st) {
    if (st.baseTab > 2) return false;
    if (st.baseModPage) return false;          // 模组设置页没有条目，也就没有多选
    if (st.baseWS <= 0) return true;
    return st.baseGroup == 0;
}

// 工具条已固定到左栏左下角（wiPageBarBox），标题行不再被占宽，这个预留量恒为 0；
// 保留函数是为了让「标题可用宽」那处调用点不改形状，将来若再挪回标题行只改这里。
float itemBarReservePx(const State&) { return 0.0f; }

WIPageBar itemBaseBarBox(const Rect& area, const State& st) {
    return wiPageBarBox(itemSideRect(area), baseSelCount(st), st.baseMulti);
}
// ---- 【道具】那一整块（复制「底层修改」页：左 4 标签 + 右卡片网格）----
Rect itemArea(const WindowInstance& win) {
    const float s = g_uiCtx.scale;
    const float left = win.x + bandWidth() + kBoxInsetX * s;
    return Rect(Vec2(left, win.y + kBoxInsetY * s),
                Vec2(std::max(0.0f, win.x + win.w - kBoxInsetX * s - left),
                     win.h - 2.0f * kBoxInsetY * s));
}

Rect itemSideRect(const Rect& a) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(a.pos.x + kItemPad * s, a.pos.y + kItemPad * s),
                Vec2(kItemSideW * s, std::max(0.0f, a.size.y - 2.0f * kItemPad * s)));
}

Rect itemTabRect(const Rect& a, int i) {
    const float s = g_uiCtx.scale;
    const Rect side = itemSideRect(a);
    // 工作区下拉已挪到右上角（2026-12-09），左栏不再给它让位：标签从栏顶直接排
    const float top = side.pos.y + 6.0f * s;
    return Rect(Vec2(side.pos.x + 6.0f * s, top + (float)i * (kItemTabH + kItemTabGap) * s),
                Vec2(std::max(0.0f, side.size.x - 12.0f * s), kItemTabH * s));
}

// ---- 页签表（单源）----
// 内核框架 = 61 原样 5 个内容类目；开发引擎 = 自己的 4 个（第 0 个是「模组」设置页）。
// 用户 2026-12-09：「单独编辑模组，不要把 UI 写到标准方块/道具/3D方块/特色方块/生物 那里，
// 3 个增加到 4 个」。所以开发引擎不再借用内核页签表，避免模组自己的东西混进内容类目。
int baseTabCount(const State& st) {
    return (st.baseWS > 0) ? kModTabs : kItemTabs;
}

int baseTabAt(const State& st, int i) {
    if (st.baseWS <= 0) return i;                 // 内核框架：页签序号就是内容标签号
    return (i == 0) ? -1 : i - 1;                 // 开发引擎：0 = 模组设置页，其后才是内容类目
}

const char* baseTabLabel(const State& st, int i) {
    static const char* kKern[kItemTabs] = {
        u8"标准方块", u8"道具", u8"3D方块", u8"特色方块", u8"生物"
    };
    static const char* kMod[kModTabs] = {
        u8"模组", u8"标准方块", u8"道具", u8"3D方块"
    };
    if (st.baseWS > 0) return (i >= 0 && i < kModTabs) ? kMod[i] : u8"";
    return (i >= 0 && i < kItemTabs) ? kKern[i] : u8"";
}

Rect itemContRect(const Rect& a) {
    const float s = g_uiCtx.scale;
    const Rect side = itemSideRect(a);
    const float x = side.pos.x + side.size.x + kItemGap * s;
    return Rect(Vec2(x, side.pos.y),
                Vec2(std::max(0.0f, a.pos.x + a.size.x - kItemPad * s - x), side.size.y));
}

} // namespace modpage
} // namespace ui
