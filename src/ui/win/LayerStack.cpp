// AI生成
#include "LayerStack.h"
#include "core/Text.h"
#include "UiContext.h"
#include "HandlerRegistry.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "SplitterSystem.h"
#include "SandboxSystem.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "../Element.h"
#include "../Theme.h"
#include "core/Assets.h"
#include "UiEngineContext.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace ui {

// 淡入淡出速度（每秒透明度变化量；对齐参考实现 0.08/帧@60fps ≈ 4.8/s）
static constexpr float FADE_SPEED = 5.0f;

// 旧全局单例 g_layerStack 已删除：多应用架构后每应用独立
// （AppFwd.h 宏转发到 AppManager 当前应用的 layerStack 成员）

// ============================================================
// 叠层阴影（1:1 对照参考 ui_core.cpp DrawShadow L429-435）：
//   for i = blur..1：画一层右下偏移 i 的圆角矩形，
//   透明度 = alpha255 × (blur-i+1)/blur/2（越内层越浓）。
// 与 SDF 模糊晕圈阴影完全不同——参考是"多层渐深叠层"质感。
// ============================================================
static void drawLayeredShadow(RenderDevice* dev, const Rect& r, float radius,
                              float blurAdd, float alphaAdd, float winAlpha) {
    int blur = (int)(g_uiCtx.shadowBlur() + blurAdd);
    if (blur < 1) blur = 1;
    float a255 = g_uiCtx.shadowAlpha() * 255.0f + alphaAdd;  // 参考 alpha 单位 0-255
    for (int i = blur; i >= 1; i--) {
        float al = a255 * (float)(blur - i + 1) / (float)blur / 2.0f / 255.0f;
        al *= winAlpha;
        if (al <= 0.0f) continue;
        Rect layer(Vec2(r.pos.x + i, r.pos.y + i), r.size);
        drawRoundedRect(dev, layer, Color(0, 0, 0, al), radius);
    }
}

// ============================================================
// 构造：四个预定义层级（层序 = LayerId 数值序）
// ============================================================
LayerStack::LayerStack() {
    layers_.resize(LAYER_COUNT);
    layers_[LAYER_SCENE].id  = LAYER_SCENE;  layers_[LAYER_SCENE].name  = "SCENE";
    layers_[LAYER_PLAYER].id = LAYER_PLAYER; layers_[LAYER_PLAYER].name = "PLAYER";
    layers_[LAYER_DEV].id    = LAYER_DEV;    layers_[LAYER_DEV].name    = "DEV";
    layers_[LAYER_GLOBAL].id = LAYER_GLOBAL; layers_[LAYER_GLOBAL].name = "GLOBAL";
}

// ============================================================
// 层序（绘制从底到顶）：setupLayers 可自定义（嵌入宿主按需裁剪/
// 重排层级），默认 0..LAYER_COUNT-1。renderAll 正序绘制、命中
// 类接口逆序查询——全部经 g_layerOrder，改一处全局生效
// ============================================================
static std::vector<int> g_layerOrder = { LAYER_SCENE, LAYER_PLAYER, LAYER_DEV, LAYER_GLOBAL };

void LayerStack::setupLayers(const int* layerIds, int count) {
    if (!layerIds || count <= 0) {   // 空参数 = 恢复默认序
        g_layerOrder = { LAYER_SCENE, LAYER_PLAYER, LAYER_DEV, LAYER_GLOBAL };
        return;
    }
    std::vector<int> order;
    for (int i = 0; i < count; i++) {
        int id = layerIds[i];
        if (id < 0 || id >= LAYER_COUNT) continue;     // 越界项忽略
        bool dup = false;
        for (int v : order) if (v == id) { dup = true; break; }
        if (!dup) order.push_back(id);                 // 重复项忽略
    }
    if (!order.empty()) g_layerOrder = order;
}

int LayerStack::layerCount() {
    return (int)g_layerOrder.size();
}

Layer& LayerStack::layer(int layerId) {
    return layers_[layerId >= 0 && layerId < (int)layers_.size() ? layerId : LAYER_DEV];
}

const Layer& LayerStack::layer(int layerId) const {
    return layers_[layerId >= 0 && layerId < (int)layers_.size() ? layerId : LAYER_DEV];
}

// ============================================================
// 初始位置尺寸（相对坐标系统，配置表 anchor 字段驱动）
// 视口 X/Y 归一化 0~1（0.5=正中）+ 九宫格锚点，见 GridAnchor。
//   ANCHOR_CENTER   模态族（设置/关于/警告/退出确认/文字卡片族）：打开即正中
//   ANCHOR_TL(默认) 工具窗：相对级联（归一化偏移，分辨率无关）
//   ANCHOR_FREE     申请制旧路径：绝对像素级联 + rescale 比例映射（旧行为）
// fresh=true 新建（写入锚点默认相对位）；fresh=false 单例复显（保留用户
// 拖拽后的 relX/relY，仅按当前视口重排像素位置）。
// ============================================================

// 相对级联偏移（归一化常量，分辨率无关；对齐旧 120/80px@1280×720 与 24px 步进的观感）
static constexpr float REL_CASCADE_X = 0.08f;
static constexpr float REL_CASCADE_Y = 0.06f;
static constexpr float REL_CASCADE_STEP = 0.02f;
// 边角/贴边锚点的默认留边（归一化）：窗口对应边线与视口边线之间留出的空隙。
// 0.004 ≈ 720p 下 3px、1080p 下 4px —— 角标类窗口贴边显示，不抢画面。
// 底部/顶部一对锚点直接对齐视口边线（relY = 1 / 0），保证「最下面」不留空。
static constexpr float REL_EDGE = 0.004f;

// 可见边距（逻辑像素）：窗口被强制拉回视口后至少留这么多在屏内。
// 建窗 / 缩放 rescale / 每帧兜底共用这一个值（禁止各处再写 40.0f）。

// 窗口矩形写入可见区（本文件唯一实现，建窗与帧兜底共用）：
// 尺寸不超屏；位置保证至少 kEdgeMargin×scale 像素留在视口内。
// 越界的方向一律拉回，不在这里改锚点/不碰业务数据。
static void clampWindowToScreen(WindowInstance& w, float W, float H, float scale) {
    if (W <= 1.0f || H <= 1.0f) return;
    if (w.w > W) w.w = W;
    if (w.h > H) w.h = H;
    const float m = toPx(kLayerEdgeMargin, scale).v;   // Dp→Px 唯一换算
    if (w.x > W - m)          w.x = W - m;         // 左边滑出右侧：留住左侧 m
    if (w.x + w.w < m)        w.x = m - w.w;       // 右边滑出左侧：留住右侧 m
    if (w.y > H - m)          w.y = H - m;         // 顶边滑出底部：留住顶部 m
    if (w.y + w.h < m)        w.y = m - w.h;       // 底边滑出顶部：留住底部 m
}

static void placeWindow(WindowInstance& win, const WindowConfig* cfg,
                        size_t countInLayer, bool fresh) {
    float scale = g_uiCtx.scale;
    win.anchor = cfg->anchor;   // 锚点随配置表（运行期改表自动跟随）
    if (hasFlag(cfg->flags, WIN_FULLSCREEN)) {
        win.x = 0; win.y = 0;
        win.w = (float)g_uiCtx.winW;
        win.h = (float)g_uiCtx.winH;
        return;
    }
    win.w = cfg->defaultW * scale;
    win.h = cfg->defaultH * scale;
    // 逻辑尺寸单源：新建按配置默认；单例复显/读档带入的已有 base 保留
    if (win.baseW <= 0.0f || win.baseH <= 0.0f) {
        win.baseW = cfg->defaultW;
        win.baseH = cfg->defaultH;
    }
    if (fresh) {
        if (cfg->anchor == ANCHOR_FREE) {
            // 申请制旧路径：绝对像素级联（旧行为原样保留）
            float off = (float)(countInLayer % 8) * toPx(kLayerCascadeStep, scale).v;   // Dp→Px
            win.x = 120.0f * scale + off;
            win.y = 80.0f * scale + off;
            if (g_uiCtx.clampWindows) {   // 屏幕边界夹取（嵌入子窗「模拟底」置 false：虚拟屏不是限制，不夹/不压窗）
                win.x = std::min(win.x, std::max(0.0f, (float)g_uiCtx.winW - win.w));
                win.y = std::min(win.y, std::max(0.0f, (float)g_uiCtx.winH - win.h));
                // 尺寸兜底（旧路径只有位置 clamp）：超屏时压进屏幕，别让右/下沿出界
                clampWindowToScreen(win, (float)g_uiCtx.winW, (float)g_uiCtx.winH, g_uiCtx.scale);
            }
            return;
        }
        // 相对坐标默认位：锚点对应格位 + 归一化级联偏移（模态族居中 =
        // ANCHOR_CENTER + (0.5,0.5)，配置表声明，非特判）
        float off = (float)(countInLayer % 8) * REL_CASCADE_STEP;
        win.relX = std::min(REL_CASCADE_X + off, 1.0f);
        win.relY = std::min(REL_CASCADE_Y + off, 1.0f);
        // 锚点格位默认相对位：配置表声明锚点即生效，调用方不必再算坐标。
        // 四角/四边贴对应边并留 REL_EDGE；TL 保持级联观感（既有工具窗）。
        switch (cfg->anchor) {
        case ANCHOR_CENTER: win.relX = 0.5f;            win.relY = 0.5f;            break;
        case ANCHOR_TOP:    win.relX = 0.5f;            win.relY = 0.0f;            break;
        case ANCHOR_TR:     win.relX = 1.0f - REL_EDGE; win.relY = 0.0f;            break;
        case ANCHOR_LEFT:   win.relX = REL_EDGE;        win.relY = 0.5f;            break;
        case ANCHOR_RIGHT:  win.relX = 1.0f - REL_EDGE; win.relY = 0.5f;            break;
        case ANCHOR_BL:     win.relX = REL_EDGE;        win.relY = 1.0f;            break;
        case ANCHOR_BOTTOM: win.relX = 0.5f;            win.relY = 1.0f;            break;
        case ANCHOR_BR:     win.relX = 1.0f - REL_EDGE; win.relY = 1.0f;            break;
        default: break;   // TL = 级联；FREE 已在上方按绝对像素返回
        }
    }
    win.applyAnchor((float)g_uiCtx.winW, (float)g_uiCtx.winH);
    // 建窗兜底：默认尺寸 × scale 必须在屏内（缩放过档/极小屏时不让窗直接出屏）
    // 嵌入子窗「模拟底」置 clampWindows=false → 不按 Area 尺寸缩窗/夹位
    if (g_uiCtx.clampWindows) clampWindowToScreen(win, (float)g_uiCtx.winW, (float)g_uiCtx.winH, g_uiCtx.scale);
}

// ============================================================
// 窗口生命周期
// ============================================================
int LayerStack::createWindowByIndex(int configIndex, int layerId) {
    const WindowConfig* cfg = FindWindowConfigByIndex(configIndex);
    if (!cfg) return -1;

    // 单例语义（规范：默认单例，WIN_MULTI_INSTANCE 才允许多实例）
    if (!hasFlag(cfg->flags, WIN_MULTI_INSTANCE)) {
        // 查重含「淡出中」（disposed 未物理删除）的实例：
        // 参考 g_floatWin 是全局单例，再次打开 = 复活同一实例
        //（window_sync.cpp L129-139 + ui_input.cpp L1960-1966 单例复用语义）
        WindowInstance* exist = nullptr;
        size_t existCount = 0;
        for (auto& L : layers_) {
            for (auto& w : L.windows) {
                if (w->config() && strcmp(w->config()->id, cfg->id) == 0) {
                    exist = w.get();
                    existCount = L.windows.size() - 1;  // 级联计数排除自己
                }
            }
        }
        if (exist) {
            // 重新显示（完全对齐参考打开路径 ui_input.cpp L1960-1966）：
            // visible=true + 取消废弃 + alpha=0 重新淡入 + tabSel 归零 + 置顶
            exist->visible = true;
            exist->disposed = false;
            exist->fadingOut = false;
            exist->alpha = 0.0f;
            exist->targetAlpha = 1.0f;
            exist->animScale = 0.85f;    // 复活同样弹出动画
            exist->animTarget = 1.0f;
            exist->tabSel = 0;
            exist->ball.active = false;   // 球态窗口复活为面板
            if (hasFlag(cfg->flags, WIN_PAGE_BOUND))
                exist->openedIn = currentContentName();   // 只有声明挂底的窗才刷新「在哪个底打开」
            placeWindow(*exist, cfg, existCount, false);  // 复显保留 rel，仅重排像素
            bringToFront(exist->id);
            return exist->id;
        }
    }

    // 归属层：显式指定优先，否则读配置表
    if (layerId < 0) layerId = cfg->layer;
    Layer& L = layer(layerId);

    auto win = std::make_unique<WindowInstance>();
    win->id = nextId_++;
    win->configIndex = configIndex;
    win->alpha = 0.0f;                 // 从 0 淡入
    win->targetAlpha = 1.0f;
    win->animScale = 0.85f;            // 弹出动画起点（updateFade 推进到 1）
    // 声明式绑定：只有带 WIN_PAGE_BOUND 的窗才记「在哪个底打开」（层级页「绑定」行 /
    // followContent 换底隐藏 的唯一数据源）；设置/跳转这类工具窗留空 = 常驻，不跟着底走
    win->openedIn = hasFlag(cfg->flags, WIN_PAGE_BOUND) ? currentContentName() : std::string();

    placeWindow(*win, cfg, L.windows.size(), true);

    // 悬浮球初始标签 = 窗口标题（动态标题优先，如"调试 #3"）
    if (cfg->dynamicTitle) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s #%d", cfg->title, win->id);
        win->titleOverride = buf;
    }
    win->ball.label = win->titleText();

    int id = win->id;
    L.windows.push_back(std::move(win));  // 入栈 = 层内栈顶
    return id;
}

int LayerStack::createWindow(const char* configId, int layerId) {
    return createWindowByIndex(FindWindowConfigIndex(configId), layerId);
}

void LayerStack::rescale(float oldScale, float newScale,
                         float oldW, float oldH, float newW, float newH) {
    if (oldScale <= 0.0f || newScale <= 0.0f) return;
    float kx = oldW > 0.5f ? newW / oldW : 1.0f;         // 旧路径位置映射比（FREE 专用）
    float ky = oldH > 0.5f ? newH / oldH : 1.0f;
    for (auto& L : layers_) {
        for (auto& w : L.windows) {
            if (w->disposed) continue;
            const WindowConfig* cfg = w->config();
            // 悬浮球半径单源：基准 × 新 scale（球跟着 UI 缩放走，与窗口同比例）。
            // 必须在全屏分支**之前**更新——mod_page 这类全屏工具页也有球，
            // 以前 fullscreen 分支直接 continue，球半径与球位置都不跟缩放（2026-11-26 修）。
            w->ball.r = FloatBallState::kBaseR * newScale;
            // 半隐藏态（球心推到屏外只露一半）在缩放后无意义：位置会被重新拉回视口内，
            // 状态不一起复位就会留下「屏内一颗半透明球」。
            if (w->ball.hidden) {
                w->ball.hidden = false;
                w->ball.alpha = 1.0f;
                w->ball.idleTime = 0.0f;
            }
            if (cfg && hasFlag(cfg->flags, WIN_FULLSCREEN)) {
                w->x = 0; w->y = 0;
                w->w = newW; w->h = newH;
                // 全屏窗没有位置记忆，但球有：按归一化坐标重排（含按新半径 clamp 进视口）
                w->applyBallAnchor(newW, newH);
                continue;
            }
            // 尺寸：以「逻辑尺寸」为不变量乘新 scale（baseW/H 是单源）。
            // 禁止直接 w *= k：窗口被屏幕压过（150% 顶到屏 / clampAllVisible）后，
            // 压出来的像素会被当成用户尺寸，回落 100% 时大小与宽高比都回不去
            //（用户报 150% 时比例变 1:2，回 100% 仍 1:2，而正常应是 2:3）。
            {
                const float lw = (w->baseW > 0.0f) ? w->baseW : (w->w / oldScale);
                const float lh = (w->baseH > 0.0f) ? w->baseH : (w->h / oldScale);
                if (w->baseW <= 0.0f) w->baseW = lw;
                if (w->baseH <= 0.0f) w->baseH = lh;
                w->w = lw * newScale;
                w->h = lh * newScale;
            }
            if (cfg) {
                w->w = std::max(w->w, cfg->minW * newScale);
                w->h = std::max(w->h, cfg->minH * newScale);
            }
            // 尺寸上限：不可超过屏幕（防异常几何累积放大后关闭按钮跑到屏外）
            w->w = std::min(w->w, newW);
            w->h = std::min(w->h, newH);
            if (w->anchor == ANCHOR_FREE) {
                // 申请制旧路径：位置按主窗口新旧尺寸比例映射（旧行为原样保留）
                w->x *= kx;
                w->y *= ky;
                // 可见性钳制走唯一实现（建窗/帧兜底同一段），不在这里另写一份
                clampWindowToScreen(*w, newW, newH, newScale);
                // 悬浮球：位置按比例映射（半径已在上方统一更新）
                w->ball.x *= kx;
                w->ball.y *= ky;
                w->ball.x = std::min(std::max(w->ball.x, w->ball.r), std::max(w->ball.r, newW - w->ball.r));
                w->ball.y = std::min(std::max(w->ball.y, w->ball.r), std::max(w->ball.r, newH - w->ball.r));
            } else {
                // 相对坐标：位置/球位按归一化坐标重排（分辨率无关，
                // 单源换算见 WindowInstance::applyAnchor / applyBallAnchor）——
                // 窗口大小/分辨率/最大化变化不再做像素比例映射
                w->applyAnchor(newW, newH);
                w->applyBallAnchor(newW, newH);
            }
        }
    }
}

void LayerStack::syncToPage(float newScale, int newW, int newH) {
    // 旧尺寸来自快照 ctx（applySnapshot 在内容 init 前恢复）：winW/winH
    // 仍是上一轮逻辑分辨率，正好作 rescale 基准；调用方随后才写新值
    float prevW = (float)g_uiCtx.winW, prevH = (float)g_uiCtx.winH;
    if (prevW <= 0.5f || prevH <= 0.5f) return;
    if (std::abs(prevW - (float)newW) <= 0.5f &&
        std::abs(prevH - (float)newH) <= 0.5f) return;
    rescale(g_uiCtx.pageScale((int)prevH), newScale,
            prevW, prevH, (float)newW, (float)newH);
}

void LayerStack::clampAllVisible(float W, float H) {
    if (W <= 1.0f || H <= 1.0f) return;
    for (auto& L : layers_) {
        for (auto& up : L.windows) {
            WindowInstance& w = *up;
            if (w.disposed) continue;
            const WindowConfig* cfg = w.config();
            if (cfg && hasFlag(cfg->flags, WIN_FULLSCREEN)) continue;   // 全屏窗本就铺满
            clampWindowToScreen(w, W, H, g_uiCtx.scale);
            // 位置写入相对坐标单源：下次 applyAnchor / 分辨率变化不会把窗又推出去
            w.syncRel(W, H);
            if (w.ball.active) w.applyBallAnchor(W, H);
        }
    }
}

void LayerStack::followContent(const char* contentName) {
    // 底页绑定真正落地：绑定在「哪张底」的窗只在那张底上活着。
    // 判定依据就是创建时记下的 openedIn（层级页「绑定=》」那一行同源），
    // 不是只有个标签——换底它真的消失，切回真的重现。
    if (!contentName || !contentName[0]) return;
    for (int L = 0; L < (int)layers_.size(); ++L) {
        if (L == LAYER_GLOBAL) continue;                   // 警告层常驻，永远压在最上
        for (auto& up : layers_[L].windows) {
            WindowInstance* w = up.get();
            if (w->disposed || w->openedIn.empty()) continue;   // 没绑底的窗常驻
            if (w->config() && hasFlag(w->config()->flags, WIN_MODAL)) continue;  // 模态不算底浮窗
            w->visible = (w->openedIn == contentName);
        }
    }
}

void LayerStack::closeWindow(int windowId) {
    if (WindowInstance* w = findWindow(windowId)) {
        if (!w->disposed) {
            w->fadingOut = true;
            w->targetAlpha = 0.0f;
            w->animTarget = 0.85f;     // 收缩动画（与淡出同步）
            w->disposed = true;  // 仅标记，帧末 flushDisposed 物理删除
        }
    }
}

void LayerStack::bringToFront(int windowId) {
    for (auto& L : layers_) {
        for (size_t i = 0; i < L.windows.size(); i++) {
            if (L.windows[i]->id == windowId) {
                // 移动 unique_ptr 到层尾（物理序=栈序，排序已废除）
                std::unique_ptr<WindowInstance> w = std::move(L.windows[i]);
                L.windows.erase(L.windows.begin() + i);
                L.windows.push_back(std::move(w));
                return;
            }
        }
    }
}

// ============================================================
// 待打开队列（规范 §9.5：帧末统一创建，杜绝遍历中途失效）
// ============================================================
void LayerStack::pendingOpen(int configIndex, int layerId) {
    if (configIndex < 0) return;
    pending_.push_back({configIndex, layerId});
}

void LayerStack::pendingOpenAt(int configIndex, float x, float y, int layerId) {
    if (configIndex < 0) return;
    PendingOpen p;
    p.configIndex = configIndex;
    p.layerId = layerId;
    p.hasPos = true;
    p.px = x;
    p.py = y;
    pending_.push_back(p);
}

void LayerStack::openPending() {
    if (pending_.empty()) return;
    std::vector<PendingOpen> queue;
    queue.swap(pending_);
    for (auto& p : queue) {
        int id = createWindowByIndex(p.configIndex, p.layerId);
        if (!p.hasPos || id < 0) continue;
        // 落点在建窗之后立刻生效：单例复显也照样重新摆到鼠标处
        WindowInstance* w = findWindow(id);
        if (!w) continue;
        w->x = p.px;
        w->y = p.py;
        w->x = std::min(std::max(w->x, 0.0f), std::max(0.0f, (float)g_uiCtx.winW - w->w));
        w->y = std::min(std::max(w->y, 0.0f), std::max(0.0f, (float)g_uiCtx.winH - w->h));
        w->syncRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);  // 非 FREE 锚点回写（FREE 空操作）
    }
}

// ============================================================
// 查询
// ============================================================
WindowInstance* LayerStack::findWindow(int windowId) {
    for (auto& L : layers_)
        for (auto& w : L.windows)
            if (w->id == windowId && !w->disposed) return w.get();
    return nullptr;
}

WindowInstance* LayerStack::findWindowByConfig(const char* configId) {
    for (auto& L : layers_)
        for (auto& w : L.windows)
            if (!w->disposed && w->config() && strcmp(w->config()->id, configId) == 0)
                return w.get();
    return nullptr;
}

WindowInstance* LayerStack::topWindow() {
    // 层序从高到低（g_layerOrder 逆序）、层内栈顶(尾)→栈底(头)，第一个可交互窗口即全局栈顶
    for (int oi = (int)g_layerOrder.size() - 1; oi >= 0; oi--) {
        auto& wins = layers_[g_layerOrder[oi]].windows;
        for (int wi = (int)wins.size() - 1; wi >= 0; wi--) {
            WindowInstance* w = wins[wi].get();
            if (w->disposed || !w->visible || w->alpha < 0.001f) continue;
            if (w->clickThrough()) continue;
            return w;
        }
    }
    return nullptr;
}

WindowInstance* LayerStack::topOverlayBarrier() {
    // 遮罩屏障语义（规范 §2.7）：只看 overlayAlpha > 0，与 WIN_MODAL 标志无关；
    // 隐藏窗口（场景切走的玩家窗）不构成屏障
    for (int oi = (int)g_layerOrder.size() - 1; oi >= 0; oi--) {
        auto& wins = layers_[g_layerOrder[oi]].windows;
        for (int wi = (int)wins.size() - 1; wi >= 0; wi--) {
            WindowInstance* w = wins[wi].get();
            if (w->disposed || !w->visible || w->alpha < 0.001f) continue;
            if (w->hasOverlay() || w->blocksBelow()) return w;
        }
    }
    return nullptr;
}

bool LayerStack::isBelowBarrier(const WindowInstance* w) {
    WindowInstance* b = topOverlayBarrier();
    if (!b || !w || b == w) return false;
    int rankB = -1, rankW = -1;
    for (int i = 0; i < (int)g_layerOrder.size(); ++i) {
        auto& ws = layers_[g_layerOrder[i]].windows;
        for (auto& up : ws) {
            if (up.get() == b) rankB = i;
            if (up.get() == w) rankW = i;
        }
    }
    if (rankB < 0 || rankW < 0) return false;
    if (rankW != rankB) return rankW < rankB;      // 层更低 = 在下
    // 同层：栈更靠下（数组更前）才算在下
    const int L = g_layerOrder[rankB];
    auto& ws = layers_[L].windows;
    int idxB = -1, idxW = -1;
    for (int k = 0; k < (int)ws.size(); ++k) {
        if (ws[k].get() == b) idxB = k;
        if (ws[k].get() == w) idxW = k;
    }
    return idxB >= 0 && idxW >= 0 && idxW < idxB;
}

std::vector<WindowInstance*> LayerStack::allWindows() {    std::vector<WindowInstance*> out;
    for (auto& L : layers_)
        for (auto& w : L.windows)
            if (!w->disposed) out.push_back(w.get());
    return out;
}

// ============================================================
// 交互命中
// ============================================================
WindowInstance* LayerStack::hitTestBall(const Vec2& m) const {
    // 悬浮球最高优先：任何窗口的球命中都先于面板命中
    for (auto& L : layers_) {
        if (!L.visible) continue;
        for (auto& w : L.windows) {
            if (w->disposed || !w->visible || !w->ball.active || w->alpha < 0.001f) continue;
            float dx = m.x - w->ball.x, dy = m.y - w->ball.y;
            if (dx * dx + dy * dy <= w->ball.r * w->ball.r) return w.get();
            // 方形/特别绘制风格：外接圆未中时再按 2r×2r 方形判定（圆角区域已含在方形内）
            if (g_uiCtx.ballStyle >= 1) {
                if (std::abs(dx) <= w->ball.r && std::abs(dy) <= w->ball.r)
                    return w.get();
            }
        }
    }
    return nullptr;
}

WindowInstance* LayerStack::hitTest(const Vec2& m) const {
    // 层序从高到低（g_layerOrder 逆序）、层内「置顶窗」先于普通窗、同档内栈顶→栈底：
    // 与 renderAll 的两趟绘制顺序严格同源 —— 画在最上的必须先被点到，
    // 否则 pinned（固定最上层）窗口会「看得见却点不到」，点击落到下层窗并把它置顶。
    for (int oi = (int)g_layerOrder.size() - 1; oi >= 0; oi--) {
        const int li = g_layerOrder[oi];
        if (!layers_[li].visible) continue;
        auto& wins = layers_[li].windows;
        for (int pass = 0; pass < 2; pass++) {
            for (int wi = (int)wins.size() - 1; wi >= 0; wi--) {
                WindowInstance* w = wins[wi].get();
                if (w->disposed || !w->visible || w->alpha < 0.001f) continue;
                if ((pass == 0) != w->isPinned()) continue;   // pass0 = 只认置顶窗
                if (w->clickThrough()) continue;
                if (w->ball.active) continue;  // 球态窗口：本体不参与命中，球单独命中
                if (w->contains(m, wbtn::titleBarHeight(*w))) return w;
            }
        }
    }
    return nullptr;
}

// ============================================================
// 渲染
// ============================================================

void LayerStack::updateAll(float dt) {
    // 与 renderAll 同一可见性口径：只推进真正可见的窗口，
    // 隐藏/球态窗口不空转（切回时状态停在离开那一刻，不再"时间照走、复位跳变"）。
    if (dt < 0.0f) dt = 0.0f;
    for (int li : g_layerOrder) {
        auto& L = layers_[li];
        if (!L.visible) continue;
        for (int pass = 0; pass < 2; pass++) {
            for (auto& w : L.windows) {
                if (!w->visible || w->disposed || w->alpha < 0.001f) continue;
                if (w->ball.active) continue;
                if ((pass == 0) == w->isPinned()) continue;
                const WindowConfig* cfg = w->config();
                if (!cfg) continue;
                const WinHandler* h = g_handlers.find(cfg->handlerName);
                if (h && h->update) h->update(*w, dt);
            }
        }
    }
}

void LayerStack::renderAll(RenderDevice* dev) {
    // 层序正序绘制（g_layerOrder 从底到顶；默认序 = 原数组序，行为不变）
    for (int li : g_layerOrder) {
        auto& L = layers_[li];
        if (!L.visible) continue;
        // 第一趟：非置顶窗口；第二趟：置顶窗口（置顶 = 最后绘制）
        for (int pass = 0; pass < 2; pass++) {
            for (auto& w : L.windows) {
                if (!w->visible || w->disposed || w->alpha < 0.001f) continue;
                if (w->ball.active) continue;  // 球态：不画面板，球由 renderBalls 画
                if ((pass == 0) == w->isPinned()) continue;
                // 窗口级 AA：全局悬浮窗开关 && 实例未单独禁用
                // （玩家接入/三方引擎投屏可按窗口保留原始画质硬边渲染）
                dev->setAAEnabled(g_uiCtx.sdfAA && g_uiCtx.floatWinAA && !w->aaDisabled);
                renderWindow(dev, *w, w->alpha * L.alpha);
            }
        }
        // 本层的悬浮球跟本层一起画（球属于哪个层就压在该层之上）：
        // 这样 LAYER_DEV 的球进不来警告层（LAYER_GLOBAL）之上，
        // 警告窗永远压住所有软件级球。
        for (auto& w : L.windows) {
            if (w->disposed || !w->visible || !w->ball.active || w->alpha < 0.001f) continue;
            renderBall(dev, *w);
        }
    }
    dev->setAAEnabled(g_uiCtx.sdfAA);   // 恢复全局（不泄漏到后续绘制）
}

void LayerStack::renderWindow(RenderDevice* dev, WindowInstance& win, float alpha) {
    const WindowConfig* cfg = win.config();
    if (!dev || !cfg) return;

    ThemeColors& c = currentColors();
    float scale = g_uiCtx.scale;
    float a = alpha;
    float titleH = wbtn::titleBarHeight(win);

    // ---- 0. 开关动画几何缩放（窗口中心 0.85↔1.0，仅渲染期临时改写，画完恢复） ----
    // 所有下游（panel/标题栏/handler 布局/裁剪）均基于 win.x/y/w/h 计算 → 整体一致缩放
    const float animK = win.animScale;
    const float oX = win.x, oY = win.y, oW = win.w, oH = win.h;
    if (animK < 0.999f) {
        float ccx = oX + oW * 0.5f, ccy = oY + oH * 0.5f;
        win.x = ccx - oW * 0.5f * animK;
        win.y = ccy - oH * 0.5f * animK;
        win.w = oW * animK;
        win.h = oH * animK;
    }
    Rect panel = win.panelRect(titleH);

    // ---- 1. 全屏遮罩（若配置） ----
    // 参考 isTop 语义（ui_floatwin.cpp L2092）：仅最顶层带遮罩的窗口画遮罩，
    // 多个遮罩窗同开时不叠加（叠加会导致半透明黑过深）。
    if (cfg->overlayAlpha > 0.5f && topOverlayBarrier() == &win) {
        float ov = cfg->overlayAlpha / 255.0f * a;
        drawRect(dev, {Vec2(0, 0), Vec2((float)g_uiCtx.winW, (float)g_uiCtx.winH)},
                 Color(0, 0, 0, ov));
    }

    // ---- 2. 系统 chrome：阴影 + 四角独立圆角底板 + 标题栏 ----
    // （WIN_TRANSPARENT 窗口跳过全部 chrome，内容全权交给 handler）
    if (!win.isTransparent() && win.isFloating()) {
        // 圆角 = 配置表四角 × 系统缩放 × 厚度派生圆角系数（单源计算）
        float rs = g_uiCtx.radiusScale();
        float tl = cfg->cornerRadii.topLeft     * scale * rs;
        float tr = cfg->cornerRadii.topRight    * scale * rs;
        float bl = cfg->cornerRadii.bottomLeft  * scale * rs;
        float br = cfg->cornerRadii.bottomRight * scale * rs;
        float maxR = std::max(std::max(tl, tr), std::max(bl, br));

        // 叠层阴影（参考 DrawShadow：多层右下偏移渐深；加值配置驱动）
        drawLayeredShadow(dev, panel, maxR,
                          cfg->shadowBlurAdd, cfg->shadowAlphaAdd, a);

        // 窗口底板：四角独立圆角（规范 §4，系统统一绘制，扩展代码不画）
        // 透明度配置驱动（参考：标准235 / 设置230 / 调试240）
        // 底色 = 主题基础面派生（surfaceBase），不再用 groupTitleBg（多数主题纯白，
        // 深色主题里会变成刺眼白板）；一处改动即全窗口系统同步。
        const Color base = surfaceBase(c);
        drawCornerRadiiRect(dev, panel,
                            Color(base.r, base.g, base.b,
                                  cfg->panelAlpha / 255.0f * a),
                            tl, tr, bl, br);

        // 标题栏：顶部两角继承窗口圆角，底部直角（与内容区无缝衔接）
        // 底透明度配置驱动（参考：标准240 / 调试245）
        if (win.hasTitleBar()) {
            Rect tb(panel.pos, Vec2(panel.size.x, titleH));
            drawCornerRadiiRect(dev, tb,
                                Color(c.tabSelBg.r, c.tabSelBg.g, c.tabSelBg.b,
                                      cfg->titleBarAlpha / 255.0f * a),
                                tl, tr, 0, 0);
            // 标题文本（参考 14px Bold tabSelText 左 12px；调试窗 13px——字号配置驱动）
            wctl::drawTextScaled(dev, g_uiCtx.font, win.titleText(),
                                 Rect(Vec2(panel.pos.x + 12.0f * scale, panel.pos.y),
                                      Vec2(panel.size.x - 60.0f * scale, titleH)),
                                 Color(c.tabSelText.r, c.tabSelText.g, c.tabSelText.b, a),
                                 cfg->titleFontPx, 0);
        }

        // 外框描边（参考 ui_floatwin.cpp L1014-1015：accent + BorderWidth()，
        // 画在标题栏之后覆盖全窗轮廓，统一半径取四角最大值；
        // 透明度配置驱动（参考：标准100 / 设置60），0 = 不画）
        if (cfg->borderAlpha > 0.5f) {
            drawRoundedBorder(dev, panel,
                              Color(c.accent.r, c.accent.g, c.accent.b,
                                    cfg->borderAlpha / 255.0f * a),
                              g_uiCtx.borderWidth(), maxR);
        }
    }

    // ---- 3. 内容回调（注册表分发，配置驱动，零 if/switch） ----
    // 窗口级裁剪：handler 内容限制在面板矩形内（参考项目悬浮窗为独立
    // HWND 被系统天然裁剪；此处用 scissor 等价实现，折叠时面板只剩
    // 标题栏高度，内容自动隐藏）。透明窗内容全权交给 handler，不裁。
    const WinHandler* h = g_handlers.find(cfg->handlerName);
    bool clipContent = !win.isTransparent();
    if (clipContent) {
        int px = (int)std::floor(panel.pos.x);
        int py = (int)std::floor(panel.pos.y);
        int pw = (int)std::ceil(panel.pos.x + panel.size.x) - px;
        int ph = (int)std::ceil(panel.pos.y + panel.size.y) - py;
        dev->pushScissorRect(px, py, pw, ph);
    }
    // 渲染期窗口 id 单源：控件（滑条/步进器）绘制时据此把「按下要拖」的矩形
    // 登记进 wctl::grab，触摸仲裁据此区分「控件拖动」和「容器滚动」
    const int prevRenderWin = g_uiCtx.renderWinId;
    g_uiCtx.renderWinId = win.id;
    if (h && h->render) h->render(dev, win, a);
    g_uiCtx.renderWinId = prevRenderWin;

    // ---- 4. 滚动条（区域系统统一派发，扩展代码不参与） ----
    g_regions.renderScrollbars(dev, win, a);

    // ---- 5. 标题栏按钮（统一按钮系统，flags 控制） ----
    wbtn::drawTitleBarButtons(dev, win, a);

    // ---- 6. 右下角缩放手柄（可缩放且未折叠且未固定大小） ----
    wbtn::drawResizeGrip(dev, win, a);

    if (clipContent) dev->popScissorRect();

    // 开关动画：恢复原始几何（渲染期临时缩放不落地）
    if (animK < 0.999f) {
        win.x = oX; win.y = oY; win.w = oW; win.h = oH;
    }
}

void LayerStack::renderBall(RenderDevice* dev, WindowInstance& win) {
    // 悬浮球（1:1 对照参考 ui_floatwin.cpp DrawFloatBallGeneric L2030-2055）：
    // 黑@50 偏移(+2,+4)椭圆阴影 → accent 球体 → accent2@200 上半高光椭圆
    // → accent 1.5f 描边 → 白 9px 标签文字居中（无标签画白点）
    // 半隐藏态球独立透明度 ball.alpha 参与（贴边只露一半时 0.5）
    ThemeColors& c = currentColors();
    float a = win.alpha * win.ball.alpha;
    float r = win.ball.r;
    float cx = win.ball.x, cy = win.ball.y;
    // 标签绘制矩形（圆/方通用：外接球体）
    Rect labelRect(Vec2(cx - r, cy - r), Vec2(r * 2, r * 2));

    // 模块自画球：引擎只提供层级、命中、贴边半隐藏，画面交给窗口所属模块。
    // 走 handler 的 ball 声明位（HandlerRegistry），引擎不认任何业务函数名。
    if (win.ball.custom) {
        const WindowConfig* cfg = win.config();
        const WinHandler* bh = cfg ? g_handlers.find(cfg->handlerName) : nullptr;
        if (bh && bh->ball) bh->ball(dev, win, a);
        return;
    }

    if (g_uiCtx.ballStyle > 1) {
        // ---- 「特别绘制」族（内部 2..11 = 游戏ID 3..12）：委托 wctl::drawBallStyled 统一绘制 ----
        wctl::drawBallStyled(dev, cx, cy, r, a, g_uiCtx.ballStyle);
    } else if (g_uiCtx.ballStyle == 1) {
        // ---- 方形风格：圆角方形球，圆角跟随系统圆润度（radiusScale 0=直角 ~ 2=近圆） ----
        float rad = r * 0.45f * g_uiCtx.radiusScale();
        if (rad < 0.0f) rad = 0.0f;
        if (rad > r) rad = r;
        Rect br(Vec2(cx - r, cy - r), Vec2(r * 2, r * 2));
        Rect sh(Vec2(cx - r + 2.0f, cy - r + 4.0f), Vec2(r * 2, r * 2));
        // 阴影：黑色 50×a 偏移 (+2, +4)（同圆形版）
        drawRoundedRect(dev, sh, Color(0, 0, 0, 50.0f / 255.0f * a), rad);
        // 球体：accent@255 圆角方形
        drawRoundedRect(dev, br, Color(c.accent.r, c.accent.g, c.accent.b, a), rad);
        // 上半高光：accent2@200（顶部对齐的圆角条，对应圆形版上半椭圆 1.3r）
        Rect hl(Vec2(cx - r, cy - r), Vec2(r * 2, 1.3f * r));
        drawRoundedRect(dev, hl,
                        Color(c.accent2.r, c.accent2.g, c.accent2.b,
                              200.0f / 255.0f * a), rad);
        // 边框：accent@255 1.5f 描边
        drawRoundedBorder(dev, br, Color(c.accent.r, c.accent.g, c.accent.b, a),
                          1.5f, rad);
    } else {
        // ---- 默认圆形：**本体改用本地 png**（assets/images/ui/ui_window/ball.png，accent 染色） ----
        // 阴影仍按老公式；png 缺失才退回矢量圆环（同观感）
        fillEllipse(dev, cx + 2.0f, cy + 4.0f, r, r, Color(0, 0, 0, 50.0f / 255.0f * a));
        const Rect br(Vec2(cx - r, cy - r), Vec2(r * 2.0f, r * 2.0f));
        if (wctl::drawGlyphPng(dev, "ball", br, a,
                               Color(c.accent.r, c.accent.g, c.accent.b, 1.0f), 1.0f)) {
            // png 上再叠一层 accent2@200 的高光，保留原来的球形观感
            fillEllipse(dev, cx, cy - 0.05f * r, r * 0.92f, 0.5f * r,
                        Color(c.accent2.r, c.accent2.g, c.accent2.b, 120.0f / 255.0f * a));
        } else {
            fillCircle(dev, cx, cy, r, Color(c.accent.r, c.accent.g, c.accent.b, a));
            fillEllipse(dev, cx, cy - 0.05f * r, r, 0.65f * r,
                        Color(c.accent2.r, c.accent2.g, c.accent2.b, 200.0f / 255.0f * a));
            drawCircle(dev, cx, cy, r, 1.5f, Color(c.accent.r, c.accent.g, c.accent.b, a));
        }
    }
    // 标签：白 9px Bold 居中（标题单源 titleText()）
    if (g_uiCtx.font && g_uiCtx.font->isReady() && !win.ball.label.empty()) {
        wctl::drawTextScaled(dev, g_uiCtx.font, win.ball.label.c_str(),
                             labelRect, Color(1, 1, 1, a), 9.0f, 1);
    } else {
        fillCircle(dev, cx, cy, r * 0.3f, Color(1, 1, 1, a));
    }
}

void LayerStack::renderBalls(RenderDevice* dev) {
    // 兼容入口：球已经在 renderAll 里跟着各自图层画完了（这样才不会被警告层反压）。
    // 保留空实现只为不打断老调用点。
    (void)dev;
}

// ============================================================
// 帧推进
// ============================================================
void LayerStack::updateFade(float dt) {
    // 缩放动画速度：量程 0.15 / 0.2s（与 alpha 淡入淡出 FADE_SPEED=5 同步）
    constexpr float ANIM_SCALE_SPEED = 0.75f;
    for (auto& L : layers_)
        for (auto& w : L.windows) {
            if (w->alpha < w->targetAlpha) {
                w->alpha += FADE_SPEED * dt;
                if (w->alpha > w->targetAlpha) w->alpha = w->targetAlpha;
            } else if (w->alpha > w->targetAlpha) {
                w->alpha -= FADE_SPEED * dt;
                if (w->alpha < w->targetAlpha) w->alpha = w->targetAlpha;
            }
            // 开关缩放动画（0.85 ↔ 1.0，创建弹出/关闭收缩）
            if (w->animScale < w->animTarget) {
                w->animScale += ANIM_SCALE_SPEED * dt;
                if (w->animScale > w->animTarget) w->animScale = w->animTarget;
            } else if (w->animScale > w->animTarget) {
                w->animScale -= ANIM_SCALE_SPEED * dt;
                if (w->animScale < w->animTarget) w->animScale = w->animTarget;
            }
            // ---- 悬浮球闲置半隐藏（对照参考 ui_input.cpp UpdateFloatBallIdle L235-256） ----
            // 球停在屏幕边缘区（5%）静止 3 秒 → 半隐藏：球心完全推出屏外
            // 只露一半、透明度降半；一旦离开边缘区重新计时
            FloatBallState& b = w->ball;
            if (!b.active || b.dragging || b.hidden) continue;
            float W = (float)g_uiCtx.winW, H = (float)g_uiCtx.winH;
            bool atEdge = b.x < W * 0.05f || b.x > W * 0.95f ||
                          b.y < H * 0.05f || b.y > H * 0.95f;
            if (!atEdge) { b.idleTime = 0; continue; }
            b.idleTime += dt;
            if (b.idleTime >= 3.0f) {
                b.hidden = true;
                b.alpha = 0.5f;
                if (b.x < W * 0.05f) b.x = 0;
                else if (b.x > W * 0.95f) b.x = W;
                if (b.y < H * 0.05f) b.y = 0;
                else if (b.y > H * 0.95f) b.y = H;
                w->syncBallRel(W, H);   // 相对坐标回写（球位记忆保持单源）
            }
        }
}

void LayerStack::flushDisposed() {
    // 帧末安全点统一物理删除（规范 §四.4：从不在遍历/回调中途删除）
    for (auto& L : layers_) {
        for (size_t i = 0; i < L.windows.size();) {
            WindowInstance* w = L.windows[i].get();
            if (w->disposed && w->alpha < 0.001f) {
                g_regions.removeWindow(w->id);  // 同步清理区域系统滚动状态
                g_dropdowns.removeWindow(w->id); // 同步清理下拉系统展开/滚动状态
                g_splitters.removeWindow(w->id); // 同步清理分割器系统拖拽状态
                g_sandboxes.removeWindow(w->id); // 同步清理沙盘系统 zoom/pan 状态
                L.windows.erase(L.windows.begin() + i);
            } else {
                i++;
            }
        }
    }
}

} // namespace ui
