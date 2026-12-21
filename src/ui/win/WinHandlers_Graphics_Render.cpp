#include "WinHandlers_Graphics_Internal.h"
#include "core/Log.h"   // TEMP-PROBE 日志

namespace ui {

namespace gset {

Color col(const Color& base, float a255, float alpha) {
    return Color(base.r, base.g, base.b, a255 / 255.0f * alpha);
}

// 全屏态唯一底色口径（用户 2026-12-10 定）：系统主题面色的 20% 不透明度。
// 整屏底、顶部横带、左侧导航面板、参数卡片全部用这一个 —— 不再各画一档
// （以前是黑 40% / 卡片 210 / 导航 245 三档叠着，越叠越闷）。颜色跟主题走，换主题自动变。
static constexpr float kFsBgAlpha = 0.20f;
static Color fsBase(const ThemeColors& c, float alpha) {
    const Color b = surfaceBase(c);
    return Color(b.r, b.g, b.b, kFsBgAlpha * alpha);
}

void drawCardBox(RenderDevice* dev, const Rect& r, float alpha, bool square) {
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    // 全屏态传 square：卡片跟左侧导航一样铺满、直角、同一个 20% 系统色底（用户 2026-12-10）
    const float rad = metrics::kCardRadius * s * g_uiCtx.radiusScale();
    if (square) {
        fillRectAA(dev, r, fsBase(c, alpha));
        drawBorder(dev, r, col(c.inputBorder, metrics::kCardBorderAlpha, alpha), g_uiCtx.borderWidth());
        return;
    }
    drawRoundedRect(dev, r, col(surfaceCard(c), metrics::kCardBgAlpha, alpha), rad);
    drawRoundedBorder(dev, r, col(c.inputBorder, metrics::kCardBorderAlpha, alpha),
                      g_uiCtx.borderWidth(), rad);
}

void drawFoldIcon(RenderDevice* dev, const Rect& r, bool expand, float alpha) {
    const float s = g_uiCtx.scale;
    const Color fg(1, 1, 1, alpha);
    const float cx = r.pos.x + r.size.x * 0.5f;
    const float cy = r.pos.y + r.size.y * 0.5f;
    const float hw = 4.4f * s;
    const float hh = 2.3f * s;
    const float gap = 2.0f * s;
    const float th = 1.5f * s;
    for (int i = 0; i < 2; ++i) {
        const float oy = cy + (i == 0 ? -gap : gap);
        if (expand) {
            drawLine(dev, cx - hw, oy - hh, cx, oy + hh, th, fg);
            drawLine(dev, cx, oy + hh, cx + hw, oy - hh, th, fg);
        } else {
            drawLine(dev, cx - hw, oy + hh, cx, oy - hh, th, fg);
            drawLine(dev, cx, oy - hh, cx + hw, oy + hh, th, fg);
        }
    }
}

// rowIdx = 该行在这次行表里的下标：延迟项（defer）只认「正在拖的那一行」的临时值，
// 否则拖任何一条延迟滑条，别的延迟滑条也会显示同一个临时值（看着像一起变）。
float sliderValue(const Row& r, const State& st, int rowIdx) {
    if (r.defer && st.dragRow >= 0 && st.dragRow == rowIdx) return st.pendingScale;
    if (r.ftarget != nullptr) return *r.ftarget;
    if (r.get != nullptr) return r.get(r.self);
    return 0.0f;
}

void rowSetFloat(const Row& r, float v) {
    if (r.defer) return;
    if (r.ftarget != nullptr) { *r.ftarget = v; return; }
    if (r.set != nullptr) r.set(r.self, v);
}

bool rowBool(const Row& r) {
    if (frameIndexOf(r.act) >= 0) return actChecked(r.act);
    if (r.act == RA_FULLSCREEN) return actChecked(r.act);
    if (r.btarget != nullptr) return *r.btarget;
    if (r.get != nullptr) return r.get(r.self) > 0.5f;
    return false;
}

static const char* KEYPAD_NUM_ID = "keypad_numeric";

void beginCounterEdit(WindowInstance& win, State& st, const Row* rows, int i) {
    const Row& r = rows[i];
    char buf[48];
    std::snprintf(buf, sizeof(buf), r.fmt, (double)sliderValue(r, st, -1));
    st.counterEdit.buf = buf;
    st.counterEdit.caret = (int)st.counterEdit.buf.size();
    st.counterRow = i;
    st.counterPage = win.tabSel;
    st.counterRowData = r;
    st.counterEdit.onCommit = [&st](const std::string& s) {
        if (st.counterRow < 0) return;
        const Row& rr = st.counterRowData;
        if (rr.set == nullptr) return;
        std::string num;
        for (char ch : s)
            if ((ch >= '0' && ch <= '9') || ch == '.' || ch == '-') num += ch;
        if (num.empty() || num == "-") return;
        float v = (float)std::atof(num.c_str());
        if (v < rr.fmin) v = rr.fmin;
        if (v > rr.fmax) v = rr.fmax;
        rr.set(rr.self, v);
    };
    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.counterEdit);
    bindKeypadTarget(false, &st.counterEdit, TEXT_OWNER_WINDOW, win.id);
    if (!g_layerStack.findWindowByConfig(KEYPAD_NUM_ID))
        g_winMgr.openWindow(KEYPAD_NUM_ID);
}

void render(RenderDevice* dev, WindowInstance& win, float alpha,
               const SettingsVariant& v) {
    ThemeColors& c = currentColors();
    State& st = win.getState<State>();
    // 只读回一次：每帧都读回会把用户的翻页 / 折叠点击覆盖掉（按钮点不动）
    if (!st.sessRestored) {
        int savedFs = 0;
        bool savedTwoCol = false;
        float savedScroll[MAX_PAGES] = {};
        persist::restoreSession(v.regionId, win.tabSel, st.collapsed, st.secCollapsed, v.pageCount,
                                savedFs, savedTwoCol, savedScroll);
        st.sessRestored = true;
        if (savedFs == 1) fsSetMode(win, st, true);   // 全屏形态与窗口几何一起恢复
        st.fsTwoCol = savedTwoCol;
        st.pendingScroll = savedScroll[win.tabSel];
    }
    if (win.tabSel < 0 || win.tabSel >= v.pageCount) win.tabSel = 0;
    const int page = win.tabSel;
    const Layout L = layout(win, v);
    const float s = g_uiCtx.scale;

    // ---- 透明全屏模式：整屏一层 20% 系统色底（用户 2026-12-10 重写口径）----
    // 全屏态窗口是透明的（transparentOverride），系统不画底板，这一层就是全部背景；
    // 颜色跟主题面走，只有 20% 不透明度 —— 底下的画面还看得见，不再是压住一切的 40% 黑。
    const bool fs = fsFullscreen(win);
    if (fs) {
        fillRectAA(dev, Rect(Vec2(0.0f, 0.0f), Vec2((float)g_uiCtx.winW, (float)g_uiCtx.winH)),
                   fsBase(c, alpha));
    }

    const float navRad = metrics::kNavPanelRadius * s * g_uiCtx.radiusScale();
    // 左侧导航：全屏态与其他下层 UI 同口径同透明度（20% 系统色），标准模式仍是原来的 panel 色
    drawLeftRoundedRect(dev, L.nav, fs ? fsBase(c, alpha) : col(surfaceAlt(c), 245.0f, alpha), navRad);
    drawLeftRoundedBorder(dev, L.nav, col(c.accent, 60.0f, alpha), g_uiCtx.borderWidth(), navRad);

    // ---- 全屏态：顶部一横（同样是 20% 系统色），标题与三枚按钮都落在这条上（用户 2026-12-10）----
    // 与整屏底同色同透明度，靠一条 1px 分隔线把这条带与下层 UI 分开，不再靠加深底色。
    const float headH = fs ? wbtn::titleBarHeight(win) : 0.0f;
    if (fs) {
        fillRectAA(dev, Rect(Vec2(win.x, win.y), Vec2(win.w, headH)), fsBase(c, alpha));
        fillRectAA(dev, Rect(Vec2(win.x, win.y + headH - s), Vec2(win.w, s)),
                   col(c.inputBorder, 120.0f, alpha));
    }

    for (int i = 0; i < v.pageCount; i++) {
        const Rect& r = L.navItem[i];
        const bool selected = (page == i);
        const bool hover = (st.hoverNav == i);
        if (selected) {
            drawRoundedRect(dev, r, col(c.tabBg, 190.0f, alpha),
                            metrics::kNavRadius * s * g_uiCtx.radiusScale());
            drawRoundedRect(dev, Rect(Vec2(r.pos.x - metrics::kNavBarGapX * s,
                                           r.pos.y + metrics::kNavBarInsetY * s),
                                      Vec2(metrics::kNavBarW * s,
                                           r.size.y - metrics::kNavBarInsetY * 2.0f * s)),
                            col(c.accent, 255.0f, alpha), metrics::kNavBarW * 0.5f * s);
        } else if (hover) {
            drawRoundedRect(dev, r, col(c.tabBg, 110.0f, alpha),
                            metrics::kNavRadius * s * g_uiCtx.radiusScale());
        }
        Rect nameR(Vec2(r.pos.x + metrics::kNavTextPadX * s, r.pos.y + metrics::kNavTextTop * s),
                   Vec2(r.size.x - metrics::kNavTextPadX * 2.0f * s, metrics::kNavTextH * s));
        Rect subR(Vec2(r.pos.x + metrics::kNavTextPadX * s, r.pos.y + metrics::kNavSubTop * s),
                  Vec2(r.size.x - metrics::kNavTextPadX * 2.0f * s, metrics::kNavSubH * s));
        wctl::drawTextScaled(dev, g_uiCtx.font, v.pages[i].nav, nameR,
                             selected ? col(c.accent, 255.0f, alpha)
                                      : col(c.text, fs ? (hover ? 255.0f : 225.0f)
                                                      : (hover ? 215.0f : 165.0f), alpha),
                             metrics::kFontNav, 0);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, v.pages[i].sub, subR,
                             col(c.text, fs ? (selected ? 225.0f : 175.0f)
                                            : (selected ? 180.0f : 110.0f), alpha),
                             metrics::kFontNavSub, 0);
    }

    wctl::drawTextScaled(dev, g_uiCtx.font, v.headTitle, L.title,
                         col(c.title, fs ? 255.0f : 250.0f, alpha), metrics::kFontHeadTitle, 0);

    RegionRequest req;
    req.x = L.scrollR.pos.x - win.x;
    req.y = L.scrollR.pos.y - win.y;
    req.w = L.scrollR.size.x;
    req.h = L.scrollR.size.y;
    req.tabId = page;
    req.id = v.regionId;
    RegionHandle h = g_regions.begin(dev, win, req);
    if (!h.valid) { g_dropdowns.renderPopups(dev, win, alpha); return; }

    Row rows[MAX_ROWS];
    const int n = buildRows(rows, st, page, v);
    if (st.lastTickPage != page) { st.lastTickPage = page; }   // 换页首帧不把旧页滚动值记到新页
    st.mode = g_uiCtx.frameMode();
    if (!st.themeDirty) st.themeSel = ui::kernel::themeIndex();   // 未在改这一行时，显示当前真实主题
    if (!st.resDirty) st.res = wx::shared::quality::uiOptionOfLevel(wx::shared::quality::uiLevel());
    if (!st.gameResDirty) st.gameRes = wx::shared::quality::uiOptionOfLevel(wx::shared::quality::gameLevel());
    if (!st.capDirty) st.cap = wx::shared::fps::indexOfCap(wx::shared::fps::state().uiCap);
    if (!st.backendDirty) st.backend = appBackendIsVulkan() ? 1 : 0;
    // 落盘比对也走「全量行表」：设置页现在有两页（界面 / 操作），
    // 只按当前页序列化会把另一页的键丢掉（用户 2026-12-08 加操作页时一并修正）。
    // 2026-12-12：不再限定玩家变体 —— 模组参数页改的是同一批 sky.* 目标，
    // 只在设置页 tick 的话，模组页里调完值不落盘。快照表永远是玩家全量表，
    // 所以任何一个变体渲染都拿同一份快照比对，不会写出空表。
    {
        Row all[MAX_ROWS];
        const int an = buildPlayerRows(all, st);
        persist::tick(all, an, v.regionId, win.tabSel, st.collapsed, st.secCollapsed, v.pageCount,
                      st.fsMode, st.fsTwoCol, g_regions.getScroll(win.id, v.regionId));   // 设置落盘检查（值变了且静默 0.6s 写一次）
    }

    for (int i = 0; i < n; i++)
        if (rows[i].kind == RK_HINT && rows[i].label != nullptr)
            g_uiCtx.smallFont->ensureGlyphs(dev, rows[i].label);

    Geo G;
    layoutContent(win, rows, n, h.contentW, h.clipY - h.scrollY, G, v, st, page);

    for (int i = 0; i < G.cardN; i++) {
        const CardGeom& cg = G.card[i];
        drawCardBox(dev, cg.box, alpha, fs);
        if (cg.title == nullptr) continue;

        const bool hover = (st.hoverCard == i);
        const Color titleCol = cg.em ? c.accent : c.title;
        if (cg.em) {
            const float s = g_uiCtx.scale;
            const float rad = metrics::kCardRadius * s * g_uiCtx.radiusScale();
            drawRoundedBorder(dev, cg.box, col(c.accent, 150.0f, alpha), 1.4f * s, rad);
        }
        // 问号按钮：正方形底 + 中间问号 png（说明文字的家，用户 2026-12-10）
        {
            const bool on = (st.helpCard == i) || (st.hoverHelp == i);
            wbtn::drawIconBtnBg(dev, cg.helpR, on, alpha);
            if (!wctl::drawGlyphPng(dev, "help", cg.helpR, alpha, Color(1, 1, 1, alpha), 0.62f))
                wctl::drawTextScaled(dev, g_uiCtx.smallFont, "?", cg.helpR,
                                     col(c.text, 235.0f, alpha), 11.0f, 1);
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, cg.title, cg.titleR,
                             col(titleCol, hover ? 255.0f
                                                 : (fs ? 255.0f : (cg.em ? 245.0f : 235.0f)),
                                 alpha),
                             metrics::kFontCardTitle, 0);

        const float cx = cg.markR.pos.x + cg.markR.size.x * 0.5f;
        const float cy = cg.markR.pos.y + cg.markR.size.y * 0.5f;
        const float hw = cg.markR.size.y * (hover ? 0.29f : 0.26f);
        const float hh = cg.markR.size.y * (hover ? 0.22f : 0.20f);
        const Color mark = col(c.accent, hover ? 255.0f : 205.0f, alpha);
        if (cg.collapsed)
            fillTriangle(dev, cx - hw, cy - hh, cx + hw, cy - hh, cx, cy + hh, mark);
        else
            fillTriangle(dev, cx - hw, cy + hh, cx + hw, cy + hh, cx, cy - hh, mark);
    }

    // 行名 / 值文本：全屏态底是 20% 半透明的，文字再压 alpha 就会「跟着透明」——
    // 全屏提到实色，标准模式保留原来的灰阶层次（用户 2026-12-10）。
    const Color lbl(c.text.r, c.text.g, c.text.b, (fs ? 1.0f : 185.0f / 255.0f) * alpha);
    for (int i = 0; i < n; i++) {
        const Row& r = rows[i];
        const RowGeom& g = G.row[i];
        if (r.kind == RK_GROUP) continue;
        if (g.label.size.y <= 0.0f) continue;
        if (r.kind == RK_SECTION) {
            const bool hov = (st.hoverSection == i);
            wctl::drawTextScaled(dev, g_uiCtx.font, r.label, g.label,
                                 col(c.accent, hov ? 255.0f : (fs ? 235.0f : 195.0f), alpha),
                                 metrics::kFontSection, 0);
            const float cx = g.mark.pos.x + g.mark.size.x * 0.5f;
            const float cy = g.mark.pos.y + g.mark.size.y * 0.5f;
            const float hw = g.mark.size.y * (hov ? 0.30f : 0.26f);
            const float hh = g.mark.size.y * (hov ? 0.24f : 0.20f);
            const Color mk = col(c.accent, hov ? 255.0f : 205.0f, alpha);
            const bool folded = G.secIdx[i] >= 0 && G.secIdx[i] < 64 &&
                                (st.secCollapsed[page] & (1ull << G.secIdx[i])) != 0ull;
            if (folded)
                fillTriangle(dev, cx - hw, cy - hh, cx + hw, cy - hh, cx, cy + hh, mk);
            else
                fillTriangle(dev, cx - hw, cy + hh, cx + hw, cy + hh, cx, cy - hh, mk);
            continue;
        }
        if (r.kind == RK_HINT) continue;   // 说明文字进问号气泡，不再占行
        if (r.label != nullptr)
            wctl::drawTextLeftFit(dev, g_uiCtx.font, r.label, g.label, lbl);

        if (r.kind == RK_CHECKS) {
            for (int k = 0; k < r.itemCount; ++k) {
                const CheckSeg seg = checkStripSeg(g.ctrl, r.itemCount, k);
                wctl::drawCheck(dev, seg.box, actChecked(r.acts[k]),
                                stripItemHover(st, i, k), alpha);
                wctl::drawTextLeftFit(dev, g_uiCtx.font, r.items[k], seg.text, lbl);
            }
            continue;
        }
        if (r.kind == RK_DROPDOWN) {
            std::snprintf(ddIds[i], sizeof(ddIds[i]), "%s_dd_%d_%d", v.regionId, page, i);
            int*  target = r.itarget;
            bool* dirty  = r.idirty;
            if (target == nullptr && r.get != nullptr) {
                if (optDirty[i]) {
                    optDirty[i] = false;
                    if (r.set != nullptr) r.set(r.self, (float)optVal[i]);
                }
                optVal[i] = (int)r.get(r.self);
                target = &optVal[i];
                dirty  = &optDirty[i];
            }
            DropdownRequest dr;
            dr.btnRect = g.ctrl;
            dr.items = r.items;
            dr.itemCount = r.itemCount;
            dr.selected = target ? *target : 0;
            dr.target = target;
            dr.dirty = dirty;
            dr.id = ddIds[i];
            dr.font = g_uiCtx.font;
            dr.itemH = 28.0f * s;
            dr.upBound = L.scrollR.pos.y;
            dr.downBound = L.scrollR.pos.y + L.scrollR.size.y;
            g_dropdowns.draw(dev, win, dr, alpha);
        } else if (r.kind == RK_SLIDER) {
            const float v = sliderValue(r, st, i);
            float t = (r.fmax > r.fmin) ? (v - r.fmin) / (r.fmax - r.fmin) : 0.0f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            const bool active = (st.dragRow == i) || (st.hoverSlider && st.dragRow < 0);
            wctl::drawSlider(dev, g.ctrl, t, active, alpha);
            const float shown = (r.defer && st.dragRow == i) ? st.pendingScale : v;
            char vb[32];
            if (r.read != nullptr) {
                r.read(r.self, vb, (int)sizeof(vb));
                wctl::drawTextLeftFit(dev, g_uiCtx.smallFont, vb, g.value, lbl);
            } else {
                std::snprintf(vb, sizeof(vb), r.fmt, (double)(shown * r.vscale));
                wctl::drawTextScaled(dev, g_uiCtx.smallFont, vb, g.value, lbl,
                                     metrics::kFontValue, 2);
            }
        } else if (r.kind == RK_SLIDERSTEP) {
            const float v = sliderValue(r, st, i);
            float t = (r.fmax > r.fmin) ? (v - r.fmin) / (r.fmax - r.fmin) : 0.0f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            const bool active = (st.dragRow == i) || (st.hoverSlider && st.dragRow < 0);
            wctl::drawSlider(dev, g.ctrl, t, active, alpha);
            char vb[32];
            std::snprintf(vb, sizeof(vb), r.fmt, (double)v);
            wctl::drawTextScaled(dev, g_uiCtx.smallFont, vb, g.value, lbl,
                                 metrics::kFontValue, 2);
            wctl::drawBtnSecondary(dev, g.minus, u8"− 1",
                                   st.hoverRow == i && st.hoverPart == 0, alpha);
            wctl::drawBtnSecondary(dev, g.plus, u8"+ 1",
                                   st.hoverRow == i && st.hoverPart == 2, alpha);
        } else if (r.kind == RK_BTNSTRIP) {
            for (int k = 0; k < r.itemCount; ++k) {
                const Rect bb = btnStripSeg(g.ctrl, r.itemCount, k);
                wctl::drawBtnSecondary(dev, bb, r.items[k], stripItemHover(st, i, k), alpha);
            }
        } else if (r.kind == RK_STEPQUICK) {
            TextInputSystem& tis = g_winMgr.textInput();
            const bool editing = tis.focused(st.counterEdit) &&
                                 st.counterRow == i && st.counterPage == page;
            char vb[48];
            if (editing) std::snprintf(vb, sizeof(vb), "%s", st.counterEdit.buf.c_str());
            else std::snprintf(vb, sizeof(vb), r.fmt, (double)sliderValue(r, st, i));
            wctl::drawStepper(dev, g.minus, g.value, g.plus, vb,
                              st.hoverRow == i && st.hoverPart == 0,
                              st.hoverRow == i && st.hoverPart == 2,
                              g_uiCtx.font, g_uiCtx.bigFont,
                              editing, editing && tis.caretOn(),
                              editing ? st.counterEdit.caret : -1,
                              st.hoverRow == i && st.hoverPart == 1);
            for (int k = 0; k < r.itemCount; ++k) {
                const Rect bb = btnStripSeg(g.ctrl, r.itemCount, k);
                wctl::drawBtnSecondary(dev, bb, r.items[k], stripItemHover(st, i, k), alpha);
            }
        } else if (r.kind == RK_STEPPER) {
            TextInputSystem& tis = g_winMgr.textInput();
            const bool editing = tis.focused(st.counterEdit) &&
                                 st.counterRow == i && st.counterPage == page;
            char vb[48];
            if (editing) std::snprintf(vb, sizeof(vb), "%s", st.counterEdit.buf.c_str());
            else std::snprintf(vb, sizeof(vb), r.fmt, (double)sliderValue(r, st, i));
            wctl::drawStepper(dev, g.minus, g.value, g.plus, vb,
                              st.hoverRow == i && st.hoverPart == 0,
                              st.hoverRow == i && st.hoverPart == 2,
                              g_uiCtx.font, g_uiCtx.bigFont,
                              editing, editing && tis.caretOn(),
                              editing ? st.counterEdit.caret : -1,
                              st.hoverRow == i && st.hoverPart == 1);
        } else if (r.kind == RK_BUTTON) {
            wctl::drawBtnSecondary(dev, g.ctrl, r.label, st.hoverRow == i, alpha);
        } else if (r.kind == RK_READOUT) {
            char buf[128] = "--";
            if (r.read != nullptr) r.read(r.self, buf, (int)sizeof(buf));
            wctl::drawTextLeftFit(dev, g_uiCtx.smallFont, buf, g.ctrl, lbl);
        } else {   // RK_TOGGLE
            wctl::drawToggle(dev, g.ctrl, rowBool(r), alpha);
        }
    }

    g_regions.end(dev, h, G.totalH);
    // 读回上次滚动位置：等内容总高已交回 RegionSystem 再设，避免被 0 高度 clamp 掉
    if (st.pendingScroll >= 0.0f) {
        const float cur = g_regions.getScroll(win.id, v.regionId);
        g_regions.scrollBy(win.id, v.regionId, 0.0f, st.pendingScroll - cur);
        st.pendingScroll = -1.0f;
    }

    // ---- 问号气泡：鼠标停留 / 触摸点开的卡片，把它原本那几条说明一起显示 ----
    // 说明文字不再常驻占位（用户 2026-12-10「废话文学太多」），只在需要时弹出来。
    {
        const int aidx = (st.helpCard >= 0) ? st.helpCard : st.hoverHelp;
        if (aidx >= 0 && aidx < G.cardN && G.card[aidx].title != nullptr) {
            const CardGeom& cg = G.card[aidx];
            const float pad = metrics::kHelpBubblePad * s;
            const float lineH = metrics::kHintH * s;
            const float bw = std::fmin(cg.box.size.x, 520.0f * s);
            const float textW = bw - pad * 2.0f - metrics::kHintTextPad * s;
            int lines = 0;
            for (int k = cg.first; k < cg.first + cg.count && k < n; ++k)
                if (rows[k].kind == RK_HINT && rows[k].label != nullptr)
                    lines += hintLineCount(rows[k].label, textW, lineH);
            if (lines > 0) {
                const float bh = (float)lines * lineH + pad * 2.0f;
                float bx = cg.box.pos.x + metrics::kCardPad * s;
                float by = cg.box.pos.y + metrics::kCardHeadH * s + metrics::kHintTextPad * s;
                const float padB = metrics::kCardPad * s;
                if (by + bh > (float)g_uiCtx.winH - padB) by = (float)g_uiCtx.winH - padB - bh;
                if (by < padB) by = padB;
                const Rect bubble(Vec2(bx, by), Vec2(bw, bh));
                const float rad = metrics::kCardRadius * s * g_uiCtx.radiusScale();
                drawRoundedRect(dev, bubble, col(surfaceCard(c), 252.0f, alpha), rad);
                drawRoundedBorder(dev, bubble, col(c.accent, 150.0f, alpha),
                                  g_uiCtx.borderWidth(), rad);
                float ty = by + pad;
                for (int k = cg.first; k < cg.first + cg.count && k < n; ++k) {
                    if (rows[k].kind != RK_HINT || rows[k].label == nullptr) continue;
                    const int ln = hintLineCount(rows[k].label, textW, lineH);
                    if (ln <= 0) continue;
                    drawHintLines(dev, rows[k].label,
                                  Rect(Vec2(bx + pad, ty), Vec2(textW, (float)ln * lineH)),
                                  col(c.text, fs ? 235.0f : 175.0f, alpha), lineH);
                    ty += (float)ln * lineH;
                }
            }
        }
    }

    if (G.cardN > 1) {
        const uint64_t full = (G.cardN >= 64) ? ~0ull : ((1ull << G.cardN) - 1ull);
        const bool anyCollapsed = (st.collapsed[page] & full) != 0ull;
        wbtn::drawIconBtnBg(dev, L.foldBtn, st.hoverFold, alpha);
        drawFoldIcon(dev, L.foldBtn, anyCollapsed, alpha);
    }

    if (st.resDirty) {
        st.resDirty = false;
        wx::shared::quality::setUiLevel(wx::shared::quality::uiLevelOfOption(st.res));
    }    if (st.gameResDirty) {
        st.gameResDirty = false;
        wx::shared::quality::setGameLevel(wx::shared::quality::uiLevelOfOption(st.gameRes));
    }
    if (st.capDirty) {
        st.capDirty = false;
        wx::shared::fps::setUiCap(wx::shared::fps::capOfIndex(st.cap));
    }
    if (st.backendDirty) {
        st.backendDirty = false;
        const int cur = appBackendIsVulkan() ? 1 : 0;
        if (st.backend != cur) {
            if (st.backend == 1 && !appVulkanAvailable()) {
                st.backend = cur;
            } else if (AppWindow* a = currentApp()) {
                a->requestBackendSwitch();
            }
        }
    }

    // ---- 右上角按钮排：形态开关 + 全屏态自绘关闭钮 ----
    // 底一律走 `wbtn::drawIconBtnBg`（系统图标钮唯一实现：圆角 4×scale、hover 变 accent），
    // 这样三枚按钮（关闭 / 折叠 / 形态开关）的圆润完全一致 —— 自己填矩形+描边会变成直角，
    // 跟折叠钮并排就露馅（用户 2026-12-10 报「圆润有问题」）。
    if (v.fsToggle) {
        const Rect sw = fsSwitchRect(win);
        wbtn::drawIconBtnBg(dev, sw, st.hoverFs, alpha);
        // 图案：中间小方框 + 四角短斜线。标准模式斜线朝外（展开全屏），全屏朝内（收回小窗）。
        const float ccx = sw.pos.x + sw.size.x * 0.5f;
        const float ccy = sw.pos.y + sw.size.y * 0.5f;
        const float hw = sw.size.x * 0.22f;
        const float len = sw.size.x * 0.15f;
        const Color ic = Color(1.0f, 1.0f, 1.0f, 0.92f * alpha);
        drawBorder(dev, Rect(Vec2(ccx - hw, ccy - hw), Vec2(hw * 2.0f, hw * 2.0f)),
                   ic, 1.1f * s);
        const float dir = fs ? -1.0f : 1.0f;
        for (int k = 0; k < 4; ++k) {
            const float sx = (k & 1) ? 1.0f : -1.0f;
            const float sy = (k & 2) ? 1.0f : -1.0f;
            const float x0 = ccx + sx * hw;
            const float y0 = ccy + sy * hw;
            drawLine(dev, x0, y0, x0 + sx * len * dir, y0 + sy * len * dir, 1.3f * s, ic);
        }
    }
    if (fs && v.fsToggle && win.hasClose()) {
        // 全屏态「一行 2 选项」开关：形态开关左边一格，只在全屏出现（用户 2026-12-10）。
        // 图案 = 两竖条（开 = 实心 accent，关 = 白描边），跟按钮排同一套底（drawIconBtnBg）。
        const Rect tr = fsTwoColRect(win);
        wbtn::drawIconBtnBg(dev, tr, st.hoverFsTwoCol, alpha);
        const float tc = tr.size.x * 0.5f;
        const float barW = tr.size.x * 0.13f;
        const float barH = tr.size.y * 0.42f;
        const Color off = Color(1.0f, 1.0f, 1.0f, 0.92f * alpha);
        const Color on  = Color(c.accent.r, c.accent.g, c.accent.b, 0.95f * alpha);
        const Color bc  = st.fsTwoCol ? on : off;
        for (int k = 0; k < 2; ++k) {
            const float bx = tr.pos.x + tc + (k == 0 ? -1.0f : 1.0f) * (barW * 0.85f) - barW * 0.5f;
            const Rect bar(Vec2(bx, tr.pos.y + tc - barH * 0.5f), Vec2(barW, barH));
            if (st.fsTwoCol) fillRectAA(dev, bar, bc);
            else drawBorder(dev, bar, bc, 1.2f * s);
        }
        const Rect cr = fsCloseRect(win);
        wbtn::drawIconBtnBg(dev, cr, win.hoverClose, alpha);
        const float ccx = cr.pos.x + cr.size.x * 0.5f;
        const float ccy = cr.pos.y + cr.size.y * 0.5f;
        const float d = cr.size.x * 0.24f;
        const Color xc = Color(1.0f, 1.0f, 1.0f, 0.92f * alpha);
        drawLine(dev, ccx - d, ccy - d, ccx + d, ccy + d, 1.6f * s, xc);
        drawLine(dev, ccx - d, ccy + d, ccx + d, ccy - d, 1.6f * s, xc);
    }

    g_dropdowns.renderPopups(dev, win, alpha);
}

}} // namespace gset / ui
