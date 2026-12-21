// ModPage_Pages.cpp：【页面】页「页面库」的卡片管理（几何 / 选择 / 改名 / 删除）
//
// 为什么单独一个文件：
//   上一版把这三件事散在渲染（画 ✕/✎/勾选框）、点击（各写一遍下标判断）、
//   渲染里顺手同步改名缓冲里 —— 结果① 选择按下标存，删一张就错位；
//   ② 改名/删除各有两个入口、两份实现；③ 卡片几何存在 State 里，三组矩形各算一遍。
//   本文件把「几何」「选择」「改名」「删除」各收成一份实现，渲染与命中只调用它们。
//
// 口径（用户 2026-12-02）：
//   - 重命名走**独立注册浮窗**（page_rename，输入框 + 取消/确定），不再是卡片行内输入条；
//   - 删除走**确认浮窗**（page_delete），删除按钮连点两次才生效；
//   - 多选：卡片常驻勾选框 + 右键菜单「多选」进入模式，工具条常驻。
#include "WinHandlers_ModPage.h"
#include "WinControls.h"
#include "UiContext.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace ui {
namespace modpage {

namespace {

// UTF-8 去首尾空白（ASCII 空格/制表/换行 + 全角空格 U+3000）；不改中间内容
std::string trimName(const std::string& in) {
    std::string s = in;
    size_t b = 0;
    while (b < s.size()) {
        if (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n') { ++b; continue; }
        if (b + 2 < s.size() && s[b] == '\xE3' && s[b + 1] == '\x80' && s[b + 2] == '\x80') { b += 3; continue; }
        break;
    }
    s.erase(0, b);
    size_t e = s.size();
    while (e > 0) {
        if (e >= 3 && s[e - 3] == '\xE3' && s[e - 2] == '\x80' && s[e - 1] == '\x80') { e -= 3; continue; }
        if (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n') { --e; continue; }
        break;
    }
    s.erase(e);
    return s;
}

}   // namespace

// ============================================================
// 几何：卡片内部四块 + 标题行工具条（渲染 / 命中 / 悬停三处共用）
// ============================================================
WIPageCardBox wiPageCardBox(const Rect& cardRect) {
    const float s = g_uiCtx.scale;
    WIPageCardBox b;
    b.card = cardRect;

    const float in = 6.0f * s;   // 封面内缩
    b.cover = Rect(Vec2(cardRect.pos.x + in, cardRect.pos.y + in),
                   Vec2(std::max(1.0f, cardRect.size.x - in * 2.0f),
                        std::max(1.0f, cardRect.size.y - in * 2.0f)));

    const float chk = 18.0f * s;
    b.chk = Rect(Vec2(cardRect.pos.x + 5.0f * s, cardRect.pos.y + 5.0f * s), Vec2(chk, chk));

    const float more = 22.0f * s;
    b.more = Rect(Vec2(cardRect.pos.x + cardRect.size.x - 5.0f * s - more,
                       cardRect.pos.y + 5.0f * s), Vec2(more, more));

    b.name = Rect(Vec2(cardRect.pos.x, cardRect.pos.y + cardRect.size.y + 4.0f * s),
                  Vec2(cardRect.size.x, kItemLblH * s));
    return b;
}

// 多选工具条：固定在左栏（类型标签那一列）左下角，竖向堆叠、底对齐。
// 用户 2026-12-09：「多项移动到左下角」——挪出标题行后标题不用再让位，
// 也彻底消掉「多选按钮压住标题文字」那类重叠。传入的是左栏矩形 itemSideRect(area)。
WIPageBar wiPageBarBox(const Rect& side, int selCount, bool multi) {
    const float s = g_uiCtx.scale;
    const float bh = 26.0f * s, gap = 6.0f * s;
    const float bw = std::max(0.0f, side.size.x - 12.0f * s);
    const float x = side.pos.x + 6.0f * s;
    // fromBottom：0 = 最底那枚；1 = 叠在它上面
    auto at = [&](int fromBottom) {
        return Rect(Vec2(x, side.pos.y + side.size.y - 6.0f * s
                              - (float)(fromBottom + 1) * bh - (float)fromBottom * gap),
                    Vec2(bw, bh));
    };

    WIPageBar b;
    if (!multi) {
        b.multi = at(0);
        b.hasMulti = true;
        return b;
    }
    // 由下往上：完成 → 删除选中(N)（没选中就不出这枚）
    b.done = at(0);
    b.hasDone = true;
    if (selCount > 0) {
        b.del = at(1);
        b.hasDel = true;
    }
    return b;
}

// ============================================================
// 选择：集合按页面 id，增删都按 id 找（下标漂移与这里无关）
// ============================================================
bool wiPageSelHas(const State& st, const std::string& id) {
    return std::find(st.wiPageSel.begin(), st.wiPageSel.end(), id) != st.wiPageSel.end();
}

void wiPageSelToggle(State& st, const std::string& id) {
    if (id.empty()) return;
    auto it = std::find(st.wiPageSel.begin(), st.wiPageSel.end(), id);
    if (it == st.wiPageSel.end()) st.wiPageSel.push_back(id);
    else                          st.wiPageSel.erase(it);
    st.wiPageMulti = true;                 // 勾一下就进多选模式：工具条出现，用户不用再找入口
                                           //（退出模式只走「完成」/ 切分类，不因为勾满/勾空自动弹走）
}

void wiPageSelClear(State& st) {
    st.wiPageSel.clear();
    st.wiPageMulti = false;
    st.wiPageBarHover = -1;
}

void wiPageSelPrune(State& st) {
    std::vector<std::string> keep;
    keep.reserve(st.wiPageSel.size());
    for (const std::string& id : st.wiPageSel)
        if (wiPageFind(st, id)) keep.push_back(id);
    st.wiPageSel.swap(keep);
    if (st.wiPageSel.empty()) st.wiPageMulti = false;
}

int wiPageSelCount(const State& st) {
    int n = 0;
    for (const std::string& id : st.wiPageSel)
        if (wiPageFind(st, id)) ++n;
    return n;
}

std::vector<std::string> wiPageSelIds(const State& st) {
    std::vector<std::string> out;
    out.reserve(st.wiPageSel.size());
    for (const std::string& id : st.wiPageSel)
        if (wiPageFind(st, id)) out.push_back(id);
    return out;
}

const State::WIPageEntry* wiPageFind(const State& st, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const State::WIPageEntry& p : st.wiPageList)
        if (p.id == id) return &p;
    return nullptr;
}


// ============================================================
// UI ID：每页一个主 id（.mod 文件名 / index.txt / Lua 表键共用）
//   用户口径（2026-12-02）：「一串数字+英文、有规律」，显示是十进制数字，32 位存储：
//      <分类前缀> + "i_" + 32 位无符号序号（十进制书写，1..4294967295）
//      悬浮窗：float_i_1 / float_i_2 …
//   序号是 32 位 uint（存储用 32 位），显示不写二进制、不补前导零。
//   分类前缀留表：以后加底页/其它分类各给一段，别把类别塞进序号里。
//   子 id（页内每个按钮/元素的 id）另算，建元素时按「主 id + 序号」派生。
// ============================================================
namespace {

// 分类前缀（页面库的分类；【页面】页目前只有「悬浮窗」）
std::string pageIdPrefix() { return std::string("float"); }

constexpr unsigned int kIdSerialMax = 0xFFFFFFFFu;   // 32 位无符号上限

}   // namespace


bool wiPageIdTaken(const State& st, const std::string& id) {
    if (id.empty()) return false;
    for (const State::WIPageEntry& p : st.wiPageList)
        if (p.id == id) return true;
    return false;
}

std::string wiPagesNewId(const State& st) {
    const std::string prefix = pageIdPrefix() + "_i_";   // float_i_<十进制序号>
    for (unsigned int n = 1; n != 0u; ++n) {             // 1..2^32-1（32 位无符号）
        const std::string id = prefix + std::to_string(n);
        if (!wiPageIdTaken(st, id)) return id;
    }
    return std::string(prefix) + std::to_string(kIdSerialMax);   // 理论上到不了：32 位用完
}

// 主 id 里的十进制序号 → uint32（命名、建页提示用；不是 id 本身）
unsigned int wiPageIdSerial(const std::string& id) {
    const std::string head = pageIdPrefix() + "_i_";
    if (id.rfind(head, 0) != 0 || id.size() <= head.size()) return 0u;
    unsigned long long v = std::strtoull(id.c_str() + head.size(), nullptr, 10);
    return (v > kIdSerialMax) ? kIdSerialMax : (unsigned int)v;
}

// 是否已经是新格式（分类前缀 + i_ + 十进制数字）：旧档 page_1 这类返回 false → 读档时迁移
bool wiPageIdIsNewFormat(const std::string& id) {
    const std::string head = pageIdPrefix() + "_i_";
    if (id.rfind(head, 0) != 0) return false;
    const size_t n = id.size() - head.size();
    if (n < 1 || n > 10) return false;
    for (size_t i = head.size(); i < id.size(); ++i)
        if (id[i] < '0' || id[i] > '9') return false;
    const unsigned int v = wiPageIdSerial(id);
    return v >= 1u && v <= kIdSerialMax;
}

// 元素 id（子 id）：<页面主id>_<元素稳定序号>。页面还没落盘时退回 "elem_<序号>"。
std::string wiElemUiId(const std::string& pageId, int elemSeq) {
    if (pageId.empty()) return std::string("elem_") + std::to_string(elemSeq);
    return pageId + "_" + std::to_string(elemSeq);
}


// ============================================================
// 改名：空名 / 重名挡掉；成功只动名字与 index.txt（.mod 文件名是 id，不用改）
// ============================================================
bool wiPagesRename(State& st, const std::string& id, const std::string& rawName, std::string& err) {
    const std::string name = trimName(rawName);
    if (name.empty()) {
        err = u8"名称不能为空";
        return false;
    }
    if (name.size() > 96) {
        err = u8"名称太长（最多 32 个汉字）";
        return false;
    }
    if (!wiPageFind(st, id)) {
        err = u8"这个页面已经不存在了";
        return false;
    }
    for (const State::WIPageEntry& p : st.wiPageList) {
        if (p.id != id && p.name == name) {
            err = u8"已有同名页面，换一个名字";
            return false;
        }
    }
    for (State::WIPageEntry& p : st.wiPageList) {
        if (p.id == id) { p.name = name; break; }
    }
    wiPagesSaveIndex(st);
    return true;
}

// ============================================================
// 复制一份：整页图层原样复制成一个新页（新 id / 原名 +「副本」），
//   ① 生成新 id（wiPagesNewId，避开已占用）；② 图层值拷贝进 wiPages[新 id]；
//   ③ 条目追加进 wiPageList；④ 落盘新页 .mod + .lua，写 index.txt。
// ============================================================
std::string wiPagesDuplicate(State& st, const std::string& id) {
    const State::WIPageEntry* src = wiPageFind(st, id);
    if (!src) return std::string();
    const auto it = st.wiPages.find(id);
    if (it == st.wiPages.end()) return std::string();

    const std::string nid = wiPagesNewId(st);
    if (nid.empty()) return std::string();

    // 子元素 id 是「主 id + 稳定序号」运行时派生（wiElemUiId），图层里只存整数序号，
    // 复制后仍用同一套整数序号 → 新页的父子引用（parentId / 分割线绑定）原样成立。
    const std::string nname = src->name + u8" 副本";
    st.wiPages[nid] = it->second;              // 值拷贝（res 等瞬态字段随开页重算，不存档）
    st.wiPageList.push_back({ nid, nname, src->icon });

    wiPagesSaveOne(st, nid);                    // 新页 .mod + 契约 .lua
    wiPagesSaveIndex(st);                       // index.txt
    return nid;
}

// ============================================================
// 删除：单一实现（单个 / 多选都走这里）
//   ① 正在编辑的页先退出（删就是要删掉，不落盘）；
//   ② 内存页面表 + .mod 文件一起删；
//   ③ 页面列表按 id 剔除（不按下标）；
//   ④ 写 index.txt，清掉已删 id 的选择，收掉多选模式。
// ============================================================
int wiPagesDeleteByIds(State& st, const std::vector<std::string>& ids) {
    int n = 0;
    for (const std::string& id : ids) {
        if (id.empty()) continue;
        if (!wiPageFind(st, id)) continue;

        if (st.wiLayerOwner == id) {
            // 与「离开布局页」同一套收尾（见 ModPage_Interact.cpp 的【编写】分支）
            st.wiLayerOwner.clear();
            st.wiLayers.clear();
            st.wiEditId.clear();
            st.wiEditRoots.clear();
            st.wiGizSel = -1;
            st.wiGiz = 0;
            st.wiLayerPick = -1;
            st.layerDrop.open = false;
            layerset::resetRows(st.layerDrop);
            st.drag = -1;
            st.hover = -1;
        }

        st.wiPages.erase(id);
        wiPagesDeleteFile(id);
        st.wiPageList.erase(std::remove_if(st.wiPageList.begin(), st.wiPageList.end(),
                                           [&](const State::WIPageEntry& p) { return p.id == id; }),
                            st.wiPageList.end());
        ++n;
    }

    if (n > 0) {
        wiPagesSaveIndex(st);
        wiPageSelPrune(st);
        st.wiPageHover = -1;
        st.wiPageHoverPart = 0;
        st.wiPageBarHover = -1;
    }
    return n;
}

}   // namespace modpage
}   // namespace ui
