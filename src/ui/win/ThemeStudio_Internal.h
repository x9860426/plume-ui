#pragma once
// ThemeStudio_Internal.h：studio 模块状态 / 布局 / 助手（WinHandlers_ThemeStudio.cpp 与 ThemeStudio_Paint.cpp 共用）
// 从 WinHandlers_ThemeStudio.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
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

namespace ui {
namespace studio {


// ====== 55 色项表 / 12 分组表已收编到引擎层 ======
// 表搬去 `src/ui/ThemeItems.h/.cpp`（`ui::theme::colorItem*` / `colorGroup*`）：
// 那张表描述的是「Theme.h 里哪些字段算可选色项」，属引擎自身，字体标记 `[#n]`
// 也要按同一编号取色。这里不再保留第二份，只经下面的薄封装沿用旧名，本文件其余
// 代码（paint* 系列）一行不用改。
namespace ci = ui::theme;

inline int kColorGroupCountOf() { return ci::colorGroupCount(); }

// ====== 动态背景效果名（枚举同序，DYN_BG_COUNT=29） ======
inline const char* kDynBgNames[] = {
    "无", "极地之夜", "水波涟漪", "六边蜂窝",
    "气泡上升", "星轨旋涡", "音波频谱",
    "波纹干涉", "数字雨", "能量护盾", "蜂巢矩阵",
    "涟漪荡漾", "光谱波浪", "矩阵代码", "量子场",
    "漩涡矩阵", "熔岩矩阵", "暗物质流", "时空网格",
    "光子矩阵", "电浆矩阵", "霓虹脉冲", "翡翠矩阵",
    "翠竹摇曳", "机械齿轮", "幻影棋盘", "星尘交响",
    "时空织锦", "时空蝶变"
};

// ====== 滑条拖拽目标（id 驱动，click 按下 / drag 取值 / release 复位） ======
enum DragTarget {
    DRAG_NONE = 0,
    DRAG_GRAD_R0, DRAG_GRAD_R1, DRAG_GRAD_R2, DRAG_GRAD_R3,  // 渐变四角强度
    DRAG_GRID_SPACING, DRAG_GRID_WIDTH, DRAG_GRID_ALPHA,      // 网格间距/粗细/线透明
    DRAG_IMG_ALPHA,                                           // 图片透明度
    DRAG_DYN_SPEED, DRAG_DYN_DENSITY,                         // 动态背景速度/密度
    DRAG_RADIUS, DRAG_SHADOW, DRAG_THICKNESS,                // 圆润/阴影/厚度（tab2）
    DRAG_UI_SCALE,                                            // 全局页面缩放（tab3）
};

// ====== 侧标签数量（主题色/动态背景/按钮/其他UI；新增标签 = kSideItems 加一项 + 此常量 +1） ======
inline constexpr int SIDE_TAB_COUNT = 4;

// ====== 模块私有状态 ======
struct State {
    int colorCustomTab = 0;         // 侧标签 0主题色/1动态背景/2按钮/3其他UI
    int hoverColorCustomTab = -1;
    int colorEditMode = 0;          // 主题色子模式 0模板/1详细/2自定义
    int hoverColorEditMode = -1;
    int selectedColorItem = -1;     // 详细模式选中色项（写回目标）
    int hoverColorItem = -1;
    int hoverTemplateBtn = -1;      // 模板行更改按钮 hover（行号）
    bool hoverImportBtn = false, hoverExportBtn = false;
    bool hoverResetBtn = false, hoverSaveBtn = false;
    int hoverBgType = -1;           // 自定义背景类型按钮 hover
    int hoverBgSwatch = -1;         // 背景色块 hover（槽位 0-6）
    bool hoverBgLoadBtn = false;
    bool hoverBgFillMode[3] = { false, false, false };
    bool hoverBgApplyBtn = false, hoverBgResetBtn = false;
    int hoverDynBgType = -1;
    bool hoverDynApplyBtn = false, hoverDynResetBtn = false;
    bool hoverAACheck = false;      // tab2 抗锯齿复选框 hover
    bool hoverRadiusSlider = false, hoverShadowSlider = false, hoverThicknessSlider = false;
    bool hoverCheckTick = false;    // tab3 复选框显示勾 hover
    bool hoverCircGrad = false;     // tab3 复选框圆形进度条渐变 hover
    int drag = DRAG_NONE;           // 滑条拖拽目标
    float pendingUiScale = 1.0f;    // UI 缩放拖动暂存值（松手才提交，避免拖动中每帧 resize 抖动）

};

// ====== 与 RegionSystem 滚动条预留宽度一致（系统侧 4 + 2*2） ======
inline constexpr float kBarSpace = 8.0f;

// ============================================================
// 布局（单源计算：render/hover/click 共用同一次几何计算）
// ============================================================
struct Layout {
    float scale = 1;
    float titleH = 0;
    // 侧栏
    float sideW = 0, sideY = 0;
    float sideItemH = 0, sideStartY = 0;
    // 内容区
    float contentX = 0, contentW = 0, contentTop = 0, contentBottom = 0;
    // tab0 子标签
    float subTabH = 0, subTabW = 0, contentAreaTop = 0;
    // ---- 子模式0 模板列表 ----
    float rowH = 0, rowGap = 0, numW = 0, nameW = 0;
    float swatch = 0, swatchGap = 0;
    float changeBtnW = 0, changeBtnH = 0;
    // ---- 子模式1 详细网格 ----
    float cardGap = 0, cardW = 0;
    float gridSwatch = 0, gridSwatchStep = 0;
    int swatchPerRow = 1;
    float rowHeights[4] = { 0, 0, 0, 0 };
    float totalGridH = 0, totalContentH = 0;
    float detailBtnW = 0, detailBtnH = 0, detailBtnGap = 0;
    // ---- 子模式2 自定义背景 ----
    float previewH = 0, ctrlH = 0;
    float typeRowY = 0, typeBtnW = 0, typeBtnGap = 0;
    Rect solidSwatch;
    Rect gradSwatch[4], gradSlider[4];
    float gradRowY = 0, gradStrengthY = 0;
    Rect gridBgSwatch, gridLineSwatch;
    Rect spacingSlider, widthSlider, gridAlphaSlider;
    float gridRowY1 = 0, gridRowY2 = 0;
    Rect loadBtn, imgAlphaSlider, fillModeBtn[3];
    float imgRowY = 0, imgPathY = 0;
    Rect bgApplyBtn, bgResetBtn;
    // ---- tab1 动态背景 ----
    float dynPreviewH = 0;
    Rect dynEffectBtn[DYN_BG_COUNT];
    float effectRowY = 0;
    Rect speedSlider, densitySlider;
    Rect dynApplyBtn, dynResetBtn;
    // ---- tab2 按钮（视觉增强实时调节） ----
    Rect aaCheck;                   // 抗锯齿复选框热区（含文字）
    Rect aaBox;                     // 复选框方盒
    Rect radiusSlider, shadowSlider, thicknessSlider;
    // ---- tab3 其他UI（复选框显示勾/圆形进度条渐变 + 开关风格下拉） ----
    Rect tickCheck;                 // 复选框"显示勾"热区（含文字）
    Rect tickBox;                   // 复选框方盒
    Rect circCheck;                 // 复选框"圆形进度条渐变"热区（含文字）
    Rect circBox;                   // 复选框方盒
    Rect dropdownBtn[7];            // 七行下拉按钮（0开关风格/1开关扩展/2滑动条绘制/3全局分辨率/4悬浮球绘制/5线程模式/6分割线风格；列表位置由 DropdownSystem 自适应算）
    Rect uiScaleSlider;             // 全局页面缩放滑条（50-200%，第 5 行）
    float btnRowY = 0;
};

inline Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    L.scale = s;
    L.titleH = win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f;

    // ---- 侧栏 ----
    L.sideW = 80.0f * s;
    L.sideY = win.y + L.titleH;
    L.sideItemH = 28.0f * s;
    L.sideStartY = L.sideY + 8.0f * s;

    // ---- 内容区 ----
    L.contentX = win.x + L.sideW + 8.0f * s;
    L.contentW = win.w - L.sideW - 16.0f * s;
    L.contentTop = L.sideY + 4.0f * s;
    L.contentBottom = win.y + win.h - 4.0f * s;

    // ---- tab0 子标签 ----
    L.subTabH = 24.0f * s;
    L.subTabW = (L.contentW - 8.0f * s) / 3.0f;
    L.contentAreaTop = L.contentTop + L.subTabH + 6.0f * s;

    // ---- 子模式0 模板列表 ----
    L.rowH = 30.0f * s;
    L.rowGap = 2.0f * s;
    L.numW = 20.0f * s;
    L.nameW = 70.0f * s;
    L.swatch = 16.0f * s;
    L.swatchGap = 4.0f * s;
    L.changeBtnW = 50.0f * s;
    L.changeBtnH = 22.0f * s;

    // ---- 子模式1 详细网格（3 列卡片 + 底部四按钮） ----
    L.cardGap = 6.0f * s;
    L.cardW = (L.contentW - 2.0f * L.cardGap) / 3.0f;
    L.gridSwatch = 18.0f * s;
    L.gridSwatchStep = 20.0f * s;      // swatch + gap
    L.swatchPerRow = (int)((L.cardW - 12.0f * s) / L.gridSwatchStep);
    if (L.swatchPerRow < 1) L.swatchPerRow = 1;
    for (int row = 0; row < 4; row++) {
        float maxCardH = 0;
        for (int col = 0; col < 3; col++) {
            int gi = row * 3 + col;
            if (gi >= kColorGroupCountOf()) break;
            int swatchRows = (ci::colorGroupSize(gi) + L.swatchPerRow - 1) / L.swatchPerRow;
            float cardH = 16.0f * s + swatchRows * L.gridSwatchStep + 4.0f * s;
            if (cardH > maxCardH) maxCardH = cardH;
        }
        L.rowHeights[row] = maxCardH;
    }
    L.totalGridH = 0;
    for (int row = 0; row < 4; row++) L.totalGridH += L.rowHeights[row] + L.cardGap;
    L.detailBtnH = 24.0f * s;
    L.detailBtnW = 70.0f * s;
    L.detailBtnGap = 8.0f * s;
    L.totalContentH = L.totalGridH + L.cardGap + L.detailBtnH + 4.0f * s;

    // ---- 子模式2 自定义背景 ----
    L.previewH = 70.0f * s;
    L.ctrlH = 22.0f * s;
    L.typeBtnW = 50.0f * s;
    L.typeBtnGap = 4.0f * s;
    L.typeRowY = L.contentAreaTop + L.previewH + 8.0f * s;
    float cy = L.typeRowY + L.ctrlH + 8.0f * s;
    switch (g_bgCustom.type) {
        case 0:  // 纯色：色块 28s + Hex 文字
            L.solidSwatch = Rect(Vec2(L.contentX + 40.0f * s, cy), Vec2(28.0f * s, 28.0f * s));
            cy += L.ctrlH + 8.0f * s;
            break;
        case 1: {  // 渐变：四角色块 24s + 四强度滑条
            for (int i = 0; i < 4; i++)
                L.gradSwatch[i] = Rect(Vec2(L.contentX + 40.0f * s + i * 28.0f * s, cy),
                                       Vec2(24.0f * s, 24.0f * s));
            L.gradRowY = cy;
            cy += 24.0f * s + 16.0f * s;
            L.gradStrengthY = cy;
            for (int i = 0; i < 4; i++)
                L.gradSlider[i] = Rect(Vec2(L.gradSwatch[i].pos.x, cy + 3.0f * s),
                                       Vec2(24.0f * s, 16.0f * s));
            cy += L.ctrlH + 4.0f * s;
            break;
        }
        case 2: {  // 网格：底/线色块 + 间距/粗细/透明滑条
            L.gridRowY1 = cy;
            L.gridBgSwatch = Rect(Vec2(L.contentX + 40.0f * s, cy), Vec2(24.0f * s, 24.0f * s));
            L.gridLineSwatch = Rect(Vec2(L.contentX + 40.0f * s + 24.0f * s + 12.0f * s + 40.0f * s, cy),
                                    Vec2(24.0f * s, 24.0f * s));
            cy += 24.0f * s + 8.0f * s;
            L.spacingSlider = Rect(Vec2(L.contentX + 40.0f * s, cy + 3.0f * s),
                                   Vec2(L.contentW - 80.0f * s, 16.0f * s));
            cy += L.ctrlH + 4.0f * s;
            L.gridRowY2 = cy;
            L.widthSlider = Rect(Vec2(L.contentX + 40.0f * s, cy + 3.0f * s),
                                 Vec2(L.contentW * 0.4f - 40.0f * s, 16.0f * s));
            L.gridAlphaSlider = Rect(Vec2(L.contentX + L.contentW * 0.5f + 40.0f * s, cy + 3.0f * s),
                                     Vec2(L.contentW * 0.5f - 80.0f * s, 16.0f * s));
            cy += L.ctrlH + 4.0f * s;
            break;
        }
        case 3: {  // 图片：加载按钮 + 路径 + 透明度 + 填充模式
            L.imgRowY = cy;
            L.loadBtn = Rect(Vec2(L.contentX + 40.0f * s, cy), Vec2(100.0f * s, 28.0f * s));
            L.imgPathY = cy + 28.0f * s + 4.0f * s;
            cy += 28.0f * s + 22.0f * s;
            L.imgAlphaSlider = Rect(Vec2(L.contentX + 40.0f * s, cy + 3.0f * s),
                                    Vec2(L.contentW - 80.0f * s, 16.0f * s));
            cy += L.ctrlH + 4.0f * s;
            for (int i = 0; i < 3; i++)
                L.fillModeBtn[i] = Rect(Vec2(L.contentX + 40.0f * s + i * 54.0f * s, cy),
                                        Vec2(50.0f * s, L.ctrlH));
            cy += L.ctrlH + 4.0f * s;
            break;
        }
    }
    cy += L.ctrlH + 8.0f * s;   // 公共底部按钮行
    {
        float applyW = 80.0f * s, resetW = 60.0f * s, gap = 8.0f * s;
        float totalW = applyW + gap + resetW;
        float bx = L.contentX + (L.contentW - totalW) * 0.5f;
        L.bgApplyBtn = Rect(Vec2(bx, cy), Vec2(applyW, 24.0f * s));
        L.bgResetBtn = Rect(Vec2(bx + applyW + gap, cy), Vec2(resetW, 24.0f * s));
    }

    // ---- tab1 动态背景 ----
    L.dynPreviewH = 80.0f * s;
    {
        float ctrlY = L.contentTop + L.dynPreviewH + 8.0f * s;
        float effectBtnW = (L.contentW - 40.0f * s - 8.0f * s) / 3.0f;
        int effectRows = (DYN_BG_COUNT + 2) / 3;
        for (int i = 0; i < DYN_BG_COUNT; i++) {
            int col = i % 3, row = i / 3;
            L.dynEffectBtn[i] = Rect(Vec2(L.contentX + 40.0f * s + col * (effectBtnW + 4.0f * s),
                                          ctrlY + row * (L.ctrlH + 2.0f * s)),
                                     Vec2(effectBtnW, L.ctrlH));
        }
        ctrlY += effectRows * (L.ctrlH + 2.0f * s);
        L.effectRowY = ctrlY;
        L.speedSlider = Rect(Vec2(L.contentX + 40.0f * s, ctrlY + 3.0f * s),
                             Vec2(L.contentW - 80.0f * s, 16.0f * s));
        ctrlY += L.ctrlH + 4.0f * s;
        L.densitySlider = Rect(Vec2(L.contentX + 40.0f * s, ctrlY + 3.0f * s),
                               Vec2(L.contentW - 80.0f * s, 16.0f * s));
        ctrlY += L.ctrlH + 8.0f * s;
        float applyW = 80.0f * s, resetW = 60.0f * s, gap = 8.0f * s;
        float totalW = applyW + gap + resetW;
        float bx = L.contentX + (L.contentW - totalW) * 0.5f;
        L.dynApplyBtn = Rect(Vec2(bx, ctrlY), Vec2(applyW, 24.0f * s));
        L.dynResetBtn = Rect(Vec2(bx + applyW + gap, ctrlY), Vec2(resetW, 24.0f * s));
    }

    // ---- tab2 按钮（抗锯齿复选框 + 圆润/阴影强度滑条） ----
    {
        float y = L.contentTop + 14.0f * s;
        float boxS = 18.0f * s;
        L.aaBox = Rect(Vec2(L.contentX + 8.0f * s, y), Vec2(boxS, boxS));
        L.aaCheck = Rect(Vec2(L.contentX + 8.0f * s, y - 3.0f * s),
                         Vec2(120.0f * s, boxS + 6.0f * s));
        y += boxS + 18.0f * s;
        L.btnRowY = y;
        L.radiusSlider = Rect(Vec2(L.contentX + 60.0f * s, y),
                              Vec2(L.contentW - 130.0f * s, 16.0f * s));
        y += L.ctrlH + 10.0f * s;
        L.shadowSlider = Rect(Vec2(L.contentX + 60.0f * s, y),
                              Vec2(L.contentW - 130.0f * s, 16.0f * s));
        y += L.ctrlH + 10.0f * s;
        L.thicknessSlider = Rect(Vec2(L.contentX + 60.0f * s, y),
                                 Vec2(L.contentW - 130.0f * s, 16.0f * s));
    }

    // ---- tab3 其他UI（前两行复选框"显示勾"/"圆形进度条渐变"，后三行下拉） ----
    {
        float y = L.contentTop + 14.0f * s;
        float boxS = 18.0f * s;
        L.tickBox = Rect(Vec2(L.contentX + 8.0f * s, y), Vec2(boxS, boxS));
        L.tickCheck = Rect(Vec2(L.contentX + 8.0f * s, y - 3.0f * s),
                           Vec2(140.0f * s, boxS + 6.0f * s));
        y += boxS + 18.0f * s;
        L.circBox = Rect(Vec2(L.contentX + 8.0f * s, y), Vec2(boxS, boxS));
        L.circCheck = Rect(Vec2(L.contentX + 8.0f * s, y - 3.0f * s),
                           Vec2(160.0f * s, boxS + 6.0f * s));
        y += boxS + 18.0f * s;
        for (int i = 0; i < 7; i++) {
            L.dropdownBtn[i] = Rect(Vec2(L.contentX + 134.0f * s, y),
                                    Vec2(120.0f * s, 24.0f * s));
            y += L.ctrlH + 10.0f * s;
        }
        // 第 5 行：全局页面缩放滑条（50-200%，与下拉按钮同列对齐）
        L.uiScaleSlider = Rect(Vec2(L.contentX + 134.0f * s, y + 3.0f * s),
                               Vec2(120.0f * s, 16.0f * s));
    }
    return L;
}

// ============================================================
// 绘制助手（全部主题色驱动；视觉对齐参考三态样式）
// ============================================================

// 三态分段按钮：选中(accent+白字)/hover(tabBg)/普通(bg2)
inline void drawSegBtn(RenderDevice* dev, const Rect& r, const char* utf8,
                       bool selected, bool hover, float a) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    if (selected) {
        drawRoundedRect(dev, r, Color(c.accent.r, c.accent.g, c.accent.b, 220.0f / 255.0f * a), 4.0f * s);
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, utf8, r, Color(1, 1, 1, a));
    } else if (hover) {
        drawRoundedRect(dev, r, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 200.0f / 255.0f * a), 4.0f * s);
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, utf8, r,
                               Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * a));
    } else {
        drawRoundedRect(dev, r, Color(c.bg2.r, c.bg2.g, c.bg2.b, 150.0f / 255.0f * a), 4.0f * s);
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, utf8, r,
                               Color(c.text.r, c.text.g, c.text.b, 160.0f / 255.0f * a));
    }
}

// 参考风格滑条：圆角槽 + accent 填充 + 数值文字叠加
inline void drawBarSlider(RenderDevice* dev, const Rect& r, float t,
                          const char* valText, float a) {
    ThemeColors& c = currentColors();
    t = clampf(t, 0.0f, 1.0f);
    drawRoundedRect(dev, r, Color(c.bg2.r, c.bg2.g, c.bg2.b, 200.0f / 255.0f * a),
                    r.size.y * 0.5f);
    if (t > 0.001f)
        drawRoundedRect(dev, Rect(r.pos, Vec2(r.size.x * t, r.size.y)),
                        Color(c.accent.r, c.accent.g, c.accent.b, 220.0f / 255.0f * a),
                        r.size.y * 0.5f);
    if (valText)
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, valText, r,
                               Color(c.text.r, c.text.g, c.text.b, a));
}

// 右侧数值框（间距/粗细/透明度等滑条的伴随数值）
inline void drawValText(RenderDevice* dev, const Rect& slider, const char* valText, float a) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    Rect vr(Vec2(slider.pos.x + slider.size.x + 4.0f * s, slider.pos.y - 3.0f * s),
            Vec2(36.0f * s, 22.0f * s));
    wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, valText, vr,
                           Color(c.text.r, c.text.g, c.text.b, a));
}

// 行标签（"类型:"/"颜色:"等左对齐小字）
inline void drawLabel(RenderDevice* dev, float x, float y, float h,
                      const char* utf8, float a) {
    ThemeColors& c = currentColors();
    wctl::drawTextLeftAt(dev, g_uiCtx.smallFont, utf8, Vec2(x, y), h,
                         Color(c.text.r, c.text.g, c.text.b, 200.0f / 255.0f * a));
}

// 可点击色块（hover 边框高亮 accent）
inline void drawSwatch(RenderDevice* dev, const Rect& r, const Color& col,
                       bool hover, float a) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    drawRoundedRect(dev, r, Color(col.r, col.g, col.b, a), 4.0f * s);
    Color bc = hover ? Color(c.accent.r, c.accent.g, c.accent.b, 180.0f / 255.0f * a)
                     : Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 180.0f / 255.0f * a);
    drawRoundedBorder(dev, r, bc, 1.0f * s, 4.0f * s);
}

// 操作按钮：普通(bg2/hover tabBg)；primary=保存/应用类(accent/hover accent2)
inline void drawActionBtn(RenderDevice* dev, const Rect& r, const char* utf8,
                          bool hover, bool primary, float a) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    Color bg = primary ? (hover ? c.accent2 : c.accent) : (hover ? c.tabBg : c.bg2);
    drawRoundedRect(dev, r, Color(bg.r, bg.g, bg.b, 220.0f / 255.0f * a), 4.0f * s);
    drawRoundedBorder(dev, r, Color(c.accent2.r, c.accent2.g, c.accent2.b, 180.0f / 255.0f * a),
                      1.0f * s, 4.0f * s);
    if (primary)
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, utf8, r, Color(1, 1, 1, a));
    else
        wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, utf8, r,
                               Color(c.text.r, c.text.g, c.text.b, a));
}

// ============================================================
// 命中辅助（render/hover/click 共用同一几何算法）
// ============================================================

// 滚动区域实际内容宽（有滚动条时扣系统预留宽度，与 render 一致）
inline float regionContentW(const Layout& L, const RegionState* r) {
    return (r && r->hasScrollbar) ? L.contentW - kBarSpace * L.scale : L.contentW;
}

// 模板行更改按钮矩形（i = 行号）
inline Rect templateChangeBtn(const Layout& L, const RegionState* r, int i) {
    float cw = regionContentW(L, r);
    float scrollY = r ? r->scrollY : 0.0f;
    float rowY = L.contentAreaTop + i * (L.rowH + L.rowGap) - scrollY;
    return Rect(Vec2(L.contentX + cw - L.changeBtnW - 6.0f * L.scale,
                     rowY + (L.rowH - L.changeBtnH) * 0.5f),
                Vec2(L.changeBtnW, L.changeBtnH));
}

// 详细模式：命中色块（返回 55 项索引，-1 = 未命中）
inline int hitDetailSwatch(const Layout& L, const RegionState* r, const Vec2& m) {
    if (!r || !r->view.contains(m)) return -1;
    float scrollY = r->scrollY;
    float rowY = L.contentAreaTop - scrollY;
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 3; col++) {
            int gi = row * 3 + col;
            if (gi >= kColorGroupCountOf()) break;
            float cardX = L.contentX + col * (L.cardW + L.cardGap);
            float cardY = rowY;
            for (int si = 0; si < ci::colorGroupSize(gi); si++) {
                int itemIdx = ci::colorGroupStart(gi) + si;
                float wx = cardX + 6.0f * L.scale + (si % L.swatchPerRow) * L.gridSwatchStep;
                float wy = cardY + 16.0f * L.scale + (si / L.swatchPerRow) * L.gridSwatchStep;
                if (m.x >= wx && m.x <= wx + L.gridSwatch &&
                    m.y >= wy && m.y <= wy + L.gridSwatch)
                    return itemIdx;
            }
        }
        rowY += L.rowHeights[row] + L.cardGap;
    }
    return -1;
}

// 详细模式：四按钮矩形（idx 0导入/1导出/2重置/3保存）
inline Rect detailBtnRect(const Layout& L, const RegionState* r, int idx) {
    float cw = regionContentW(L, r);
    float scrollY = r ? r->scrollY : 0.0f;
    float totalW = L.detailBtnW * 4 + L.detailBtnGap * 3;
    float startX = L.contentX + (cw - totalW) * 0.5f;
    float y = L.contentAreaTop + L.totalGridH + L.cardGap - scrollY;
    return Rect(Vec2(startX + idx * (L.detailBtnW + L.detailBtnGap), y),
                Vec2(L.detailBtnW, L.detailBtnH));
}

// 打开颜色选择器（绑定 55 色项 + 停靠本窗口右侧）
inline void openPickerForThemeItem(WindowInstance& win, int itemIdx) {
    BindColorPickerThemeItem(g_currentTheme, itemIdx);
    g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
    SetColorPickerSpawnNear(win.id);
}

// 打开颜色选择器（绑定背景槽位 + 停靠本窗口右侧）
inline void openPickerForBgSlot(WindowInstance& win, int slot) {
    BindColorPickerBgSlot(slot);
    g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
    SetColorPickerSpawnNear(win.id);
}


} // namespace studio
} // namespace ui
