// 元素属性面板：内容区绘制（drawElemPropBody，通用 / 专属 / 其他 三页签）
// 2026-12-11 结构整理（纯搬家）：
//   ① 行画法（格 / 收行 / 分组标题 / 普通行 / 数字行 / 下拉行 / 开关行 / 颜色行）收成 PropBody 的成员函数
//      —— 全面板只有这一套行画法，任何分区都不许再手画一遍。
//   ② 三页签 → 三个具名函数；每个分区 → 一个具名函数；交互控件的参数按 wctl::paramRows 的行类型派发。
#include "ElemPropPanel_Internal.h"
#include "core/Text.h"
#include "ElemPropPanel_Body.h"

namespace ui {
namespace elemp {

// 内容区排版器：所有分区共享同一套游标（y / rowTop / pend）与行画法。
//   成员名与旧局部变量一一对应，方便对照改前代码。

// ============================================================
// 行画法：全面板唯一实现（格 / 收行 / 整宽收行 / 分组标题 / 普通行 / 数字行 / 下拉行 / 开关行 / 颜色行）
// ============================================================
Rect PropBody::cellRect(float h) {
    // 新的一网格行从「当前 y」起：整宽块（分组标题 / 九宫格 / 卡片）自己推过 y 之后，
    // 这里自动把网格基线接上，不依赖每个块手动同步 rowTop（否则 y 会被拉回去、整段叠在一起，
    // 看起来就像「点一个分组好几个一起折叠」）。
    if (pend == 0) rowTop = y;
    return Rect(Vec2(body.pos.x + (colWid + colGap) * (float)pend, rowTop), Vec2(colWid, h));
}

void PropBody::cellDone() {
    pend++;
    if (pend >= nCol) { pend = 0; y = rowTop + RH * s + RG * s; rowTop = y; }
}

void PropBody::fullRow() {
    if (pend > 0) { pend = 0; y = rowTop + RH * s + RG * s; }
    rowTop = y;
}

void PropBody::section(const char* text, int ctl, int secIdx, float topPad) {
    fullRow();
    y += topPad; rowTop = y;
    const Rect r(Vec2(body.pos.x, y), Vec2(cw, SH * s));
    wctl::drawTextScaled(dev, g_uiCtx.font, text, r, withA(pSub(), alpha), 15.0f, 0);
    const Rect chev(Vec2(r.pos.x + cw - 30.0f * s, r.pos.y + 2.0f * s), Vec2(26.0f * s, 26.0f * s));
    drawRoundedRect(dev, chev, withA(pRow(), alpha), 7.0f * s);
    drawChevron(dev, chev, !st.secCollapsed[secIdx], alpha);
    pushHit(st, body, r, ctl);
    y += SH * s; rowTop = y;
}

void PropBody::row(const char* label, const char* value, int ctl) {
    const Rect r = cellRect(RH * s);
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    // 左右两栏：行名占 labW，值占余下全部（右对齐），两栏宽度由版式条调
    const float lw = r.size.x * labW;
    wctl::drawTextScaled(dev, g_uiCtx.font, label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                              Vec2(lw - 12.0f * s, r.size.y)),
                         withA(pInk(), alpha), TX, 0);
    if (value && value[0])
        wctl::drawTextScaled(dev, g_uiCtx.font, value,
                             Rect(Vec2(r.pos.x + lw, r.pos.y),
                                  Vec2(r.size.x - lw - 12.0f * s, r.size.y)),
                             withA(pInk(), alpha), TX, 2);
    pushHit(st, body, r, ctl);
    cellDone();
}

void PropBody::numRow(const char* label, const std::string& val, int ctlMinus, int ctlPlus, int ctlVal) {
    const Rect r = cellRect(RH * s);
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    // 左右两栏：行名占 labW，计数器吃满右侧余宽（− 值 ＋ 三段铺开，不再被行名挤窄）
    const float lw = r.size.x * labW;
    wctl::drawTextScaled(dev, g_uiCtx.font, label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                              Vec2(lw - 12.0f * s, r.size.y)),
                         withA(pInk(), alpha), TX, 0);
    // 计数器几何（与系统计数器同比例：两端按钮 ≈ 1.1 倍高，中间留出输入位）
    const float bandY = r.pos.y + 4.0f * s;
    const float bandH = RH * s - 10.0f * s;
    const float hgt = std::max(10.0f * s, bandH);
    const float avail = std::max(60.0f * s, r.size.x - lw - 12.0f * s);
    const float bw = std::min(hgt * 1.1f, avail * 0.22f);
    const float vw = std::max(36.0f * s, std::min(avail - bw * 2.0f, hgt * 3.0f));
    const Rect grp(Vec2(r.pos.x + r.size.x - 12.0f * s - (bw * 2.0f + vw), bandY),
                   Vec2(bw * 2.0f + vw, hgt));
    const Rect bm(grp.pos, Vec2(bw, hgt));
    const Rect bv(Vec2(grp.pos.x + bw, grp.pos.y), Vec2(vw, hgt));
    const Rect bp(Vec2(grp.pos.x + bw + vw, grp.pos.y), Vec2(bw, hgt));
    const TextInputSystem& sys = g_winMgr.textInput();
    const bool editing = (st.numFieldCtl == ctlVal) && sys.focused(st.numEdit);
    wctl::drawStepper(dev, bm, bv, bp, editing ? st.numEdit.buf.c_str() : val.c_str(),
                      false, false, g_uiCtx.font, g_uiCtx.bigFont,
                      editing, editing && sys.caretOn(), st.numEdit.caret, false,
                      wctl::kWinFontScale, nullptr, 0, 0.0f);
    pushHit(st, body, bm, ctlMinus);
    pushHit(st, body, bv, ctlVal);
    pushHit(st, body, bp, ctlPlus);
    cellDone();
}

void PropBody::dropRowG(const char* label, const char* value, const char* const* items, int n, int selected,
                        int* target, const char* ddId, float valW) {
    const Rect r = cellRect(RH * s);
    bool open = false;
    if (items && n > 0 && target) {
        DropdownRequest req;
        req.btnRect = r;
        req.items = items;
        req.itemCount = n;
        req.selected = selected;
        req.target = target;
        req.id = ddId;
        req.font = g_uiCtx.font;
        // 弹层限制在面板上下边之间（系统按 upBound/downBound 自动翻转 + 裁剪）
        req.upBound = panel.pos.y + kHeadH * s;
        req.downBound = panel.pos.y + panel.size.y;
        req.fontSize = TX;
        req.drawButton = false;
        open = g_dropdowns.draw(dev, win, req, alpha);
    }
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    if (open) drawRoundedBorder(dev, r, withA(pBlue(), alpha), g_uiCtx.borderWidth(), kRowR * s);
    // 左右两栏：行名占 labW，值 + 箭头排在右侧余宽里
    //   （valW 只保留在签名上：值现在是「吃满余宽」，不再按固定宽度截断）
    const float lw = r.size.x * labW;
    (void)valW;
    const float vwAvail = std::max(40.0f * s, r.size.x - lw - 12.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                              Vec2(lw - 12.0f * s, r.size.y)),
                         withA(pInk(), alpha), TX, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font, value,
                         Rect(Vec2(r.pos.x + lw, r.pos.y),
                              Vec2(std::max(30.0f * s, vwAvail - 30.0f * s), r.size.y)),
                         withA(pSub(), alpha), TX, 2);
    iconPng(dev, open ? "chevron_up" : "chevron_down",
            Rect(Vec2(r.pos.x + r.size.x - 34.0f * s, r.pos.y + 9.0f * s),
                 Vec2(24.0f * s, 26.0f * s)), alpha, pSub(), 0.56f);
    cellDone();
}

void PropBody::dropRow(const char* label, const char* value, int ctl) {
    const int slot = dropSlotOf(ctl);
    int n = 0;
    const char* const* items = dropItems(st, ctl, n);
    if (slot < 0 || !items || n <= 0) {   // 没有选项：只画行（不挂系统，避免空弹层）
        const Rect r = cellRect(RH * s);
        drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
        cellDone();
        return;
    }
    syncDropSlot(st, ctl, st.ddVal[slot], st.ddSeen[slot]);
    char id[32];
    std::snprintf(id, sizeof(id), "elemp_dd_%d", ctl);
    dropRowG(label, value, items, n, st.ddVal[slot], &st.ddVal[slot], id);
}

void PropBody::switchRow(const char* label, bool on, int ctl) {
    const Rect r = cellRect(RH * s);
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    // 左右两栏：行名占 labW，开关钉在行尾
    const float lw = r.size.x * labW;
    wctl::drawTextScaled(dev, g_uiCtx.font, label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                              Vec2(std::max(40.0f * s, lw - 12.0f * s), r.size.y)),
                         withA(pInk(), alpha), TX, 0);
    drawSwitch(dev, Rect(Vec2(r.pos.x + r.size.x - 58.0f * s, r.pos.y + 10.0f * s),
                         Vec2(46.0f * s, 24.0f * s)), on, alpha);
    pushHit(st, body, r, ctl);
    cellDone();
}

// 颜色行：左「这一行改的是哪个颜色」+ 中色值 + 右色块（用户口径 2026-12-05：
//   · 行名必须写出来，否则不知道这行调的是哪个颜色；
//   · 右端那对上下箭头删掉（长得像排序按钮、按了没反应）；
//   · 没设过专属色的行一律显示「跟随 」+ 系统现查色，色块用跟随外圈，一眼看出不是固定色。
void PropBody::colorRow(const char* label, const Color& col, int ctl, int role, bool sysFollow) {
    const bool follow = (role > 0) || sysFollow;
    const Rect r = cellRect(RH * s);
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    const float bandY = r.pos.y;
    const float bandH = r.size.y;
    const float swH = 24.0f * s;
    const Rect sw(Vec2(r.pos.x + r.size.x - 12.0f * s - 46.0f * s, r.pos.y + 10.0f * s),
                  Vec2(46.0f * s, swH));
    auto hx = [](float v) {
        int i = (int)(v * 255.0f + 0.5f);
        return std::min(255, std::max(0, i));
    };
    const int R8 = hx(col.r), G8 = hx(col.g), B8 = hx(col.b), A8 = hx(col.a);
    char valt[48];
    if (g_colFmt == 0) {
        if (wctl::g_ctlShowAlpha > 0)
            std::snprintf(valt, sizeof valt, "#%02X%02X%02X-%d", R8, G8, B8, A8);
        else
            std::snprintf(valt, sizeof valt, "#%02X%02X%02X", R8, G8, B8);
    } else {
        if (wctl::g_ctlShowAlpha > 0)
            std::snprintf(valt, sizeof valt, "(%d,%d,%d)-%d", R8, G8, B8, A8);
        else
            std::snprintf(valt, sizeof valt, "(%d,%d,%d)", R8, G8, B8);
    }
    // 跟随态：值文本前加「跟随」——面板里唯一能区分「跟随系统」与「裸色」的标记
    const std::string vbuf = follow ? ui::fmt(u8"跟随 %s", valt) : std::string();
    const char* shownVal = follow ? vbuf.c_str() : valt;
    // 行名（左）：改的是哪个颜色，写在这一行的最左边（宽度跟版式条的列宽走）
    const float lw = std::max(48.0f * s, r.size.x * labW - 12.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y), Vec2(lw, r.size.y)),
                         withA(pInk(), 0.92f * alpha), TX, 0);
    // 值文本（行名右侧，右端让出色块），宽度不够就缩字号塞进去
    const float vx0 = r.pos.x + 12.0f * s + lw + 6.0f * s;
    const Rect vt(Vec2(vx0, bandY), Vec2(std::max(40.0f * s, sw.pos.x - 8.0f * s - vx0), bandH));
    float vpx = TX * 0.92f;
    if (Font* vf = g_uiCtx.font) {
        const float w1 = wctl::measureTextScaled(vf, shownVal, 1.0f);
        if (w1 > 0.0f) vpx = std::min(vpx, vt.size.x * 0.96f / w1);
    }
    wctl::drawTextScaled(dev, g_uiCtx.font, shownVal, vt,
                         withA(follow ? pBlue() : pInk(), 0.92f * alpha), vpx, 0);
    // 点行里任何地方 = 开调色板（整行一个命中，够大；右端不再有别的按钮）
    pushHit(st, body, r, ctl);
    // 色块走系统统一画法：正常色整块铺满；跟随态外圈跟随色 + 中间写「跟随」
    wctl::drawColorSwatch(dev, sw, col, alpha, follow);
    cellDone();
}

// ============================================================
// 三页签：只做分派，画法都在下面的分区里
// ============================================================
void PropBody::paintTabCommon() {
    secBase();
    secImage();
    secColorRow();
    secOpacity();
    secSizeRows();
    secPos();
    secRot();
}

void PropBody::paintTabOwn() {
    secAsset();
    secVector();
    secTextBrief();
    secKind3();
    secTextContent();
    secTextStyle();
}

void PropBody::paintTabOther() {
    secUiId();
}

// ============================================================
// 通用页分区（tab 0）
// ============================================================
// 基础：名称 / 显隐 / 文本入口（折叠 0）
void PropBody::secBase() {
    // ================= 通用（所有元素共有：名称 / 图片 / 颜色 / 不透明度 / 结构） =================
    section(u8"基础", kCtlSecBase, 0, 0.0f);
    if (!st.secCollapsed[0]) {
        // 名称行：灰条（名称 + 可编辑值）+ 右侧独立的眼睛钮
        fullRow();
        const Rect r(Vec2(body.pos.x, y), Vec2(cw - 48.0f * s, RH * s));
        drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"名称",
                             Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                                  Vec2(std::max(28.0f * s, r.size.x * labW - 12.0f * s), r.size.y)),
                             withA(pInk(), alpha), TX, 0);
        const float nvx = r.pos.x + r.size.x * labW;
        const Rect vr(Vec2(nvx, r.pos.y + 6.0f * s),
                      Vec2(std::max(40.0f * s, r.pos.x + r.size.x - 6.0f * s - nvx), r.size.y - 12.0f * s));
        const TextInputSystem& sys = g_winMgr.textInput();
        const bool focused = sys.focused(st.nameEdit);
        st.nameBox = vr;
        if (focused) {
            // 编辑态：值左对齐 + 光标（系统给相位与字节位置，这里只画）
            drawRoundedRect(dev, vr, withA(Color(1, 1, 1, 1), alpha), 6.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, st.nameEdit.buf.c_str(), vr,
                                 withA(pInk(), alpha), TX, 0);
            if (sys.caretOn()) {
                const float cx = vr.pos.x + 6.0f * s +
                    wctl::caretXFromByte(g_uiCtx.font, st.nameEdit.buf.c_str(),
                                         st.nameEdit.caret, TX);
                drawRect(dev, Rect(Vec2(cx, vr.pos.y + 4.0f * s),
                                   Vec2(1.4f * s, vr.size.y - 8.0f * s)),
                         withA(pInk(), alpha));
            }
        } else {
            const char* shown = st.nameEdit.buf.empty() ? st.v.name.c_str()
                                                        : st.nameEdit.buf.c_str();
            wctl::drawTextScaled(dev, g_uiCtx.font, shown, vr,
                                 withA(st.nameEdit.buf.empty() ? pSub() : pInk(), alpha),
                                 TX, 2);
        }
        pushHit(st, body, r, kCtlName);     // 点灰条任意处 = 进入编辑
        const Rect eye(Vec2(body.pos.x + cw - 42.0f * s, r.pos.y + 5.0f * s),
                       Vec2(42.0f * s, RH * s - 10.0f * s));
        drawRoundedRect(dev, eye, withA(Color(0.86f, 0.86f, 0.86f, 1.0f), alpha), kRowR * s);
        // 眼睛：PNG（view / hide），不再画「眼眶 + 圆瞳 + 斜杠」
        iconPng(dev, st.v.visible ? "view" : "hide", eye, alpha, pInk(), 0.60f);
        pushHit(st, body, eye, kCtlEye);
        y += RH * s + RG * s; rowTop = y;
    }
}

// 图片：只给图片类（kind 0；旧档 kind 1 且没有形态的按钮也算）
void PropBody::secImage() {
    // 「图片」分组只给图片类（kind 0；旧档 kind 1 且没有形态的按钮也算图片）。
    // 文本 / 交互 / 矢量图都不是贴图，不显示这块（用户口径 2026-11-26）
    if (st.v.kind == 0 || (st.v.kind == 1 && st.v.shape == 0)) {
    section(u8"图片", kCtlSecImg, 1, 4.0f * s);
    if (!st.secCollapsed[1]) {
        fullRow();
        const Rect box(Vec2(body.pos.x, y), Vec2(cw, kPreviewH * s));
        drawRoundedRect(dev, box, withA(pRow(), alpha), kRowR * s);
        drawRoundedBorder(dev, box, withA(pLine(), alpha), g_uiCtx.borderWidth(), kRowR * s);
        if (!st.v.imgPath.empty()) {
            const ImageTex& tex = g_images.load(dev, st.v.imgPath.c_str(), 256);
            if (tex.ok()) {
                const float pad = 14.0f * s;
                float w = box.size.x - pad * 2.0f, h = box.size.y - pad * 2.0f;
                const float ar = (tex.h > 0) ? (float)tex.w / (float)tex.h : 1.0f;
                if (ar > w / std::max(1.0f, h)) h = w / ar;
                else                            w = h * ar;
                g_images.draw(dev, tex,
                              Rect(Vec2(box.pos.x + (box.size.x - w) * 0.5f,
                                        box.pos.y + (box.size.y - h) * 0.5f),
                                   Vec2(w, h)), alpha, Color(1, 1, 1, 1));
            }
        } else {
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"还没有图片",
                                 Rect(box.pos, Vec2(box.size.x, box.size.y)),
                                 withA(pSub(), alpha), 14.0f, 1);
        }
        // 「修改」胶囊
        const Rect pill(Vec2(box.pos.x + box.size.x - 86.0f * s, box.pos.y + 9.0f * s),
                        Vec2(74.0f * s, 28.0f * s));
        drawRoundedRect(dev, pill, withA(Color(0.30f, 0.30f, 0.30f, 1.0f), alpha), 14.0f * s);
        const Rect pi(Vec2(pill.pos.x + 10.0f * s, pill.pos.y + 6.0f * s), Vec2(16.0f * s, 16.0f * s));
        iconPng(dev, "edit", pi, alpha, Color(1, 1, 1, 1), 0.88f);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"修改",
                             Rect(Vec2(pi.pos.x + pi.size.x + 4.0f * s, pill.pos.y),
                                  Vec2(pill.size.x - (pi.pos.x - pill.pos.x) - pi.size.x - 8.0f * s,
                                       pill.size.y)),
                             withA(Color(1, 1, 1, 1), alpha), 13.0f, 1);
        pushHit(st, body, pill, kCtlImgEdit);
        y += kPreviewH * s + RG * s; rowTop = y;
    }
    }
}

// 颜色行：文字层 = 文字颜色，图片/矢量 = 乘色（交互控件的颜色在「专属」页）
void PropBody::secColorRow() {
    // 颜色行：文字层 = 文字颜色，图片/矢量 = 乘色；交互控件（kind 3）的颜色在「专属」页
    if (st.v.kind != 3)
        colorRow(u8"颜色", st.v.kind == 2 ? st.v.textColor : st.v.color,
                 st.v.kind == 2 ? kCtlTextColor : kCtlColor,
                 st.v.kind == 2 ? st.v.textRole : st.v.colorRole);
}

// 不透明度：分段/页签类没有「通用不透明度」（改成每段各自设）
void PropBody::secOpacity() {
    // 分段按钮 / 分段·竖 / 页签·横 / 页签·竖：**没有「通用不透明度」**
    // （透明度改成每一段/每一页各自设，见「各段文字」槽位卡片，用户口径 2026-12-05）
    const bool segLikeTpl = (st.v.tpl == wctl::CTL_SEGMENTED || st.v.tpl == wctl::CTL_SEG_V ||
                             st.v.tpl == wctl::CTL_TAB_H || st.v.tpl == wctl::CTL_TAB_V);
    if (!segLikeTpl)
        numRow(u8"不透明度", std::to_string(st.v.opacity), kCtlOpMinus, kCtlOpPlus, kCtlOpVal);
}

// 宽 / 高：被分割线或折叠框架接管的元素不显示（改了也不生效）
void PropBody::secSizeRows() {
    // 被分割线接管：宽/高/位置由分割线算，面板不显示（改了也不生效）。
    // 折叠框架子级：宽度/位置由框架接管，只隐藏「宽/位置」，保留「高」（展开高可调）。
    if (!st.v.isBound) {
        if (!st.v.isInFrame)
            numRow(u8"宽", std::to_string((int)std::round(st.v.w)), kCtlWMinus, kCtlWPlus, kCtlWVal);
        numRow(u8"高", std::to_string((int)std::round(st.v.h)), kCtlHMinus, kCtlHPlus, kCtlHVal);
    }
}

// 位置：画布坐标 / 九宫格对齐 / 绑定与绝对距离（子级整段不出现）
void PropBody::secPos() {
    // 子级（有父级 = 跟着父容器走）：位置不是画布坐标，没有「绑定 / 绝对距离」这回事
    //   → 整个「位置」段直接不出现（用户口径 2026-12-06「子级位置不能绑定，UI 直接隐藏」）
    if (!st.v.isBound && !st.v.isInFrame && !st.v.parented) {
    section(u8"位置", kCtlSecPos, 3, 6.0f * s);
    if (!st.secCollapsed[3]) {
        {
            const int pdi = posDropOf(st);
            int pn = 0;
            const char* const* pit = dropItems(st, kCtlPosMode, pn);
            dropRow(u8"模式", (pit && pdi < pn) ? pit[pdi] : u8"相对坐标（3×3）", kCtlPosMode);
        }
        if (st.v.posMode == 0) {
            // 绑定格（与整个 UI 引擎同一套锚点）：元素身上这个点，钉在参考框（父级/画板）对应点上。
            //   3×3 = 9 点（左上…右下）；5×5 = 25 点（多出 25%/75% 两档，用于贴边留白精确对齐）。
            //   选右下角 + 上下 100% = 永远贴右下角，换画幅只换参考点，不跑位。
            {
                fullRow();
                const int   n    = (st.v.grid == 5) ? 5 : 3;
                const float cell = ((n == 5) ? 18.0f : 24.0f) * s;
                const float gap  = 5.0f * s;
                const float gw   = cell * (float)n + gap * (float)(n - 1);
                const float gh   = gw;
                // 左右两栏：行名占 labW，九宫格贴右（列宽由版式条调，格子本身尺寸不跟着缩）
                const float gx   = body.pos.x + cw - gw - 12.0f * s;
                const float gy   = y;
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"绑定",
                                     Rect(Vec2(body.pos.x + 12.0f * s, y),
                                          Vec2(std::max(28.0f * s, cw * labW - 12.0f * s), gh)),
                                     withA(pInk(), alpha), TX, 0);
                for (int an = 0; an < n * n; an++) {
                    const int cx = an % n, cy = an / n;
                    const Rect cr(Vec2(gx + (cell + gap) * (float)cx,
                                       gy + (cell + gap) * (float)cy),
                                  Vec2(cell, cell));
                    const bool on = (st.v.anch == an);
                    drawRoundedRect(dev, cr, withA(on ? pBlue() : pRow(), alpha), 5.0f * s);
                    if (!on)
                        drawRoundedBorder(dev, cr, withA(pLine(), alpha),
                                          g_uiCtx.borderWidth(), 5.0f * s);
                    pushHit(st, body, cr, kCtlAnc0 + an);
                }
                y += gh + 2.0f * RG * s; rowTop = y;
            }
            // 相对坐标（默认）：按父级（画板）的百分比定位，0–100.00%，缩放/换尺寸也不跑位
            numRow(u8"左右", numTextFor(st, kCtlRxVal) + "%",
                   kCtlRxMinus, kCtlRxPlus, kCtlRxVal);
            numRow(u8"上下", numTextFor(st, kCtlRyVal) + "%",
                   kCtlRyMinus, kCtlRyPlus, kCtlRyVal);
            // 绝对距离：只在绑定非中心的那根轴出现
            //   位置 = 相对百分比落在真实画布边上，再 ± 这个值（正 = 往里，负 = 朝边外，0 = 纯贴边）
            {
                const int n2 = (st.v.grid == 5) ? 5 : 3;
                const int col = st.v.anch % n2, rowA = st.v.anch / n2;
                const bool hasX = (col != n2 / 2), hasY = (rowA != n2 / 2);
                if (hasX || hasY) {
                    // 单位切换：绝对值(px) / 绝对%（按画布该轴长度的百分比，步长千分之一）
                    //   只改「怎么显示、怎么敲、一步多大」；元素里始终存设计像素，换单位不动数据。
                    fullRow();
                    const Rect r(Vec2(body.pos.x, y), Vec2(cw, RH * s));
                    drawRoundedRect(dev, r, withA(Color(1.0f, 1.0f, 1.0f, 1.0f), alpha), kRowR * s);
                    drawRoundedBorder(dev, r, withA(pLine(), alpha), g_uiCtx.borderWidth(), kRowR * s);
                    const float w2 = r.size.x / 2.0f;
                    const char* uLbl[2] = { u8"绝对值(px)", u8"绝对%(千分)" };
                    for (int u = 0; u < 2; u++) {
                        const Rect cell(Vec2(r.pos.x + w2 * (float)u, r.pos.y), Vec2(w2, r.size.y));
                        const bool on = ((st.absUnitPct ? 1 : 0) == u);
                        if (on)
                            drawRoundedRect(dev,
                                Rect(Vec2(cell.pos.x + 3.0f * s, cell.pos.y + 3.0f * s),
                                     Vec2(cell.size.x - 6.0f * s, cell.size.y - 6.0f * s)),
                                withA(Color(0.80f, 0.80f, 0.80f, 1.0f), alpha), 6.0f * s);
                        wctl::drawTextScaled(dev, g_uiCtx.font, uLbl[u], cell,
                                             withA(on ? pInk() : pSub(), alpha), TX, 1);
                        pushHit(st, body, cell, (u == 0) ? kCtlAbsUnitPx : kCtlAbsUnitPct);
                    }
                    y += RH * s + RG * s; rowTop = y;
                }
                if (hasX)
                    numRow(st.absUnitPct ? u8"绝对X(%)" : u8"绝对X(px)", numTextFor(st, kCtlAbsXVal),
                           kCtlAbsXMinus, kCtlAbsXPlus, kCtlAbsXVal);
                if (hasY)
                    numRow(st.absUnitPct ? u8"绝对Y(%)" : u8"绝对Y(px)", numTextFor(st, kCtlAbsYVal),
                           kCtlAbsYMinus, kCtlAbsYPlus, kCtlAbsYVal);
            }
        } else {
            numRow("X", std::to_string((int)std::round(st.v.dx)), kCtlXMinus, kCtlXPlus, kCtlXVal);
            numRow("Y", std::to_string((int)std::round(st.v.dy)), kCtlYMinus, kCtlYPlus, kCtlYVal);
        }
    }
    }   // if (!st.v.isBound)
}

// 旋转（折叠 4）
void PropBody::secRot() {

    section(u8"旋转", kCtlSecRot, 4, 6.0f * s);
    if (!st.secCollapsed[4]) {
        numRow(u8"角度", std::to_string((int)std::round(st.v.ang)), kCtlAngMinus, kCtlAngPlus, kCtlAngVal);
        // 轴心：九点，默认正中（4）。和「绑定」同一套九宫格语义 —— 轴心那一点在旋转时钉住不动
        {
            fullRow();
            const float cell = 24.0f * s, gap = 5.0f * s;
            const float gh   = cell * 3.0f + gap * 2.0f;
            const float gx   = body.pos.x + cw - gh - 12.0f * s;
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"轴心",
                                 Rect(Vec2(body.pos.x + 12.0f * s, y), Vec2(cw * 0.4f, gh)),
                                 withA(pInk(), alpha), TX, 1);
            for (int pi = 0; pi < 9; pi++) {
                const int cx = pi % 3, cy = pi / 3;
                const Rect cr(Vec2(gx + (cell + gap) * (float)cx,
                                   y + (cell + gap) * (float)cy),
                              Vec2(cell, cell));
                const bool on = (st.v.rotPivot == pi);
                drawRoundedRect(dev, cr, withA(on ? pBlue() : pRow(), alpha), 5.0f * s);
                if (!on)
                    drawRoundedBorder(dev, cr, withA(pLine(), alpha),
                                      g_uiCtx.borderWidth(), 5.0f * s);
                pushHit(st, body, cr, kCtlPiv0 + pi);
            }
            y += gh + 2.0f * RG * s; rowTop = y;
        }
        // 水平翻转 / 垂直翻转：一格两半
        const Rect r = cellRect(RH * s);
        drawRoundedRect(dev, r, withA(Color(1.0f, 1.0f, 1.0f, 1.0f), alpha), kRowR * s);
        drawRoundedBorder(dev, r, withA(pLine(), alpha), g_uiCtx.borderWidth(), kRowR * s);
        const Rect half0(r.pos, Vec2(r.size.x * 0.5f, r.size.y));
        const Rect half1(Vec2(r.pos.x + r.size.x * 0.5f, r.pos.y),
                         Vec2(r.size.x * 0.5f, r.size.y));
        drawRect(dev, Rect(Vec2(r.pos.x + r.size.x * 0.5f - 0.5f * s, r.pos.y + 4.0f * s),
                           Vec2(1.0f * s, r.size.y - 8.0f * s)), withA(pLine(), alpha));
        // 翻转：PNG 图标（flip_h / flip_v）+ 文字，选中变蓝
        const float ico = 18.0f * s;
        const float gapI = 6.0f * s;
        const Rect ih(Vec2(half0.pos.x + 14.0f * s, half0.pos.y + (half0.size.y - ico) * 0.5f),
                      Vec2(ico, ico));
        iconPng(dev, "flip_h", ih, alpha, st.v.flipH ? pBlue() : pInk(), 0.86f);
        const Rect th(Vec2(ih.pos.x + ico + gapI, half0.pos.y),
                      Vec2(half0.size.x - (14.0f * s + ico + gapI), half0.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"水平翻转", th,
                             withA(st.v.flipH ? pBlue() : pInk(), alpha), 14.0f, 0);
        const Rect iv(Vec2(half1.pos.x + 14.0f * s, half1.pos.y + (half1.size.y - ico) * 0.5f),
                      Vec2(ico, ico));
        iconPng(dev, "flip_v", iv, alpha, st.v.flipV ? pBlue() : pInk(), 0.86f);
        const Rect tv(Vec2(iv.pos.x + ico + gapI, half1.pos.y),
                      Vec2(half1.size.x - (14.0f * s + ico + gapI), half1.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"垂直翻转", tv,
                             withA(st.v.flipV ? pBlue() : pInk(), alpha), 14.0f, 0);
        pushHit(st, body, half0, kCtlFlipH);
        pushHit(st, body, half1, kCtlFlipV);
        cellDone();
    }
}

// ============================================================
// 专属页分区（tab 1）
// ============================================================
// 元件（贴图）：模糊化渲染 + 抗锯齿
void PropBody::secAsset() {
    // ================= 专属（按元素类型）=================
    // 元件（贴图）：模糊化渲染 + 抗锯齿（都是这一档的专属项，不进通用页）
    if (st.v.kind == 0) {
        section(u8"元件", kCtlSecElem, 5, 6.0f * s);
        if (!st.secCollapsed[5]) {
            switchRow(u8"模糊化渲染", st.v.blur, kCtlBlur);   // 开 双线性模糊 / 关 硬像素
        }
    }
}

// 矢量图（kind 1）：形状 / 圆润值 / 边数 / 抗锯齿
void PropBody::secVector() {
    // 矢量图（kind 1）：形状 / 圆润值 / 边数 / 抗锯齿
    if (st.v.kind == 1) {
        section(u8"矢量图形", kCtlSecShape, 12, 6.0f * s);
        if (!st.secCollapsed[12]) {
            static const char* kShapeNames[8] = { u8"方形", u8"圆形", u8"三角形", u8"多边形",
                                                  u8"菱形", u8"五角星", u8"箭头", u8"胶囊" };
            const int sh = std::min(7, std::max(0, st.v.shape - 1));
            dropRow(u8"形状", kShapeNames[sh], kCtlShape);
            if (st.v.shape != 2 && st.v.shape != 8) {   // 圆 / 胶囊：圆润值是固定的，不给这一行
                // 圆润方式：跟随系统（派发）/ 自定义（四角 px）/ 跟随放大
                static const char* kRMNames[3] = { u8"跟随系统（派发）", u8"自定义（四角 px）", u8"跟随放大" };
                dropRow(u8"圆润方式", kRMNames[std::min(2, std::max(0, st.v.vmode))], kCtlVRoundMode);
                if (st.v.vmode == 1) {
                    if (st.v.shape == 1) {
                        numRow(u8"右上角", numTextFor(st, kCtlC0Val),
                               kCtlC0Minus, kCtlC0Plus, kCtlC0Val);
                        numRow(u8"右下角", numTextFor(st, kCtlC1Val),
                               kCtlC1Minus, kCtlC1Plus, kCtlC1Val);
                        numRow(u8"左下角", numTextFor(st, kCtlC2Val),
                               kCtlC2Minus, kCtlC2Plus, kCtlC2Val);
                        numRow(u8"左上角", numTextFor(st, kCtlC3Val),
                               kCtlC3Minus, kCtlC3Plus, kCtlC3Val);
                    } else {
                        numRow(u8"圆角", numTextFor(st, kCtlVRoundVal),
                               kCtlVRoundMinus, kCtlVRoundPlus, kCtlVRoundVal);
                    }
                } else if (st.v.vmode == 2) {
                    numRow(u8"圆润比例", numTextFor(st, kCtlVRoundVal),
                           kCtlVRoundMinus, kCtlVRoundPlus, kCtlVRoundVal);
                }
            }
            if (st.v.shape == 4) {                 // 多边形才出边数（5 = 最少边，往上越接近圆）
                numRow(u8"边数", numTextFor(st, kCtlVSidesVal),
                       kCtlVSidesMinus, kCtlVSidesPlus, kCtlVSidesVal);
            }
            switchRow(u8"描边", st.v.vstrokeOn, kCtlVStroke);   // 矢量描边：开/关
            if (st.v.vstrokeOn) {
                switchRow(u8"描边宽跟随系统", st.v.vstrokeWidthSys, kCtlVStrokeWidthSys);
                numRow(u8"描边宽", numTextFor(st, kCtlStrokeVal),   // -1 = 系统派发
                       kCtlStrokeMinus, kCtlStrokePlus, kCtlStrokeVal);
                colorRow(u8"描边颜色", st.v.strokeColor, kCtlStrokeColor, st.v.strokeRole);
            }
            switchRow(u8"抗锯齿", st.v.aa, kCtlAA);   // 开 = 系统软边，关 = 硬边（需引擎 AA 开着）
        }
    }
}

// 文本（kind 2，短项）
void PropBody::secTextBrief() {
    if (st.v.kind == 2) {
        // 文本（kind 2）专属：阴影（开关 / 影距 / 角度 / 颜色）——四项常显，
        // 开关只决定画不画，不决定参数行出不出现（各管各的）。
        section(u8"文本阴影", kCtlSecShadow, 8, 6.0f * s);
        if (!st.secCollapsed[8]) {
            switchRow(u8"启用阴影", st.v.textShadow, kCtlShadowOn);
            numRow(u8"影距", numTextFor(st, kCtlShadowDistVal),
                   kCtlShadowDistMinus, kCtlShadowDistPlus, kCtlShadowDistVal);
            numRow(u8"角度", numTextFor(st, kCtlShadowAngVal),
                   kCtlShadowAngMinus, kCtlShadowAngPlus, kCtlShadowAngVal);
            colorRow(u8"阴影颜色", st.v.shadowColor, kCtlShadowColor, st.v.shadowRole);
        }
    }
}

// 交互控件（kind 3）：模板名 + 参数表逐行（面板不认识具体控件，加参数 = 表里加一行）
void PropBody::secKind3() {
    if (st.v.kind == 3) {
        // 模板名（只读，告诉你在调哪个控件）
        const Rect r0 = cellRect(RH * s);
        drawRoundedRect(dev, r0, withA(pRow(), alpha), kRowR * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"模板",
                             Rect(Vec2(r0.pos.x + 12.0f * s, r0.pos.y),
                                  Vec2(r0.size.x * 0.4f, r0.size.y)),
                             withA(pInk(), alpha), TX, 0);
        wctl::drawTextScaled(dev, g_uiCtx.font, st.v.tplName.c_str(),
                             Rect(Vec2(r0.pos.x + r0.size.x * 0.46f, r0.pos.y),
                                  Vec2(r0.size.x * 0.5f, r0.size.y)),
                             withA(pSub(), alpha), TX, 2);
        cellDone();

        // 专属参数：**全部由 wctl::paramRows(tpl) 这张表生成**，面板不认识具体控件。
        // 加一个参数 = 表里加一行；这里一行代码都不用改（禁止再写 if (tpl == n)）。
        const int prn = wctl::paramRowCount(st.v.tpl);
        const wctl::ParamRow* prs = wctl::paramRows(st.v.tpl);
        if (prn <= 0 || !prs) {
            row(u8"参数", u8"此控件没有专属参数", kCtlParamBase + 3);
        } else {
            int lastSec = -1;
            for (int i = 0; i < prn; i++) {
                const wctl::ParamRow& R = prs[i];
                // 分段/页签：「每段专属」模式把四条集体色 + 集体透明度收起来（改的是段卡片里的逐段色）；
                // 反向的「集体编辑」模式不显示段卡片里的色块（见下面 P_SEG_LABELS 那一支）。
                {
                    const bool segTabK = (st.v.tpl == wctl::CTL_SEGMENTED || st.v.tpl == wctl::CTL_SEG_V ||
                                          st.v.tpl == wctl::CTL_TAB_H   || st.v.tpl == wctl::CTL_TAB_V);
                    const int segMode = (int)st.v.params.num(wctl::P_SEG_COLOR_MODE, 0.0f);
                    const bool collRow = (R.id == wctl::P_OFF_BG || R.id == wctl::P_HOVER_COLOR ||
                                          R.id == wctl::P_SEL_BG || R.id == wctl::P_TEXT_COLOR ||
                                          R.id == wctl::P_SEG_ALPHA_ALL);
                    if (segTabK && segMode == 1 && collRow) continue;
                    // 分段/页签：圆润模式 = 0「跟随系统（系统派发）」时圆角是固定逻辑像素、不吃圆润值
                    // → 同矢量图「跟随系统（派发）」口径，把「圆润值」行隐藏（无值可调）；模式 1/2 才显示
                    if (segTabK && R.id == wctl::P_ROUND &&
                        (int)st.v.params.num(wctl::P_ROUND_MODE, 0.0f) == 0) continue;
                }
                const int sec = std::min(std::max(R.section, 0), 3);
                if (R.section != lastSec) {
                    lastSec = R.section;
                    // 分组名可以由参数表自己命名（params.<种类>.secs）；没写就用通用三段名
                    const char* own = wctl::paramSectionName(st.v.tpl, sec);
                    const char* nm = own ? own
                        : (sec == 1 ? u8"结构" : (sec == 2 ? u8"外观"
                           : (sec == 3 ? u8"其它" : u8"参数")));
                    section(nm, kCtlSecP0 + sec, 13 + sec, 6.0f * s);
                }
                if (st.secCollapsed[13 + sec]) continue;
                const int base = kCtlParamBase + i * 10;
                paintParamChain(R, base, i);      // 参数行按类型派发
            }
        }
    }
}

// 文本内容：多行输入框（Enter 换行 / Esc 放弃 / 点面板外提交）
void PropBody::secTextContent() {
    if (st.v.kind == 2) {
        // ---- 文本内容：多行输入框（Enter 换行 / Esc 放弃 / 点面板外提交）----
        const float boxH = 104.0f * s;
        fullRow();
        const Rect r(Vec2(body.pos.x, y), Vec2(cw, boxH));
        drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
        drawRoundedBorder(dev, r, withA(pLine(), alpha), g_uiCtx.borderWidth(), kRowR * s);
        const TextInputSystem& sys = g_winMgr.textInput();
        const bool editing = sys.focused(st.textEdit);
        st.textEditing = editing;
        st.textBox = Rect(Vec2(r.pos.x + 10.0f * s, r.pos.y + 8.0f * s),
                          Vec2(r.size.x - 20.0f * s, r.size.y - 16.0f * s));
        const std::string& shown = editing ? st.textEdit.buf : st.v.text;
        const float lh = 22.0f * s;
        float ly = st.textBox.pos.y;
        size_t i0 = 0;
        bool caretDrawn = false;
        while (i0 <= shown.size() && ly < st.textBox.pos.y + st.textBox.size.y) {
            const size_t nl = shown.find('\n', i0);
            const std::string ln = shown.substr(i0, (nl == std::string::npos) ? std::string::npos : nl - i0);
            wctl::drawTextScaled(dev, g_uiCtx.font, ln.c_str(),
                                 Rect(Vec2(st.textBox.pos.x, ly), Vec2(st.textBox.size.x, lh)),
                                 withA(editing ? pInk() : (st.v.text.empty() ? pSub() : pInk()), alpha),
                                 TX, 0);
            if (editing && sys.caretOn() && !caretDrawn) {
                const int caret = std::max(0, std::min(st.textEdit.caret, (int)shown.size()));
                if (caret >= (int)i0 && (nl == std::string::npos || caret <= (int)nl)) {
                    const std::string pre = shown.substr(i0, (size_t)caret - i0);
                    const float cx = st.textBox.pos.x +
                        wctl::caretXFromByte(g_uiCtx.font, pre.c_str(), (int)pre.size(), TX);
                    drawRect(dev, Rect(Vec2(cx, ly + 2.0f * s), Vec2(1.4f * s, lh - 4.0f * s)),
                             withA(pInk(), alpha));
                    caretDrawn = true;
                }
            }
            if (nl == std::string::npos) break;
            i0 = nl + 1;
            ly += lh;
        }
        if (st.v.text.empty() && !editing)
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"文本内容",
                                 Rect(Vec2(st.textBox.pos.x, st.textBox.pos.y),
                                      Vec2(st.textBox.size.x, lh)),
                                 withA(pSub(), alpha), TX, 0);
        pushHit(st, body, r, kCtlTextContent);
        y += boxH + RG * s; rowTop = y;

        numRow(u8"字号", numTextFor(st, kCtlFontSizeVal),
               kCtlFontSizeMinus, kCtlFontSizePlus, kCtlFontSizeVal);
        const char* fontShow = u8"默认";
        if (!st.v.fontNames.empty())
            fontShow = st.v.fontNames[(size_t)std::min(std::max(st.v.fontCur, 0),
                                                       (int)st.v.fontNames.size() - 1)].c_str();
        dropRow(u8"字体", fontShow, kCtlFontDrop);
        numRow(u8"粗细", numTextFor(st, kCtlWeightVal),
               kCtlWeightMinus, kCtlWeightPlus, kCtlWeightVal);
        dropRow(u8"文本类型", st.v.textType == 0 ? u8"标准文本" : u8"特效文本", kCtlTextType);
    }
}

// 文本字形：字号 / 行距 / 字色等（折叠 10 / 11）
void PropBody::secTextStyle() {
    if (st.v.kind == 2) {
        // ---- 文字对齐（参考面板：自动大小 → 水平三段 → 垂直三段 → 行/字间距）----
        section(u8"文字对齐", kCtlSecAlign, 10, 6.0f * s);
        if (!st.secCollapsed[10]) {
            auto segRow = [&](const char* la, const char* lb2, const char* lc,
                              int id0, int cur) {
                const Rect r = cellRect(RH * s);
                drawRoundedRect(dev, r, withA(Color(1.0f, 1.0f, 1.0f, 1.0f), alpha), kRowR * s);
                drawRoundedBorder(dev, r, withA(pLine(), alpha), g_uiCtx.borderWidth(), kRowR * s);
                const float w3 = r.size.x / 3.0f;
                for (int k = 0; k < 3; k++) {
                    const Rect cell(Vec2(r.pos.x + w3 * (float)k, r.pos.y), Vec2(w3, r.size.y));
                    if (cur == k)
                        drawRoundedRect(dev, Rect(Vec2(cell.pos.x + 3.0f * s, cell.pos.y + 3.0f * s),
                                                  Vec2(cell.size.x - 6.0f * s, cell.size.y - 6.0f * s)),
                                        withA(Color(0.80f, 0.80f, 0.80f, 1.0f), alpha), 6.0f * s);
                    wctl::drawTextScaled(dev, g_uiCtx.font, (k == 0 ? la : (k == 1 ? lb2 : lc)),
                                         cell, withA(cur == k ? pInk() : pSub(), alpha), TX, 1);
                    pushHit(st, body, cell, id0 + k);
                }
                cellDone();
            };
            segRow(u8"左", u8"中", u8"右", kCtlAlignH0, st.v.alignH);
            segRow(u8"上", u8"中", u8"下", kCtlAlignV0, st.v.alignV);
            numRow(u8"行间距", numTextFor(st, kCtlLineGapVal),
                   kCtlLineGapMinus, kCtlLineGapPlus, kCtlLineGapVal);
            numRow(u8"字间距", numTextFor(st, kCtlCharGapVal),
                   kCtlCharGapMinus, kCtlCharGapPlus, kCtlCharGapVal);
        }
        // ---- 描边 ----
        section(u8"描边", kCtlSecStroke, 11, 6.0f * s);
        if (!st.secCollapsed[11]) {
            numRow(u8"宽度", numTextFor(st, kCtlStrokeVal),
                   kCtlStrokeMinus, kCtlStrokePlus, kCtlStrokeVal);
            colorRow(u8"描边颜色", st.v.strokeColor, kCtlStrokeColor, st.v.strokeRole);
        }
    }
}

// 其他页：选中 UI 的子 ID（可复制）
void PropBody::secUiId() {
    // ================= 其他：当前选中 UI 的 ID =================
    // 这里只认「选中的那个 UI 元素」，显示并可复制它的子 ID（<页面主ID>_<元素序号>）。
    // 页面主 ID 属于页面库（卡片小字 / 卡片菜单），不在元素面板里重复出现。
    section(u8"UI ID", kCtlSecOther, 6, 8.0f * s);
    if (!st.secCollapsed[6]) {
        // 选中元素的 ID（可复制）
        const Rect r = cellRect(RH * s);
        drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, u8"ID",
                             Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                                  Vec2(44.0f * s, r.size.y)),
                             withA(pSub(), alpha), 11.0f, 0);
        const std::string idText = st.uiId.empty() ? std::string(u8"（无）") : st.uiId;
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, idText.c_str(),
                             Rect(Vec2(r.pos.x + 56.0f * s, r.pos.y),
                                  Vec2(std::max(1.0f, r.size.x - 108.0f * s), r.size.y)),
                             withA(st.uiId.empty() ? pSub() : pInk(), alpha), 11.0f, 0);
        if (!st.uiId.empty()) {
            const Rect cp(Vec2(r.pos.x + r.size.x - 40.0f * s, r.pos.y + (RH - 26.0f) * 0.5f * s),
                          Vec2(26.0f * s, 26.0f * s));
            drawRoundedRect(dev, cp, withA(pRow(), alpha), 6.0f * s);
            iconPng(dev, "copy", cp, alpha, pSub(), 0.56f);
            pushHit(st, body, cp, kCtlCopyId);
        }
        cellDone();

        fullRow();
        const Rect hint(Vec2(body.pos.x + 4.0f * s, y), Vec2(cw, 18.0f * s));
        wctl::drawTextScaled(dev, g_uiCtx.smallFont,
                             st.uiIdCopied ? u8"已复制 UI ID 到剪贴板"
                                           : u8"当前选中 UI 元素的 ID，Lua 用它定位这个控件",
                             hint, withA(st.uiIdCopied ? pBlue() : pSub(), alpha), 11.0f, 0);
        y += 18.0f * s; rowTop = y;
    }
}

// ============================================================
// 参数行派发：链的顺序即行为（先匹配先吃）
// ============================================================

// ============================================================
// 入口：按页签分派，收尾把总高写回 st.contentH（滚动条由系统按它生成）
// ============================================================
void drawElemPropBody(RenderDevice* dev, WindowInstance& win, State& st,
                             const Rect& panel, const Rect& body, float cw,
                             float startY, float alpha) {
    // 令牌标记「跟随」的字形预热：色块中间那两个字走 smallFont（缺字会画成空白）
    {
        static bool bakedFollow = false;
        if (!bakedFollow) {
            for (Font* f : { g_uiCtx.smallFont, g_uiCtx.font })
                if (f && !f->hasAllGlyphs(u8"跟随")) f->ensureGlyphs(dev, u8"跟随");
            bakedFollow = true;
        }
    }
    PropBody p(dev, win, st, panel, body, cw, startY, alpha);
    if (st.tab == 0)      p.paintTabCommon();
    else if (st.tab == 1) p.paintTabOwn();
    else                  p.paintTabOther();
    p.fullRow();                    // 收尾：没摆满的那一网格行也要计入内容总高
    st.contentH = p.y - startY;
}

} // namespace elemp
} // namespace ui