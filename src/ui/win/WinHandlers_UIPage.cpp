// 运行时页面窗（handler_ui_page）—— 脚本层 ui.page(id) 打开的「页面表驱动」窗口
//
// 2026-12-02 阶段 7 返修（按用户口径：像背包 inv 那样直接画 UI，不套系统底）：
//   · 窗口本身 WIN_TRANSPARENT + 无标题栏（见 WindowConfig.h）：
//     系统不画阴影/底板/标题栏/边框，页面表里有什么元素就画什么，不额外铺底。
//   · 参照系 = 窗口内容区本身：相对坐标按内容区宽、高各自的比例换算，
//     尺寸按 min(宽比例, 高比例) 等比缩放（与编辑器 wiArtScale 同一口径，不拉扁）。
//     绝对坐标（posMode=1）仍按 1 逻辑像素，不缩放。
//   · 世界原点 = 内容区中心 (0,0)，worldScale = 1（1 世界单位 = 1 逻辑像素）。
//   · 窗口打开时按页面表 size 的宽高比，在屏幕可用区内尽量大，不再固定 960×540
//     把一张 1920×1080 的页面整体缩小一半。
//
// 同源口径（不另写一套）：
//   · 布局：wiLayoutResolve（编辑器/运行时同一个解算入口）
//   · 绘制：wiDrawLayerContent（编辑器/运行时同一个「画什么」）
//   · 命中：从最后画（最上面）的元素往前找，凸四边形内测；onClick 元素派发事件名，
//     winbtns 控件走内部按钮命中（✕/close 关闭本窗，复用 wctl::winBtnsParse/Rects 布局单源）。
#include "WinHandlers.h"
#include "core/Diag.h"
#include "WindowConfig.h"
#include "WindowButtons.h"
#include "SandboxSystem.h"
#include "WinHandlers_ModPage.h"   // WILayer / 加载器 / 解算（仅本模块内部用）
#include "UiContext.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace ui {
namespace uipage {

// 一扇窗一份状态（红线：窗口私有状态跟窗口走，不用全局缓存）
struct State {
    std::string pageId;
    bool loaded = false;                     // 首次渲染时装载一次
    bool ok = false;
    std::string err;
    std::vector<modpage::State::WILayer> layers;   // 原始树
    modpage::State layout;                   // 解算副本（wiLayers 填同一份）
    int pw = 1920, ph = 1080;                // 页面画布尺寸（运行时按它等比缩放）
    int fit = 0;                             // 页级布局适配：0 等比留白 / 1 贴边重排
    std::vector<modpage::State::WILayer> srcLayers;   // 内存态演示：直接用这份，不读磁盘
    int sw = 0, sh = 0;                      // 内存态的设计画幅（开窗比例用）
    SandboxHandle view;                      // 上一帧的「内容区 → 页面」视图（点击命中用）
    bool viewValid = false;
    bool tested = false;                     // VX_PAGETEST 只跑一次
    bool isDemo() const { return !srcLayers.empty(); }   // 编辑器「演示」：内存层表整页预览
};

// 打开前放目标页 id：换页后新 State 的 ensureLoaded 从这里取
static std::string g_openPageId;
// onClick 事件名的唯一出口（宿主在启动时绑定到脚本层）
static std::function<void(const char*)> g_sink;

// 无标题栏：内容区 = 整个窗口（系统不画 chrome，页面元素铺满整窗）
Rect contentRect(const WindowInstance& win) {
    return Rect(Vec2(win.x, win.y), Vec2(win.w, win.h));
}

// 页面装载（只做一次）：同一个 loadPageLua；先玩家目录，缺失回落项目示例。
void ensureLoaded(State& p) {
    if (p.loaded) return;
    p.loaded = true;
    // 编辑器「演示」：内存层表优先（含未保存改动），不落盘、不读磁盘
    if (!p.srcLayers.empty()) {
        p.pageId = "(demo)";
        p.layers = p.srcLayers;
        p.pw = (p.sw > 0) ? p.sw : 1920;
        p.ph = (p.sh > 0) ? p.sh : 1080;
        p.layout.wiLayers = p.layers;
        p.layout.wiGiz = 0;
        p.ok = true;
        UI_LOG_INFO("[uipage] demo load ok layers=%d size=%dx%d",
                    (int)p.layout.wiLayers.size(), p.pw, p.ph);
        return;
    }
    if (p.pageId.empty()) {
        p.pageId = g_openPageId;
        g_openPageId.clear();
    }
    if (p.pageId.empty()) { p.err = "page id 为空"; return; }
    int w = 0, h = 0, fit = 0;
    if (!modpage::loadPageWithFallback(p.pageId, p.layers, w, h, p.err, &fit)) {
        UI_LOG_WARN("[uipage] load fail id=%s err=%s", p.pageId.c_str(), p.err.c_str());
        return;
    }
    p.pw = (w > 0) ? w : 1920;
    p.ph = (h > 0) ? h : 1080;
    p.fit = fit;
    p.layout.wiLayers = p.layers;
    p.layout.wiGiz = 0;                      // 运行时不是编辑态
    p.ok = true;
    UI_LOG_INFO("[uipage] load ok id=%s layers=%d size=%dx%d",
                p.pageId.c_str(), (int)p.layout.wiLayers.size(), p.pw, p.ph);
}

// 运行时视图：画布 = 页面设计画幅；内容区只决定等比缩放（取小、居中、不拉扁）。
// 与编辑器「画布 fit 进显示区」同一条公式 ⇒ 编辑里摆的 = 运行时画出来的。
SandboxHandle boardHandle(const Rect& body, const Vec2& artSz) {
    return g_sandboxes.makeFitView(body, artSz);
}

// 点在凸四边形内（四边叉积同号）；旋转/翻转后仍成立
bool pointInQuad(const Vec2& m, const Vec2 q[4]) {
    const float s0 = (q[1].x - q[0].x) * (m.y - q[0].y) -
                     (q[1].y - q[0].y) * (m.x - q[0].x);
    bool inside = true;
    for (int i = 0; i < 4 && inside; i++) {
        const Vec2& A = q[i];
        const Vec2& B = q[(i + 1) & 3];
        const float cr = (B.x - A.x) * (m.y - A.y) - (B.y - A.y) * (m.x - A.x);
        if ((cr > 0.0f) != (s0 > 0.0f)) inside = false;
    }
    return inside;
}

// 命中：最上面（最后画）的 onClick 元素优先；坐标一律走同一个视图
bool hitTest(const State& p, const SandboxHandle& h, const Vec2& m, std::string& eventOut) {
    for (int i = (int)p.layout.wiLayers.size() - 1; i >= 0; i--) {
        const modpage::State::WILayer& L = p.layout.wiLayers[(size_t)i];
        if (!L.visible || L.onClick.empty()) continue;
        Vec2 qw[4]; modpage::wiLayerCornersW(L, qw);
        Vec2 q[4];
        for (int c = 0; c < 4; c++) q[c] = g_sandboxes.worldToScreen(h, qw[c]);
        if (pointInQuad(m, q)) { eventOut = L.onClick; return true; }
    }
    return false;
}

// 命中元素：从最上层（最后画）往前找「可见且可交互」的元素——
// 有 onClick 的普通元素，或 winbtns 控件（其内部按钮另走 hitWinBtnKey）。
const modpage::State::WILayer* hitLayer(const State& p, const SandboxHandle& h, const Vec2& m) {
    for (int i = (int)p.layout.wiLayers.size() - 1; i >= 0; i--) {
        const modpage::State::WILayer& L = p.layout.wiLayers[(size_t)i];
        if (!L.visible) continue;
        const bool interactive = !L.onClick.empty() || L.tpl == wctl::CTL_WINBTNS ||
                                 L.tpl == wctl::CTL_OPTION_SWITCH;
        if (!interactive) continue;
        Vec2 qw[4]; modpage::wiLayerCornersW(L, qw);
        Vec2 q[4];
        for (int c = 0; c < 4; c++) q[c] = g_sandboxes.worldToScreen(h, qw[c]);
        if (pointInQuad(m, q)) return &L;
    }
    return nullptr;
}

// winbtns 控件内部按钮命中：返回命中的按钮键（close/min/max；空 = 自定义；"" = 没点中）。
// 按钮解析 / 固定排序 / 排布复用 wctl::winBtnsParse + wctl::winBtnsRects（与绘制同一份布局），
// 不许在这里再算一遍按钮位置。
std::string hitWinBtnKey(const modpage::State::WILayer& L, const SandboxHandle& h, const Vec2& m) {
    Vec2 qw[4]; modpage::wiLayerCornersW(L, qw);
    Vec2 q[4];
    for (int c = 0; c < 4; c++) q[c] = g_sandboxes.worldToScreen(h, qw[c]);
    // 沿两条边投影出块内归一化位置（旋转/翻折也对）——与编辑器 hoverN 同一算法
    const Vec2 e1(q[1].x - q[0].x, q[1].y - q[0].y);
    const Vec2 e2(q[3].x - q[0].x, q[3].y - q[0].y);
    const Vec2 d(m.x - q[0].x, m.y - q[0].y);
    const float l1 = std::max(1e-6f, e1.x * e1.x + e1.y * e1.y);
    const float l2 = std::max(1e-6f, e2.x * e2.x + e2.y * e2.y);
    const float tu = (d.x * e1.x + d.y * e1.y) / l1;
    const float tv = (d.x * e2.x + d.y * e2.y) / l2;
    // 按钮列表：从元素参数袋读 P_WB_BTNS（与绘制侧装填同一份）
    std::vector<std::string> wbItems;
    std::vector<const char*> wbPtrs;
    if (const std::string* bs = L.ctlParams.str(wctl::P_WB_BTNS))
        wctl::splitList(*bs, wbItems, false);
    for (auto& s2 : wbItems) wbPtrs.push_back(s2.c_str());
    wctl::CtlSpec spec;
    spec.btnItems = wbPtrs.empty() ? nullptr : wbPtrs.data();
    spec.btnN     = (int)wbPtrs.size();
    std::vector<wctl::WinBtnDef> btns;
    const int nb = wctl::winBtnsParse(spec, btns);
    if (nb <= 0) return std::string();
    // 局部坐标：原点 = 元素中心，尺寸 = 元素世界尺寸（与绘制 spec.size 同源）
    const float ew = std::max(1.0f, L.res.w);
    const float eh = std::max(1.0f, L.res.h);
    const Rect box(Vec2(-ew * 0.5f, -eh * 0.5f), Vec2(ew, eh));
    std::vector<Rect> rts((size_t)nb);
    wctl::winBtnsRects(box, nb, rts.data());
    const float lx = (tu - 0.5f) * ew;
    const float ly = (tv - 0.5f) * eh;
    for (int i = 0; i < nb; i++) {
        const Rect& r = rts[(size_t)i];
        if (lx >= r.pos.x && lx <= r.pos.x + r.size.x &&
            ly >= r.pos.y && ly <= r.pos.y + r.size.y)
            return btns[(size_t)i].key;
    }
    return std::string();
}

// 选项切换器点击分区：-1 左按钮 / +1 右按钮 / 0 值区（不切换）。
// 分区比例与 ControlDraw::b24 的布局同一公式（按钮宽 = min(高×1.1, 宽×0.20)）。
int hitOptionSwitchDir(const modpage::State::WILayer& L, const SandboxHandle& h, const Vec2& m) {
    Vec2 qw[4]; modpage::wiLayerCornersW(L, qw);
    Vec2 q[4];
    for (int c = 0; c < 4; c++) q[c] = g_sandboxes.worldToScreen(h, qw[c]);
    const Vec2 e1(q[1].x - q[0].x, q[1].y - q[0].y);
    const Vec2 e2(q[3].x - q[0].x, q[3].y - q[0].y);
    const Vec2 d(m.x - q[0].x, m.y - q[0].y);
    const float l1 = std::max(1e-6f, e1.x * e1.x + e1.y * e1.y);
    const float tu = (d.x * e1.x + d.y * e1.y) / l1;
    const float ew = std::max(1.0f, L.res.w);
    const float eh = std::max(1.0f, L.res.h);
    const float bw = std::min(eh * 1.1f, ew * 0.20f);
    if (tu <= bw / ew) return -1;
    if (tu >= 1.0f - bw / ew) return 1;
    return 0;
}
// 页面里是否存在「启用中的关闭钮」：决定关闭方式——有 → 只能点它；没有 → 点屏幕关。
// 判定与绘制/命中同源：同一份 winBtnsParse（禁用项会被去掉，故不在列表里）。
bool pageHasCloseBtn(const State& p) {
    for (const auto& L : p.layout.wiLayers) {
        if (!L.visible || L.tpl != wctl::CTL_WINBTNS) continue;
        std::vector<std::string> items;
        std::vector<const char*> ptrs;
        if (const std::string* bs = L.ctlParams.str(wctl::P_WB_BTNS))
            wctl::splitList(*bs, items, false);
        for (auto& s2 : items) ptrs.push_back(s2.c_str());
        wctl::CtlSpec spec;
        spec.btnItems = ptrs.empty() ? nullptr : ptrs.data();
        spec.btnN     = (int)ptrs.size();
        std::vector<wctl::WinBtnDef> btns;
        const int nb = wctl::winBtnsParse(spec, btns);
        for (int i = 0; i < nb; i++)
            if (btns[(size_t)i].key == "close") return true;
    }
    return false;
}

}  // namespace uipage

// ============================================================
// 对外入口
// ============================================================
// 开/复活唯一那扇 ui_page 窗并按设计画幅定尺寸 —— 只有这一份实现。
// 先 reset 模块状态，再由渲染期 ensureLoaded 重新装载（页 id 或内存层表）。
static int openSizedPageWindow(float pw, float ph) {
    const int ci = FindWindowConfigIndex("ui_page");
    if (ci < 0) return -1;
    const WindowConfig* cfg = FindWindowConfigByIndex(ci);
    const int wid = g_layerStack.createWindowByIndex(ci);
    WindowInstance* win = g_layerStack.findWindow(wid);
    if (!win) return -1;
    win->userData.reset();

    // 窗口尺寸 = 设计宽高比在屏幕可用区内尽量大（不放大于设计尺寸）。
    // 留边比例与编辑器布局页画板 fit 的 0.92 同口径（四周各留 4%）。
    const float maxW = (float)g_uiCtx.winW * 0.92f;
    const float maxH = (float)g_uiCtx.winH * 0.92f;
    const float k = std::min(std::min(maxW / pw, maxH / ph), 1.0f);
    const float minW = cfg ? cfg->minW : 320.0f;
    const float minH = cfg ? cfg->minH : 240.0f;
    win->w = std::max(minW, pw * k);
    win->h = std::max(minH, ph * k);
    win->applyAnchor((float)g_uiCtx.winW, (float)g_uiCtx.winH);
    UI_LOG_INFO("[uipage] open win=%d xy=%.0f,%.0f wh=%.0fx%.0f anchor=%d winWxH=%.0fx%.0f k=%.3f",
                wid, win->x, win->y, win->w, win->h, win->anchor,
                (float)g_uiCtx.winW, (float)g_uiCtx.winH, k);
    return wid;
}

void openPageWindow(const std::string& pageId) {
    if (pageId.empty()) return;

    // 窗口形状恒 16:9（1920×1080 那块的等比窗口）：画布焊死 16:9 之后，
    // 老档里存过 4:3 / 21:9 尺寸的页也按 16:9 开窗，免得预览窗口和排版对不上。
    std::vector<modpage::State::WILayer> tmp;
    int w = 0, h = 0; std::string err;
    const std::string path = modpage::pageLuaPath(pageId);
    if (!loadPageLua(path, tmp, w, h, err))
        loadPageLua("assets/ui/pages/" + pageId + ".lua", tmp, w, h, err);
    const float pw = (float)modpage::kWIEditArtW, ph = (float)modpage::kWIEditArtH;

    uipage::g_openPageId = pageId;

    // 单例复用：ui_page 无 WIN_MULTI_INSTANCE，createWindowByIndex 会复活已有（含淡出中）
    // 实例。换页时重置模块状态，让 ensureLoaded 重新装载新页。
    openSizedPageWindow(pw, ph);
}

// 编辑器「演示」入口：把当前页的内存层表直接交给 ui_page 预览（不保存、不读磁盘）。
// 关闭规则随 ui_page 配置：页面自己有 winbtns 且 close 显示 → 点关闭钮；
// 没有 → 点窗外（CLOSE_OUTSIDE_CLICK）。
namespace modpage {
void openLayersWindow(const std::vector<State::WILayer>& layers, int designW, int designH) {
    if (layers.empty()) return;
    // designW/H = 「演示窗口比例」那一档的画布（16:9 档 = 1920×1080，与编辑画布一致）。
    // 演示窗形状 = 画布比例（别比例真的开个那形状的窗），窗口大小仍装进屏幕可用区。
    const float pw = (float)(designW > 0 ? designW : 1920);
    const float ph = (float)(designH > 0 ? designH : 1080);
    uipage::g_openPageId.clear();          // 内存态：不吃上一个待开页 id
    const int wid = openSizedPageWindow(pw, ph);
    if (wid < 0) return;
    uipage::State& p = g_layerStack.findWindow(wid)->getState<uipage::State>();
    p.srcLayers = layers;
    p.sw = (int)pw;
    p.sh = (int)ph;
    UI_LOG_INFO("[uipage] demo queued win=%d layers=%d size=%.0fx%.0f",
                wid, (int)layers.size(), pw, ph);
}
}   // namespace modpage

void setPageEventSink(std::function<void(const char*)> sink) {
    uipage::g_sink = std::move(sink);
}

void renderUIPage(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    uipage::State& p = win.getState<uipage::State>();
    uipage::ensureLoaded(p);
    if (!p.ok) return;   // 装载失败已在 ensureLoaded 记一次 warn，渲染期不再刷屏
    const Rect body = uipage::contentRect(win);
    if (body.size.x < 40.0f || body.size.y < 30.0f) return;

    // 演示页：可选的全屏半透明遮罩（压暗当前底；默认关，设置窗「演示页」里开）
    if (p.isDemo()) {
        int dimOn = 0, blank = 0;
        if (modPageDemoView(&dimOn, &blank) && dimOn)
            drawRect(dev, body, Color(0.0f, 0.0f, 0.0f, 0.45f * alpha));
    }

    // 运行时 / 演示画布 = 这一页自己的画布尺寸（p.pw×p.ph）：
    //   正经页面存的就是 1920×1080；演示时则是「演示窗口比例」那一档的尺寸，
    //   这样别的比例才看得出效果（贴边的块真的贴到那个比例的边上）。
    // 窗口内容区只决定「等比 scale + 居中」：s = min(内容区 / 画布)，两轴同值。
    //
    // 【铁律】这里借用的两个全局量**必须原样还原**：画布尺寸 wiSetArtSize 与排版档 wiSetPageFit。
    //   以前只还原了画布、没还原排版档 —— 演示一次就把编辑器的「等比留白 / 贴边重排」
    //   换成这一页存档里的档，编辑器下一帧整套位置重算，整页乱掉（用户报的真 bug）。
    const int  savedFit = modpage::wiPageFitNow();
    const Vec2 savedArt = modpage::wiArtSizeNow();
    const Vec2 artSz((float)(p.pw > 0 ? p.pw : modpage::kWIEditArtW),
                     (float)(p.ph > 0 ? p.ph : modpage::kWIEditArtH));
    modpage::wiSetArtSize(artSz);
    modpage::wiSetPageFit(p.fit);           // 与编辑器同一档：这页怎么摆，运行时怎么算
    modpage::wiLayoutResolve(p.layout);
    SandboxHandle h = uipage::boardHandle(body, artSz);
    if (!h.valid) {
        modpage::wiSetPageFit(savedFit);
        modpage::wiSetArtSize(savedArt);
        return;
    }
    p.view = h;
    p.viewValid = true;

    for (const modpage::State::WILayer& L : p.layout.wiLayers) {
        if (!L.visible) continue;
        modpage::wiDrawLayerContent(dev, L, h, alpha, false);   // 与编辑器同一份绘制
    }
    modpage::wiSetPageFit(savedFit);
    modpage::wiSetArtSize(savedArt);

    // VX_PAGETEST：不点鼠标也能验证「装载 + 布局 + 命中 + 派发」全链
    if (!p.tested && ui::diag().pageTest) {
        p.tested = true;
        bool rectOk = true;
        for (const auto& L : p.layout.wiLayers) rectOk = rectOk && L.res.ok;
        // 拿第一枚带 onClick 的元素当靶：中心点必须命中它自己
        const modpage::State::WILayer* target = nullptr;
        for (const auto& L : p.layout.wiLayers)
            if (L.visible && !L.onClick.empty()) { target = &L; break; }
        const Vec2 mid = target
            ? g_sandboxes.worldToScreen(h, modpage::wiLayerCtr(*target))
            : Vec2(body.pos.x + body.size.x * 0.5f, body.pos.y + body.size.y * 0.5f);
        std::string ev;
        const bool hit = uipage::hitTest(p, h, mid, ev);
        const bool same = target && ev == target->onClick;
        UI_LOG_INFO("[uipage] selftest layers=%d size=%dx%d resOk=%d target=%s hit=%d event=%s",
                    (int)p.layout.wiLayers.size(), p.pw, p.ph, (int)rectOk,
                    target ? target->onClick.c_str() : "-", (int)hit, hit ? ev.c_str() : "-");
        if (hit && uipage::g_sink) uipage::g_sink(ev.c_str());
        UI_LOG_INFO("[uipage] selftest %s",
                    (rectOk && target && hit && same) ? "PASS" : "FAIL");
    }
}

bool clickUIPage(WindowInstance& win, const Vec2& m) {
    uipage::State& p = win.getState<uipage::State>();
    uipage::ensureLoaded(p);
    if (!p.ok) return true;                     // 页没载上也不能把点击漏到下层
    const Rect body = uipage::contentRect(win);
    if (!body.contains(m)) return false;        // 窗外交给系统（点窗外关闭由关闭策略处理）
    if (!p.viewValid) return true;              // 还没画过一帧：窗口内先吃掉
    const modpage::State::WILayer* hit = uipage::hitLayer(p, p.view, m);
    bool consumed = false;                      // 这一下是否被「按钮/可交互元素」消费
    if (hit) {
        // winbtns 控件：先判内部按钮；✕（close）直接关闭本页面窗，min/max 暂不动作
        if (hit->tpl == wctl::CTL_WINBTNS) {
            const std::string key = uipage::hitWinBtnKey(*hit, p.view, m);
            if (key == "close") {
                UI_LOG_INFO("[uipage] winbtn close -> close page window");
                g_layerStack.closeWindow(win.id);
            }
            if (!key.empty()) consumed = true;
        } else if (hit->tpl == wctl::CTL_OPTION_SWITCH) {
            // 选项切换器：点左右按钮循环切选项（首尾回绕走 wctl::optionCycleIndex），写回本层参数
            const int dir = uipage::hitOptionSwitchDir(*hit, p.view, m);
            if (dir != 0) {
                const int li = (int)(hit - &p.layout.wiLayers[0]);
                if (li >= 0 && li < (int)p.layout.wiLayers.size()) {
                    modpage::State::WILayer& Lw = p.layout.wiLayers[(size_t)li];
                    std::vector<std::string> opts;
                    if (const std::string* os = Lw.ctlParams.str(wctl::P_OPTS))
                        wctl::splitList(*os, opts, false);
                    const int n = (int)opts.size();
                    if (n > 0) {
                        int cur = (int)Lw.ctlParams.num(wctl::P_IDX, (float)Lw.wIdx);
                        const int next = wctl::optionCycleIndex(cur, n, dir);
                        Lw.wIdx = next;
                        Lw.ctlParams.setNum(wctl::P_IDX, (float)next);
                        if (!Lw.onClick.empty() && uipage::g_sink) uipage::g_sink(Lw.onClick.c_str());
                    }
                }
            }
            consumed = true;
        } else if (!hit->onClick.empty()) {
            UI_LOG_INFO("[uipage] click %s", hit->onClick.c_str());
            if (uipage::g_sink) uipage::g_sink(hit->onClick.c_str());
            consumed = true;
        }
    }
    // 空白点击：演示页按「设置→演示页→点空白三档」；三档的前提是页面配了启用中的关闭钮，
    // 没配一律点空白关闭（不许出现关不掉的窗）。非演示的页面窗维持原口径。
    if (!consumed) {
        int blankMode = 0;
        if (p.isDemo()) {
            int dimOn = 0, blank = 0;
            const bool cfgOk = modPageDemoView(&dimOn, &blank);
            const bool hasClose = uipage::pageHasCloseBtn(p);
            blankMode = (cfgOk && hasClose) ? blank : 0;
        }
        if (blankMode == 0) {
            UI_LOG_INFO("[uipage] blank click -> close (mode=0 demo=%d)", (int)p.isDemo());
            g_layerStack.closeWindow(win.id);
        }
    }
    return true;                                // 窗内点击一律吃掉
}

void hoverUIPage(WindowInstance& win, const Vec2& m) {
    (void)win; (void)m;   // 运行时页面不做悬停高亮（控件自己的 hover 由编辑器演示态负责）
}

}  // namespace ui
