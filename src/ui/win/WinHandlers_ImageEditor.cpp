// 图片编辑器悬浮窗（贴图编辑→编辑图片）
// 移植自 UI参考 renderImageEditor，画板可编辑绘制
// 功能：棋盘格背景+像素绘制+画笔画线+撤销重做+旋转翻转+色彩调整+确定取消
// 结构参考 renderGameSettings：layout 基于 win.x/win.y/win.w/win.h 自适应
#include "WinHandlers.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "WindowManager.h"
#include "../Element.h"
#include "../Theme.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>

namespace ui {

namespace imgEd {

// 画板固定分辨率（暂时 16×16 白色）
static constexpr int CANVAS_W = 16;
static constexpr int CANVAS_H = 16;

// ===== 纯函数操作 RGBA 缓冲区（移植自 UI参考 imgEd_* 函数）=====

static void drawPixel(std::vector<uint8_t>& rgba, int w, int h, int cx, int cy,
                      int brushSize, const Color& color) {
    int r = (int)(color.r * 255), g = (int)(color.g * 255), b = (int)(color.b * 255), a = (int)(color.a * 255);
    int half = brushSize / 2;
    for (int dy = -half; dy <= half; dy++) {
        for (int dx = -half; dx <= half; dx++) {
            int px = cx + dx, py = cy + dy;
            if (px < 0 || px >= w || py < 0 || py >= h) continue;
            int idx = (py * w + px) * 4;
            rgba[idx] = (uint8_t)r;
            rgba[idx + 1] = (uint8_t)g;
            rgba[idx + 2] = (uint8_t)b;
            rgba[idx + 3] = (uint8_t)a;
        }
    }
}

static void drawLine(std::vector<uint8_t>& rgba, int w, int h, int x0, int y0, int x1, int y1,
                     int brushSize, const Color& color) {
    int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    int x = x0, y = y0;
    while (true) {
        drawPixel(rgba, w, h, x, y, brushSize, color);
        if (x == x1 && y == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
}

static void rgbToHsl(float r, float g, float b, float& h, float& s, float& l) {
    float mx = std::max({r, g, b}), mn = std::min({r, g, b});
    l = (mx + mn) * 0.5f;
    if (mx == mn) { h = 0; s = 0; return; }
    float d = mx - mn;
    s = l > 0.5f ? d / (2.0f - mx - mn) : d / (mx + mn);
    if (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g) h = (b - r) / d + 2.0f;
    else h = (r - g) / d + 4.0f;
    h *= 0.16666667f;
}

static void hslToRgb(float h, float s, float l, float& r, float& g, float& b) {
    if (s == 0) { r = g = b = l; return; }
    auto hue2rgb = [](float p, float q, float t) -> float {
        if (t < 0) t += 1;
        if (t > 1) t -= 1;
        if (t < 0.16666667f) return p + (q - p) * 6 * t;
        if (t < 0.5f) return q;
        if (t < 0.66666667f) return p + (q - p) * (0.66666667f - t) * 6;
        return p;
    };
    float q = l < 0.5f ? l * (1 + s) : l + s - l * s;
    float p = 2 * l - q;
    r = hue2rgb(p, q, h + 0.33333333f);
    g = hue2rgb(p, q, h);
    b = hue2rgb(p, q, h - 0.33333333f);
}

static void rotate90(std::vector<uint8_t>& rgba, int& w, int& h) {
    std::vector<uint8_t> temp((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int nx = h - 1 - y, ny = x;
            memcpy(&temp[((size_t)ny * h + nx) * 4], &rgba[((size_t)y * w + x) * 4], 4);
        }
    }
    rgba.swap(temp);
    std::swap(w, h);
}

static void flipHorizontal(std::vector<uint8_t>& rgba, int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w / 2; x++) {
            for (int c = 0; c < 4; c++) std::swap(rgba[((size_t)y * w + x) * 4 + c], rgba[((size_t)y * w + (w - 1 - x)) * 4 + c]);
        }
    }
}

static void flipVertical(std::vector<uint8_t>& rgba, int w, int h) {
    for (int y = 0; y < h / 2; y++) {
        for (int x = 0; x < w; x++) {
            for (int c = 0; c < 4; c++) std::swap(rgba[((size_t)y * w + x) * 4 + c], rgba[((size_t)(h - 1 - y) * w + x) * 4 + c]);
        }
    }
}

static void applyColorAdjust(std::vector<uint8_t>& rgba, int brightness, int saturation,
                             int contrast, int hue) {
    float bri = brightness / 50.0f;
    float con = contrast / 50.0f;
    float sat = saturation / 50.0f;
    float hueShift = hue / 360.0f;
    bool hasEffects = (bri != 1.0f || con != 1.0f || sat != 1.0f || hueShift != 0.0f);
    if (!hasEffects) return;
    for (size_t i = 0; i < rgba.size(); i += 4) {
        float r = rgba[i] / 255.0f, g = rgba[i + 1] / 255.0f, b = rgba[i + 2] / 255.0f, a = rgba[i + 3] / 255.0f;
        r = ((r - 0.5f) * con + 0.5f) * bri;
        g = ((g - 0.5f) * con + 0.5f) * bri;
        b = ((b - 0.5f) * con + 0.5f) * bri;
        if (sat != 1.0f || hueShift != 0.0f) {
            float hh, ss, ll;
            rgbToHsl(r, g, b, hh, ss, ll);
            ss *= sat;
            hh += hueShift;
            if (hh > 1) hh -= 1; if (hh < 0) hh += 1;
            hslToRgb(hh, ss, ll, r, g, b);
        }
        auto clamp01 = [](float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); };
        rgba[i] = (uint8_t)(clamp01(r) * 255);
        rgba[i + 1] = (uint8_t)(clamp01(g) * 255);
        rgba[i + 2] = (uint8_t)(clamp01(b) * 255);
        rgba[i + 3] = (uint8_t)(clamp01(a) * 255);
    }
}

// ===== 布局（参考 renderGameSettings：基于 win.x/win.y/win.w/win.h 自适应）=====

struct Layout {
    float pad;
    float cx, cy, cw, ch;        // 内容区
    float titleY, titleH;        // 标题区
    float bodyY, bodyH;          // 画板+控件区
    float bottomY, bottomH;      // 底部按钮区
    float boardX, boardY, boardSz;  // 画板
    float rightX, rightW;        // 右侧控件区
    float rowH, btnH, labelW;
    Rect boardRect;
    Rect sliders[5];             // 0=明亮度 1=饱和度 2=对比度 3=色相 4=画笔大小
    Rect brushColorBtn;
    Rect rotBtns[3];
    Rect flipBtns[2];
    Rect undoBtn, redoBtn;
    Rect okBtn, cancelBtn;
};

static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    L.pad = 16.0f * s;
    L.cx = win.x + L.pad;
    L.cw = win.w - L.pad * 2.0f;
    L.cy = win.y + L.pad;
    L.ch = win.h - L.pad * 2.0f;
    L.titleH = 24.0f * s;
    L.titleY = L.cy;
    L.bottomH = 48.0f * s;
    L.bottomY = L.cy + L.ch - L.bottomH;
    L.bodyY = L.titleY + L.titleH + 4.0f * s;
    L.bodyH = L.bottomY - L.bodyY - 8.0f * s;
    L.rowH = 22.0f * s;
    L.btnH = 26.0f * s;
    L.labelW = 56.0f * s;
    // 画板尺寸：取内容高的95%和宽的42%的较小值（右侧留58%放控件）
    L.boardSz = L.bodyH * 0.95f;
    if (L.boardSz > L.cw * 0.42f) L.boardSz = L.cw * 0.42f;
    if (L.boardSz < 80.0f * s) L.boardSz = 80.0f * s;
    L.boardX = L.cx;
    L.boardY = L.bodyY;
    L.boardRect = Rect(L.boardX, L.boardY, L.boardSz, L.boardSz);
    L.rightX = L.boardX + L.boardSz + L.pad;
    L.rightW = L.cx + L.cw - L.rightX;
    // ===== 右侧控件区所有 Rect（与 render 共用同一 layout，click/hover/drag 才能命中）=====
    float rx = L.rightX;
    float rw = L.rightW;
    float ry = L.bodyY;
    float rowGap = 3.0f * s;
    float sepGap = 5.0f * s;
    // 色彩调整
    ry += L.rowH;            // 标题
    ry += sepGap;            // 分隔线
    for (int i = 0; i < 4; i++) {
        L.sliders[i] = Rect(rx + L.labelW, ry, rw - L.labelW, L.rowH);
        ry += L.rowH + rowGap;
    }
    // 画笔
    ry += sepGap + L.rowH + sepGap;
    {
        float cs = 22.0f * s;
        L.brushColorBtn = Rect(rx, ry + (L.rowH - cs) * 0.5f, cs, cs);
        L.sliders[4] = Rect(rx + cs + 8.0f * s + 40.0f * s, ry,
                            rw - cs - 8.0f * s - 40.0f * s, L.rowH);
        ry += L.rowH + rowGap;
    }
    // 旋转
    ry += sepGap + L.rowH + sepGap;
    {
        float btnW = (rw - 8.0f * s) / 3.0f;
        for (int i = 0; i < 3; i++)
            L.rotBtns[i] = Rect(rx + i * (btnW + 4.0f * s), ry, btnW, L.btnH);
        ry += L.btnH + rowGap;
    }
    // 翻转
    ry += sepGap + L.rowH + sepGap;
    {
        float btnW = (rw - 4.0f * s) * 0.5f;
        L.flipBtns[0] = Rect(rx, ry, btnW, L.btnH);
        L.flipBtns[1] = Rect(rx + btnW + 4.0f * s, ry, btnW, L.btnH);
        ry += L.btnH + rowGap;
    }
    // 操作
    ry += sepGap + L.rowH + sepGap;
    {
        float btnW = (rw - 4.0f * s) * 0.5f;
        L.undoBtn = Rect(rx, ry, btnW, L.btnH);
        L.redoBtn = Rect(rx + btnW + 4.0f * s, ry, btnW, L.btnH);
    }
    // 底部按钮（居中）
    float okW = 90.0f * s;
    float btnGap = 16.0f * s;
    float btnX = L.cx + (L.cw - okW * 2.0f - btnGap) * 0.5f;
    float btnYy = L.bottomY + (L.bottomH - L.btnH) * 0.5f;
    L.okBtn = Rect(btnX, btnYy, okW, L.btnH);
    L.cancelBtn = Rect(btnX + okW + btnGap, btnYy, okW, L.btnH);
    return L;
}

struct State {
    int canvasW = CANVAS_W;
    int canvasH = CANVAS_H;
    std::vector<uint8_t> workingCopy;
    std::vector<std::vector<uint8_t>> undoStack;
    std::vector<std::vector<uint8_t>> redoStack;
    bool isDrawing = false;
    int lastX = 0, lastY = 0;
    int brightness = 50;
    int saturation = 50;
    int contrast = 50;
    int hue = 0;
    Color brushColor{0.0f, 0.0f, 0.0f, 1.0f};
    int brushSize = 2;
    int hoverSlider = -1;
    int dragSlider = -1;
    int hoverBtn = -1;           // 0-2=旋转 3-4=翻转 5=撤销 6=重做 7=确定 8=取消
    bool hoverBrushColor = false;
    State() { workingCopy.assign((size_t)CANVAS_W * CANVAS_H * 4, 255); }
};

} // namespace imgEd

// ============================================================
// 渲染
// ============================================================
void renderImageEditor(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    imgEd::State& st = win.getState<imgEd::State>();
    imgEd::Layout L = imgEd::layout(win);
    float s = g_uiCtx.scale;
    float a = alpha;

    // 标题"图片编辑" + 分隔线
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"图片编辑",
        Rect(L.cx, L.titleY, L.cw, L.titleH),
        Color(0.0f, 0.51f, 0.63f, a), 16.0f, 0);
    drawRect(dev, Rect(L.cx, L.titleY + L.titleH, L.cw, 1.0f * s),
             Color(0.86f, 0.88f, 0.90f, a));

    // ===== 左侧画板 =====
    {
        float pixSz = L.boardSz / st.canvasW;
        for (int cy = 0; cy < st.canvasH; cy++) {
            for (int cx = 0; cx < st.canvasW; cx++) {
                int idx = (cy * st.canvasW + cx) * 4;
                uint8_t cr = st.workingCopy[idx];
                uint8_t cg = st.workingCopy[idx + 1];
                uint8_t cb = st.workingCopy[idx + 2];
                uint8_t ca = st.workingCopy[idx + 3];
                float px = L.boardX + cx * pixSz;
                float py = L.boardY + cy * pixSz;
                if (ca == 0) {
                    bool even = (cx + cy) % 2 == 0;
                    Color cc = even ? Color(0.96f, 0.96f, 0.96f, a) : Color(0.82f, 0.82f, 0.82f, a);
                    drawRect(dev, Rect(px, py, pixSz + 0.5f, pixSz + 0.5f), cc);
                } else {
                    drawRect(dev, Rect(px, py, pixSz + 0.5f, pixSz + 0.5f),
                             Color(cr / 255.0f, cg / 255.0f, cb / 255.0f, a));
                }
            }
        }
        drawRoundedBorder(dev, L.boardRect, Color(0.0f, 0.39f, 0.51f, a), 2.0f * s, 4.0f * s);
        char sizeBuf[32];
        snprintf(sizeBuf, sizeof(sizeBuf), u8"尺寸: %d×%d", st.canvasW, st.canvasH);
        wctl::drawTextScaled(dev, g_uiCtx.font, sizeBuf,
            Rect(L.boardX, L.boardY + L.boardSz + 4.0f * s, L.boardSz, L.rowH),
            Color(0.0f, 0.55f, 0.70f, a), 13.0f, 0);
    }

    // ===== 右侧控件区 =====
    float rx = L.rightX;
    float rw = L.rightW;
    float ry = L.bodyY;
    float rowGap = 3.0f * s;
    float sepGap = 5.0f * s;

    // 色彩调整
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"色彩调整",
        Rect(rx, ry, rw, L.rowH), Color(0.0f, 0.55f, 0.70f, a), 13.0f, 0);
    ry += L.rowH;
    drawRect(dev, Rect(rx, ry, rw, 1.0f * s), Color(0.86f, 0.88f, 0.90f, a));
    ry += sepGap;
    {
        const char* labels[] = {u8"明亮度", u8"饱和度", u8"对比度", u8"色相"};
        int* vals[] = {&st.brightness, &st.saturation, &st.contrast, &st.hue};
        int maxVal[] = {100, 100, 100, 360};
        for (int i = 0; i < 4; i++) {
            wctl::drawTextScaled(dev, g_uiCtx.font, labels[i],
                Rect(rx, ry, L.labelW, L.rowH), c.text, 12.0f, 0);
            L.sliders[i] = Rect(rx + L.labelW, ry, rw - L.labelW, L.rowH);
            char vb[16];
            if (i == 3) snprintf(vb, sizeof(vb), "%d°", *vals[i]);
            else snprintf(vb, sizeof(vb), "%d%%", *vals[i]);
            wctl::drawSliderValue(dev, L.sliders[i], (float)*vals[i] / maxVal[i], vb,
                                  st.hoverSlider == i, a);
            ry += L.rowH + rowGap;
        }
    }

    // 画笔
    ry += sepGap;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"画笔",
        Rect(rx, ry, rw, L.rowH), Color(0.0f, 0.55f, 0.70f, a), 13.0f, 0);
    ry += L.rowH;
    drawRect(dev, Rect(rx, ry, rw, 1.0f * s), Color(0.86f, 0.88f, 0.90f, a));
    ry += sepGap;
    {
        float cs = 22.0f * s;
        L.brushColorBtn = Rect(rx, ry + (L.rowH - cs) * 0.5f, cs, cs);
        drawRoundedRect(dev, L.brushColorBtn,
                        Color(st.brushColor.r, st.brushColor.g, st.brushColor.b, a), 4.0f * s);
        drawRoundedBorder(dev, L.brushColorBtn,
                          Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, a), 1.0f * s, 4.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"大小",
            Rect(rx + cs + 8.0f * s, ry, 36.0f * s, L.rowH), c.text, 12.0f, 0);
        L.sliders[4] = Rect(rx + cs + 8.0f * s + 40.0f * s, ry,
                            rw - cs - 8.0f * s - 40.0f * s, L.rowH);
        char vb[16];
        snprintf(vb, sizeof(vb), "%d", st.brushSize);
        wctl::drawSliderValue(dev, L.sliders[4], (float)st.brushSize / 40.0f, vb,
                              st.hoverSlider == 4, a);
        ry += L.rowH + rowGap;
    }

    // 旋转
    ry += sepGap;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"旋转",
        Rect(rx, ry, rw, L.rowH), Color(0.0f, 0.55f, 0.70f, a), 13.0f, 0);
    ry += L.rowH;
    drawRect(dev, Rect(rx, ry, rw, 1.0f * s), Color(0.86f, 0.88f, 0.90f, a));
    ry += sepGap;
    {
        float btnW = (rw - 8.0f * s) / 3.0f;
        const char* labels[] = {u8"90°", u8"180°", u8"270°"};
        for (int i = 0; i < 3; i++) {
            L.rotBtns[i] = Rect(rx + i * (btnW + 4.0f * s), ry, btnW, L.btnH);
            wctl::drawBtn(dev, L.rotBtns[i], labels[i], st.hoverBtn == i, a, 12.0f);
        }
        ry += L.btnH + rowGap;
    }

    // 翻转
    ry += sepGap;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"翻转",
        Rect(rx, ry, rw, L.rowH), Color(0.0f, 0.55f, 0.70f, a), 13.0f, 0);
    ry += L.rowH;
    drawRect(dev, Rect(rx, ry, rw, 1.0f * s), Color(0.86f, 0.88f, 0.90f, a));
    ry += sepGap;
    {
        float btnW = (rw - 4.0f * s) * 0.5f;
        L.flipBtns[0] = Rect(rx, ry, btnW, L.btnH);
        L.flipBtns[1] = Rect(rx + btnW + 4.0f * s, ry, btnW, L.btnH);
        wctl::drawBtn(dev, L.flipBtns[0], u8"水平翻转", st.hoverBtn == 3, a, 12.0f);
        wctl::drawBtn(dev, L.flipBtns[1], u8"垂直翻转", st.hoverBtn == 4, a, 12.0f);
        ry += L.btnH + rowGap;
    }

    // 操作
    ry += sepGap;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"操作",
        Rect(rx, ry, rw, L.rowH), Color(0.0f, 0.55f, 0.70f, a), 13.0f, 0);
    ry += L.rowH;
    drawRect(dev, Rect(rx, ry, rw, 1.0f * s), Color(0.86f, 0.88f, 0.90f, a));
    ry += sepGap;
    {
        float btnW = (rw - 4.0f * s) * 0.5f;
        L.undoBtn = Rect(rx, ry, btnW, L.btnH);
        L.redoBtn = Rect(rx + btnW + 4.0f * s, ry, btnW, L.btnH);
        wctl::drawBtnSecondary(dev, L.undoBtn, u8"撤销", st.hoverBtn == 5, a, 12.0f);
        wctl::drawBtnSecondary(dev, L.redoBtn, u8"重做", st.hoverBtn == 6, a, 12.0f);
    }

    // 底部确定/取消按钮
    wctl::drawBtn(dev, L.okBtn, u8"确定", st.hoverBtn == 7, a, 13.0f);
    wctl::drawBtnSecondary(dev, L.cancelBtn, u8"取消", st.hoverBtn == 8, a, 13.0f);
}

// ============================================================
// 交互
// ============================================================
bool clickImageEditor(WindowInstance& win, const Vec2& m) {
    imgEd::State& st = win.getState<imgEd::State>();
    imgEd::Layout L = imgEd::layout(win);

    // 滑块拖拽开始
    for (int i = 0; i < 5; i++) {
        if (L.sliders[i].contains(m)) { st.dragSlider = i; return true; }
    }
    // 画笔颜色色块 → 打开调色板
    if (L.brushColorBtn.contains(m)) {
        BindColorPickerCustom(&st.brushColor);
        g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
        return true;
    }
    // 旋转按钮
    for (int i = 0; i < 3; i++) {
        if (L.rotBtns[i].contains(m)) {
            st.redoStack.clear();
            st.undoStack.push_back(st.workingCopy);
            if (st.undoStack.size() > 30) st.undoStack.erase(st.undoStack.begin());
            for (int j = 0; j <= i; j++)
                imgEd::rotate90(st.workingCopy, st.canvasW, st.canvasH);
            return true;
        }
    }
    // 翻转按钮
    if (L.flipBtns[0].contains(m)) {
        st.redoStack.clear();
        st.undoStack.push_back(st.workingCopy);
        if (st.undoStack.size() > 30) st.undoStack.erase(st.undoStack.begin());
        imgEd::flipHorizontal(st.workingCopy, st.canvasW, st.canvasH);
        return true;
    }
    if (L.flipBtns[1].contains(m)) {
        st.redoStack.clear();
        st.undoStack.push_back(st.workingCopy);
        if (st.undoStack.size() > 30) st.undoStack.erase(st.undoStack.begin());
        imgEd::flipVertical(st.workingCopy, st.canvasW, st.canvasH);
        return true;
    }
    // 撤销
    if (L.undoBtn.contains(m)) {
        if (!st.undoStack.empty()) {
            st.redoStack.push_back(std::move(st.workingCopy));
            st.workingCopy = std::move(st.undoStack.back());
            st.undoStack.pop_back();
        }
        return true;
    }
    // 重做
    if (L.redoBtn.contains(m)) {
        if (!st.redoStack.empty()) {
            st.undoStack.push_back(std::move(st.workingCopy));
            st.workingCopy = std::move(st.redoStack.back());
            st.redoStack.pop_back();
        }
        return true;
    }
    // 确定按钮
    if (L.okBtn.contains(m)) { g_layerStack.closeWindow(win.id); return true; }
    // 取消按钮
    if (L.cancelBtn.contains(m)) { g_layerStack.closeWindow(win.id); return true; }
    // 画板点击 → 开始绘制
    if (L.boardRect.contains(m)) {
        float relX = (m.x - L.boardX) / L.boardSz;
        float relY = (m.y - L.boardY) / L.boardSz;
        int bpx = (int)(relX * st.canvasW);
        int bpy = (int)(relY * st.canvasH);
        if (bpx < 0) bpx = 0; if (bpx >= st.canvasW) bpx = st.canvasW - 1;
        if (bpy < 0) bpy = 0; if (bpy >= st.canvasH) bpy = st.canvasH - 1;
        st.isDrawing = true;
        st.redoStack.clear();
        st.undoStack.push_back(st.workingCopy);
        if (st.undoStack.size() > 30) st.undoStack.erase(st.undoStack.begin());
        imgEd::drawPixel(st.workingCopy, st.canvasW, st.canvasH, bpx, bpy, st.brushSize, st.brushColor);
        st.lastX = bpx;
        st.lastY = bpy;
        return true;
    }
    return false;
}

void hoverImageEditor(WindowInstance& win, const Vec2& m) {
    imgEd::State& st = win.getState<imgEd::State>();
    imgEd::Layout L = imgEd::layout(win);
    st.hoverSlider = -1;
    for (int i = 0; i < 5; i++)
        if (L.sliders[i].contains(m)) { st.hoverSlider = i; break; }
    st.hoverBrushColor = L.brushColorBtn.contains(m);
    st.hoverBtn = -1;
    for (int i = 0; i < 3; i++)
        if (L.rotBtns[i].contains(m)) { st.hoverBtn = i; return; }
    for (int i = 0; i < 2; i++)
        if (L.flipBtns[i].contains(m)) { st.hoverBtn = 3 + i; return; }
    if (L.undoBtn.contains(m)) st.hoverBtn = 5;
    else if (L.redoBtn.contains(m)) st.hoverBtn = 6;
    else if (L.okBtn.contains(m)) st.hoverBtn = 7;
    else if (L.cancelBtn.contains(m)) st.hoverBtn = 8;
}

void dragImageEditor(WindowInstance& win, const Vec2& m) {
    imgEd::State& st = win.getState<imgEd::State>();
    imgEd::Layout L = imgEd::layout(win);
    // 滑块拖拽
    if (st.dragSlider >= 0) {
        float t = wctl::sliderValueAt(L.sliders[st.dragSlider], m.x);
        int maxVal[] = {100, 100, 100, 360, 40};
        int val = (int)(t * maxVal[st.dragSlider]);
        if (st.dragSlider == 0) st.brightness = val;
        else if (st.dragSlider == 1) st.saturation = val;
        else if (st.dragSlider == 2) st.contrast = val;
        else if (st.dragSlider == 3) st.hue = val;
        else if (st.dragSlider == 4) st.brushSize = val < 1 ? 1 : val;
        return;
    }
    // 画板绘制（Bresenham 画线）
    if (st.isDrawing && L.boardRect.contains(m)) {
        float relX = (m.x - L.boardX) / L.boardSz;
        float relY = (m.y - L.boardY) / L.boardSz;
        int bpx = (int)(relX * st.canvasW);
        int bpy = (int)(relY * st.canvasH);
        if (bpx < 0) bpx = 0; if (bpx >= st.canvasW) bpx = st.canvasW - 1;
        if (bpy < 0) bpy = 0; if (bpy >= st.canvasH) bpy = st.canvasH - 1;
        imgEd::drawLine(st.workingCopy, st.canvasW, st.canvasH,
                        st.lastX, st.lastY, bpx, bpy, st.brushSize, st.brushColor);
        st.lastX = bpx;
        st.lastY = bpy;
    }
}

void releaseImageEditor(WindowInstance& win, const Vec2& m) {
    imgEd::State& st = win.getState<imgEd::State>();
    st.dragSlider = -1;
    st.isDrawing = false;
}

} // namespace ui