#pragma once
// Pages_Directory_Internal.h：UI 模板页内部状态 / 下拉映射 / 布局（namespace directory）
// 从 Pages_Directory.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
#include "PageControls.h"
#include "core/Text.h"     // fmt：拼字符串永不截断
#include "Pages.h"
#include "../MainUI.h"
#include "../win/RegionSystem.h"
#include "../win/WinControls.h"
#include "../win/DropdownSystem.h"
#include "../win/SplitterSystem.h"
#include "../win/TextInputSystem.h"
#include "../win/StyleTpl.h"
#include "../Element.h"
#include <cstdio>
#include <cmath>

namespace ui {
namespace directory {

static const char* TITLE = u8"UI 控件模板 · 两个交互演示区（控件点/拖/切即时生效；分割线可拖）";
static const char* REGION_ID = "directory_main";

// 页面内的下拉槽位（idx 即 ctrlField 的映射；开关形状与扩展图案分列 2/3）
enum DD { DD_BTN = 0, DD_SLIDER, DD_SW, DD_SWEX, DD_BALL, DD_SPLIT, DD_SCROLL, DD_RING, DD_COUNT };

// 区域①四行控件类型（区域④另有"环形进度"独立行，见下）
enum Ctrl { C_BTN = 0, C_SLIDER, C_SW, C_BALL, C_ROWCOUNT };

static const char* ROW_NAME[] = { u8"按钮", u8"滑动条", u8"开关", u8"悬浮球" };

// 行索引(Ctrl) → 下拉槽位(DD) 映射。
// 禁止直接用行索引当 DD 槽位：DD_SWEX 插在 DD_SW 与 DD_BALL 之间，
// 会让「悬浮球」行(行 3)错接到 DD_SWEX —— 下拉显示成"开关扩展图案"、
// 落库还写错字段（用户报"右侧下拉按钮调节风格参数不对"之根因）。
inline int rowDD(int row) {
    switch (row) {
        case C_BTN:    return DD_BTN;
        case C_SLIDER: return DD_SLIDER;
        case C_SW:     return DD_SW;
        case C_BALL:   return DD_BALL;
        default:       return DD_RING;   // C_RING
    }
}

// 下拉数据源：按 DD 槽位取 名称/数量/字段（g_uiCtx 是转发宏，字段只能运行期取址）
static const char* const* ddNames(int i) {
    switch (i) {
        case DD_BTN:    return tpl::button::NAMES;
        case DD_SLIDER: return tpl::slider::NAMES;
        case DD_SW:     return tpl::sw::NAMES;
        case DD_SWEX:   return tpl::swExtra::NAMES;
        case DD_BALL:   return tpl::ball::NAMES;
        case DD_SPLIT:  return tpl::splitter::NAMES;
        case DD_SCROLL: return tpl::scrollbar::NAMES;
        case DD_RING:   return tpl::ring::NAMES;
    }
    return nullptr;
}
inline int ddCount(int i) {
    switch (i) {
        case DD_BTN:    return tpl::button::COUNT;
        case DD_SLIDER: return tpl::slider::COUNT;
        case DD_SW:     return tpl::sw::COUNT;
        case DD_SWEX:   return tpl::swExtra::COUNT;
        case DD_BALL:   return tpl::ball::COUNT;
        case DD_SPLIT:  return tpl::splitter::COUNT;
        case DD_SCROLL: return tpl::scrollbar::COUNT;
        case DD_RING:   return tpl::ring::COUNT;
    }
    return 0;
}
inline int* ddField(int i) {
    switch (i) {
        case DD_BTN:    return &g_uiCtx.btnStyle;
        case DD_SLIDER: return &g_uiCtx.sliderStyle;
        case DD_SW:     return &g_uiCtx.switchStyle;
        case DD_SWEX:   return &g_uiCtx.switchExtra;
        case DD_BALL:   return &g_uiCtx.ballStyle;
        case DD_SPLIT:  return &g_uiCtx.splitterStyle;
        case DD_SCROLL: return &g_uiCtx.scrollbarStyle;
        case DD_RING:   return &g_uiCtx.ringStyle;
    }
    return nullptr;
}

// ---- 区域⑤ 行尾「模板」下拉数据源：按控件样例种类(kind) 取 名称/数量/字段 ----
// 全项目控件在此一览（数据源仍是 StyleTpl.h 单源；报编号即调用）
static const char* const* ddExNames(int kind) {
    switch (kind) {
        case tpl::K_TAB:      return tpl::tab::NAMES;
        case tpl::K_SIDE:     return tpl::side::NAMES;
        case tpl::K_SEG:      return tpl::seg::NAMES;
        case tpl::K_STEPPER:  return tpl::stepper::NAMES;
        case tpl::K_INPUT:    return tpl::input::NAMES;
        case tpl::K_CHECK:    return tpl::check::NAMES;
        case tpl::K_PROGRESS: return tpl::progress::NAMES;
        case tpl::K_DROPDOWN: return tpl::dropdown::NAMES;
    }
    return nullptr;
}
inline int ddExCount(int kind) {
    switch (kind) {
        case tpl::K_TAB:      return tpl::tab::COUNT;
        case tpl::K_SIDE:     return tpl::side::COUNT;
        case tpl::K_SEG:      return tpl::seg::COUNT;
        case tpl::K_STEPPER:  return tpl::stepper::COUNT;
        case tpl::K_INPUT:    return tpl::input::COUNT;
        case tpl::K_CHECK:    return tpl::check::COUNT;
        case tpl::K_PROGRESS: return tpl::progress::COUNT;
        case tpl::K_DROPDOWN: return tpl::dropdown::COUNT;
    }
    return 0;
}
inline int* ddExField(int kind) {
    switch (kind) {
        case tpl::K_TAB:      return &g_uiCtx.tabStyle;
        case tpl::K_SIDE:     return &g_uiCtx.sideStyle;
        case tpl::K_SEG:      return &g_uiCtx.segStyle;
        case tpl::K_STEPPER:  return &g_uiCtx.stepperStyle;
        case tpl::K_INPUT:    return &g_uiCtx.inputStyle;
        case tpl::K_CHECK:    return &g_uiCtx.checkStyle;
        case tpl::K_PROGRESS: return &g_uiCtx.progressStyle;
        case tpl::K_DROPDOWN: return &g_uiCtx.dropdownStyle;
    }
    return nullptr;
}

// ---- 页面私有状态 ----
// 区域⑤ 行数上限（名录中 kind≠K_NONE 的条目数封顶；render/click/hover/state 统一）
static constexpr int EX_MAX = 8;
enum Hit { HIT_NONE = -1, HIT_BTN = 0, HIT_SLIDER, HIT_SW, HIT_BALL, HIT_RING,
           HIT_EX_TAB, HIT_EX_SIDE, HIT_EX_SEG, HIT_EX_STEP_M, HIT_EX_STEP_V,
           HIT_EX_STEP_P, HIT_EX_INPUT, HIT_EX_CHECK };

struct State {
    int   sel[DD_COUNT];      // 各下拉当前选中（游戏ID 索引）
    bool  dirty[DD_COUNT];    // 值变化待落库
    bool  init = false;
    // 区域①交互量（真控件活数据）
    int   btnClicks = 0;      // 按钮点击次数（点击可见反馈）
    float sliderVal = 0.6f;   // 滑动条值 0~1
    bool  swOn = true;        // 开关
    bool  ballOn = true;      // 悬浮球高亮
    bool  dragSlider = false; // 滑动条拖拽中（click 消费后框架转发 drag）
    int   hover = HIT_NONE;   // 命中项
    bool  btnPressed = false; // 按钮按下态
    // 区域②分割线（屏幕 y；系统拖动直写）
    float spPos = 0;
    bool  spInited = false;
    float spLastDy = 0;       // 上帧滚动量（分割线 y 滚动补偿）
    // 区域④ 进度模板（下载进度 = 条形 / 点击切换加载 = 环形）
    float ringAnim = 0.0f;    // 动画时钟（render 期 env.dt 推进；进度循环 + 环形旋转共用）
    bool  loading = true;     // 环形：true 加载态 / false 进度态（点击切换）
    // 区域⑤ 其余控件交互量（真控件活数据——非静态样例，全部可交互）
    EditText exInput{u8"输入框（示例）", 64, TEXT_ANY};  // 输入框（系统 TextInputSystem 托管编辑）
    int   exTab   = 0;        // 页签选中索引（页签 A/B）
    int   exSeg   = 0;        // 分段按钮选中段（视图模式 列表/网格/详情）
    float exStepVal = 42.0f;  // 计数器数值（支持小数 / 负数）
    EditText exStepEdit{u8"0", 16, TEXT_NUM};   // 计数器数值输入框（系统托管；点击数值区即可编辑）
    bool  exSide  = false;    // 侧栏项选中
    bool  exCheck = true;     // 复选框
    int   hoverPart = -1;     // 命中行内子部件（计数器 −/＋/数值、分段段号等）
    // 区域⑤ 每行「模板」下拉（索引即游戏ID；选完写回该控件族全局字段）
    int   exSel[EX_MAX]   = {0};
    bool  exDirty[EX_MAX] = {false};
    // 下拉按钮样例：真下拉（独立状态；点击展开，展示当前模板绘制）
    int   dsSel = 0;          // 样例下拉选中项索引
    bool  dsDirty = false;
};

// 计数器数值 → 输入框文本（%g 去尾零，支持负数/小数；−/＋ 步进与提交后回写共用单源）
inline void exStepSync(State& st) {
    char b[32];
    snprintf(b, sizeof(b), "%g", (double)st.exStepVal);
    st.exStepEdit.buf = b;
    st.exStepEdit.caret = (int)st.exStepEdit.buf.size();
}

// ---- 几何单源（render/click/hover 共用；逻辑坐标）----
struct Layout {
    Rect area1, area2;                    // 两块演示区底板
    Rect nameR[C_ROWCOUNT];               // 行·名称
    Rect ctlR[C_ROWCOUNT];                // 行·真控件区
    Rect idR[C_ROWCOUNT];                 // 行·游戏ID 徽标
    Rect drop1R[C_ROWCOUNT];              // 行·主风格下拉
    Rect drop2R;                          // 开关行·扩展图案下拉
    Rect demo;                            // 区域②：两面板演示区
    Rect spDropR;                         // 区域②：分割线风格下拉
    Rect area3;                           // 区域③：滚动条交互台底板
    Rect scrollBox;                       // 区域③：内嵌滚动容器（真滚动条）
    Rect scDropR;                         // 区域③：滚动条风格下拉
    Rect scBadgeR;                        // 区域③：系统滚动条#N 徽标
    Rect area4;                           // 区域④：进度模板底板（区域③下面）
    Rect pvNameR[2], pvCtlR[2];           // 区域④：两行 名称 / 真控件区
    Rect pvIdR[2],   pvDropR[2];          // 区域④：两行 游戏ID 徽标 / 模板下拉
    // 区域⑤：其余控件（命名+编号）——名录中 kind≠K_NONE 的项各一行
    static constexpr int EX_MAX = 8;
    Rect area5;
    Rect exNameR[EX_MAX], exCtlR[EX_MAX], exIdR[EX_MAX];
    Rect exDropR[EX_MAX];                 // 区域⑤：行尾「模板」下拉（游戏ID 切换）
    Rect exPart[EX_MAX][4];               // 行内子部件矩形（页签×2/分段×3/计数器三键/输入框/复选框）
    int  exPartN[EX_MAX] = {0};           // 各行子部件数（render/click/hover 单源）
    int  exCount = 0;                     // 实际行数（名录中 kind≠K_NONE 的条目数）
    float contentH = 0;
};

inline Rect tr(const Rect& r, float dy) { return Rect(Vec2(r.pos.x, r.pos.y + dy), r.size); }

// ---- 区域⑤：「其余控件」条目直接从全控件名录（StyleTpl.h 单源）取，页面零硬编码名字 ----
// 名录中 kind != K_NONE 的项 = 需要在区域⑤呈现样例的控件（页签/侧栏/分段/计数器/输入框/复选框/条形进度）
inline int exCount() {
    int n = 0; const tpl::ControlEntry* r = tpl::controlRoster(n);
    int k = 0;
    for (int i = 0; i < n; i++) if (r[i].kind != tpl::K_NONE) k++;
    return k;
}
static const tpl::ControlEntry* exEntry(int i) {
    int n = 0; const tpl::ControlEntry* r = tpl::controlRoster(n);
    int k = 0;
    for (int j = 0; j < n; j++)
        if (r[j].kind != tpl::K_NONE) { if (k == i) return &r[j]; k++; }
    return nullptr;
}

// ---- 行内子部件矩形（逻辑坐标；render/click/hover 单源切分） ----
// 返回子部件数；out 由调用方提供 4 槽。
inline int exParts(int kind, const Rect& cr, float s, Rect out[4]) {
    switch (kind) {
        case tpl::K_TAB: {          // 两个页签项
            float w = 104.0f * s, gap = 6.0f * s;
            out[0] = Rect(Vec2(cr.pos.x, cr.pos.y), Vec2(w, cr.size.y));
            out[1] = Rect(Vec2(cr.pos.x + w + gap, cr.pos.y), Vec2(w, cr.size.y));
            return 2;
        }
        case tpl::K_SIDE:           // 一个侧栏项
            out[0] = Rect(cr.pos, Vec2(150.0f * s, cr.size.y)); return 1;
        case tpl::K_SEG: {          // 视图模式：三段（列表/网格/详情）
            float w = 170.0f * s / 3.0f;
            for (int j = 0; j < 3; j++)
                out[j] = Rect(Vec2(cr.pos.x + w * (float)j, cr.pos.y), Vec2(w, cr.size.y));
            return 3;
        }
        case tpl::K_STEPPER: {      // − 值 ＋
            float bw = 34.0f * s, vw = 64.0f * s, h = cr.size.y;
            out[0] = Rect(Vec2(cr.pos.x,           cr.pos.y), Vec2(bw, h));
            out[1] = Rect(Vec2(cr.pos.x + bw,      cr.pos.y), Vec2(vw, h));
            out[2] = Rect(Vec2(cr.pos.x + bw + vw, cr.pos.y), Vec2(bw, h));
            return 3;
        }
        case tpl::K_INPUT:          // 输入框
            out[0] = Rect(cr.pos, Vec2(230.0f * s, cr.size.y)); return 1;
        case tpl::K_CHECK: {        // 复选框（点击区含右侧文字）
            float d = cr.size.y; if (d > 22.0f * s) d = 22.0f * s;
            out[0] = Rect(cr.pos, Vec2(d + 10.0f * s + 96.0f * s, cr.size.y));
            return 1;
        }
        case tpl::K_DROPDOWN:       // 下拉按钮样例（真下拉，按钮宽 220）
            out[0] = Rect(cr.pos, Vec2(220.0f * s, cr.size.y)); return 1;
        default: return 0;          // K_PROGRESS 等：纯显示，无子部件
    }
}

// 命中区域⑤ 行内子部件：返回 true 并写出行号/部件号
inline bool exHit(const Layout& L, const Vec2& lm, int& rowOut, int& partOut) {
    for (int i = 0; i < L.exCount; i++)
        for (int j = 0; j < L.exPartN[i]; j++)
            if (L.exPart[i][j].contains(lm)) { rowOut = i; partOut = j; return true; }
    return false;
}

inline Layout layout(PageEnv& env) {
    Layout L;
    float s  = env.scale();
    float cx = env.content.pos.x;
    // 全局规划自动适配：区域系统按当前滚动条模板为内容让位（换模板自动改可用宽）
    float cw = g_regions.getContentW(env.vwin().id, REGION_ID);
    if (cw <= 0.0f) cw = env.content.size.x;   // 首帧尚无区域 → 临时全宽

    const float pad    = 12.0f * s;
    const float header = 24.0f * s;
    const float rowH   = 46.0f * s;
    const float dropW  = 240.0f * s;      // 右侧"编号/风格"下拉区总宽
    const float idW    = 116.0f * s;
    const float nameX  = cx + 14.0f * s;
    const float nameW  = 108.0f * s;
    const float dropX  = cx + cw - dropW - 12.0f * s;
    const float idX    = dropX - idW - 14.0f * s;
    const float ctlX   = nameX + nameW + 10.0f * s;
    const float ctlW   = idX - ctlX - 14.0f * s;

    float y = env.content.pos.y + 8.0f * s;
    // 页标题占位（绘制在 render）
    y += 24.0f * s + 8.0f * s;

    // ---- 区域① 控件交互台 ----
    // （枚举 → 浮点显式转换：GCC 16 对 enum-float 混算发弃用警告）
    L.area1 = Rect(Vec2(cx, y), Vec2(cw, pad * 2 + header + rowH * (float)C_ROWCOUNT));
    float ry = L.area1.pos.y + pad + header;
    for (int i = 0; i < C_ROWCOUNT; i++) {
        L.nameR[i] = Rect(Vec2(nameX, ry), Vec2(nameW, rowH));
        L.ctlR[i]  = Rect(Vec2(ctlX,  ry + 8.0f * s), Vec2(ctlW, rowH - 16.0f * s));
        L.idR[i]   = Rect(Vec2(idX,   ry + (rowH - 26.0f * s) * 0.5f), Vec2(idW, 26.0f * s));
        if (i == C_SW) {
            // 开关：形状 + 图案 两个窄下拉并排
            float halfW = (dropW - 8.0f * s) * 0.5f;
            L.drop1R[i] = Rect(Vec2(dropX, ry + (rowH - 30.0f * s) * 0.5f), Vec2(halfW, 30.0f * s));
            L.drop2R    = Rect(Vec2(dropX + halfW + 8.0f * s, ry + (rowH - 30.0f * s) * 0.5f),
                               Vec2(halfW, 30.0f * s));
        } else {
            L.drop1R[i] = Rect(Vec2(dropX, ry + (rowH - 30.0f * s) * 0.5f), Vec2(dropW, 30.0f * s));
        }
        ry += rowH;
    }

    // ---- 区域② 分割线交互台 ----
    y = L.area1.pos.y + L.area1.size.y + 16.0f * s;
    const float demoH = 150.0f * s;
    L.area2 = Rect(Vec2(cx, y), Vec2(cw, pad * 2 + header + demoH));
    L.demo  = Rect(Vec2(cx + pad, L.area2.pos.y + pad + header), Vec2(cw - pad * 2, demoH));
    L.spDropR = Rect(Vec2(dropX, L.area2.pos.y + pad + (header - 30.0f * s) * 0.5f),
                     Vec2(dropW, 30.0f * s));

    // ---- 区域③ 滚动条交互台（内嵌真滚动容器 + 模板切换下拉）----
    y = L.area2.pos.y + L.area2.size.y + 16.0f * s;
    const float scHead = 34.0f * s;        // 头行（标题 + 徽标 + 下拉）
    const float scH    = 170.0f * s;       // 滚动容器高（列表远超此高 → 自动生滚动条）
    L.area3 = Rect(Vec2(cx, y), Vec2(cw, pad * 2 + scHead + scH));
    L.scrollBox = Rect(Vec2(cx + pad, L.area3.pos.y + pad + scHead), Vec2(cw - pad * 2, scH));
    L.scDropR   = Rect(Vec2(dropX, L.area3.pos.y + pad + (scHead - 30.0f * s) * 0.5f),
                       Vec2(dropW, 30.0f * s));
    L.scBadgeR  = Rect(Vec2(idX,   L.area3.pos.y + pad + (scHead - 26.0f * s) * 0.5f),
                       Vec2(idW, 26.0f * s));

    // ---- 区域④ 进度模板（下载进度 = 条形 / 点击切换加载 = 环形），在区域③下面 ----
    y = L.area3.pos.y + L.area3.size.y + 16.0f * s;
    const float pvRowH = 80.0f * s;   // 行加高：给大号环形进度留出完整空间
    L.area4 = Rect(Vec2(cx, y), Vec2(cw, pad * 2 + header + pvRowH * 2.0f));
    {
        float py = L.area4.pos.y + pad + header;
        for (int i = 0; i < 2; i++) {
            L.pvNameR[i] = Rect(Vec2(nameX, py), Vec2(nameW, pvRowH));
            L.pvCtlR[i]  = Rect(Vec2(ctlX,  py + 8.0f * s), Vec2(ctlW, pvRowH - 16.0f * s));
            L.pvIdR[i]   = Rect(Vec2(idX,   py + (pvRowH - 26.0f * s) * 0.5f), Vec2(idW, 26.0f * s));
            L.pvDropR[i] = Rect(Vec2(dropX, py + (pvRowH - 30.0f * s) * 0.5f), Vec2(dropW, 30.0f * s));
            py += pvRowH;
        }
    }

    // ---- 区域⑤ 其余控件（命名+编号）：名录中 kind≠K_NONE 的项各一行 ----
    y = L.area4.pos.y + L.area4.size.y + 16.0f * s;
    const float exRowH = 56.0f * s;
    L.exCount = exCount();
    if (L.exCount > Layout::EX_MAX) L.exCount = Layout::EX_MAX;
    L.area5 = Rect(Vec2(cx, y), Vec2(cw, pad * 2 + header + exRowH * (float)L.exCount));
    {
        float ey = L.area5.pos.y + pad + header;
        for (int i = 0; i < L.exCount; i++) {
            L.exNameR[i] = Rect(Vec2(nameX, ey), Vec2(nameW, exRowH));
            L.exCtlR[i]  = Rect(Vec2(ctlX,  ey + 8.0f * s), Vec2(ctlW, exRowH - 16.0f * s));
            L.exIdR[i]   = Rect(Vec2(idX,   ey + (exRowH - 26.0f * s) * 0.5f), Vec2(idW, 26.0f * s));
            L.exDropR[i] = Rect(Vec2(dropX, ey + (exRowH - 30.0f * s) * 0.5f), Vec2(dropW, 30.0f * s));
            const tpl::ControlEntry* e = exEntry(i);
            L.exPartN[i] = e ? exParts(e->kind, L.exCtlR[i], s, L.exPart[i]) : 0;
            ey += exRowH;
        }
    }

    L.contentH = (L.area5.pos.y + L.area5.size.y) - env.content.pos.y + 16.0f * s;
    return L;
}

} // namespace directory
} // namespace ui
