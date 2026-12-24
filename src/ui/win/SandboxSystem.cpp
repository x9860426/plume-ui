// AI生成
// 沙盘系统内核（重写 2026-11-30）：世界几何与视图变换的唯一实现。
//
// 口径：世界 (0,0) = 显示区中心；x 右正 / 左负；y 下正 / 上负。
// 有限世界 = [-W/2,W/2]×[-H/2,H/2]；worldW/H = 0 表示该轴无限。
#include "SandboxSystem.h"
#include "UiContext.h"
#include "WinControls.h"
#include "../Element.h"
#include "../Theme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace {

float worldScale(float zoom) { return zoom * g_uiCtx.scale; }

// 世界矩形：以 (0,0) 为中心对称铺开，唯一公式。
Rect worldRect(const SandboxState& st) {
    return Rect(Vec2(-st.worldW * 0.5f, -st.worldH * 0.5f), Vec2(st.worldW, st.worldH));
}

// 相对灰边：有限轴的边界外允许露出的最大比例（与 RegionSystem 口径不同，沙盘自有一套）
float edgePad(float worldSize) {
    return worldSize > 0.0f ? worldSize * wctl::kSandboxGrayMaxFrac : 0.0f;
}

Rect visualFrame(const SandboxState& st) {
    const Rect wr = worldRect(st);
    const float px = edgePad(st.worldW), py = edgePad(st.worldH);
    return Rect(Vec2(wr.pos.x - px, wr.pos.y - py),
                Vec2(wr.size.x + px * 2.0f, wr.size.y + py * 2.0f));
}

// 把世界原点 (0,0) 放到视口中心。
void centerWorld(SandboxState& st) {
    const float ws = worldScale(st.zoom);
    st.pan = Vec2(st.viewRect.pos.x + st.viewRect.size.x * 0.5f,
                  st.viewRect.pos.y + st.viewRect.size.y * 0.5f);
    (void)ws;
}

// 世界原点 (0,0) 钉在视口中心后再按 pan 偏移：pan 永远表示 (0,0) 的屏幕落点。
// 有限轴把世界边与视口的关系钳住：边缘灰最多铺到相对 50%，不允许把世界整个拖出视口。
void clampPan(SandboxState& st) {
    if (st.panFree) return;                 // 自由平移（沙盘内嵌编辑画布）：拖到哪算哪，不夹回世界边
    const float ws = worldScale(st.zoom);
    auto axis = [&](float& pan, float worldSize, float view0, float viewSize) {
        if (worldSize <= 0.0f) return;
        // 整个世界缩完比视口还小：**只允许居中**，不许贴到一侧。
        // 以前这里让 pan 在 [贴左, 贴右] 之间随便停 —— 滚轮缩小/换分辨率后白底就被夹到一边，
        // 而元素仍按 (0,0) 解算 → 白底和 UI 错位、元素跑到白底外面（用户 2026-12-06：720p 超出）。
        if (worldSize * ws <= viewSize - 0.5f) {
            pan = view0 + viewSize * 0.5f;
            return;
        }
        const float half = worldSize * 0.5f;
        const float pad = edgePad(worldSize) * ws;
        const float leftAtCap = view0 + pad + half * ws;      // 世界左边到达 pad 处
        const float rightAtCap = view0 + viewSize - pad - half * ws;
        const float lo = std::min(leftAtCap, rightAtCap);
        const float hi = std::max(leftAtCap, rightAtCap);
        pan = std::max(lo, std::min(hi, pan));
    };
    axis(st.pan.x, st.worldW, st.viewRect.pos.x, st.viewRect.size.x);
    axis(st.pan.y, st.worldH, st.viewRect.pos.y, st.viewRect.size.y);
}

} // namespace

SandboxState* SandboxSystem::findOrCreate(WindowInstance& win, const char* id) {
    for (auto& sb : items_)
        if (sb.winId == win.id && sb.id == (id ? id : "")) return &sb;
    SandboxState sb;
    sb.winId = win.id;
    sb.id = id ? id : "";
    items_.push_back(sb);
    return &items_.back();
}

void SandboxSystem::drawGrid(RenderDevice* dev, const SandboxState& st, float alpha) {
    ThemeColors& c = currentColors();
    float grid = 50.0f * worldScale(st.zoom);
    while (grid < 20.0f) grid *= 2.0f;
    while (grid > 100.0f) grid *= 0.5f;

    auto lum = [](const Color& col) {
        return 0.299f * col.r + 0.587f * col.g + 0.114f * col.b;
    };
    const float bgL = lum(c.bg1);
    const Color* cands[3] = { &c.inputBorder, &c.text, &c.accent };
    const Color* pick = cands[0];
    float bestDiff = -1.0f;
    for (const Color* cand : cands) {
        const float d = std::fabs(lum(*cand) - bgL);
        if (d >= 40.0f) { pick = cand; break; }
        if (d > bestDiff) { bestDiff = d; pick = cand; }
    }
    const float lineA = bgL > 127.5f ? 75.0f : 60.0f;
    const Color gc(pick->r, pick->g, pick->b, lineA / 255.0f * alpha);

    const Rect vr = st.viewRect;
    const Rect wr = worldRect(st);
    const float ws = worldScale(st.zoom);
    float x0 = vr.pos.x, x1 = vr.pos.x + vr.size.x;
    float y0 = vr.pos.y, y1 = vr.pos.y + vr.size.y;
    if (st.worldW > 0.0f) {
        x0 = std::max(x0, st.pan.x + wr.pos.x * ws);
        x1 = std::min(x1, st.pan.x + (wr.pos.x + wr.size.x) * ws);
    }
    if (st.worldH > 0.0f) {
        y0 = std::max(y0, st.pan.y + wr.pos.y * ws);
        y1 = std::min(y1, st.pan.y + (wr.pos.y + wr.size.y) * ws);
    }
    if (x0 >= x1 || y0 >= y1) return;

    // 网格线永远对齐世界坐标 0：pan 就是 (0,0) 的屏幕位置，从 pan 向两侧整数步推进。
    float startX = st.pan.x - std::floor((st.pan.x - x0) / grid) * grid;
    for (float x = startX; x <= x1; x += grid)
        drawLine(dev, x, y0, x, y1, 1.0f, gc);
    float startY = st.pan.y - std::floor((st.pan.y - y0) / grid) * grid;
    for (float y = startY; y <= y1; y += grid)
        drawLine(dev, x0, y, x1, y, 1.0f, gc);
}

void SandboxSystem::drawWorldEdge(RenderDevice* dev, const SandboxState& st, float alpha) {
    const bool finW = st.worldW > 0.0f, finH = st.worldH > 0.0f;
    if (!finW && !finH) return;
    ThemeColors& c = currentColors();
    const Rect vr = st.viewRect;
    const Rect wr = worldRect(st);
    const float ws = worldScale(st.zoom);
    const float vx0 = vr.pos.x, vx1 = vr.pos.x + vr.size.x;
    const float vy0 = vr.pos.y, vy1 = vr.pos.y + vr.size.y;
    const float wx0 = finW ? st.pan.x + wr.pos.x * ws : vx0;
    const float wx1 = finW ? st.pan.x + (wr.pos.x + wr.size.x) * ws : vx1;
    const float wy0 = finH ? st.pan.y + wr.pos.y * ws : vy0;
    const float wy1 = finH ? st.pan.y + (wr.pos.y + wr.size.y) * ws : vy1;
    const float ix0 = std::max(wx0, vx0), ix1 = std::min(wx1, vx1);
    const float iy0 = std::max(wy0, vy0), iy1 = std::min(wy1, vy1);
    const bool solidEdge = st.worldFill.a > 0.0f;

    if (solidEdge) {
        const float g = wctl::kSandboxEdgeGray;
        drawRect(dev, vr, Color(g, g, g, alpha));       // 系统边缘灰，业务不再铺第二层
    } else {
        const float bgLum = 0.299f * c.bg1.r + 0.587f * c.bg1.g + 0.114f * c.bg1.b;
        const bool light = bgLum > 127.5f;
        const Color dim = light ? Color(0, 0, 0, 22.0f / 255.0f * alpha)
                                : Color(0, 0, 0, 50.0f / 255.0f * alpha);
        if (finH && iy0 > vy0)
            drawRect(dev, Rect(Vec2(vx0, vy0), Vec2(vr.size.x, iy0 - vy0)), dim);
        if (finH && iy1 < vy1)
            drawRect(dev, Rect(Vec2(vx0, iy1), Vec2(vr.size.x, vy1 - iy1)), dim);
        if (finW && ix0 > vx0)
            drawRect(dev, Rect(Vec2(vx0, iy0), Vec2(ix0 - vx0, iy1 - iy0)), dim);
        if (finW && ix1 < vx1)
            drawRect(dev, Rect(Vec2(ix1, iy0), Vec2(vx1 - ix1, iy1 - iy0)), dim);
    }
}

// 第二层：沙盘本体（白）+ 显示区（浅灰）+ 世界边界红线。对比色口径（用户 2026-11-30）：
//   灰色 = 沙盘外（视口底 / 越界压暗） ｜ 白色 = 沙盘大小（世界矩形） ｜ 浅灰 = 中间的手机显示区域。
void SandboxSystem::drawWorldFill(RenderDevice* dev, const SandboxState& st, float alpha) {
    const bool finW = st.worldW > 0.0f, finH = st.worldH > 0.0f;
    const bool hasBoard = (st.board.size.x > 1.0f && st.board.size.y > 1.0f);
    if (!finW && !finH && !hasBoard) return;
    ThemeColors& c = currentColors();
    const Rect vr = st.viewRect;
    const Rect wr  = worldRect(st);                 // 世界矩形 = 沙盘大小（白）
    const Rect brd = hasBoard ? st.board : wr;      // 显示区 = 手机屏（浅灰）
    const float ws = worldScale(st.zoom);
    const float vx0 = vr.pos.x, vx1 = vr.pos.x + vr.size.x;
    const float vy0 = vr.pos.y, vy1 = vr.pos.y + vr.size.y;
    // 白：世界矩形（有限轴裁到世界边，无限轴铺到视口）
    const float wxc0 = finW ? st.pan.x + wr.pos.x * ws : vx0;
    const float wxc1 = finW ? st.pan.x + (wr.pos.x + wr.size.x) * ws : vx1;
    const float wyc0 = finH ? st.pan.y + wr.pos.y * ws : vy0;
    const float wyc1 = finH ? st.pan.y + (wr.pos.y + wr.size.y) * ws : vy1;
    const float ix0 = std::max(wxc0, vx0), ix1 = std::min(wxc1, vx1);
    const float iy0 = std::max(wyc0, vy0), iy1 = std::min(wyc1, vy1);
    const Color white(1.0f, 1.0f, 1.0f, 1.0f * alpha);
    if (ix0 < ix1 && iy0 < iy1)
        drawRect(dev, Rect(Vec2(ix0, iy0), Vec2(ix1 - ix0, iy1 - iy0)), white);

    // 浅灰：显示区域（手机屏），压在白底之上
    const float dxx0 = std::max(st.pan.x + brd.pos.x * ws, vx0);
    const float dxx1 = std::min(st.pan.x + (brd.pos.x + brd.size.x) * ws, vx1);
    const float dyy0 = std::max(st.pan.y + brd.pos.y * ws, vy0);
    const float dyy1 = std::min(st.pan.y + (brd.pos.y + brd.size.y) * ws, vy1);
    if (hasBoard && dxx0 < dxx1 && dyy0 < dyy1) {
        drawRect(dev, Rect(Vec2(dxx0, dyy0), Vec2(dxx1 - dxx0, dyy1 - dyy0)),
                 st.worldFill.a > 0.0f ? Color(0.90f, 0.90f, 0.90f, 1.0f * alpha)
                                       : Color(1.0f, 1.0f, 1.0f, 0.06f * alpha));
    }
    (void)c;

    // 世界边界：红线为核心，内外两侧黑线包裹。只在世界该轴有限时才存在（显示区白底没有边界线）。
    const float lw = std::max(1.0f, g_uiCtx.borderWidth());
    const Color black(0.02f, 0.02f, 0.02f, 0.92f * alpha);
    const Color red(0.92f, 0.10f, 0.10f, 0.98f * alpha);
    const float bx0 = st.pan.x + wr.pos.x * ws;
    const float bx1 = st.pan.x + (wr.pos.x + wr.size.x) * ws;
    const float by0 = st.pan.y + wr.pos.y * ws;
    const float by1 = st.pan.y + (wr.pos.y + wr.size.y) * ws;
    const float bix0 = std::max(bx0, vx0), bix1 = std::min(bx1, vx1);
    const float biy0 = std::max(by0, vy0), biy1 = std::min(by1, vy1);
    auto vline = [&](float x) {
        if (x < vx0 || x > vx1 || biy0 >= biy1) return;
        drawLine(dev, x, biy0, x, biy1, lw * 3.4f, black);
        drawLine(dev, x, biy0, x, biy1, lw * 1.35f, red);
    };
    auto hline = [&](float y) {
        if (y < vy0 || y > vy1 || bix0 >= bix1) return;
        drawLine(dev, bix0, y, bix1, y, lw * 3.4f, black);
        drawLine(dev, bix0, y, bix1, y, lw * 1.35f, red);
    };
    if (finW) { vline(bx0); vline(bx1); }
    if (finH) { hline(by0); hline(by1); }
}

// 最底层：坐标轴（-x 左 / x 右 / -y 上 / y 下）。白底压上来后，白区里的轴线自然被盖住，
// 只留世界外/边缘灰上的部分 —— 这就是用户要的「红线在最下面」。
void SandboxSystem::drawOriginAxes(RenderDevice* dev, const SandboxState& st, float alpha) {
    if (!st.showOrigin || !st.showAxes) return;
    const Vec2 p(st.pan.x, st.pan.y);
    const Rect& vr = st.viewRect;
    if (p.x < vr.pos.x - 24.0f || p.x > vr.pos.x + vr.size.x + 24.0f ||
        p.y < vr.pos.y - 24.0f || p.y > vr.pos.y + vr.size.y + 24.0f) return;
    const float s = g_uiCtx.scale;
    const Color red(0.92f, 0.10f, 0.10f, 1.0f * alpha);
    const Color axis(red.r, red.g, red.b, 0.55f * alpha);
    const float ax = 1.0f * s;
    drawLine(dev, vr.pos.x, p.y, vr.pos.x + vr.size.x, p.y, ax, axis);
    drawLine(dev, p.x, vr.pos.y, p.x, vr.pos.y + vr.size.y, ax, axis);
}

// 白底之上：0,0 十字 + 标签 + 四向 x/y 文案 —— 用户 2026-11-30 明确要求删除，不再绘制。


SandboxHandle SandboxSystem::begin(RenderDevice* dev, WindowInstance& win,
                                  const SandboxRequest& req) {
    SandboxHandle h;
    if (!dev || req.viewRect.size.x <= 0.0f || req.viewRect.size.y <= 0.0f) return h;
    SandboxState* st = findOrCreate(win, req.id);
    st->frameStamp = frame_;
    st->active = true;
    st->viewRect = req.viewRect;
    st->minZoom = std::max(1e-4f, req.minZoom);
    st->maxZoom = std::max(st->minZoom, req.maxZoom);
    st->panEnabled = req.panEnabled;
    st->zoomEnabled = req.zoomEnabled;
    st->showGrid = req.showGrid;
    st->showWorldBounds = req.showWorldBounds;
    st->wheelZooms = req.wheelZooms;
    st->worldFill = req.worldFill;
    st->worldW = std::max(0.0f, req.worldW);
    st->worldH = std::max(0.0f, req.worldH);
    st->showOrigin = req.showOrigin;
    st->showAxes = req.showAxes;
    st->zoomAtCenter = req.zoomAtCenter;
    st->board = req.board;
    st->panFree = req.panFree;
    if (req.wheelZoomStep > 0.0f) st->wheelZoomStep = req.wheelZoomStep;

    if (!st->inited) {
        st->zoom = std::max(st->minZoom, std::min(st->maxZoom, req.initZoom));
        centerWorld(*st);
        st->inited = true;
    }
    if (st->viewInited) {
        st->pan.x += req.viewRect.pos.x - st->lastViewPos.x;
        st->pan.y += req.viewRect.pos.y - st->lastViewPos.y;
        st->pan.x += (req.viewRect.size.x - st->lastViewSize.x) * 0.5f;
        st->pan.y += (req.viewRect.size.y - st->lastViewSize.y) * 0.5f;
    }
    st->lastViewPos = req.viewRect.pos;
    st->lastViewSize = req.viewRect.size;
    st->viewInited = true;

    // 缩放下限 = min(业务地板, 全貌倍率)。世界越大越要允许缩到全貌；
    // 灰边计入可视框，所以最小状态 = 「相对灰 | 世界 | 相对灰」完整装进视口。
    if (st->worldW > 0.0f || st->worldH > 0.0f) {
        const Rect vf = visualFrame(*st);
        const float gs = std::max(1e-4f, g_uiCtx.scale);
        float fitMin = 0.0f;
        if (st->worldW > 0.0f)
            fitMin = st->viewRect.size.x / std::max(1.0f, vf.size.x * gs);
        if (st->worldH > 0.0f) {
            const float y = st->viewRect.size.y / std::max(1.0f, vf.size.y * gs);
            fitMin = fitMin > 0.0f ? std::min(fitMin, y) : y;
        }
        st->minZoom = std::max(1e-3f, std::min(st->minZoom, fitMin));
        st->minZoom = std::min(st->minZoom, st->maxZoom);
    }
    st->zoom = std::max(st->minZoom, std::min(st->maxZoom, st->zoom));
    clampPan(*st);
    // 全貌状态 = 已经缩到最小：整块必须居中。最小缩放本来就是「看全图」，
    // 偏到角上会让人以为画布没了（用户口径 2026-11-30「显示区域要居中」）。
    if (!st->panFree && (st->worldW > 0.0f || st->worldH > 0.0f) && st->zoom <= st->minZoom + 1e-3f)
        centerWorld(*st);

    dev->pushScissorRect((int)req.viewRect.pos.x, (int)req.viewRect.pos.y,
                         (int)req.viewRect.size.x, (int)req.viewRect.size.y);
    // 层级（用户口径 2026-11-30，从上到下）：红线 → 白色底（显示区域）→ 沙盘（内容）。
    //   底：边缘灰 → 世界白底 → 网格；红线（轴线 + 0,0 标记）放到 end() 最后画，压在白底与内容之上。
    if (st->showWorldBounds) drawWorldEdge(dev, *st, 1.0f);   // ① 边缘灰 / 世界外压暗
    if (st->showWorldBounds) drawWorldFill(dev, *st, 1.0f);   // ② 世界白底 + 边界红线
    if (st->showGrid) drawGrid(dev, *st, 1.0f);               // ③ 网格

    h.valid = true;
    h.winId = win.id;
    h.id = st->id.c_str();
    h.viewRect = req.viewRect;
    h.zoom = st->zoom;
    h.pan = st->pan;
    h.panning = st->panning;
    h.worldW = st->worldW;
    h.worldH = st->worldH;
    h.showWorldBounds = st->showWorldBounds;
    h.showZoomHud = req.showZoomHud;
    return h;
}

void SandboxSystem::end(RenderDevice* dev, const SandboxHandle& h, float alpha) {
    if (!h.valid || !dev) return;
    // 最上层：红线（坐标轴）。内容已在 begin 之后画完，压在白底上也压不住它。
    if (const SandboxState* st = find(h.winId, h.id)) {
        drawOriginAxes(dev, *st, alpha);
    }
    dev->popScissorRect();
    if (!h.showZoomHud) return;
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", (int)(h.zoom * 100.0f + 0.5f));
    const float bw = 48.0f * s, bh = 20.0f * s;
    const Rect hud(Vec2(h.viewRect.pos.x + h.viewRect.size.x - bw - 6.0f * s,
                        h.viewRect.pos.y + h.viewRect.size.y - bh - 6.0f * s), Vec2(bw, bh));
    drawRoundedRect(dev, hud, Color(c.bg2.r, c.bg2.g, c.bg2.b, 200.0f / 255.0f * alpha), 4.0f * s);
    wctl::drawTextCenterAt(dev, g_uiCtx.smallFont, buf, hud,
                           Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * alpha));
}

bool SandboxSystem::handleWheel(WindowInstance& win, const Vec2& m, float delta,
                               bool ctrl, bool shift) {
    if (delta == 0.0f) return false;
    for (auto& st : items_) {
        if (st.winId != win.id || !st.active || !st.viewRect.contains(m)) continue;
        // Shift+滚轮（不按 Ctrl）= 横向平移：保留沙盘/层级图既有语义
        const bool shiftPan = shift && !ctrl;
        if (!shiftPan && st.zoomEnabled && st.wheelZoomOn) {
            // 倍率单源：业务申请的 wheelZoomStep（默认 kDefaultWheelZoomStep）
            const float step = (st.wheelZoomStep > 1.0f ? st.wheelZoomStep : kDefaultWheelZoomStep);
            const float factor = delta > 0.0f ? step : (1.0f / step);
            const float nz = std::max(st.minZoom, std::min(st.maxZoom, st.zoom * factor));
            if (std::fabs(nz - st.zoom) < 1e-6f) return true; // 到限位不重复改 pan
            // 锚点：沙盘类围绕显示区中心缩（0,0 永远留在中间）；地图类跟随光标缩。
            const Vec2 anchor = st.zoomAtCenter
                ? Vec2(st.viewRect.pos.x + st.viewRect.size.x * 0.5f,
                       st.viewRect.pos.y + st.viewRect.size.y * 0.5f)
                : m;
            const Vec2 world((anchor.x - st.pan.x) / worldScale(st.zoom),
                             (anchor.y - st.pan.y) / worldScale(st.zoom));
            st.pan.x = anchor.x - world.x * worldScale(nz);
            st.pan.y = anchor.y - world.y * worldScale(nz);
            st.zoom = nz;
            clampPan(st);
            return true;
        }
        if (st.panEnabled) {
            const float step = 40.0f;
            if (shift) st.pan.x += delta * step;
            else st.pan.y -= delta * step;
            clampPan(st);
            return true;
        }
    }
    return false;
}

// ============================================================
// 滚轮缩放申请（业务唯一入口）：系统默认「光标锚点 + 1.1 档 + 开启」，
// 业务需要更快/更慢/围绕中心/彻底禁用时调这里，不要在页面里自乘 zoom。
// ============================================================
bool SandboxSystem::applyWheelZoom(WindowInstance& win, const char* id, bool enabled,
                                   float step, bool atCenter) {
    for (auto& st : items_) {
        if (st.winId != win.id || st.id != (id ? id : "")) continue;
        st.wheelZoomOn = enabled;
        if (step > 1.0f) st.wheelZoomStep = step;
        st.zoomAtCenter = atCenter;
        return true;
    }
    return false;
}

float SandboxSystem::wheelZoomStepAt(const WindowInstance& win, const Vec2& m) const {
    for (const auto& st : items_) {
        if (st.winId != win.id || !st.active || !st.viewRect.contains(m)) continue;
        return (st.wheelZoomStep > 1.0f) ? st.wheelZoomStep : kDefaultWheelZoomStep;
    }
    return kDefaultWheelZoomStep;
}

bool SandboxSystem::handlePress(WindowInstance& win, const Vec2& m, bool panModifier) {
    for (auto& st : items_) {
        if (st.winId != win.id || !st.active || !st.viewRect.contains(m)) continue;
        if (panModifier && st.panEnabled) {
            st.panning = true;
            st.panDragOff = Vec2(m.x - st.pan.x, m.y - st.pan.y);
            return true;
        }
        return false;
    }
    return false;
}

void SandboxSystem::handleDrag(WindowInstance& win, const Vec2& m) {
    for (auto& st : items_) {
        if (st.winId != win.id || !st.active || !st.panning) continue;
        st.pan = Vec2(m.x - st.panDragOff.x, m.y - st.panDragOff.y);
        clampPan(st);
    }
}
void SandboxSystem::endDrag() { for (auto& st : items_) st.panning = false; }
void SandboxSystem::updateHover(WindowInstance& win, const Vec2& m) {
    for (auto& st : items_)
        if (st.winId == win.id && st.active) st.hover = st.viewRect.contains(m);
}

bool SandboxSystem::centerWorldView(WindowInstance& win, const char* id) {
    for (auto& st : items_) {
        if (st.winId != win.id || st.id != (id ? id : "")) continue;
        centerWorld(st);
        clampPan(st);
        return true;
    }
    return false;
}

bool SandboxSystem::centerWorldPoint(WindowInstance& win, const char* id, const Vec2& worldCenter) {
    for (auto& st : items_) {
        if (st.winId != win.id || st.id != (id ? id : "")) continue;
        const float ws = worldScale(st.zoom);
        st.pan.x = st.viewRect.pos.x + st.viewRect.size.x * 0.5f - worldCenter.x * ws;
        st.pan.y = st.viewRect.pos.y + st.viewRect.size.y * 0.5f - worldCenter.y * ws;
        clampPan(st);
        return true;
    }
    return false;
}

bool SandboxSystem::resetView(WindowInstance& win, const char* id) {
    for (auto& st : items_) {
        if (st.winId != win.id || st.id != (id ? id : "")) continue;
        st.zoom = std::max(st.minZoom, std::min(st.maxZoom, 1.0f));
        centerWorld(st);
        clampPan(st);
        st.panning = false;
        return true;
    }
    return false;
}

bool SandboxSystem::setZoom(WindowInstance& win, const char* id, float zoom) {
    for (auto& st : items_) {
        if (st.winId != win.id || !st.active || (id && st.id != id)) continue;
        if (!st.zoomEnabled || zoom <= 0.0f) return false;
        const float nz = std::max(st.minZoom, std::min(st.maxZoom, zoom));
        if (std::fabs(nz - st.zoom) < 1e-6f) return true;
        const Vec2 cen(st.viewRect.pos.x + st.viewRect.size.x * 0.5f,
                       st.viewRect.pos.y + st.viewRect.size.y * 0.5f);
        const Vec2 w((cen.x - st.pan.x) / worldScale(st.zoom),
                     (cen.y - st.pan.y) / worldScale(st.zoom));
        st.zoom = nz;
        st.pan.x = cen.x - w.x * worldScale(nz);
        st.pan.y = cen.y - w.y * worldScale(nz);
        clampPan(st);
        return true;
    }
    return false;
}

bool SandboxSystem::fitWorldRect(WindowInstance& win, const char* id,
                                 const Vec2& worldPos, const Vec2& worldSize, float padPct) {
    for (auto& st : items_) {
        if (st.winId != win.id || (id && st.id != id)) continue;
        if (!st.zoomEnabled || worldSize.x <= 1.0f || worldSize.y <= 1.0f) return false;
        const float sc = std::max(1e-4f, g_uiCtx.scale);
        float z = std::min(st.viewRect.size.x * padPct / worldSize.x,
                           st.viewRect.size.y * padPct / worldSize.y) / sc;
        st.zoom = std::max(st.minZoom, std::min(st.maxZoom, z));
        const float ws = worldScale(st.zoom);
        const Vec2 wc(worldPos.x + worldSize.x * 0.5f, worldPos.y + worldSize.y * 0.5f);
        st.pan.x = st.viewRect.pos.x + st.viewRect.size.x * 0.5f - wc.x * ws;
        st.pan.y = st.viewRect.pos.y + st.viewRect.size.y * 0.5f - wc.y * ws;
        clampPan(st);
        st.panning = false;
        return true;
    }
    return false;
}

bool SandboxSystem::fitWorld(WindowInstance& win, const char* id, float padPct) {
    for (auto& st : items_) {
        if (st.winId != win.id || (id && st.id != id)) continue;
        if (!st.zoomEnabled) return false;
        const Rect vf = visualFrame(st);
        const float sc = std::max(1e-4f, g_uiCtx.scale);
        float z = st.maxZoom;
        bool any = false;
        if (st.worldW > 0.0f) {
            z = std::min(z, st.viewRect.size.x * padPct / std::max(1.0f, vf.size.x) / sc);
            any = true;
        }
        if (st.worldH > 0.0f) {
            z = std::min(z, st.viewRect.size.y * padPct / std::max(1.0f, vf.size.y) / sc);
            any = true;
        }
        if (any) st.zoom = std::max(st.minZoom, std::min(st.maxZoom, z));
        centerWorld(st);                 // 无限世界不设倍率，只把 (0,0) 放回中心
        clampPan(st);
        st.panning = false;
        return true;
    }
    return false;
}

void SandboxSystem::endFrame() {
    for (auto& st : items_) {
        if (st.frameStamp != frame_) {
            st.active = false;
            st.panning = false;
            st.hover = false;
        }
    }
    frame_++;
}
void SandboxSystem::removeWindow(int winId) {
    items_.erase(std::remove_if(items_.begin(), items_.end(),
        [winId](const SandboxState& sb) { return sb.winId == winId; }), items_.end());
}
const SandboxState* SandboxSystem::find(int winId, const char* id) const {
    for (const auto& st : items_)
        if (st.winId == winId && st.id == (id ? id : "")) return &st;
    return nullptr;
}

Vec2 SandboxSystem::worldToScreen(const SandboxHandle& h, const Vec2& world) const {
    return Vec2(world.x * worldScale(h.zoom) + h.pan.x,
                world.y * worldScale(h.zoom) + h.pan.y);
}

SandboxHandle SandboxSystem::makeFitView(const Rect& view, const Vec2& worldSize) const {
    SandboxHandle h;
    if (view.size.x <= 0.0f || view.size.y <= 0.0f ||
        worldSize.x <= 0.0f || worldSize.y <= 0.0f) return h;
    h.valid = true;
    h.viewRect = view;
    // 取小 = 完整装进视口（与页面缩放同一口径，不允许拉扁）
    const float px = view.size.x / worldSize.x;
    const float py = view.size.y / worldSize.y;
    const float k  = std::min(px, py);
    h.zoom = k / std::max(1e-4f, g_uiCtx.scale);   // worldScale(zoom) = zoom·scale
    h.pan  = Vec2(view.pos.x + view.size.x * 0.5f,
                  view.pos.y + view.size.y * 0.5f);
    return h;
}
const Rect& SandboxSystem::viewRect(const SandboxHandle& h) const { return h.viewRect; }
float SandboxSystem::worldToScreenSize(const SandboxHandle& h, float worldLen) const {
    return worldLen * worldScale(h.zoom);
}
Rect SandboxSystem::worldToScreenRect(const SandboxHandle& h, const Vec2& world,
                                      const Vec2& worldSize) const {
    const Vec2 p = worldToScreen(h, world);
    const float ws = worldScale(h.zoom);
    return Rect(Vec2(p.x - worldSize.x * ws * 0.5f, p.y - worldSize.y * ws * 0.5f),
                Vec2(worldSize.x * ws, worldSize.y * ws));
}
float SandboxSystem::nodeFontPx(const SandboxHandle& h, float worldPx) const {
    return worldPx * h.zoom;
}

void SandboxSystem::drawNode(RenderDevice* dev, const SandboxHandle& h,
                             const SandboxNode& n, float alpha) {
    if (!dev || !h.valid) return;
    if (h.worldW > 0.0f || h.worldH > 0.0f) {
        const bool outW = h.worldW > 0.0f && std::fabs(n.world.x) > h.worldW * 0.5f;
        const bool outH = h.worldH > 0.0f && std::fabs(n.world.y) > h.worldH * 0.5f;
        if (outW || outH) {
            for (auto& sb : items_) {
                if (sb.winId != h.winId || sb.id != (h.id ? h.id : "")) continue;
                if (!sb.outWarned) {
                    sb.outWarned = true;
                    std::fprintf(stderr,
                        "[SandboxSystem] 节点'%s'世界坐标(%.0f,%.0f)超出有限世界(%.0fx%.0f)\n",
                        n.label ? n.label : "-", n.world.x, n.world.y, h.worldW, h.worldH);
                }
                break;
            }
        }
    }

    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const Vec2 p = worldToScreen(h, n.world);
    const Color* base = (n.colorMode == 0) ? &c.accent : (n.colorMode == 1) ? &c.bg3 : &c.btnBg1;
    Color fill(base->r, base->g, base->b, 220.0f / 255.0f * alpha);
    const Color txt(c.text.r, c.text.g, c.text.b, 230.0f / 255.0f * alpha);
    Font* f = g_uiCtx.smallFont;
    const float corner = 4.0f;
    const Rect vr = h.viewRect;
    if (p.x < vr.pos.x - 400.0f || p.x > vr.pos.x + vr.size.x + 400.0f ||
        p.y < vr.pos.y - 400.0f || p.y > vr.pos.y + vr.size.y + 400.0f) return;   // 视口外不画
    if (n.mode == 0) {
        float sz = std::max(2.0f, worldToScreenSize(h, n.size));
        const Rect r(Vec2(p.x - sz * 0.5f, p.y - sz * 0.5f), Vec2(sz, sz));
        drawRoundedRect(dev, r, fill, corner * h.zoom * s);
        if (n.label && f && h.zoom > n.lodLow) {
            const float tw = 64.0f * h.zoom * s;
            drawText(dev, f, n.label, Vec2(p.x - tw * 0.5f, p.y + sz * 0.5f + 2.0f * h.zoom * s), txt, h.zoom);
        }
    } else if (n.mode == 1) {
        const float sz = n.size * s;
        const Rect r(Vec2(p.x - sz * 0.5f, p.y - sz * 0.5f), Vec2(sz, sz));
        drawRoundedRect(dev, r, fill, corner * s);
        if (n.label && f) {
            const Rect tr(Vec2(p.x - 50.0f * s, p.y + sz * 0.5f + 2.0f * s), Vec2(100.0f * s, 16.0f * s));
            wctl::drawTextCenterAt(dev, f, n.label, tr, txt);
        }
    } else if (h.zoom >= n.lodHigh) {
        const float sz = n.size * s;
        const Rect r(Vec2(p.x - sz * 0.5f, p.y - sz * 0.5f), Vec2(sz, sz));
        drawRoundedRect(dev, r, fill, corner * s);
        if (n.label && f) {
            const Rect tr(Vec2(p.x - 50.0f * s, p.y + sz * 0.5f + 2.0f * s), Vec2(100.0f * s, 16.0f * s));
            wctl::drawTextCenterAt(dev, f, n.label, tr, txt);
        }
    } else if (h.zoom >= n.lodLow) {
        if (n.label && f) {
            const Rect tr(Vec2(p.x - 50.0f * s, p.y - 8.0f * s), Vec2(100.0f * s, 16.0f * s));
            wctl::drawTextCenterAt(dev, f, n.label, tr, txt);
        }
    } else {
        const float dot = 3.0f * s;
        drawRoundedRect(dev, Rect(Vec2(p.x - dot * 0.5f, p.y - dot * 0.5f), Vec2(dot, dot)),
                        fill, dot * 0.5f);
    }
}

} // namespace ui
