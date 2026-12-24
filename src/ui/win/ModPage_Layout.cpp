// ModPage_Layout.cpp：布局页的「页框」与工具栏（锚点表 / 命中 / 启用判定 / 提示胶囊）。
//   画幅换算、锚点正反算、图层解算在 ModPage_Resolve.cpp；手柄 / Giz 条 / 编辑动作在 ModPage_Gizmo.cpp。
// 逻辑与拆分前逐行一致（2026-12-11 从 ModPage_Layout.cpp 原册拆出）。
#include "WinHandlers_ModPage.h"
#include "EditCanvases.h"

namespace ui {
namespace modpage {

// ============================================================
// 【页面】页 · 悬浮窗条目的「布局页」
//   整页 = 一块沙盘：引擎主题色不透明底 + 正中十字红线；系统装饰全关（网格/边界/滚动条/角标）。
//   页面可用区真值 = wiEditPageRect（与【道具】【页面】页同一份几何，底与命中共用）。
//   页内其余 UI 由用户自己规划、自己申请，这里不预排任何控件。
// ============================================================
Rect wiEditPageRect(const WindowInstance& win) {
    return itemArea(win);      // 页面可用区唯一真值（底 / 命中 / 沙盘视口都用它）
}
// 层级设置面板的宿主矩形：页面可用区，但**右 / 下两条边直接贴窗口边**。
// 页面可用区自带 kBoxInsetX/Y 的排版留白，是页面自己的事；面板的口径是「贴页边」，
// 若跟着内缩走，右/下就留一条页底色的窄缝（用户截图里那条「白|灰，灰这里」）。
Rect wiEditPanelHost(const WindowInstance& win) {
    const Rect page = wiEditPageRect(win);
    return Rect(page.pos, Vec2(std::max(1.0f, win.x + win.w - page.pos.x),
                               std::max(1.0f, win.y + win.h - page.pos.y)));
}
// ---- 工具栏锚点（六处：左上 / 左中 / 左下 / 右上 / 右中 / 右下）----
// 按钮动作（返回 = 回卡片列表；设置 = 打开「沙盘设置」；层级 = 下拉面板；
// 撤销 / 取消 = 回退 / 重做层级树的编辑历史；其余先挂待接入提示）

// 工具栏按钮表：加钮 / 换图标 / 换提示 / 换锚点只改这张表
// 渲染、命中、悬停三处都读同一份，不许别处再写一遍
const WIEditBtnDef* wiEditBtnDefs(int* outCount) {
    static const WIEditBtnDef kDefs[] = {
        // 左上：返回 + 设置
        { kWIAncLeftTop,    0, UI_ICON("chevrons_left.png"), 0.49f, kWIEditActBack, u8"返回", u8"返回",               1.0f },
        { kWIAncLeftTop,    1, UI_ICON("settings.png"),   0.83f, kWIEditActUIFloat, u8"设置", u8"设置：沙盘", 1.32f },
        // 左中：撤销 / 取消撤销（只服务层级树的编辑；无可撤销/重做时画灰）
        { kWIAncLeftMid,    0, UI_ICON_U8("《《.png"),    0.53f, kWIEditActUndo, u8"撤销", u8"撤销：已回退一步", 1.0f },
        { kWIAncLeftMid,    1, UI_ICON_U8("》》.png"),    0.54f, kWIEditActRedo, u8"取消", u8"取消：已恢复一步", 1.0f },
        // 左下：演示（Vastbox 同步移植：悬浮窗整页预览当前页）
        { kWIAncLeftBottom, 0, UI_ICON_U8("播放.png"),    0.74f, kWIEditActDemo, u8"演示", u8"演示：悬浮窗预览本页", 1.0f },
        // 右上：层级
        { kWIAncRightTop,   0, UI_ICON_U8("层级.png"),    0.74f, kWIEditActLayerSet, u8"层级", u8"层级：打开层级设置", 1.0f },
        // 右中：元件 / 矢量图 / 文本 / 交互 / 模板（用户口径 2026-11-26）：
        //   「图片和按钮合并」→ 一枚【元件】；「矢量图和图片拆开来单独选项」→ 独立一枚【矢量图】；
        //   原来那枚叫「图片」的钮改名为「元件」（它承载各类视觉元件）。
        { kWIAncRightMid,   0, UI_ICON_U8("图片.png"),  0.83f, kWIEditActAssetImg, u8"元件", u8"元件：打开素材选择", 1.0f },
        { kWIAncRightMid,   1, UI_ICON_U8("卡.png"),     0.83f, kWIEditActVector,   u8"矢量图", u8"矢量图：方形/圆/三角/多边形", 1.0f },
        { kWIAncRightMid,   2, UI_ICON("file_text.png"),     0.83f, kWIEditActText, u8"文本", u8"文本：新建文本块", 1.0f },
        { kWIAncRightMid,   3, UI_ICON_U8("交互.png"),    0.91f, kWIEditActInteract, u8"交互", u8"交互：交互模板（开关/滑动条/计数器…）", 1.0f },
        { kWIAncRightMid,   4, UI_ICON_U8("button.png"),       0.83f, kWIEditActTpl, u8"模板", u8"模板：窗口模板（设置/关于/登录…整套层级）", 1.0f },
    };
    *outCount = (int)(sizeof(kDefs) / sizeof(kDefs[0]));
    return kDefs;
}
const WIEditBtnDef* wiEditBtnDefs() { int n = 0; return wiEditBtnDefs(&n); }
int wiEditBtnCount() { int n = 0; wiEditBtnDefs(&n); return n; }

// 图标「图形占比」的实测值：表里那列是旧图写死的（旧图四周留白大），
// 换过图标包后留白变小，照旧值反折算会把图标撑到钮外面。按 alpha 实测一次并缓存。

// 每个锚点的外观：尺寸 + 形状 + 文字是否包在钮里
//   cornerFrac = 圆角 / 边长（0.5 正圆、0 尖角方块）；labelInside = true 时图标在上、文字在下都在钮内
WIEditAnchorStyle wiEditAnchorStyle(int anchor) {
    if (anchor == kWIAncRightMid)   // 右中：方块，图标 + 文字都包在钮里
        return { kWIEditBtnDSquare, kWIEditBtnSquareCorner, true };
    return { kWIEditBtnD, 0.5f, false };   // 其余：圆钮，文字排在钮下方
}

// 该锚点组里有几枚
int wiEditAnchorSlots(int anchor) {
    const WIEditBtnDef* t = wiEditBtnDefs();
    const int n = wiEditBtnCount();
    int c = 0;
    for (int i = 0; i < n; i++) if (t[i].anchor == anchor) c++;
    return c;
}
// 组内步进：横排 = 边长 + 按钮间隔；竖排 = 边长 + 钮底间距 + 文字行高 + 行间
Vec2 wiEditStep(int anchor) {
    const float s = g_uiCtx.scale;
    const WIEditAnchorStyle sty = wiEditAnchorStyle(anchor);
    const float d = sty.size * s;
    if (anchor == kWIAncLeftMid || anchor == kWIAncRightMid) {
        const float extra = sty.labelInside ? kWIEditItemVGap
                                            : (kWIEditLabelGap + kWIEditLabelH + kWIEditItemVGap);
        return Vec2(0.0f, d + extra * s);
    }
    return Vec2(d + kWIEditBtnGap * s, 0.0f);
}
// 每枚钮下面那行文字占的高度（钮底间距 + 行高）
float wiEditLabelRowH() {
    return (kWIEditLabelGap + kWIEditLabelH) * g_uiCtx.scale;
}

// 钮名文字：白字 + 黑描边（字体接口没有描边参数 → 先按 8 邻位各叠一遍黑字，再压白字）
void drawWIEditLabel(RenderDevice* dev, const char* txt, const Rect& lr,
                            float alpha, float px) {
    static const float kDX[8] = { -1, 1, 0, 0, -1, -1, 1, 1 };
    static const float kDY[8] = { 0, 0, -1, 1, -1, 1, -1, 1 };
    const float o = kWIEditLabelOutline * g_uiCtx.scale;
    const Color black(0.0f, 0.0f, 0.0f, 0.9f * alpha);
    for (int k = 0; k < 8; k++)
        wctl::drawTextScaled(dev, g_uiCtx.font, txt,
                             Rect(Vec2(lr.pos.x + kDX[k] * o, lr.pos.y + kDY[k] * o), lr.size),
                             black, px, 1);
    wctl::drawTextScaled(dev, g_uiCtx.font, txt, lr, Color(1.0f, 1.0f, 1.0f, alpha), px, 1);
}

// 角上 / 单枚组的原始定位（横排贴角、竖排按页面居中；不含「给邻组让空档」的处理）
Rect wiEditAnchorRectRaw(const Rect& page, int anchor) {
    const float s   = g_uiCtx.scale;
    const WIEditAnchorStyle sty = wiEditAnchorStyle(anchor);
    const float d   = sty.size * s;
    const float pad = kWIEditBtnPad * s;
    const int   slots = std::max(0, wiEditAnchorSlots(anchor));
    const Vec2  step  = wiEditStep(anchor);
    const bool  vert  = (anchor == kWIAncLeftMid || anchor == kWIAncRightMid);
    const float gw = vert ? d : (float)slots * d + (float)std::max(0, slots - 1) * step.x;
    const float gh = (vert ? (float)slots * d + (float)std::max(0, slots - 1) * step.y : d)
                     + (sty.labelInside ? 0.0f : wiEditLabelRowH());
    const float lx = page.pos.x + pad;
    const float ty = page.pos.y + pad;
    const float rx = page.pos.x + page.size.x - pad - gw;
    const float by = page.pos.y + page.size.y - pad - gh;
    const float my = page.pos.y + (page.size.y - gh) * 0.5f;
    float x = lx, y = ty;
    switch (anchor) {
        case kWIAncLeftMid:     y = my; break;
        case kWIAncLeftBottom:  y = by; break;
        case kWIAncRightTop:    x = rx; break;
        case kWIAncRightMid:    x = rx; y = my; break;
        case kWIAncRightBottom: x = rx; y = by; break;
        default: break;
    }
    return Rect(Vec2(x, y), Vec2(std::max(0.0f, gw), std::max(0.0f, gh)));
}
// 锚点组的外接矩形：脚上的组贴角；竖排（左中 / 右中）在「同侧上下两组让出来的空档」里居中，
// 这样四枚工具钮不会和右上「层级」压在一起（用户口径：居中且靠右）
Rect wiEditAnchorRect(const Rect& page, int anchor) {
    Rect raw = wiEditAnchorRectRaw(page, anchor);
    if (anchor != kWIAncLeftMid && anchor != kWIAncRightMid) return raw;
    const float s   = g_uiCtx.scale;
    const float pad = kWIEditBtnPad * s;
    const float gap = kWIEditItemVGap * s;
    const bool  left = (anchor == kWIAncLeftMid);
    const int   aTop = left ? kWIAncLeftTop : kWIAncRightTop;
    const int   aBot = left ? kWIAncLeftBottom : kWIAncRightBottom;
    float top = page.pos.y + pad;
    float bot = page.pos.y + page.size.y - pad;
    if (wiEditAnchorSlots(aTop) > 0) {
        const Rect t = wiEditAnchorRectRaw(page, aTop);
        top = std::max(top, t.pos.y + t.size.y + gap);
    }
    if (wiEditAnchorSlots(aBot) > 0) {
        const Rect b = wiEditAnchorRectRaw(page, aBot);
        bot = std::min(bot, b.pos.y - gap);
    }
    const float y = top + std::max(0.0f, (bot - top - raw.size.y) * 0.5f);
    return Rect(Vec2(raw.pos.x, y), raw.size);
}
// 单枚按钮外接方框（渲染 / 命中同源；文字不参与命中）
Rect wiEditBtnRect(const Rect& page, int i) {
    const WIEditBtnDef* t = wiEditBtnDefs();
    const int n = wiEditBtnCount();
    if (i < 0 || i >= n) return Rect(Vec2(0, 0), Vec2(0, 0));
    const WIEditBtnDef& dfn = t[i];
    const Rect g = wiEditAnchorRect(page, dfn.anchor);
    const float s = g_uiCtx.scale;
    const float side = wiEditAnchorStyle(dfn.anchor).size * s;
    const Vec2  step = wiEditStep(dfn.anchor);
    const bool  vert = (dfn.anchor == kWIAncLeftMid || dfn.anchor == kWIAncRightMid);
    return vert ? Rect(Vec2(g.pos.x, g.pos.y + (float)dfn.slot * step.y), Vec2(side, side))
                : Rect(Vec2(g.pos.x + (float)dfn.slot * step.x, g.pos.y), Vec2(side, side));
}
// 命中：圆钮按圆心距离判（不吃方框四角）；方块按矩形判；返回命中的表下标，没命中 = -1
int wiEditBtnHitAny(const Rect& page, const Vec2& m) {
    const int n = wiEditBtnCount();
    const WIEditBtnDef* t = wiEditBtnDefs();
    for (int i = 0; i < n; i++) {
        const Rect r = wiEditBtnRect(page, i);
        if (r.size.x <= 0.0f) continue;
        if (wiEditAnchorStyle(t[i].anchor).cornerFrac < 0.5f) {   // 方块
            if (r.contains(m)) return i;
            continue;
        }
        const float cx = r.pos.x + r.size.x * 0.5f;                // 圆
        const float cy = r.pos.y + r.size.y * 0.5f;
        const float rad = r.size.x * 0.5f;
        const float dx = m.x - cx;
        const float dy = m.y - cy;
        if (dx * dx + dy * dy <= rad * rad) return i;
    }
    return -1;
}

// 按「动作」找按钮表下标（别用位置数字：调表顺序就会错位）
int wiEditBtnIndexByAction(int act) {
    const WIEditBtnDef* t = wiEditBtnDefs();
    const int n = wiEditBtnCount();
    for (int i = 0; i < n; i++) if (t[i].action == act) return i;
    return -1;
}

// 按钮可用性：亮 = 可用、灰 = 不可用（用户口径）。
//   · 撤销 / 取消：历史里真有一步才亮；
//   · 返回 / 设置 / 演示：任何比例都能用 —— 否则进了模拟演示档就再也调不回 16:9；
//   · 其余工具：非 16:9 档全灰（只有 16:9 画布能编辑，用户口径 2026-12-06）。
bool wiEditBtnEnabled(const State& st, const WIEditBtnDef& d) {
    if (d.action == kWIEditActUndo) return wiDocCanUndo(st);
    if (d.action == kWIEditActRedo) return wiDocCanRedo(st);
    if (d.action == kWIEditActBack) return true;
    if (d.action == kWIEditActUIFloat) return true;        // 【设置】= 调比例的唯一出口，永远亮
    if (d.action == kWIEditActDemo) return true;           // 【演示】= 预览当前页，任何比例都能用
    return st.sbRatio == 1;
}

} // namespace modpage
} // namespace ui

