// LayerStack_Layout.cpp：布局记忆（saveLayout / loadLayout）与窗口整理（tileWindows / cascadeWindows）
// 从 LayerStack.cpp 拆出（P1 行数上限 ≤1000）；实现属 LayerStack 系统层，调用方不变。
#include "LayerStack.h"
#include "UiContext.h"
#include "WindowConfig.h"
#include "core/Assets.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace ui {


// ============================================================
// 布局记忆（layout.json：窗口位置/尺寸/置顶/固定/折叠/球态跨重启保留）
// ============================================================
bool LayerStack::saveLayout(const char* path) {
    nlohmann::json wins = nlohmann::json::array();
    for (WindowInstance* w : allWindows()) {
        const WindowConfig* cfg = w->config();
        if (!cfg) continue;
        // 模态/警告窗不入档：重启弹回模态体验差，只记忆工具窗
        if (w->isModal() || cfg->layer == LAYER_GLOBAL) continue;
        nlohmann::json j;
        // 落盘前 clamp 到屏幕内（防异常几何写入档案：恢复后窗口超出屏幕、
        // 关闭按钮跑到屏外点不到——远程桌面分辨率切换可能产生超屏几何）
        float W = (float)g_uiCtx.winW, H = (float)g_uiCtx.winH;
        float sw = std::min(w->w, W), sh = std::min(w->h, H);
        float sx = std::min(std::max(w->x, 0.0f), W - 40.0f);
        float sy = std::min(std::max(w->y, 0.0f), H - 40.0f);
        j["id"] = cfg->id;
        j["x"] = sx;  j["y"] = sy;
        j["w"] = sw;  j["h"] = sh;
        // 逻辑尺寸（新字段）：恢复时按它乘当前 scale，缩放档变化/顶屏压过都
        // 不会把压扁后的像素当成用户尺寸（旧档没有 → 用像素/当前 scale 回推）
        const float sc = g_uiCtx.scale > 0.0001f ? g_uiCtx.scale : 1.0f;
        j["lw"] = (w->baseW > 0.0f) ? w->baseW : sw / sc;
        j["lh"] = (w->baseH > 0.0f) ? w->baseH : sh / sc;
        // 相对坐标随档（相对窗口的定位单源；FREE 旧路径窗口仅用像素字段）
        j["rx"] = w->relX;  j["ry"] = w->relY;
        j["topmost"] = w->topmost;
        j["fixedSize"] = w->fixedSize;
        j["collapsed"] = w->collapsed;
        j["ball"] = w->ball.active;
        if (w->ball.active) {
            j["bx"] = w->ball.x; j["by"] = w->ball.y;
            j["brx"] = w->relBx; j["bry"] = w->relBy;
        }
        wins.push_back(j);
    }
    nlohmann::json root;
    root["winW"] = g_uiCtx.winW;   // 保存时屏幕尺寸（恢复时映射到当前屏幕）
    root["winH"] = g_uiCtx.winH;
    root["windows"] = wins;
    return writeFileUtf8(path, root.dump(2));   // UTF-8 IO 单源
}

int LayerStack::loadLayout(const char* path, float curW, float curH) {
    std::string text;
    if (!readFileUtf8(path, text)) return -1;   // UTF-8 IO 单源
    nlohmann::json root;
    try { root = nlohmann::json::parse(text); } catch (...) { return -1; }
    if (!root.contains("windows") || !root["windows"].is_array()) return -1;
    float savedW = root.value("winW", curW);
    float savedH = root.value("winH", curH);
    float scale = g_uiCtx.scale;
    int restored = 0;
    for (auto& j : root["windows"]) {
        std::string id = j.value("id", "");
        int idx = FindWindowConfigIndex(id.c_str());
        const WindowConfig* cfg = FindWindowConfigByIndex(idx);
        if (!cfg) continue;  // 配置表已改名/删除的条目跳过
        int wid = createWindowByIndex(idx);
        WindowInstance* w = findWindow(wid);
        if (!w) continue;
        // 直接写几何（跳过级联偏移），clamp 到配置最小尺寸；
        // 上限 clamp 到当前屏幕（异常大几何落盘后恢复不至于关不掉）
        w->w = std::max(j.value("w", cfg->defaultW * scale), cfg->minW * scale);
        w->h = std::max(j.value("h", cfg->defaultH * scale), cfg->minH * scale);
        w->w = std::min(w->w, curW);
        w->h = std::min(w->h, curH);
        // 逻辑尺寸恢复（新档 lw/lh；旧档没有 → 像素 / 当前 scale 回推）。
        // 之后缩放档来回切换都按 base × scale 重算，尺寸与比例稳定。
        w->baseW = std::max(j.value("lw", w->w / scale), cfg->minW);
        w->baseH = std::max(j.value("lh", w->h / scale), cfg->minH);
        // 位置：确保标题栏可见（至少 40px 在屏幕内，完全屏外拉回左上）
        w->x = j.value("x", 120.0f * scale);
        w->y = j.value("y", 80.0f * scale);
        const float margin = toPx(kLayerEdgeMargin, scale).v;   // Dp→Px 唯一换算
        if (w->x > curW - margin) w->x = std::max(0.0f, curW - margin);
        if (w->y > curH - margin) w->y = std::max(0.0f, curH - margin);
        if (w->x + w->w < margin) w->x = 0.0f;
        if (w->y + w->h < margin) w->y = 0.0f;
        w->topmost = j.value("topmost", false);
        w->fixedSize = j.value("fixedSize", false);
        w->collapsed = j.value("collapsed", false);
        if (j.value("ball", false)) {
            w->ball.active = true;
            w->ball.x = j.value("bx", w->x);
            w->ball.y = j.value("by", w->y);
            w->ball.r = FloatBallState::kBaseR * scale;
        }
        // 相对坐标恢复（单源）：档案有 rx/ry 直接用；旧档案无则由像素派生。
        // 相对窗口最终位置由末尾 rescale→applyAnchor 按当前屏幕重排（像素
        // 字段仅 FREE 旧路径消费）
        if (w->anchor != ANCHOR_FREE) {
            w->relX = std::min(std::max(j.value("rx", w->x / curW), 0.0f), 1.0f);
            w->relY = std::min(std::max(j.value("ry", w->y / curH), 0.0f), 1.0f);
            if (j.value("ball", false)) {
                w->relBx = std::min(std::max(j.value("brx", w->ball.x / curW), 0.0f), 1.0f);
                w->relBy = std::min(std::max(j.value("bry", w->ball.y / curH), 0.0f), 1.0f);
            }
        }
        restored++;
    }
    if (restored > 0) {
        // 旧屏幕坐标 → 当前屏幕映射 + 屏幕内 clamp（复用 rescale：
        // scale 不变只做位置映射，悬浮球同步 clamp）
        rescale(scale, scale, savedW, savedH, curW, curH);
    }
    return restored;
}

void LayerStack::tileWindows(float screenW, float screenH) {
    // 参与整理：可见非球态面板窗（球态保持原位不折腾）
    std::vector<WindowInstance*> wins;
    for (WindowInstance* w : allWindows())
        if (w->visible && !w->ball.active) wins.push_back(w);
    if (wins.empty()) return;
    int n = (int)wins.size();
    int cols = (int)std::ceil(std::sqrt((float)n));
    int rows = (int)std::ceil((float)n / (float)cols);
    float scale = g_uiCtx.scale;
    float gap = 8.0f * scale;
    float cw = (screenW - gap * (cols + 1)) / cols;
    float ch = (screenH - gap * (rows + 1)) / rows;
    for (int i = 0; i < n; i++) {
        WindowInstance* w = wins[i];
        if (w->isFullscreen()) continue;
        const WindowConfig* cfg = w->config();
        // 尺寸压入格子（clamp 配置最小尺寸，极小屏可能溢出格子属最佳努力）
        w->w = cw;
        w->h = ch;
        if (cfg) {
            w->w = std::max(w->w, cfg->minW * scale);
            w->h = std::max(w->h, cfg->minH * scale);
        }
        // 整理结果 = 用户尺寸：逻辑尺寸同步（下次缩放档变化按它重算）
        w->baseW = w->w / scale;
        w->baseH = w->h / scale;
        w->x = gap + (float)(i % cols) * (cw + gap);
        w->y = gap + (float)(i / cols) * (ch + gap);
        w->syncRel(screenW, screenH);   // 整理结果回写相对坐标（rel 为单源）
    }
}

void LayerStack::cascadeWindows(float screenW, float screenH) {
    std::vector<WindowInstance*> wins;
    for (WindowInstance* w : allWindows())
        if (w->visible && !w->ball.active) wins.push_back(w);
    if (wins.empty()) return;
    float scale = g_uiCtx.scale;
    for (size_t i = 0; i < wins.size(); i++) {
        WindowInstance* w = wins[i];
        if (w->isFullscreen()) continue;
        const WindowConfig* cfg = w->config();
        // 层叠语义：恢复默认尺寸 + 从左上角阶梯偏移（同 placeWindow 偏移规则）
        if (cfg) {
            w->w = cfg->defaultW * scale;
            w->h = cfg->defaultH * scale;
            w->baseW = cfg->defaultW;   // 逻辑尺寸跟着回默认（缩放档变化按它重算）
            w->baseH = cfg->defaultH;
        }
        const float off = (float)(i % 8) * toPx(kLayerCascadeStep, scale).v;   // Dp→Px
        w->x = toPx(kLayerEdgeMargin, scale).v + off;
        w->y = toPx(kLayerEdgeMargin, scale).v + off;
        w->x = std::min(w->x, std::max(0.0f, screenW - w->w));
        w->y = std::min(w->y, std::max(0.0f, screenH - w->h));
        w->syncRel(screenW, screenH);   // 层叠结果回写相对坐标（rel 为单源）
    }
}

} // namespace ui
