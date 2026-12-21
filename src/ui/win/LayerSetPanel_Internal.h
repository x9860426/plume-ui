#pragma once
// LayerSetPanel_Internal.h：层级面板常量 / 几何助手（detail）/ pushUndo / rowLabel 声明
// 从 LayerSetPanel.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
#include "LayerSetPanel.h"
#include "WinControls.h"
#include "RegionSystem.h"
#include "ImageSystem.h"
#include "WindowInstance.h"
#include "UiContext.h"
#include "../Theme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace layerset {

// ====== 版式（逻辑像素，画的时候统一 ×scale；改版式只动这一组） ======
constexpr float kPanelMinW  = 384.0f;   // 最窄 = 480 再减 20%（用户口径「当前值减少20%框」）；最宽 = 布局页整宽扣内边距
constexpr float kHeadH      = 32.0f;    // 头部（只放「层级设置」标题）
constexpr float kPadX       = 12.0f;    // 左右内边距
constexpr float kRadius     = 10.0f;    // 面板圆角
constexpr float kEdgeHit    = 8.0f;     // 左边缘拖拽命中宽
constexpr float kGripW      = 3.0f;     // 握把小竖条宽
constexpr float kGripH      = 44.0f;    // 握把小竖条高
constexpr float kRowH       = 40.0f;    // 行高
constexpr float kIndent     = 22.0f;    // 每层缩进
constexpr float kTriZone    = 28.0f;    // 折叠区（父行三角的按下区：纵横都这么宽，鼠标停上去会画出这一块）
constexpr float kTri        = 14.0f;    // 三角字形（正方形绘制框，居中在折叠区里）
constexpr float kIcon       = 18.0f;    // 类型图标
constexpr float kBtnBox     = 22.0f;    // 行尾按钮方框
constexpr float kGap        = 8.0f;     // 图标与文字间距
constexpr float kTextPx     = 13.0f;    // 行文字号
constexpr float kMultiW     = 48.0f;    // 头部【多选】按钮宽
constexpr float kMultiH     = 24.0f;    // 头部【多选】按钮高（比头 32 矮一档，居中）
// 行尾 ⋯ 的行菜单（隐藏/显示 · 删除 · 移动 · 复制），「移动」里再展开三个子操作
constexpr float kMenuW      = 120.0f;   // 菜单宽（最长的「移动到上面」5 字 + 图标）
constexpr float kMenuItemH  = 28.0f;    // 菜单项高
constexpr float kMenuPad    = 4.0f;     // 菜单内边距
constexpr float kMenuGap    = 6.0f;     // 菜单与 ⋯ 之间的缝
constexpr float kMenuIcon   = 16.0f;    // 菜单项图标
constexpr float kMenuIconGap = 7.0f;    // 图标与文字的间距
constexpr int   kMenuItemCount = 5;     // 隐藏 · 删除 · 移动 · 复制 · 编辑
constexpr int   kMoveIconCount = 3;     // 移动模式：成为子级 / 移动到上面 / 移动到下方
constexpr float kPickW       = 122.0f;  // 目标行弹出的小面板宽（图标 + 文字，竖排三项）
constexpr float kPickItemH   = 30.0f;   // 每枚图标行高
constexpr float kPickPad     = 3.0f;    // 小面板内边距
constexpr float kMoveSelA    = 0.24f;   // 正在搬的那棵子树（绿色）底色
// 底部功能区（用户口径「下面一圈一些位置是功能区域（准备添加）」）：先留出位置，只画淡槽位
constexpr float kFuncStripH = 24.0f;    // 功能区总高（用户截图：红框=原 48，黑框≈一半 → 24）
constexpr int   kFuncSlots  = 4;        // 预留几个位置
constexpr float kFuncSlotR  = 6.0f;     // 槽位圆角（别用 8，24 高时太像胶囊）
constexpr float kFuncSlotIn = 3.0f;     // 槽位上下内缩（按钮别顶满整条，太高）
constexpr float kFuncInset  = 10.0f;    // 槽位/条左右让出面板圆角，别压到右下角
constexpr float kFuncSlotA  = 0.06f;    // 槽位底色（很淡，只是示意位置）

// ====== 透明度（颜色来自主题，这里只调强弱） ======
constexpr float kPanelA     = 1.0f;     // 底板必须实：0.94 时背后布局页的文字/按钮会透过面板（看着像脏）
constexpr float kBorderA    = 0.24f;
constexpr float kTitleA     = 0.96f;
constexpr float kGripA      = 0.18f;
constexpr float kGripHovA   = 0.40f;
constexpr float kGripDragA  = 0.70f;
constexpr float kTextA      = 0.90f;
constexpr float kHiddenTone = 0.42f;    // 隐藏行（含其子级）文字/图标的压暗系数（「字体变灰」）
constexpr float kMutedA     = 0.50f;
constexpr float kRowSelA    = 0.16f;
constexpr float kTriHovA    = 0.22f;    // 折叠按下区悬停时的底色
constexpr float kRowSelR    = 7.0f;
// 滚轮容器：条不要（用户口径「无滑动条」），靠滚轮 + 按住上下滑
constexpr float kBarThick   = 0.01f;    // 轨道厚度覆盖到 0.01 逻辑像素 = 视觉上没有条（滚动/裁剪仍全交系统）
constexpr float kFlingK     = 60.0f;    // 拖动速度估算（每帧位移 × 60 ≈ 像素/秒）
constexpr float kFlingDecay = 6.0f;     // 惯性衰减系数（每秒按 e^-6 掉，约 0.2 秒停）
constexpr float kFlingMin   = 8.0f;     // 速度低于这个就停
constexpr float kDragSlop   = 4.0f;     // 按下后移动超过这个距离（逻辑像素）= 拖动，不算点选
// 移动反馈的动画（用户口径「可以添加一些动画不然难判断是否成功和移动到哪顺序」）
// ① 进移动模式：绿色源块淡入（0→kMoveSelA）② 落地成功：搬过去的整块绿色高亮淡出
constexpr float kMoveInDur  = 0.18f;    // 绿色源块淡入时长（秒）
constexpr float kFlashDur   = 0.55f;    // 落地高亮淡出时长（秒）
constexpr float kFlashA     = 0.34f;    // 落地高亮的起始强度

inline const char* kIconLeaf   = UI_ICON("file_img.png");
inline const char* kIconMore   = UI_ICON("more.png");
inline const char* kIconHidden = UI_ICON("hide.png");   // 闭眼（已隐藏状态）
inline const char* kIconDelete = UI_ICON("delete.png");
inline const char* kIconMove   = UI_ICON("reorder.png");
inline const char* kIconCopy   = UI_ICON("copy.png");
inline const char* kIconEdit   = UI_ICON("edit.png");
inline const char* kIconIndent = UI_ICON("indent_in.png");   // 成为子级
inline const char* kIconUp     = UI_ICON("arrow_up.png");    // 移动到上面
inline const char* kIconDown   = UI_ICON("arrow_down.png");  // 移动到下方
inline const char* kTriDown    = UI_ICON("chevron_down.png");
inline const char* kTriRight   = UI_ICON("chevron_right.png");

std::string rowLabel(const State& st, int i);

namespace detail {


inline float panelWidthPx(const Rect& pageRect, const State& st) {
    const float s = g_uiCtx.scale;
    const float pad = kPadX * s;
    const float maxW = std::max(kPanelMinW * s, pageRect.size.x - pad);   // 右边贴页右边缘，只留左边距
    return std::min(std::max(st.wLogical * s, kPanelMinW * s), maxW);
}
// 面板右边缘：铺到布局页右边缘（用户口径「没有铺满，边缘右空间」，截图右侧那条灰缝不要）
inline float panelRightPx(const Rect& pageRect) { return pageRect.pos.x + pageRect.size.x; }

inline Rect headRect(const Rect& panel) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(panel.pos.x, panel.pos.y), Vec2(panel.size.x, kHeadH * s));
}
// 头部左侧【多选】按钮（真按钮，竖向居中，比头部矮一档）
inline Rect multiBtnRect(const Rect& head) {
    const float s = g_uiCtx.scale;
    const float h = std::min(head.size.y, kMultiH * s);
    return Rect(Vec2(head.pos.x + kPadX * s, head.pos.y + (head.size.y - h) * 0.5f),
                Vec2(kMultiW * s, h));
}
inline Rect edgeHitRect(const Rect& panel) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(panel.pos.x - kEdgeHit * 0.5f * s, panel.pos.y),
                Vec2(kEdgeHit * s, panel.size.y));
}
inline Rect listRect(const Rect& panel) {
    const float s = g_uiCtx.scale;
    const float top = panel.pos.y + kHeadH * s;
    // 底部让出功能区（kFuncStripH + 间距），行滚到这儿就被裁掉
    const float bottom = panel.pos.y + panel.size.y - (kPadX + kFuncStripH + kGap) * s;
    return Rect(Vec2(panel.pos.x, top), Vec2(panel.size.x, std::max(1.0f, bottom - top)));
}
// 底部功能区：面板底下一条，预留 kFuncSlots 个位置（准备添加功能，先只画淡槽位）
// 左右各让出 kFuncInset（= 面板圆角量），否则槽位会压进面板右下/左下 的圆角缺口，看着像被咬了一口
inline Rect funcStripRect(const Rect& panel) {
    const float s = g_uiCtx.scale;
    const float inset = (kPadX + kFuncInset) * s;
    return Rect(Vec2(panel.pos.x + inset,
                     panel.pos.y + panel.size.y - (kPadX + kFuncStripH) * s),
                Vec2(std::max(1.0f, panel.size.x - 2.0f * inset), kFuncStripH * s));
}
inline Rect funcSlotRect(const Rect& strip, int i) {
    const float s = g_uiCtx.scale;
    const float gap = kGap * s;
    const float w = (strip.size.x - (float)(kFuncSlots - 1) * gap) / (float)kFuncSlots;
    const float in = kFuncSlotIn * s;
    // 槽位上下各缩 kFuncSlotIn：按钮不那么高；左右铺满各自那格
    return Rect(Vec2(strip.pos.x + (float)i * (w + gap), strip.pos.y + in),
                Vec2(w, std::max(1.0f, strip.size.y - 2.0f * in)));
}
inline Rect rowRect(const Rect& list, int visIndex, float yTop) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(list.pos.x, yTop + (float)visIndex * kRowH * s), Vec2(list.size.x, kRowH * s));
}
// 正方形图标框（按中心给）：图标一律塞正方形（g_images.draw 是拉伸铺满，塞长方形会被拉高）
inline Rect squareIconRect(float cx, float cy, float side) {
    return Rect(Vec2(cx - side * 0.5f, cy - side * 0.5f), Vec2(side, side));
}
// 缓出（动画用）：t 0→1，前段快后段慢，收得干净
inline float easeOutCubic(float t) {
    t = std::min(std::max(t, 0.0f), 1.0f);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}
// 折叠区（父行三角的按下区）：宽 kTriZone、高整行 —— 悬停时这块会被画出来
inline Rect triHitRect(int depth, const Rect& row) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(row.pos.x + (kPadX + (float)depth * kIndent) * s, row.pos.y),
                Vec2(kTriZone * s, row.size.y));
}
inline Rect triIconRect(int depth, const Rect& row) {
    const float s = g_uiCtx.scale;
    const Rect hit = triHitRect(depth, row);
    return squareIconRect(hit.pos.x + hit.size.x * 0.5f, row.pos.y + row.size.y * 0.5f, kTri * s);
}
inline Rect rowIconRect(int depth, const Rect& row) {
    const float s = g_uiCtx.scale;
    return squareIconRect(row.pos.x + (kPadX + (float)depth * kIndent + kTriZone + kGap + kIcon * 0.5f) * s,
                          row.pos.y + row.size.y * 0.5f, kIcon * s);
}
inline Rect rowTextRect(int depth, const Rect& row) {
    const float s = g_uiCtx.scale;
    const float x = row.pos.x + (kPadX + (float)depth * kIndent + kTriZone + kGap + kIcon + kGap) * s;
    const float right = row.pos.x + row.size.x - (kPadX + kBtnBox + kGap) * s;
    return Rect(Vec2(x, row.pos.y), Vec2(std::max(1.0f, right - x), row.size.y));
}
inline Rect rowBtnRect(const Rect& row) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(row.pos.x + row.size.x - (kPadX + kBtnBox) * s,
                     row.pos.y + (kRowH - kBtnBox) * 0.5f * s),
                Vec2(kBtnBox * s, kBtnBox * s));
}
// 行是否是「有子」的父行（下一行更深 = 有子）
inline bool isParent(const State& st, int i) {
    return i + 1 < (int)st.rows.size() && st.rows[(size_t)i + 1].depth > st.rows[(size_t)i].depth;
}

// 可见性：只受折叠影响（隐藏的行**仍然显示**，只是变灰+行尾换成闭眼图标）
inline void visibleFlags(const State& st, std::vector<char>& out) {
    out.assign(st.rows.size(), 1);
    std::vector<int> hideStack;          // 正在折叠的父行深度
    for (int i = 0; i < (int)st.rows.size(); i++) {
        const int d = st.rows[(size_t)i].depth;
        while (!hideStack.empty() && d <= hideStack.back()) hideStack.pop_back();
        if (!hideStack.empty()) { out[(size_t)i] = 0; continue; }
        const bool folded = (i < (int)st.collapsed.size()) && st.collapsed[(size_t)i];
        if (folded && isParent(st, i)) hideStack.push_back(d);
    }
}

// 变灰标记：自己隐藏 或 祖先隐藏 → 文字/图标整体压暗（用户口径「子级字体集体变灰」）
inline void dimFlags(const State& st, std::vector<char>& out) {
    out.assign(st.rows.size(), 0);
    std::vector<int> hidStack;
    for (int i = 0; i < (int)st.rows.size(); i++) {
        const int d = st.rows[(size_t)i].depth;
        while (!hidStack.empty() && d <= hidStack.back()) hidStack.pop_back();
        const bool self = (i < (int)st.hidden.size()) && st.hidden[(size_t)i];
        if (!hidStack.empty() || self) out[(size_t)i] = 1;
        if (self) hidStack.push_back(d);
    }
}

// 第 target 行的矩形（按当前滚动量算；渲染 / 命中 / 行菜单锚点共用这一份）
inline bool findRowRect(const State& st, const Rect& list, float scrollY, int target, Rect& out) {
    std::vector<char> vis;
    visibleFlags(st, vis);
    int vi = 0;
    for (int i = 0; i < (int)st.rows.size(); i++) {
        if (!vis[(size_t)i]) continue;
        const Rect r = rowRect(list, vi, list.pos.y - scrollY);
        vi++;
        if (i == target) { out = r; return true; }
    }
    return false;
}

// 子树范围：返回 [first, last) 的半开区间（父行 + 其后所有更深且连续的行）
inline void subtreeRange(const State& st, int i, int& last) {
    const int d = st.rows[(size_t)i].depth;
    int j = i + 1;
    while (j < (int)st.rows.size() && st.rows[(size_t)j].depth > d) j++;
    last = j;
}

inline void drawIcon(RenderDevice* dev, const char* path, const Rect& dst,
                     float alpha, const Color& tint) {
    const ImageTex& tex = g_images.load(dev, path, 64);
    g_images.draw(dev, tex, dst, alpha, tint);
}

// ====== 行尾 ⋯ 的行菜单（隐藏/显示 · 删除 · 移动 · 复制；项都带图标） ======
inline Rect menuRect(const Rect& panel, const Rect& anchorBtn, int itemCount) {
    const float s = g_uiCtx.scale;
    const float w = kMenuW * s;
    const float h = (kMenuPad * 2.0f + kMenuItemH * (float)itemCount) * s;
    // 往左展开（⋯ 就贴着面板右边，往右会出面板）；再夹进面板可用区
    float x = anchorBtn.pos.x - kMenuGap * s - w;
    x = std::max(panel.pos.x + kPadX * s, x);
    float y = anchorBtn.pos.y;
    const float bottomLimit = panel.pos.y + panel.size.y - (kPadX + kFuncStripH + kGap) * s - h;
    y = std::min(y, bottomLimit);
    y = std::max(panel.pos.y + kHeadH * s + kMenuPad * s, y);
    return Rect(Vec2(x, y), Vec2(w, h));
}
inline Rect menuItemRect(const Rect& menu, int idx) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(menu.pos.x + kMenuPad * s,
                     menu.pos.y + (kMenuPad + kMenuItemH * (float)idx) * s),
                Vec2(std::max(1.0f, menu.size.x - 2.0f * kMenuPad * s), kMenuItemH * s));
}
inline int menuItemCountOf(const State& st) { (void)st; return kMenuItemCount; }
inline const char* menuItemLabel(const State& st, int idx) {
    switch (idx) {
        // 第 1 项跟着那一行走：没隐藏 = 隐藏；已隐藏 = 显示（同一个钮，再按就是取消）
        case 0: return (st.menuRow >= 0 && st.menuRow < (int)st.hidden.size() &&
                        st.hidden[(size_t)st.menuRow]) ? u8"显示" : u8"隐藏";
        case 1: return st.menuConfirmDel ? u8"确认删除" : u8"删除";
        case 2: return u8"移动";
        case 3: return u8"复制";
        default: return u8"编辑";
    }
}
inline const char* menuItemIcon(const State& st, int idx) {
    (void)st;
    switch (idx) {
        case 0: return kIconHidden;
        case 1: return kIconDelete;
        case 2: return kIconMove;
        case 3: return kIconCopy;
        default: return kIconEdit;
    }
}
// 隐藏 / 显示：本行 + 子树一起置位（on = true 隐藏，false 取消）
inline void setHideSubtree(State& st, int i, bool on, std::vector<char>& hidden) {
    int last = i + 1;
    subtreeRange(st, i, last);
    if ((int)hidden.size() != (int)st.rows.size()) hidden.assign(st.rows.size(), 0);
    for (int j = i; j < last; j++) hidden[(size_t)j] = on ? 1 : 0;
}
// 删除：本行 + 子树一起删（数据删，不是只藏起来）
inline void deleteSubtree(State& st, int i) {
    int last = i + 1;
    subtreeRange(st, i, last);
    st.rows.erase(st.rows.begin() + i, st.rows.begin() + last);
    auto eraseRange = [&](std::vector<char>& v) {
        if ((int)v.size() >= last) v.erase(v.begin() + i, v.begin() + last);
        else v.assign(st.rows.size(), 0);
        if ((int)v.size() != (int)st.rows.size()) v.resize(st.rows.size(), 0);
    };
    eraseRange(st.collapsed);
    eraseRange(st.hidden);
    eraseRange(st.checked);
    st.sel = -1;
}
// 复制：本行 + 子树整段复制，插到子树后面（用户口径「复制包括子再下方」）；
// 名字统一加后缀 _1（用户口径「复制不应该：昵称_1 吗」），避免与原行重名
// ====== 移动（整体搬动，子树跟着走：用户口径「注意是移动要把子也要移动」） ======
// 右上角「取消」钮（移动模式退出用，红色）
inline Rect cancelBtnRect(const Rect& head) {
    const float s = g_uiCtx.scale;
    const float h = std::min(head.size.y, kMultiH * s);
    return Rect(Vec2(head.pos.x + head.size.x - kPadX * s - kMultiW * s,
                     head.pos.y + (head.size.y - h) * 0.5f),
                Vec2(kMultiW * s, h));
}

// ====== 移动模式：绿色那棵子树 = 正在搬的源；点别的行 → 该行弹三项 ======
inline bool inMoveSubtree(const State& st, int i) {
    if (st.moveRow < 0 || i < st.moveRow) return false;
    int end = st.moveRow + 1;
    subtreeRange(st, st.moveRow, end);
    return i < end;
}
// 整块搬到 dest（dest = 原数组里的插入点），并把整块 depth 改成 newDepth
// 返回搬完之后整块的首行下标（-1 = 没动成）；渲染拿它做「落地高亮」动画
inline int moveSubtreeTo(State& st, int src, int dest, int newDepth) {
    int s1 = src + 1;
    subtreeRange(st, src, s1);
    const int n = s1 - src;
    if (src < 0 || src >= (int)st.rows.size()) return -1;
    // 落到自己子树「内部」才算无效；dest == src 是「原地只改缩进」——
    // 这正是「选下面那行、点上面那行→成为子级」的唯一插入点，不能拒
    if (dest > src && dest <= s1) return -1;
    auto ensure = [&](std::vector<char>& v) {
        if ((int)v.size() != (int)st.rows.size()) v.assign(st.rows.size(), 0);
    };
    ensure(st.collapsed); ensure(st.hidden); ensure(st.checked);
    const std::vector<Row> rowsBlock(st.rows.begin() + src, st.rows.begin() + s1);
    const std::vector<char> c1(st.collapsed.begin() + src, st.collapsed.begin() + s1);
    const std::vector<char> c2(st.hidden.begin() + src, st.hidden.begin() + s1);
    const std::vector<char> c3(st.checked.begin() + src, st.checked.begin() + s1);
    st.rows.erase(st.rows.begin() + src, st.rows.begin() + s1);
    st.collapsed.erase(st.collapsed.begin() + src, st.collapsed.begin() + s1);
    st.hidden.erase(st.hidden.begin() + src, st.hidden.begin() + s1);
    st.checked.erase(st.checked.begin() + src, st.checked.begin() + s1);
    const int ins = (dest > src) ? dest - n : dest;
    st.rows.insert(st.rows.begin() + ins, rowsBlock.begin(), rowsBlock.end());
    st.collapsed.insert(st.collapsed.begin() + ins, c1.begin(), c1.end());
    st.hidden.insert(st.hidden.begin() + ins, c2.begin(), c2.end());
    st.checked.insert(st.checked.begin() + ins, c3.begin(), c3.end());
    const int delta = newDepth - st.rows[(size_t)ins].depth;
    for (int j = ins; j < ins + n; j++) st.rows[(size_t)j].depth += delta;
    return ins;
}
// 目标行右侧弹出的小面板（三枚图标竖排）
inline Rect targetPickRect(const Rect& row, const Rect& list) {
    const float s = g_uiCtx.scale;
    const float w = kPickW * s;
    const float h = (kPickPad * 2.0f + kPickItemH * (float)kMoveIconCount) * s;
    float y = row.pos.y;
    y = std::min(y, list.pos.y + list.size.y - h);   // 别掉出列表底
    y = std::max(list.pos.y, y);
    return Rect(Vec2(row.pos.x + row.size.x - kPadX * s - w, y), Vec2(w, h));
}
inline Rect targetPickItemRect(const Rect& pop, int k) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(pop.pos.x, pop.pos.y + (kPickPad + kPickItemH * (float)k) * s),
                Vec2(pop.size.x, kPickItemH * s));
}

} // namespace detail
using namespace detail;

// ====== 改动前回调：撤销统一走文档级单一栈（modpage::wiDocUndoPush） ======
// 面板不再自存历史：每次真正改动树之前只回调一次，元素与层级树由调用方一起快照。
inline void pushUndo(State& st) {
    if (st.beforeChange) st.beforeChange(st.owner);
}

}  // namespace layerset
}  // namespace ui
