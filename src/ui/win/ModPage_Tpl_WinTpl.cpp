// ModPage_Tpl_WinTpl.cpp：ModPage_Tpl.cpp 按功能区拆分（2026-12-03）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Text.h"
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace modpage {

// ============================================================
// 窗口模板预设：一键生成整套图层树（底板根层 + 子控件，带层级关系）
// 参考系统里同名窗口 handler 的控件构成（settings/about/warning/debug/
// side_settings/dock/login/register）：控件类型 + 文字 + 相对窗口左上角的设计坐标。
// 这里只描述「画板上要摆哪些图层」，不复用 handler 代码（那是运行时绘制，非可编辑数据）。
// ============================================================
namespace {
// 面板/底板淡色：预设里就地取色（不需要跟主题，画板是设计稿）
static const Color kWPBase(0.965f, 0.970f, 0.978f, 1.0f);
// 窗口模板（2026-12-22 重做）：每套 = 基础底板 + 右上角窗口选项（窗口功能按钮：最大/最小/关闭），
// 原演示窗里的测试 UI 一律不带。尺寸沿用旧各窗默认尺寸（设计像素）。
// WPC 字段：kind(3=交互) tpl shape name text x y w h fs al val idx seg col
static const WPC kWCsBall[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 272.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
static const WPC kWCsDockLR[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 312.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
static const WPC kWCsWarning[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 252.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
static const WPC kWCsDockTB[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 312.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
static const WPC kWCsSideSettings[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 372.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
static const WPC kWCsDebug[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 192.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
static const WPC kWCsTiltPage[] = {
    { 3, wctl::CTL_WINBTNS, 0, u8"窗口按钮", "", 412.0f, 10.0f, 96.0f, 28.0f, 0.0f, 0, 0.0f, 0, 0, Color(1, 1, 1, 1) },
};
} // namespace
// 窗口模板预设：底板（wiCreateWindowPreset 自动建）+ 右上角窗口选项（关闭等），不含测试 UI。
const WPreset kWindowPresets[] = {
    { u8"悬浮球",       "float_ball",    380.0f, 300.0f, kWCsBall,         (int)(sizeof(kWCsBall) / sizeof(kWCsBall[0])) },
    { u8"停靠-LR",      "dock_lr",       420.0f, 340.0f, kWCsDockLR,       (int)(sizeof(kWCsDockLR) / sizeof(kWCsDockLR[0])) },
    { u8"警告",         "warning",       360.0f, 220.0f, kWCsWarning,      (int)(sizeof(kWCsWarning) / sizeof(kWCsWarning[0])) },
    { u8"停靠-TB",      "dock_tb",       420.0f, 340.0f, kWCsDockTB,       (int)(sizeof(kWCsDockTB) / sizeof(kWCsDockTB[0])) },
    { u8"侧边设置",     "side_settings", 480.0f, 380.0f, kWCsSideSettings, (int)(sizeof(kWCsSideSettings) / sizeof(kWCsSideSettings[0])) },
    { u8"调试",         "debug",         300.0f, 280.0f, kWCsDebug,        (int)(sizeof(kWCsDebug) / sizeof(kWCsDebug[0])) },
    { u8"3D倾斜页面",   "tilt_page",     520.0f, 460.0f, kWCsTiltPage,     (int)(sizeof(kWCsTiltPage) / sizeof(kWCsTiltPage[0])) },
};

int wiWindowPresetCount() { return (int)(sizeof(kWindowPresets) / sizeof(kWindowPresets[0])); }
const char* wiWindowPresetName(int idx) {
    if (idx < 0 || idx >= wiWindowPresetCount()) return "";
    return kWindowPresets[idx].name;
}

// 一键建整套：底板（白底圆角）+ 子控件，全部是「扁平」图层 —— 不设 parentId、不做任何绑定。
//   整套作为一个「虚拟区域」由待定态托管：区域的中心/倍率存 State，缩放/移动时按预设表
//   绝对重算每个图层的尺寸与位置，避免父级绑定带来的复制/选中乱七八糟。
void wiCreateWindowPreset(State& st, int idx, float scale) {
    wiDocUndoPush(st);                     // 整套模板落块前压一份
    if (idx < 0 || idx >= wiWindowPresetCount()) return;
    if (scale < 0.25f) scale = 0.25f;
    if (scale > 6.0f)  scale = 6.0f;
    const WPreset& P = kWindowPresets[idx];
    const int n0 = (int)st.wiLayers.size();

    // 虚拟区域中心：错开摆，免得连续建多套全叠在画板中心
    const float cx = ((float)(n0 % 3) - 1.0f) * 40.0f;
    const float cy = ((float)((n0 / 3) % 3) - 1.0f) * 40.0f;

    st.wiPlaceIds.clear();
    st.wiPlaceSrc.clear();

    // 底板（白底圆角）= 区域本体：只是普通扁平图层，不是任何元素的父级
    State::WILayer base;
    base.kind = 1;
    base.shape = 1;
    base.vround = 0.12f;
    base.tint = kWPBase;
    base.name = std::string(P.name) + u8"·" + P.id;
    base.w = P.w * scale; base.h = P.h * scale;
    base.id = ++st.wiLayerSeq;
    base.dx = cx; base.dy = cy;
    st.wiLayers.push_back(base);
    st.wiPlaceIds.push_back(base.id);
    st.wiPlaceSrc.push_back(-1);                 // -1 = 底板
    layerset::addRow(st.layerDrop, base.name, 0, base.id);

    for (int c = 0; c < P.n; c++) {
        const WPC& w = P.cs[c];
        State::WILayer L;
        L.kind = w.kind;
        L.tpl  = w.tpl;
        L.name = w.name;
        L.id   = ++st.wiLayerSeq;
        // 不设 parentId：控件是独立扁平图层，与底板无绑定
        L.w = w.w * scale; L.h = w.h * scale;
        L.dx = cx + ((w.x + w.w * 0.5f) - P.w * 0.5f) * scale;
        L.dy = cy + ((w.y + w.h * 0.5f) - P.h * 0.5f) * scale;
        if (w.kind == 1) {
            L.shape = w.shape;
            L.tint  = w.col;
        } else if (w.kind == 2) {
            L.text = w.text;
            L.fontPath.clear();
            L.fontSize = w.fs * scale;
            L.alignH = w.al;
            L.textColor = w.col;
            L.autoSize = 0;                 // 预设给定框，不让文字改框
        } else if (w.kind == 3) {
            L.text = w.text;
            L.fontPath.clear();
            L.wOn = (w.val > 0.5f);
            L.wVal = w.val;
            L.wIdx = w.idx;
            if (w.seg > 0) L.ctlParams.setNum(wctl::P_SEGS, (float)w.seg);
        }
        st.wiLayers.push_back(L);
        st.wiPlaceIds.push_back(L.id);
        st.wiPlaceSrc.push_back(c);
        // 控件行 depth=1：在图层面板里缩进在底板下（显示层级），但数据不 parentId 绑定
        // （缩放/移动/复制走虚拟区域，绑定与否由 wiEditSyncLayers 按是否待定决定）
        layerset::addRow(st.layerDrop, L.name, 1, L.id);
    }
    st.wiPlaceCX = cx; st.wiPlaceCY = cy;
    st.wiPlaceScale = scale;
    const int baseIdx = (int)st.wiLayers.size() - P.n - 1;
    st.wiGizSel = baseIdx;
    st.wiGiz = 0;
    st.wiLayerPick = baseIdx;
    st.wiPlaceRootIdx = baseIdx;             // 底板 = 虚拟区域，选中它当整套手柄

    // 关键：addRow 每次都会把 layerDrop.sel 设到「最后加的那行」（最后一个控件），
    // 下一帧 wiEditSyncLayers 的选中双向同步会据此把画板选中切过去 → 选中跳到最后一个控件。
    // 这里统一把「画板选中 + 层级行选中」都钉在底板，并标记两边已同步，杜绝被覆盖。
    for (int i = 0; i < (int)st.layerDrop.rows.size(); i++)
        if (st.layerDrop.rows[(size_t)i].id == base.id) { st.layerDrop.sel = i; break; }
    st.wiSelSyncId = base.id;
}

// 按（预设、倍率、区域中心）绝对重算整套每一块：底板与控件尺寸/位置/字号全部从这里落地。
// 缩放、移动共用这一份，避免各写一套导致对不齐。
void wiPlaceApply(State& st) {
    if (!st.wiPlacePending) return;
    if (st.wiPlacePresetIdx < 0 || st.wiPlacePresetIdx >= wiWindowPresetCount()) return;
    const WPreset& P = kWindowPresets[(size_t)st.wiPlacePresetIdx];
    const float s = st.wiPlaceScale;
    const float cx = st.wiPlaceCX, cy = st.wiPlaceCY;
    for (size_t i = 0; i < st.wiPlaceIds.size(); i++) {
        const int id = st.wiPlaceIds[i];
        State::WILayer* L = nullptr;
        for (auto& X : st.wiLayers) if (X.id == id) { L = &X; break; }
        if (!L) continue;
        const int src = (i < st.wiPlaceSrc.size()) ? st.wiPlaceSrc[i] : -1;
        if (src < 0) {                       // 底板
            L->w = P.w * s; L->h = P.h * s;
            L->dx = cx; L->dy = cy;
        } else {
            const WPC& w = P.cs[src];
            L->w = w.w * s; L->h = w.h * s;
            L->dx = cx + ((w.x + w.w * 0.5f) - P.w * 0.5f) * s;
            L->dy = cy + ((w.y + w.h * 0.5f) - P.h * 0.5f) * s;
            if (L->kind == 2) L->fontSize = w.fs * s;
        }
    }
    wiLayoutResolve(st);
}

// ---- 待定放置：点模板卡片 → 画板直接生成整套（虚拟区域）并进入待定态 ----
// 待定态下：拖底板手柄 = 等比缩放整套，拖底板本体 = 移动整套；按钮条换成「确定 / 取消」。
void wiPlaceBegin(State& st, int presetIdx) {
    if (st.wiPlacePending) wiPlaceCancel(st);   // 已在待定 → 先取消旧的整套
    wiCreateWindowPreset(st, presetIdx, 1.0f);
    st.wiPlacePending = true;
    st.wiPlacePresetIdx = presetIdx;
    st.wiPlaceScale = 1.0f;            // 整套从预设原始尺寸起步
    st.tip = u8"待定放置：拖手柄缩放 · 拖本体移动 · 确定固化";
}
// 按「目标倍率」绝对重算整套（区域中心不动，各块尺寸/位置/字号按预设原始值 × scale 重算）。
// scale 是「相对预设原始尺寸的绝对倍率」：由调用方传「按下倍率 × 本次拖动比例」，多次拖动不丢尺度。
void wiPlaceScaleBy(State& st, float scale) {
    if (!st.wiPlacePending) return;
    if (st.wiPlacePresetIdx < 0 || st.wiPlacePresetIdx >= wiWindowPresetCount()) return;
    if (scale < 0.25f) scale = 0.25f;               // 限幅，别缩到看不见 / 撑爆
    if (scale > 6.0f)  scale = 6.0f;
    st.wiPlaceScale = scale;                        // 记录绝对倍率，供下次拖动当基准
    wiPlaceApply(st);
}
void wiPlaceCommit(State& st) {
    wiDocUndoPush(st);                     // 待定放置固化前压一份
    if (!st.wiPlacePending) return;
    st.wiPlacePending = false;
    st.wiPlaceRootIdx = -1;
    st.wiPlacePresetIdx = -1;
    st.wiPlaceIds.clear();
    st.wiPlaceSrc.clear();
    st.tip = u8"已确定 · 模板整套就位";
}
void wiPlaceCancel(State& st) {
    if (!st.wiPlacePending) return;
    st.wiPlacePending = false;
    st.wiPlaceRootIdx = -1;
    st.wiPlacePresetIdx = -1;
    // 整套都是扁平层，逐个删（无子树级联）；层级行与画板元素走同一套 deleteRow 对齐
    for (int id : st.wiPlaceIds) {
        const int row = wiEditRowOf(st, id);
        if (row >= 0) layerset::deleteRow(st.layerDrop, row);
    }
    st.wiPlaceIds.clear();
    st.wiPlaceSrc.clear();
    st.wiGizSel = -1;
    st.wiGiz = 0;
    st.tip = u8"已取消 · 整套删除";
}

// ---- 交互模板面板：4 列卡片，贴在【交互】钮左侧（放不下就往右/往下让）----
Rect wiTplPickerRect(const Rect& page, const Rect& btn) {
    const float s = g_uiCtx.scale;
    const float cw = 116.0f * s, gap = 8.0f * s;
    const float pad = 14.0f * s, head = 38.0f * s;
    const int cols = 4, rows = (kTplCount + cols - 1) / cols;
    const float w = pad * 2.0f + cw * cols + gap * (float)(cols - 1);
    // 卡片高按「页面可用高度」自适应：模板变多（行数增加）时压缩卡片，保证所有行都放得下、不超出屏幕。
    const float availH = std::max(120.0f * s, page.size.y - 16.0f * s);
    const float fixedPart = head + pad * 2.0f + gap * (float)(rows - 1);   // 标题 + 边距 + 行间隙
    float chh = 88.0f * s;
    if (fixedPart + chh * (float)rows > availH)
        chh = std::max(28.0f * s, (availH - fixedPart) / (float)rows);
    const float h = fixedPart + chh * (float)rows;
    float x = btn.pos.x - w - 12.0f * s;
    if (x < page.pos.x + 8.0f * s) x = btn.pos.x + btn.size.x + 12.0f * s;
    x = std::min(std::max(x, page.pos.x + 8.0f * s), page.pos.x + page.size.x - w - 8.0f * s);
    float y = btn.pos.y + btn.size.y * 0.5f - h * 0.5f;
    y = std::min(std::max(y, page.pos.y + 8.0f * s), page.pos.y + page.size.y - h - 8.0f * s);
    return Rect(Vec2(x, y), Vec2(w, h));
}
Rect wiTplCardRect(const Rect& panel, int i) {
    const float s = g_uiCtx.scale;
    const float cw = 116.0f * s, gap = 8.0f * s;
    const float pad = 14.0f * s, head = 38.0f * s;
    const int cols = 4, rows = (kTplCount + cols - 1) / cols;
    // 卡片高从面板实际高度反推（与 wiTplPickerRect 同一份，压缩后也严丝合缝）
    const float chh = (panel.size.y - head - pad * 2.0f - gap * (float)(rows - 1)) / (float)rows;
    const int col = i % cols, row = i / cols;
    return Rect(Vec2(panel.pos.x + pad + (cw + gap) * (float)col,
                     panel.pos.y + head + (chh + gap) * (float)row),
                Vec2(cw, chh));
}

void wiRenderTplPicker(RenderDevice* dev, const Rect& page, const Rect& btn,
                              State& st, float alpha) {
    if (!st.wiIntOpen) return;
    const float s = g_uiCtx.scale;
    const Rect pan = wiTplPickerRect(page, btn);
    st.hits.wiIntRect = pan;
    drawRoundedRect(dev, Rect(Vec2(pan.pos.x + 3.0f * s, pan.pos.y + 5.0f * s), pan.size),
                    Color(0.0f, 0.0f, 0.0f, 0.26f * alpha), 14.0f * s);
    drawRoundedRect(dev, pan, Color(1.0f, 1.0f, 1.0f, alpha), 14.0f * s);
    drawRoundedBorder(dev, pan, Color(0.10f, 0.46f, 0.88f, 0.35f * alpha),
                      g_uiCtx.borderWidth(), 14.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"交互模板",
                         Rect(Vec2(pan.pos.x + 14.0f * s, pan.pos.y + 8.0f * s),
                              Vec2(pan.size.x - 28.0f * s, 26.0f * s)),
                         Color(0.10f, 0.10f, 0.10f, alpha), 15.0f, 0);
    for (int i = 0; i < kTplCount; i++) {
        const int kind = wctl::ctlOrder(i);      // 展示位 → 模板（tpl 下标不随排序变）
        const wctl::CtlDef& d = wiTplDef(kind);
        const Rect card = wiTplCardRect(pan, i);
        drawRoundedRect(dev, card, Color(0.965f, 0.970f, 0.978f, alpha), 9.0f * s);
        drawRoundedBorder(dev, card, Color(0.86f, 0.87f, 0.89f, alpha),
                          g_uiCtx.borderWidth(), 9.0f * s);
        // 预览：同一套系统绘制（缩到卡片里），不是另画一个「示意」
        const float zp = std::min((card.size.x - 24.0f * s) / d.w,
                                  (card.size.y - 46.0f * s) / d.h);
        const Vec2 pc(card.pos.x + card.size.x * 0.5f,
                      card.pos.y + 10.0f * s + d.h * zp * 0.5f);
        wctl::CtlSpec ps;
        ps.center = pc;
        ps.size   = Vec2(d.w, d.h);       // 设计尺寸
        ps.zoom   = zp;                   // 卡片里的缩放交给系统等比
        ps.kind   = kind;
        ps.label  = d.text;
        ps.on     = d.hasOn;
        ps.val    = 60.0f;
        ps.idx    = 0;
        ps.segs   = d.segs;
        ps.font   = g_uiCtx.font;
        ps.alpha  = alpha;
        // 超级按钮不画底、图上又还没选东西 → 卡片里给「新建默认」那套当占位
        // （黑圆 + 白图标 + 文字，与 wiEditCreateWidget 的预设同一份口径），
        // 走的是同一条绘制路径（属性面板里选真图之后显示的就不再是这个占位）。
        if (kind == wctl::CTL_SUPER_BTN && !ps.imgPath) {
            ps.imgPath      = "shape:circle";
            ps.hasSupTint   = true;  ps.supTint = Color(0.0f, 0.0f, 0.0f, 1.0f);
            ps.imgAlpha     = 0.4f;
            ps.img2Path     = "shape:star";
            ps.hasImg2Tint  = true;  ps.img2Tint = Color(1.0f, 1.0f, 1.0f, 1.0f);
            ps.img2Size     = 0.45f;
            ps.supText      = u8"测试";
            ps.hasSupTextColor = true; ps.supTextColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
            ps.supTextSize  = 0.16f;
            ps.supTextAnch  = 7;
            ps.supTextDy    = 0.12f * std::min(d.w, d.h);
        }
        if (kind == wctl::CTL_OPTION_SWITCH) {
            static const char* kOptDemo[] = { u8"选项一", u8"选项二", u8"选项三" };
            ps.listItems = kOptDemo; ps.listN = 3; ps.idx = 0;
        }
        wctl::drawCtl(dev, ps);
        wctl::drawTextCenterAt(dev, g_uiCtx.font, d.name,
                               Rect(Vec2(card.pos.x, card.pos.y + card.size.y - 32.0f * s),
                                    Vec2(card.size.x, 26.0f * s)),
                               Color(0.20f, 0.21f, 0.24f, alpha));
    }
}

// 交互模板面板点击：卡片 = 直接在画板中心落这一块；点别处 = 收起并吃掉这一下
bool wiTplClick(State& st, const Vec2& m) {
    if (!st.wiIntOpen) return false;
    if (!st.hits.wiIntRect.contains(m)) { st.wiIntOpen = false; return true; }
    for (int i = 0; i < kTplCount; i++) {
        if (!wiTplCardRect(st.hits.wiIntRect, i).contains(m)) continue;
        const int kind = wctl::ctlOrder(i);
        wiEditCreateWidget(st, kind);
        st.wiIntOpen = false;
        st.tip = std::string(u8"交互模板：已新建「") + wiTplDef(kind).name + u8"」";
        return true;
    }
    return true;
}

// ---- 窗口模板面板：右中【模板】钮拉出，4 列卡片，点一张生成整套预设图层树 ----
Rect wiWinTplPickerRect(const Rect& page, const Rect& btn) {
    const float s = g_uiCtx.scale;
    const int n = wiWindowPresetCount();
    const int cols = 4, rows = (n + cols - 1) / cols;
    const float cw = 116.0f * s, ch = 76.0f * s, gap = 8.0f * s;
    const float pad = 14.0f * s, head = 38.0f * s;
    const float w = pad * 2.0f + cw * cols + gap * (float)(cols - 1);
    const float h = head + pad * 2.0f + ch * (float)rows + gap * (float)(rows - 1);
    float x = btn.pos.x - w - 12.0f * s;
    if (x < page.pos.x + 8.0f * s) x = btn.pos.x + btn.size.x + 12.0f * s;
    x = std::min(std::max(x, page.pos.x + 8.0f * s), page.pos.x + page.size.x - w - 8.0f * s);
    float y = btn.pos.y + btn.size.y * 0.5f - h * 0.5f;
    y = std::min(std::max(y, page.pos.y + 8.0f * s), page.pos.y + page.size.y - h - 8.0f * s);
    return Rect(Vec2(x, y), Vec2(w, h));
}
static Rect wiWinTplCardRect(const Rect& panel, int i) {
    const float s = g_uiCtx.scale;
    const int cols = 4;
    const float cw = 116.0f * s, ch = 76.0f * s, gap = 8.0f * s;
    const float pad = 14.0f * s, head = 38.0f * s;
    const int col = i % cols, row = i / cols;
    return Rect(Vec2(panel.pos.x + pad + (cw + gap) * (float)col,
                     panel.pos.y + head + (ch + gap) * (float)row),
                Vec2(cw, ch));
}
void wiRenderWinTplPicker(RenderDevice* dev, const Rect& page, const Rect& btn,
                          State& st, float alpha) {
    if (!st.wiWinTplOpen) return;
    const float s = g_uiCtx.scale;
    const Rect pan = wiWinTplPickerRect(page, btn);
    st.hits.wiWinTplRect = pan;
    drawRoundedRect(dev, Rect(Vec2(pan.pos.x + 3.0f * s, pan.pos.y + 5.0f * s), pan.size),
                    Color(0.0f, 0.0f, 0.0f, 0.26f * alpha), 14.0f * s);
    drawRoundedRect(dev, pan, Color(1.0f, 1.0f, 1.0f, alpha), 14.0f * s);
    drawRoundedBorder(dev, pan, Color(0.10f, 0.46f, 0.88f, 0.35f * alpha),
                      g_uiCtx.borderWidth(), 14.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"窗口模板",
                         Rect(Vec2(pan.pos.x + 14.0f * s, pan.pos.y + 8.0f * s),
                              Vec2(pan.size.x - 28.0f * s, 26.0f * s)),
                         Color(0.10f, 0.10f, 0.10f, alpha), 15.0f, 0);
    for (int i = 0; i < wiWindowPresetCount(); i++) {
        const Rect card = wiWinTplCardRect(pan, i);
        drawRoundedRect(dev, card, Color(0.965f, 0.970f, 0.978f, alpha), 9.0f * s);
        drawRoundedBorder(dev, card, Color(0.86f, 0.87f, 0.89f, alpha),
                          g_uiCtx.borderWidth(), 9.0f * s);
        // 缩略窗口框：淡底板 + 顶部标题条，靠中文名 + id 识别（画整套预览太重）
        const Rect mini(card.pos.x + 14.0f * s, card.pos.y + 8.0f * s,
                        card.size.x - 28.0f * s, card.size.y - 40.0f * s);
        drawRoundedRect(dev, mini, Color(0.92f, 0.94f, 0.97f, alpha), 4.0f * s);
        drawRoundedBorder(dev, mini, Color(0.10f, 0.46f, 0.88f, 0.30f * alpha),
                          g_uiCtx.borderWidth(), 4.0f * s);
        drawRoundedRect(dev, Rect(mini.pos, Vec2(mini.size.x, 8.0f * s)),
                        Color(0.78f, 0.82f, 0.90f, alpha), 4.0f * s);
        wctl::drawTextCenterAt(dev, g_uiCtx.font, wiWindowPresetName(i),
                               Rect(Vec2(card.pos.x, card.pos.y + card.size.y - 30.0f * s),
                                    Vec2(card.size.x, 20.0f * s)),
                               Color(0.20f, 0.21f, 0.24f, alpha));
    }
}
bool wiWinTplClick(State& st, const Vec2& m) {
    if (!st.wiWinTplOpen) return false;
    if (!st.hits.wiWinTplRect.contains(m)) { st.wiWinTplOpen = false; return true; }
    for (int i = 0; i < wiWindowPresetCount(); i++) {
        if (!wiWinTplCardRect(st.hits.wiWinTplRect, i).contains(m)) continue;
        // 点卡片 = 直接生成整套并进入「待定放置」：画板出现整套，可拖手柄缩放 / 拖动移动
        wiPlaceBegin(st, i);
        st.wiWinTplOpen = false;
        return true;
    }
    return true;
}

// ---- 模板预览面板：按倍率画出整套控件的真实缩略预览，定好大小再创建 ----
// 布局：标题 + 大预览区 + 尺寸行（− 倍率 +）+ 创建按钮
struct WTPreviewLayout {
    Rect card, close, preview, minus, val, plus, create;
    Rect previewInner;                     // 预览区里按窗口比例算出的「窗口占矩形」
    float zoom;                            // 设计像素 → 预览屏幕像素（含倍率，等比装进预览区）
};
static WTPreviewLayout wiWTLay(const Rect& card) {
    const float s = g_uiCtx.scale;
    WTPreviewLayout l;
    const float x = card.pos.x, y = card.pos.y;
    const float w = card.size.x, h = card.size.y;
    l.card = card;
    l.close = Rect(Vec2(x + w - 36.0f * s, y + 9.0f * s), Vec2(26.0f * s, 26.0f * s));
    const float pad = 14.0f * s;
    l.preview = Rect(Vec2(x + pad, y + 46.0f * s), Vec2(w - pad * 2.0f, 250.0f * s));
    l.minus = Rect(Vec2(x + pad, y + 310.0f * s), Vec2(40.0f * s, 34.0f * s));
    l.val   = Rect(Vec2(l.minus.pos.x + 48.0f * s, y + 310.0f * s), Vec2(w - pad * 2.0f - 96.0f * s, 34.0f * s));
    l.plus  = Rect(Vec2(x + w - pad - 40.0f * s, y + 310.0f * s), Vec2(40.0f * s, 34.0f * s));
    l.create = Rect(Vec2(x + pad, y + 358.0f * s), Vec2(w - pad * 2.0f, 46.0f * s));
    l.zoom = 1.0f;
    l.previewInner = l.preview;
    return l;
}
static Rect wiWTPreviewCard(const Rect& page) {
    const float s = g_uiCtx.scale;
    const float w = 340.0f * s, h = 430.0f * s;
    const float x = std::min(std::max(page.pos.x + (page.size.x - w) * 0.5f,
                                      page.pos.x + 8.0f * s), page.pos.x + page.size.x - w - 8.0f * s);
    const float y = std::min(std::max(page.pos.y + (page.size.y - h) * 0.5f,
                                      page.pos.y + 8.0f * s), page.pos.y + page.size.y - h - 8.0f * s);
    return Rect(Vec2(x, y), Vec2(w, h));
}

void wiRenderWTPreview(RenderDevice* dev, const Rect& page, State& st, float alpha) {
    if (!st.wiWTPreviewOpen || st.wiWTPreviewIdx < 0 || st.wiWTPreviewIdx >= wiWindowPresetCount()) return;
    const float s = g_uiCtx.scale;
    const Rect card = wiWTPreviewCard(page);
    WTPreviewLayout l = wiWTLay(card);
    const WPreset& P = kWindowPresets[(size_t)st.wiWTPreviewIdx];
    // 预览区里的窗口矩形：按 预设尺寸×倍率 等比装进 preview（留 10px 内边距）
    const float dw = P.w * st.wiWTScale, dh = P.h * st.wiWTScale;
    l.zoom = std::min((l.preview.size.x - 20.0f * s) / dw,
                      (l.preview.size.y - 20.0f * s) / dh);
    l.previewInner = Rect(Vec2(l.preview.pos.x + (l.preview.size.x - dw * l.zoom) * 0.5f,
                               l.preview.pos.y + (l.preview.size.y - dh * l.zoom) * 0.5f),
                          Vec2(dw * l.zoom, dh * l.zoom));
    st.hits.wiWTPreviewRect = l.card;
    drawRoundedRect(dev, Rect(Vec2(l.card.pos.x + 3.0f * s, l.card.pos.y + 5.0f * s), l.card.size),
                    Color(0.0f, 0.0f, 0.0f, 0.26f * alpha), 14.0f * s);
    drawRoundedRect(dev, l.card, Color(1.0f, 1.0f, 1.0f, alpha), 14.0f * s);
    drawRoundedBorder(dev, l.card, Color(0.10f, 0.46f, 0.88f, 0.35f * alpha),
                      g_uiCtx.borderWidth(), 14.0f * s);
    const std::string title = ui::fmt(u8"模板预览 · %s", P.name);
    wctl::drawTextScaled(dev, g_uiCtx.font, title.c_str(),
                         Rect(Vec2(l.card.pos.x + 14.0f * s, l.card.pos.y + 10.0f * s),
                              Vec2(l.card.size.x - 60.0f * s, 30.0f * s)),
                         Color(0.10f, 0.10f, 0.10f, alpha), 16.0f, 0);
    wiDrawIconPng(dev, UI_ICON("close.png"), l.close, alpha,
                  Color(0.35f, 0.35f, 0.35f, 1.0f), 0.6f);

    // 预览底（灰格底）+ 窗口占矩形
    drawRoundedRect(dev, l.preview, Color(0.93f, 0.94f, 0.96f, alpha), 10.0f * s);
    drawRoundedBorder(dev, l.preview, Color(0.80f, 0.82f, 0.86f, alpha),
                      g_uiCtx.borderWidth(), 10.0f * s);
    const Rect& win = l.previewInner;
    // 窗口底板
    drawRoundedRect(dev, win, kWPBase, 8.0f * s);
    drawRoundedBorder(dev, win, Color(0.10f, 0.46f, 0.88f, 0.40f * alpha),
                      g_uiCtx.borderWidth(), 8.0f * s);
    // 子控件预览：直接走系统控件绘制（真正看到放大后的 UI），文字层用文本原语
    for (int c = 0; c < P.n; c++) {
        const WPC& w = P.cs[c];
        const Rect cr(win.pos.x + w.x * l.zoom, win.pos.y + w.y * l.zoom,
                      w.w * l.zoom, w.h * l.zoom);
        if (cr.size.x < 1.0f || cr.size.y < 1.0f) continue;
        if (w.kind == 1) {
            drawRoundedRect(dev, cr, w.col, 4.0f * s);
        } else if (w.kind == 2) {
            const float px = w.fs * l.zoom;
            if (px >= 2.0f) wctl::drawTextScaled(dev, g_uiCtx.font, w.text, cr, w.col, px, w.al);
        } else if (w.kind == 3) {
            wctl::CtlSpec ps;
            ps.center = Vec2(cr.pos.x + cr.size.x * 0.5f, cr.pos.y + cr.size.y * 0.5f);
            ps.size = Vec2(w.w, w.h);           // 设计尺寸
            ps.zoom = l.zoom;                   // 预览等比缩放
            ps.kind = w.tpl;
            ps.label = w.text;
            ps.on = (w.val > 0.5f);
            ps.val = w.val;
            ps.idx = w.idx;
            ps.segs = w.seg;
            ps.font = g_uiCtx.font;
            ps.alpha = alpha;
            wctl::drawCtl(dev, ps);

        }
    }

    // 尺寸行：− 倍率 +
    static const char* const kMinus = u8"−";
    static const char* const kPlus  = u8"+";
    drawRoundedRect(dev, l.minus, Color(0.93f, 0.93f, 0.93f, alpha), 7.0f * s);
    wctl::drawTextCenterAt(dev, g_uiCtx.font, kMinus, l.minus, Color(0.20f, 0.21f, 0.24f, alpha));
    drawRoundedRect(dev, l.val, Color(0.965f, 0.970f, 0.978f, alpha), 7.0f * s);
    drawRoundedBorder(dev, l.val, Color(0.86f, 0.87f, 0.89f, alpha), g_uiCtx.borderWidth(), 7.0f * s);
    char dim[96];
    snprintf(dim, sizeof(dim), u8"%d × %d  (%.2f×)",
             (int)std::round(P.w * st.wiWTScale), (int)std::round(P.h * st.wiWTScale), st.wiWTScale);
    wctl::drawTextCenterAt(dev, g_uiCtx.font, dim, l.val, Color(0.10f, 0.46f, 0.88f, alpha));
    drawRoundedRect(dev, l.plus, Color(0.93f, 0.93f, 0.93f, alpha), 7.0f * s);
    wctl::drawTextCenterAt(dev, g_uiCtx.font, kPlus, l.plus, Color(0.20f, 0.21f, 0.24f, alpha));

    // 创建按钮
    drawRoundedRect(dev, l.create, Color(0.10f, 0.46f, 0.88f, alpha), 9.0f * s);
    wctl::drawTextCenterAt(dev, g_uiCtx.font, u8"按此大小创建整套", l.create,
                           Color(1, 1, 1, alpha));
}

bool wiWTPreviewClick(State& st, const Vec2& m) {
    if (!st.wiWTPreviewOpen) return false;
    const WTPreviewLayout l = wiWTLay(st.hits.wiWTPreviewRect);
    if (l.close.contains(m)) { st.wiWTPreviewOpen = false; return true; }
    if (l.minus.contains(m)) {
        st.wiWTScale = std::max(0.25f, st.wiWTScale - 0.25f);
        return true;
    }
    if (l.plus.contains(m)) {
        st.wiWTScale = std::min(6.0f, st.wiWTScale + 0.25f);
        return true;
    }
    if (l.create.contains(m)) {
        const int idx = st.wiWTPreviewIdx;
        wiCreateWindowPreset(st, idx, st.wiWTScale);
        st.wiWTPreviewOpen = false;
        st.tip = std::string(u8"窗口模板：已按 ") + std::to_string((int)std::round(st.wiWTScale * 100)) +
                 u8"% 生成「" + wiWindowPresetName(idx) + u8"」整套层级";
        return true;
    }
    if (!l.card.contains(m)) { st.wiWTPreviewOpen = false; return true; }
    return true;                            // 预览面板内其余点吃掉
}

} // namespace modpage
} // namespace ui

