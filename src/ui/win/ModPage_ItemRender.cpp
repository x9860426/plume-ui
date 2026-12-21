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

// 右上角工作区下拉（按钮 + 展开列表）：模组设置页与卡片网格两处都要画，只此一份
void drawItemWsDrop(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                         bool asWrite, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color bg = modpage::g_boxColor;
    const Color fg = modpage::g_fgColor;
    const Rect area = itemArea(win);

    const Rect wsBtn = itemWSDropRect(area);
    if (wsBtn.size.x > 40.0f * s && wsBtn.size.y > 8.0f * s) {
        const bool hov = st.hoverWSBtn;
        drawRoundedRect(dev, wsBtn,
                        Color(fg.r, fg.g, fg.b, (st.wsDropOpen ? 0.16f : 0.09f) * alpha),
                        6.0f * s);
        drawRoundedBorder(dev, wsBtn,
                          Color(fg.r, fg.g, fg.b,
                                (st.wsDropOpen ? 0.30f : (hov ? 0.20f : 0.14f)) * alpha),
                          1.0f * s, 6.0f * s);
        // 文案：▼ + 当前工作区名。**只用字体里真有的字形**（预热表：✕⚠▼▲◀•…）；
        // ▾(U+25BE) / △(U+25B3) 字体里没有，会显示成豆腐块 —— 用户看到的「乱码」就是这个。
        const std::string label = asWrite ? std::string(u8"▼ 内核框架")
                                          : (std::string(u8"▼ ") + wsLabel(st));
        // 文字矩形左右各留 10 内边（用户「太靠边了」）：按钮底框不缩，只缩文字可用区，
        // 否则 ▼ 三角形贴左描边、中文天头贴右描边，一眼就是没留白。
        const Rect txtR(Vec2(wsBtn.pos.x + 10.0f * s, wsBtn.pos.y),
                        Vec2(std::max(0.0f, wsBtn.size.x - 20.0f * s), wsBtn.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.font, label.c_str(), txtR,
                             Color(fg.r, fg.g, fg.b, (st.baseWS == 0 ? 0.90f : 1.0f) * alpha),
                             kItemWSRowPx * s, 0);
    }
    // 展开列表：最后画，盖住下面的类型标签与卡片
    if (st.wsDropOpen) {
        const int n = asWrite ? 1 : 1 + (int)st.wsMods.size();
        const Rect list = itemWSListRect(area, n);
        drawRoundedRect(dev, list, Color(bg.r, bg.g, bg.b, 0.94f * alpha), 8.0f * s);
        drawRoundedBorder(dev, list, Color(fg.r, fg.g, fg.b, 0.26f * alpha),
                          1.0f * s, 8.0f * s);
        for (int i = 0; i < n; i++) {
            const Rect row = itemWSItemRect(area, i);
            const bool sel = (st.baseWS == i);
            if (sel || i == st.hoverWS)
                drawRoundedRect(dev, Rect(Vec2(row.pos.x + 3.0f * s, row.pos.y),
                                          Vec2(std::max(0.0f, row.size.x - 6.0f * s),
                                               row.size.y)),
                                Color(fg.r, fg.g, fg.b,
                                      (sel ? 0.16f : 0.10f) * alpha), 4.0f * s);
            std::string txt;
            if (i == 0) {
                txt = std::string(u8"内核框架");
            } else {
                const int k = i - 1;
                txt = (k < (int)st.wsMods.size())
                          ? std::string(u8"开发引擎：") + st.wsMods[(size_t)k]
                          : std::string(u8"开发引擎");
            }
            // 下拉项文字同样留 12 内边（与按钮的 10 内边同口径，避免展开后文字比按钮更贴边）
            wctl::drawTextScaled(dev, g_uiCtx.font, txt.c_str(),
                                 Rect(Vec2(row.pos.x + 12.0f * s, row.pos.y),
                                      Vec2(std::max(0.0f, row.size.x - 24.0f * s),
                                           row.size.y)),
                                 Color(fg.r, fg.g, fg.b,
                                       (sel ? 1.0f : (i == st.hoverWS ? 0.94f : 0.78f))
                                           * alpha),
                                 kItemWSRowPx * s, 0);
        }
    }
}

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
        const int  tabAt = asWrite ? i : baseTabAt(st, i);
        const bool sel = asWrite ? (st.wiSel == i)
                                 : (tabAt < 0 ? st.baseModPage : (!st.baseModPage && st.baseTab == tabAt));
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
        : ((st.baseWS > 0 && st.baseModPage)
               ? (std::string(u8"模组 · ") + wsFullName(st))
               : (std::string(baseTabLabel(st, st.baseTab +
                                              (st.baseWS > 0 ? 1 : 0))) + u8" · " + wsFullName(st)));
    // 模组页右上角要让位给「模组新建 / 内核修改」切换：标题可用宽减掉那一整条
    // 右上角始终有一枚「工作区下拉」，标题同样让位（否则长名压到下拉上）
    // 右侧还有工具条（页面页 = 多选/删除/完成；道具页 = 多选族）时一并让位，
    // 否则标题会和按钮叠在一起（用户 2026-12-09：「多选择重叠文本」）。
    const float dropReserve = (kItemWSBtnW + 12.0f) * s;
    const float barReserve = itemBarReservePx(st);
    const float groupReserve = (st.baseWS > 0 && !asWrite && !st.baseModPage)
        ? (kItemGroupW * 2.0f + kItemGroupGap + 12.0f) * s : 0.0f;
    wctl::drawTextScaled(dev, g_uiCtx.font, titleTxt.c_str(),
                         Rect(Vec2(cont.pos.x + 14.0f * s, cont.pos.y + 12.0f * s),
                              Vec2(std::max(0.0f, cont.size.x - 28.0f * s
                                                    - dropReserve - barReserve - groupReserve),
                                   titleH)),
                         Color(fg.r, fg.g, fg.b, 0.90f * alpha), 15.0f * s, 0);
    const float sepY = cont.pos.y + 12.0f * s + titleH + 8.0f * s;
    drawRect(dev, Rect(Vec2(cont.pos.x + 14.0f * s, sepY),
                       Vec2(cont.size.x - 28.0f * s, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.14f * alpha));
    return sepY;
}

// 模组设置页（开发引擎第 0 枚页签「模组」）：模组自己的信息 / 启停 / 改名 / 封面
//   返回 true = 这一页画完了（调用方直接收尾，不再画网格）
bool drawModInfoPage(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                            const Rect& cont, bool asWrite, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color fg = modpage::g_fgColor;
    const ThemeColors& c = currentColors();

    // ---- 模组设置页（开发引擎第 0 枚页签「模组」）----
    // 用户 2026-12-09：「单独编辑模组」——模组自己的信息/启停/改名不混进内容类目，
    // 独立占一页；内容类目（标准方块 / 道具 / 3D方块）各管自己的卡片网格。
    if (!asWrite && st.baseWS > 0 && st.baseModPage) {
        const Rect info = modInfoRect(cont);
        if (info.size.y > 1.0f) {
            drawRoundedRect(dev, info, Color(fg.r, fg.g, fg.b, 0.05f * alpha), 8.0f * s);
            drawRoundedBorder(dev, info, Color(fg.r, fg.g, fg.b, 0.10f * alpha),
                              1.0f * s, 8.0f * s);
            const ModMeta& meta = modMeta(st);
            int selfN = 0, coverN = 0;
            modCounts(st, selfN, coverN);
            const bool on = modEnabled(st);
            const float tx = info.pos.x + 10.0f * s;
            const Rect cv = modCoverRect(cont);        // 右侧 16:9 预览图（无图 = 虚线空槽）
            const float tw = std::max(0.0f, (cv.size.x > 1.0f ? cv.pos.x - 8.0f * s
                                                              : info.pos.x + info.size.x - 10.0f * s) - tx);
            const float ty = info.pos.y + 10.0f * s;
            wctl::drawTextScaled(dev, g_uiCtx.font, meta.name.c_str(),
                                 Rect(Vec2(tx, ty), Vec2(tw, 18.0f * s)),
                                 Color(fg.r, fg.g, fg.b, 0.94f * alpha), 14.0f * s, 0);
            // 模组是统称：第二行只报版本与启停，不再有「材质包 / 方块包」这类类型
            // 不用固定缓冲：版本号是用户填的自由文本，192 字节装中文时会被静默截断
            const std::string line2 = std::string("v") +
                (meta.version.empty() ? "0.1" : meta.version) +
                u8" · " + (on ? u8"已启用" : u8"未启用");
            wctl::drawTextScaled(dev, g_uiCtx.font, line2.c_str(),
                                 Rect(Vec2(tx, ty + 22.0f * s), Vec2(tw, 14.0f * s)),
                                 Color(fg.r, fg.g, fg.b, (on ? 0.80f : 0.55f) * alpha),
                                 10.5f * s, 0);
            const std::string line3 = u8"自有 " + std::to_string(selfN) + u8" · 覆盖 " +
                                      std::to_string(coverN);
            wctl::drawTextScaled(dev, g_uiCtx.font, line3.c_str(),
                                 Rect(Vec2(tx, ty + 40.0f * s), Vec2(tw, 14.0f * s)),
                                 Color(fg.r, fg.g, fg.b, 0.55f * alpha), 10.5f * s, 0);
            // 简介（最多两行，meta.desc 里本来就不允许换行）
            if (!meta.desc.empty()) {
                wctl::drawTextScaled(dev, g_uiCtx.font, meta.desc.c_str(),
                                     Rect(Vec2(tx, ty + 140.0f * s), Vec2(tw, 32.0f * s)),
                                     Color(fg.r, fg.g, fg.b, 0.58f * alpha), 10.5f * s, 0);
            }
            // 启用/停用 + 改名/简介（几何与命中同源：modEnableBtnRect / modEditBtnRect）
            const Rect en = modEnableBtnRect(cont);
            const float enPx = wctl::textPxForCtrl(en.size.y);
            if (on) wctl::drawBtnSecondary(dev, en, u8"停用模组",
                                           st.modInfoHover == 0, alpha, enPx);
            else    wctl::drawBtn(dev, en, u8"启用模组",
                                  st.modInfoHover == 0, alpha, enPx);
            for (int i = 0; i < 2; i++) {
                const Rect b = modEditBtnRect(cont, i);
                wctl::drawBtnSecondary(dev, b, i == 0 ? u8"改名" : u8"简介",
                                       st.modInfoHover == 1 + i, alpha,
                                       wctl::textPxForCtrl(b.size.y));
            }

            // ---- 右侧 16:9 预览图（暂时测试版：点图 = 系统选图换图）----
            if (cv.size.x > 1.0f) {
                drawRoundedRect(dev, cv, Color(fg.r, fg.g, fg.b, 0.06f * alpha), 6.0f * s);
                const std::string& cpath = modCoverRel(st);
                if (!cpath.empty()) {
                    const ImageTex& txc = g_images.load(dev, cpath.c_str(),
                                                        (int)(cv.size.x * 2.0f));
                    if (txc.ok()) {
                        g_images.draw(dev, txc, cv, 0.96f * alpha, Color(1, 1, 1, 1));
                    } else {
                        wctl::drawTextScaled(dev, g_uiCtx.font, u8"图读不出来",
                                             cv, Color(c.danger.r, c.danger.g, c.danger.b,
                                                       0.85f * alpha), 10.5f * s, 1);
                    }
                } else {
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"点这里选预览图",
                                         cv, Color(fg.r, fg.g, fg.b,
                                                   (st.modCoverHover ? 0.85f : 0.45f) * alpha),
                                         10.5f * s, 1);
                }
                drawRoundedBorder(dev, cv,
                                  st.modCoverHover
                                      ? Color(c.accent.r, c.accent.g, c.accent.b, 0.70f * alpha)
                                      : Color(fg.r, fg.g, fg.b, 0.16f * alpha),
                                  1.0f * s, 6.0f * s);
                if (st.modCoverHover) {          // 悬停：左上角提示这图能换
                    drawRoundedRect(dev, Rect(Vec2(cv.pos.x + 4.0f * s, cv.pos.y + 4.0f * s),
                                              Vec2(52.0f * s, 16.0f * s)),
                                    Color(0, 0, 0, 0.45f * alpha), 4.0f * s);
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"换图",
                                         Rect(Vec2(cv.pos.x + 4.0f * s, cv.pos.y + 5.0f * s),
                                              Vec2(52.0f * s, 15.0f * s)),
                                         Color(1, 1, 1, 0.92f * alpha), 10.0f * s, 1);
                }
            }
        }
        drawItemWsDrop(dev, win, st, asWrite, alpha);   // 模组页也要能切工作区
        st.hits.itemNewRect = Rect{};
        st.hits.itemCardRects.clear();
        st.itemCardIds.clear();
        st.itemCardTypes.clear();
        return true;
    }
    return false;
}

// 网格上方横条：模组新建 / 内核修改分组（内核框架页整条不画），页面页工具条（多选 / 删除 / 完成）
void drawItemGridChrome(RenderDevice* dev, WindowInstance& win, modpage::State& st,
                             bool asWrite, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const Color fg = modpage::g_fgColor;
    const ThemeColors& c = currentColors();
    const Rect area = itemArea(win);

    // 模组页分组条：模组新建 / 内核修改（内核框架页整条不画，网格保持原位）
    if (!asWrite && st.baseWS > 0) {
        const Rect row = itemGroupRowRect(area);
        if (row.size.x > 40.0f * s) {
            const char* names[2] = { u8"模组新建", u8"内核修改" };
            const int   nums[2]  = { modSelfCount(st), kernCount(st.baseTab) };
            for (int i = 0; i < 2; i++) {
                const Rect b = itemGroupBtnRect(area, i);
                const bool sel = (st.baseGroup == i);
                const bool hov = (st.hoverBaseGroup == i);
                drawRoundedRect(dev, b,
                                Color(fg.r, fg.g, fg.b,
                                      (sel ? 0.16f : (hov ? 0.11f : 0.06f)) * alpha),
                                6.0f * s);
                drawRoundedBorder(dev, b,
                                  Color(fg.r, fg.g, fg.b, (sel ? 0.30f : 0.12f) * alpha),
                                  1.0f * s, 6.0f * s);
                char lbl[64];
                std::snprintf(lbl, sizeof lbl, u8"%s %d", names[i], nums[i]);
                wctl::drawTextScaled(dev, g_uiCtx.font, lbl, b,
                                     Color(fg.r, fg.g, fg.b, (sel ? 1.0f : 0.80f) * alpha),
                                     kItemGroupPx * s, 1);
            }
        }
    }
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
    else         cards = cardsForTab(st);
    // 【+ 新建】固定在内核框架的第一位（用户 2026-11-23：「新建固定第一个」），
    // 开发引擎的「模组新建」组也保留它（用户 2026-12-09：「新建还原」）；
    // 「内核修改」组是只读条目，不出现新建。
    const bool showNew = (asWrite || st.baseWS <= 0 || st.baseGroup == 0);
    const int newSlot = showNew ? 0 : -1;
    const int total = (showNew ? 1 : 0) + (int)cards.size();
    if (!showNew) st.hits.itemNewRect = Rect{};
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
    // 缩略图作用域：「模组新建」组读这个模组包，「内核修改」/内核框架读 engine/*
    // 叠加层只在开发引擎里吃：内核修改组要看到「包对内核的覆盖结果」（=世界里的图）；
    // 内核框架页是底层本体，显示也必须干净（用户 2026-12-10：「2 是分开的」）
    const std::string thumbScope =
        (!asWrite && st.baseWS > 0 && st.baseGroup == 0) ? wsModRel(st, st.baseWS)
                                                         : std::string();
    const bool thumbOverlays = (!asWrite && st.baseWS > 0);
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
            const int cIdx = showNew ? (idx - 1) : idx;   // 新建占第 0 格（不显示时条目从头排）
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
                } else if (ci.kind == 0) {
                    // 没图标：即时算伪 3D 等距缩略图（与 61 保存的 saveIsoIconPng 同算法）
                    const uint32_t iso = isoThumbForBlock(dev, ci.id, 64, thumbScope, thumbOverlays);
                    if (iso) {
                        const Color wc(1, 1, 1, 0.96f * alpha);
                        Vertex vv[4] = {
                            {Vec2(ic.pos.x, ic.pos.y), Vec2(0, 0), wc},
                            {Vec2(ic.pos.x + ic.size.x, ic.pos.y), Vec2(1, 0), wc},
                            {Vec2(ic.pos.x + ic.size.x, ic.pos.y + ic.size.y), Vec2(1, 1), wc},
                            {Vec2(ic.pos.x, ic.pos.y + ic.size.y), Vec2(0, 1), wc},
                        };
                        const uint32_t idx6[6] = {0, 1, 2, 0, 2, 3};
                        dev->drawTriangles(vv, 4, idx6, 6, iso, true);
                    } else {
                        drawNoThumb(ic, alpha);
                    }
                } else {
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
                if (st.baseWS <= 0) {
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
        // 空态：告诉用户这一栏为何空（3、4 两档在 61 里就是待实现）
        const bool modMode = (st.baseWS > 0) && !asWrite;
        const char* hint = asWrite
            ? u8"（这一栏还没有条目，点 + 新建）"
            : (st.baseTab >= 3) ? u8"（内容待实现）"
            : modMode
                ? (st.baseGroup == 0
                       ? u8"这个模组还没有自己的条目：点 + 新建（只写进本模组目录）"
                       : u8"内核这一栏是空的")
                : (st.baseTab == 2) ? u8"engine/3dblocks 里还没有 3D 方块"
                : (st.baseTab == 1) ? u8"engine/items 里还没有道具"
                                    : u8"engine/blocks 里还没有方块";
        wctl::drawTextScaled(dev, g_uiCtx.font, hint,
                             Rect(Vec2(gx + 8.0f * s, cy0 + stepY + 6.0f * s),
                                  Vec2(std::max(1.0f, gw - 16.0f * s), 20.0f * s)),
                             Color(fg.r, fg.g, fg.b, 0.45f * alpha), 13.0f * s, 0);
    }
    g_regions.end(dev, h, totalH);
    g_regions.renderScrollbars(dev, win, alpha);
}

} // namespace ui
