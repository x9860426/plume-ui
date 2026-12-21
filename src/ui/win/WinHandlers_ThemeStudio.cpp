// AI生成
// ============================================================
// 主题工作室处理器（完整移植参考 DrawColorCustomFloatWin + 输入交互）
//
// 结构：
//   ┌────────┬─────────────────────────────┐
//   │ 侧标签  │ 内容                         │
//   │ 主题色  │ 35 主题模板列表(滚动)         │ ← tab0 子模式0
//   │        │ 12 分组卡片 55 色块(滚动)     │    子模式1 点击开颜色选择器
//   │        │ 自定义背景 4 类型编辑         │    子模式2 纯色/渐变/网格/图片
//   │ 动态背景│ 28 动态效果+速度/密度滑条     │ ← tab1
//   │ 按钮    │ AA复选框+圆润/阴影/厚度滑条   │ ← tab2
//   │ 其他UI  │ 复选框/六下拉/页面缩放滑条    │ ← tab3
//   └────────┴─────────────────────────────┘
//   └────────┴─────────────────────────────┘
//
// 数据全部配置表驱动：
//   - 55 色项表 + 12 分组表 → 已收编到引擎层 `src/ui/ThemeItems.h/.cpp`
//     （`ui::theme::colorItem*` / `colorGroup*`；本文件只调用，不另存一份）
//   - 28 动态背景名表 kDynBgNames（枚举同序）
// 滚动区域交给 RegionSystem（系统裁剪/滚动条/滚轮）；滑条为处理器内
// 自拖拽（drag 枚举驱动，click 按下 + drag 取值 + release 复位）。
// ============================================================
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

// ============================================================
// 平台文件辅助（导入/导出主题、选择背景图片）
// ============================================================
static bool pickFileOpen(std::string& outPath, const char* titleUtf8,
                         const char* descUtf8, const char* patternUtf8,
                         const char* fallbackPath) {
    plat::IFileDialog* dlg = plat::createFileDialog();
    if (dlg) {
        plat::FileDialogFilter filter{descUtf8, patternUtf8};
        return dlg->pickOpen(outPath, titleUtf8, filter);
    }
    if (fallbackPath) { outPath = fallbackPath; return true; }
    return false;
}

static bool pickFileSave(std::string& outPath, const char* titleUtf8,
                         const char* descUtf8, const char* patternUtf8,
                         const char* defExtUtf8, const char* defNameUtf8,
                         const char* fallbackPath) {
    plat::IFileDialog* dlg = plat::createFileDialog();
    if (dlg) {
        plat::FileDialogFilter filter{descUtf8, patternUtf8};
        return dlg->pickSave(outPath, titleUtf8, filter, defExtUtf8, defNameUtf8);
    }
    if (fallbackPath) { outPath = fallbackPath; return true; }
    return false;
}




// ============================================================
// 55 色项表共享访问（颜色选择器绑定/其他模块复用）
// 表本体在引擎层 ui/ThemeItems.cpp；这里只是保留旧接口名，实现全部转发，
// 所以调色板 / 元素属性面板 / 字体标记 `[#n]` 拿到的一定是同一张表的值。
// ============================================================
Color ThemeColors::*ColorItemMember(int itemIndex) { return ui::theme::colorItemMember(itemIndex); }

// 主题色令牌（token）取值：调用方存的是「色项下标」而不是 Color，
// 每帧经这里到系统现查，主题一换颜色自动跟着变。
int ColorItemCount() { return ui::theme::colorItemCount(); }

const char* ColorItemName(int itemIndex) { return ui::theme::colorItemName(itemIndex); }

Color ColorItemValueAt(const ThemeColors& c, int itemIndex) {
    return ui::theme::colorItemValueAt(c, itemIndex);
}

Color ColorItemValue(int itemIndex) { return ColorItemValueAt(currentColors(), itemIndex); }

// 12 个颜色分组（同表驱动；选择器的「系统配色」页按它分组排版）
int ColorItemGroupCount() { return ui::theme::colorGroupCount(); }

const char* ColorItemGroupName(int groupIndex) { return ui::theme::colorGroupName(groupIndex); }

int ColorItemGroupStart(int groupIndex) { return ui::theme::colorGroupStart(groupIndex); }

int ColorItemGroupSize(int groupIndex) { return ui::theme::colorGroupSize(groupIndex); }

// ============================================================
// 渲染
// ============================================================

void renderThemeStudio(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    studio::State& st = win.getState<studio::State>();
    studio::Layout L = studio::layout(win);
    float a = alpha;
    float s = L.scale;

    paintSideBar(dev, win, st, L, c, a, s);

    if (st.colorCustomTab == 0) paintTabColors(dev, win, st, L, c, a, s);
    else if (st.colorCustomTab == 1) paintTabDynBg(dev, st, L, c, a, s);
    else if (st.colorCustomTab == 2) paintTabButtons(dev, st, L, a, s);
    else if (st.colorCustomTab == 3) paintTabOther(dev, win, st, L, c, a, s);
}


// ============================================================
// 滑条取值（click 按下与 drag 拖动共用）
// ============================================================
static void applySliderDrag(studio::State& st, const studio::Layout& L, const Vec2& m) {
    using namespace studio;
    if (st.drag >= DRAG_GRAD_R0 && st.drag <= DRAG_GRAD_R3) {
        int i = st.drag - DRAG_GRAD_R0;
        g_bgCustom.gradIntensity[i] = (int)(wctl::sliderValueAt(L.gradSlider[i], m.x) * 100.0f + 0.5f);
    } else if (st.drag == DRAG_GRID_SPACING) {
        g_bgCustom.gridSpacing = 2 + (int)(wctl::sliderValueAt(L.spacingSlider, m.x) * 48.0f + 0.5f);
    } else if (st.drag == DRAG_GRID_WIDTH) {
        g_bgCustom.gridLineWidth = 1 + (int)(wctl::sliderValueAt(L.widthSlider, m.x) * 9.0f + 0.5f);
    } else if (st.drag == DRAG_GRID_ALPHA) {
        g_bgCustom.gridLineAlpha = (int)(wctl::sliderValueAt(L.gridAlphaSlider, m.x) * 255.0f + 0.5f);
    } else if (st.drag == DRAG_IMG_ALPHA) {
        g_bgCustom.imgAlpha = (int)(wctl::sliderValueAt(L.imgAlphaSlider, m.x) * 100.0f + 0.5f);
    } else if (st.drag == DRAG_DYN_SPEED) {
        g_dynBg.speed = 0.1f + wctl::sliderValueAt(L.speedSlider, m.x) * 3.9f;
    } else if (st.drag == DRAG_DYN_DENSITY) {
        g_dynBg.density = (int)(wctl::sliderValueAt(L.densitySlider, m.x) * 100.0f + 0.5f);
    } else if (st.drag == DRAG_RADIUS) {
        g_uiCtx.radiusScaleUser = wctl::sliderValueAt(L.radiusSlider, m.x) * 2.0f;
    } else if (st.drag == DRAG_SHADOW) {
        g_uiCtx.shadowStrength = wctl::sliderValueAt(L.shadowSlider, m.x);
    } else if (st.drag == DRAG_THICKNESS) {
        g_uiCtx.thicknessUser = wctl::sliderValueAt(L.thicknessSlider, m.x) * 2.0f;
    } else if (st.drag == DRAG_UI_SCALE) {
        // 全局页面缩放：80-150%；100 附近 ±4 吸附；拖动只写暂存值，松手才提交
        float v = 80.0f + wctl::sliderValueAt(L.uiScaleSlider, m.x) * 70.0f;
        if (v > 96.0f && v < 104.0f) v = 100.0f;
        st.pendingUiScale = v / 100.0f;
    }
}

// ============================================================
// 点击
// ============================================================
static bool clickThemeSideTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeSubTabs(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeTplList(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeDetail(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeBgType(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeBgVariant(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeBgApply(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeDynBgTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeButtonsTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeOtherTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeColorsTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);
static bool clickThemeCustomBg(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s);

static bool clickThemeSideTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    // ---- 侧标签 ----
    for (int i = 0; i < SIDE_TAB_COUNT; i++) {
        Rect ir(Vec2(win.x + 6.0f * s, L.sideStartY + i * L.sideItemH),
                Vec2(L.sideW - 12.0f * s, L.sideItemH - 4.0f * s));
        if (ir.contains(m)) {
            st.colorCustomTab = i;

            return true;
        }
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeSubTabs(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    for (int i = 0; i < 3; i++) {
        Rect sub(Vec2(L.contentX + i * (L.subTabW + 4.0f * s), L.contentTop),
                 Vec2(L.subTabW, L.subTabH));
        if (sub.contains(m)) { st.colorEditMode = i; return true; }
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeTplList(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
        // ---- 子模式0 模板列表：更改按钮（滚动条命中由系统先处理） ----
        const RegionState* rs = g_regions.findRegion(win.id, "ts_template_list");
        if (!rs || !rs->view.contains(m)) return false;
        for (int i = 0; i < themeCount(); i++) {
            float rowY = L.contentAreaTop + i * (L.rowH + L.rowGap) - rs->scrollY;
            if (rowY + L.rowH < L.contentAreaTop) continue;
            if (rowY > L.contentBottom) break;
            Rect btn = templateChangeBtn(L, rs, i);
            if (btn.contains(m)) {
                if (i != g_currentTheme) g_currentTheme = i;
                return true;
            }
        }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeDetail(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
        // ---- 子模式1 详细：色块 → 颜色选择器；底部四按钮 ----
        const RegionState* rs = g_regions.findRegion(win.id, "ts_detail_grid");
        if (!rs || !rs->view.contains(m)) return false;
        int hit = hitDetailSwatch(L, rs, m);
        if (hit >= 0) {
            st.selectedColorItem = hit;
            openPickerForThemeItem(win, hit);
            return true;
        }
        for (int idx = 0; idx < 4; idx++) {
            if (!detailBtnRect(L, rs, idx).contains(m)) continue;
            if (idx == 0) {         // 导入（JSON：完整主题，名称/颜色/文本整体应用到当前主题）
                std::string path;
                if (pickFileOpen(path, "导入主题(JSON)", "主题文件(JSON)", "*.json",
                                 "theme_import.json"))
                    ImportThemeFromFile(g_currentTheme, path);
            } else if (idx == 1) { // 导出（JSON：可读可分享，默认文件名 = 主题名）
                std::string path;
                std::string defName = g_themes[g_currentTheme].name + ".json";
                if (pickFileSave(path, "导出主题(JSON)", "主题文件(JSON)", "*.json",
                                 "json", defName.c_str(), "theme_export.json"))
                    ExportThemeToFile(g_currentTheme, path);
            } else if (idx == 2) { // 重置当前主题为默认
                g_themes[g_currentTheme].colors = g_defaultThemeColors[g_currentTheme];
            } else {                // 保存当前修改为默认
                g_defaultThemeColors[g_currentTheme] = g_themes[g_currentTheme].colors;
            }
            return true;
        }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeBgType(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    // 类型按钮
    for (int i = 0; i < 4; i++) {
        Rect br(Vec2(L.contentX + 40.0f * s + i * (L.typeBtnW + L.typeBtnGap), L.typeRowY),
                Vec2(L.typeBtnW, L.ctrlH));
        if (br.contains(m)) { g_bgCustom.type = i; return true; }
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeBgVariant(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    if (g_bgCustom.type == 0) {
        if (L.solidSwatch.contains(m)) {
            openPickerForBgSlot(win, 0);
            return true;
        }
    } else if (g_bgCustom.type == 1) {
        for (int i = 0; i < 4; i++) {
            if (L.gradSwatch[i].contains(m)) {
                openPickerForBgSlot(win, 1 + i);
                return true;
            }
        }
        for (int i = 0; i < 4; i++) {
            if (L.gradSlider[i].contains(m)) {
                st.drag = (DragTarget)(DRAG_GRAD_R0 + i);
                applySliderDrag(st, L, m);
                return true;
            }
        }
    } else if (g_bgCustom.type == 2) {
        if (L.gridBgSwatch.contains(m)) {
            openPickerForBgSlot(win, 5);
            return true;
        }
        if (L.gridLineSwatch.contains(m)) {
            openPickerForBgSlot(win, 6);
            return true;
        }
        if (L.spacingSlider.contains(m)) {
            st.drag = DRAG_GRID_SPACING;
            applySliderDrag(st, L, m);
            return true;
        }
        if (L.widthSlider.contains(m)) {
            st.drag = DRAG_GRID_WIDTH;
            applySliderDrag(st, L, m);
            return true;
        }
        if (L.gridAlphaSlider.contains(m)) {
            st.drag = DRAG_GRID_ALPHA;
            applySliderDrag(st, L, m);
            return true;
        }
    } else if (g_bgCustom.type == 3) {
        if (L.loadBtn.contains(m)) {
            std::string path;
            if (pickFileOpen(path, "选择背景图片", "图片文件",
                             "*.png;*.jpg;*.jpeg;*.bmp;*.gif",
                             "background.png")) {
                g_bgCustom.imgPath = path;
                g_bgCustom.imgLoaded = true;
                releaseBgImageTexture();
            }
            return true;
        }
        if (L.imgAlphaSlider.contains(m)) {
            st.drag = DRAG_IMG_ALPHA;
            applySliderDrag(st, L, m);
            return true;
        }
        for (int i = 0; i < 3; i++) {
            if (L.fillModeBtn[i].contains(m)) {
                g_bgCustom.imgFillMode = i;
                return true;
            }
        }
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeBgApply(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    // 底部应用/重置
    if (L.bgApplyBtn.contains(m)) {
        switch (g_bgCustom.type) {
            case 0: g_themes[g_currentTheme].bgType = 100;
                    g_themes[g_currentTheme].colors.bg1 = g_bgCustom.solidColor; break;
            case 1: g_themes[g_currentTheme].bgType = 101; break;
            case 2: g_themes[g_currentTheme].bgType = 102;
                    g_themes[g_currentTheme].colors.bg1 = g_bgCustom.gridBgColor; break;
            case 3: g_themes[g_currentTheme].bgType = 103; break;
        }
        return true;
    }
    if (L.bgResetBtn.contains(m)) {
        g_bgCustom.type = 0;
        g_bgCustom.solidColor = Color(30.0f / 255.0f, 30.0f / 255.0f, 30.0f / 255.0f, 1.0f);
        g_bgCustom.gradColors[0] = Color(30.0f / 255.0f, 30.0f / 255.0f, 30.0f / 255.0f, 1.0f);
        g_bgCustom.gradColors[1] = Color(60.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 1.0f);
        g_bgCustom.gradColors[2] = Color(30.0f / 255.0f, 30.0f / 255.0f, 30.0f / 255.0f, 1.0f);
        g_bgCustom.gradColors[3] = Color(60.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 1.0f);
        for (int i = 0; i < 4; i++) g_bgCustom.gradIntensity[i] = 50;
        g_bgCustom.gridBgColor = Color(30.0f / 255.0f, 30.0f / 255.0f, 30.0f / 255.0f, 1.0f);
        g_bgCustom.gridLineColor = Color(100.0f / 255.0f, 100.0f / 255.0f, 100.0f / 255.0f, 1.0f);
        g_bgCustom.gridSpacing = 20;
        g_bgCustom.gridLineWidth = 1;
        g_bgCustom.gridLineAlpha = 60;
        g_bgCustom.imgFillMode = 0;
        g_bgCustom.imgAlpha = 100;
        g_bgCustom.imgPath.clear();
        g_bgCustom.imgLoaded = false;
        releaseBgImageTexture();
        return true;
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeCustomBg(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
        // ---- 子模式2 自定义背景 ----
    if (clickThemeBgType(win, st, L, m, s)) return true;
    if (clickThemeBgVariant(win, st, L, m, s)) return true;
    return clickThemeBgApply(win, st, L, m, s);
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeColorsTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
        // ---- 子标签 ----
    if (clickThemeSubTabs(win, st, L, m, s)) return true;
    if (st.colorEditMode == 0) return clickThemeTplList(win, st, L, m, s);
    if (st.colorEditMode == 1) return clickThemeDetail(win, st, L, m, s);
    return clickThemeCustomBg(win, st, L, m, s);
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeDynBgTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    // ---- tab1 动态背景 ----
    for (int i = 0; i < DYN_BG_COUNT; i++) {
        if (L.dynEffectBtn[i].contains(m)) {
            g_dynBg.type = i;
            g_dynBg.enabled = (i != DYN_BG_NONE);
            return true;
        }
    }
    if (L.speedSlider.contains(m)) {
        st.drag = DRAG_DYN_SPEED;
        applySliderDrag(st, L, m);
        return true;
    }
    if (L.densitySlider.contains(m)) {
        st.drag = DRAG_DYN_DENSITY;
        applySliderDrag(st, L, m);
        return true;
    }
    if (L.dynApplyBtn.contains(m)) {
        if (g_dynBg.type != DYN_BG_NONE) {
            g_dynBg.enabled = true;
            g_themes[g_currentTheme].bgType = 200;
        } else {
            g_dynBg.enabled = false;
            g_themes[g_currentTheme].bgType = 0;
        }
        return true;
    }
    if (L.dynResetBtn.contains(m)) {
        resetDynamicBg();
        g_themes[g_currentTheme].bgType = 0;
        return true;
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeButtonsTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    // ---- tab2 按钮：抗锯齿复选框 + 强度滑条 ----
    if (L.aaCheck.contains(m)) {
        g_uiCtx.sdfAA = !g_uiCtx.sdfAA;
        return true;
    }
    if (L.radiusSlider.contains(m)) {
        st.drag = DRAG_RADIUS;
        applySliderDrag(st, L, m);
        return true;
    }
    if (L.shadowSlider.contains(m)) {
        st.drag = DRAG_SHADOW;
        applySliderDrag(st, L, m);
        return true;
    }
    if (L.thicknessSlider.contains(m)) {
        st.drag = DRAG_THICKNESS;
        applySliderDrag(st, L, m);
        return true;
    }
    return false;   // 没命中 = 不吃这一击
}

static bool clickThemeOtherTab(WindowInstance& win, studio::State& st, const studio::Layout& L,
                    const Vec2& m, float s) {
    using namespace studio;
    // ---- tab3 其他UI：下拉系统派发 + 复选框翻转 + 缩放滑条 ----
    if (g_dropdowns.handlePress(win, m).consumed) return true;
    if (L.tickCheck.contains(m)) {
        g_uiCtx.checkboxShowTick = !g_uiCtx.checkboxShowTick;
        return true;
    }
    if (L.circCheck.contains(m)) {
        g_uiCtx.circGrad = !g_uiCtx.circGrad;
        return true;
    }

    // 全局页面缩放滑条：按下即拖拽取暂存值（80-150%，100 吸附，松手提交）
    if (L.uiScaleSlider.contains(m)) {
        st.drag = DRAG_UI_SCALE;
        st.pendingUiScale = g_uiCtx.uiScaleUser;
        applySliderDrag(st, L, m);
        return true;
    }
    return false;   // 没命中 = 不吃这一击
}

bool clickThemeStudio(WindowInstance& win, const Vec2& m) {
    using namespace studio;
    State& st = win.getState<State>();
    Layout L = layout(win);
    float s = L.scale;

    if (clickThemeSideTab(win, st, L, m, s)) return true;

    if (st.colorCustomTab == 0) return clickThemeColorsTab(win, st, L, m, s);
    if (st.colorCustomTab == 1) return clickThemeDynBgTab(win, st, L, m, s);
    if (st.colorCustomTab == 2) return clickThemeButtonsTab(win, st, L, m, s);
    if (st.colorCustomTab == 3) return clickThemeOtherTab(win, st, L, m, s);
    return false;
}


// ============================================================
// hover 态
// ============================================================
void hoverThemeStudio(WindowInstance& win, const Vec2& m) {
    using namespace studio;
    State& st = win.getState<State>();
    Layout L = layout(win);
    float s = L.scale;

    // 侧标签
    st.hoverColorCustomTab = -1;
    for (int i = 0; i < SIDE_TAB_COUNT; i++) {
        Rect ir(Vec2(win.x + 6.0f * s, L.sideStartY + i * L.sideItemH),
                Vec2(L.sideW - 12.0f * s, L.sideItemH - 4.0f * s));
        if (ir.contains(m)) { st.hoverColorCustomTab = i; break; }
    }

    if (st.colorCustomTab == 0) {
        // 子标签
        st.hoverColorEditMode = -1;
        for (int i = 0; i < 3; i++) {
            Rect sub(Vec2(L.contentX + i * (L.subTabW + 4.0f * s), L.contentTop),
                     Vec2(L.subTabW, L.subTabH));
            if (sub.contains(m)) { st.hoverColorEditMode = i; break; }
        }

        if (st.colorEditMode == 0) {
            // 模板行更改按钮
            st.hoverTemplateBtn = -1;
            const RegionState* rs = g_regions.findRegion(win.id, "ts_template_list");
            if (rs && rs->view.contains(m)) {
                for (int i = 0; i < themeCount(); i++) {
                    float rowY = L.contentAreaTop + i * (L.rowH + L.rowGap) - rs->scrollY;
                    if (rowY + L.rowH < L.contentAreaTop) continue;
                    if (rowY > L.contentBottom) break;
                    if (templateChangeBtn(L, rs, i).contains(m)) {
                        st.hoverTemplateBtn = i;
                        break;
                    }
                }
            }
        } else if (st.colorEditMode == 1) {
            // 色块 + 四按钮
            const RegionState* rs = g_regions.findRegion(win.id, "ts_detail_grid");
            st.hoverColorItem = hitDetailSwatch(L, rs, m);
            st.hoverImportBtn = rs && detailBtnRect(L, rs, 0).contains(m);
            st.hoverExportBtn = rs && detailBtnRect(L, rs, 1).contains(m);
            st.hoverResetBtn = rs && detailBtnRect(L, rs, 2).contains(m);
            st.hoverSaveBtn = rs && detailBtnRect(L, rs, 3).contains(m);
        } else {
            // 自定义背景全部 hover
            st.hoverBgType = -1;
            for (int i = 0; i < 4; i++) {
                Rect br(Vec2(L.contentX + 40.0f * s + i * (L.typeBtnW + L.typeBtnGap), L.typeRowY),
                        Vec2(L.typeBtnW, L.ctrlH));
                if (br.contains(m)) { st.hoverBgType = i; break; }
            }
            st.hoverBgSwatch = -1;
            if (g_bgCustom.type == 0) {
                if (L.solidSwatch.contains(m)) st.hoverBgSwatch = 0;
            } else if (g_bgCustom.type == 1) {
                for (int i = 0; i < 4; i++)
                    if (L.gradSwatch[i].contains(m)) { st.hoverBgSwatch = 1 + i; break; }
            } else if (g_bgCustom.type == 2) {
                if (L.gridBgSwatch.contains(m)) st.hoverBgSwatch = 5;
                if (L.gridLineSwatch.contains(m)) st.hoverBgSwatch = 6;
            }
            st.hoverBgLoadBtn = (g_bgCustom.type == 3) && L.loadBtn.contains(m);
            for (int i = 0; i < 3; i++)
                st.hoverBgFillMode[i] = (g_bgCustom.type == 3) && L.fillModeBtn[i].contains(m);
            st.hoverBgApplyBtn = L.bgApplyBtn.contains(m);
            st.hoverBgResetBtn = L.bgResetBtn.contains(m);
        }
    } else if (st.colorCustomTab == 1) {
        st.hoverDynBgType = -1;
        for (int i = 0; i < DYN_BG_COUNT; i++)
            if (L.dynEffectBtn[i].contains(m)) { st.hoverDynBgType = i; break; }
        st.hoverDynApplyBtn = L.dynApplyBtn.contains(m);
        st.hoverDynResetBtn = L.dynResetBtn.contains(m);
    } else if (st.colorCustomTab == 2) {
        st.hoverAACheck = L.aaCheck.contains(m);
        st.hoverRadiusSlider = L.radiusSlider.contains(m);
        st.hoverShadowSlider = L.shadowSlider.contains(m);
        st.hoverThicknessSlider = L.thicknessSlider.contains(m);
    } else if (st.colorCustomTab == 3) {
        st.hoverCheckTick = L.tickCheck.contains(m);
        st.hoverCircGrad = L.circCheck.contains(m);
        g_dropdowns.updateHover(win, m);
    }
}

// ============================================================
// 滑条拖拽（click 消费后由 WindowManager 转发）
// ============================================================
void dragThemeStudio(WindowInstance& win, const Vec2& m) {
    studio::State& st = win.getState<studio::State>();
    if (st.drag == studio::DRAG_NONE) return;
    studio::Layout L = studio::layout(win);
    applySliderDrag(st, L, m);
}

void releaseThemeStudio(WindowInstance& win, const Vec2&) {
    studio::State& st = *win.findState<studio::State>();
    if (st.drag == studio::DRAG_UI_SCALE) {
        // UI 缩放松手提交（拖动中只更新暂存值，resize 一次到位）
        g_uiCtx.uiScaleUser = st.pendingUiScale;
    }
    st.drag = studio::DRAG_NONE;
}

// ============================================================
// 滚轮（下拉列表滚动：列表被压缩显示不下时滚动查看全部选项）
// ============================================================
bool wheelThemeStudio(WindowInstance& win, const Vec2& m, float delta) {
    return g_dropdowns.handleWheel(win, m, delta);
}

} // namespace ui