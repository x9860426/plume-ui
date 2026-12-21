// LayerSetPanel_Hit.cpp：层级面板渲染 / 点击 / 拖拽 / 悬停 / 滚轮 / 动画更新（从 LayerSetPanel.cpp 拆出，P1 ≤1000 行，纯搬家）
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
#include "LayerSetPanel_Internal.h"

namespace ui {
namespace layerset {

void renderDrop(RenderDevice* dev, WindowInstance& win, const Rect& pageRect,
                const Rect& btnRect, State& st, float alpha) {
    if (!dev || !st.open) return;
    st.winId = win.id;                 // 惯性滚动要按窗口找区域
    if (!st.inited) resetRows(st);

    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color fg(c.text.r, c.text.g, c.text.b, 1.0f);
    const Color accent(c.accent.r, c.accent.g, c.accent.b, 1.0f);

    const Rect panel = dropRect(btnRect, pageRect, st);
    if (panel.size.x < 60.0f * s) return;

    // 面板：不透明底 + 圆角描边（下拉块要压住沙盘与画板，底必须实）
    drawRoundedRect(dev, panel, Color(c.bg1.r, c.bg1.g, c.bg1.b, kPanelA * alpha), kRadius * s);
    drawRoundedBorder(dev, panel, Color(fg.r, fg.g, fg.b, kBorderA * alpha),
                      g_uiCtx.borderWidth(), kRadius * s);

    // 左边缘握把（拖宽用）：平时淡、悬停亮、拖动最亮
    const float gripA = st.dragEdge ? kGripDragA : (st.hoverEdge ? kGripHovA : kGripA);
    const Rect grip(Vec2(panel.pos.x + 2.0f * s, panel.pos.y + (panel.size.y - kGripH * s) * 0.5f),
                    Vec2(kGripW * s, kGripH * s));
    drawRoundedRect(dev, grip, Color(accent.r, accent.g, accent.b, gripA * alpha), kGripW * 0.5f * s);

    // 头部：最上级左侧一枚【多选】文字按钮（用户口径「最上级添加：多项（按钮）」），标题仍整行居中
    const Rect head = headRect(panel);
    const Rect multiBtn = multiBtnRect(head);
    {
        // 真按钮（走系统按钮绘制，不手画底/字）：蓝 = 开（强调按钮），灰 = 关（次按钮）
        if (st.multi) wctl::drawBtnAccent(dev, multiBtn, u8"多选", st.hoverMulti, alpha, kTextPx);
        else          wctl::drawBtnSecondary(dev, multiBtn, u8"多选", st.hoverMulti, alpha, kTextPx);
    }
    // 移动模式：右上角一枚红色「取消」钮（退出移动，恢复 ⋯）
    if (st.moveMode) {
        const Rect cancel = cancelBtnRect(head);
        drawRoundedRect(dev, cancel, Color(c.danger.r, c.danger.g, c.danger.b,
                                           (st.hoverCancel ? 0.22f : 0.12f) * alpha), kRowSelR * s);
        drawRoundedBorder(dev, cancel, Color(c.danger.r, c.danger.g, c.danger.b, 0.60f * alpha),
                          g_uiCtx.borderWidth(), kRowSelR * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"取消", cancel,
                             Color(c.danger.r, c.danger.g, c.danger.b, alpha), kTextPx, 1);
    }
    wctl::drawTextCenterAt(dev, g_uiCtx.font, u8"层级设置",
                           Rect(Vec2(head.pos.x + kPadX * s, head.pos.y),
                                Vec2(std::max(1.0f, head.size.x - 2.0f * kPadX * s), head.size.y)),
                           Color(c.title.r, c.title.g, c.title.b, kTitleA * alpha));
    drawRect(dev, Rect(Vec2(panel.pos.x + kPadX * s, head.pos.y + head.size.y - 1.0f * s),
                       Vec2(std::max(1.0f, panel.size.x - 2.0f * kPadX * s), 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.10f * alpha));

    // ---- 层级列表（滚动/裁剪交 RegionSystem，region id "layer_drop"）----
    const Rect list = listRect(panel);
    if (list.size.y >= kRowH * s) {
        std::vector<char> vis;
        visibleFlags(st, vis);
        std::vector<char> dim;
        dimFlags(st, dim);

        const RegionHandle h = g_regions.begin(dev, win, {
            list.pos.x - win.x, list.pos.y - win.y, list.size.x, list.size.y,
            0, "layer_drop", 0, 0.0f, false, kBarThick });
        if (h.valid) {
            const float yTop = h.clipY - h.scrollY;
            int visIndex = 0;
            for (int i = 0; i < (int)st.rows.size(); i++) {
                if (!vis[(size_t)i]) continue;
                const Rect row = rowRect(list, visIndex, yTop);
                visIndex++;
                if (row.pos.y + row.size.y < h.clipY) continue;
                if (row.pos.y > h.clipY + h.clipH) break;

                const int depth = st.rows[(size_t)i].depth;
                const bool parent = isParent(st, i);
                const bool folded = (i < (int)st.collapsed.size()) && st.collapsed[(size_t)i];
                // 隐藏行仍然显示：文字与图标整体压暗（子级跟着灰，见 dimFlags）
                const float tone = dim[(size_t)i] ? kHiddenTone : 1.0f;

                const bool mark = st.multi ? (i < (int)st.checked.size() && st.checked[(size_t)i] != 0)
                                           : (st.sel == i);
                const bool moveSel = st.moveMode && st.moveRow == i;   // 移动模式里正在搬的那行
                // 正在搬的源子树（含子级）铺绿：一眼看出「这一整块要搬走」；进模式时淡入
                const bool moveGreen = st.moveMode && inMoveSubtree(st, i);
                const float greenA = kMoveSelA * easeOutCubic(st.moveInT);
                if (st.hoverRow == i || mark || moveGreen) {
                    const float a = (moveGreen ? greenA : (mark ? kRowSelA : kRowSelA * 0.55f)) * alpha;
                    const Color mc = moveGreen ? c.success : accent;
                    const Rect band(Vec2(list.pos.x + 5.0f * s, row.pos.y + 1.0f * s),
                                    Vec2(std::max(1.0f, h.contentW - 10.0f * s), kRowH * s - 2.0f * s));
                    drawRoundedRect(dev, band, Color(mc.r, mc.g, mc.b, a), kRowSelR * s);
                }
                // 刚落地的整块：绿色高亮淡出（用户口径「不然难判断是否成功」）
                if (st.flashT > 0.0f && i >= st.flashStart && i < st.flashStart + st.flashCount) {
                    const float t = std::min(std::max(st.flashT / kFlashDur, 0.0f), 1.0f);
                    const Rect band(Vec2(list.pos.x + 5.0f * s, row.pos.y + 1.0f * s),
                                    Vec2(std::max(1.0f, h.contentW - 10.0f * s), kRowH * s - 2.0f * s));
                    drawRoundedRect(dev, band, Color(c.success.r, c.success.g, c.success.b,
                                                     kFlashA * t * t * alpha), kRowSelR * s);
                }
                // 折叠区：父行才有，朝下 = 展开、朝右 = 折叠
                // 鼠标停到按下区上就把这一块画出来（用户口径「我不清楚区域多少才触发」→ 看得见才好点）
                if (parent) {
                    const Rect zone = triHitRect(depth, row);
                    if (st.hoverTri == i) {
                        const Rect face(Vec2(zone.pos.x + 1.0f * s, zone.pos.y + 4.0f * s),
                                        Vec2(std::max(1.0f, zone.size.x - 2.0f * s),
                                             std::max(1.0f, zone.size.y - 8.0f * s)));
                        drawRoundedRect(dev, face, Color(accent.r, accent.g, accent.b, kTriHovA * alpha),
                                        kRowSelR * s);
                    }
                    drawIcon(dev, folded ? kTriRight : kTriDown, triIconRect(depth, row),
                             (st.hoverTri == i ? 0.92f : kMutedA) * alpha, fg);
                }
                // 图片：一律用「元素」图标（用户口径：父级不要变成文件夹图标）
                drawIcon(dev, kIconLeaf,
                         rowIconRect(depth, row), 0.90f * tone * alpha, fg);
                // 文本：昵称_测试_编号
                // 字号传「逻辑像素」，drawTextScaled 内部自己乘 scale（主手册 §1.3）；
                // 之前这里传的是 kTextPx * s → 双重缩放（文字按 scale² 变），窗口一改大小就明显不对
                wctl::drawTextScaled(dev, g_uiCtx.font, rowLabel(st, i).c_str(),
                                     rowTextRect(depth, row),
                                     Color(fg.r, fg.g, fg.b, kTextA * tone * alpha), kTextPx, 0);
                // 行尾：被选中的绿色那行**不放任何按钮**（用户口径「选中的绿色无按钮」），
                // 操作全在「点别的行弹出的三枚图标」里做；
                // 其余情况 —— 已隐藏 = 闭眼图标（再按可「显示」），否则还是 ⋯
                if (!moveSel) {
                    const Rect btn = rowBtnRect(row);
                    const bool selfHidden = (i < (int)st.hidden.size()) && st.hidden[(size_t)i];
                    drawRoundedRect(dev, btn, Color(fg.r, fg.g, fg.b, 0.10f * alpha), kRowSelR * s);
                    drawIcon(dev, selfHidden ? kIconHidden : kIconMore,
                             squareIconRect(btn.pos.x + btn.size.x * 0.5f,
                                            btn.pos.y + btn.size.y * 0.5f,
                                            btn.size.y * 0.72f),
                             (selfHidden ? kTextA : kMutedA) * alpha, fg);
                }
            }
            g_regions.end(dev, h, (float)visIndex * kRowH * s);
        }
    }

    // ---- 行尾 ⋯ 的行菜单（画在列表之上；每项 = 图标 + 文字）----
    if (st.menuRow >= 0 && st.menuRow < (int)st.rows.size()) {
        Rect anchor;
        if (findRowRect(st, list, g_regions.getScroll(win.id, "layer_drop"), st.menuRow, anchor)) {
            const int itemCount = menuItemCountOf(st);
            const Rect menu = menuRect(panel, rowBtnRect(anchor), itemCount);
            drawRoundedRect(dev, menu, Color(c.bg2.r, c.bg2.g, c.bg2.b, alpha), kRowSelR * s);
            drawRoundedBorder(dev, menu, Color(fg.r, fg.g, fg.b, kBorderA * alpha),
                              g_uiCtx.borderWidth(), kRowSelR * s);
            for (int k = 0; k < itemCount; k++) {
                const Rect it = menuItemRect(menu, k);
                const bool warn = (k == 1 && st.menuConfirmDel);  // 「确认删除」
                if (st.menuHover == k)
                    drawRoundedRect(dev, it, Color(accent.r, accent.g, accent.b, kTriHovA * alpha),
                                    kRowSelR * s);
                // 图标：统一 16 方框、靠左内边距；文字起排 = 图标右边 + 缝
                const float ih = std::min(kMenuIcon * s, it.size.y);
                const Rect icon = squareIconRect(it.pos.x + (kMenuPad + kMenuIcon * 0.5f) * s,
                                                it.pos.y + it.size.y * 0.5f, ih);
                drawIcon(dev, menuItemIcon(st, k), icon, 0.86f * alpha,
                         warn ? Color(c.danger.r, c.danger.g, c.danger.b, 1.0f) : fg);
                const float tx = icon.pos.x + icon.size.x + kMenuIconGap * s;
                const Rect tr(Vec2(tx, it.pos.y),
                              Vec2(std::max(1.0f, it.pos.x + it.size.x - kMenuPad * s - tx), it.size.y));
                const Color tc = warn ? Color(c.danger.r, c.danger.g, c.danger.b, alpha)
                                      : Color(fg.r, fg.g, fg.b, (st.menuHover == k ? 1.0f : kTextA) * alpha);
                wctl::drawTextScaled(dev, g_uiCtx.font, menuItemLabel(st, k), tr, tc, kTextPx, 0);
            }
        } else {
            st.menuRow = -1;               // 那一行被滚出可见区 / 被删 → 菜单自动收起
            st.menuHover = -1;
            st.menuConfirmDel = false;
        }
    }

    // ---- 移动模式：点别的行 → 该行旁弹出三项（图标 + 文字：成为子级 / 移到上面 / 移到下方）----
    if (st.moveMode && st.moveTarget >= 0 && st.moveTarget < (int)st.rows.size() &&
        !inMoveSubtree(st, st.moveTarget)) {
        Rect anchor;
        if (findRowRect(st, list, g_regions.getScroll(win.id, "layer_drop"), st.moveTarget, anchor)) {
            const Rect pop = targetPickRect(anchor, list);
            drawRoundedRect(dev, pop, Color(c.bg2.r, c.bg2.g, c.bg2.b, alpha), kRowSelR * s);
            drawRoundedBorder(dev, pop, Color(fg.r, fg.g, fg.b, kBorderA * alpha),
                              g_uiCtx.borderWidth(), kRowSelR * s);
            const char* ics[kMoveIconCount] = { kIconIndent, kIconUp, kIconDown };
            const char* lbs[kMoveIconCount] = { u8"成为子级", u8"移动到上面", u8"移动到下方" };
            for (int k = 0; k < kMoveIconCount; k++) {
                const Rect it = targetPickItemRect(pop, k);
                if (st.movePickHover == k)
                    drawRoundedRect(dev, it, Color(accent.r, accent.g, accent.b, kTriHovA * alpha),
                                    kRowSelR * s);
                const float ih = std::min(kMenuIcon * s, it.size.y);
                const Rect icon = squareIconRect(it.pos.x + (kMenuPad + kMenuIcon * 0.5f) * s,
                                                 it.pos.y + it.size.y * 0.5f, ih);
                drawIcon(dev, ics[k], icon, (st.movePickHover == k ? 1.0f : 0.86f) * alpha, fg);
                const float tx = icon.pos.x + icon.size.x + kMenuIconGap * s;
                const Rect tr(Vec2(tx, it.pos.y),
                              Vec2(std::max(1.0f, it.pos.x + it.size.x - kMenuPad * s - tx), it.size.y));
                wctl::drawTextScaled(dev, g_uiCtx.font, lbs[k], tr,
                                     Color(fg.r, fg.g, fg.b, (st.movePickHover == k ? 1.0f : kTextA) * alpha),
                                     kTextPx, 0);
            }
        } else {
            st.moveTarget = -1;             // 目标行被滚出可见区 → 收起
        }
    }

    // ---- 底部功能区：预留槽位（只是占位示意，功能等用户点名再加）----
    const Rect strip = funcStripRect(panel);
    for (int i = 0; i < kFuncSlots; i++)
        drawRoundedRect(dev, funcSlotRect(strip, i),
                        Color(fg.r, fg.g, fg.b, kFuncSlotA * alpha), kFuncSlotR * s);
}

bool clickDrop(WindowInstance& win, const Rect& pageRect, const Rect& btnRect,
               State& st, const Vec2& m) {
    if (!st.open) return false;
    st.winId = win.id;                 // 惯性滚动要按窗口找区域
    if (!st.inited) resetRows(st);
    // 面板展开时**面板自己拥有一切**（含压在其下的【层级】钮那片区域）：
    // 原来这里「点到【层级】钮就交回模组页」，结果移动模式右上角的红色【取消】
    // 正好压在【层级】圆钮上 → 每次按取消都在这里早退，取消永远没反应（用户口径 2026-11-25）。
    // 「按【层级】收起面板」由布局页那边另行判断，不靠这里
    (void)btnRect;
    const Rect panel = dropRect(btnRect, pageRect, st);
    if (!panel.contains(m) && !edgeHitRect(panel).contains(m)) {
        st.open = false;                    // 点面板外 = 收起，并把这一下吃掉
        st.dragEdge = false;
        st.hoverEdge = false;
        st.listDrag = false;
        st.flingV = 0.0f;
        st.menuRow = -1;
        st.menuHover = -1;
        st.moveMode = false;
        st.moveRow = -1;
        return true;
    }
    if (edgeHitRect(panel).contains(m)) { st.dragEdge = true; return true; }   // 按左边缘 = 开始拉宽

    // 移动模式：右上角「取消」→ 退出；点别的行 → 弹窗三项里选一个落点（整块带子树搬）
    const Rect list0 = listRect(panel);
    if (st.moveMode) {
        if (cancelBtnRect(headRect(panel)).contains(m)) {
            st.moveMode = false;
            st.moveRow = -1;
            st.moveTarget = -1;
            st.movePickHover = -1;
            st.listDrag = false;
            return true;
        }
        // 目标行弹窗（先于源行图标判：两者不会重叠，顺序只影响优先级）
        if (st.moveTarget >= 0 && st.moveTarget < (int)st.rows.size() &&
            !inMoveSubtree(st, st.moveTarget)) {
            Rect tanchor;
            if (findRowRect(st, list0, g_regions.getScroll(win.id, "layer_drop"), st.moveTarget, tanchor)) {
                const Rect pop = targetPickRect(tanchor, list0);
                for (int k = 0; k < kMoveIconCount; k++) {
                    if (!targetPickItemRect(pop, k).contains(m)) continue;
                    int endT = st.moveTarget + 1;
                    subtreeRange(st, st.moveTarget, endT);
                    if (st.moveRow < 0 || st.moveRow >= (int)st.rows.size()) return true;
                    int s1 = st.moveRow + 1;
                    subtreeRange(st, st.moveRow, s1);
                    const int blockLen = s1 - st.moveRow;
                    const int modernDepth = st.rows[(size_t)st.moveTarget].depth;
                    pushUndo(st);                     // 可撤销：一步移动（整块带子树）
                    int ins = -1;
                    if (k == 0)      ins = moveSubtreeTo(st, st.moveRow, endT, modernDepth + 1);
                    else if (k == 1) ins = moveSubtreeTo(st, st.moveRow, st.moveTarget, modernDepth);
                    else             ins = moveSubtreeTo(st, st.moveRow, endT, modernDepth);
                    // 落地高亮：搬过去的那整块绿色闪一下再淡出（成功反馈）
                    if (ins >= 0) {
                        st.flashStart = ins;
                        st.flashCount = blockLen;
                        st.flashT = kFlashDur;
                    }
                    st.moveMode = false;
                    st.moveRow = -1;
                    st.moveTarget = -1;
                    st.movePickHover = -1;
                    st.listDrag = false;
                    return true;
                }
                if (pop.contains(m)) return true;      // 弹窗面上其它位置：吃掉
            }
        }
    }

    // 头部【多选】钮：切模式（开着时行改成勾选；关掉回到单选，勾选保留着不画）
    if (multiBtnRect(headRect(panel)).contains(m)) {
        st.multi = !st.multi;
        st.listDrag = false;
        return true;
    }

    // 行尾 ⋯ 的行菜单：开着时先吃这一下（点项 = 执行；点菜单面 = 只吃；点别处 = 收起后继续往下判）
    const Rect list = listRect(panel);
    if (st.menuRow >= 0) {
        Rect anchor;
        const float scroll = g_regions.getScroll(win.id, "layer_drop");
        const bool anchored = (st.menuRow < (int)st.rows.size()) &&
                              findRowRect(st, list, scroll, st.menuRow, anchor);
        if (anchored) {
            const int itemCount = menuItemCountOf(st);
            const Rect menu = menuRect(panel, rowBtnRect(anchor), itemCount);
            if (rowBtnRect(anchor).contains(m)) {   // 再点一次同一个 ⋯ = 收起（不重开）
                st.menuRow = -1;
                st.menuHover = -1;
                st.listDrag = false;
                return true;
            }
            if (menu.contains(m)) {
                for (int k = 0; k < itemCount; k++) {
                    if (!menuItemRect(menu, k).contains(m)) continue;
                    if (st.hidden.size() != st.rows.size()) st.hidden.assign(st.rows.size(), 0);
                    const int row = st.menuRow;
                    if (k == 0) {
                        // 第 1 项是开关：已隐藏 → 显示；没隐藏 → 隐藏（含子树）
                        pushUndo(st);                 // 可撤销：一步「隐藏/显示」
                        const bool isHidden = st.hidden[(size_t)row] != 0;
                        setHideSubtree(st, row, !isHidden, st.hidden);
                        st.visDirty = true;           // 让画板元素跟着一起隐/显
                        st.menuRow = -1;
                        st.menuHover = -1;
                        st.menuConfirmDel = false;
                        st.listDrag = false;
                        return true;
                    }
                    if (k == 1) {
                        // 删除要按两次：第一次把这一项换成「确认删除」（danger 色），第二次才真删
                        if (!st.menuConfirmDel) {
                            st.menuConfirmDel = true;
                            return true;
                        }
                        pushUndo(st);                 // 可撤销：一步删除（整棵子树）
                        deleteSubtree(st, row);
                        st.menuRow = -1;
                        st.menuHover = -1;
                        st.menuConfirmDel = false;
                        st.listDrag = false;
                        return true;
                    }
                    if (k == 2) {                    // 移动 → 进入移动模式：该行 ⋯ 换成三枚图标
                        st.moveMode = true;
                        st.moveRow = row;
                        st.menuRow = -1;
                        st.menuHover = -1;
                        st.menuConfirmDel = false;
                        st.listDrag = false;
                        return true;
                    }
                    if (k == 3) {                    // 复制：可撤销（整段子树）
                        pushUndo(st);
                        st.copyReqRow = row;          // 只登记：元素复制由模组页做（两边同源）
                        st.menuRow = -1;
                        st.menuHover = -1;
                        st.menuConfirmDel = false;
                        st.listDrag = false;
                        return true;
                    }
                    // 编辑：打开属性面板（非破坏性，不进撤销栈）；选中由模组页落到画板 + 面板
                    st.editReqRow = row;
                    st.menuRow = -1;
                    st.menuHover = -1;
                    st.menuConfirmDel = false;
                    st.listDrag = false;
                    return true;
                }
                return true;                 // 点在菜单面（缝/内边距）上：吃掉，不穿透
            }
            st.menuRow = -1;                 // 点菜单外：收起，继续判下面的行/空白
            st.menuHover = -1;
            st.menuConfirmDel = false;
        } else {
            st.menuRow = -1;
            st.menuHover = -1;
            st.menuConfirmDel = false;
        }
    }

    // 行命中：三角(折叠) → 按钮(开行菜单) → 整行(选中)
    if (list.contains(m)) {
        std::vector<char> vis;
        visibleFlags(st, vis);
        const float yTop = list.pos.y - g_regions.getScroll(win.id, "layer_drop");
        int visIndex = 0;
        for (int i = 0; i < (int)st.rows.size(); i++) {
            if (!vis[(size_t)i]) continue;
            const Rect row = rowRect(list, visIndex, yTop);
            visIndex++;
            if (!row.contains(m)) continue;
            const int depth = st.rows[(size_t)i].depth;
            const bool parent = isParent(st, i);

            // 移动模式：点自己子树 = 吃掉；点别的行 = 该行弹三枚图标（处理对象是目标行）
            if (st.moveMode) {
                if (inMoveSubtree(st, i)) return true;
                st.moveTarget = i;
                st.movePickHover = -1;
                st.listDrag = false;
                return true;
            }

            if (parent && triHitRect(depth, row).contains(m)) {
                if ((int)st.collapsed.size() != (int)st.rows.size())
                    st.collapsed.assign(st.rows.size(), 0);
                st.collapsed[(size_t)i] = st.collapsed[(size_t)i] ? 0 : 1;
                st.hoverRow = -1;
                return true;
            }
            if (rowBtnRect(row).contains(m)) {
                if (st.moveMode && i == st.moveRow) {   // 移动模式：这一行的 ⋯ 已被三枚图标顶掉
                    return true;
                }
                // ⋯ 按下 = 打开这一行的菜单（隐藏/显示 / 删除 / 移动 / 复制）
                st.menuRow = (st.menuRow == i) ? -1 : i;
                st.menuHover = -1;
                st.menuConfirmDel = false;
                st.listDrag = false;
                return true;
            }
            // 按住行 = 开始「触摸式上下滑」（滚轮之外的第二种滚法，条已被隐藏）
            // 注意：这里**不**写 sel —— 选择要等松手时判「有没有移动」（见 releaseDrop，
            // 否则一拖动滚列表就把选中项换成了手指按住的那一行）
            st.pressRow = i;
            st.pressX = m.x;
            st.pressY = m.y;
            st.pressMoved = false;
            st.listDrag = true;
            st.dragLastY = m.y;
            st.flingV = 0.0f;
            return true;
        }
    }
    return true;                            // 面板里其余空白：吃掉
}

bool dragDrop(WindowInstance& win, const Rect& pageRect, const Rect& btnRect,
              State& st, const Vec2& m) {
    if (!st.open) return false;
    // ① 触摸式上下滑：按住列表拖动 = 内容跟着光标走，松手留惯性
    if (st.listDrag) {
        const float s = g_uiCtx.scale;
        // 超过阈值 = 这一下是拖动，松手不许落成「点选」
        if (!st.pressMoved &&
            (std::abs(m.x - st.pressX) > kDragSlop * s || std::abs(m.y - st.pressY) > kDragSlop * s))
            st.pressMoved = true;
        const float dy = m.y - st.dragLastY;
        if (dy != 0.0f) {
            g_regions.scrollBy(win.id, "layer_drop", 0.0f, -dy);   // 往上拖 = 看下面的行
            st.flingV = -dy * kFlingK;                              // 记速度（像素/秒，粗略）
            st.dragLastY = m.y;
        }
        return true;
    }
    // ② 拉左边缘改宽
    if (!st.dragEdge) return false;
    const float s = g_uiCtx.scale;
    const float pad = kPadX * s;
    const float maxW = std::max(kPanelMinW * s, pageRect.size.x - pad);
    float w = panelRightPx(pageRect) - m.x;   // 左边缘跟着光标：宽 = 右边缘 - 光标 x
    w = std::min(std::max(w, kPanelMinW * s), maxW);
    st.wLogical = w / s;
    return true;
}

void releaseDrop(State& st) {
    // 松手落「点选」：按在行上、且这一下没移动过 → 才改选择。
    // 拖动（滚列表）= 只滚不改选择；这也是「我拖动怎么更换选择了」的正解。
    // 多选模式：同一条件改成「切换这一行的勾选」，可同时勾多行。
    if (st.listDrag && !st.pressMoved &&
        st.pressRow >= 0 && st.pressRow < (int)st.rows.size()) {
        if (st.multi) {
            if ((int)st.checked.size() != (int)st.rows.size())
                st.checked.assign(st.rows.size(), 0);
            // 勾父级 = 整棵子树一起勾（用户口径「选择父集体子被选中」）；
            // 取消父级 = 整棵子树一起取消。可以同时勾多个父级，互不干扰。
            const int i = st.pressRow;
            st.checked[(size_t)i] = st.checked[(size_t)i] ? 0 : 1;
            const char on = st.checked[(size_t)i];
            const int d = st.rows[(size_t)i].depth;
            for (int j = i + 1; j < (int)st.rows.size() && st.rows[(size_t)j].depth > d; j++)
                st.checked[(size_t)j] = on;
        } else {
            st.sel = st.pressRow;
        }
    }
    st.dragEdge = false;
    st.listDrag = false;      // 松手：惯性由 updateDrop 接手（flingV 已在上次拖动里记好）
    st.pressRow = -1;
    st.pressMoved = false;
}

void hoverDrop(WindowInstance& win, const Rect& pageRect, const Rect& btnRect,
               State& st, const Vec2& m) {
    if (!st.open) { st.hoverEdge = false; st.hoverRow = -1; st.hoverTri = -1; st.hoverMulti = false;
                    st.hoverCancel = false; return; }
    const Rect panel = dropRect(btnRect, pageRect, st);
    st.hoverMulti = multiBtnRect(headRect(panel)).contains(m);
    st.hoverCancel = st.moveMode && cancelBtnRect(headRect(panel)).contains(m);
    st.hoverEdge = edgeHitRect(panel).contains(m);
    st.hoverRow = -1;
    st.hoverTri = -1;
    st.menuHover = -1;
    // 移动模式：该行三枚图标 / 目标行弹窗的悬停
    if (st.moveMode) {
        if (st.moveTarget >= 0 && st.moveTarget < (int)st.rows.size() &&
            !inMoveSubtree(st, st.moveTarget)) {
            Rect tanchor;
            if (findRowRect(st, listRect(panel), g_regions.getScroll(win.id, "layer_drop"),
                            st.moveTarget, tanchor)) {
                const Rect pop = targetPickRect(tanchor, listRect(panel));
                if (pop.contains(m)) {
                    for (int k = 0; k < kMoveIconCount; k++)
                        if (targetPickItemRect(pop, k).contains(m)) st.movePickHover = k;
                    return;
                }
            }
        }
    }
    // 行菜单的项悬停（菜单开着才判；这个矩形与 clickDrop 是同一个 menuRect）
    if (st.menuRow >= 0 && st.menuRow < (int)st.rows.size()) {
        Rect anchor;
        if (findRowRect(st, listRect(panel), g_regions.getScroll(win.id, "layer_drop"),
                        st.menuRow, anchor)) {
            const int itemCount = menuItemCountOf(st);
            const Rect menu = menuRect(panel, rowBtnRect(anchor), itemCount);
            if (menu.contains(m)) {
                for (int k = 0; k < itemCount; k++)
                    if (menuItemRect(menu, k).contains(m)) st.menuHover = k;
                return;
            }
        }
    }
    const Rect list = listRect(panel);
    if (!list.contains(m)) return;
    std::vector<char> vis;
    visibleFlags(st, vis);
    const float yTop = list.pos.y - g_regions.getScroll(win.id, "layer_drop");
    int visIndex = 0;
    for (int i = 0; i < (int)st.rows.size(); i++) {
        if (!vis[(size_t)i]) continue;
        const Rect row = rowRect(list, visIndex, yTop);
        visIndex++;
        if (!row.contains(m)) continue;
        st.hoverRow = i;
        const int depth = st.rows[(size_t)i].depth;
        if (isParent(st, i) && triHitRect(depth, row).contains(m)) st.hoverTri = i;
        return;
    }
}

bool wheelDrop(WindowInstance& win, const Vec2& m, float delta) {
    // ① 光标在列表上 → 系统那条路（含边界 clamp、滚动条联动）
    if (g_regions.handleWheel(win, m, delta)) return true;
    // ② 光标在面板里但不在列表上（底部功能区、头部分隔线一带）→ 滚轮照样滚列表，
    //    用户口径「鼠标的滚轮要求也可以上下滑动」。走系统公开的 scrollBy，不自己维护偏移。
    g_regions.scrollBy(win.id, "layer_drop", 0.0f, -delta * kRowH * 1.2f);
    return true;
}

void updateDrop(State& st, float dt) {
    // 动画统一绑真实 dt（钳 0~0.1s，掉帧/长停顿不跳变；§2.2 禁帧计数）
    const float adt = std::min(std::max(dt, 0.0f), 0.1f);
    // ① 进移动模式：绿色源块淡入；退出即清零（下次进来重新淡入）
    st.moveInT = st.moveMode ? std::min(1.0f, st.moveInT + adt / kMoveInDur) : 0.0f;
    // ② 落地高亮淡出：时间到就彻底清掉标记
    if (st.flashT > 0.0f) {
        st.flashT -= adt;
        if (st.flashT <= 0.0f) {
            st.flashT = 0.0f;
            st.flashStart = -1;
            st.flashCount = 0;
        }
    }
    // 松手惯性：按真实时间衰减（不用帧计数），滚到边由系统 clamp
    if (!st.listDrag && st.flingV != 0.0f) {
        if (st.winId >= 0) g_regions.scrollBy(st.winId, "layer_drop", 0.0f, st.flingV * dt);
        st.flingV *= std::max(0.0f, 1.0f - kFlingDecay * dt);
        if (std::fabs(st.flingV) < kFlingMin) st.flingV = 0.0f;
    }
}

}  // namespace layerset
}  // namespace ui
