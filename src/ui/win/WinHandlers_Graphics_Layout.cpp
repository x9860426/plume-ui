#include "WinHandlers_Graphics_Internal.h"

namespace ui {

namespace gset {
bool fsFullscreen(const WindowInstance& win);

bool fsFullscreen(const WindowInstance& win) {
    return win.w >= (float)g_uiCtx.winW - 1.0f && win.h >= (float)g_uiCtx.winH - 1.0f;
}

Rect fsSwitchRect(const WindowInstance& win) {
    // 右上角按钮排里的一格：关闭（最右）→ 折叠 → 形态开关（用户 2026-12-10 要求挪到右上角、
    // 与关闭/折叠排成一列、同样正方形）。
    const Rect closeR = wbtn::closeBtnRect(win);
    const float bs = wbtn::btnSize(win);
    return Rect(Vec2(closeR.pos.x - (bs + wbtn::btnGap()) * 2.0f, closeR.pos.y), Vec2(bs, bs));
}

Rect fsTwoColRect(const WindowInstance& win) {
    // 形态开关左边一格：全屏态才有的「参数区一行 2 选项」开关（用户 2026-12-10）。
    const Rect sw = fsSwitchRect(win);
    const float bs = wbtn::btnSize(win);
    return Rect(Vec2(sw.pos.x - bs - wbtn::btnGap(), sw.pos.y), Vec2(bs, bs));
}

Rect fsCloseRect(const WindowInstance& win) {
    // 与系统标题栏的关闭钮同位置同尺寸（方形）：全屏态虽然不画 chrome，
    // 按钮位置仍要和标准模式一致，用户才不用换手（用户 2026-12-10）。
    return wbtn::closeBtnRect(win);
}

void fsSetMode(WindowInstance& win, State& st, bool on) {
    if (on == (st.fsMode == 1)) return;
    if (on) {
        st.fsKeepX = win.x; st.fsKeepY = win.y;
        st.fsKeepW = win.w; st.fsKeepH = win.h;
        st.fsKeepAnchor = win.anchor;
        st.fsMode = 1;
        win.transparentOverride = true;   // 不画系统底板/标题栏，整屏自己做
        win.anchor = ANCHOR_FREE;         // 全屏是绝对几何，别让 rel 重排
        win.x = 0.0f; win.y = 0.0f;
        win.w = (float)g_uiCtx.winW; win.h = (float)g_uiCtx.winH;
        win.dragging = false;
        win.resizing = false;
    } else {
        st.fsMode = 0;
        win.transparentOverride = false;
        // 退出全屏：优先按逻辑尺寸 × 当前 scale 恢复（全屏期间改过缩放也正确）；
        // 没有逻辑尺寸（异常几何）才退回进入时记的像素
        if (win.baseW > 0.0f && win.baseH > 0.0f) {
            win.w = win.baseW * g_uiCtx.scale;
            win.h = win.baseH * g_uiCtx.scale;
        } else if (st.fsKeepW > 1.0f) {
            win.w = st.fsKeepW; win.h = st.fsKeepH;
        }
        win.x = st.fsKeepX; win.y = st.fsKeepY;
        win.anchor = st.fsKeepAnchor;
        win.syncRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);
    }
}

void update(WindowInstance& win, float) {
    State& st = win.getState<State>();
    if (st.fsMode != 1) return;
    // 全屏态每帧钉几何：拖窗口 / 系统重排 / 缩放都不许把它拽回小窗尺寸
    win.transparentOverride = true;
    win.anchor = ANCHOR_FREE;
    win.x = 0.0f; win.y = 0.0f;
    win.w = (float)g_uiCtx.winW; win.h = (float)g_uiCtx.winH;
}

Layout layout(const WindowInstance& win, const SettingsVariant& v) {
    using namespace metrics;
    const float s = g_uiCtx.scale;
    // 有系统标题栏的窗（沙盘设置）：整块内容从标题栏下沿起算；F4 无标题栏 → titleH = 0，几何不变
    const float titleH = win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f;
    // 全屏态：顶部有一条横带（40% 黑），「设置」标题搬进横带左侧、三枚按钮在横带右端，
    // 横带以下直接就是纯选项（导航项 + 内容），中间不再留标题空白（用户 2026-12-10）。
    const bool fs = fsFullscreen(win);
    const float headH = fs ? wbtn::titleBarHeight(win) : titleH;
    Layout L;
    L.nav = Rect(Vec2(win.x, win.y + headH), Vec2(kNavW * s, win.h - headH));
    if (fs) {
        // 标题在横带里垂直居中、左对齐
        L.title = Rect(Vec2(win.x + kPad * s, win.y + (headH - kTitleH * s) * 0.5f),
                       Vec2(kNavW * s, kTitleH * s));
    } else {
        L.title = Rect(Vec2(win.x + (kNavInset + kNavTextPadX) * s,
                            win.y + headH + kTitleTop * s),
                       Vec2(kNavW * s - (kNavInset + kNavTextPadX) * 2.0f * s, kTitleH * s));
    }
    const float ix = win.x + kNavInset * s;
    const float iw = kNavW * s - kNavInset * 2.0f * s;
    for (int i = 0; i < v.pageCount; i++) {
        const float y0 = fs ? (win.y + headH + kNavItemGap * s)      // 全屏：紧贴横带下沿
                            : (win.y + headH + kNavTop * s);         // 标准：原来的标题留白
        L.navItem[i] = Rect(Vec2(ix, y0 + (float)i * (kNavItemH + kNavItemGap) * s),
                            Vec2(iw, kNavItemH * s));
    }
    {
        const Rect closeR = wbtn::closeBtnRect(win);
        const float bs = wbtn::btnSize(win);
        L.foldBtn = Rect(Vec2(closeR.pos.x - bs - wbtn::btnGap(), closeR.pos.y),
                         Vec2(bs, bs));
    }
    L.contentX = win.x + kNavW * s + kPad * s;
    L.contentW = win.w - kNavW * s - kPad * 2.0f * s;
    // 全屏态内容区限宽居中：不加这条，卡片会被拉成一条横贯整屏的超宽条
    if (fs) {
        const float maxW = 1080.0f * s;
        if (L.contentW > maxW) {
            L.contentX += (L.contentW - maxW) * 0.5f;
            L.contentW = maxW;
        }
    }
    // 内容滚动容器：全屏态跟左侧导航同一口径 —— 从横带下沿一直铺到窗口底，上下不留白
    //（用户 2026-12-10：右侧上下还有空间、左侧却占满，要照左侧来）。
    const float contTop = headH + (fs ? 0.0f : kContentTop * s);
    const float contBot = fs ? 0.0f : kContentBot * s;
    L.scrollR = Rect(Vec2(L.contentX, win.y + contTop),
                     Vec2(L.contentW, win.h - contTop - contBot));
    return L;
}

float contentWidthFor(const WindowInstance& win, const SettingsVariant& v) {
    const float cw = g_regions.getContentW(win.id, v.regionId);
    if (cw > 1.0f) return cw;
    return layout(win, v).contentW;
}

float scrollFor(const WindowInstance& win, const SettingsVariant& v) {
    return g_regions.getScroll(win.id, v.regionId);
}

int frameIndexOf(RowAct a) {
    switch (a) {
    case RA_FRAME_WIN:    return 0;
    case RA_FRAME_NONE:   return 1;
    case RA_FRAME_ENGINE: return 2;
    default:              return -1;
    }
}

float rowLabelW(const char* label, float rowH) {
    if (label == nullptr || label[0] == '\0') return 0.0f;
    return wctl::measureTextForHeight(g_uiCtx.font, label, rowH)
           + metrics::kLabelGapAfter * g_uiCtx.scale;
}

Rect btnStripSeg(const Rect& strip, int itemCount, int i) {
    const float s = g_uiCtx.scale;
    const float segW = strip.size.x / (float)itemCount;
    const float gap = metrics::kStripGap * s;
    const float bh = metrics::kBtnH * s;
    return Rect(Vec2(strip.pos.x + segW * (float)i + gap * 0.5f,
                     strip.pos.y + (strip.size.y - bh) * 0.5f),
                Vec2(segW - gap, bh));
}

bool stripItemHover(const State& st, int row, int item) {
    return st.hoverStripRow == row && st.hoverCheck == item;
}

CheckSeg checkStripSeg(const Rect& strip, int itemCount, int i) {
    const float s = g_uiCtx.scale;
    const float segW = strip.size.x / (float)itemCount;
    const float cs = metrics::kCheckSize * s;
    const float gap = metrics::kCheckTextGap * s;
    const float x0 = strip.pos.x + segW * (float)i;
    CheckSeg g;
    g.box = Rect(Vec2(x0, strip.pos.y + (strip.size.y - cs) * 0.5f), Vec2(cs, cs));
    g.text = Rect(Vec2(x0 + cs + gap, strip.pos.y),
                  Vec2(segW - cs - gap * 2.0f, strip.size.y));
    return g;
}

bool actChecked(RowAct a) {
    if (frameIndexOf(a) >= 0) return g_uiCtx.frameMode() == frameIndexOf(a);
    if (a == RA_FULLSCREEN) return currentApp() != nullptr && currentApp()->window().isFullscreen();
    return false;
}

int hintNextLine(const char** p, float maxW, float lineH) {
    const char* text = *p;
    if (text == nullptr || maxW <= 1.0f || *text == '\0') return 0;
    Font* f = g_uiCtx.smallFont;
    if (!f || !f->isReady()) return 0;
    int used = 0;
    float lineW = 0.0f;
    const char* q = text;
    while (*q != '\0') {
        int len = 1;
        const unsigned char c0 = (unsigned char)*q;
        if (c0 >= 0xF0) len = 4;
        else if (c0 >= 0xE0) len = 3;
        else if (c0 >= 0xC0) len = 2;
        char glyph[5] = {0, 0, 0, 0, 0};
        for (int k = 0; k < len && q[k] != '\0'; ++k) glyph[k] = q[k];
        const float w = wctl::measureTextForHeight(f, glyph, lineH);
        if (used > 0 && lineW + w > maxW) break;
        used += len;
        lineW += w;
        q += len;
    }
    *p = text + used;
    return used;
}

int hintLineCount(const char* text, float maxW, float lineH) {
    const char* p = text;
    int lines = 0;
    while (p != nullptr && *p != '\0' && lines < metrics::kMaxHintLines) {
        if (hintNextLine(&p, maxW, lineH) <= 0) break;
        lines++;
    }
    return lines > 0 ? lines : 1;
}

void drawHintLines(RenderDevice* dev, const char* text,
                   const Rect& r, const Color& col, float lineH) {
    const float s = g_uiCtx.scale;
    const float maxW = r.size.x - metrics::kHintTextPad * s;
    char buf[metrics::kHintBufBytes];
    const char* p = text;
    float y = r.pos.y;
    const float bottom = r.pos.y + r.size.y + 0.5f;
    while (p != nullptr && *p != '\0' && y < bottom) {
        const char* lineStart = p;
        int len = hintNextLine(&p, maxW, lineH);
        if (len <= 0) break;
        if (len > (int)sizeof(buf) - 1) len = (int)sizeof(buf) - 1;
        for (int k = 0; k < len; ++k) buf[k] = lineStart[k];
        buf[len] = '\0';
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, buf, Vec2(r.pos.x, y), lineH, col);
        y += lineH;
    }
}

void layoutContent(const WindowInstance& win, const Row* rows, int n,
                   float contentW, float top, Geo& G, const SettingsVariant& v,
                   State& st, int page) {
    using namespace metrics;
    const float s = g_uiCtx.scale;
    const bool fs = fsFullscreen(win);
    float x = win.x + kNavW * s + kPad * s;
    float w = (contentW > 1.0f) ? contentW : layout(win, v).contentW;
    // 与 layout() 同口径：全屏态内容限宽居中（否则卡片横贯整屏）
    if (fs) {
        const float maxW = 1080.0f * s;
        if (w > maxW) { x += (w - maxW) * 0.5f; w = maxW; }
    }
    const uint64_t mask = (page >= 0 && page < MAX_PAGES) ? st.collapsed[page] : 0ull;
    const uint64_t mask2 = (page >= 0 && page < MAX_PAGES) ? st.secCollapsed[page] : 0ull;
    float y = top;
    for (int k = 0; k < MAX_ROWS; ++k) { G.secIdx[k] = -1; G.secFold[k] = false; }
    G.secN = 0;
    if (page >= 0 && page < MAX_PAGES && !st.secInit[page]) {
        st.secInit[page] = true;
        int sc = 0;
        uint64_t m2 = 0;
        for (int k = 0; k < n; ++k)
            if (rows[k].kind == RK_SECTION) {
                if (!rows[k].secOpen && sc < 64) m2 |= (1ull << sc);
                ++sc;
            }
        st.secCollapsed[page] = (sc >= 64) ? (m2 | ~((1ull << sc) - 1ull)) : m2;
    }

    int i = 0;
    while (i < n && G.cardN < MAX_CARDS) {
        const char* title = nullptr;
        bool emCard = false;
        if (rows[i].kind == RK_GROUP) { title = rows[i].label; emCard = rows[i].em; i++; }
        const int first = i;
        while (i < n && rows[i].kind != RK_GROUP) i++;
        const int count = i - first;
        if (count <= 0) continue;

        const int cardIdx = G.cardN;
        const bool collapsed = (mask & (1ull << cardIdx)) != 0ull;

        int curSec = -1;
        bool secHide = false;
        for (int k = first; k < i; ++k) {
            if (rows[k].kind == RK_SECTION) {
                curSec = G.secN++;
                secHide = (curSec < 64) && (mask2 & (1ull << curSec)) != 0ull;
            }
            G.secIdx[k] = curSec;
            G.secFold[k] = (rows[k].kind != RK_SECTION) && secHide;
        }

        // 全屏态可切「一行 2 选项」（用户 2026-12-10 要求）：两列并排，段标题占整行另起。
        const bool twoCol = fs && st.fsTwoCol;
        float bodyH = 0.0f;
        const float hintMaxW = w - (kCardPad * 2.0f + kHintTextPad) * s;
        const float hintLineH = kHintH * s;
        int bodyCol = 0;
        for (int k = first; k < i; k++) {
            if (G.secFold[k]) continue;
            // 说明文字不再占卡片高度：它收进卡片头的问号气泡里（用户 2026-12-10
            // 「废话文学太多」）。高度仍算一遍，气泡用它决定自身高度。
            if (rows[k].kind == RK_HINT && !G.secFold[k])
                G.hintLines[k] = hintLineCount(rows[k].label, hintMaxW, hintLineH);
            if (rows[k].kind == RK_HINT) continue;
            // 条件行（showIf 不满足）绘制与排布都不占位；这里算卡高也必须跳过，
            // 否则卡片会比实际内容高一截 —— 「画面」段关掉抗锯齿后底部一整块空白。
            if (rows[k].showIf != nullptr && !*rows[k].showIf) continue;
            if (rows[k].kind == RK_SECTION) {           // 段标题整行：半行先补齐
                if (bodyCol == 1) { bodyH += kRowH * s; bodyCol = 0; }
                bodyH += kSectionH * s;
                continue;
            }
            if (!twoCol) { bodyH += kRowH * s; continue; }
            if (++bodyCol >= 2) { bodyH += kRowH * s; bodyCol = 0; }
        }
        if (twoCol && bodyCol == 1) bodyH += kRowH * s;
        const float titleH = (title != nullptr ? kCardTitleH : 0.0f) * s;
        const float headH  = kCardHeadH * s;
        const float cardH  = collapsed ? headH : headH + bodyH;
        Rect box(Vec2(x, y), Vec2(w, cardH));

        CardGeom& cg = G.card[G.cardN++];
        cg.box = box;
        cg.title = title;
        cg.first = first;
        cg.count = count;
        cg.collapsed = collapsed;
        cg.em = emCard;

        const float padY = (kCardHeadH * s - titleH) * 0.5f;
        cg.titleR = Rect(Vec2(box.pos.x + kCardPad * s, box.pos.y + padY),
                         Vec2(w - (kCardPad * 2.0f + kMarkW + kHelpSize + kHelpGap) * s, titleH));
        cg.markR  = Rect(Vec2(box.pos.x + w - (kCardPad + kMarkW) * s, box.pos.y + padY),
                         Vec2(kMarkW * s, titleH));
        // 问号按钮：折叠标记左边一格，纵向在卡片头里居中
        {
            const float hs = kHelpSize * s;
            cg.helpR = Rect(Vec2(cg.markR.pos.x - kHelpGap * s - hs,
                                 box.pos.y + (kCardHeadH * s - hs) * 0.5f),
                            Vec2(hs, hs));
        }
        cg.head   = Rect(Vec2(box.pos.x, box.pos.y), Vec2(w, headH));

        if (collapsed) {
            for (int k = first; k < i; k++) {
                G.row[k].label = Rect();
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
                G.row[k].minus = Rect();
                G.row[k].plus = Rect();
            }
            y += cardH + kCardGap * s;
            continue;
        }

        const float innerX = box.pos.x + kCardPad * s;
        const float innerW = box.size.x - kCardPad * 2.0f * s;
        const float ctrlW = kCtrlW * s;
        const float valW = kValW * s;
        // 双列：两列等分卡片内宽，中间留一档格距；控件列按列宽收窄
        const float colGapX = kLabelGap * s * 1.6f;
        const float colW    = (innerW - colGapX) * 0.5f;
        const float colCtrlW = std::fmin(ctrlW, colW * 0.54f);
        const float colValW  = std::fmin(valW, colCtrlW * 0.55f);
        float ry = box.pos.y + headH;
        int colSlot = 0;          // 双列时当前落在第几列（0/1）

        for (int k = first; k < i; k++) {
            const Row& r = rows[k];
            if (r.showIf && !*r.showIf) {   // 条件显示不满足：整行收起（不占高度、不可点）
                G.row[k].label = Rect();
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
                G.row[k].minus = Rect();
                G.row[k].plus = Rect();
                continue;
            }
            if (r.kind == RK_HINT) {
                // 说明文字不占位置：它的内容是卡片头问号气泡里的文本（用户 2026-12-10）
                G.row[k].label = Rect();
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
                G.row[k].minus = Rect();
                G.row[k].plus = Rect();
                continue;
            }
            if (G.secFold[k]) {
                G.row[k].label = Rect();
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
                continue;
            }
            if (r.kind == RK_SECTION) {
                // 段标题永远整行：半行先补齐，再另起一行
                if (twoCol && colSlot == 1) { colSlot = 0; ry += kRowH * s; }
                const float h = kSectionH * s;
                const float mw = kMarkW * s;
                G.row[k].label = Rect(Vec2(innerX, ry), Vec2(innerW - mw, h));
                G.row[k].mark  = Rect(Vec2(innerX + innerW - mw, ry), Vec2(mw, h));
                G.row[k].ctrl = Rect();
                G.row[k].value = Rect();
                G.row[k].hit = Rect(Vec2(innerX, ry), Vec2(innerW, h));
                ry += h;
                continue;
            }
            // 本行实际使用的四列坐标：单列 = 整行；双列 = 当前那一列
            const float rx      = twoCol ? (innerX + (float)colSlot * (colW + colGapX)) : innerX;
            const float rw      = twoCol ? colW : innerW;
            const float rCtrlW  = twoCol ? colCtrlW : ctrlW;
            const float rValW   = twoCol ? colValW : valW;
            const float rLabelW = rw - rCtrlW - kLabelGap * s;
            const float rCtrlX  = rx + rw - rCtrlW;
            const float h = kRowH * s;
            G.row[k].label = Rect(Vec2(rx, ry), Vec2(rLabelW, h));
            if (r.kind == RK_SLIDER) {
                G.row[k].ctrl = Rect(Vec2(rCtrlX, ry + (h - kSliderTrackH * s) * 0.5f),
                                     Vec2(rCtrlW - rValW - kSliderTrackH * s, kSliderTrackH * s));
                G.row[k].value = Rect(Vec2(rCtrlX + rCtrlW - rValW, ry), Vec2(rValW, h));
                G.row[k].hit = Rect(Vec2(rCtrlX - kSliderHitPad * s, ry + (h - kSliderTrackH * s) * 0.5f
                                                          - kSliderHitPad * s),
                                    Vec2(rCtrlW - rValW - kSliderTrackH * s + kSliderHitPad * 2.0f * s,
                                         (kSliderTrackH + kSliderHitPad * 2.0f) * s));
            } else if (r.kind == RK_TOGGLE) {
                const float tw = kToggleW * s, th = kToggleH * s;
                G.row[k].ctrl = Rect(Vec2(rCtrlX + rCtrlW - tw, ry + (h - th) * 0.5f), Vec2(tw, th));
                G.row[k].value = Rect();
                G.row[k].hit = Rect(Vec2(G.row[k].ctrl.pos.x - 10.0f * s, ry),
                                    Vec2(tw + 10.0f * s, h));
            } else if (r.kind == RK_STEPPER) {
                const float gh = kComboH * s;
                const float gw = std::fmin(kStepW * s, rCtrlW);
                const float bw = std::fmin(kStepBtnW * s, gw / 3.0f);
                const float gx = rCtrlX + rCtrlW - gw;
                const float gy = ry + (h - gh) * 0.5f;
                G.row[k].minus = Rect(Vec2(gx, gy), Vec2(bw, gh));
                G.row[k].value = Rect(Vec2(gx + bw, gy), Vec2(gw - bw * 2.0f, gh));
                G.row[k].plus  = Rect(Vec2(gx + gw - bw, gy), Vec2(bw, gh));
                G.row[k].ctrl  = Rect(Vec2(gx, gy), Vec2(gw, gh));
                G.row[k].hit   = G.row[k].ctrl;
            } else if (r.kind == RK_SLIDERSTEP || r.kind == RK_STEPQUICK) {
                const float gap = kStripGap * s;
                const float lw  = rowLabelW(r.label, h);
                const float cx0 = rx + lw;
                const float rx1 = rx + rw;
                const float avail = (rx1 > cx0) ? (rx1 - cx0) : 0.0f;
                const float gh = kComboH * s;
                const float gy = ry + (h - gh) * 0.5f;
                G.row[k].label = Rect(Vec2(rx, ry), Vec2(lw, h));
                if (r.kind == RK_SLIDERSTEP) {
                    const float bw0 = kStepRowBtnW * s, vw0 = kStepRowValW * s;
                    const float fixed0 = bw0 * 2.0f + vw0 + gap * 3.0f;
                    const float shrink = (fixed0 > 0.0f && fixed0 > avail * kSliderFixedRatio)
                                       ? (avail * kSliderFixedRatio / fixed0) : 1.0f;
                    const float bw = bw0 * shrink, vw = vw0 * shrink;
                    const float tail = bw * 2.0f + vw + gap * 3.0f;
                    const float tw  = (avail > tail) ? (avail - tail) : 0.0f;
                    const float tx0 = cx0;
                    const float vx  = tx0 + tw + gap;
                    const float bx0 = vx + vw + gap;
                    const float bx1 = bx0 + bw + gap;
                    G.row[k].ctrl = Rect(Vec2(tx0, ry + (h - kSliderTrackH * s) * 0.5f),
                                         Vec2(tw, kSliderTrackH * s));
                    G.row[k].hit  = Rect(Vec2(tx0 - kSliderHitPad * s,
                                              G.row[k].ctrl.pos.y - kSliderHitPad * s),
                                         Vec2(tw + kSliderHitPad * 2.0f * s,
                                              (kSliderTrackH + kSliderHitPad * 2.0f) * s));
                    G.row[k].value = Rect(Vec2(vx, ry), Vec2(vw, h));
                    G.row[k].minus = Rect(Vec2(bx0, gy), Vec2(bw, gh));
                    G.row[k].plus  = Rect(Vec2(bx1, gy), Vec2(bw, gh));
                } else {
                    const float gw = (avail > 0.0f)
                                   ? std::fmin(kStepW * s, avail * kStepGroupRatio) : 0.0f;
                    const float bw = std::fmin(kStepBtnW * s, gw / 3.0f);
                    const float gx = cx0;
                    G.row[k].minus = Rect(Vec2(gx, gy), Vec2(bw, gh));
                    G.row[k].value = Rect(Vec2(gx + bw, gy), Vec2(gw - bw * 2.0f, gh));
                    G.row[k].plus  = Rect(Vec2(gx + gw - bw, gy), Vec2(bw, gh));
                    const float sx0 = gx + gw + gap;
                    const float sw  = (rx1 > sx0) ? (rx1 - sx0) : 0.0f;
                    G.row[k].ctrl  = Rect(Vec2(sx0, ry), Vec2(sw, h));
                    G.row[k].hit   = G.row[k].ctrl;
                }
            } else if (r.kind == RK_CHECKS) {
                G.row[k].label = Rect(Vec2(rx, ry), Vec2(rw, h));
                G.row[k].ctrl = G.row[k].label;
                G.row[k].value = Rect();
                G.row[k].hit = G.row[k].ctrl;
            } else if (r.kind == RK_BTNSTRIP) {
                if (r.label != nullptr) {
                    // 有行名：名字让出右列，按钮只占控件列（否则名字和按钮叠在一起）
                    G.row[k].label = Rect(Vec2(rx, ry), Vec2(rLabelW, h));
                    G.row[k].ctrl  = Rect(Vec2(rCtrlX, ry), Vec2(rCtrlW, h));
                } else {
                    G.row[k].label = Rect(Vec2(rx, ry), Vec2(rw, h));
                    G.row[k].ctrl  = G.row[k].label;
                }
                G.row[k].value = Rect();
                G.row[k].hit = G.row[k].ctrl;
            } else if (r.kind == RK_BUTTON) {
                // 按钮行 = 只有一颗钮：钮里已有文案，行名不再另画一份（2026-12-14 收编：
                // 以前 label 还占左列，同一句话画两遍、左右字号不一，整页看着像「按钮一堆」）
                G.row[k].label = Rect();
                const float bw = kBtnW * s, bh = kBtnH * s;
                G.row[k].ctrl = Rect(Vec2(rCtrlX + rCtrlW - bw, ry + (h - bh) * 0.5f), Vec2(bw, bh));
                G.row[k].value = Rect();
                G.row[k].hit = G.row[k].ctrl;
            } else if (r.kind == RK_READOUT) {
                G.row[k].ctrl = Rect(Vec2(rCtrlX - kLabelGap * s, ry), Vec2(rCtrlW + kLabelGap * s, h));
                G.row[k].value = Rect();
                G.row[k].hit = Rect();
            } else {   // RK_DROPDOWN
                G.row[k].ctrl = Rect(Vec2(rCtrlX, ry + (h - kComboH * s) * 0.5f),
                                     Vec2(rCtrlW, kComboH * s));
                G.row[k].value = Rect();
                G.row[k].hit = G.row[k].ctrl;
            }
            // 双列：填满两列才下移一行；单列：每行都下移
            if (twoCol) {
                if (++colSlot >= 2) { colSlot = 0; ry += h; }
            } else {
                ry += h;
            }
        }
        y += cardH + kCardGap * s;
    }
    G.totalH = y - top;
}

}} // namespace gset / ui