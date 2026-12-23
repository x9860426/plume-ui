// Screen 骨架 · 底页 Space（配置表驱动：「模拟底」= 分割区里跑一份独立 AppContent）
//
// 机制（不是演示，通用）：
//   · AppContent 注册表（registerBuiltinAppContents 里的 "main" / "screen_demo" / "ime_test" …）
//     每个底页 → 屏幕系统 registerAppContentSpaces() 自动登记一个 Space：id = appContentSpaceId(底页名)
//       （="app." + 底页名，例：main → "app.main"）。
//   · 任何 Area 的 spaceType 填这个 id，该区就是「一个缩小版窗口」：里面跑一份独立 AppContent（底页）。
//     不重写底页：子窗是 AppWindow::createEmbedded() 造的轻量 AppWindow（不建平台窗口 / 设备 / 字体），
//     复用同一份 AppContent handler（init/update/render/resize/shutdown），每区各一份内容状态。
//   · 悬浮窗不嵌套：底页里 openWindow（g_winMgr.openWindow）直接转给宿主窗口的悬浮窗层
//     （appEmbeddedOpenWindow）—— 开出来就是真悬浮窗：全窗居中 / 最上层 / 自由拖 / 宿主输入路由。
//   · 每区独立实例（SpaceType.shared=false）：状态互不串（每区自己的 ctx / contentData / 区域滚动 / 输入）。
//   · 画法：子窗按 0..w × 0..h 本地坐标画 → 本 Space 用「顶点投影（平移）+ 页面逆单应（平移）+ 裁剪偏移」
//     把整份内容平移进 Area.content 的屏幕矩形（RenderDevice 的三个系统入口）。
//   · 交互：宿主 Screen 的指针派发（click / release / wheel）照旧命中本区 →
//     本 Space 每帧（SpaceType::tick，screenUpdate 尾）把宿主输入换成本地坐标 Input（触屏来源 / 双指手势 /
//     右键中键 / 字符流照实透传）→ 子窗 winMgr.handleInput → content->update → 悬停 / 按钮 / 滚动容器
//     / 文本输入都按子窗本地坐标正常识别。
//   · 未做（子窗不跑）：键盘焦点链（宿主键盘不走子窗）、IME 组合串、窗口级快捷键。
#include "BuiltinSpaces.h"
#include "Screen.h"
#include "../win/UiEngineContext.h"
#include "../../app/AppWindow.h"
#include "../../app/AppContent.h"
#include "../../core/Input.h"
#include "../../core/Event.h"
#include "../../core/Log.h"
#include "../../render/RenderDevice.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace ui {
namespace screen {
namespace {

constexpr char kAppPrefix[] = "app.";
constexpr size_t kAppPrefixLen = sizeof(kAppPrefix) - 1;

struct AppContentSpaceState {
    AppWindow* sub = nullptr;    // 嵌入子窗口（「模拟底」）
    Input in;                    // 每帧合成给子窗的输入（本地坐标：宿主鼠标 - Area.content.pos）
    int   w = 0, h = 0;          // 子窗逻辑尺寸（= Area.content 取整，变化即 resize）
    float dx = 0.0f, dy = 0.0f;  // 本帧平移量（= Area.content.pos；顶点投影钩子用）
    float wheel = 0.0f;          // 本帧 wheel 回调暂存的滚轮增量 → tick 里合成 MouseWheel
    bool  downPending = false;   // 本帧 click 回调：合成 MouseDown
    bool  upPending = false;     // 本帧 release 回调：合成 MouseUp
    float dt = 0.0f;             // 最近一帧帧步长（render 给子窗 winMgr.frame 用）
};

// 作用域：把 currentApp 切到子窗（g_uiCtx / g_layerStack 等宏走子窗自己那套），离开自动还原
struct SubScope {
    AppWindow* prev;
    explicit SubScope(AppWindow* sub) : prev(currentApp()) { AppManager::setCurrent(sub); }
    ~SubScope() { AppManager::setCurrent(prev); }
};

// ---- 合成事件（子窗本地坐标）：合成事件只经这一组 helper 填字段 ----
void feedMouse(Input& in, EventKind kind, int button, const Vec2& pos, bool touch) {
    Event e;
    e.kind = kind;
    e.button = button;
    e.mouse = pos;
    e.touch = touch;
    in.apply(e);
}

void feedWheel(Input& in, float scroll, const Vec2& pos) {
    Event e;
    e.kind = EventKind::MouseWheel;
    e.wheel = scroll;
    e.mouse = pos;
    in.apply(e);
}

void feedTouchPan(Input& in, const Input& hostIn, const Vec2& pos) {
    Event e;
    e.kind = EventKind::TouchPan;
    e.mouse = pos;
    e.pan = hostIn.touchPan();
    e.pinch = hostIn.touchZoom();
    e.fingers = hostIn.touchFingers();
    e.touch = true;
    in.apply(e);
}

void feedChars(Input& in, const Input& hostIn) {
    for (unsigned int cp : hostIn.chars()) {
        Event e;
        e.kind = EventKind::Char;
        e.codepoint = cp;
        in.apply(e);
    }
}

// 平移投影：子窗本地坐标 → 屏幕坐标（screen = page + (dx,dy)）
void translateVerts(void* user, Vertex* verts, int count) {
    const AppContentSpaceState* st = static_cast<const AppContentSpaceState*>(user);
    const float dx = st->dx, dy = st->dy;
    for (int i = 0; i < count; ++i) {
        verts[i].pos.x += dx;
        verts[i].pos.y += dy;
    }
}

// 由 Space id（"app.<底页名>"）取底页名；不合前缀返回空串
std::string contentNameFromSpaceId(const std::string& spaceId) {
    if (spaceId.compare(0, kAppPrefixLen, kAppPrefix) != 0) return std::string();
    return spaceId.substr(kAppPrefixLen);
}

// 懒建 / 尺寸同步：Area.content 尺寸（layout 前为 0）有效时建子窗；尺寸变了先通知子窗 resize。
// 只在 tick（screenUpdate 内，非渲染期）调用——content init 会动 Screen 布局 API，渲染期被护栏拒绝。
AppWindow* ensureSub(Area& a, AppContentSpaceState& st) {
    const int w = std::max(1, (int)std::lround(a.content.size.x));
    const int h = std::max(1, (int)std::lround(a.content.size.y));
    if (st.w != w || st.h != h) {
        st.w = w;
        st.h = h;
        if (st.sub) {
            SubScope cur(st.sub);
            st.sub->setEmbeddedSize(w, h);
        }
    }
    if (!st.sub) {
        const std::string name = contentNameFromSpaceId(a.spaceType);
        if (name.empty()) return nullptr;
        st.sub = AppWindow::createEmbedded(currentApp(), name.c_str(), w, h);
        if (st.sub) {
            UI_LOG_INFO("[screen] app content space init: '%s' (content '%s') embedded %dx%d",
                        a.spaceType.c_str(), name.c_str(), w, h);
        }
    }
    return st.sub;
}

// 宿主输入 → 子窗本地 Input（每帧一次）。
//   blocked = 悬浮窗层盖住：不投新指针，只把指针移到窗外清 hover + 若还按着补一个抬起。
void applyHostInput(Area& a, AppContentSpaceState& st, AppWindow* sub, const Input& hostIn, bool blocked) {
    Input& in = st.in;
    in.beginFrame();
    const Vec2 local(hostIn.mouse().x - a.content.pos.x, hostIn.mouse().y - a.content.pos.y);
    const bool isTouch = hostIn.lastPointerWasTouch();   // 触屏来源照实透传（子窗触屏分支与真窗口同一口径）
    if (blocked) {
        feedMouse(in, EventKind::MouseMove, 0, Vec2(-1.0e6f, -1.0e6f), false);
        if (in.mouseDown(0)) feedMouse(in, EventKind::MouseUp, 0, local, isTouch);
        return;
    }
    feedMouse(in, EventKind::MouseMove, 0, local, isTouch);
    // 左键按下 / 抬起只认 Screen 派发到本区的 click / release（已排除分割线 / 选区域 / 悬浮窗层盖住）；
    // 拖拽期间「按着」由 Input 的 held 状态跨帧延续，不用每帧补发。
    if (st.downPending) feedMouse(in, EventKind::MouseDown, 0, local, isTouch);
    if (st.upPending) feedMouse(in, EventKind::MouseUp, 0, local, isTouch);
    // 右键 / 中键：宿主 Screen 不派发这两种键给 Space，落在本区内就照实投给子窗
    // （右键菜单 / 中键平移滚轮容器等与真窗口一致）
    for (int b = 1; b <= 2; ++b) {
        if (hostIn.mousePressed(b) && a.content.contains(hostIn.mouse()))
            feedMouse(in, EventKind::MouseDown, b, local, isTouch);
        if (hostIn.mouseReleased(b) && in.mouseDown(b))
            feedMouse(in, EventKind::MouseUp, b, local, isTouch);
    }
    if (st.wheel != 0.0f) feedWheel(in, st.wheel, local);
    if (hostIn.touchPanning()) feedTouchPan(in, hostIn, local);
    // 文本字符流：子窗自己的文本框有焦点才转（宿主 / 子窗不抢字）；点在本区外 → 子窗文本框让出焦点
    if (hostIn.mousePressed(0) && !st.downPending && sub->winMgr.textInput().hasFocus())
        sub->winMgr.textInput().blurAll();
    if (sub->winMgr.textInput().hasFocus()) feedChars(in, hostIn);
}

void* appContentInit(Area& a) {
    auto* st = new AppContentSpaceState();        // Space 私有状态（§6 允许：screen 系统实现内部）
    UI_LOG_INFO("[screen] app content space '%s' state created", a.spaceType.c_str());
    return st;
}

void appContentShutdown(Area& a, void* s) {
    (void)a;
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st) return;
    if (st->sub) AppWindow::destroyEmbedded(st->sub);
    delete st;
}

void appContentRender(Area& a, void* s, RenderDevice* dev) {
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st || !st->sub || !dev) return;   // 子窗只在 tick 里懒建（渲染期不许动 Screen 布局）
    AppWindow* sub = st->sub;
    SubScope cur(sub);

    // 子窗按 0..w × 0..h 本地坐标画 → 整体平移到 Area.content 的屏幕矩形：
    //   · SDF 图元：页面逆单应 page = screen - t（行主序 3×3）
    //   · 顶点（文字/图片/普通三角）：setVertexProjector 平移
    //   · 裁剪（RegionSystem 滚动容器按本地坐标设的裁剪矩形）：setScissorOffset 平移
    st->dx = a.content.pos.x;
    st->dy = a.content.pos.y;
    const float inv[9] = { 1.0f, 0.0f, -st->dx,
                           0.0f, 1.0f, -st->dy,
                           0.0f, 0.0f, 1.0f };
    dev->setVertexProjector(&translateVerts, st);
    dev->setPageTransform(true, inv);
    dev->setScissorOffset(st->dx, st->dy);

    if (sub->content() && sub->content()->render) sub->content()->render(sub, dev);
    // 子窗自己的悬浮窗层（正常已转宿主那层，这里空；万一子窗内还有自己的窗就叠在底上面——同一平移/裁剪内）
    if (!sub->layerStack.allWindows().empty()) sub->winMgr.frame(dev, st->dt);

    dev->setScissorOffset(0.0f, 0.0f);
    dev->setPageTransform(false, nullptr);
    dev->setVertexProjector(nullptr, nullptr);
}

void appContentTick(Area& a, void* s, Input& hostIn, float dt, bool blocked) {
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st) return;
    st->dt = dt;
    AppWindow* sub = ensureSub(a, *st);
    if (!sub) return;
    SubScope cur(sub);
    sub->setFrameDt(dt);
    applyHostInput(a, *st, sub, hostIn, blocked);
    st->downPending = false;
    st->upPending = false;
    st->wheel = 0.0f;
    // 子窗自己的输入路由（文本焦点；子窗悬浮窗层若还有窗也走它）→ 底页内容 update
    sub->winMgr.beginHostFrame();
    sub->winMgr.handleInput(st->in);
    if (sub->content() && sub->content()->update) sub->content()->update(sub, st->in);
}

bool appContentClick(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)ev;
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st) return false;
    st->downPending = true;
    return true;
}

bool appContentWheel(Area& a, void* s, const PointerEvent& ev) {
    (void)a;
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st) return false;
    st->wheel += ev.scroll;   // tick 里合成 MouseWheel（同帧，screenUpdate 指针派发在 tick 之前）
    return true;
}

void appContentRelease(Area& a, void* s, const PointerEvent& ev) {
    (void)a; (void)ev;
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st) return;
    st->upPending = true;
}

void appContentCollect(Area& a, void* s, std::string& out) {
    (void)a;
    auto* st = static_cast<AppContentSpaceState*>(s);
    if (!st || !st->sub) return;
    SubScope cur(st->sub);
    if (st->sub->content() && st->sub->content()->collectText)
        st->sub->content()->collectText(st->sub, out);
}

} // namespace

std::string appContentSpaceId(const char* contentName) {
    return std::string(kAppPrefix) + (contentName ? contentName : "");
}

void registerAppContentSpaces() {
    registerBuiltinAppContents();
    for (const std::string& name : listAppContents()) {
        const std::string id = appContentSpaceId(name.c_str());
        if (findSpace(id.c_str())) continue;   // 幂等：已登记过跳过
        SpaceType t{};
        t.id = internSpaceId(id);              // 长存：SpaceType.id / name 存指针
        t.name = internSpaceId(std::string(u8"底 · ") + name);
        t.init = appContentInit;
        t.shutdown = appContentShutdown;
        t.render = appContentRender;
        t.click = appContentClick;             // hover / drag 不设：tick 每帧 MouseMove 已驱动悬停与拖拽
        t.wheel = appContentWheel;
        t.release = appContentRelease;
        t.collectText = appContentCollect;
        t.tick = appContentTick;
        t.shared = false;                      // 同源不同实例：每区一份独立底页状态
        registerSpace(t);
        UI_LOG_INFO("[screen] app content space registered: '%s' (content '%s')", id.c_str(), name.c_str());
    }
}

} // namespace screen
} // namespace ui