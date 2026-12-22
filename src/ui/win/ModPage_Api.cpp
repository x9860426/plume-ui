// ModPage_Api.cpp：WinHandlers_ModPage.cpp 按功能区拆分（2026-11-27）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "WinHandlers.h"     // pageops::openMenu（页面卡片右键菜单）
#include "core/Text.h"       // ui::fmt：提示文案不截断

namespace ui {

// ============================================================
// 开发者工具底的黑度（单源）：设置页「页面风格 → 透明度」滑条读写它
// ============================================================
float modPageBoxAlpha() {
    return modpage::g_boxFillA;
}

// 给系统滑条用的落点（SliderSystem 直接写这个 float）
float* modPageBoxAlphaPtr() {
    return &modpage::g_boxFillA;
}

// 开发者工具的前景/底色（设置页色块读写；ModPage 整页 + 各浮窗取用）
Color  modPageBgColor()     { return modpage::g_boxColor; }
Color  modPageFgColor()     { return modpage::g_fgColor; }
// 浮窗用的「一定读得清的字色」：两色块亮度太接近（用户把背景与 UI 色调成一色）时自动反底，
// 正常情况原样返回 UI 色 —— 自由度留给用户，只在撞色时才兜底。
Color  modPageReadableFg() {
    const Color& bg = modpage::g_boxColor;
    const Color& fg = modpage::g_fgColor;
    const auto lum = [](const Color& c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; };
    if (std::fabs(lum(bg) - lum(fg)) >= 0.35f) return fg;
    return (lum(bg) > 0.5f) ? Color(0.0f, 0.0f, 0.0f) : Color(1.0f, 1.0f, 1.0f);
}
Color* modPageBoxColorPtr() { return &modpage::g_boxColor; }
Color* modPageFgColorPtr()  { return &modpage::g_fgColor; }

// ============================================================
// 条目类型标签（标签条 / 提示文案共用）
// ============================================================
const char* modItemLabel(int itemId) {
    switch (itemId) {
    case 0: return u8"设置";
    case 1: return u8"AI";
    case 2: return u8"文件管理编辑";
    case 3: return u8"文件";
    default: return u8"条目";
    }
}

void modPageAddItem(int region, int itemId) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    if (region < 0 || region >= modpage::kRegionCount) region = 0;

    modpage::State& st = mp->getState<modpage::State>();
    st.items[region].push_back(modpage::ModItem{ itemId, 0, -1, true });
    const int newIdx = (int)st.items[region].size() - 1;

    // 列被隐藏时补开，否则"加进去看不见"
    if (!st.vis[region]) modpage::showRegion(st, region);

    // 带页面的标签加进来 = 立刻成为该列的显示对象（用户口径：只要有标签就显示标签内容）。
    // 不带页面的标签（AI/文件管理编辑）只占横栏，不抢当前显示。
    if (modpage::itemHasPage(itemId)) st.activeItem[region] = newIdx;

    // 提示文案用 ui::fmt（小缓冲 + snprintf 会截断中文，见 代码规范 §2/Text.h）
    st.tip = ui::fmt(u8"已添加「%s」到区域%d", modItemLabel(itemId), region + 1);
}

// ============================================================
// 未保存确认窗的结果交接（confirm 窗只记「用户选了什么」，容器由本页动）
// ============================================================
void modPageSubmitDocClose(int action) {
    if (action < 0 || action > 2) return;
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (mp && !mp->disposed) mp->getState<modpage::State>().docClose.action = action;
}

void modPageSubmitFileDelete(int ok) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (mp && !mp->disposed) mp->getState<modpage::State>().fileDelete.ok = ok ? 1 : 0;
}

// ============================================================
// 右键入口（handler.rightClick）：文件树命中一行只锁定该行（供 Ctrl+C/X/V）
// 文件/目录右键菜单（file_menu / file_menu_dir）已删除
// ============================================================
bool rightClickModPage(WindowInstance& win, const Vec2& m) {
    using namespace modpage;
    State& st = win.getState<State>();
    // 模组详细编辑页 / 模组文件树已删除（原 resolveDocClose/resolveFileDelete/模组卡右键）
    // 【页面】页卡片：右键一张 → page_menu（打开布局 / 重命名 / 复制一份 / 复制 ID / 多选 / 删除）。
    // 「更多」钮与右键同一条入口，菜单自己会收起别的菜单窗并钉落点。
    if (st.itemMode == 2 && st.wiSel == 1 && st.wiEditId.empty()) {
        for (size_t k = 0; k < st.hits.itemCardRects.size(); k++) {
            if (!st.hits.itemCardRects[k].contains(m)) continue;
            const std::string id = (k < st.itemCardIds.size()) ? st.itemCardIds[k] : std::string();
            if (!id.empty()) pageops::openMenu(id, m);
            return true;
        }
    }

    const float inS = 6.0f * g_uiCtx.scale;
    const float headH = (kRegionHeadH - 6.0f) * g_uiCtx.scale;
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        Rect box;
        if (!regionBoxRect(win, st, i, box)) continue;
        if (!box.contains(m)) continue;

        const Rect inner(Vec2(box.pos.x + inS, box.pos.y + headH),
                         Vec2(std::max(0.0f, box.size.x - 2.0f * inS),
                              std::max(0.0f, box.size.y - headH - inS)));
        syncActive(st, i);
        const int ai = shownItem(st, i);
        if (ai < 0) return false;
        ModItem& it = st.items[i][ai];
        if (it.id != 2) return false;
        return false;                                 // 模组文件树面板已删除
    }
    return false;
}
// ============================================================
// 文件树键盘剪贴板（Ctrl+C / Ctrl+X / Ctrl+V，无文本焦点时生效）
//   0=复制 1=剪切 2=粘贴；作用对象是「文件管理编辑页里锁定的那一行」。
//   没有锁定项 → 返回 false（不消费热键，别拦着别人）。
// ============================================================
bool modPageClipboardOp(int op) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return false;
    using namespace modpage;
    (void)op;
    return false;                                     // 模组文件树剪贴板已删除
}

// 当前画板存档：只存「当前布局页」的元素 + 画布尺寸（数据与格式见上文 moddoc 段）。
// 路径固定 userdata/mods/canvas.mod：一窗一页的 MVP 闭环，后续要按项目分目录只改这里。

bool canvasModSave(modpage::State& st) {
    // 页面库整库保存：当前页先落内存再存盘，保证编辑中的内容也进库
    if (!st.wiLayerOwner.empty()) {
        st.wiPages[st.wiLayerOwner] = st.wiLayers;
        modpage::wiPagesSaveOne(st, st.wiLayerOwner);
    }
    modpage::wiPagesSaveIndex(st);
    return true;
}

bool canvasModLoad(modpage::State& st) {
    const std::string cur = st.wiLayerOwner;
    modpage::wiPagesLoadAll(st);          // 整库读回（wiPageList + wiPages）
    st.wiLayerOwner.clear();              // 强制重装当前页
    st.wiLayers.clear();
    std::string want = cur;
    bool exists = false;
    for (const auto& p : st.wiPageList) if (p.id == want) { exists = true; break; }
    if (!exists) want = st.wiPageList.empty() ? std::string() : st.wiPageList[0].id;
    if (want.empty()) return false;       // 空库：没东西可开
    st.wiEditId = want;
    modpage::wiEditOpenPage(st, want);
    return true;
}

// ============================================================
// 沙盘画幅偏好：给「沙盘设置」窗（handler_ui_float）的唯一交接面
//   读 = 让设置窗显示当前档；写 = 设置窗改档后立刻生效并落盘（不用等页面关了才存）
//   mod_page 没开（正常不会：设置窗是它的子窗）时读返回 false，写静默丢弃。
// ============================================================
bool modPageSandboxView(int* guide, int* ratio) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return false;
    modpage::State& st = mp->getState<modpage::State>();
    if (guide) *guide = st.sbGuide;
    if (ratio) *ratio = st.sbRatio;
    return true;
}

void modPageSetSandboxView(int guide, int ratio) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    modpage::State& st = mp->getState<modpage::State>();
    const int g = (guide >= 0 && guide < modpage::kSbGuideN) ? guide : st.sbGuide;
    // 演示窗口比例越界 → 回落 16:9（编辑画布不受它影响，所以随便改都不会动布局）
    const int r = (ratio >= 0 && ratio < modpage::kSbRatioN) ? ratio : 1;
    if (g == st.sbGuide && r == st.sbRatio) return;    // 没变就不写盘
    st.sbGuide = g;
    st.sbRatio = r;
    modpage::saveStateToDisk(st);                      // 偏好随页面状态一起持久化
}

const char* modPageSbGuideName(int i) { return modpage::wiSbGuideName(i); }
const char* modPageSbRatioName(int i) { return modpage::wiSbRatioName(i); }
const char* modPageSbGuideTopName(int i) { return modpage::wiSbGuideTopName(i); }

// 页级布局适配（每个页面 = 一个悬浮窗，各自一份；改完立刻落盘 + 立即重解算）
bool modPageLayoutFitView(int* fit) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return false;
    if (fit) *fit = mp->getState<modpage::State>().pageFit;
    return true;
}

void modPageSetLayoutFit(int fit) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    modpage::State& st = mp->getState<modpage::State>();
    const int f = (fit == 1) ? 1 : 0;
    if (f == st.pageFit) return;
    st.pageFit = f;
    if (!st.wiLayerOwner.empty()) {
        st.wiPageFit[st.wiLayerOwner] = f;
        modpage::wiSetPageFit(f);
        modpage::wiLayoutResolve(st);                  // 立刻按新档重排
        modpage::wiPagesSaveOne(st, st.wiLayerOwner);   // 这页的档写进页面存档（运行时同档）
    }
    modpage::saveStateToDisk(st);
}

const char* modPageLayoutFitName(int i) {
    static const char* const kNames[2] = { u8"等比留白", u8"贴边重排" };
    return kNames[(i == 1) ? 1 : 0];
}

bool modPageGuideTopView(int* top) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return false;
    if (top) *top = mp->getState<modpage::State>().sbGuideTop;
    return true;
}

void modPageSetGuideTop(int top) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    modpage::State& st = mp->getState<modpage::State>();
    const int t = (top != 0) ? 1 : 0;
    if (t == st.sbGuideTop) return;
    st.sbGuideTop = t;
    modpage::saveStateToDisk(st);
}

// 16:9 安全区绿框开关（沙盘设置「构图辅助」页）
bool modPageSafeView(int* on) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return false;
    if (on) *on = mp->getState<modpage::State>().sbSafe;
    return true;
}

void modPageSetSafe(int on) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    modpage::State& st = mp->getState<modpage::State>();
    const int v = (on != 0) ? 1 : 0;
    if (v == st.sbSafe) return;
    st.sbSafe = v;
    modpage::saveStateToDisk(st);
}

bool modPageDemoView(int* dim, int* blank) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return false;
    modpage::State& st = mp->getState<modpage::State>();
    if (dim)   *dim   = st.sbDemoDim;
    if (blank) *blank = st.sbDemoBlank;
    return true;
}

void modPageSetDemoView(int dim, int blank) {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    modpage::State& st = mp->getState<modpage::State>();
    const int d = (dim != 0) ? 1 : 0;
    const int b = (blank >= 0 && blank < kSbBlankCount) ? blank : st.sbDemoBlank;
    if (d == st.sbDemoDim && b == st.sbDemoBlank) return;
    st.sbDemoDim = d;
    st.sbDemoBlank = b;
    modpage::saveStateToDisk(st);
}



// handler.clipAction：焦点内容的语义动作（系统只报动作码，见 HandlerRegistry.h）
//   0/1/2 = 文件树锁定行的 复制/剪切/粘贴（只在没有文本焦点时系统才会派过来）
//   3/4   = 文件正文整体字号 +1 / -1（焦点必须落在本页正文上，否则不接）
//   5/6   = 保存/打开当前画板（Ctrl+S / Ctrl+O）
bool clipActionModPage(WindowInstance& win, int action) {
    if (action >= 0 && action <= 2) return modPageClipboardOp(action);
    if (action == 3 || action == 4) {
        if (!fileDocOwnsFocus()) return false;   // 焦点不在正文：不消费，别拦别人
        fileDocZoom(action == 3 ? +1 : -1);
        return true;
    }
    if (action == 5 || action == 6) {
        modpage::State& st = win.getState<modpage::State>();
        const bool save = (action == 5);
        const bool ok = save ? canvasModSave(st) : canvasModLoad(st);
        st.tip = ok ? (save ? u8"画板已保存（canvas.mod）" : u8"画板已打开（canvas.mod）")
                    : (save ? u8"保存失败（userdata/mods 不可写）" : u8"打开失败（canvas.mod 不存在或损坏）");
        UI_LOG_INFO("[moddoc] %s %s", save ? "save" : "load", ok ? "ok" : "fail");
        return true;   // 即使失败也消费：给出提示，不让 's'/'o' 落到正文
    }
    return false;
}


} // namespace ui

