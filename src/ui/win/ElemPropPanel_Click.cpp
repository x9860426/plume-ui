// 元素属性面板：点击交互（clickDrop）
// 从 ElemPropPanel.cpp 拆出（纯搬家，函数体逐字一致）。
#include "ElemPropPanel_Internal.h"
#include "core/Num.h"

namespace ui {
namespace elemp {

// ============================================================
// 命中分派：一层一个控件族（顺序即行为 —— 上一族吃掉就不再往下问）
//   每个函数只回答「这一族的 id 我吃不吃」；不是自己那一族就 return false，交给下一族。
// ============================================================

// 加减钮：按下立刻变一步；同时向系统申请「拖动改值」（按住左右拖 = 连续步进）
static bool clickHitStepper(State& st, int i, const Vec2& m) {
    if (isStepCtl(st.hitId[i])) {
        // 加减钮：按下立刻变一步；同时向系统申请「拖动改值」（按住左右拖 = 连续步进）
        const int ctl = st.hitId[i];
        stepAdd(st, stepFieldOf(ctl), stepDirOf(ctl));
        st.stepCtl = ctl;
        wctl::stepperDragBegin(st.stepDrag, m.x);
        return true;
    }
    return false;
}

// 按钮「图标」行的【选…】：打开图标悬浮窗（元件 / 矢量图），选中写回
static bool clickHitButtonIcon(State& st, int i) {
    // ---- 按钮「图标」行的【选…】：打开**图标悬浮窗**（元件 / 矢量图），选中写回 ----
    if (st.hitId[i] == kCtlBtnIconPick) {
        if (g_winMgr.textInput().focused(st.paramEdit))
            g_winMgr.textInput().releaseFocus(st.paramEdit);
        st.paramEditRow = -1;
        st.paramEditItem = -1;
        st.paramEditField = 0;
        st.iconPickKind = 1;                  // 1 = 按钮：写 `图标|文本` 前半段
        st.iconPickRow = -1;
        st.iconPickItem = -1;
        st.wantIconPick = true;
        return true;
    }
    return false;
}

// 窗口按钮行：上「系统预设」(kCtlWbPresetBase)，下「自定义」(kCtlWbBase)
static bool clickHitWbRow(WindowInstance& win, State& st, int i) {
    // ---- 窗口按钮行：上「系统预设」(kCtlWbPresetBase)，下「自定义」(kCtlWbBase) ----
    // 名称(输入) / 图标(选 png) / 停留色(调色板) / -（删） / 启用禁用（开关）
    const bool inWbCustom = (st.hitId[i] >= kCtlWbBase && st.hitId[i] < kCtlWbBase + 800);
    const bool inWbPreset = (st.hitId[i] >= kCtlWbPresetBase && st.hitId[i] < kCtlWbPresetBase + 100);
    if (inWbCustom || inWbPreset) {
        const int nn = wctl::paramRowCount(st.v.tpl);
        const wctl::ParamRow* pp = wctl::paramRows(st.v.tpl);
        int rowIdx = -1;
        for (int r2 = 0; r2 < nn; r2++)
            if (pp && pp[r2].id == wctl::P_WB_BTNS) { rowIdx = r2; break; }
        if (rowIdx < 0) return true;
        auto readItems = [&]() {
            std::vector<std::string> its;
            if (const std::string* pv = st.v.params.str(wctl::P_WB_BTNS))
                wctl::splitList(*pv, its, false);
            return its;
        };
        auto writeItems = [&](const std::vector<std::string>& its) {
            st.v.params.setStr(wctl::P_WB_BTNS,
                               its.empty() ? std::string() : wctl::joinList(its));
            st.dirty = true;
        };
        auto commitAt = [&](const std::vector<std::string>& its, int idx, const WbF& nf) {
            std::vector<std::string> out = its;
            while ((int)out.size() <= idx) out.push_back(std::string());
            out[(size_t)idx] = wbJoin(nf);
            writeItems(out);
        };
        int k = -1, part = 0;
        if (inWbPreset) {
            static const char* const kPK[3] = { "close", "min", "max" };
            static const char* const kPN[3] = { u8"关闭", u8"最小化", u8"最大化" };
            const int rel = st.hitId[i] - kCtlWbPresetBase;
            const int p = rel / 10;
            part = rel % 10;
            if (p < 0 || p > 2) return true;
            // 预设是**固定存在**的三颗：参数里没存过就先补一条默认（启用、chrome 色）
            std::vector<std::string> its = readItems();
            for (int q = 0; q < (int)its.size(); q++) {
                WbF t;
                wbParse(its[(size_t)q], t);
                if (wbKeyOfName(t.icon) == kPK[p]) { k = q; break; }
            }
            if (k < 0) {
                its.push_back(std::string(kPN[p]) + "||||1");
                k = (int)its.size() - 1;
                writeItems(its);
            }
        } else {
            const int rel = st.hitId[i] - kCtlWbBase;
            k = rel / 10;
            part = rel % 10;
        }
        std::vector<std::string> items = readItems();
        // 系统预设：图标固定、名字固定、不可删 —— 只认「停留颜色」和「启用/禁用」
        if (inWbPreset && part != 3 && part != 7) return true;
        if (part == 5) {                       // 「-」删掉这一颗
            if (k >= 0 && k < (int)items.size()) {
                items.erase(items.begin() + k);
                st.v.params.setStr(wctl::P_WB_BTNS,
                                   items.empty() ? std::string() : wctl::joinList(items));
                st.dirty = true;
            }
            return true;
        }
        WbF f;
        if (k < (int)items.size()) wbParse(items[(size_t)k], f);
        if (part == 2) {                       // 图标：打开**图标悬浮窗**（元件 / 矢量图）挑一张
            // 与按钮、分段/页签同一套入口：不在面板里弹系统选图框（用户口径 2026-12-06）。
            st.iconPickKind = 3;               // 3 = 窗口按钮这一颗的图标 → wbWriteIcon
            st.iconPickWbK = k;
            st.wantIconPick = true;
            return true;
        }
        if (part == 3) {                       // 停留颜色（色块）→ 系统调色板
            ThemeColors& th = currentColors();
            // 默认值与色块显示同一套：关闭 = 红，其余 = accent
            const Color dft = (wbKeyOfName(f.icon) == "close")
                ? Color(0xFF / 255.0f, 0x6B / 255.0f, 0x6B / 255.0f, 220.0f / 255.0f)
                : Color(th.accent.r, th.accent.g, th.accent.b, 220.0f / 255.0f);
            st.paramColorPick = f.hh ? f.hv : dft;
            st.paramColorRole = 0;
            st.wbRow = rowIdx;
            st.wbItem = k;
            st.wbField = 2;                    // 写回第 3 段（停留色；1 = 底、2 = 停留、3 = 图标色）
            st.colorTarget = 4;
            st.wantColorPicker = true;
            return true;
        }
        if (part == 7) {                       // 「启用 / 禁用」：这颗按钮生效 / 不生效
            f.on = !f.on;
            commitAt(items, k, f);
            return true;
        }
        if (part == 1) {                       // 名称：系统文本输入（只改这一颗的名字）
            g_winMgr.textInput().releaseFocus(st.numEdit);
            if (g_winMgr.textInput().focused(st.paramEdit))
                g_winMgr.textInput().releaseFocus(st.paramEdit);
            st.paramEditRow = rowIdx;
            st.paramEditItem = -(1000 + k);
            st.paramEdit.placeholder = u8"名称（关闭 / 最小化 / 最大化，或自定义）";
            st.paramEdit.maxBytes = 40;
            st.paramEdit.multiline = false;
            st.paramEdit.buf = f.icon;
            st.paramEdit.orig = st.paramEdit.buf;
            st.paramEdit.onCommit = [&st, k](const std::string& txt) {
                std::vector<std::string> its;
                if (const std::string* pv = st.v.params.str(wctl::P_WB_BTNS))
                    wctl::splitList(*pv, its, false);
                while ((int)its.size() <= k) its.push_back(std::string());
                WbF nf;
                wbParse(its[(size_t)k], nf);
                const std::string nm = wbTrim(txt);
                nf.icon = nm.empty() ? std::string(u8"新按钮") : nm;
                its[(size_t)k] = wbJoin(nf);
                st.v.params.setStr(wctl::P_WB_BTNS, wctl::joinList(its));
                st.paramEditRow = -1;
                st.paramEditItem = -1;
                st.dirty = true;
            };
            g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.paramEdit);
            return true;
        }
        return true;
    }
    return false;
}

// 分段/页签的槽位卡片（图标+文本 / 常态·停留·选中·字色 / 透明度）
static bool clickHitSegSlot(WindowInstance& win, State& st, int i) {
    // ---- 分段/页签的槽位卡片（图标+文本 / 常态·停留·选中·字色 / 透明度）----
    if (st.hitId[i] >= kCtlSegSlotBase && st.hitId[i] < kCtlSegSlotBase + 8000) {
        const int rel0 = st.hitId[i] - kCtlSegSlotBase;
        const int rowIdx = rel0 / 400, k = (rel0 % 400) / 10, part = rel0 % 10;
        const int nn0 = wctl::paramRowCount(st.v.tpl);
        const wctl::ParamRow* pp0 = wctl::paramRows(st.v.tpl);
        if (pp0 && rowIdx >= 0 && rowIdx < nn0 && pp0[rowIdx].id == wctl::P_SEG_LABELS) {
            std::vector<std::string> items0;
            if (const std::string* cur0 = st.v.params.str(wctl::P_SEG_LABELS))
                wctl::splitList(*cur0, items0, true);
            if (k >= 0 && k < (int)std::max(items0.size(),
                                            (size_t)std::min(32, std::max(2,
                                                (int)st.v.params.num(wctl::P_SEGS, 3.0f))))) {
                // 这一格 = 图标|文本|常态|停留|选中|字色|透明度（wctl::segSlotParse 归一）
                // **空卡（k 已经超过已有槽位数）不能去读 items0[k]** —— 越界读会崩，
                // 空卡按「全空 7 段」处理，写回时再把它补出来。
                std::vector<std::string> sf;
                if (k < (int)items0.size()) wctl::segSlotParse(items0[(size_t)k], sf);
                else sf.assign((size_t)wctl::kSegFieldN, std::string());
                // 写回这一格（别的格原样不动；颜色一律写 `#RRGGBB-A`，绝不带逗号）
                auto writeSlot = [&st, k, sf](const std::vector<std::string>& nsf) {
                    std::vector<std::string> all;
                    if (const std::string* cv = st.v.params.str(wctl::P_SEG_LABELS))
                        wctl::splitList(*cv, all, true);
                    while ((int)all.size() <= k) all.push_back(std::string());   // 空位置也补出来
                    all[(size_t)k] = wctl::segSlotJoin(nsf);
                    st.v.params.setStr(wctl::P_SEG_LABELS, wctl::joinList(all));
                    st.dirty = true;
                };
                if (part == 0 || part == 5 || part == 7) {
                    // 文本 / 这一格透明度 / 图标：都走系统文本输入（paramEditField 区分写的哪一格）
                    if (st.paramEditRow == rowIdx && st.paramEditItem == k &&
                        st.paramEditField == part && g_winMgr.textInput().focused(st.paramEdit)) {
                        g_winMgr.textInput().releaseFocus(st.paramEdit);
                    } else {
                        g_winMgr.textInput().releaseFocus(st.numEdit);
                        g_winMgr.textInput().releaseFocus(st.paramEdit);
                        st.paramEditRow = rowIdx;
                        st.paramEditItem = k;
                        st.paramEditField = part;
                        st.paramEdit.maxBytes = (part == 5) ? 3 : 160;
                        st.paramEdit.multiline = false;
                        if (part == 5) {
                            st.paramEdit.placeholder = u8"0..100";
                            st.paramEdit.buf = sf[6].empty() ? std::string("100") : sf[6];
                        } else if (part == 7) {
                            st.paramEdit.placeholder = u8"图标：png 路径或内置键（ball/close/pin…）";
                            st.paramEdit.buf = sf[0];
                        } else {
                            st.paramEdit.placeholder = u8"这一段的文本";
                            st.paramEdit.buf = sf[1];
                        }
                        st.paramEdit.orig = st.paramEdit.buf;
                        st.paramEdit.onCommit = [&st, k, part, writeSlot](const std::string& txt) {
                            std::vector<std::string> nsf;
                            if (const std::string* cv = st.v.params.str(wctl::P_SEG_LABELS)) {
                                std::vector<std::string> all;
                                wctl::splitList(*cv, all, true);
                                if (k >= 0 && k < (int)all.size())
                                    wctl::segSlotParse(all[(size_t)k], nsf);
                            }
                            if ((int)nsf.size() < wctl::kSegFieldN)
                                nsf.assign((size_t)wctl::kSegFieldN, std::string());
                            if (part == 5) {
                                int v = ui::parseIntOr(txt);
                                v = std::min(100, std::max(0, v));
                                nsf[6] = std::to_string(v);
                            } else if (part == 7) {
                                std::string ic = txt;
                                while (!ic.empty() && (ic.front() == ' ' || ic.front() == '\t')) ic.erase(0, 1);
                                while (!ic.empty() && (ic.back() == ' ' || ic.back() == '\t')) ic.pop_back();
                                nsf[0] = ic;
                            } else {
                                nsf[1] = txt;
                            }
                            writeSlot(nsf);
                            st.paramEditRow = -1;
                            st.paramEditItem = -1;
                            st.paramEditField = 0;
                        };
                        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.paramEdit);
                    }
                    return true;
                }
                if (part == 8) {
                    // 【选…】打开素材面板，挑中的图直接写进这一格的图标（不新建元素）
                    if (st.paramEditRow == rowIdx && st.paramEditItem == k &&
                        g_winMgr.textInput().focused(st.paramEdit))
                        g_winMgr.textInput().releaseFocus(st.paramEdit);
                    st.paramEditRow = -1;
                    st.paramEditItem = -1;
                    st.paramEditField = 0;
                    st.iconPickRow = rowIdx;
                    st.iconPickItem = k;
                    st.iconPickKind = 0;             // 写回：分段/页签这一格的图标
                    st.wantIconPick = true;          // 模组页据此打开素材面板（不落块，只取图标）
                    return true;
                }
                if (part >= 1 && part <= 4) {
                    // 「每段专属」模式：常态 / 停留 / 选中 / 字色 开系统调色板（回写走 colorTarget = 6）
                    // 字段下标 = 部件号 + 1（部件 1..4 → sf[2..5]）
                    st.segRow = rowIdx;
                    st.segItem = k;
                    st.segField = part + 1;
                    int tok = 0;
                    Color rgb(1, 1, 1, 1);
                    const bool has = wctl::colorParamRead(&sf[(size_t)(part + 1)], tok, rgb);
                    ThemeColors& tc = currentColors();
                    st.paramColorPick = has ? ((tok > 0) ? ColorItemValue(tok - 1) : rgb)
                                            : (part == 1 ? Color(tc.tabBg.r, tc.tabBg.g, tc.tabBg.b, 1.0f)
                                             : part == 2 ? Color(tc.btnHover1.r, tc.btnHover1.g, tc.btnHover1.b, 1.0f)
                                             : part == 3 ? Color(tc.accent.r, tc.accent.g, tc.accent.b, 1.0f)
                                                         : Color(tc.text.r, tc.text.g, tc.text.b, 1.0f));
                    st.paramColorRole = tok;
                    st.colorTarget = 6;
                    st.wantColorPicker = true;
                    return true;
                }
                if (part == 6) {
                    // 删掉这一格（后面的段不前移，末尾空槽收掉）
                    // 空卡没有可删的数据：直接当无事发生，绝不 erase 到 end 之后
                    if (k >= (int)items0.size()) return true;
                    if (st.paramEditRow == rowIdx && st.paramEditItem == k &&
                        g_winMgr.textInput().focused(st.paramEdit))
                        g_winMgr.textInput().releaseFocus(st.paramEdit);
                    items0.erase(items0.begin() + k);
                    while (!items0.empty() && items0.back().empty()) items0.pop_back();
                    st.v.params.setStr(wctl::P_SEG_LABELS,
                                       items0.empty() ? std::string() : wctl::joinList(items0));
                    st.paramEditRow = -1;
                    st.paramEditItem = -1;
                    st.paramEditField = 0;
                    st.dirty = true;
                    return true;
                }
            }
            return true;
        }
    }
    return false;
}

// 列表型参数（选项 / 各段文字）：一项一行的命中（编辑该项 / 删除该项 / 追加）
static bool clickHitListItem(WindowInstance& win, State& st, int i) {
    // ---- 列表型参数（选项 / 各段文字）：一项一行的命中（编辑该项 / 删除该项 / 追加）----
    // 这里只按「表行 + 项下标」动作，不认识控件（新控件加表即可，此处不动）
    if (st.hitId[i] >= kCtlListItemBase && st.hitId[i] < kCtlListItemBase + 2400) {
        const int rel = st.hitId[i] - kCtlListItemBase;
        const int rowIdx = rel / 80, sub = rel % 80;
        const int nn = wctl::paramRowCount(st.v.tpl);
        const wctl::ParamRow* pp = wctl::paramRows(st.v.tpl);
        if (pp && rowIdx >= 0 && rowIdx < nn) {
            const wctl::ParamRow& R = pp[rowIdx];
            std::vector<std::string> items;
            if (const std::string* cur = st.v.params.str(R.id))
                wctl::splitList(*cur, items, R.id == wctl::P_SEG_LABELS);
            int subEff = sub;
            // 空的分段/页签槽位列表：一个「空槽」在逗号串里表达不出来（空串 = 没有列表），
            // 所以点「＋」不追加数据，直接开写第 0 项（等价于「开始写第一段的文字」）
            const bool firstSlotEdit = (subEff == 78) &&
                                       R.id == wctl::P_SEG_LABELS && items.empty();
            if (firstSlotEdit) {
                subEff = 0;
            } else if (subEff == 78) {
                // 追加一项：下拉选项最多 32 项；「各段文字」的槽数 = 段数，不许超过
                int cap = 32;
                if (R.id == wctl::P_SEG_LABELS) {
                    int segs = (int)st.v.params.num(wctl::P_SEGS, 3.0f);
                    cap = std::min(32, std::max(2, segs));
                }
                if ((int)items.size() < cap) {
                    // 窗口按钮：追加的是**一颗真能编辑的按钮**（名称|底|停留|图标色|png|启动）
                    if (R.id == wctl::P_WB_BTNS) {
                        items.push_back(std::string(u8"新按钮||||1"));
                    } else if (R.id == wctl::P_SEG_LABELS) {
                        // 分段/页签：追加的是**一个空槽**（不许塞「选项N」冒充一颗真选项 ——
                        // 画板上没写字的格子不绘制，用户自己点进去写文字）
                        items.push_back(std::string());
                    } else {
                        items.push_back(std::string(u8"选项") +
                                        std::to_string((int)items.size() + 1));
                    }
                    st.v.params.setStr(R.id, wctl::joinList(items));
                    st.dirty = true;
                }
                return true;
            }
            const int k = subEff / 2, part = subEff % 2;
            if (part == 1) {
                // 「−」：分段/页签的清空这一槽（槽位不动，后面的段不许前移）；
                // 下拉选项才是真删这一项（删空即回到脚本注册态）
                const bool slotRow = (R.id == wctl::P_SEG_LABELS);
                if (k >= 0 && k < (int)items.size()) {
                    if (st.paramEditRow == rowIdx && st.paramEditItem == k &&
                        g_winMgr.textInput().focused(st.paramEdit))
                        g_winMgr.textInput().releaseFocus(st.paramEdit);
                    if (slotRow) {
                        items[(size_t)k].clear();
                        while (!items.empty() && items.back().empty()) items.pop_back();
                    } else {
                        items.erase(items.begin() + k);
                    }
                    st.v.params.setStr(R.id, items.empty() ? std::string()
                                                          : wctl::joinList(items));
                    st.paramEditRow = -1;
                    st.paramEditItem = -1;
                    st.dirty = true;
                }
                return true;
            }
            // 该项文字：走系统文本输入（只改这一项）
            if (st.paramEditRow == rowIdx && st.paramEditItem == k &&
                g_winMgr.textInput().focused(st.paramEdit)) {
                g_winMgr.textInput().releaseFocus(st.paramEdit);
            } else {
                g_winMgr.textInput().releaseFocus(st.numEdit);
                g_winMgr.textInput().releaseFocus(st.paramEdit);
                st.paramEditRow = rowIdx;
                st.paramEditItem = k;
                st.paramEditField = 0;      // 老列表路径编辑的是「这一项的文字」，不是透明度
                st.paramEdit.placeholder = u8"这一项的显示文字";
                st.paramEdit.maxBytes = 120;
                st.paramEdit.multiline = false;
                st.paramEdit.buf = (k < (int)items.size()) ? items[(size_t)k] : std::string();
                st.paramEdit.orig = st.paramEdit.buf;
                const bool keepSlot = (R.id == wctl::P_SEG_LABELS);   // 分段/页签按槽位存，空槽不塌位
                st.paramEdit.onCommit = [&st, rowIdx, k, keepSlot](const std::string& txt) {
                    const int nn2 = wctl::paramRowCount(st.v.tpl);
                    const wctl::ParamRow* pp2 = wctl::paramRows(st.v.tpl);
                    if (!pp2 || rowIdx < 0 || rowIdx >= nn2) return;
                    std::vector<std::string> its;
                    if (const std::string* cv = st.v.params.str(pp2[rowIdx].id))
                        wctl::splitList(*cv, its, keepSlot);
                    // 槽位模式：中间的空槽不许塌，只在末尾收掉（绘制侧按槽位回落默认文字）
                    while ((int)its.size() <= k) its.push_back(std::string());
                    its[(size_t)k] = txt;
                    if (!keepSlot)
                        while (!its.empty() && its.back().empty()) its.pop_back();
                    st.v.params.setStr(pp2[rowIdx].id, its.empty() ? std::string()
                                                                  : wctl::joinList(its));
                    st.paramEditRow = -1;
                    st.paramEditItem = -1;
                    st.dirty = true;
                };
                g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.paramEdit);
                // 光标落行尾（requestFocus 已置尾），不按旧矩形定位——列项框不等同单值框
            }
            return true;
        }
    }
    return false;
}

// 专属参数页（表驱动）：命中 id = kCtlParamBase + 表行 * 10 + 部件
static bool clickHitParamRow(WindowInstance& win, State& st, int i, const Vec2& m) {
    // ---- 专属参数页（表驱动）：命中 id = kCtlParamBase + 表行 * 10 + 部件 ----
    // 这里只按「参数 id + 行类型」动作，不认识控件（新控件加表即可，此处不动）
    if (st.hitId[i] >= kCtlParamBase && st.hitId[i] < kCtlParamBase + 900) {
        const int rel = st.hitId[i] - kCtlParamBase;
        const int rowIdx = rel / 10, part = rel % 10;
        const int n = wctl::paramRowCount(st.v.tpl);
        const wctl::ParamRow* prs = wctl::paramRows(st.v.tpl);
        if (prs && rowIdx >= 0 && rowIdx < n) {
            const wctl::ParamRow& R = prs[rowIdx];
            if (R.type == wctl::PR_NUM) {
                if (part == 1) {
                    // 中间段 = 输入框（系统计数器语义）：点进去走 TextInputSystem，
                    // 提交时由 numEdit.onCommit 按「表行 + 表里的值域」落地
                    const int ctlId = st.hitId[i];
                    if (st.numFieldCtl == ctlId && g_winMgr.textInput().focused(st.numEdit)) {
                        g_winMgr.textInput().releaseFocus(st.numEdit);
                    } else {
                        char buf[32];
                        snprintf(buf, sizeof(buf), "%.0f", paramNumValue(st, R));
                        st.numFieldCtl = ctlId;
                        st.numEdit.buf = buf;
                        st.numEdit.maxBytes = 8;
                        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.numEdit);
                        g_winMgr.textInput().placeCaret(st.numEdit, st.hit[i], m.x);
                    }
                    return true;
                }
                // 两侧按钮：点一下走一步，同时申请系统的「拖动改值」——按住左右拖 = 连续步进
                const float stp = (R.step > 0.0f ? R.step : 1.0f) * ((part == 0) ? -1.0f : 1.0f);
                float cur = paramNumClamp(st, R, paramNumValue(st, R) + stp);
                paramNumWrite(st, R, cur);
                st.stepCtl = st.hitId[i];
                wctl::stepperDragBegin(st.stepDrag, m.x);

                // 只写用户正在改的那一个 id：段数变了不去动「选中段 / 各段文字」，
                // 越界由绘制侧按「出界 = 一段都不高亮」处理，面板不许替用户改别的参数
                st.dirty = true;
            } else if (R.type == wctl::PR_DROP) {
                int cur = (int)st.v.params.num(R.id, 0);
                cur = (R.opts && R.optN > 0) ? (cur + 1) % R.optN : 0;
                st.v.params.setNum(R.id, (float)cur);
                st.dirty = true;
            } else if (R.type == wctl::PR_OPT2) {
                // 两选行：点左格写 mn、点右格写 mx（渲染按 base+4 / base+5 登记命中；
                // mn >= mx 的行退回 0 / 1，与改之前一致）
                const float lo = (R.mx > R.mn) ? R.mn : 0.0f;
                const float hi = (R.mx > R.mn) ? R.mx : 1.0f;
                st.v.params.setNum(R.id, (part == 4) ? lo : hi);
                st.dirty = true;
                return true;
            } else if (R.type == wctl::PR_COLOR) {
                // 专属参数里的颜色：记下是哪一行，开系统调色板；回写见 resolve 段（colorTarget=3）
                st.paramColorRow = rowIdx;
                int tok = 0;
                Color rgb(1, 1, 1, 1);
                const bool has = wctl::colorParamRead(st.v.params.str(R.id), tok, rgb);
                // 「没设过」时的初值与面板色块 / 回写比对用同一张表（否则开调色板先看到错色）
                const Color sysDef = wctl::paramDefaultColor(R.id, st.v.tpl);
                st.paramColorPick = !has ? sysDef : (tok > 0 ? ColorItemValue(tok - 1) : rgb);
                st.paramColorRole = tok;
                st.colorTarget = 3;
                st.wantColorPicker = true;
                return true;
            } else if (R.type == wctl::PR_IMAGE) {
                // 图片 / 矢量图行【选…】：打开图标悬浮窗（元件 / 矢量图），
                // 选中写回这条参数（回写按「记住的参数 id」，不按行号 —— 行表随时可加行）
                if (g_winMgr.textInput().focused(st.paramEdit))
                    g_winMgr.textInput().releaseFocus(st.paramEdit);
                st.paramEditRow = -1;
                st.paramEditItem = -1;
                st.paramEditField = 0;
                st.iconPickKind = 4;              // 4 = 超级按钮等内容图：写 params[P_SUP_IMG]
                st.iconPickParam = R.id;
                st.iconPickRow = -1;
                st.iconPickItem = -1;
                st.wantIconPick = true;
                return true;
            } else if (R.type == wctl::PR_FONT) {
                // 字体行的下拉由 DropdownSystem 消费（命中比参数行更靠上），这里不做动作
                return true;
            } else if (R.type == wctl::PR_TOGGLE) {
                if (R.id == wctl::P_SHOW_ALPHA) {
                    // 只切显示写法（全局），元素数据不动
                    wctl::g_ctlShowAlpha = (wctl::g_ctlShowAlpha > 0) ? 0 : 1;
                    st.dirty = true;
                    return true;
                }
                st.v.params.setNum(R.id, st.v.params.num(R.id, 0) > 0.5f ? 0.0f : 1.0f);
                st.dirty = true;
            } else {
                // 单行文字参数（各段文字 / 标签 / 选中项原文）：走系统文本输入
                // （焦点 / 字符流 / 光标 / 提交都归它）；列表型的逐项编辑在上面单独一段
                if (g_winMgr.textInput().focused(st.paramEdit)) {
                    g_winMgr.textInput().releaseFocus(st.paramEdit);
                } else {
                    g_winMgr.textInput().releaseFocus(st.numEdit);
                    st.paramEditRow = rowIdx;
                    st.paramEditItem = -1;          // 整串（不是列表里的某一项）
                    st.paramEdit.placeholder = R.label;
                    st.paramEdit.maxBytes = 512;
                    st.paramEdit.multiline = false;
                    st.paramEdit.buf =
                        (R.id == wctl::P_LABEL)
                            ? st.v.text
                            : (st.v.params.str(R.id) ? *st.v.params.str(R.id) : std::string());
                    st.paramEdit.orig = st.paramEdit.buf;
                    st.paramEdit.onCommit = [&st, rowIdx](const std::string& txt) {
                        const int nn = wctl::paramRowCount(st.v.tpl);
                        const wctl::ParamRow* pp = wctl::paramRows(st.v.tpl);
                        if (!pp || rowIdx < 0 || rowIdx >= nn) return;
                        if (pp[rowIdx].id == wctl::P_LABEL) st.v.text = txt;
                        else st.v.params.setStr(pp[rowIdx].id, txt);
                        st.dirty = true;
                    };
                    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.paramEdit);
                    g_winMgr.textInput().placeCaret(st.paramEdit, st.paramBox, m.x);
                }
            }
            return true;
        }
    }
    return false;
}

// 旋转轴心九点
static bool clickHitPivot(State& st, int i) {
    if (st.hitId[i] >= kCtlPiv0 && st.hitId[i] <= kCtlPiv8) {
        st.v.rotPivot = st.hitId[i] - kCtlPiv0;   // 旋转轴心九点
        st.dirty = true;
        return true;
    }
    return false;
}

// 锚点（3×3 用 0..8、5×5 用 0..24，同一段 id）
static bool clickHitAnchor(State& st, int i) {
    if (st.hitId[i] >= kCtlAnc0 && st.hitId[i] <= kCtlAnc24) {
        st.v.anch = st.hitId[i] - kCtlAnc0;   // 3×3 用 0..8、5×5 用 0..24，同一段 id
        st.dirty = true;
        return true;
    }
    return false;
}

// 其余单值控件：关窗 / 页签 / 输入框 / 开关 / 调色板 / 折叠 / 版式档位（一次点击一个动作）
static bool clickHitSimple(WindowInstance& win, State& st, int i, const Vec2& m) {
    switch (st.hitId[i]) {
    case kCtlClose:
        g_winMgr.textInput().releaseFocus(st.nameEdit);   // 先提交名称再关
        g_winMgr.textInput().releaseFocus(st.numEdit);
        g_winMgr.textInput().releaseFocus(st.textEdit);
        st.open = false;
        break;
    case kCtlTab0:       st.tab = 0; g_regions.scrollBy(win.id, "elemp_body", 0.0f, -1e6f); break;
    case kCtlTab1:       st.tab = 1; g_regions.scrollBy(win.id, "elemp_body", 0.0f, -1e6f); break;
    case kCtlTab2:       st.tab = 2; g_regions.scrollBy(win.id, "elemp_body", 0.0f, -1e6f); break;
    case kCtlName: {
        // 名称：真实输入框（系统统一焦点/字符流/光标/提交；Esc 放弃）
        if (g_winMgr.textInput().focused(st.nameEdit)) {
            g_winMgr.textInput().releaseFocus(st.nameEdit);
        } else {
            st.nameEdit.buf = st.v.name;
            g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.nameEdit);
            g_winMgr.textInput().placeCaret(st.nameEdit, st.nameBox, m.x);
        }
        break;
    }
    case kCtlWOn: {                      // 开关 / 复选框：点一下切换（真值，画板立刻变）
        st.v.wOn = !st.v.wOn;
        st.dirty = true;
        break;
    }
    case kCtlColor:      st.colorTarget = 0; st.wantColorPicker = true; break;   // 图片乘色
    case kCtlTextColor:  st.colorTarget = 1; st.wantColorPicker = true; break;   // 文字颜色
    case kCtlStrokeColor: st.colorTarget = 2; st.wantColorPicker = true; break;  // 描边颜色
    case kCtlShadowColor: st.colorTarget = 5; st.wantColorPicker = true; break;  // 文本阴影颜色
    case kCtlShadowOn:    st.v.textShadow = !st.v.textShadow; st.dirty = true; break;
    case kCtlTextContent: {
        if (g_winMgr.textInput().focused(st.textEdit)) {
            g_winMgr.textInput().releaseFocus(st.textEdit);
        } else {
            st.textEdit.buf = st.v.text;
            st.textEdit.orig = st.v.text;
            st.textEdit.multiline = true;
            st.textEdit.maxBytes = 2048;
            g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.textEdit);
            g_winMgr.textInput().placeCaret(st.textEdit, st.textBox, m.x);
        }
        break;
    }
    case kCtlAlignH0: case kCtlAlignH1: case kCtlAlignH2:
        st.v.alignH = st.hitId[i] - kCtlAlignH0; st.dirty = true; break;
    case kCtlAlignV0: case kCtlAlignV1: case kCtlAlignV2:
        st.v.alignV = st.hitId[i] - kCtlAlignV0; st.dirty = true; break;
    case kCtlAbsUnitPx:  st.absUnitPct = false; break;   // 绝对距离单位：px（绝对值）
    case kCtlAbsUnitPct: st.absUnitPct = true;  break;   // 绝对距离单位：%（千分一档）
    case kCtlAnc0: case kCtlAnc1: case kCtlAnc2:
    case kCtlAnc3: case kCtlAnc4: case kCtlAnc5:
    case kCtlAnc6: case kCtlAnc7: case kCtlAnc8:
        st.v.anch = st.hitId[i] - kCtlAnc0; st.dirty = true; break;
    case kCtlFontDrop:
    case kCtlWeight: case kCtlTextType: case kCtlAutoSize:
        // 下拉行的开合由 DropdownSystem 在 handlePress 里处理（点行即开/收），
        // 这里不再出现（历史：自维护 dropCtl/dropAnchor/dropScroll）。
        break;
    case kCtlOpVal: case kCtlWVal: case kCtlHVal:
    case kCtlXVal: case kCtlYVal: case kCtlRxVal: case kCtlRyVal:
    case kCtlAbsXVal: case kCtlAbsYVal:
    case kCtlAngVal: case kCtlFontSizeVal: case kCtlLineGapVal:
    case kCtlCharGapVal: case kCtlStrokeVal: case kCtlWeightVal:
    case kCtlShadowDistVal: case kCtlShadowAngVal:
    case kCtlWvVal: case kCtlWvIdx:
    case kCtlVRoundVal: case kCtlVSidesVal:
    case kCtlC0Val: case kCtlC1Val: case kCtlC2Val: case kCtlC3Val: {
        // 数值格：点进去 = 真实输入框（数字过滤；Enter/点外提交，Esc 放弃）
        const int ctl = st.hitId[i];
        if (st.numFieldCtl == ctl && g_winMgr.textInput().focused(st.numEdit)) {
            g_winMgr.textInput().releaseFocus(st.numEdit);
        } else {
            st.numFieldCtl = ctl;
            st.numEdit.buf = numTextFor(st, ctl);
            st.numEdit.maxBytes = 8;
            g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.numEdit);
            g_winMgr.textInput().placeCaret(st.numEdit, st.hit[i], m.x);
        }
        break;
    }
    case kCtlSecBase:    st.secCollapsed[0] = !st.secCollapsed[0]; break;
    case kCtlSecImg:     st.secCollapsed[1] = !st.secCollapsed[1]; break;
    case kCtlSecPos:     st.secCollapsed[3] = !st.secCollapsed[3]; break;
    case kCtlSecRot:     st.secCollapsed[4] = !st.secCollapsed[4]; break;
    case kCtlSecOther:   st.secCollapsed[6] = !st.secCollapsed[6]; break;
    case kCtlSecAlign:   st.secCollapsed[10] = !st.secCollapsed[10]; break;
    case kCtlSecStroke:  st.secCollapsed[11] = !st.secCollapsed[11]; break;
    case kCtlSecShadow:  st.secCollapsed[8]  = !st.secCollapsed[8]; break;
    case kCtlSecShape:   st.secCollapsed[12] = !st.secCollapsed[12]; break;
    case kCtlSecP0:      st.secCollapsed[13] = !st.secCollapsed[13]; break;
    case kCtlSecP1:      st.secCollapsed[14] = !st.secCollapsed[14]; break;
    case kCtlSecP2:      st.secCollapsed[15] = !st.secCollapsed[15]; break;
    case kCtlSecP3:      st.secCollapsed[16] = !st.secCollapsed[16]; break;
    case kCtlEye:        st.v.visible = !st.v.visible; st.dirty = true; break;
    // 版式：只切面板自己的排版（不动元素数据）
    case kCtlCompact:    st.compact = !st.compact; break;
    case kCtlTuneOpen:   st.uiTune = !st.uiTune; break;
    case kCtlTuneClose:  st.uiTune = false; break;
    // 属性行摆几列（面板宽度跟着列数走）
    case kCtlTuneCols1:  st.cols = 1; break;
    case kCtlTuneCols2:  st.cols = 2; break;
    case kCtlTuneCols3:  st.cols = 3; break;
    // 每格里行名栏占多宽：一步 2%，范围 26%–58%
    case kCtlTuneColMinus: st.colW = std::max(0.26f, st.colW - 0.02f); break;
    case kCtlTuneColPlus:  st.colW = std::min(0.58f, st.colW + 0.02f); break;
    case kCtlAA:         st.v.aa = !st.v.aa; st.dirty = true; break;   // 专属抗锯齿开关
    case kCtlVRadFollow: st.v.vradFollow = !st.v.vradFollow; st.dirty = true; break; // 矢量：圆角随放大（旧开关）
    case kCtlVStroke: st.v.vstrokeOn = !st.v.vstrokeOn; st.dirty = true; break; // 矢量：描边开/关
    case kCtlVStrokeWidthSys: st.v.vstrokeWidthSys = !st.v.vstrokeWidthSys; st.dirty = true; break; // 矢量描边宽：跟随系统/自定义
    case kCtlBlur:       st.v.blur = !st.v.blur; st.dirty = true; break; // 元件专属：模糊化渲染

    case kCtlImgEdit:    st.wantEditImage = true; break;
    case kCtlFlipH:      st.v.flipH = !st.v.flipH; st.dirty = true; break;
    case kCtlFlipV:      st.v.flipV = !st.v.flipV; st.dirty = true; break;
    case kCtlCopyId: {                   // 「其他」页：复制这个 UI 的 ID 进系统剪贴板
        if (!st.uiId.empty()) {
            plat::IFileSystem* fs = plat::createFileSystem();
            st.uiIdCopied = (fs && fs->setClipboardText(st.uiId));
        }
        break;
    }
    default:
        break;
    }
    return true;
}

// ============================================================
// 一轮点击：按族的固定顺序问一遍（倒序的命中登记在外层循环里做）
//   stop = true：这一步处理完就跳出命中循环（原来的 break）
// ============================================================
static bool clickHitAny(WindowInstance& win, State& st, int i, const Vec2& m, bool& stop) {
    stop = false;
    if (clickHitStepper(st, i, m))       { stop = true; return true; }   // 加减钮：按下即步进，别的都不看
    if (clickHitButtonIcon(st, i))       return true;
    if (clickHitWbRow(win, st, i))       return true;
    if (clickHitSegSlot(win, st, i))     return true;
    if (clickHitListItem(win, st, i))    return true;
    if (clickHitParamRow(win, st, i, m)) return true;
    if (clickHitPivot(st, i))            { stop = true; return true; }
    if (clickHitAnchor(st, i))           { stop = true; return true; }
    clickHitSimple(win, st, i, m);
    return true;                        // 登记过就是「可点」：没有族认领也算点中（原行为）
}

// ============================================================
// 入口：面板外关闭 → 下拉系统先吃 → 命中登记倒序问一遍 → 内容区空白 = 拖滚
// ============================================================
bool clickDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m) {
    ui::crashBreadcrumb("click-prop");
    if (!st.open) return false;
    const Rect panel = dropRect(pageRect, st.cols);
    // 下拉交互先交系统：命中「弹层选项」或「开合按钮」→ 系统已消费（值已写进值槽）
    if (panel.contains(m) && g_dropdowns.handlePress(win, m).consumed) return true;
    if (!panel.contains(m)) {
        g_winMgr.textInput().releaseFocus(st.nameEdit);   // 点面板外：先把名称提交掉
        g_winMgr.textInput().releaseFocus(st.numEdit);    // 数值也一样（提交后由 dirty 写回）
        g_winMgr.textInput().releaseFocus(st.textEdit);   // 文本内容同样是「点外提交」
        st.open = false;                                  // 弹层由 DropdownSystem 帧末失活自动收
        return true;
    }

    // 命中登记过的小控件（倒序：后登记的下拉弹层优先于它盖住的行）
    for (int i = st.hitN - 1; i >= 0; i--) {
        if (!st.hit[i].contains(m)) continue;
        bool stop = false;
        if (clickHitAny(win, st, i, m, stop)) {
            if (stop) break;
            return true;
        }
    }

    // 内容区空白：进入拖动滚动
    const float s = g_uiCtx.scale;
    const Rect rail(Vec2(panel.pos.x + 10.0f * s, panel.pos.y + kHeadH * s + 6.0f * s),
                    Vec2(kRailW * s, 3.0f * 66.0f * s));
    const Rect bodyRect(Vec2(rail.pos.x + rail.size.x + 8.0f * s, panel.pos.y + kHeadH * s + 4.0f * s),
                        Vec2(panel.pos.x + panel.size.x - (rail.pos.x + rail.size.x + 8.0f * s) - 14.0f * s,
                             panel.size.y - kHeadH * s - 18.0f * s));
    if (bodyRect.contains(m)) {
        st.listDrag = true;
        st.pressY = m.y;
        st.dragLastY = m.y;
        st.pressMoved = false;
    }
    return true;
}

} // namespace elemp
} // namespace ui

