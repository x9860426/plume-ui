// 模组编辑页 · 整页渲染主体：暗色主题 + 左栏 + 内容区 + 属性/触发器标签 + 收尾
// 外观标签两大块在 ModEdit_RenderLook.cpp / ModEdit_RenderItem.cpp。
// （由原 WinHandlers_ModEdit.cpp 拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include <cstdio>

namespace ui {

namespace moded {

// ============================================================
// 绘制：原页 renderDevBaseEditPageImpl 原样搬运
// ============================================================
void devEditRender(RenderDevice* dev, WindowInstance& win, State& st) {
// 整页暗色化：临时把全局主题换成「近黑 + 半透明」的开发页配色，
// 作用域结束（含提前 return）自动还原，别的窗口颜色不受影响。
ThemeColors darkPal = ui::MakeDevDarkTheme();
ui::ThemeOverride themeScope(darkPal);
ThemeColors& c = currentColors();
float cw0 = (float)g_uiCtx.winW;
float ch0 = (float)g_uiCtx.winH;
// 缩放只用系统单源 g_uiCtx.scale（= 高/600 × 用户页面缩放）。
// 以前这里还乘了一个「相对 1280×720 再放大 1~2 倍」的 pz，等于窗口一大就二次放大：
// 1080p 下 g_uiCtx.scale≈1.8、pz≈1.5 → 实际 2.7 倍，字和几何一起爆掉。
float pz = 1.0f;                       // 字号相对系数（1.0 = 不额外放大）
float sc = g_uiCtx.scale;
float cw = (float)g_uiCtx.winW;
float ch = (float)g_uiCtx.winH;
float top = g_uiCtx.appTitleBarH;

float bandW = 32.0f * g_uiCtx.scale;   // 让位给左侧控制条（22 钮 + 2×5 内边距）
// 整页不铺底：和模组页同一套语义——看得见的只有两块「圆润包裹」（左栏 + 内容区），
// 包裹之外整屏透明、游戏画面直接透出来。层级靠包裹自身的 40% 黑 + 白色提亮表达。


float padR = 4.0f * sc;                // 右/下外边距
float pad = padR + bandW;              // 左外边距 = 控制条 + 外边距
// 顶栏已删：左栏直接起于标题栏下，原来那条顶栏分隔线也不画了
float sideY = top + 4.0f * sc;
float sideH = ch - sideY - padR;
const char* tabs[4] = {u8"外观", u8"属性", u8"触发器", u8"脚本"};

float contX, contW;
if (st.devBaseEditSideHidden_) {
    // 左侧栏隐藏：内容区右移给分隔线留位置，分隔线在内容区左边缘外侧
    contX = pad + 8.0f * sc;
    contW = cw - contX - padR;
    // 左栏收起：返回/刷新/保存/删除 跟着一起收起（不画、也不留命中区）
    clearSideButtons(st);
} else {
    // 左侧栏可见
    float sideW = st.devBaseEditSideW_ * sc;
    // 字体缩放：宽度>=110时不缩放，70<宽度<110时才缩放，clamp[0.6,1.0]
    float fontRatio = 1.0f;
    if (st.devBaseEditSideW_ < 110.0f) {
        fontRatio = (st.devBaseEditSideW_ - 70.0f) / 40.0f;
        if (fontRatio < 0.6f) fontRatio = 0.6f;
        if (fontRatio > 1.0f) fontRatio = 1.0f;
    }
    Rect sideRect(pad, sideY, sideW, sideH);
    // 包裹自己带 40% 黑（整页已不再铺底），下垫游戏也看得清字
    drawRoundedRect(dev, sideRect, Color(0.02f, 0.024f, 0.032f, 0.40f), 8.0f * sc);
    drawRoundedBorder(dev, sideRect, Color(0.85f, 0.88f, 0.93f, 0.14f), 1.0f * sc, 8.0f * sc);

    // 左栏顺序（用户口径）：最上面 = 文本（名称/ID/类型）→ 中间 = 4 个页签
    //                    → 最下面 = 返回/刷新/保存/(类型)/删除
    float infoX = pad + 8.0f * sc;
    float infoY = sideY + 10.0f * sc;
    {
        char nameBuf[96];
        if (st.devBaseEditType_ == 1) {
            std::snprintf(nameBuf, sizeof(nameBuf), "%s", st.itemEditName_.buf.c_str());
        } else {
            // 标题 = 真实名字（名称输入框的实时内容）；**没名字就用 ID 顶替**，
            // 不再塞「新方块」这种占位名（用户：经常不起名，空名字显示 ID 就行）。
            const std::string& liveName = st.devBaseEditNameEdit_.buf;
            const std::string  fallbackId = st.devBaseEditIdEdit_.buf.empty()
                                          ? st.blk_.id : st.devBaseEditIdEdit_.buf;
            if (!liveName.empty())      std::snprintf(nameBuf, sizeof(nameBuf), "%s", liveName.c_str());
            else if (!st.blk_.name.empty()) std::snprintf(nameBuf, sizeof(nameBuf), "%s", st.blk_.name.c_str());
            else                        std::snprintf(nameBuf, sizeof(nameBuf), "%s", fallbackId.c_str());
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, nameBuf,
                             Rect(infoX, infoY, sideW - 16.0f * sc, 22.0f * sc), c.title, 17.0f * fontRatio, 0);
        char idBuf[64];
        if (st.devBaseEditType_ == 1)
            std::snprintf(idBuf, sizeof(idBuf), u8"ID: %s", st.itemEditId_.buf.c_str());
        else
            std::snprintf(idBuf, sizeof(idBuf), u8"ID: %s", st.devBaseEditIdEdit_.buf.c_str());
        wctl::drawTextScaled(dev, g_uiCtx.font, idBuf,
                             Rect(infoX, infoY + 24.0f * sc, sideW - 16.0f * sc, 18.0f * sc), c.text, 14.0f * fontRatio, 0);
        const char* typeLabel = u8"[方块]";
        if (st.devBaseEditType_ == 1) {
            static const char* itemTypes[] = {u8"[工具]", u8"[武器]", u8"[发射器]", u8"[弹药]", u8"[材料]", u8"[道具]", u8"[食物]"};
            typeLabel = itemTypes[st.itemEditTypeIdx_ % 7];
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, typeLabel,
                             Rect(infoX, infoY + 44.0f * sc, sideW - 16.0f * sc, 18.0f * sc), c.accent, 14.0f * fontRatio, 0);
        // 第四行：工作区（内核框架 = 强调色 + "全局"，提醒这页改的是所有世界共用的内容）
        {
            const bool core = (st.devBaseWs_ <= 0);
            char wsBuf[96];
            if (core)
                std::snprintf(wsBuf, sizeof(wsBuf), u8"工作区：%s ⚠全局", wsNameOf(st.devBaseWs_));
            else
                std::snprintf(wsBuf, sizeof(wsBuf), u8"工作区：%s", wsNameOf(st.devBaseWs_));
            wctl::drawTextScaled(dev, g_uiCtx.font, wsBuf,
                                 Rect(infoX, infoY + 64.0f * sc, sideW - 16.0f * sc, 18.0f * sc),
                                 core ? c.accent : c.text, 12.5f * fontRatio, 0);
        }
    }
    float sSepY = infoY + 88.0f * sc;
    drawRect(dev, Rect(infoX, sSepY, sideW - 16.0f * sc, 1.0f), c.groupBorder);

    // 中间：4 个页签（尺寸回到原来的紧凑 36×scale，空位由间距均摊，字号不动）
    layoutSideTabs(st, pad, sc, sideY, sideH, sideW);
    {
        const float px = 14.0f * pz;                             // 原来的字号，不随高度放大
        for (int i = 0; i < 4; i++) {
            bool sel = (st.devBaseEditTab_ == i);
            bool hov = (st.devBaseEditHoverTab_ == i);
            if (sel)
                wctl::drawBtnAccent(dev, st.devBaseEditTabs_[i], tabs[i], hov, kCtlA, px);  // 选中＝强调色底，跟白色玻璃按钮拉开
            else
                wctl::drawBtn(dev, st.devBaseEditTabs_[i], tabs[i], hov, kCtlA, px);
        }
    }

    // 最下面：返回/刷新/保存/(类型)/删除（贴栏底竖排）
    layoutSideButtons(st, pad, sc, sideY, sideH);
    drawSideButtons(dev, st, c, sc);

    // 左右分隔条（可拖拽调节左侧栏宽度，hover/drag 高亮）
    st.devBaseEditSepRect_ = Rect(pad + sideW, sideY, 6.0f * sc, sideH);
    Color sepCol = (st.devBaseEditHoverSep_ || st.devBaseEditDragSep_) ? c.accent : c.groupBorder;
    drawRect(dev, Rect(pad + sideW + 2.0f * sc, sideY, 2.0f * sc, sideH), sepCol);

    contX = pad + sideW + 6.0f * sc;
    contW = cw - contX - padR;
}

// 右侧内容区
float contY = sideY;
float contH = sideH;
Rect contRect(contX, contY, contW, contH);
drawRoundedRect(dev, contRect, Color(0.02f, 0.024f, 0.032f, 0.40f), 8.0f * sc);   // 同左栏：自带的 40% 黑包裹
drawRoundedBorder(dev, contRect, Color(0.85f, 0.88f, 0.93f, 0.14f), 1.0f * sc, 8.0f * sc);

// 隐藏时：分隔线画在内容区左边缘（背景之后，可拖拽恢复左侧栏）
if (st.devBaseEditSideHidden_) {
    st.devBaseEditSepRect_ = Rect(pad, sideY, 8.0f * sc, sideH);
    bool sepActive = (st.devBaseEditHoverSep_ || st.devBaseEditDragSep_);
    Color sepCol = sepActive ? c.accent : c.listBorder;
    drawRect(dev, Rect(pad + 3.0f * sc, sideY, 4.0f * sc, sideH), sepCol);
    // 把手提示（中间画3条短横线，提示可拖拽）
    float gripX = pad + 2.0f * sc;
    float gripW = 6.0f * sc;
    float gripMidY = sideY + sideH * 0.5f;
    for (int g = -1; g <= 1; g++) {
        float gy = gripMidY + g * 8.0f * sc;
        drawRect(dev, Rect(gripX, gy - 1.0f * sc, gripW, 2.0f * sc), sepActive ? c.btnText : c.text);
    }
}

// 外观标签：4 个区域标题 + 右上贴图属性内容
// 仅 st.devBaseEditTab_==0（外观）时绘制，其他标签暂不动
if (st.devBaseEditTab_ == 0 && st.devBaseEditType_ == 0) {
    renderLookBlock(dev, win, st, c, contX, contY, contW, contH, sc, pz);
}

// 道具 / 3D方块外观标签（type>=1，2×2分割：3D预览/图标属性/UV查看+编辑修改/快捷选择）
if (st.devBaseEditTab_ == 0 && st.devBaseEditType_ >= 1) {
    renderItemLook(dev, win, st, c, contX, contY, contW, contH, sc, pz);
}

// 属性标签（物理效果）
if (st.devBaseEditTab_ == 1 && st.devBaseEditType_ == 0) {
    float rp = 12.0f * sc;
    float rowH = 28.0f * sc;
    float rowGap = 8.0f * sc;
    float labelW = 100.0f * sc;
    float px = contX + rp;
    float py = contY + rp;
    float pw = contW - rp * 2.0f;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"属性",
        Rect(px, py, pw, 20.0f * sc), c.accent, 15.0f * pz, 0);
    py += 24.0f * sc;
    drawRect(dev, Rect(px, py, pw, 1.0f * sc), c.groupBorder);
    py += rowGap;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"一.物理效果",
        Rect(px, py, pw, rowH), c.title, 14.0f * pz, 0);
    py += rowH + rowGap;
    // 碰撞下拉
    static const char* colItems[] = {u8"空气", u8"固体", u8"液体", u8"固体+不挡投射物", u8"固体+不挡投射物+不挡生物", u8"固体（玩法隐藏，创造显示）"};
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"碰撞",
        Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
    st.devBaseEditCollisionDropdown_ = Rect(px + labelW, py, 260.0f * sc, rowH);
    DropdownRequest colDr;
    colDr.btnRect = st.devBaseEditCollisionDropdown_;
    colDr.items = colItems; colDr.itemCount = 6;
    colDr.selected = st.devBaseEditCollisionMode_;
    colDr.target = &st.devBaseEditCollisionMode_;
    colDr.id = "dev_base_col"; colDr.font = g_uiCtx.font;

    colDr.upBound = contY; colDr.downBound = contY + contH;
    g_dropdowns.draw(dev, win, colDr, kCtlA);
    py += rowH + rowGap;
    // 支撑下拉
    static const char* supItems[] = {u8"无", u8"必须底有固态支撑否则下降", u8"必须底有固态支撑否则变掉落物", u8"侧面或底支撑否则下降", u8"侧面或底支撑否则变掉落物"};
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"支撑",
        Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
    st.devBaseEditSupportDropdown_ = Rect(px + labelW, py, 300.0f * sc, rowH);
    DropdownRequest supDr;
    supDr.btnRect = st.devBaseEditSupportDropdown_;
    supDr.items = supItems; supDr.itemCount = 5;
    supDr.selected = st.devBaseEditSupportMode_;
    supDr.target = &st.devBaseEditSupportMode_;
    supDr.id = "dev_base_sup"; supDr.font = g_uiCtx.font;

    supDr.upBound = contY; supDr.downBound = contY + contH;
    g_dropdowns.draw(dev, win, supDr, kCtlA);
    py += rowH + rowGap;
    // 面剔除（--@cullMode）：树叶这类带洞的方块，同种相邻时要不要照画重叠面
    static const char* cullItems[] = {u8"默认（同种相邻剔面）", u8"树叶（重叠面保留）"};
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"面剔除",
        Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
    st.devBaseEditCullDropdown_ = Rect(px + labelW, py, 300.0f * sc, rowH);
    DropdownRequest cullDr;
    cullDr.btnRect = st.devBaseEditCullDropdown_;
    cullDr.items = cullItems; cullDr.itemCount = 2;
    cullDr.selected = st.devBaseEditCullMode_;
    cullDr.target = &st.devBaseEditCullMode_;
    cullDr.id = "dev_base_cull"; cullDr.font = g_uiCtx.font;

    cullDr.upBound = contY; cullDr.downBound = contY + contH;
    g_dropdowns.draw(dev, win, cullDr, kCtlA);
    py += rowH + rowGap;
    // 根据碰撞模式显示参数
    bool isSolid = (st.devBaseEditCollisionMode_ == 1 || st.devBaseEditCollisionMode_ == 3 ||
                    st.devBaseEditCollisionMode_ == 4 || st.devBaseEditCollisionMode_ == 5);
    bool isLiquid = (st.devBaseEditCollisionMode_ == 2);
    if (isSolid) {
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"固体移动速度",
            Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
        st.devBaseEditPhysSliders_[0] = Rect(px + labelW, py, 120.0f * sc, rowH);
        char vb[16]; snprintf(vb, sizeof(vb), "%.1f", 0.1f + st.devBaseEditSolidSpeed_ * 9.9f);
        wctl::drawSliderValue(dev, st.devBaseEditPhysSliders_[0], st.devBaseEditSolidSpeed_, vb,
                              st.devBaseEditHoverPhysSlider_ == 0, 1.0f);
        py += rowH + rowGap;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"固体速度惯性",
            Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
        st.devBaseEditPhysSliders_[1] = Rect(px + labelW, py, 120.0f * sc, rowH);
        snprintf(vb, sizeof(vb), "%.1f", st.devBaseEditSolidInertia_ * 10.0f);
        wctl::drawSliderValue(dev, st.devBaseEditPhysSliders_[1], st.devBaseEditSolidInertia_, vb,
                              st.devBaseEditHoverPhysSlider_ == 1, 1.0f);
        py += rowH + rowGap;
        float cs = 18.0f * sc;
        st.devBaseEditPhysChecks_[0] = Rect(px, py + (rowH - cs) * 0.5f, cs, cs);
        wctl::drawCheck(dev, st.devBaseEditPhysChecks_[0], st.devBaseEditReplaceable_,
                        st.devBaseEditHoverPhysCheck_ == 0, 1.0f);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"被其他方块替换",
            Rect(px + 24.0f * sc, py, 150.0f * sc, rowH), c.text, 13.0f * pz, 0);
        py += rowH + rowGap;
        st.devBaseEditPhysChecks_[1] = Rect(px, py + (rowH - cs) * 0.5f, cs, cs);
        wctl::drawCheck(dev, st.devBaseEditPhysChecks_[1], st.devBaseEditLimitPlacementFace_,
                        st.devBaseEditHoverPhysCheck_ == 1, 1.0f);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"限制放置面",
            Rect(px + 24.0f * sc, py, 150.0f * sc, rowH), c.text, 13.0f * pz, 0);
    }
    if (isLiquid) {
        const char* lbl[] = {u8"液体向上速度", u8"液体向前速度", u8"实体下降速度"};
        float* val[] = {&st.devBaseEditLiquidUpSpeed_, &st.devBaseEditLiquidFlowSpeed_, &st.devBaseEditLiquidSinkSpeed_};
        for (int i = 0; i < 3; i++) {
            wctl::drawTextScaled(dev, g_uiCtx.font, lbl[i],
                Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
            st.devBaseEditPhysSliders_[2 + i] = Rect(px + labelW, py, 120.0f * sc, rowH);
            char vb[16]; snprintf(vb, sizeof(vb), "%.1f", 0.1f + *val[i] * 9.9f);
            wctl::drawSliderValue(dev, st.devBaseEditPhysSliders_[2 + i], *val[i], vb,
                                  st.devBaseEditHoverPhysSlider_ == (2 + i), 1.0f);
            py += rowH + rowGap;
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"液体流动距离",
            Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
        st.devBaseEditLiquidSliders_[0] = Rect(px + labelW, py, 120.0f * sc, rowH);
        char vb[16]; snprintf(vb, sizeof(vb), "%d格", (int)(1.0f + st.devBaseEditLiquidFlowDist_ * 127.0f + 0.5f));
        wctl::drawSliderValue(dev, st.devBaseEditLiquidSliders_[0], st.devBaseEditLiquidFlowDist_, vb,
                              st.devBaseEditHoverPhysSlider_ == 5, 1.0f);
        py += rowH + rowGap;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"液体流动速度",
            Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
        st.devBaseEditLiquidSliders_[1] = Rect(px + labelW, py, 120.0f * sc, rowH);
        snprintf(vb, sizeof(vb), "%.1fs", 0.1f + st.devBaseEditLiquidFlowTime_ * 9.9f);
        wctl::drawSliderValue(dev, st.devBaseEditLiquidSliders_[1], st.devBaseEditLiquidFlowTime_, vb,
                              st.devBaseEditHoverPhysSlider_ == 6, 1.0f);
        py += rowH + rowGap;
        // 推力：站在这族的流动水里会被水流推着走（8 个方向按液位高低算）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"液体推力",
            Rect(px, py, labelW, rowH), c.text, 13.0f * pz, 0);
        st.devBaseEditLiquidSliders_[2] = Rect(px + labelW, py, 120.0f * sc, rowH);
        snprintf(vb, sizeof(vb), "%.1f", st.devBaseEditLiquidPush_ * 3.0f);
        wctl::drawSliderValue(dev, st.devBaseEditLiquidSliders_[2], st.devBaseEditLiquidPush_, vb,
                              st.devBaseEditHoverPhysSlider_ == 7, 1.0f);
    }
}

// 道具属性标签（st.devBaseEditType_=1，待实现）
if (st.devBaseEditTab_ == 1 && st.devBaseEditType_ == 1) {
    float rp = 12.0f * sc;
    float px = contX + rp;
    float py = contY + rp;
    float pw = contW - rp * 2.0f;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"属性",
        Rect(px, py, pw, 20.0f * sc), c.accent, 15.0f * pz, 0);
    py += 24.0f * sc;
    drawRect(dev, Rect(px, py, pw, 1.0f * sc), c.groupBorder);
    py += 12.0f * sc;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"一.物理效果",
        Rect(px, py, pw, 28.0f * sc), c.title, 14.0f * pz, 0);
    py += 32.0f * sc;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"物理效果（待实现）",
        Rect(px, py, pw, 28.0f * sc), c.text, 13.0f * pz, 0);
}

// 触发器标签
if (st.devBaseEditTab_ == 2) {
    float rp = 12.0f * sc;
    float px = contX + rp;
    float py = contY + rp;
    float pw = contW - rp * 2.0f;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"触发器",
        Rect(px, py, pw, 20.0f * sc), c.accent, 15.0f * pz, 0);
    py += 24.0f * sc;
    drawRect(dev, Rect(px, py, pw, 1.0f * sc), c.groupBorder);
    py += 12.0f * sc;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"待开发...",
        Rect(px, py, pw, 28.0f * sc), c.text, 14.0f * pz, 0);
}


// 区域滚动条 + 下拉浮层（系统派发收尾，devBaseEditPage 复用 win）
g_regions.renderScrollbars(dev, win, kCtlA);
g_dropdowns.renderPopups(dev, win, kCtlA);

// 最后补画模组页的左侧控制条（【关闭】【1】【2】【编写】【道具】）：
// 本页是全屏 + 40% 压底，压底会把下面那层盖掉，所以必须由本页在最上面再画一次。
drawModPageBand(dev, 1.0f);
}

}  // namespace moded

}  // namespace ui