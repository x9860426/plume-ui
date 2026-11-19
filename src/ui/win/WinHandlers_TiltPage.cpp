// AI生成
// ============================================================
// 3D 倾斜页面（handler_tilt_page）
//
// 版式（用户定稿）：
//   ┌──────────────────────────────┐
//   │ 侧栏 5 标签 │ 表单内容        │  ← 这一整块就是「页面」，没有外层卡片
//   │             │                 │
//   │             │ [测试按钮] N 次 │
//   │             │      取消  确定 │
//   │ 上   下   左   右   归位       │  ← 方向键在页面内部，随页面一起倾斜
//   └──────────────────────────────┘
//   倾斜面 = 窗口内容区本身；里面每一件都是真实控件（标签可切页、滑条可拖、
//   测试按钮计数、确定/取消关窗、方向键连续倾倒），点哪都按逆变换回页面坐标判。
//
// 实现（普通悬浮窗 + 一次页面投影，不自绘多边形、不做贴图）：
//   · 页面内容按页面坐标绘制（页面左上角=原点，与普通窗口写法一致）；
//   · 绘制期间挂两件东西：
//       1) VertexProjectFn —— 提交前把顶点从页面坐标透视投影到屏幕；
//       2) setPageTransform —— SDF 图元在片元里用「屏幕→页面 逆单应」把
//          像素变回页面坐标再求距离场（圆角/描边/滑条保持 SDF 软边）；
//   · 命中用同一个逆单应把屏幕点变回页面点，与绘制几何同源；
//   · makeProj() 是唯一投影公式：映射/逆映射/顶点变换/片元 uniform 共用。
//
// 动画 steady_clock 真实 dt（钳 0~0.05s）；配色 currentColors()，
// 圆角 × g_uiCtx.radiusScale()，线宽 g_uiCtx.borderWidth()。
// ============================================================
#include "WinHandlers.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "../Element.h"
#include "../Theme.h"
#include "../Font.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace ui {
namespace tiltpage {

// ============================================================
// 参数（单源）
// ============================================================
static constexpr float kCamera      = 3.20f;   // 相机距离（以页半宽为 1）
static constexpr float kMaxPitch    = 0.40f;   // 俯仰上限（弧度）
static constexpr float kMaxYaw      = 0.50f;   // 偏航上限（弧度）
static constexpr float kFitPad      = 2.0f;    // 适配窗口时的最小留白（逻辑像素）
static constexpr float kSpringK     = 26.0f;   // 回弹刚度
static constexpr float kSpringD     = 8.6f;    // 回弹阻尼
static constexpr float kSpringKDrag = 46.0f;   // 拖拽期刚度（跟手）
static constexpr float kSpringDDrag = 10.0f;   // 拖拽期阻尼
static constexpr float kHoldSpeed   = 1.00f;   // 方向键角速度（rad/s）
static constexpr float kDtClamp     = 0.05f;   // dt 上限（1/20 s）

static constexpr float kPadH        = 34.0f;   // 方向键行高（逻辑）
static constexpr float kPadGap      = 12.0f;   // 表单区与方向键行间距（逻辑）
static constexpr float kPadGapX     = 8.0f;    // 方向键水平间隔（逻辑）
static constexpr float kPadMaxW     = 96.0f;   // 单个方向键最大宽（逻辑）
static constexpr float kLabelPx     = 9.5f;    // 读数/提示字号
static constexpr float kInitialPitch= 0.00f;   // 打开时正对（按方向键才倾倒）
static constexpr float kInitialYaw  = 0.00f;

// ============================================================
// 页面版式（侧栏/表单/按钮全部复制自 side_settings，含方向键行）
// ============================================================
static const char* ITEMS[] = {"常规", "显示", "音频", "网络", "高级"};
static constexpr int ITEM_COUNT = 5;

struct PageLayout {
    Rect page;                              // 页面 = 窗口内容区（无外层卡片）
    Rect inner;                             // 表单区（页面去掉底部方向键行）
    Rect sidePanel;                         // 侧栏底板
    Rect items[ITEM_COUNT];                 // 侧栏标签项
    float contentX = 0.f, contentW = 0.f;   // 内容区起点/宽
    Rect saveBtn, cancelBtn;                // 底部按钮
    Rect testBtn;                           // 测试按钮（真实点击，计数）
    Rect brightTrack, volTrack;             // 亮度/音量滑条轨道（可拖）
    Rect pad;                               // 方向键行（页面内部底部）
};

static PageLayout pageLayout(const WindowInstance& win) {
    PageLayout L;
    float s = g_uiCtx.scale;
    float titleH = win.hasTitleBar() ? wbtn::titleBarHeight(win) : 0.0f;

    // 倾斜面就是窗口内容区：不再外包一层卡片，也不留边距
    L.page = Rect(Vec2(win.x, win.y + titleH),
                  Vec2(std::max(win.w, 80.f * s), std::max(win.h - titleH, 120.f * s)));
    float dpadH = kPadH * s, dpadGap = kPadGap * s;
    L.inner = Rect(L.page.pos, Vec2(L.page.size.x,
                                    std::max(L.page.size.y - dpadH - dpadGap, 100.f * s)));

    // ---- 以下与 side_settings 逐值一致，只把 win.* 换成 inner ----
    float sideW = 100.0f * s;
    L.sidePanel = Rect(Vec2(L.inner.pos.x, L.inner.pos.y), Vec2(sideW, L.inner.size.y));
    float itemH = 32.0f * s, startY = L.inner.pos.y + 16.0f * s;
    for (int i = 0; i < ITEM_COUNT; i++)
        L.items[i] = Rect(Vec2(L.inner.pos.x + 8.0f * s, startY + i * itemH),
                          Vec2(sideW - 16.0f * s, itemH - 4.0f * s));
    L.contentX = L.inner.pos.x + sideW + 12.0f * s;
    L.contentW = std::max(L.inner.size.x - sideW - 24.0f * s, 60.0f * s);

    float btnY = L.inner.pos.y + L.inner.size.y - 44.0f * s + 8.0f * s;
    float saveW = 80.0f * s;
    L.saveBtn = Rect(Vec2(L.inner.pos.x + L.inner.size.x - saveW - 16.0f * s, btnY),
                     Vec2(saveW, 28.0f * s));
    L.cancelBtn = Rect(Vec2(L.inner.pos.x + L.inner.size.x - saveW - 80.0f * s - 28.0f * s, btnY),
                       Vec2(80.0f * s, 28.0f * s));
    L.testBtn = Rect(Vec2(L.contentX, btnY), Vec2(104.0f * s, 28.0f * s));

    // 滑条轨道（与 drawContentPage 同一处，命中复用）
    L.brightTrack = Rect(Vec2(L.contentX + 90.0f * s,
                              L.inner.pos.y + 16.0f * s + 56.0f * s + 6.0f * s),
                         Vec2(std::max(L.contentW - 130.0f * s, 40.0f * s), 6.0f * s));
    L.volTrack = Rect(Vec2(L.contentX + 90.0f * s, L.inner.pos.y + 16.0f * s + 6.0f * s),
                      Vec2(std::max(L.contentW - 130.0f * s, 40.0f * s), 6.0f * s));

    // 方向键行：内容区宽度内五等分，位于页面内部底部
    float rowW = std::min(L.contentW, 5.0f * kPadMaxW * s + 4.0f * kPadGapX * s);
    L.pad = Rect(Vec2(L.contentX + (L.contentW - rowW) * 0.5f,
                      L.page.pos.y + L.page.size.y - dpadH),
                 Vec2(rowW, dpadH));
    return L;
}

// 方向键矩形（由 L.pad 五等分）
static void padKeys(const PageLayout& L, Rect out[5]) {
    float s = g_uiCtx.scale;
    float keyW = (L.pad.size.x - kPadGapX * 4.0f * s) / 5.0f;
    for (int i = 0; i < 5; ++i)
        out[i] = Rect(Vec2(L.pad.pos.x + i * (keyW + kPadGapX * s), L.pad.pos.y),
                      Vec2(keyW, L.pad.size.y));
}

// ============================================================
// 窗口状态
// ============================================================
struct State {
    float pitch = kInitialPitch, yaw = kInitialYaw;         // 目标角
    float viewPitch = kInitialPitch, viewYaw = kInitialYaw; // 当前角（弹簧逼近）
    float velPitch = 0.f, velYaw = 0.f;

    int   heldDir = -1;                  // 0 上 / 1 下 / 2 左 / 3 右（按住持续倾倒）
    int   dragMode = 0;                  // 0 无 / 1 倾倒 / 2 亮度滑条 / 3 音量滑条

    float brightness = 0.65f;
    float volume = 0.50f;
    int   clicks = 0;
    float flash = 0.f;
    int   pressBtn = 0;                  // 0 无 / 1 测试 / 2 确定 / 3 取消

    int   hoverItem = -1;
    bool  hoverSave = false, hoverCancel = false, hoverTest = false;
    bool  hoverClose = false;
    int   hoverPad = -1;
    bool  hoverBright = false, hoverVol = false;

    bool     clockInit = false;
    uint64_t lastMs = 0;
};

// ============================================================
// 投影（页面坐标 ↔ 屏幕坐标）：yaw 绕竖轴、pitch 绕横轴，透视除法归一。
// 页面 (px,py) → 屏幕是单应 H：screen = H*(px,py,1)（齐次除法）。
// H 的逆同时供片元 SDF 与命中使用，三处几何同源。
// ============================================================
struct Proj {
    float h[9];
    float inv[9];

    Vec2 map(const Vec2& p) const {
        float x = h[0] * p.x + h[1] * p.y + h[2];
        float y = h[3] * p.x + h[4] * p.y + h[5];
        float w = h[6] * p.x + h[7] * p.y + h[8];
        if (w < 1e-4f) w = 1e-4f;
        return Vec2(x / w, y / w);
    }
    bool unmap(const Vec2& sPos, Vec2& out) const {
        float x = inv[0] * sPos.x + inv[1] * sPos.y + inv[2];
        float y = inv[3] * sPos.x + inv[4] * sPos.y + inv[5];
        float w = inv[6] * sPos.x + inv[7] * sPos.y + inv[8];
        if (std::fabs(w) < 1e-6f) return false;
        out = Vec2(x / w, y / w);
        return true;
    }
};

static void invertH(Proj& P) {
    float det = P.h[0] * (P.h[4] * P.h[8] - P.h[5] * P.h[7])
              - P.h[1] * (P.h[3] * P.h[8] - P.h[5] * P.h[6])
              + P.h[2] * (P.h[3] * P.h[7] - P.h[4] * P.h[6]);
    if (std::fabs(det) < 1e-9f) {
        P.inv[0] = 1.f; P.inv[1] = 0.f; P.inv[2] = 0.f;
        P.inv[3] = 0.f; P.inv[4] = 1.f; P.inv[5] = 0.f;
        P.inv[6] = 0.f; P.inv[7] = 0.f; P.inv[8] = 1.f;
        return;
    }
    float id = 1.0f / det;
    P.inv[0] = (P.h[4] * P.h[8] - P.h[5] * P.h[7]) * id;
    P.inv[1] = (P.h[2] * P.h[7] - P.h[1] * P.h[8]) * id;
    P.inv[2] = (P.h[1] * P.h[5] - P.h[2] * P.h[4]) * id;
    P.inv[3] = (P.h[5] * P.h[6] - P.h[3] * P.h[8]) * id;
    P.inv[4] = (P.h[0] * P.h[8] - P.h[2] * P.h[6]) * id;
    P.inv[5] = (P.h[2] * P.h[3] - P.h[0] * P.h[5]) * id;
    P.inv[6] = (P.h[3] * P.h[7] - P.h[4] * P.h[6]) * id;
    P.inv[7] = (P.h[1] * P.h[6] - P.h[0] * P.h[7]) * id;
    P.inv[8] = (P.h[0] * P.h[4] - P.h[1] * P.h[3]) * id;
}

static Proj makeProj(float pitch, float yaw, const Rect& page, const Rect& winRect) {
    Proj P;
    float D = kCamera;
    float cx = page.pos.x + page.size.x * 0.5f;
    float cy = page.pos.y + page.size.y * 0.5f;
    float hw = std::max(page.size.x * 0.5f, 1.0f);
    float hh = std::max(page.size.y * 0.5f, 1.0f);
    float cp = std::cos(pitch), sp = std::sin(pitch);
    float cyw = std::cos(yaw), syw = std::sin(yaw);

    // 分子（齐次 X/Y）与分母（深度）都关于 (px,py,1) 线性 → 直接写 3×3
    P.h[0] = -cx * cp * syw / hw + cyw * D;
    P.h[1] = -cx * sp / hh;
    P.h[2] = cx * D + cx * sp * cy / hh + cx * cp * syw * cx / hw - cyw * D * cx;

    P.h[3] = -cy * cp * syw / hw - syw * sp * D;
    P.h[4] = -cy * sp / hh + cp * D;
    P.h[5] = cy * D + cy * sp * cy / hh + cy * cp * syw * cx / hw
           - cp * D * cy + syw * sp * D * cx;

    P.h[6] = -cp * syw / hw;
    P.h[7] = -sp / hh;
    P.h[8] = D + sp * cy / hh + cp * syw * cx / hw;

    // 适窗：把倾斜后的页面四角整体缩放到窗口内（任何角度都不会被窗口裁掉，
    // 也不会露出窗口底色——窗口是透明的，外面就是真实背景）
    {
        float pad = kFitPad * g_uiCtx.scale;
        Vec2 q[4] = {
            P.map(Vec2(page.pos.x, page.pos.y)),
            P.map(Vec2(page.pos.x + page.size.x, page.pos.y)),
            P.map(Vec2(page.pos.x + page.size.x, page.pos.y + page.size.y)),
            P.map(Vec2(page.pos.x, page.pos.y + page.size.y))
        };
        float minX = q[0].x, maxX = q[0].x, minY = q[0].y, maxY = q[0].y;
        for (int i = 1; i < 4; ++i) {
            minX = std::min(minX, q[i].x); maxX = std::max(maxX, q[i].x);
            minY = std::min(minY, q[i].y); maxY = std::max(maxY, q[i].y);
        }
        float availW = std::max(winRect.size.x - pad * 2.f, 1.f);
        float availH = std::max(winRect.size.y - pad * 2.f, 1.f);
        float bw = std::max(maxX - minX, 1e-3f);
        float bh = std::max(maxY - minY, 1e-3f);
        float k2 = std::min(1.0f, std::min(availW / bw, availH / bh));

        // 先绕包围盒中心缩放，再平移到窗口中心
        float bx = (minX + maxX) * 0.5f, by = (minY + maxY) * 0.5f;
        float wx = winRect.pos.x + winRect.size.x * 0.5f;
        float wy = winRect.pos.y + winRect.size.y * 0.5f;
        float tx = wx - k2 * bx, ty = wy - k2 * by;
        P.h[0] = k2 * P.h[0] + tx * P.h[6];
        P.h[1] = k2 * P.h[1] + tx * P.h[7];
        P.h[2] = k2 * P.h[2] + tx * P.h[8];
        P.h[3] = k2 * P.h[3] + ty * P.h[6];
        P.h[4] = k2 * P.h[4] + ty * P.h[7];
        P.h[5] = k2 * P.h[5] + ty * P.h[8];
    }

    invertH(P);
    return P;
}

// 顶点投影钩子：页面坐标 → 屏幕（每批提交前就地变换）
static void projectVerts(void* user, Vertex* verts, int count) {
    const Proj* P = (const Proj*)user;
    for (int i = 0; i < count; ++i) verts[i].pos = P->map(verts[i].pos);
}

// 窗口矩形（倾斜面适配范围的基准）
static Rect windowRect(const WindowInstance& win) {
    return Rect(Vec2(win.x, win.y), Vec2(win.w, win.h));
}

// ============================================================
// 页面绘制（内容复制自 sideset：侧栏 + 五页表单 + 底部按钮）
// ============================================================
static void drawSideItem(RenderDevice* dev, const Rect& r, const char* text,
                         bool selected, bool hovered, float alpha) {
    ThemeColors& c = currentColors();
    float rad = 6.0f * g_uiCtx.scale * g_uiCtx.radiusScale();
    if (selected) {
        if (c.antialias) {
            drawRoundedGradientRect(dev, r,
                Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                Color(c.accent2.r, c.accent2.g, c.accent2.b, alpha), rad);
        } else {
            drawRoundedRect(dev, r,
                Color(c.accent.r, c.accent.g, c.accent.b, alpha), rad);
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.btnText.r, c.btnText.g, c.btnText.b, alpha), 12.0f, 1);
    } else if (hovered) {
        drawRoundedRect(dev, r, Color(c.tabBg.r, c.tabBg.g, c.tabBg.b,
                                      200.0f / 255.0f * alpha), rad);
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.text.r, c.text.g, c.text.b,
                                   220.0f / 255.0f * alpha), 12.0f, 1);
    } else {
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.text.r, c.text.g, c.text.b,
                                   160.0f / 255.0f * alpha), 12.0f, 1);
    }
}

static void drawLabel(RenderDevice* dev, float x, float y, float w,
                      const char* text, float alpha) {
    ThemeColors& c = currentColors();
    wctl::drawTextScaled(dev, g_uiCtx.font, text,
                         Rect(Vec2(x, y), Vec2(w, 16.0f * g_uiCtx.scale)),
                         Color(c.text.r, c.text.g, c.text.b,
                               170.0f / 255.0f * alpha), 11.0f, 0);
}

static void drawContentPage(RenderDevice* dev, const PageLayout& L, const State& st,
                            int page, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    float x = L.contentX, w = L.contentW;
    float cy = L.inner.pos.y + 16.0f * s;
    float rowH = 56.0f * s;

    if (page == 0) {
        drawLabel(dev, x, cy, w, "名称", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "用户", nullptr, false, false, alpha);
        cy += rowH;
        drawLabel(dev, x, cy, w, "语言", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "中文", nullptr, false, false, alpha);
    } else if (page == 1) {
        drawLabel(dev, x, cy, w, "分辨率", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "1920×1080", nullptr, false, false, alpha);
        cy += rowH;
        char val[32];
        std::snprintf(val, sizeof(val), "%d%%", (int)(st.brightness * 100.f + 0.5f));
        drawLabel(dev, x, cy, 80.0f * s, "亮度", alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, val,
                             Rect(Vec2(L.brightTrack.pos.x + L.brightTrack.size.x - 44.0f * s,
                                       cy - 2.0f * s), Vec2(44.0f * s, 14.0f * s)),
                             Color(c.accent.r, c.accent.g, c.accent.b, alpha), 11.0f, 2);
        wctl::drawSlider(dev, L.brightTrack, st.brightness, st.hoverBright, alpha);
    } else if (page == 2) {
        char val[32];
        std::snprintf(val, sizeof(val), "%d%%", (int)(st.volume * 100.f + 0.5f));
        drawLabel(dev, x, cy, 80.0f * s, "主音量", alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, val,
                             Rect(Vec2(L.volTrack.pos.x + L.volTrack.size.x - 44.0f * s,
                                       cy - 2.0f * s), Vec2(44.0f * s, 14.0f * s)),
                             Color(c.accent.r, c.accent.g, c.accent.b, alpha), 11.0f, 2);
        wctl::drawSlider(dev, L.volTrack, st.volume, st.hoverVol, alpha);
        cy += 40.0f * s;
        drawLabel(dev, x, cy, w, "音效", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "环绕声", nullptr, false, false, alpha);
    } else if (page == 3) {
        drawLabel(dev, x, cy, w, "连接", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "WiFi已连接", nullptr, false, false, alpha);
        cy += rowH;
        drawLabel(dev, x, cy, w, "延迟", alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, "12ms",
                             Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                             Color(c.accent.r, c.accent.g, c.accent.b, alpha), 12.0f, 0);
    } else {
        drawLabel(dev, x, cy, w, "调试模式", alpha);
        wctl::drawCheck(dev, Rect(Vec2(x, cy + 4.0f * s), Vec2(16.0f * s, 16.0f * s)),
                        true, false, alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, "启用",
                             Rect(Vec2(x + 16.0f * s + 8.0f * s, cy),
                                  Vec2(w - 24.0f * s, 24.0f * s)),
                             Color(c.text.r, c.text.g, c.text.b, alpha), 12.0f, 0);
        cy += 40.0f * s;
        drawLabel(dev, x, cy, w, "日志级别", alpha);
        wctl::drawInput(dev, Rect(Vec2(x, cy + 20.0f * s), Vec2(w, 28.0f * s)),
                        "详细", nullptr, false, false, alpha);
    }
}

// 方向键（页面内部底部；与控件同层，随页面倾斜）
static const char* PAD_TEXT[5] = {"上", "下", "左", "右", "归位"};

static void drawPage(RenderDevice* dev, const WindowInstance& win,
                     const PageLayout& L, const State& st, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;

    // 页面本体（这一层就是“页面”，不是外包卡片：倾斜面 = 窗口内容本身）
    float pageRad = 12.0f * s * g_uiCtx.radiusScale();
    drawRoundedRect(dev, L.page, Color(c.cardBg1.r, c.cardBg1.g, c.cardBg1.b,
                                       252.0f / 255.0f * alpha), pageRad);

    // 侧栏底板（bg3@240 左圆角）——属于页面内部
    float sideRadius = 10.0f * s * g_uiCtx.radiusScale();
    drawLeftRoundedRect(dev, L.sidePanel, Color(c.bg3.r, c.bg3.g, c.bg3.b,
                                                240.0f / 255.0f * alpha), sideRadius);
    drawLeftRoundedBorder(dev, L.sidePanel,
                          Color(c.accent.r, c.accent.g, c.accent.b,
                                80.0f / 255.0f * alpha),
                          g_uiCtx.borderWidth(), sideRadius);

    for (int i = 0; i < ITEM_COUNT; i++)
        drawSideItem(dev, L.items[i], ITEMS[i],
                     win.tabSel == i, st.hoverItem == i, alpha);

    drawContentPage(dev, L, st, win.tabSel, alpha);

    // 测试按钮（真实点击，计数在右侧）
    {
        char cnt[48];
        std::snprintf(cnt, sizeof(cnt), "点击 %d 次", st.clicks);
        wctl::drawBtn(dev, L.testBtn, "测试按钮",
                      st.pressBtn == 1 || st.hoverTest,
                      alpha * (0.92f + 0.08f * st.flash), 12.0f);
        wctl::drawTextScaled(dev, g_uiCtx.font, cnt,
                             Rect(Vec2(L.testBtn.pos.x + L.testBtn.size.x + 10.0f * s,
                                       L.testBtn.pos.y),
                                  Vec2(120.0f * s, L.testBtn.size.y)),
                             Color(c.text.r, c.text.g, c.text.b,
                                   190.0f / 255.0f * alpha), 11.0f, 0);
    }

    wctl::drawBtn(dev, L.saveBtn, "确定", st.hoverSave || st.pressBtn == 2, alpha, 12.0f);
    wctl::drawBtnSecondary(dev, L.cancelBtn, "取消",
                           st.hoverCancel || st.pressBtn == 3, alpha, 12.0f);

    // 关闭键：调用系统统一函数（样式与其它窗口完全一致），画在页面坐标里 →
    // 顶点投影 + 片元页面坐标 SDF 一起作用，所以它跟随 3D 倾斜
    wbtn::drawCloseButton(dev, wbtn::closeBtnRect(win), st.hoverClose, alpha);

    // 方向键行（页面内部）
    Rect keys[5];
    padKeys(L, keys);
    for (int i = 0; i < 5; ++i) {
        bool on = (st.hoverPad == i) || (st.heldDir == i);
        if (i == 4) wctl::drawBtn(dev, keys[i], PAD_TEXT[i], on, alpha, 12.0f);
        else        wctl::drawBtnSecondary(dev, keys[i], PAD_TEXT[i], on, alpha, 12.0f);
    }

    // 读数：方向键行上方右对齐
    float yawDeg = st.viewYaw * 57.2958f;
    float pitDeg = st.viewPitch * 57.2958f;
    char read[64];
    std::snprintf(read, sizeof(read), "偏航 %+.1f° / 俯仰 %+.1f°", yawDeg, pitDeg);
    wctl::drawTextScaled(dev, g_uiCtx.font, read,
                         Rect(Vec2(L.pad.pos.x, L.pad.pos.y - 14.0f * s),
                              Vec2(L.pad.size.x, 14.0f * s)),
                         Color(c.accent.r, c.accent.g, c.accent.b,
                               230.0f / 255.0f * alpha), kLabelPx, 2);
}

// 拖拽抓取余量（逻辑像素）
static Rect growRect(const Rect& r, float pad) {
    return Rect(Vec2(r.pos.x, r.pos.y - pad),
                Vec2(r.size.x, r.size.y + pad * 2.0f));
}

// ============================================================
// 动画推进（方向键 + 弹簧）
// ============================================================
static void advance(State& st) {
    auto now = std::chrono::steady_clock::now();
    uint64_t ms = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                      now.time_since_epoch()).count();
    float dt = 0.f;
    if (st.clockInit && ms > st.lastMs) dt = (float)(ms - st.lastMs) * 0.001f;
    st.lastMs = ms;
    st.clockInit = true;
    dt = std::min(dt, kDtClamp);

    if (st.heldDir >= 0) {
        float add = kHoldSpeed * dt;
        if (st.heldDir == 0) st.pitch += add;
        else if (st.heldDir == 1) st.pitch -= add;
        else if (st.heldDir == 2) st.yaw -= add;
        else if (st.heldDir == 3) st.yaw += add;
    }
    st.pitch = std::max(-kMaxPitch, std::min(kMaxPitch, st.pitch));
    st.yaw = std::max(-kMaxYaw, std::min(kMaxYaw, st.yaw));

    float k = (st.dragMode == 1) ? kSpringKDrag : kSpringK;
    float d = (st.dragMode == 1) ? kSpringDDrag : kSpringD;
    st.velYaw += ((st.yaw - st.viewYaw) * k - st.velYaw * d) * dt;
    st.viewYaw += st.velYaw * dt;
    st.velPitch += ((st.pitch - st.viewPitch) * k - st.velPitch * d) * dt;
    st.viewPitch += st.velPitch * dt;

    st.flash = std::max(0.f, st.flash - dt * 4.0f);
}

// ============================================================
// 生命周期
// ============================================================
void renderTiltPage(RenderDevice* dev, WindowInstance& win, float alpha) {
    State& st = win.getState<State>();
    if (!st.clockInit) {                       // 首帧定值，避免读到未初始化角度
        st.pitch = st.viewPitch = kInitialPitch;
        st.yaw = st.viewYaw = kInitialYaw;
        st.velPitch = st.velYaw = 0.f;
        st.heldDir = -1;
        st.dragMode = 0;
    }
    advance(st);

    PageLayout L = pageLayout(win);
    Proj P = makeProj(st.viewPitch, st.viewYaw, L.page, windowRect(win));

    // 整页（含方向键）在投影作用域内绘制：顶点投影 + 片元页面坐标 SDF
    dev->setVertexProjector(&projectVerts, &P);
    dev->setPageTransform(true, P.inv);
    drawPage(dev, win, L, st, alpha);
    dev->setPageTransform(false, nullptr);
    dev->setVertexProjector(nullptr, nullptr);
}

bool clickTiltPage(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    if (!windowRect(win).contains(m)) return false;   // 窗口外/合成事件不参与命中
    PageLayout L = pageLayout(win);
    Proj P = makeProj(st.viewPitch, st.viewYaw, L.page, windowRect(win));

    // 屏幕 → 页面：整页都是页面坐标，先逆变换再判矩形
    Vec2 p;
    if (!P.unmap(m, p)) return true;

    // 1) 方向键（页面内部按钮）
    Rect keys[5];
    padKeys(L, keys);
    for (int i = 0; i < 5; ++i) {
        if (!growRect(keys[i], 2.0f * g_uiCtx.scale).contains(p)) continue;
        if (i == 4) {
            st.pitch = st.yaw = 0.f;
            st.viewPitch = st.viewYaw = 0.f;
            st.velPitch = st.velYaw = 0.f;
            st.heldDir = -1;
        } else {
            st.heldDir = i;
        }
        return true;
    }

    if (!L.page.contains(p)) return false;

    // 2) 页面内控件
    for (int i = 0; i < ITEM_COUNT; i++)
        if (L.items[i].contains(p)) { win.tabSel = i; return true; }

    if (L.testBtn.contains(p)) { st.pressBtn = 1; st.flash = 1.0f; return true; }
    if (wbtn::closeBtnRect(win).contains(p)) { g_layerStack.closeWindow(win.id); return true; }
    if (L.saveBtn.contains(p)) { st.pressBtn = 2; return true; }
    if (L.cancelBtn.contains(p)) { st.pressBtn = 3; return true; }

    // 滑条：按下即进入拖拽（真实改值；命中带抓取余量）
    float grab = 10.0f * g_uiCtx.scale;
    if (win.tabSel == 1 && growRect(L.brightTrack, grab).contains(p)) {
        st.dragMode = 2;
        st.brightness = wctl::sliderValueAt(L.brightTrack, p.x);
        return true;
    }
    if (win.tabSel == 2 && growRect(L.volTrack, grab).contains(p)) {
        st.dragMode = 3;
        st.volume = wctl::sliderValueAt(L.volTrack, p.x);
        return true;
    }

    // 空白处：不倾倒（倾倒只由方向键控制，避免任何误触/合成事件把页面推歪）
    return true;
}

void hoverTiltPage(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    PageLayout L = pageLayout(win);
    Proj P = makeProj(st.viewPitch, st.viewYaw, L.page, windowRect(win));

    st.hoverItem = -1;
    st.hoverSave = st.hoverCancel = st.hoverTest = false;
    st.hoverClose = false;
    st.hoverBright = st.hoverVol = false;
    st.hoverPad = -1;

    if (!windowRect(win).contains(m)) return;
    Vec2 p;
    if (!P.unmap(m, p)) return;

    Rect keys[5];
    padKeys(L, keys);
    for (int i = 0; i < 5; ++i)
        if (keys[i].contains(p)) { st.hoverPad = i; return; }

    if (!L.page.contains(p)) return;

    for (int i = 0; i < ITEM_COUNT; i++)
        if (L.items[i].contains(p)) { st.hoverItem = i; break; }
    st.hoverTest = L.testBtn.contains(p);
    st.hoverClose = wbtn::closeBtnRect(win).contains(p);
    st.hoverSave = L.saveBtn.contains(p);
    st.hoverCancel = L.cancelBtn.contains(p);
    if (win.tabSel == 1) st.hoverBright = growRect(L.brightTrack, 10.0f * g_uiCtx.scale).contains(p);
    if (win.tabSel == 2) st.hoverVol = growRect(L.volTrack, 10.0f * g_uiCtx.scale).contains(p);
}

void dragTiltPage(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    if (st.dragMode == 0) return;
    if (!windowRect(win).contains(m)) return;    // 光标跑出窗口不追

    PageLayout L = pageLayout(win);
    Proj P = makeProj(st.viewPitch, st.viewYaw, L.page, windowRect(win));
    Vec2 p;
    if (!P.unmap(m, p)) return;

    if (st.dragMode == 2) { st.brightness = wctl::sliderValueAt(L.brightTrack, p.x); return; }
    if (st.dragMode == 3) { st.volume = wctl::sliderValueAt(L.volTrack, p.x); return; }
}

void releaseTiltPage(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    PageLayout L = pageLayout(win);
    Proj P = makeProj(st.viewPitch, st.viewYaw, L.page, windowRect(win));
    Vec2 p;
    P.unmap(m, p);

    if (st.pressBtn == 1 && L.testBtn.contains(p)) st.clicks++;
    else if (st.pressBtn == 2 && L.saveBtn.contains(p)) g_layerStack.closeWindow(win.id);
    else if (st.pressBtn == 3 && L.cancelBtn.contains(p)) g_layerStack.closeWindow(win.id);

    st.pressBtn = 0;
    st.dragMode = 0;
    st.heldDir = -1;
}

} // namespace tiltpage
} // namespace ui



