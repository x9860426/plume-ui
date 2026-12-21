// 沙盘设置窗（handler_ui_float）—— 模组页【页面】→【悬浮窗】→ 布局页左上【设置】打开
//
// 2026-12-05 用户口径：「沙盘设置：修改布局按照规定 F4 设置页，目前太敷衍的布局了」
//   → 不再自绘「组标题 + 分段控件」那套，整窗改用 F4 设置页(gset)同一套版式：
//     左侧导航（辅助线 / 画幅 / 演示页）+ 右侧卡片里的设置行（下拉 / 开关 / 说明）。
//     导航点击、行悬停、卡片折叠、内容滚动、下拉弹层全部走 gset 通用实现。
//   值仍只有一份（modpage::State::sbGuide / sbGuideTop / sbSafe / sbDemoDim / sbDemoBlank），
//   本窗只经 modPageSandboxView / modPageSetSandboxView / modPageDemoView /
//   modPageSetDemoView 读写（见 WinHandlers.h）。
#include "WinHandlers.h"
#include "WinHandlers_Graphics_Internal.h"
#include "WinHandlers_ModPage.h"

namespace ui {

namespace gset {

// ---- 沙盘参数 ↔ gset 行回调（Row 只认 get/set；值仍归 modpage 单源）----
static float sbGuideGet(void*) {
    int g = 1, r = 1;
    return modPageSandboxView(&g, &r) ? (float)g : 1.0f;
}
static void sbGuideSet(void*, float v) {
    int g = 1, r = 1;
    if (!modPageSandboxView(&g, &r)) return;
    modPageSetSandboxView((int)(v + 0.5f), r);
}
static float sbRatioGet(void*) {
    int g = 1, r = 1;
    return modPageSandboxView(&g, &r) ? (float)r : 1.0f;
}
static void sbRatioSet(void*, float v) {
    int g = 1, r = 1;
    if (!modPageSandboxView(&g, &r)) return;
    modPageSetSandboxView(g, (int)(v + 0.5f));
}
static float sbGuideTopGet(void*) {
    int t = 0;
    return modPageGuideTopView(&t) ? (float)t : 0.0f;
}
static void sbGuideTopSet(void*, float v) {
    modPageSetGuideTop((int)(v + 0.5f));
}
static float sbSafeGet(void*) {
    int on = 1;
    return modPageSafeView(&on) ? (float)on : 1.0f;
}
static void sbSafeSet(void*, float v) {
    modPageSetSafe((int)(v + 0.5f));
}
static float fitGet(void*) {
    int f = 0;
    return modPageLayoutFitView(&f) ? (float)f : 0.0f;
}
static void fitSet(void*, float v) {
    modPageSetLayoutFit((int)(v + 0.5f));
}
static float sbDimGet(void*) {
    int d = 0, b = 0;
    return modPageDemoView(&d, &b) ? (float)d : 0.0f;
}
static void sbDimSet(void*, float v) {
    int d = 0, b = 0;
    if (!modPageDemoView(&d, &b)) return;
    modPageSetDemoView((int)(v + 0.5f), b);
}
static float sbBlankGet(void*) {
    int d = 0, b = 0;
    return modPageDemoView(&d, &b) ? (float)b : 0.0f;
}
static void sbBlankSet(void*, float v) {
    int d = 0, b = 0;
    if (!modPageDemoView(&d, &b)) return;
    modPageSetDemoView(d, (int)(v + 0.5f));
}

static const char* const kBlankNames[kSbBlankCount] = {
    u8"关闭页面", u8"无反应·可调层", u8"无任何交互"
};

int buildSandboxRows(Row* r, State& st, int page) {
    (void)st;
    int n = 0;

    if (page <= 0) {                                    // 页 1：辅助线
        r[n++] = {RK_GROUP, u8"构图辅助"};
        {
            static const char* names[modpage::kSbGuideN] = {nullptr, nullptr, nullptr, nullptr};
            for (int i = 0; i < modpage::kSbGuideN; i++) names[i] = modPageSbGuideName(i);
            Row d; d.kind = RK_DROPDOWN; d.label = u8"沙盘红线";
            d.items = names; d.itemCount = modpage::kSbGuideN;
            d.get = sbGuideGet; d.set = sbGuideSet;
            r[n++] = d;
        }
        {
            static const char* tops[modpage::kSbGuideTopN] = {nullptr, nullptr};
            for (int i = 0; i < modpage::kSbGuideTopN; i++) tops[i] = modPageSbGuideTopName(i);
            Row d; d.kind = RK_DROPDOWN; d.label = u8"显示层级";
            d.items = tops; d.itemCount = modpage::kSbGuideTopN;
            d.get = sbGuideTopGet; d.set = sbGuideTopSet;
            r[n++] = d;
        }
        {
            // 顺序必须跟值一致：下标 = 值（0 关 / 1 开）。以前写成「开、关」，
            // 于是选「关」反而把开关置 1 —— 绿线关不掉（用户报的「绿色区域线还有」）。
            static const char* safes[2] = { u8"关", u8"开" };
            Row d; d.kind = RK_DROPDOWN; d.label = u8"16:9 安全区";
            d.items = safes; d.itemCount = 2;
            d.get = sbSafeGet; d.set = sbSafeSet;
            r[n++] = d;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"绿框只在【演示】里画：演示画布换成 4:3/21:9 这类比例时，圈出「最大 16:9 区域」，"
                      u8"摆在这片里换任何窗口都不会被裁。编辑画布本身是 16:9，不画绿框。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"十字 = 画布正中一横一竖；3×3 = 三等分；5×5 = 五等分（与 5×5 绑定格同分位）。"
                      u8"改档立即重排，不用重新载入。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"显示层级：「最后面」= 被 UI 按钮盖住（默认）；"
                      u8"「最前面」= 压在 UI 按钮上，方便对位。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"红线只画在画板上，不参与元素选择、不跟着导出。";
            r[n++] = h;
        }
    } else if (page == 1) {                             // 页 2：画幅
        r[n++] = {RK_GROUP, u8"模拟窗口比例"};
        {
            static const char* names[modpage::kSbRatioN] = {nullptr, nullptr, nullptr, nullptr, nullptr};
            for (int i = 0; i < modpage::kSbRatioN; i++) names[i] = modPageSbRatioName(i);
            Row d; d.kind = RK_DROPDOWN; d.label = u8"比例";
            d.items = names; d.itemCount = modpage::kSbRatioN;
            d.get = sbRatioGet; d.set = sbRatioSet;
            r[n++] = d;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"**16:9 = 布局档**：白底是 1920×1080 编辑画布，可以选中/拖动/拉伸/加块。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"**其余档 = 模拟演示**：白底换成那块窗口，UI 按自己的「相对坐标(3×3/5×5)"
                      u8"绑定 + 绝对距离」摆到模拟窗口的边上 —— 直接看这个比例下按钮会显示在哪儿。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"演示档不能编辑（工具钮除【返回】【设置】【演示】全灰），"
                      u8"点【演示】会按同一比例开一个模拟窗口预览。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"「跟随当前窗口」= 用程序窗口本身的比例（实时读窗口宽高），"
                      u8"窗口拉成什么形状，白底和演示就按那个形状算。";
            r[n++] = h;
        }
        r[n++] = {RK_GROUP, u8"这一页的布局适配"};
        {
            static const char* names[kLayoutFitCount] = {nullptr, nullptr};
            for (int i = 0; i < kLayoutFitCount; i++) names[i] = modPageLayoutFitName(i);
            Row d; d.kind = RK_DROPDOWN; d.label = u8"适配方式";
            d.items = names; d.itemCount = kLayoutFitCount;
            d.get = fitGet; d.set = fitSet;
            r[n++] = d;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"等比留白（默认）：居中绑定的块按一个比例等比居中，换比例只多出留白。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"非中心绑定（贴上/下/左/右）一律贴真实画布边，再 ± 元素属性里的"
                      u8"「绝对X/Y(px)」——绑定下方就真的贴底，不会跑到中间。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"这个档跟着页面走：每个页面（= 一个悬浮窗）各自一份，运行时同一档。";
            r[n++] = h;
        }
    } else {                                            // 页 3：演示页
        r[n++] = {RK_GROUP, u8"整页预览"};
        {
            Row t; t.kind = RK_TOGGLE; t.label = u8"全屏半透明";
            t.get = sbDimGet; t.set = sbDimSet;
            r[n++] = t;
        }
        {
            Row d; d.kind = RK_DROPDOWN; d.label = u8"点空白处";
            d.items = kBlankNames; d.itemCount = kSbBlankCount;
            d.get = sbBlankGet; d.set = sbBlankSet;
            r[n++] = d;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"演示 = 把整个底级页面铺满预览；关掉后回到当前活跃的底。";
            r[n++] = h;
        }
        {
            Row h; h.kind = RK_HINT;
            h.label = u8"「点空白处」三档只在页面配了窗口按钮时生效；"
                      u8"页面没配关闭钮时，点空白一律关页。";
            r[n++] = h;
        }
    }
    return n;
}

} // namespace gset

// 字形预热：本窗文案先一次性入集（绘制期再补字会重建字体图集纹理）
static void warmSandboxText(RenderDevice* dev) {
    static bool baked = false;
    if (baked) return;
    if (!g_uiCtx.font || !g_uiCtx.font->isReady()) return;
    const char* warm = u8"沙盘设置辅助线画幅演示页构图红线十字3×35×5比例当前窗口"
                       u8"全屏半透明点空白处关闭页面无反应·可调层无任何交互整页预览";
    if (!g_uiCtx.font->hasAllGlyphs(warm)) g_uiCtx.font->ensureGlyphs(dev, warm);
    if (g_uiCtx.smallFont && g_uiCtx.smallFont->isReady() &&
        !g_uiCtx.smallFont->hasAllGlyphs(warm))
        g_uiCtx.smallFont->ensureGlyphs(dev, warm);
    baked = true;
}

void renderUIFloat(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    warmSandboxText(dev);
    gset::render(dev, win, alpha, gset::kSandboxVariant);
}

bool clickUIFloat(WindowInstance& win, const Vec2& m) {
    return gset::click(win, m, gset::kSandboxVariant);
}

void hoverUIFloat(WindowInstance& win, const Vec2& m) {
    gset::hover(win, m, gset::kSandboxVariant);
}

void dragUIFloat(WindowInstance& win, const Vec2& m) {
    gset::drag(win, m, gset::kSandboxVariant);
}

void releaseUIFloat(WindowInstance& win, const Vec2& m) {
    gset::release(win, m, gset::kSandboxVariant);
}

bool wheelUIFloat(WindowInstance& win, const Vec2& m, float delta) {
    return gset::wheel(win, m, delta);
}

} // namespace ui

