#include "WinHandlers.h"
#include "core/Math.h"   // kPi / kDegToRad 单源
#include "UiContext.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "app/AppWindow.h"
#include "ImageSystem.h"
#include "config/FpsQualityApi.hpp"
#include "../Element.h"
#include "../Theme.h"
#include "core/Assets.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui {

// ============================================================
// 停靠窗口（LR=按钮纵向左侧 / TB=按钮横向顶部，对照参考 L1327-1716）
// 透明窗：系统不画 chrome，侧栏按钮/内容面板/关闭按钮全部自绘
// ============================================================
namespace dock {

static const char* TITLES[] = {"显示", "通用", "通知", "账户"};
static constexpr int BTN_COUNT = 4;

struct Layout {
    bool isLR;                 // true=LR（按钮纵向左侧）/ false=TB（按钮横向顶部）
    Rect btns[BTN_COUNT];      // 图标按钮
    Rect contentPanel;         // 内容面板（bg3@245 右/底圆角14）
    float iconSize;            // 图标基准尺寸 30×scale
};
static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    L.isLR = win.hasFlag(WIN_DOCK_HORIZONTAL);   // dock_lr 配置该标志
    L.iconSize = 30.0f * s;
    float pad = 6.0f * s;

    if (L.isLR) {
        // LR（参考 L1333-1347）：sideW70/btnH56 纵向左侧
        float sideW = 70.0f * s, btnH = 56.0f * s;
        for (int i = 0; i < BTN_COUNT; i++)
            L.btns[i] = Rect(Vec2(win.x + pad, win.y + pad + i * (btnH + pad)),
                             Vec2(sideW - pad, btnH));
        L.contentPanel = Rect(Vec2(win.x + sideW, win.y),
                              Vec2(win.w - sideW, win.h));
    } else {
        // TB（参考 L1527-1533）：btnH40/btnW56 横向顶部
        float btnH = 40.0f * s, btnW = 56.0f * s;
        float topH = pad + btnH;
        for (int i = 0; i < BTN_COUNT; i++)
            L.btns[i] = Rect(Vec2(win.x + pad + i * (btnW + pad), win.y + pad),
                             Vec2(btnW, btnH));
        L.contentPanel = Rect(Vec2(win.x, win.y + topH),
                              Vec2(win.w, win.h - topH));
    }
    return L;
}
struct State { int sel = 0; int hoverBtn = -1; };

// ---- 图标绘制（对照参考 ui_draw.cpp L650-767，GDI Color(a,r,g,b) 语义） ----

// 六边形（L650-660：6 点 60°i-30° 多边形 + 1.2f 描边）
static void drawHexagonIcon(RenderDevice* dev, float cx, float cy, float r,
                            const Color& fill, const Color& pen) {
    Vec2 pts[6];
    for (int i = 0; i < 6; i++) {
        float angle = (60.0f * i - 30.0f) * kDegToRad;
        pts[i] = Vec2(cx + r * cosf(angle), cy + r * sinf(angle));
    }
    fillPolygon(dev, pts, 6, fill);
    drawPolygonOutline(dev, pts, 6, 1.2f, pen);
}

// 立方体（L662-696：上/左/右三多边形 + 0.8f 边线）
static void drawCubeIcon(RenderDevice* dev, float cx, float cy, float size,
                         const Color& face, const Color& top, const Color& side,
                         float alpha) {
    float w = size * 0.5f, h = size * 0.3f;
    Vec2 topPts[4] = {
        {cx, cy - h}, {cx + w, cy - h * 0.5f}, {cx, cy}, {cx - w, cy - h * 0.5f}};
    Vec2 leftPts[4] = {
        {cx - w, cy - h * 0.5f}, {cx, cy}, {cx, cy + h}, {cx - w, cy + h * 0.5f}};
    Vec2 rightPts[4] = {
        {cx + w, cy - h * 0.5f}, {cx, cy}, {cx, cy + h}, {cx + w, cy + h * 0.5f}};
    fillPolygon(dev, topPts, 4, top);
    fillPolygon(dev, leftPts, 4, side);
    fillPolygon(dev, rightPts, 4, face);
    Color edge(80.0f / 255.0f, 60.0f / 255.0f, 30.0f / 255.0f,
               180.0f / 255.0f * alpha);
    drawPolygonOutline(dev, topPts, 4, 0.8f, edge);
    drawPolygonOutline(dev, leftPts, 4, 0.8f, edge);
    drawPolygonOutline(dev, rightPts, 4, 0.8f, edge);
}

// 浣熊脸（L698-717：脸+双耳+眼罩+双眼+鼻，椭圆中心坐标由 GDI 左上角换算）
static void drawRaccoonIcon(RenderDevice* dev, float cx, float cy, float size,
                            float alpha) {
    float r = size * 0.4f;
    Color face(180.0f / 255.0f, 170.0f / 255.0f, 160.0f / 255.0f,
               200.0f / 255.0f * alpha);
    Color ear(120.0f / 255.0f, 100.0f / 255.0f, 90.0f / 255.0f,
              180.0f / 255.0f * alpha);
    Color mask(60.0f / 255.0f, 40.0f / 255.0f, 30.0f / 255.0f,
               220.0f / 255.0f * alpha);
    Color eye(20.0f / 255.0f, 20.0f / 255.0f, 20.0f / 255.0f, alpha);
    Color nose(40.0f / 255.0f, 30.0f / 255.0f, 30.0f / 255.0f, alpha);
    fillEllipse(dev, cx, cy, r, r, face);                                    // 脸
    fillEllipse(dev, cx - r * 0.55f, cy - r * 1.1f + r * 0.25f,
                r * 0.25f, r * 0.25f, ear);                                   // 左耳
    fillEllipse(dev, cx + r * 0.55f, cy - r * 0.85f, r * 0.25f, r * 0.25f, ear); // 右耳
    fillEllipse(dev, cx - r * 0.45f, cy - r * 0.1f, r * 0.25f, r * 0.2f, mask);  // 眼罩左
    fillEllipse(dev, cx + r * 0.45f, cy - r * 0.1f, r * 0.25f, r * 0.2f, mask);  // 眼罩右
    fillEllipse(dev, cx - r * 0.35f, cy - r * 0.1f, r * 0.1f, r * 0.1f, eye);   // 眼左
    fillEllipse(dev, cx + r * 0.35f, cy - r * 0.1f, r * 0.1f, r * 0.1f, eye);   // 眼右
    fillEllipse(dev, cx, cy + r * 0.14f, r * 0.12f, r * 0.09f, nose);           // 鼻
}

// 宝剑（L719-743：5点刀刃 + 护手矩形 + 柄矩形 + 柄尾椭圆）
static void drawSwordIcon(RenderDevice* dev, float cx, float cy, float size,
                           float alpha) {
    float bladeLen = size * 0.6f, bladeW = size * 0.08f;
    float guardW = size * 0.25f, handleLen = size * 0.2f;
    Color blade(160.0f / 255.0f, 160.0f / 255.0f, 170.0f / 255.0f,
                220.0f / 255.0f * alpha);
    Color guard(100.0f / 255.0f, 80.0f / 255.0f, 50.0f / 255.0f,
                200.0f / 255.0f * alpha);
    Color handle(80.0f / 255.0f, 50.0f / 255.0f, 30.0f / 255.0f,
                 180.0f / 255.0f * alpha);
    Color pommel(120.0f / 255.0f, 80.0f / 255.0f, 40.0f / 255.0f,
                 200.0f / 255.0f * alpha);
    Vec2 bladePts[5] = {
        {cx, cy - bladeLen},
        {cx + bladeW, cy - bladeLen + bladeW},
        {cx + bladeW, cy + guardW * 0.5f},
        {cx - bladeW, cy + guardW * 0.5f},
        {cx - bladeW, cy - bladeLen + bladeW}};
    fillPolygon(dev, bladePts, 5, blade);
    drawRect(dev, Rect(Vec2(cx - guardW, cy + guardW * 0.5f),
                       Vec2(guardW * 2.0f, size * 0.06f)), guard);
    drawRect(dev, Rect(Vec2(cx - size * 0.04f, cy + guardW * 0.5f + size * 0.06f),
                       Vec2(size * 0.08f, handleLen)), handle);
    fillEllipse(dev, cx, cy + guardW * 0.5f + size * 0.06f + handleLen + size * 0.06f,
                size * 0.06f, size * 0.06f, pommel);
}

// 小人（L745-767：头椭圆 + 身体贝塞尔→多边形近似）
static void drawPersonIcon(RenderDevice* dev, float cx, float cy, float size,
                           float alpha) {
    float headR = size * 0.18f;
    Color head(160.0f / 255.0f, 140.0f / 255.0f, 130.0f / 255.0f,
               200.0f / 255.0f * alpha);
    Color body(100.0f / 255.0f, 90.0f / 255.0f, 80.0f / 255.0f,
               200.0f / 255.0f * alpha);
    fillEllipse(dev, cx, cy - size * 0.35f, headR, headR, head);
    // 身体：两侧贝塞尔（肩部曲线）+ 底边直线 → 7 点多边形近似
    Vec2 bodyPts[7] = {
        {cx - size * 0.20f, cy + size * 0.15f},
        {cx - size * 0.17f, cy - size * 0.02f},
        {cx - size * 0.10f, cy - size * 0.08f},
        {cx,                 cy - size * 0.10f},
        {cx + size * 0.10f, cy - size * 0.08f},
        {cx + size * 0.17f, cy - size * 0.02f},
        {cx + size * 0.20f, cy + size * 0.15f}};
    fillPolygon(dev, bodyPts, 7, body);
}

// 按钮图标总入口（对照参考 L1371-1386：0=六边形+立方体 1=浣熊 2=剑 3=小人）
static void drawDockIcon(RenderDevice* dev, int idx, float cx, float cy,
                         float iconSize, bool selected, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    if (idx == 0) {
        float hexR = iconSize * 0.55f;
        // 六边形图标的**色块本身**（不是窗口/卡片底板）：选中态用 cardBg1、
        // 未选中用 cardBg2，属于图标配色，禁止替换成 surfaceCard 派生色。
        const Color& hexFill = selected ? c.cardBg1 : c.cardBg2;
        drawHexagonIcon(dev, cx, cy, hexR,
                        Color(hexFill.r, hexFill.g, hexFill.b,
                              220.0f / 255.0f * alpha),
                        Color(c.accent.r, c.accent.g, c.accent.b,
                              180.0f / 255.0f * alpha));
        // 立方体三面色：top 0xffd700 / face 0xdaa520 / side 0xb8860b（参考 L1376-1378）
        Color cubeTop(0xff / 255.0f, 0xd7 / 255.0f, 0x00, alpha);
        Color cubeFace(0xda / 255.0f, 0xa5 / 255.0f, 0x20, alpha);
        Color cubeSide(0xb8 / 255.0f, 0x86 / 255.0f, 0x0b, alpha);
        drawCubeIcon(dev, cx, cy + 2.0f * s, iconSize * 0.7f,
                     cubeFace, cubeTop, cubeSide, alpha);
    } else if (idx == 1) {
        drawRaccoonIcon(dev, cx, cy, iconSize, alpha);
    } else if (idx == 2) {
        drawSwordIcon(dev, cx, cy, iconSize * 1.1f, alpha);
    } else {
        drawPersonIcon(dev, cx, cy, iconSize * 1.2f, alpha);
    }
}

// 内容页（对照参考 L1414-1510 四页；inputH28 圆角6 边框@100）
static void drawContentPage(RenderDevice* dev, const WindowInstance& win,
                            const Rect& panel, int page, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float cx = panel.pos.x + 16.0f * s;
    float cw = panel.size.x - 32.0f * s;
    float cy = panel.pos.y + 16.0f * s;

    // 标题：16px Bold text@255（参考 L1400-1407）
    wctl::drawTextScaled(dev, g_uiCtx.font, TITLES[page],
                         Rect(Vec2(cx, cy), Vec2(cw, 28.0f * s)),
                         Color(c.text.r, c.text.g, c.text.b, alpha), 16.0f, 0);
    cy += 36.0f * s;

    // 输入框样式（参考 L1409-1412）：inputBg@240 / inputBorder@100 / r6
    auto inputAt = [&](float y) {
        return Rect(Vec2(cx, y), Vec2(cw, 28.0f * s));
    };
    auto drawBox = [&](const Rect& r, const char* val) {
        float rad = 6.0f * s;
        drawRoundedRect(dev, r, Color(c.inputBg.r, c.inputBg.g, c.inputBg.b,
                                      240.0f / 255.0f * alpha), rad);
        drawRoundedBorder(dev, r, Color(c.inputBorder.r, c.inputBorder.g,
                                        c.inputBorder.b,
                                        100.0f / 255.0f * alpha),
                          g_uiCtx.borderWidth(), rad);
        wctl::drawTextScaled(dev, g_uiCtx.font, val,
                             Rect(Vec2(r.pos.x + 10.0f * s, r.pos.y),
                                  Vec2(r.size.x - 20.0f * s, r.size.y)),
                             Color(c.text.r, c.text.g, c.text.b, alpha), 13.0f, 0);
    };
    auto label = [&](const char* text, float y, float w) {
        wctl::drawTextScaled(dev, g_uiCtx.font, text,
                             Rect(Vec2(cx, y), Vec2(w, 18.0f * s)),
                             Color(c.tabText.r, c.tabText.g, c.tabText.b,
                                   180.0f / 255.0f * alpha), 12.0f, 0);
    };

    if (page == 0) {
        // 显示：分辨率 + 亮度(65%) + 刷新率（参考 L1414-1436）
        label("分辨率", cy, cw); cy += 22.0f * s;
        drawBox(inputAt(cy), "1920×1080"); cy += 40.0f * s;
        label("亮度", cy, 80.0f * s);
        wctl::drawSlider(dev, Rect(Vec2(cx + 90.0f * s, cy + 6.0f * s),
                                   Vec2(cw - 90.0f * s, 6.0f * s)), 0.65f, false, alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, "65%",
                             Rect(Vec2(cx + cw - 40.0f * s, cy - 2.0f * s),
                                  Vec2(40.0f * s, 18.0f * s)),
                             Color(c.text.r, c.text.g, c.text.b,
                                   200.0f / 255.0f * alpha), 11.0f, 2);
        cy += 30.0f * s;
        label("刷新率", cy, cw); cy += 22.0f * s;
        drawBox(inputAt(cy), "60Hz");
    } else if (page == 1) {
        // 通用：语言 + 自动更新开关 + 启动页（参考 L1437-1459）
        label("语言", cy, cw); cy += 22.0f * s;
        drawBox(inputAt(cy), "简体中文"); cy += 40.0f * s;
        label("自动更新", cy, 80.0f * s);
        wctl::drawToggleOn(dev, Rect(Vec2(cx + 90.0f * s, cy - 4.0f * s),
                                     Vec2(50.0f * s, 26.0f * s)), alpha);
        cy += 30.0f * s;
        label("启动页", cy, cw); cy += 22.0f * s;
        drawBox(inputAt(cy), "首页");
    } else if (page == 2) {
        // 通知：音量(50%) + 通知开关 + 选项A勾选（参考 L1460-1488）
        label("音量", cy, 80.0f * s);
        wctl::drawSlider(dev, Rect(Vec2(cx + 90.0f * s, cy + 6.0f * s),
                                   Vec2(cw - 90.0f * s, 6.0f * s)), 0.5f, false, alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, "50%",
                             Rect(Vec2(cx + cw - 40.0f * s, cy - 2.0f * s),
                                  Vec2(40.0f * s, 18.0f * s)),
                             Color(c.text.r, c.text.g, c.text.b,
                                   200.0f / 255.0f * alpha), 11.0f, 2);
        cy += 30.0f * s;
        label("通知", cy, 80.0f * s);
        wctl::drawToggleOn(dev, Rect(Vec2(cx + 90.0f * s, cy - 4.0f * s),
                                     Vec2(50.0f * s, 26.0f * s)), alpha);
        cy += 30.0f * s;
        label("选项 A", cy, 80.0f * s);
        // 复选框统一走 wctl::drawCheck（全引擎唯一绘制，勾显隐全局单源）
        float cbS = 18.0f * s;
        Rect cb(Vec2(cx + 90.0f * s, cy), Vec2(cbS, cbS));
        wctl::drawCheck(dev, cb, true, false, alpha);
    } else {
        // 账户：用户名 + 密码 + 记住登录空勾选框（参考 L1489-1509）
        label("用户名", cy, cw); cy += 22.0f * s;
        drawBox(inputAt(cy), "admin"); cy += 40.0f * s;
        label("密码", cy, cw); cy += 22.0f * s;
        drawBox(inputAt(cy), "••••••"); cy += 40.0f * s;
        label("记住登录", cy, 80.0f * s);
        float cbS = 18.0f * s;
        Rect cb(Vec2(cx + 90.0f * s, cy), Vec2(cbS, cbS));
        wctl::drawCheck(dev, cb, false, false, alpha);
    }
}

} // namespace dock

void renderDock(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    dock::Layout L = dock::layout(win);
    dock::State& s = win.getState<dock::State>();
    float sc = g_uiCtx.scale;
    float btnRadius = 12.0f * sc * g_uiCtx.radiusScale();
    float contentRadius = 14.0f * sc * g_uiCtx.radiusScale();

    // ---- 4 个图标按钮（对照参考 L1344-1387 / L1541-1583） ----
    for (int i = 0; i < dock::BTN_COUNT; i++) {
        const Rect& r = L.btns[i];
        bool sel = (s.sel == i), hov = (s.hoverBtn == i);
        // 阴影：基础厚度值（参考 L1353 无加值）
        {
            int blur = (int)g_uiCtx.shadowBlur();
            float a255 = g_uiCtx.shadowAlpha() * 255.0f;
            for (int k = blur; k >= 1; k--) {
                float al = a255 * (float)(blur - k + 1) / (float)blur / 2.0f / 255.0f * alpha;
                if (al <= 0.0f) continue;
                drawRoundedRect(dev, Rect(Vec2(r.pos.x + k, r.pos.y + k), r.size),
                                Color(0, 0, 0, al), btnRadius);
            }
        }
        // 底色：选中 tabSelBg / hover btnHover1 / 普通 tabBg，@245（参考 L1355-1357）
        const Color& bgc = sel ? c.tabSelBg : (hov ? c.btnHover1 : c.tabBg);
        Color bg(bgc.r, bgc.g, bgc.b, 245.0f / 255.0f * alpha);
        if (L.isLR) drawLeftRoundedRect(dev, r, bg, btnRadius);
        else        drawTopRoundedRect(dev, r, bg, btnRadius);
        // 边框：普通 groupBorder@80 BorderWidth / 选中 accent@120 1.2f（参考 L1359-1365）
        if (!sel) {
            Color bc(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b,
                     80.0f / 255.0f * alpha);
            if (L.isLR) drawLeftRoundedBorder(dev, r, bc, g_uiCtx.borderWidth(), btnRadius);
            else        drawTopRoundedBorder(dev, r, bc, g_uiCtx.borderWidth(), btnRadius);
        } else {
            Color bc(c.accent.r, c.accent.g, c.accent.b, 120.0f / 255.0f * alpha);
            if (L.isLR) drawLeftRoundedBorder(dev, r, bc, 1.2f, btnRadius);
            else        drawTopRoundedBorder(dev, r, bc, 1.2f, btnRadius);
        }
        // 图标（按钮中心）
        dock::drawDockIcon(dev, i, r.pos.x + r.size.x * 0.5f,
                           r.pos.y + r.size.y * 0.5f, L.iconSize, sel, alpha);
    }

    // ---- 内容面板（参考 L1389-1395：阴影+2/+15、bg3@245、groupBorder@80） ----
    const Rect& cp = L.contentPanel;
    {
        int blur = (int)(g_uiCtx.shadowBlur() + 2.0f);
        float a255 = g_uiCtx.shadowAlpha() * 255.0f + 15.0f;
        for (int k = blur; k >= 1; k--) {
            float al = a255 * (float)(blur - k + 1) / (float)blur / 2.0f / 255.0f * alpha;
            if (al <= 0.0f) continue;
            drawRoundedRect(dev, Rect(Vec2(cp.pos.x + k, cp.pos.y + k), cp.size),
                            Color(0, 0, 0, al), contentRadius);
        }
    }
    // 内容底板：surfaceBase（主题基础面派生）——bg3 在浅色/高光主题里会发白
    const Color cpBase = surfaceBase(c);
    Color cpBg(cpBase.r, cpBase.g, cpBase.b, 245.0f / 255.0f * alpha);
    if (L.isLR) drawRightRoundedRect(dev, cp, cpBg, contentRadius);
    else        drawBottomRoundedRect(dev, cp, cpBg, contentRadius);
    Color cpBorder(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b,
                   80.0f / 255.0f * alpha);
    if (L.isLR) drawRightRoundedBorder(dev, cp, cpBorder, g_uiCtx.borderWidth(), contentRadius);
    else        drawBottomRoundedBorder(dev, cp, cpBorder, g_uiCtx.borderWidth(), contentRadius);

    // 内容页
    dock::drawContentPage(dev, win, cp, s.sel, alpha);
    // 关闭按钮：主线统一按钮系统绘制（WIN_HAS_CLOSE，矢量X），
    // 不再模块自绘（旧自绘用"✕"字符渲染存在字形缺失乱码问题）
}

bool clickDock(WindowInstance& win, const Vec2& m) {
    dock::Layout L = dock::layout(win);
    dock::State& s = win.getState<dock::State>();
    for (int i = 0; i < dock::BTN_COUNT; i++) {
        if (L.btns[i].contains(m)) { s.sel = i; return true; }
    }
    return false;
}

void hoverDock(WindowInstance& win, const Vec2& m) {
    dock::Layout L = dock::layout(win);
    dock::State& s = win.getState<dock::State>();
    s.hoverBtn = -1;
    for (int i = 0; i < dock::BTN_COUNT; i++)
        if (L.btns[i].contains(m)) { s.hoverBtn = i; break; }
}

} // namespace ui