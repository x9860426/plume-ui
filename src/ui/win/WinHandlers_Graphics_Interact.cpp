#include "WinHandlers_Graphics_Internal.h"

namespace ui {

namespace gset {

bool click(WindowInstance& win, const Vec2& m, const SettingsVariant& v) {
    State& st = win.getState<State>();
    const Layout L = layout(win, v);
    if (win.tabSel < 0 || win.tabSel >= v.pageCount) win.tabSel = 0;

    // ---- 右上角按钮排：形态开关（关闭/折叠两枚由系统 wbtn::handlePress 统一处理）----
    if (v.fsToggle && fsSwitchRect(win).contains(m)) {
        fsSetMode(win, st, !fsFullscreen(win));
        return true;
    }
    // 全屏态才有：「一行 2 选项」开关（形态开关左边一格）
    if (v.fsToggle && fsFullscreen(win) && fsTwoColRect(win).contains(m)) {
        st.fsTwoCol = !st.fsTwoCol;
        return true;
    }

    for (int i = 0; i < v.pageCount; i++) {
        if (L.navItem[i].contains(m)) { win.tabSel = i; return true; }
    }

    DropdownHit hit = g_dropdowns.handlePress(win, m);
    if (hit.consumed) {
        if (st.modeDirty) { st.modeDirty = false; g_uiCtx.setFrameMode(st.mode); }
        if (st.themeDirty) { st.themeDirty = false; ui::kernel::switchThemeByUser(st.themeSel); }   // 外观风格下拉：用户主动切，成功弹提示
        if (st.resDirty)  {
            st.resDirty = false;
            wx::shared::quality::setUiLevel(wx::shared::quality::uiLevelOfOption(st.res));
        }
        if (st.capDirty) {
            st.capDirty = false;
            wx::shared::fps::setUiCap(wx::shared::fps::capOfIndex(st.cap));
        }
        if (st.fontDirty) {
            st.fontDirty = false;
            const std::vector<ui::uifont::Entry>& fl = ui::uifont::list();
            if (st.fontSel >= 0 && st.fontSel < (int)fl.size()) {
                const std::string rel = fl[(size_t)st.fontSel].rel;
                if (rel != ui::uifont::systemRel()) ui::uifont::applySystem(rel);
            }
        }
        return true;
    }

    if (!L.scrollR.contains(m)) {
        if (L.foldBtn.contains(m)) {
            Row rows[MAX_ROWS];
            const int n = buildRows(rows, st, win.tabSel, v);
            Geo G;
            layoutContent(win, rows, n, contentWidthFor(win, v),
                          L.scrollR.pos.y - scrollFor(win, v), G, v, st, win.tabSel);
            if (G.cardN <= 1) return false;
            const uint64_t full = (G.cardN >= 64) ? ~0ull : ((1ull << G.cardN) - 1ull);
            if ((st.collapsed[win.tabSel] & full) != 0ull) {
                st.collapsed[win.tabSel] = 0ull;
                if (G.secN > 0)
                    st.secCollapsed[win.tabSel] =
                        (G.secN >= 64) ? ~0ull : ((1ull << G.secN) - 1ull);
            } else {
                st.collapsed[win.tabSel] = full;
            }
            return true;
        }
        return false;
    }

    Row rows[MAX_ROWS];
    const int n = buildRows(rows, st, win.tabSel, v);
    Geo G;
    layoutContent(win, rows, n, contentWidthFor(win, v), L.scrollR.pos.y - scrollFor(win, v),
                  G, v, st, win.tabSel);

    for (int i = 0; i < G.cardN; i++) {
        // 问号按钮：先于卡片头判定（它就在卡片头里面）。
        // 按下即显示、松开即收起（用户 2026-12-10：触摸端要「按着看、松手就没了」，
        // 不做「点一下钉住再点一下取消」那种粘住的交互）；清除在 release 里。
        if (G.card[i].helpR.contains(m)) {
            st.helpCard = i;
            return true;
        }
    }
    for (int i = 0; i < G.cardN; i++) {
        if (G.card[i].title != nullptr && G.card[i].head.contains(m)) {
            st.collapsed[win.tabSel] ^= (1ull << i);
            return true;
        }
    }

    for (int i = 0; i < n; i++) {
        if (rows[i].kind == RK_SECTION && G.row[i].hit.contains(m)) {
            const int si = G.secIdx[i];
            if (si >= 0 && si < 64) st.secCollapsed[win.tabSel] ^= (1ull << si);
            return true;
        }
    }

    for (int i = 0; i < n; i++) {
        const Row& r = rows[i];
        const RowGeom& g = G.row[i];
        if (r.kind == RK_SLIDER) {
            if (g.hit.contains(m)) {
                const float t = wctl::sliderValueAt(g.ctrl, m.x);
                const float v = r.fmin + t * (r.fmax - r.fmin);
                if (r.defer) st.pendingScale = v; else rowSetFloat(r, v);
                st.dragRow = i;
                return true;
            }
        } else if (r.kind == RK_SLIDERSTEP) {
            if (g.minus.contains(m) || g.plus.contains(m)) {
                float v = sliderValue(r, st, i);
                v += g.plus.contains(m) ? r.fstep : -r.fstep;
                if (v < r.fmin) v = r.fmin;
                if (v > r.fmax) v = r.fmax;
                rowSetFloat(r, v);
                return true;
            }
            if (g.hit.contains(m)) {
                const float t = wctl::sliderValueAt(g.ctrl, m.x);
                rowSetFloat(r, r.fmin + t * (r.fmax - r.fmin));
                st.dragRow = i;
                return true;
            }
        } else if (r.kind == RK_BTNSTRIP) {
            if (g.hit.contains(m)) {
                for (int k = 0; k < r.itemCount; ++k) {
                    if (!btnStripSeg(g.ctrl, r.itemCount, k).contains(m)) continue;
                    if (r.presses != nullptr && r.presses[k] != nullptr) r.presses[k](r.self);
                    return true;
                }
            }
        } else if (r.kind == RK_STEPQUICK) {
            if (g.minus.contains(m) || g.plus.contains(m)) {
                float v = sliderValue(r, st, i);
                v += g.plus.contains(m) ? r.fstep : -r.fstep;
                if (v < r.fmin) v = r.fmin;
                if (v > r.fmax) v = r.fmax;
                rowSetFloat(r, v);
                return true;
            }
            if (g.value.contains(m)) {
                beginCounterEdit(win, st, rows, i);
                return true;
            }
            if (g.ctrl.contains(m)) {
                for (int k = 0; k < r.itemCount; ++k) {
                    if (!btnStripSeg(g.ctrl, r.itemCount, k).contains(m)) continue;
                    if (r.presses != nullptr && r.presses[k] != nullptr) r.presses[k](r.self);
                    return true;
                }
            }
        } else if (r.kind == RK_STEPPER) {
            if (g.minus.contains(m) || g.plus.contains(m)) {
                float v = sliderValue(r, st, i);
                v += g.plus.contains(m) ? r.fstep : -r.fstep;
                if (v < r.fmin) v = r.fmin;
                if (v > r.fmax) v = r.fmax;
                rowSetFloat(r, v);
                return true;
            }
            if (g.value.contains(m)) {
                beginCounterEdit(win, st, rows, i);
                return true;
            }
        } else if (r.kind == RK_CHECKS) {
            if (g.hit.contains(m)) {
                for (int k = 0; k < r.itemCount; ++k) {
                    const CheckSeg seg = checkStripSeg(g.ctrl, r.itemCount, k);
                    if (!seg.box.contains(m) && !seg.text.contains(m)) continue;
                    if (r.acts[k] == RA_FULLSCREEN) {
                        if (AppWindow* app = currentApp()) app->window().toggleFullscreen();
                    } else if (frameIndexOf(r.acts[k]) >= 0) {
                        g_uiCtx.setFrameMode(frameIndexOf(r.acts[k]));
                    }
                    return true;
                }
            }
        } else if (r.kind == RK_TOGGLE) {
            if (g.hit.contains(m)) {
                if (r.act == RA_FULLSCREEN) {
                    if (AppWindow* app = currentApp()) app->window().toggleFullscreen();
                } else if (r.btarget != nullptr) {
                    *r.btarget = !*r.btarget;
                } else if (r.set != nullptr) {
                    r.set(r.self, rowBool(r) ? 0.0f : 1.0f);
                }
                return true;
            }
        } else if (r.kind == RK_BUTTON) {
            if (g.hit.contains(m)) {
                if (r.press != nullptr) r.press(r.self);
                return true;
            }
        }
    }
    return false;
}

void hover(WindowInstance& win, const Vec2& m, const SettingsVariant& v) {
    State& st = win.getState<State>();
    const Layout L = layout(win, v);
    if (win.tabSel < 0 || win.tabSel >= v.pageCount) win.tabSel = 0;

    st.hoverNav = -1;
    for (int i = 0; i < v.pageCount; i++)
        if (L.navItem[i].contains(m)) { st.hoverNav = i; break; }

    st.hoverSlider = false;
    st.hoverRow = -1;
    st.hoverPart = -1;
    st.hoverCheck = -1;
    st.hoverStripRow = -1;
    st.hoverCard = -1;
    st.hoverHelp = -1;
    st.hoverSection = -1;
    st.hoverFold = L.foldBtn.contains(m);
    st.hoverFs = v.fsToggle && fsSwitchRect(win).contains(m);
    st.hoverFsTwoCol = v.fsToggle && fsFullscreen(win) &&
                       fsTwoColRect(win).contains(m);
    if (L.scrollR.contains(m)) {
        Row rows[MAX_ROWS];
        const int n = buildRows(rows, st, win.tabSel, v);
        Geo G;
        layoutContent(win, rows, n, contentWidthFor(win, v), L.scrollR.pos.y - scrollFor(win, v),
                      G, v, st, win.tabSel);
        for (int i = 0; i < G.cardN; i++) {
            if (G.card[i].title != nullptr && G.card[i].head.contains(m)) { st.hoverCard = i; break; }
        }
        // 问号按钮：鼠标停留即显示该卡片的说明气泡。
        // 触摸端不靠 hover（手指停在原地也会一直命中）—— 那边是「按住显示、松手收起」，
        // 由 click 置 helpCard / release 清 -1 负责（用户 2026-12-10）。
        if (!appWinMgr().isPointerTouch()) {
            for (int i = 0; i < G.cardN; i++) {
                if (G.card[i].helpR.contains(m)) { st.hoverHelp = i; st.hoverCard = -1; break; }
            }
        }
        for (int i = 0; i < n; i++) {
            if (rows[i].kind == RK_SECTION && G.row[i].hit.contains(m)) { st.hoverSection = i; break; }
        }
        for (int i = 0; i < n; i++) {
            const RowGeom& g = G.row[i];
            if (rows[i].kind == RK_SLIDER && g.hit.contains(m)) st.hoverSlider = true;
            else if (rows[i].kind == RK_SLIDERSTEP) {
                if (g.hit.contains(m)) st.hoverSlider = true;
                if (g.minus.contains(m))      { st.hoverRow = i; st.hoverPart = 0; }
                else if (g.plus.contains(m))  { st.hoverRow = i; st.hoverPart = 2; }
            }
            else if (rows[i].kind == RK_STEPQUICK) {
                if (g.minus.contains(m))      { st.hoverRow = i; st.hoverPart = 0; }
                else if (g.plus.contains(m))  { st.hoverRow = i; st.hoverPart = 2; }
                else if (g.value.contains(m)) { st.hoverRow = i; st.hoverPart = 1; }
                else if (g.ctrl.contains(m)) {
                    for (int k = 0; k < rows[i].itemCount; ++k) {
                        if (btnStripSeg(g.ctrl, rows[i].itemCount, k).contains(m)) {
                            st.hoverCheck = k; st.hoverStripRow = i; break;
                        }
                    }
                }
            }
            else if (rows[i].kind == RK_BTNSTRIP && g.hit.contains(m)) {
                for (int k = 0; k < rows[i].itemCount; ++k) {
                    if (btnStripSeg(g.ctrl, rows[i].itemCount, k).contains(m)) {
                        st.hoverCheck = k; st.hoverStripRow = i; break;
                    }
                }
            }
            else if (rows[i].kind == RK_TOGGLE && g.hit.contains(m)) st.hoverRow = i;
            else if (rows[i].kind == RK_BUTTON && g.hit.contains(m)) st.hoverRow = i;
            else if (rows[i].kind == RK_STEPPER && g.hit.contains(m)) {
                st.hoverRow = i;
                st.hoverPart = g.minus.contains(m) ? 0 : (g.plus.contains(m) ? 2 : 1);
            }
            else if (rows[i].kind == RK_CHECKS && g.hit.contains(m)) {
                for (int k = 0; k < rows[i].itemCount; ++k) {
                    const CheckSeg seg = checkStripSeg(g.ctrl, rows[i].itemCount, k);
                    if (seg.box.contains(m) || seg.text.contains(m)) {
                        st.hoverCheck = k; st.hoverStripRow = i; break;
                    }
                }
            }
        }
    }
    g_dropdowns.updateHover(win, m);
}

void drag(WindowInstance& win, const Vec2& m, const SettingsVariant& v) {
    State& st = win.getState<State>();
    if (st.dragRow < 0) return;
    const Layout L = layout(win, v);
    if (win.tabSel < 0 || win.tabSel >= v.pageCount) win.tabSel = 0;
    Row rows[MAX_ROWS];
    const int n = buildRows(rows, st, win.tabSel, v);
    Geo G;
    layoutContent(win, rows, n, contentWidthFor(win, v), L.scrollR.pos.y - scrollFor(win, v),
                  G, v, st, win.tabSel);
    if (st.dragRow >= n) return;
    const Row& r = rows[st.dragRow];
    const RowGeom& g = G.row[st.dragRow];
    const float t = wctl::sliderValueAt(g.ctrl, m.x);
    const float value = r.fmin + t * (r.fmax - r.fmin);
    if (r.defer) st.pendingScale = value;
    else rowSetFloat(r, value);
}

void release(WindowInstance& win, const Vec2&, const SettingsVariant& v) {
    State& st = win.getState<State>();
    if (st.dragRow >= 0) {
        if (win.tabSel < 0 || win.tabSel >= v.pageCount) win.tabSel = 0;
        Row rows[MAX_ROWS];
        const int n = buildRows(rows, st, win.tabSel, v);
        if (st.dragRow < n) {
            const Row& r = rows[st.dragRow];
            if (r.defer) {
                if (r.ftarget != nullptr) *r.ftarget = st.pendingScale;
                else if (r.set != nullptr) r.set(r.self, st.pendingScale);
            }
        }
    }
    st.dragRow = -1;
    // 问号气泡：抬手即收起（按下显示、松开取消 —— 触摸端与鼠标统一这一条）
    st.helpCard = -1;
}

bool wheel(WindowInstance& win, const Vec2& m, float delta) {
    return g_dropdowns.handleWheel(win, m, delta);
}

}} // namespace gset / ui