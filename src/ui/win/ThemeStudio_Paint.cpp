// ThemeStudio_Paint.cpp：主题工作室各页签绘制（侧栏 / 主题色 / 模板列表 / 色格 / 自定义背景 / 动态背景 / 按钮 / 其他）
// 从 WinHandlers_ThemeStudio.cpp 拆出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
#include "WinHandlers.h"
#include "UiContext.h"
#include "../../ui/ThemeItems.h"   // 55 色项表 / 12 分组表（引擎层唯一一份，本页只调用）
#include "RegionSystem.h"
#include "LayerStack.h"

#include "WindowButtons.h"
#include "WinControls.h"
#include "DropdownSystem.h"
#include "../page/PageControls.h"   // 全局标准页面控件（滑条等）——统一走标准调用
#include "../Element.h"
#include "../Theme.h"
#include "../Background.h"
#include "../DynamicBg.h"
#include "config/FpsQualityApi.hpp"   // 画质单源（档位表/状态）
#include "IFileDialog.hpp"
#include <cstdio>
#include <fstream>
#include <string>
#include "ThemeStudio_Internal.h"
#include "ThemeStudio_Paint.h"

namespace ui {

void paintSideBar(RenderDevice* dev, WindowInstance& win, studio::State& st,
                        const studio::Layout& L, ThemeColors& c, float a, float s) {
    using namespace studio;
    // ---- 侧栏底色 + 右分隔线（系统画窗口底板，这里叠加侧栏专属色） ----
    // 侧栏底形状：左下角继承窗口底板圆角（配置驱动，与底板轮廓吻合），
    // 其余三角直角
    float sideBL = win.config()
        ? win.config()->cornerRadii.bottomLeft * s * g_uiCtx.radiusScale() : 0.0f;
    drawCornerRadiiRect(dev, Rect(Vec2(win.x, L.sideY), Vec2(L.sideW, win.h - L.titleH)),
                        Color(c.bg3.r, c.bg3.g, c.bg3.b, 240.0f / 255.0f * a),
                        0, 0, sideBL, 0);
    drawLine(dev, win.x + L.sideW, L.sideY, win.x + L.sideW, win.y + win.h,
             1.0f * s, Color(c.accent.r, c.accent.g, c.accent.b, 80.0f / 255.0f * a));

    // ---- 侧标签（选中 accent→accent2 垂直渐变） ----
    static const char* kSideItems[] = { "主题色", "动态背景", "按钮", "其他UI" };
    for (int i = 0; i < studio::SIDE_TAB_COUNT; i++) {
        Rect ir(Vec2(win.x + 6.0f * s, L.sideStartY + i * L.sideItemH),
                Vec2(L.sideW - 12.0f * s, L.sideItemH - 4.0f * s));
        if (st.colorCustomTab == i) {
            drawRoundedGradientRect(dev, ir, Color(c.accent.r, c.accent.g, c.accent.b, a),
                                    Color(c.accent2.r, c.accent2.g, c.accent2.b, a), 6.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kSideItems[i], ir,
                                   Color(c.btnText.r, c.btnText.g, c.btnText.b, a));
        } else if (st.hoverColorCustomTab == i) {
            drawRoundedRect(dev, ir, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 200.0f / 255.0f * a), 6.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kSideItems[i], ir,
                                   Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
        } else {
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kSideItems[i], ir,
                                   Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f * a));
        }
    }
}

void paintTabColors(RenderDevice* dev, WindowInstance& win, studio::State& st,
                          const studio::Layout& L, ThemeColors& c, float a, float s) {
    using namespace studio;
    // ================= tab0 主题色 =================
    // ---- 子标签（模板/详细/自定义） ----
    static const char* kSubTabs[] = { "模板", "详细", "自定义" };
    for (int i = 0; i < 3; i++) {
        Rect sub(Vec2(L.contentX + i * (L.subTabW + 4.0f * s), L.contentTop),
                 Vec2(L.subTabW, L.subTabH));
        if (st.colorEditMode == i) {
            drawRoundedGradientRect(dev, sub, Color(c.accent.r, c.accent.g, c.accent.b, a),
                                    Color(c.accent2.r, c.accent2.g, c.accent2.b, a), 4.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kSubTabs[i], sub, Color(1, 1, 1, a));
        } else if (st.hoverColorEditMode == i) {
            drawRoundedRect(dev, sub, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 200.0f / 255.0f * a), 4.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kSubTabs[i], sub,
                                   Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
        } else {
            drawRoundedRect(dev, sub, Color(c.bg3.r, c.bg3.g, c.bg3.b, 150.0f / 255.0f * a), 4.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kSubTabs[i], sub,
                                   Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f * a));
        }
    }

    // 三档子模式：模板列表 / 详细色块 / 自定义背景
    if (st.colorEditMode == 0)
        paintThemeTemplateList(dev, win, st, L, c, a, s);
    else if (st.colorEditMode == 1)
        paintColorGrid(dev, win, st, L, c, a, s);
    else
        paintCustomBg(dev, st, L, c, a, s);
}

void paintThemeTemplateList(RenderDevice* dev, WindowInstance& win, studio::State& st,
                                  const studio::Layout& L, ThemeColors& c, float a, float s) {
    using namespace studio;
    // ============ 子模式0：主题模板列表（数量 = 内置 2 + 目录扫描，RegionSystem 滚动） ============
    RegionHandle h = g_regions.begin(dev, win, {
        L.contentX - win.x, L.contentAreaTop - win.y,
        L.contentW, L.contentBottom - L.contentAreaTop, 0, "ts_template_list" });
    if (h.valid) {
        float rowStep = L.rowH + L.rowGap;
        float y = h.clipY - h.scrollY;
        const int nTheme = themeCount();   // 运行期主题数（内置 2 + 目录扫描）
        for (int i = 0; i < nTheme; i++) {
            if (y + L.rowH < h.clipY) { y += rowStep; continue; }   // 视口上外快跳
            if (y > h.clipY + h.clipH) break;                       // 视口下外截断
            bool isCur = (i == g_currentTheme);
            Rect row(Vec2(L.contentX, y), Vec2(h.contentW, L.rowH));
            // 行背景（当前主题高亮 + accent 描边）
            float rowA = (isCur ? 220.0f : 150.0f) / 255.0f * a;
            drawRoundedRect(dev, row, Color(c.bg3.r, c.bg3.g, c.bg3.b, rowA), 4.0f * s);
            if (isCur)
                drawRoundedBorder(dev, row, Color(c.accent.r, c.accent.g, c.accent.b, 200.0f / 255.0f * a),
                                  1.5f * s, 4.0f * s);
            // 编号
            char numBuf[8];
            snprintf(numBuf, sizeof(numBuf), "%d", i);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, numBuf,
                                   Rect(Vec2(L.contentX + 2.0f * s, y), Vec2(L.numW, L.rowH)),
                                   Color(c.text.r, c.text.g, c.text.b, 200.0f / 255.0f * a));
            // 名称
            wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, g_themes[i].name.c_str(),
                                 Vec2(L.contentX + L.numW + 4.0f * s, y), L.rowH,
                                 Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
            // 4 色块预览（accent/accent2/bg1/text）
            ThemeColors& tc = g_themes[i].colors;
            const Color* refs[4] = { &tc.accent, &tc.accent2, &tc.bg1, &tc.text };
            float sx = L.contentX + L.numW + L.nameW + 8.0f * s;
            for (int sc = 0; sc < 4; sc++) {
                Rect sw(Vec2(sx + sc * (L.swatch + L.swatchGap),
                             y + (L.rowH - L.swatch) * 0.5f), Vec2(L.swatch, L.swatch));
                drawRoundedRect(dev, sw, Color(refs[sc]->r, refs[sc]->g, refs[sc]->b, a), 3.0f * s);
                drawRoundedBorder(dev, sw, Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                                                 100.0f / 255.0f * a), 1.0f * s, 3.0f * s);
            }
            // 更改/当前按钮
            Rect btn(Vec2(L.contentX + h.contentW - L.changeBtnW - 6.0f * s,
                          y + (L.rowH - L.changeBtnH) * 0.5f),
                     Vec2(L.changeBtnW, L.changeBtnH));
            bool hovBtn = (st.hoverTemplateBtn == i);
            Color btnBg = hovBtn ? c.btnHover1 : (isCur ? c.accent : c.btnBg1);
            float btnRad = c.btnRadius * s * g_uiCtx.radiusScale();   // 跟随全局圆润（不写死）
            drawRoundedRect(dev, btn, Color(btnBg.r, btnBg.g, btnBg.b, 220.0f / 255.0f * a), btnRad);
            Color btnBc = hovBtn ? c.btnHoverBorder : c.btnBorder;
            drawRoundedBorder(dev, btn, Color(btnBc.r, btnBc.g, btnBc.b, 180.0f / 255.0f * a),
                              1.0f * s, btnRad);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, isCur ? "当前" : "更改", btn,
                                   isCur ? Color(1, 1, 1, a)
                                         : Color(c.btnText.r, c.btnText.g, c.btnText.b, a));
            y += rowStep;
        }
        g_regions.end(dev, h, themeCount() * rowStep);
    }
}

void paintColorGrid(RenderDevice* dev, WindowInstance& win, studio::State& st,
                          const studio::Layout& L, ThemeColors& c, float a, float s) {
    using namespace studio;
    // ============ 子模式1：12 分组卡片 55 色块（RegionSystem 滚动） ============
    RegionHandle h = g_regions.begin(dev, win, {
        L.contentX - win.x, L.contentAreaTop - win.y,
        L.contentW, L.contentBottom - L.contentAreaTop, 0, "ts_detail_grid" });
    if (h.valid) {
        ThemeColors& tc = g_themes[g_currentTheme].colors;
        float rowY = L.contentAreaTop - h.scrollY;
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 3; col++) {
                int gi = row * 3 + col;
                if (gi >= ui::theme::colorGroupCount()) break;
                float cardX = L.contentX + col * (L.cardW + L.cardGap);
                float cardY = rowY;
                float cardH = L.rowHeights[row];
                if (cardY + cardH < h.clipY) continue;
                if (cardY > h.clipY + h.clipH) break;
                // 卡片底 + 边框
                Rect card(Vec2(cardX, cardY), Vec2(L.cardW, cardH));
                drawRoundedRect(dev, card, Color(c.bg3.r, c.bg3.g, c.bg3.b, 180.0f / 255.0f * a), 4.0f * s);
                drawRoundedBorder(dev, card, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b,
                                                   100.0f / 255.0f * a), 1.0f * s, 4.0f * s);
                // 分组标题
                wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, ui::theme::colorGroupName(gi),
                                     Vec2(cardX + 6.0f * s, cardY + 2.0f * s), 14.0f * s,
                                     Color(c.text.r, c.text.g, c.text.b, 200.0f / 255.0f * a));
                // 色块网格（选中/hover 双层描边）
                for (int si = 0; si < ui::theme::colorGroupSize(gi); si++) {
                    int itemIdx = ui::theme::colorGroupStart(gi) + si;
                    float wx = cardX + 6.0f * s + (si % L.swatchPerRow) * L.gridSwatchStep;
                    float wy = cardY + 16.0f * s + (si / L.swatchPerRow) * L.gridSwatchStep;
                    Rect sw(Vec2(wx, wy), Vec2(L.gridSwatch, L.gridSwatch));
                    const Color& col2 = tc.*ui::theme::colorItemMember(itemIdx);
                    drawRoundedRect(dev, sw, Color(col2.r, col2.g, col2.b, a), 3.0f * s);
                    drawRoundedBorder(dev, sw, Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b,
                                                     120.0f / 255.0f * a), 1.0f * s, 3.0f * s);
                    if (st.selectedColorItem == itemIdx)
                        drawRoundedBorder(dev, sw, Color(c.accent.r, c.accent.g, c.accent.b, a),
                                          2.0f * s, 3.0f * s);
                    else if (st.hoverColorItem == itemIdx)
                        drawRoundedBorder(dev, sw, Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * a),
                                          1.0f * s, 3.0f * s);
                }
            }
            rowY += L.rowHeights[row] + L.cardGap;
        }
        // 底部四按钮（导入/导出/重置/保存；滚动内容坐标）
        const RegionState* rs = g_regions.findRegion(win.id, "ts_detail_grid");
        Rect b0 = studio::detailBtnRect(L, rs, 0);
        studio::drawActionBtn(dev, b0, "导入", st.hoverImportBtn, false, a);
        studio::drawActionBtn(dev, studio::detailBtnRect(L, rs, 1), "导出", st.hoverExportBtn, false, a);
        studio::drawActionBtn(dev, studio::detailBtnRect(L, rs, 2), "重置", st.hoverResetBtn, false, a);
        studio::drawActionBtn(dev, studio::detailBtnRect(L, rs, 3), "保存", st.hoverSaveBtn, true, a);
        g_regions.end(dev, h, L.totalContentH);
    }
}

void paintCustomBg(RenderDevice* dev, studio::State& st, const studio::Layout& L,
                         ThemeColors& c, float a, float s) {
    using namespace studio;
    // ============ 子模式2：自定义背景（预览 + 4 类型编辑） ============
    // 预览条（窗口比例所见即所得）
    drawBgCustomPreview(dev, L.contentX, L.contentAreaTop, L.contentW, L.previewH, c);
    drawRoundedBorder(dev, Rect(Vec2(L.contentX, L.contentAreaTop), Vec2(L.contentW, L.previewH)),
                      Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 120.0f / 255.0f * a),
                      1.0f * s, 4.0f * s);
    // 类型行
    studio::drawLabel(dev, L.contentX, L.typeRowY + 3.0f * s, L.ctrlH, "类型:", a);
    static const char* kTypeNames[] = { "纯色", "渐变", "网格", "图片" };
    for (int i = 0; i < 4; i++) {
        Rect br(Vec2(L.contentX + 40.0f * s + i * (L.typeBtnW + L.typeBtnGap), L.typeRowY),
                Vec2(L.typeBtnW, L.ctrlH));
        studio::drawSegBtn(dev, br, kTypeNames[i], g_bgCustom.type == i,
                           st.hoverBgType == i, a);
    }
    // 分类型编辑区
    if (g_bgCustom.type == 0) {
        // ---- 纯色 ----
        studio::drawLabel(dev, L.contentX, L.solidSwatch.pos.y + 3.0f * s, L.ctrlH, "颜色:", a);
        studio::drawSwatch(dev, L.solidSwatch, g_bgCustom.solidColor,
                           st.hoverBgSwatch == 0, a);
        char hex[10];
        snprintf(hex, sizeof(hex), "#%02X%02X%02X",
                 (int)(g_bgCustom.solidColor.r * 255), (int)(g_bgCustom.solidColor.g * 255),
                 (int)(g_bgCustom.solidColor.b * 255));
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, hex,
                             Vec2(L.solidSwatch.pos.x + L.solidSwatch.size.x + 8.0f * s,
                                  L.solidSwatch.pos.y + 5.0f * s), L.ctrlH,
                             Color(c.text.r, c.text.g, c.text.b, 200.0f / 255.0f * a));
    } else if (g_bgCustom.type == 1) {
        // ---- 渐变：四角色块 + 强度滑条 ----
        static const char* kCornerNames[] = { "左上", "右上", "左下", "右下" };
        studio::drawLabel(dev, L.contentX, L.gradRowY + 3.0f * s, L.ctrlH, "四角:", a);
        for (int i = 0; i < 4; i++) {
            studio::drawSwatch(dev, L.gradSwatch[i], g_bgCustom.gradColors[i],
                               st.hoverBgSwatch == 1 + i, a);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, kCornerNames[i],
                                   Rect(Vec2(L.gradSwatch[i].pos.x,
                                             L.gradSwatch[i].pos.y + L.gradSwatch[i].size.y + 2.0f * s),
                                        Vec2(L.gradSwatch[i].size.x, 12.0f * s)),
                                   Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * a));
        }
        studio::drawLabel(dev, L.contentX, L.gradStrengthY + 3.0f * s, L.ctrlH, "强度:", a);
        for (int i = 0; i < 4; i++) {
            char val[8];
            snprintf(val, sizeof(val), "%d", g_bgCustom.gradIntensity[i]);
            studio::drawBarSlider(dev, L.gradSlider[i],
                                  g_bgCustom.gradIntensity[i] / 100.0f, val, a);
        }
    } else if (g_bgCustom.type == 2) {
        // ---- 网格：底/线色 + 间距/粗细/透明 ----
        studio::drawLabel(dev, L.contentX, L.gridRowY1 + 3.0f * s, L.ctrlH, "底色:", a);
        studio::drawSwatch(dev, L.gridBgSwatch, g_bgCustom.gridBgColor,
                           st.hoverBgSwatch == 5, a);
        studio::drawLabel(dev, L.gridBgSwatch.pos.x + L.gridBgSwatch.size.x + 12.0f * s,
                          L.gridRowY1 + 3.0f * s, L.ctrlH, "线色:", a);
        studio::drawSwatch(dev, L.gridLineSwatch, g_bgCustom.gridLineColor,
                           st.hoverBgSwatch == 6, a);
        studio::drawLabel(dev, L.contentX,
                          L.spacingSlider.pos.y - 3.0f * s + 3.0f * s, L.ctrlH, "间距:", a);
        {
            char val[8];
            snprintf(val, sizeof(val), "%d", g_bgCustom.gridSpacing);
            studio::drawBarSlider(dev, L.spacingSlider,
                                  (g_bgCustom.gridSpacing - 2) / 48.0f, nullptr, a);
            studio::drawValText(dev, L.spacingSlider, val, a);
        }
        studio::drawLabel(dev, L.contentX, L.gridRowY2 + 3.0f * s, L.ctrlH, "粗细:", a);
        {
            char val[8];
            snprintf(val, sizeof(val), "%dpx", g_bgCustom.gridLineWidth);
            studio::drawBarSlider(dev, L.widthSlider,
                                  (g_bgCustom.gridLineWidth - 1) / 9.0f, nullptr, a);
            studio::drawValText(dev, L.widthSlider, val, a);
        }
        studio::drawLabel(dev, L.contentX + L.contentW * 0.5f, L.gridRowY2 + 3.0f * s, L.ctrlH, "透明:", a);
        {
            char val[8];
            snprintf(val, sizeof(val), "%d%%", g_bgCustom.gridLineAlpha * 100 / 255);
            studio::drawBarSlider(dev, L.gridAlphaSlider,
                                  g_bgCustom.gridLineAlpha / 255.0f, nullptr, a);
            studio::drawValText(dev, L.gridAlphaSlider, val, a);
        }
    } else if (g_bgCustom.type == 3) {
        // ---- 图片：加载 + 路径 + 透明度 + 填充模式 ----
        {
            ThemeColors& cc = currentColors();
            Color bg = st.hoverBgLoadBtn ? Color(cc.accent.r, cc.accent.g, cc.accent.b, 220.0f / 255.0f * a)
                                         : Color(cc.bg2.r, cc.bg2.g, cc.bg2.b, 220.0f / 255.0f * a);
            drawRoundedRect(dev, L.loadBtn, bg, 4.0f * s);
            drawRoundedBorder(dev, L.loadBtn, Color(cc.accent2.r, cc.accent2.g, cc.accent2.b, 180.0f / 255.0f * a),
                              1.0f * s, 4.0f * s);
            wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, "加载图片", L.loadBtn,
                                   Color(cc.text.r, cc.text.g, cc.text.b, a));
        }
        if (g_bgCustom.imgLoaded && !g_bgCustom.imgPath.empty())
            wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, g_bgCustom.imgPath.c_str(),
                                 Vec2(L.contentX + 40.0f * s, L.imgPathY), 18.0f * s,
                                 Color(c.text.r, c.text.g, c.text.b, 180.0f / 255.0f * a));
        else
            wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, "未选择图片",
                                 Vec2(L.contentX + 40.0f * s, L.imgPathY), 18.0f * s,
                                 Color(c.text.r, c.text.g, c.text.b, 120.0f / 255.0f * a));
        studio::drawLabel(dev, L.contentX, L.imgAlphaSlider.pos.y, L.ctrlH, "透明度:", a);
        {
            char val[8];
            snprintf(val, sizeof(val), "%d%%", g_bgCustom.imgAlpha);
            studio::drawBarSlider(dev, L.imgAlphaSlider,
                                  g_bgCustom.imgAlpha / 100.0f, nullptr, a);
            studio::drawValText(dev, L.imgAlphaSlider, val, a);
        }
        studio::drawLabel(dev, L.contentX, L.fillModeBtn[0].pos.y + 3.0f * s, L.ctrlH, "填充:", a);
        static const char* kFillNames[] = { "拉伸", "平铺", "裁剪" };
        for (int i = 0; i < 3; i++)
            studio::drawSegBtn(dev, L.fillModeBtn[i], kFillNames[i],
                               g_bgCustom.imgFillMode == i, st.hoverBgFillMode[i], a);
    }
    // 底部应用/重置按钮（窗口内放得下才画）
    if (L.bgApplyBtn.pos.y + L.bgApplyBtn.size.y < L.contentBottom) {
        studio::drawActionBtn(dev, L.bgApplyBtn, "应用背景", st.hoverBgApplyBtn, true, a);
        studio::drawActionBtn(dev, L.bgResetBtn, "重置", st.hoverBgResetBtn, false, a);
    }
}

void paintTabDynBg(RenderDevice* dev, studio::State& st, const studio::Layout& L,
                         ThemeColors& c, float a, float s) {
    using namespace studio;
    // ================= tab1 动态背景 =================
    float winRatio = (float)g_uiCtx.winW / (float)(g_uiCtx.winH > 0 ? g_uiCtx.winH : 1);
    drawDynBgPreview(dev, L.contentX, L.contentTop, L.contentW, L.dynPreviewH, winRatio);
    drawRoundedBorder(dev, Rect(Vec2(L.contentX, L.contentTop), Vec2(L.contentW, L.dynPreviewH)),
                      Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 120.0f / 255.0f * a),
                      1.0f * s, 4.0f * s);
    // 28 效果按钮（3 列网格）
    studio::drawLabel(dev, L.contentX, L.dynEffectBtn[0].pos.y + 3.0f * s, L.ctrlH, "效果:", a);
    for (int i = 0; i < DYN_BG_COUNT; i++)
        studio::drawSegBtn(dev, L.dynEffectBtn[i], studio::kDynBgNames[i],
                           g_dynBg.type == i, st.hoverDynBgType == i, a);
    // 速度/密度滑条
    studio::drawLabel(dev, L.contentX, L.speedSlider.pos.y, L.ctrlH, "速度:", a);
    {
        char val[8];
        snprintf(val, sizeof(val), "%.1f", g_dynBg.speed);
        studio::drawBarSlider(dev, L.speedSlider, (g_dynBg.speed - 0.1f) / 3.9f, nullptr, a);
        studio::drawValText(dev, L.speedSlider, val, a);
    }
    studio::drawLabel(dev, L.contentX, L.densitySlider.pos.y, L.ctrlH, "密度:", a);
    {
        char val[8];
        snprintf(val, sizeof(val), "%d%%", g_dynBg.density);
        studio::drawBarSlider(dev, L.densitySlider, g_dynBg.density / 100.0f, nullptr, a);
        studio::drawValText(dev, L.densitySlider, val, a);
    }
    // 应用/重置
    if (L.dynApplyBtn.pos.y + L.dynApplyBtn.size.y < L.contentBottom) {
        studio::drawActionBtn(dev, L.dynApplyBtn, "应用背景", st.hoverDynApplyBtn, true, a);
        studio::drawActionBtn(dev, L.dynResetBtn, "重置", st.hoverDynResetBtn, false, a);
    }
}

void paintTabButtons(RenderDevice* dev, studio::State& st, const studio::Layout& L,
                           float a, float s) {
    using namespace studio;
    // ================= tab2 按钮：视觉增强实时调节 =================
    // 抗锯齿复选框：统一走 wctl::drawCheck（全引擎唯一绘制，勾显隐全局单源）
    {
        ThemeColors& tc = currentColors();
        wctl::drawCheck(dev, L.aaBox, g_uiCtx.sdfAA, st.hoverAACheck, a);
        float boxS = L.aaBox.size.x;
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, "抗锯齿",
                             Vec2(L.aaBox.pos.x + boxS + 8.0f * s, L.aaBox.pos.y - 3.0f * s),
                             boxS + 6.0f * s,
                             Color(tc.text.r, tc.text.g, tc.text.b, 220.0f / 255.0f * a));
    }
    // 圆润强度滑条（0-100%，写 g_uiCtx.radiusScaleUser，全引擎圆角即时生效）
    studio::drawLabel(dev, L.contentX, L.btnRowY, L.ctrlH, "圆润强度:", a);
    {
        int pct = (int)(g_uiCtx.radiusScaleUser * 50.0f + 0.5f);
        char val[8];
        snprintf(val, sizeof(val), "%d%%", pct);
        studio::drawBarSlider(dev, L.radiusSlider, g_uiCtx.radiusScaleUser * 0.5f, nullptr, a);
        studio::drawValText(dev, L.radiusSlider, val, a);
    }
    // 阴影强度滑条（0-100%，写 g_uiCtx.shadowStrength，悬浮窗阴影即时生效）
    studio::drawLabel(dev, L.contentX, L.shadowSlider.pos.y, L.ctrlH, "阴影强度:", a);
    {
        int pct = (int)(g_uiCtx.shadowStrength * 100.0f + 0.5f);
        char val[8];
        snprintf(val, sizeof(val), "%d%%", pct);
        studio::drawBarSlider(dev, L.shadowSlider, g_uiCtx.shadowStrength, nullptr, a);
        studio::drawValText(dev, L.shadowSlider, val, a);
    }
    // 厚度百分比滑条（0-200%，写 g_uiCtx.thicknessUser，全引擎边框线宽即时生效）
    studio::drawLabel(dev, L.contentX, L.thicknessSlider.pos.y, L.ctrlH, "厚度百分比:", a);
    {
        int pct = (int)(g_uiCtx.thicknessUser * 100.0f + 0.5f);
        char val[8];
        snprintf(val, sizeof(val), "%d%%", pct);
        studio::drawBarSlider(dev, L.thicknessSlider, g_uiCtx.thicknessUser * 0.5f, nullptr, a);
        studio::drawValText(dev, L.thicknessSlider, val, a);
    }
}

void paintTabOther(RenderDevice* dev, WindowInstance& win, studio::State& st,
                         const studio::Layout& L, ThemeColors& c, float a, float s) {
    using namespace studio;
    // ================= tab3 其他UI：复选框显示勾 + 开关风格下拉配置 =================
    // 复选框"显示勾"：统一走 wctl::drawCheck（开=绘制对勾，关=仅色块，全引擎联动）
    {
        wctl::drawCheck(dev, L.tickBox, g_uiCtx.checkboxShowTick, st.hoverCheckTick, a);
        float boxS = L.tickBox.size.x;
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, "显示勾",
                             Vec2(L.tickBox.pos.x + boxS + 8.0f * s, L.tickBox.pos.y - 3.0f * s),
                             boxS + 6.0f * s,
                             Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
    }
    // 复选框"圆形进度条渐变色"：开=进度弧 accent→accent2 渐变，关=纯 accent
    {
        wctl::drawCheck(dev, L.circBox, g_uiCtx.circGrad, st.hoverCircGrad, a);
        float boxS = L.circBox.size.x;
        wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, "圆形进度条渐变色",
                             Vec2(L.circBox.pos.x + boxS + 8.0f * s, L.circBox.pos.y - 3.0f * s),
                             boxS + 6.0f * s,
                             Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
    }
    // 开关按钮风格 / 开关扩展绘制 / 滑动条绘制 / 全局分辨率 / 悬浮球绘制 / 线程模式：六行下拉（5/13/5/7/4/4 项）
    // 画质选项直接写 src/core 单源（帧边界改设备离屏像素，不重启窗口）；
    // 线程模式切换后置 threadModeDirty，main 帧末 pause 段内 configure 生效
    // 线程模式选项数按后端动态：OpenGL 强制单线程（1 项），Vulkan 全部（4 项）
    int threadOpts = appBackendIsVulkan() ? 4 : 1;
    static const char* kLabels[7] = { "开关按钮风格:", "开关扩展绘制:", "滑动条绘制:", "全局分辨率:", "悬浮球绘制:", "线程模式:", "分割线风格:" };
    static const char* kOpts[7][13] = {
        { "系统圆润", "方形", "半圆润", "机械", "渐变" },
        { "无", "中心微光", "花朵图案", "雪花图案", "齿轮纹路", "星月图案",
          "宝石变色", "蝙蝠标记", "星辉", "太阳光芒", "金属拨杆", "猫爪印", "镜面光泽" },
        { "默认", "霓虹细轨", "竖柄霓虹", "春意描边", "像素霓虹", "圆润",
          "值-圆柄", "值-分段" },
        { "" },  // 分辨率档位文案由 src/core 单源提供（见下方 i==3 分支）
        { "默认", "方形", "玻璃", "渐变" },
        { "单线程", "双线程", "四线程", "全部线程" },
        { "默认胶囊", "细线", "双线", "点状", "纯色" },
    };
    const int kOptCount[7] = { 5, 13, 8, wx::shared::quality::kUiOptionCount, 4, threadOpts, 5 };
    const int curVal[7] = { g_uiCtx.switchStyle, g_uiCtx.switchExtra,
                            g_uiCtx.sliderStyle, 0,
                            g_uiCtx.ballStyle, g_uiCtx.threadMode, g_uiCtx.splitterStyle };

    int* targets[7] = { &g_uiCtx.switchStyle, &g_uiCtx.switchExtra, &g_uiCtx.sliderStyle, nullptr, &g_uiCtx.ballStyle, &g_uiCtx.threadMode, &g_uiCtx.splitterStyle };
    bool* dirts[7] = { nullptr, nullptr, nullptr, nullptr, nullptr, &g_uiCtx.threadModeDirty, nullptr };
    static const char* ddIds[7] = { "ts_dd0", "ts_dd1", "ts_dd2", "ts_dd3", "ts_dd4", "ts_dd5", "ts_dd6" };
    for (int i = 0; i < 7; i++) {
        studio::drawLabel(dev, L.contentX, L.dropdownBtn[i].pos.y + 3.0f * s, L.ctrlH, kLabels[i], a);
        if (i == 3) {
            // 分辨率档位：选项表与索引全取 src/core 单源，选中直接写单源
            // （与 F4「基础 → 分辨率」下拉、UI 引擎设置窗共用同一状态）
            namespace q = wx::shared::quality;
            int resIdx = q::uiOptionOfLevel(q::state().uiLevel);
            bool resDirty = false;
            g_dropdowns.draw(dev, win, { L.dropdownBtn[i], q::kUiOptionLabel, q::kUiOptionCount,
                                         resIdx, &resIdx, &resDirty, ddIds[i], 0,
                                         g_uiCtx.smallFont, L.contentTop, L.contentBottom }, a);
            if (resDirty) q::setUiLevel(q::uiLevelOfOption(resIdx));
            continue;
        }
        g_dropdowns.draw(dev, win, { L.dropdownBtn[i], kOpts[i], kOptCount[i], curVal[i], targets[i], dirts[i], ddIds[i], 0, g_uiCtx.smallFont, L.contentTop, L.contentBottom }, a);
    }
    // 全局页面缩放滑条（80-150%，100 附近吸附；松手才提交倍率，
    // 主界面/悬浮窗/字号/悬浮球等比跟随，resize 一次生效）
    {
        const Rect& r = L.uiScaleSlider;
        studio::drawLabel(dev, L.contentX, r.pos.y, L.ctrlH, "UI缩放:", a);
        // 拖动中显示暂存值，静止显示已提交值
        float cur = (st.drag == studio::DRAG_UI_SCALE) ? st.pendingUiScale
                                                        : g_uiCtx.uiScaleUser;
        char val[16];
        snprintf(val, sizeof(val), "%d%%", (int)(cur * 100.0f + 0.5f));
        // 全局标准滑条（与「UI模板」页/主界面一致），不再自绘单独条
        pctl::drawSliderFull(dev, r, (cur - 0.8f) / 0.7f, false, 1.0f);
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, val, r,
                               Color(c.text.r, c.text.g, c.text.b, a));
    }
    // 下拉展开浮层（系统派发：DropdownSystem 统一画，覆盖下方内容；最后绘制）
    g_dropdowns.renderPopups(dev, win, a);

}

} // namespace ui
