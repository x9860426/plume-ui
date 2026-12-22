// ModPage_ItemRender.cpp：页面卡片绘制 + 道具/页面页内容区绘制 helper（从 ModPage_Render.cpp 拆出，P1 ≤1000 行，纯搬家）
#include "ModPage_ItemRender.h"
#include "core/Text.h"

namespace ui {

// ============================================================
// 【页面】页卡片（「悬浮窗」分类）的绘制
//
// 一张卡 = 封面 + 卡下名字 + 左上勾选框 + 右上「更多」钮 + 状态色。
// 四块几何全在 modpage::wiPageCardBox（命中/悬停同源），这里只管「画成什么样」：
// 选中 = accent 描边 + 底提亮；悬停 = 底再提亮 + 悬停部位高亮；正在编辑 = 卡底细线。
// 旧版把 ✎/✕ 两枚自画小钮 + 勾选框全画在卡角，渲染/命中各写一遍——已收掉：
// 操作入口归「更多」钮（右键同效，弹 page_menu），删除走两遍确认窗。
// ============================================================
void drawWIPageCard(RenderDevice* dev, modpage::State& st, const Rect& card,
                           const modpage::CardItem& ci, float alpha, int hoverPart) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color fg = modPageFgColor();
    const WIPageCardBox b = wiPageCardBox(card);
    const bool sel = wiPageSelHas(st, ci.id);
    const bool hov = (hoverPart >= 0);

    drawRoundedRect(dev, card,
                    Color(fg.r, fg.g, fg.b, (sel ? 0.16f : (hov ? 0.12f : 0.07f)) * alpha),
                    6.0f * s);
    if (sel)
        drawRoundedBorder(dev, card, Color(c.accent.r, c.accent.g, c.accent.b, 0.85f * alpha),
                          1.5f * s, 6.0f * s);
    else
        drawRoundedBorder(dev, card, Color(fg.r, fg.g, fg.b, (hov ? 0.34f : 0.14f) * alpha),
                          1.0f * s, 6.0f * s);

    // 封面：有图用图；没图只画一张淡的「页面」占位。
    // 不再把名字重复写进封面（2026-12-09 用户：「一堆废话文本」）——名字只保留下方那一行。
    if (!ci.icon.empty()) {
        const ImageTex& tx = g_images.load(dev, ci.icon.c_str(), (int)(b.cover.size.x * 2.0f));
        if (tx.ok()) g_images.draw(dev, tx, b.cover, 0.96f * alpha, Color(1, 1, 1, 1));
    } else {
        const float pad = std::min(b.cover.size.x, b.cover.size.y) * 0.26f;
        const Rect sheet(Vec2(b.cover.pos.x + pad, b.cover.pos.y + pad),
                         Vec2(std::max(1.0f, b.cover.size.x - pad * 2.0f),
                              std::max(1.0f, b.cover.size.y - pad * 2.0f)));
        drawRoundedBorder(dev, sheet, Color(fg.r, fg.g, fg.b, 0.16f * alpha), 1.0f * s, 3.0f * s);
        drawRect(dev, Rect(Vec2(sheet.pos.x + 6.0f * s, sheet.pos.y + 8.0f * s),
                           Vec2(std::max(0.0f, sheet.size.x - 12.0f * s), 1.5f * s)),
                 Color(fg.r, fg.g, fg.b, 0.14f * alpha));
        drawRect(dev, Rect(Vec2(sheet.pos.x + 6.0f * s, sheet.pos.y + 14.0f * s),
                           Vec2(std::max(0.0f, (sheet.size.x - 12.0f * s) * 0.6f), 1.5f * s)),
                 Color(fg.r, fg.g, fg.b, 0.10f * alpha));
    }

    // 名字行：超过卡宽就缩字号（自己缩，不去压右边的邻居）。字号 12.5，比原来小半号。
    const Color nameC = sel ? Color(c.accent.r, c.accent.g, c.accent.b, 0.95f * alpha)
                            : Color(fg.r, fg.g, fg.b, 0.74f * alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font, ci.label.c_str(), b.name, nameC,
                         wiFitPx(ci.label.c_str(), 12.5f, std::max(1.0f, b.name.size.x - 4.0f * s)),
                         1);

    // ID 行：名字下面一行小字 = 这个 UI 的 ID（Lua 表键 / .mod 文件名）。
    // 常驻显示（用户要看得到），复制走「更多」菜单的「复制 ID」。字号压到 9.5、更淡，不抢名字。
    const Rect idRow(Vec2(b.name.pos.x, b.name.pos.y + kItemLblH * s),
                     Vec2(b.name.size.x, 12.0f * s));
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, ci.id.c_str(), idRow,
                         Color(fg.r, fg.g, fg.b, 0.38f * alpha),
                         wiFitPx(ci.id.c_str(), 9.5f, std::max(1.0f, idRow.size.x - 4.0f * s)),
                         1);

    // 勾选框：只在「多选模式」出现（用户口径 2026-12-02：平时别常驻，进多选才显示）。
    // 入口 = 标题行「多选」按钮 / 右键菜单「多选」；非多选态点卡体直接进布局页。
    if (st.wiPageMulti)
        wctl::drawCheck(dev, b.chk, sel, hov && hoverPart == 1, alpha);

    // 更多钮：三枚点（不依赖字库）；点击/右键都弹 page_menu
    const Color dotC = (hov && hoverPart == 2)
        ? Color(c.accent.r, c.accent.g, c.accent.b, 0.95f * alpha)
        : Color(fg.r, fg.g, fg.b, 0.62f * alpha);
    const float dot = 3.0f * s;
    const float dx = b.more.pos.x + b.more.size.x * 0.5f;
    const float dy = b.more.pos.y + b.more.size.y * 0.5f;
    for (int i = -1; i <= 1; i++)
        drawRoundedRect(dev,
                        Rect(Vec2(dx + (float)i * 6.0f * s - dot * 0.5f, dy - dot * 0.5f),
                             Vec2(dot, dot)),
                        dotC, dot * 0.5f);

    // 正在编辑这一页：卡底一条 accent 细线（安静、不占名字行、不跟勾选框抢位置）
    if (st.wiLayerOwner == ci.id)
        drawRect(dev, Rect(Vec2(card.pos.x + 6.0f * s, card.pos.y + card.size.y - 3.0f * s),
                           Vec2(std::max(0.0f, card.size.x - 12.0f * s), 2.0f * s)),
                 Color(c.accent.r, c.accent.g, c.accent.b, 0.85f * alpha));
}

// ============================================================
// 渲染
// ============================================================
// 左侧控制条：圆角容器 + 【关闭】【1】【2】【编写】【道具】。
// 抽成一个函数，是因为「详细编辑页」开着时整页不画，但这根条必须还在——
// 用户要能随时按【编写】/【道具】切回、按【关闭】退出。
// ============================================================
// 【道具】/【页面】页：内容区按「工作区下拉 → 左侧栏 → 内容区标题 → 页面专属页 / 网格」画
//   每一段单独看：几何一律从 itemXxxRect() 派生，段里不另算。
// ============================================================

// 左侧栏：一块淡玻璃 + 页签按钮（【页面】页两枚 / 【道具】页五枚，表由 baseTab* 决定）
void drawItemSidePane(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                           bool asWrite, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color fg = modpage::g_fgColor;
    const Rect area = itemArea(win);

// 左侧栏：一块淡玻璃 + 按钮列表
//   【道具】页 = 5 个类型按钮；【页面】页 = 2 个（底 / 悬浮窗）
const Rect side = itemSideRect(area);
if (side.size.x > 2.0f * s && side.size.y > 2.0f * s) {
    drawRoundedRect(dev, side, Color(fg.r, fg.g, fg.b, 0.05f * alpha), 8.0f * s);
    drawRoundedBorder(dev, side, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                      1.0f * s, 8.0f * s);
    // 页签表由 baseTabCount / baseTabAt / baseTabLabel 单点决定：
    //   内核框架 = 标准方块 / 道具 / 3D方块 / 特色方块 / 生物
    //   开发引擎 = 模组 / 标准方块 / 道具 / 3D方块（第 0 枚进模组设置页）
    const int nTab = asWrite ? wiTabCount() : baseTabCount(st);
    for (int i = 0; i < nTab; i++) {
        const Rect t = itemTabRect(area, i);
        const int  tabAt = i;
        const bool sel = asWrite ? (st.wiSel == i) : (st.baseTab == tabAt);
        const bool hov = asWrite ? (st.hoverWiSel == i) : (st.hoverBaseTab == i);
        drawRoundedRect(dev, t,
                        Color(fg.r, fg.g, fg.b,
                              ((sel ? 0.14f : (hov ? 0.10f : 0.05f))) * alpha),
                        6.0f * s);
        drawRoundedBorder(dev, t,
                          Color(fg.r, fg.g, fg.b, (sel ? 0.26f : 0.12f) * alpha),
                          1.0f * s, 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font,
                             asWrite ? wiTabLabel(i) : baseTabLabel(st, i), t,
                             Color(fg.r, fg.g, fg.b, (sel ? 1.0f : 0.78f) * alpha),
                             kItemTabPx * s, 1);
    }
}
}

// 内容区头：底板 + 标题（类型 · 工作区）+ 分隔线；返回分隔线 y（网格起点由它派生）
float drawItemContentHead(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                                const Rect& cont, bool asWrite, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color fg = modpage::g_fgColor;
    drawRoundedRect(dev, cont, Color(fg.r, fg.g, fg.b, 0.05f * alpha), 8.0f * s);
    drawRoundedBorder(dev, cont, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                      1.0f * s, 8.0f * s);

    const float titleH = 26.0f * s;
    // 标题 = 类型 · 工作区（「标准方块 · 编辑模组：xxx」）；【页面】页 = 页面 · 底/悬浮窗；
    // 开发引擎的模组设置页 = 「模组 · 编辑模组：xxx」
    const std::string titleTxt = asWrite
        ? (std::string(u8"页面 · ") + wiTabLabel(st.wiSel))
        : std::string(baseTabLabel(st, st.baseTab));
    // 模组页右上角要让位给「模组新建 / 内核修改」切换：标题可用宽减掉那一整条
    // 右上角始终有一枚「工作区下拉」，标题同样让位（否则长名压到下拉上）
    // 右侧还有工具条（页面页 = 多选/删除/完成；道具页 = 多选族）时一并让位，
    // 否则标题会和按钮叠在一起（用户 2026-12-09：「多选择重叠文本」）。
    const float barReserve = itemBarReservePx(st);
    wctl::drawTextScaled(dev, g_uiCtx.font, titleTxt.c_str(),
                         Rect(Vec2(cont.pos.x + 14.0f * s, cont.pos.y + 12.0f * s),
                              Vec2(std::max(0.0f, cont.size.x - 28.0f * s
                                                    - barReserve),
                                   titleH)),
                         Color(fg.r, fg.g, fg.b, 0.90f * alpha), 15.0f * s, 0);
    const float sepY = cont.pos.y + 12.0f * s + titleH + 8.0f * s;
    drawRect(dev, Rect(Vec2(cont.pos.x + 14.0f * s, sepY),
                       Vec2(cont.size.x - 28.0f * s, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.14f * alpha));
    return sepY;
}

// drawModInfoPage（模组设置页）已随模组清单删除

// 网格上方横条：模组新建 / 内核修改分组（内核框架页整条不画），页面页工具条（多选 / 删除 / 完成）
void drawItemGridChrome(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                             bool asWrite, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color fg = modpage::g_fgColor;
    const ThemeColors& c = currentColors();
    const Rect area = itemArea(win);

    // 【页面】页工具条（右对齐，画在标题行内）：
    //   常态「多选」；多选模式「删除选中(N)」「完成」（没选中就不出删除钮）。
    // 几何 = wiPageBarBox（点击与命中共用同一份，不靠渲染回写矩形）；按钮走系统控件。
    if (asWrite && st.wiSel == 1) {
        const WIPageBar bar = wiPageBarBox(itemSideRect(area), wiPageSelCount(st),
                                           st.wiPageMulti);
        const float txPx = wctl::textPxForCtrl(bar.hasMulti ? bar.multi.size.y
                                                            : bar.done.size.y);
        if (bar.hasMulti) {
            wctl::drawBtnSecondary(dev, bar.multi, u8"多选",
                                   st.wiPageBarHover == 0, alpha, txPx);
        }
        if (bar.hasDel) {
            const std::string lbl = u8"删除选中(" + std::to_string(wiPageSelCount(st)) + ")";
            const Color dangerTx(c.danger.r, c.danger.g, c.danger.b, 0.95f * alpha);
            wctl::drawBtn(dev, bar.del, lbl.c_str(), st.wiPageBarHover == 1, alpha, txPx, 1.0f, 0,
                          nullptr, false, &dangerTx);
        }
        if (bar.hasDone) {
            wctl::drawBtnSecondary(dev, bar.done, u8"完成",
                                   st.wiPageBarHover == 2, alpha, txPx);
        }
    }

    // 【道具】/【3D方块】工具条：与页面页同一套（多选 / 删除选中(N) / 完成），
    // 只在「内核框架」出现；几何走 itemBaseBarBox（已让出右上角下拉）。
    if (!asWrite && baseBarVisible(st)) {
        const WIPageBar bar = itemBaseBarBox(area, st);
        const float txPx = wctl::textPxForCtrl(bar.hasMulti ? bar.multi.size.y
                                                            : bar.done.size.y);
        if (bar.hasMulti) {
            wctl::drawBtnSecondary(dev, bar.multi, u8"多选",
                                   st.baseBarHover == 0, alpha, txPx);
        }
        if (bar.hasDel) {
            const std::string lbl = u8"删除选中(" + std::to_string(baseSelCount(st)) + ")";
            const Color dangerTx(c.danger.r, c.danger.g, c.danger.b, 0.95f * alpha);
            wctl::drawBtn(dev, bar.del, lbl.c_str(), st.baseBarHover == 1, alpha, txPx, 1.0f, 0,
                          nullptr, false, &dangerTx);
        }
        if (bar.hasDone) {
            wctl::drawBtnSecondary(dev, bar.done, u8"完成",
                                   st.baseBarHover == 2, alpha, txPx);
        }
    }
}

// 卡片网格：几何（列数 / 卡宽 / 行距）+ 滚轮容器（RegionSystem）+ 每张卡
//   sepY 由内容区头返回，网格起点 = sepY + 14，这里不另算标题高
void drawItemCardGrid(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                            const Rect& cont, bool asWrite, float sepY, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color fg = modpage::g_fgColor;

    const float gx = cont.pos.x + 14.0f * s;
    // 分组切换在标题行右端（不占竖空间），网格起点与内核框架页同口径
    const float gy = sepY + 14.0f * s;
    // 卡片区照原样占满内容区（不让位）；滚动条收进包裹右侧内边距里，
    // 轨道只出现在「卡片右缘 → 包裹描边」之间那 14×scale 空隙，既不压卡也不出框
    const float gw = std::max(0.0f, cont.size.x - 28.0f * s);
    const float scrollRight = cont.pos.x + cont.size.x - 4.0f * s;
    const float gh = cont.pos.y + cont.size.y - 10.0f * s - gy;
    // 卡片尺寸：
    //   道具页 = 正方形 kItemCard；
    //   页面页 = 高仍取 kItemCard、宽按 16:9 反推，然后把这一行的格子均分到满宽（行尾不留空）。
    //   注意：不是把「一格」拉成整页——格子数量和道具页同一套算法，只是宽度补到刚好整除。
    const float gap = kItemCardGap * s;
    // 页面库的名字行要多留一行：上面名字、下面 ID（其余卡片仍只有名字）
    const float lblH = (asWrite ? (kItemLblH + 13.0f) : kItemLblH) * s;
    float cardH = kItemCard * s;                            // 高
    float card  = cardH * (asWrite ? kWI16x9 : 1.0f);        // 宽
    int perRow = (int)((gw + gap) / (card + gap));
    if (perRow < 1) perRow = 1;
    if (asWrite) {
        // 一行铺满：列数定了以后把宽均分，格子略宽一点、行尾零空隙
        card = (gw - (float)(perRow - 1) * gap) / (float)perRow;
        cardH = card / kWI16x9;                             // 宽变了，高跟着 16:9
    }
    const float stepY = cardH + gap + lblH;
    // 页面库的读盘/迁移已前移到 updateModPage（开窗即一次），渲染不再触发
    // 改名不再有行内输入条：走注册窗 page_rename（WinHandlers_PageOps.cpp），
    // 渲染这边只按 wiPageList 里的名字画，不再边打字边回写。
    // 卡片：道具页 = cardsForTab（方块/道具/3D…）；页面页 = cardsForWiTab（wiPageList 数据源）
    std::vector<CardItem> cards;
    if (asWrite) cards = cardsForWiTab(st);
    // 模组内容页卡片（cardsForTab）已随 ContentRegistry 删除：非页面模式无卡片
    // 【+ 新建】固定在内核框架的第一位（用户 2026-11-23：「新建固定第一个」），
    // 开发引擎的「模组新建」组也保留它（用户 2026-12-09：「新建还原」）；
    // 「内核修改」组是只读条目，不出现新建。
    const int newSlot = 0;
    const int total = 1 + (int)cards.size();
    const int rows = (total + perRow - 1) / perRow;
    const float totalH = (float)rows * stepY;
    const int tabKey = asWrite ? (100 + st.wiSel) : st.baseTab;

    // 滚轮容器：交给 RegionSystem（滚轮 / 滚动条拖拽 / 裁剪都归它，代码零参与）
    RegionRequest req;
    req.x = gx;
    req.y = gy;
    req.w = std::max(1.0f, scrollRight - gx);   // 右缘伸到包裹内侧：滚动条贴在边上，不压卡片
    req.h = gh;
    req.tabId = tabKey;          // 换标签 = 换一个区域，滚动位置各自独立
    req.id = asWrite ? "mod_wi_cards" : "mod_item_cards";
    // 区域系统的「标签激活」判定读 win.tabSel：让当前标签号成为激活页
    win.tabSel = tabKey;
    RegionHandle h = g_regions.begin(dev, win, req);
    const float cy0 = (h.valid ? (h.clipY - h.scrollY) : gy);

    st.hits.itemCardRects.clear();
    st.itemCardIds.clear();
    st.itemCardTypes.clear();
    for (int idx = 0; idx < total; idx++) {
        const int col = idx % perRow, row = idx / perRow;
        const Rect c0(Vec2(gx + (float)col * (card + gap),
                           cy0 + (float)row * stepY), Vec2(card, cardH));
        if (c0.pos.y > gy + gh || c0.pos.y + cardH < gy) continue;   // 视野外不画
        if (idx == newSlot) {
            // 新建（命中也用这块矩形：见 clickModPage 的道具模式分支）
            st.hits.itemNewRect = c0;
            drawRoundedRect(dev, c0, Color(fg.r, fg.g, fg.b, 0.10f * alpha), 6.0f * s);
            drawRoundedBorder(dev, c0, Color(fg.r, fg.g, fg.b, 0.18f * alpha),
                              1.0f * s, 6.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"+", c0,
                                 Color(fg.r, fg.g, fg.b, 0.92f * alpha),
                                 std::min(cardH * 0.34f, 56.0f * s), 1);
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"新建",
                                 Rect(Vec2(c0.pos.x, c0.pos.y + cardH + 4.0f * s),
                                      Vec2(card, lblH)),
                                 Color(fg.r, fg.g, fg.b, 0.78f * alpha), 13.0f * s, 1);
        } else {
            const int cIdx = idx - 1;   // 新建占第 0 格
            const CardItem& ci = cards[(size_t)cIdx];
            const bool isPage = (asWrite && st.wiSel == 1);
            if (isPage) {
                // 【页面】页：一张卡的全部画法与状态色都在 drawWIPageCard（几何同源）
                drawWIPageCard(dev, st, c0, ci, alpha,
                               st.wiPageHover == cIdx ? st.wiPageHoverPart : -1);
            } else {
                drawRoundedRect(dev, c0, Color(fg.r, fg.g, fg.b, 0.07f * alpha), 6.0f * s);
                drawRoundedBorder(dev, c0, Color(fg.r, fg.g, fg.b, 0.14f * alpha),
                                  1.0f * s, 6.0f * s);
                const float in = 6.0f * s;
                const Rect ic(Vec2(c0.pos.x + in, c0.pos.y + in),
                              Vec2(std::max(1.0f, card - in * 2.0f),
                                   std::max(1.0f, cardH - in * 2.0f)));
                // 没有缩略图时的占位：一个小方块轮廓 + 两条短线。
                // 不再把 id 塞进卡心（卡只有 ~70px，id 一律被截成「blo…」，
                // 用户 2026-12-09：「什么东西」）。完整名字看卡下方的名字行。
                const auto drawNoThumb = [&](const Rect& r, float a) {
                    const float pad = r.size.x * 0.18f;
                    const Rect box(Vec2(r.pos.x + pad, r.pos.y + pad),
                                   Vec2(std::max(1.0f, r.size.x - pad * 2.0f),
                                        std::max(1.0f, r.size.y - pad * 2.0f)));
                    drawRoundedBorder(dev, box, Color(fg.r, fg.g, fg.b, 0.20f * a),
                                      1.0f * s, 4.0f * s);
                    const float lw = box.size.x * 0.52f;
                    const float lx = box.pos.x + (box.size.x - lw) * 0.5f;
                    const float ly = box.pos.y + box.size.y * 0.42f;
                    drawRoundedRect(dev, Rect(Vec2(lx, ly), Vec2(lw, 2.0f * s)),
                                    Color(fg.r, fg.g, fg.b, 0.26f * a), 1.0f * s);
                    drawRoundedRect(dev, Rect(Vec2(lx, ly + 6.0f * s), Vec2(lw * 0.72f, 2.0f * s)),
                                    Color(fg.r, fg.g, fg.b, 0.18f * a), 1.0f * s);
                };
                if (!ci.icon.empty()) {
                    const ImageTex& tx = g_images.load(dev, ci.icon.c_str(), (int)(ic.size.x * 2.0f));
                    if (tx.ok())
                        g_images.draw(dev, tx, ic, 0.96f * alpha, Color(1, 1, 1, 1));
                } else {
                    // 模组内容缩略图（isoThumbForBlock / IsoIcon）已删除：统一画占位
                    drawNoThumb(ic, alpha);
                }
                // 卡片左下角：基础色小圆点（方块看 --@color，道具看图标色）
                // 圆=方块本色，一眼区分同贴图不同色的条目；alpha<=0 的不画。
                if (ci.color[3] > 0.01f) {
                    const float dd = 12.0f * s;
                    const Rect dotR(Vec2(ic.pos.x + 4.0f * s,
                                         ic.pos.y + ic.size.y - dd - 4.0f * s),
                                    Vec2(dd, dd));
                    drawRoundedRect(dev, dotR,
                                    Color(ci.color[0], ci.color[1], ci.color[2],
                                          0.95f * alpha), dd * 0.5f);
                    drawRoundedBorder(dev, dotR, Color(0.0f, 0.0f, 0.0f, 0.35f * alpha),
                                      1.0f * s, dd * 0.5f);
                }
                // 名字行
                const Rect lblR(Vec2(c0.pos.x, c0.pos.y + cardH + 4.0f * s),
                                Vec2(card, lblH));
                // 名字行：id 长（如 test_myblock）就自动降一档字号，尽量不截成「tes…」
                const float namePx = (ci.label.size() > 10) ? 10.5f
                                   : (ci.label.size() > 7)  ? 12.0f : 13.0f;
                wctl::drawTextScaled(dev, g_uiCtx.font, ci.label.c_str(), lblR,
                                     Color(fg.r, fg.g, fg.b, 0.72f * alpha), namePx * s, 1);
                // 右上角「⋯」：只在「内核框架」出现（模组页的条目还不可改，不给菜单）。
                // 点它弹 page_menu：复制一份 / 复制 ID / 删除；点卡体仍是进编辑页。
                {
                    const Rect mr = itemCardMoreRect(c0);
                    const Color dotC(fg.r, fg.g, fg.b, 0.62f * alpha);
                    const float dot = 3.0f * s;
                    const float dx = mr.pos.x + mr.size.x * 0.5f;
                    const float dy = mr.pos.y + mr.size.y * 0.5f;
                    for (int di = -1; di <= 1; di++)
                        drawRoundedRect(dev,
                                        Rect(Vec2(dx + (float)di * 6.0f * s - dot * 0.5f,
                                                  dy - dot * 0.5f),
                                             Vec2(dot, dot)),
                                        dotC, dot * 0.5f);
                }
                // 模组页角标：只保留「已覆盖 / 未覆盖」。
                // 「新增」已去掉（用户 2026-12-09：模组自有条目本质是内核条目的复制一份，
                // 再打「新增」既重复又和多选勾选框抢右下角位置）。
                if (ci.badge >= 2) {
                    const char* bt = (ci.badge == 2) ? u8"已覆盖" : u8"未覆盖";
                    const float bw = 46.0f * s;
                    const float bh = 16.0f * s;
                    const Rect bb(Vec2(c0.pos.x + card - bw - 4.0f * s,
                                       c0.pos.y + 4.0f * s),
                                  Vec2(bw, bh));
                    const float ba = (ci.badge == 2) ? 0.26f : 0.10f;
                    drawRoundedRect(dev, bb, Color(fg.r, fg.g, fg.b, ba * alpha),
                                    4.0f * s);
                    wctl::drawTextScaled(dev, g_uiCtx.font, bt, bb,
                                         Color(fg.r, fg.g, fg.b,
                                               (ci.badge == 3 ? 0.58f : 0.92f) * alpha),
                                         kItemBadgePx * s, 1);
                }
                // 多选模式：左上勾选框（与【页面】卡片同一落点；选中才点亮）
                if (st.baseMulti) {
                    wctl::drawCheck(dev, itemCardChkRect(c0), baseSelHas(st, ci.id),
                                    false, alpha);
                }
            }
            st.hits.itemCardRects.push_back(c0);
            st.itemCardIds.push_back(ci.id);
            st.itemCardTypes.push_back(ci.kind);
        }
    }
    if (cards.empty()) {
        // 空态：告诉用户这一栏为何空
        const char* hint = asWrite
            ? u8"（这一栏还没有条目，点 + 新建）"
            : u8"（内容编辑已删除）";
        wctl::drawTextScaled(dev, g_uiCtx.font, hint,
                             Rect(Vec2(gx + 8.0f * s, cy0 + stepY + 6.0f * s),
                                  Vec2(std::max(1.0f, gw - 16.0f * s), 20.0f * s)),
                             Color(fg.r, fg.g, fg.b, 0.45f * alpha), 13.0f * s, 0);
    }
    g_regions.end(dev, h, totalH);
    g_regions.renderScrollbars(dev, win, alpha);
}

} // namespace ui