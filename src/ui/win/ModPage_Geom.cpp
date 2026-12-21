// ModPage_Geom.cpp：模组设置页的几何 + 标签模型（计数 / 归一 / 标签↔分割区）。
//   几何单源：渲染、命中、悬停三处都调这里，禁止在绘制里就地算。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// ---- 模组设置页几何（开发引擎第 0 枚页签；渲染/命中/悬停共用）----
// 参数是**内容区**矩形（不再挂左栏）：标题行之下留 46，一块卡片居左，宽最多 460。
// 卡片内自上而下：模组名 18 / 类型·版本·状态 14 / 自有·覆盖 14 / 启用钮 26 / 改名·简介 22 / 简介两行。
Rect modInfoRect(const Rect& cont) {
    const float s = g_uiCtx.scale;
    const float pad  = 14.0f * s;
    const float top  = cont.pos.y + 46.0f * s;                 // 让开标题行（26 + 间距）
    const float availH = cont.pos.y + cont.size.y - pad - top;
    const float w = std::min(std::max(0.0f, cont.size.x - 2.0f * pad), 460.0f * s);
    const float h = std::min(std::max(0.0f, availH), 196.0f * s);
    if (w < 120.0f * s || h < 80.0f * s) return Rect{};
    return Rect(Vec2(cont.pos.x + pad, top), Vec2(w, h));
}

Rect modEnableBtnRect(const Rect& cont) {
    const float s = g_uiCtx.scale;
    const Rect p = modInfoRect(cont);
    if (p.size.y < 1.0f) return Rect{};
    return Rect(Vec2(p.pos.x + 10.0f * s, p.pos.y + 74.0f * s),
                Vec2(std::min(150.0f * s, std::max(0.0f, p.size.x - 20.0f * s)), 26.0f * s));
}

Rect modEditBtnRect(const Rect& cont, int i) {
    const float s = g_uiCtx.scale;
    const Rect p = modInfoRect(cont);
    if (p.size.y < 1.0f) return Rect{};
    // 第二行：改名 / 简介（各 72 宽），在启用钮下方一档，窄卡也不挤
    const float w = std::min(72.0f * s, std::max(0.0f, (p.size.x - 20.0f * s - 6.0f * s) * 0.5f));
    return Rect(Vec2(p.pos.x + 10.0f * s + (float)i * (w + 6.0f * s), p.pos.y + 108.0f * s),
                Vec2(w, 26.0f * s));
}

// 模组自有 id（带缓存：换工作区 / 换标签才重扫磁盘）
const std::vector<std::string>& modIdsFor(State& st) {
    // 内容版本号变了（新建/保存/删除了一条 lua）就重扫，别等切标签才刷新
    if (st.modCacheWs == st.baseWS && st.modCacheTab == st.baseTab &&
        st.modCacheRev == content::contentRev()) return st.modIds;
    st.modCacheWs = st.baseWS;
    st.modCacheTab = st.baseTab;
    st.modCacheRev = content::contentRev();
    st.modIds.clear();
    const std::string rel = wsModRel(st, st.baseWS);
    if (!rel.empty()) listLuaIds(rel + "/" + modSubDir(st.baseTab), st.modIds);
    return st.modIds;
}

// 内核某一类的总条数（分组条上显示「内核修改 N」）
int kernCount(int tab) {
    if (tab == 1) return (int)content::items().size();
    if (tab == 2) return (int)content::blocks3d().size();
    if (tab == 0) {
        int n = 0;
        for (const content::BlockEntry& b : content::blocks())
            if (!content::isLiquidChild(b)) n++;     // 流动块是子产物，不计入
        return n;
    }
    return 0;                                   // 特色方块 / 生物：待实现
}

// 模组自有条数 = 模组目录里的 id 减去内核已有的 id（同名一律算「覆盖」，不在自有里重复列）
int modSelfCount(State& st) {
    if (st.baseWS <= 0) return 0;
    int n = 0;
    const std::string rel = wsModRel(st, st.baseWS);
    for (const std::string& id : modIdsFor(st)) {
        if (st.baseTab == 0 && content::findBlock(id)) continue;
        if (st.baseTab == 1 && content::findItem(id)) continue;
        if (st.baseTab == 2 && content::findBlock3D(id)) continue;
        if (st.baseTab == 0) {                       // 子产物同样不进「模组新建」
            content::BlockEntry be;
            if (content::loadBlockFrom(rel + "/" + modSubDir(0), id, be) && content::isLiquidChild(be))
                continue;
        }
        n++;
    }
    return n;
}

// 当前标签页显示哪些条目（渲染、命中、角标都读这一份，避免三处口径分叉）
//   0 标准方块 = engine/blocks 全部（项目层注册的所有方块，不区分「内置 / 自定义」）
//   1 道具     = engine/items 全部
//   2 3D方块   = engine/3dblocks 全部（--@3dblock）
//   3 特色方块 = 61 里就是「（内容待实现）」，这里同样留空
//   4 生物     = 同上
//   模组页（baseWS>0）再分两组（2026-12-09 用户口径：「内核修改和模组新建分开」）：
//     baseGroup=0 → 只列这个模组自己的 id（内核没有的），角标「新增」
//     baseGroup=1 → 列内核全部，有同名 lua 的角标「已覆盖」，否则「未覆盖」
std::vector<CardItem> cardsForTab(State& st) {
    const int tab = st.baseTab;
    std::vector<CardItem> out;
    if (tab >= 3) return out;                   // 特色方块 / 生物：待实现

    const std::string modRel = wsModRel(st, st.baseWS);
    const bool modMode = (st.baseWS > 0) && !modRel.empty();
    const bool selfGroup = (modMode && st.baseGroup == 0);

    if (selfGroup) {
        const std::string relForName = wsModRel(st, st.baseWS);
        for (const std::string& id : modIdsFor(st)) {
            if (tab == 0 && content::findBlock(id)) continue;
            if (tab == 1 && content::findItem(id)) continue;
            if (tab == 2 && content::findBlock3D(id)) continue;
            CardItem c;
            c.kind = tab;
            c.id = id;
            c.label = id;                        // 读不到 lua 名字时退回显示 id
            if (tab == 1) {                      // 道具：卡片显示 mod.lua 里的 name，别只给一串 id
                content::ItemEntry it;
                if (content::loadItemFrom(relForName, id, it)) {
                    if (!it.name.empty()) c.label = it.name;
                    c.icon = content::itemIconPath(it);
                }
            } else if (tab == 0) {               // 方块：包内 lua 的 name + 包内伪 3D 图标
                content::BlockEntry be;
                if (content::loadBlockFrom(relForName, id, be)) {
                    if (content::isLiquidChild(be)) continue;   // 子产物不进列表
                    if (!be.name.empty()) c.label = be.name;
                    // 图标不读 --@icon / engine/icons 里的旧 png：卡片一律按当前贴图现场生成，
                    // 否则换过贴图之后卡片还是 61 时代那张旧图（用户 2026-12-10）
                    c.color[0] = be.color[0]; c.color[1] = be.color[1];
                    c.color[2] = be.color[2]; c.color[3] = (be.color[3] > 0.0f) ? be.color[3] : 1.0f;
                }
            } else if (tab == 2) {               // 3D 方块：同上
                content::Block3DEntry b3;
                if (content::loadBlock3DFrom(relForName, id, b3)) {
                    if (!b3.name.empty()) c.label = b3.name;
                    c.icon = content::block3DIconPath(b3);
                    c.color[0] = b3.color[0]; c.color[1] = b3.color[1];
                    c.color[2] = b3.color[2]; c.color[3] = (b3.color[3] > 0.0f) ? b3.color[3] : 1.0f;
                }
            }
            c.badge = 0;                         // 不再打「新增」角标（用户 2026-12-09）
            c.fromMod = true;
            out.push_back(std::move(c));
        }
        return out;
    }

    // 内核那一份（模组页的「内核修改」= 全部 + 覆盖标记；内核框架页 = 全部无标记）
    const std::string kdir = modMode ? (modRel + "/" + modSubDir(tab)) : std::string();
    const auto badgeOf = [&](const std::string& id) -> int {
        if (!modMode) return 0;
        return hasLuaId(kdir, id) ? 2 : 3;
    };

    if (tab == 1) {
        for (const content::ItemEntry& it : content::items()) {
            CardItem c;
            c.kind = 1;
            c.id = it.id;
            c.label = it.name.empty() ? it.id : it.name;
            c.icon = content::itemIconPath(it);
            c.badge = badgeOf(it.id);
            out.push_back(std::move(c));
        }
        return out;
    }
    if (tab == 2) {
        for (const content::Block3DEntry& b : content::blocks3d()) {
            CardItem c;
            c.kind = 2;
            c.id = b.id;
            c.label = b.name.empty() ? b.id : b.name;
            c.icon = content::block3DIconPath(b);
            c.badge = badgeOf(b.id);
            c.color[0] = b.color[0]; c.color[1] = b.color[1];
            c.color[2] = b.color[2]; c.color[3] = (b.color[3] > 0.0f) ? b.color[3] : 1.0f;
            out.push_back(std::move(c));
        }
        return out;
    }
    for (const content::BlockEntry& b : content::blocks()) {
        if (content::isLiquidChild(b)) continue;   // 流动块 = 源液派生的子产物，不列、不可编辑
        CardItem c;
        c.kind = 0;
        c.id = b.id;
        c.label = b.name.empty() ? b.id : b.name;
        // 方块卡片不挂静态图标（--@icon / engine/icons/blocks/<id>.png 都是历史快照），
        // 交给渲染那一层用 isoThumbForBlock 按当前贴图现场生成（2026-12-10 用户口径：
        // 「贴图改了，卡片还是旧伪3D」）。道具/3D方块仍用各自的 png。
        c.badge = badgeOf(b.id);
        c.color[0] = b.color[0]; c.color[1] = b.color[1];
        c.color[2] = b.color[2]; c.color[3] = (b.color[3] > 0.0f) ? b.color[3] : 1.0f;
        out.push_back(std::move(c));
    }
    return out;
}

// 「新建」浮窗要往哪一列加（点【+】时记下，浮窗选中时读）
int g_addTarget = 0;

// 列表卡片没有图标 png 时，即时算一张伪 3D 等距缩略图（61 的 saveIsoIconPng 同算法，
// 只是不落盘）。缓存交给 ImageSystem.uploadRgba（同 key 覆盖，随设备重建统一释放），
// 业务不再自己维护纹理表。
//
// 外面还压一层「版本号缓存」：这张图每帧要按卡片数各算一次（解码 3 个面 + 光栅化），
// 29 张卡片逐帧重算会明显吃 CPU。内容版本号（contentRev）在贴图/条目被改写时才变，
// 变了才重算；切后端重建纹理后 id 全换，用设备指针隔开，不会画到悬空句柄。
namespace {
struct IsoThumbSlot { const void* dev; unsigned long long rev; uint32_t tex; };
std::unordered_map<std::string, IsoThumbSlot> g_isoThumb;
}

uint32_t isoThumbForBlock(RenderDevice* dev, const std::string& id, int size,
                          const std::string& scope, bool overlays) {
    // 键带作用域与叠加层：同一个 id 在内核和模组包里是两份不同的贴图，
    // 「内核 + 吃过覆盖」和「内核本体」也是两张，不能共用一张缓存
    const std::string key = "isothumb|" + scope + "|" + id + "#" + std::to_string(size) +
                            (overlays ? "|ovl" : "|core");
    const std::string slot = key + "|" + std::to_string(reinterpret_cast<std::uintptr_t>(dev));
    auto hit = g_isoThumb.find(slot);
    if (hit != g_isoThumb.end() && hit->second.dev == dev &&
        hit->second.rev == content::contentRev())
        return hit->second.tex;
    // 条目：先按作用域读包里的 lua（模组条目注册表里根本没有），内核才查注册表
    content::BlockEntry fromMod;
    const content::BlockEntry* b = nullptr;
    if (!scope.empty() && content::loadBlockFrom(scope, id, fromMod)) b = &fromMod;
    if (!b) b = content::findBlock(id);
    if (!b) {                                   // 两边都读不到：只有 id，也要出图（贴图仍按作用域读）
        fromMod = content::makeDefaultBlock(id, id);
        b = &fromMod;
    }
    // 贴图同样按作用域读：engine/textures/blocks/<id>/ 还是 <模组>/textures/blocks/<id>/
    content::setTexScope(scope);
    content::FaceSet fs = content::loadFaces(id, overlays);
    content::setTexScope(std::string());
    if (fs.countValid() == 0) fs = content::loadFacesFromPaths(b->tex);
    const float baseC[3] = {b->color[0], b->color[1], b->color[2]};
    int rot[6];
    for (int i = 0; i < 6; i++) rot[i] = b->faceRot[i];
    std::vector<unsigned char> px;
    content::renderIsoIcon(px, size, size, fs, baseC, rot, true);
    const uint32_t tex = px.empty() ? 0u : g_images.uploadRgba(dev, key, px.data(), size, size).tex;
    if (g_isoThumb.size() > 256) g_isoThumb.clear();
    g_isoThumb[slot] = IsoThumbSlot{dev, content::contentRev(), tex};
    return tex;
}

// 格子里的方块图标：背包 / 快捷栏 / 创造背包都走这里（用户 2026-12-10：
// 「方块的图标，背包没有修改图标，不是贴图」）—— 方块不再读 engine/icons 的旧 png，
// 一律按当前贴图现场生成，并吃启用模组的覆盖（格子里看到的就是世界里的样子）。
bool drawBlockItemIcon(RenderDevice* dev, const std::string& id, const Rect& dst, float alpha) {
    if (!dev || id.empty() || dst.size.x <= 0.0f || dst.size.y <= 0.0f) return false;
    if (!content::findBlock(id)) return false;      // 道具 / 3D 方块：交给调用方自己的 png
    const uint32_t tex = isoThumbForBlock(dev, id, 64, std::string(), true);
    if (!tex) return false;
    ImageTex t;                                     // 只借 draw 的四个顶点，句柄归 ImageSystem
    t.tex = tex;
    t.w = 64;
    t.h = 64;
    g_images.draw(dev, t, dst, alpha, Color(1.0f, 1.0f, 1.0f, 1.0f));
    return true;
}

float visSum(const State& st) {
    float s = 0.0f;
    for (int i = 0; i < kRegionCount; i++) if (st.vis[i]) s += st.w[i];
    return (s > 1e-4f) ? s : 1.0f;
}

void normalize(State& st) {
    const float s = visSum(st);
    for (int i = 0; i < kRegionCount; i++)
        st.w[i] = st.vis[i] ? (st.w[i] / s) : 0.0f;
}

// ---- 标签 ↔ 分割区（单源）：分割只决定「显示哪块」，内容状态全在标签自己身上 ----
bool itemHasPage(int itemId) { return itemId == 0 || itemId == 2 || itemId == 3; }
                                              // 设置 / 文件管理编辑 / 文件内容

// 该列「带页面」的标签个数：<=1 表示没有可切换对象，点它只能开/关
int pageItemCount(const State& st, int r) {
    int n = 0;
    for (const auto& it : st.items[r]) if (itemHasPage(it.id)) n++;
    return n;
}

// activeItem 越界/被删 → 退化到该列第一个带页面的标签（一个都没有则 -1）
int syncActive(State& st, int r) {
    const int n = (int)st.items[r].size();
    int& a = st.activeItem[r];
    if (a >= 0 && a < n) return a;
    a = -1;
    for (int k = 0; k < n; k++) if (itemHasPage(st.items[r][k].id)) { a = k; break; }
    return a;
}

// 该列此刻「确实在显示页面」的标签下标（active 且 open 且带页面），否则 -1 = 该区域无 UI
int shownItem(const State& st, int r) {
    const int a = st.activeItem[r];
    if (a < 0 || a >= (int)st.items[r].size()) return -1;
    const ModItem& it = st.items[r][a];
    return (it.open && itemHasPage(it.id)) ? a : -1;
}

// 打开一份文件内容标签：同一列已开过同一路径 → 直接切过去（不重复开）
void openDocTab(State& st, int i, const std::string& path) {
    if (i < 0 || i >= kRegionCount || path.empty()) return;
    for (int k = 0; k < (int)st.items[i].size(); k++) {
        if (st.items[i][k].id == 3 && st.items[i][k].docPath == path) {
            st.activeItem[i] = k;
            st.items[i][k].open = true;
            return;
        }
    }
    ModItem ni;
    ni.id      = 3;
    ni.page    = 0;
    ni.hover   = -1;
    ni.open    = true;
    ni.docPath = path;
    st.items[i].push_back(ni);
    st.activeItem[i] = (int)st.items[i].size() - 1;
}

// 删除某列第 k 枚标签（活动指针与悬停止标一起收尾，然后按规则重选显示对象）
void removeItemAt(State& st, int i, int k) {
    if (i < 0 || i >= kRegionCount) return;
    if (k < 0 || k >= (int)st.items[i].size()) return;
    const int a = st.activeItem[i];
    st.items[i].erase(st.items[i].begin() + k);
    if (a > k) st.activeItem[i] = a - 1;        // 后面的下标整体前移
    else if (a == k) st.activeItem[i] = -1;     // 删的正是显示的那枚 → 交给 syncActive 重选
    st.chipHoverR = -1;
    st.chipHoverI = -1;
    st.chipHoverOnX = false;
    syncActive(st, i);
}

} // namespace modpage
} // namespace ui
