// ModPage_Chips.cpp：列与标签条的几何（控制条 / 列左右边 / chip 宽高 / 拖拽落点）。
//   拖拽落地（moveChip）也在这里：落点解析与改容器必须同源，不能分家。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// ---- 几何：控制条 / 列左右边 ----
float contentLeft(const WindowInstance& win) {
    return win.x + bandWidth();
}

float regionLeft(const WindowInstance& win, const State& st, int idx) {
    const float s = visSum(st);
    float acc = 0.0f;
    for (int i = 0; i < idx; i++) if (st.vis[i]) acc += st.w[i] / s;
    return contentLeft(win) + (win.x + win.w - contentLeft(win)) * acc;
}
float regionRight(const WindowInstance& win, const State& st, int idx) {
    const float s = visSum(st);
    float acc = 0.0f;
    for (int i = 0; i <= idx; i++) if (st.vis[i]) acc += st.w[i] / s;
    return contentLeft(win) + (win.x + win.w - contentLeft(win)) * acc;
}

// 某一列的「圆润包裹」矩形（渲染 / 设置面板 / 命中同一份几何）
bool regionBoxRect(const WindowInstance& win, const State& st, int i, Rect& out) {
    if (i < 0 || i >= kRegionCount || !st.vis[i]) return false;
    const float s = g_uiCtx.scale;
    const float l = regionLeft(win, st, i) + kBoxInsetX * s;
    const float r = regionRight(win, st, i) - kBoxInsetX * s;
    if (r - l < 2.0f * s) return false;
    out = Rect(Vec2(l, win.y + kBoxInsetY * s),
               Vec2(r - l, win.h - 2.0f * kBoxInsetY * s));
    return true;
}

void setFraction(State& st, int idx, float frac) {
    frac = std::min(std::max(frac, 0.02f), 0.96f);
    float others = 0.0f;
    for (int i = 0; i < kRegionCount; i++)
        if (i != idx && st.vis[i]) others += st.w[i];
    if (others <= 1e-4f) { st.w[idx] = 1.0f; return; }
    const float k = (1.0f - frac) / others;
    for (int i = 0; i < kRegionCount; i++)
        if (i != idx && st.vis[i]) st.w[i] *= k;
    st.w[idx] = frac;
}

void hideRegion(State& st, int idx, const char* tip) {
    st.vis[idx] = false;
    st.w[idx] = 0.0f;
    normalize(st);
    st.tip = tip;
}
void showRegion(State& st, int idx) {
    st.vis[idx] = true;
    st.w[idx] = 1.0f / (float)kRegionCount;
    normalize(st);
}

// 左侧条内三枚钮：0=关闭 1=【−】 2=【页面】；前 2 枚方块钮，【页面】一个包裹、文字竖排两行（页/面）
float bandRowH(int i) { return (i == kBtnPage ? kBandTallH : kBandBtn) * g_uiCtx.scale; }

void bandBtnRect(const WindowInstance& win, int i, Rect& out) {
    const float s = g_uiCtx.scale;
    const float bs = kBandBtn * s;
    float y = win.y + (kBandPad + kBtnDropY) * s;
    for (int k = 0; k < i; k++) y += bandRowH(k) + kBandGap * s;
    if (i == kBtnPage) {
        out = Rect(Vec2(win.x + 1.0f * s, y), Vec2(bandWidth() - 2.0f * s, bandRowH(i)));
    } else {
        const float x = win.x + (bandWidth() - bs) * 0.5f;
        out = Rect(Vec2(x, y), Vec2(bs, bs));
    }
}

// 每列横栏最前面的【+】
Rect addRect(const WindowInstance& win, const State& st, int idx) {
    const float s = g_uiCtx.scale;
    const float box = kAddBox * s;
    const float y = win.y + (kRegionHeadH * s - box) * 0.5f;
    return Rect(Vec2(regionLeft(win, st, idx) + kAddPadX * s, y), Vec2(box, box));
}

// 标签上显示的字：文件内容标签（id==3）= 文件名（含扩展名），其余按类型名
std::string chipLabel(const ModItem& it) {
    if (it.id == 3 && !it.docPath.empty()) {
        const size_t p = it.docPath.find_last_of('/');
        return (p == std::string::npos) ? it.docPath : it.docPath.substr(p + 1);
    }
    return std::string(modItemLabel(it.id));
}

// 一枚条目块的宽度（渲染 / 内容总宽 / 命中三处同源，改字号只改这里）
float chipWidth(const State& st, int region, int k) {
    const float s = g_uiCtx.scale;
    const float tw = wctl::measureTextScaled(g_uiCtx.font, chipLabel(st.items[region][k]).c_str(), kChipPx) * s;
    return tw + 2.0f * kChipPadX * s + kChipDotW * s + kChipDotGap * s
           + kChipSepW * s + kChipXW * s + kChipXInset * s;
}

// 该列标签条内容总宽（≥视口宽时系统自动生成横向滚轮容器）
float chipContentW(const State& st, int region) {
    const float s = g_uiCtx.scale;
    const int n = (int)st.items[region].size();
    float w = 0.0f;
    for (int k = 0; k < n; k++) {
        w += chipWidth(st, region, k) + (k + 1 < n ? kChipGap * s : 0.0f);
    }
    return w;
}

// 标签条视口（屏幕绝对）：【+】右缘起、到该列右边界止，纵向占满横栏
// （细轨贴在横栏底部那条空档里，标签本身高度不动）
Rect chipsViewport(const WindowInstance& win, const State& st, int idx) {
    const float s = g_uiCtx.scale;
    const Rect add = addRect(win, st, idx);
    const float l = add.pos.x + add.size.x + kChipStart * s;
    const float r = regionRight(win, st, idx) - kAddPadX * s;
    return Rect(Vec2(l, win.y),
                Vec2(std::max(0.0f, r - l), kRegionHeadH * s));
}
const char* chipsRegionId(int idx) {
    static const char* ids[kRegionCount] = { "mod_chips#0", "mod_chips#1", "mod_chips#2" };
    return (idx >= 0 && idx < kRegionCount) ? ids[idx] : "mod_chips#0";
}
// 该列标签条当前横向偏移（命中与渲染同源：渲染用 h.scrollX，命中这里取同一份）
float chipsOffset(const WindowInstance& win, int idx) {
    return g_regions.getScrollX(win.id, chipsRegionId(idx));
}

// 条目块【文本 | X】：整块矩形（绘制与命中同源）
// offsetX = 横向容器的滚动偏移（内容坐标 = 屏幕坐标 + offsetX）；排不下不再丢弃，
// 交给系统裁剪 + 滚轮容器（用户口径：标签多了变滚轮容器）
bool chipRect(const WindowInstance& win, const State& st, int region, int idx,
                     Rect& out, Rect& xBox, float offsetX = 0.0f) {
    if (region < 0 || region >= kRegionCount || !st.vis[region]) return false;
    if (idx < 0 || idx >= (int)st.items[region].size()) return false;

    const float s = g_uiCtx.scale;
    const Rect add = addRect(win, st, region);
    float x = add.pos.x + add.size.x + kChipStart * s - offsetX;
    const float cy = win.y + (kRegionHeadH * s - kChipH * s) * 0.5f;

    for (int k = 0; k <= idx; k++) {
        const float cw = chipWidth(st, region, k);
        if (k == idx) {
            out  = Rect(Vec2(x, cy), Vec2(cw, kChipH * s));
            // X 区：垂直居中（不再整体下移），右侧留 kChipXInset，别贴到圆角边上
            xBox = Rect(Vec2(x + cw - kChipXInset * s - kChipXW * s, cy),
                        Vec2(kChipXW * s, kChipH * s));
            return true;
        }
        x += cw + kChipGap * s;
    }
    return false;
}


// ---- 标签拖拽：落点解析 + 落地（同列改序 / 跨列搬移）----
// 落点：鼠标在「某列标签条」或「该列内容区」都算落这一列（拖到别处往往拖进内容区）；
// 插入位置：按该列各块中心从左到右找第一个「鼠标在它左半边」的块，找不到就排末尾。
void resolveChipDrop(const WindowInstance& win, const State& st, const Vec2& m,
                            int& outR, int& outI) {
    outR = -1;
    outI = -1;
    const float s = g_uiCtx.scale;
    for (int r = 0; r < kRegionCount; r++) {
        if (!st.vis[r]) continue;
        const Rect vp = chipsViewport(win, st, r);
        const bool inHead = m.y >= win.y && m.y <= win.y + kRegionHeadH * s &&
                            m.x >= vp.pos.x && m.x <= vp.pos.x + vp.size.x;
        Rect rb;
        const bool inBody = regionBoxRect(win, st, r, rb) && rb.contains(m);
        if (!inHead && !inBody) continue;

        const float off = chipsOffset(win, r);
        const int n = (int)st.items[r].size();
        int at = n;
        for (int k = 0; k < n; k++) {
            Rect cr, xr;
            if (!chipRect(win, st, r, k, cr, xr, off)) continue;
            if (m.x < cr.pos.x + cr.size.x * 0.5f) { at = k; break; }
        }
        outR = r;
        outI = at;
        return;
    }
}

// 落地：把 (srcR, srcI) 搬到 (dstR, 插入位置 dstI)。
// 规则：跨列时目标列直接显示这枚（拖过去就该看到它）；同列只改顺序，显示谁不变（除非拖的就是当前显示的那枚）。
void moveChip(State& st, int srcR, int srcI, int dstR, int dstI) {
    if (srcR < 0 || srcR >= kRegionCount || dstR < 0 || dstR >= kRegionCount) return;
    if (srcI < 0 || srcI >= (int)st.items[srcR].size()) return;

    int at = dstI;
    if (srcR == dstR && dstI > srcI) at = dstI - 1;   // 同列：先删后插，目标下标前移
    if (srcR == dstR && at == srcI) return;           // 原地（左右两边都算没动）

    const bool wasActiveSrc = (st.activeItem[srcR] == srcI);
    ModItem it = st.items[srcR][srcI];

    // 源列：先摘下来，活动指针跟着修正
    const int aiS = st.activeItem[srcR];
    st.items[srcR].erase(st.items[srcR].begin() + srcI);
    if (aiS == srcI) st.activeItem[srcR] = -1;
    else if (aiS > srcI) st.activeItem[srcR] = aiS - 1;

    // 目标列：插进去，再修活动指针
    at = std::max(0, std::min(at, (int)st.items[dstR].size()));
    if (srcR != dstR) {
        const int aiD = st.activeItem[dstR];
        st.items[dstR].insert(st.items[dstR].begin() + at, it);
        if (aiD >= at) st.activeItem[dstR] = aiD + 1;
        if (itemHasPage(it.id)) {                 // 拖到别的分割 → 那列显示它
            st.activeItem[dstR] = at;
            st.items[dstR][at].open = true;
        }
    } else {
        st.items[dstR].insert(st.items[dstR].begin() + at, it);
        int a = st.activeItem[dstR];              // 已按源列修正过
        if (wasActiveSrc) a = at;
        else if (a >= at) a++;
        st.activeItem[dstR] = a;
    }

    if (itemHasPage(it.id)) st.items[dstR][at].open = true;   // 被拖过的标签一律视为「要用它」

    syncActive(st, srcR);
    if (srcR != dstR) syncActive(st, dstR);
}

// 列内空态的三枚线稿图标（同一套「细线」语言：1×scale 线、白 30%）

// 竖向分割：圆润「胶囊」——不再是从顶到底的白硬线
// 位置：横栏下方起，离底留一圈；悬停/拖动时略加粗、提亮
void drawSlotPill(RenderDevice* dev, float x, float y0, float y1,
                         bool hot, const Color& fg, float alpha) {
    const float s = g_uiCtx.scale;
    const float w = (hot ? kSlotHotW : kSlotW) * s;
    if (y1 <= y0) return;
    drawRoundedRect(dev, Rect(Vec2(x - w * 0.5f, y0), Vec2(w, y1 - y0)),
                    Color(fg.r, fg.g, fg.b,
                          (hot ? kSlotHotLineA : kSlotLineA) * alpha),
                    w * 0.5f);
}

// ---- 【道具】左栏顶部「工作区」下拉：几何单源（渲染 / 命中 / 悬停共用）----
// 0 = 内核框架；1..N =「编辑模组」下的真实模组目录
// 判据（2026-12-09）：目录里有 mod.lua 才算模组 —— 页面库 userdata/mods/pages、
// 画布存档 userdata/mods/canvas.mod 这类东西不会被当成模组列进下拉。
std::vector<std::string> wsModNames() {
    std::vector<std::string> dirs, mods;
    modFileListChildDirs("userdata/mods", dirs);
    for (const std::string& d : dirs) {
        if (d.empty() || d[0] == '.') continue;
        const std::string rel = "userdata/mods/" + d + "/mod.lua";
        if (plat::createFileSystem()->exists(assetPath(rel.c_str()))) mods.push_back(d);
    }
    return mods;

}
} // namespace modpage
} // namespace ui

