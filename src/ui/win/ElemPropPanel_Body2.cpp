// ElemPropPanel_Body2.cpp：PropBody 参数行派发（paintParamChain / param* / wb* / opt* / paramText）
// 从 ElemPropPanel_Body.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
#include "ElemPropPanel_Body.h"

namespace ui {
namespace elemp {

void PropBody::paintParamChain(const wctl::ParamRow& R, int base, int i) {
    if (R.type == wctl::PR_NUM) { paramNum(R, base); return; }
    if (R.type == wctl::PR_OPT2) { paramOpt2(R, base); return; }
    if (R.type == wctl::PR_COLOR) { paramColor(R, base); return; }
    if (R.type == wctl::PR_FONT) { paramFont(R, base, i); return; }
    if (R.type == wctl::PR_IMAGE) { paramImage(R, base); return; }
    if (R.type == wctl::PR_DROP) { paramDrop(R, i); return; }
    if (R.type == wctl::PR_BIND) { paramBind(R, i); return; }
    if (R.type == wctl::PR_TOGGLE) { paramToggle(R, base); return; }
    if (R.id == wctl::P_WB_BTNS) { paintWbButtons(R, i); return; }
    if (R.id == wctl::P_OPTS || R.id == wctl::P_SEG_LABELS) { paintOptList(R, i); return; }
    paramText(R, base, i);
}

// 数字行：− / 值 / +
void PropBody::paramNum(const wctl::ParamRow& R, int base) {
    char val[32];
    snprintf(val, sizeof(val), "%.0f", paramNumValue(st, R));
    numRow(R.label, val, base + 0, base + 2, base + 1);
}

// 两选一行：左右两个「口」，点哪个选哪个
void PropBody::paramOpt2(const wctl::ParamRow& R, int base) {
    // 两选一行：左侧标签，右侧并排两个「口」，点哪个选哪个（不用下拉轮着切）。
    // 两格的「值」可自定义（mn = 左格值、mx = 右格值；mn >= mx 时退回 0 / 1）——
    // 分割线方向就是靠这个沿用旧编号 0 / 2，旧档打开不会被认成另一个方向。
    const float cur = st.v.params.num(R.id, R.def);
    const float lo = (R.mx > R.mn) ? R.mn : 0.0f;
    const float hi = (R.mx > R.mn) ? R.mx : 1.0f;
    const Rect r = cellRect(RH * s);
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, R.label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                              Vec2(r.size.x * 0.44f, r.size.y)),
                         withA(pInk(), alpha), TX, 0);
    const float pad2 = 8.0f * s;
    const float bx = r.pos.x + r.size.x * 0.48f;
    const float bw2 = (r.pos.x + r.size.x - 12.0f * s - bx - 8.0f * s) * 0.5f;
    for (int k = 0; k < 2; k++) {
        if (R.optN > 0 && k >= R.optN) break;
        const Rect cell(Vec2(bx + k * (bw2 + 8.0f * s), r.pos.y + pad2),
                        Vec2(bw2, r.size.y - pad2 * 2.0f));
        // 值对上哪格就亮哪格；两格都不对（旧档残留值）→ 亮左格（左格是缺省）
        const bool on = (std::fabs(cur - (k == 0 ? lo : hi)) < 0.5f) ||
                        (k == 0 && std::fabs(cur - lo) > 0.5f &&
                         std::fabs(cur - hi) > 0.5f);
        drawRoundedRect(dev, cell, on ? withA(pBlue(), alpha) : withA(pRow(), alpha),
                        kRowR * s);
        if (on) drawRoundedBorder(dev, cell, withA(pBlue(), alpha),
                                  g_uiCtx.borderWidth(), kRowR * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, (R.opts ? R.opts[k] : ""),
                             cell,
                             on ? withA(Color(1, 1, 1, 1), alpha)
                                : withA(pInk(), alpha), TX, 1);
        pushHit(st, body, cell, base + 4 + k);
    }
    cellDone();
}

// 颜色参数：色块显示实际颜色（跟随系统时按「跟随」）
void PropBody::paramColor(const wctl::ParamRow& R, int base) {
    // 颜色参数：色块显示「现在实际是什么色」——令牌到系统现查，没设过用系统默认
    int tok = 0;
    Color rgb(1, 1, 1, 1);
    const bool has = wctl::colorParamRead(st.v.params.str(R.id), tok, rgb);
    // 没设过 = 跟随系统：预览色统一取 paramDefaultColor（与绘制侧缺省同源）
    const Color sysDef = wctl::paramDefaultColor(R.id, st.v.tpl);
    const Color shown = !has ? sysDef : (tok > 0 ? ColorItemValue(tok - 1) : rgb);
    // 专属参数颜色：没设过 / token > 0 都显示「跟随」（写进参数串的是空 or t:<n>）
    colorRow(R.label, shown, base + 8, tok, !has);
}

// 字体参数：下拉 = 元素字体列表
void PropBody::paramFont(const wctl::ParamRow& R, int base, int i) {
    // 字体参数：下拉 = 元素字体列表；选中写参数袋（空 = 跟随元素字体）
    static thread_local std::vector<const char*> tlFN;
    tlFN.clear();
    for (const std::string& fs2 : st.v.fontNames) tlFN.push_back(fs2.c_str());
    int cur = 0;
    if (const std::string* fv = st.v.params.str(R.id); fv && !fv->empty()) {
        for (size_t k = 0; k < st.v.fontRels.size(); k++)
            if (st.v.fontRels[k] == *fv) { cur = (int)k; break; }
    }
    const int slot = std::min(i, 31);
    if (st.pddVal[slot] != st.pddSeen[slot]) {
        const int v = std::min(std::max(st.pddVal[slot], 0),
                               (int)st.v.fontRels.size() - 1);
        if (v >= 0 && v < (int)st.v.fontRels.size())
            st.v.params.setStr(R.id, st.v.fontRels[(size_t)v]);
        st.pddSeen[slot] = st.pddVal[slot];
        st.dirty = true;
    } else {
        st.pddVal[slot] = cur;
        st.pddSeen[slot] = cur;
    }
    const char* nm = (cur >= 0 && cur < (int)st.v.fontNames.size())
                         ? st.v.fontNames[(size_t)cur].c_str() : u8"跟随";
    char fid[32];
    std::snprintf(fid, sizeof(fid), "elemp_pdd_%d", i);
    if (!tlFN.empty())
        dropRowG(R.label, nm, tlFN.data(), (int)tlFN.size(),
                 st.pddVal[slot], &st.pddVal[slot], fid);
    else
        row(R.label, nm, base + 8);
}

// 图片参数：按下换 png（素材面板 / 图标窗）
void PropBody::paramImage(const wctl::ParamRow& R, int base) {
    // 图片 / 矢量图行：左边预览 + 中间「已选什么」+ 右边【选…】
    // 【选…】= 打开图标悬浮窗（元件 / 矢量图两页），选中即写进参数袋；
    // 不弹系统本地选图框，也不新建元素。
    const std::string cur = st.v.params.str(R.id)
                                ? *st.v.params.str(R.id) : std::string();
    const Rect r = cellRect(RH * s);
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, R.label,
                         Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                              Vec2(r.size.x * 0.38f, r.size.y)),
                         withA(pInk(), alpha), TX, 0);
    // 预览方框：png 按图标口径缩进去，shape:xxx 走矢量原语
    const Rect ic(Vec2(r.pos.x + r.size.x * 0.40f, r.pos.y + (r.size.y - 26.0f * s) * 0.5f),
                  Vec2(26.0f * s, 26.0f * s));
    drawRoundedRect(dev, ic, withA(pRow(), alpha), 6.0f * s);
    drawRoundedBorder(dev, ic, withA(cur.empty() ? pLine() : pBlue(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    if (!cur.empty()) {
        const Rect ir(Vec2(ic.pos.x + 3.0f * s, ic.pos.y + 3.0f * s),
                      Vec2(ic.size.x - 6.0f * s, ic.size.y - 6.0f * s));
        wctl::drawShapeIcon(dev, cur.c_str(), ir, alpha, withA(pInk(), alpha)) ||
            wctl::drawIconPngFile(dev, cur.c_str(), ir, alpha,
                                  Color(1, 1, 1, 1), 0.95f) ||
            wctl::drawGlyphPng(dev, cur.c_str(), ir, alpha,
                               withA(pInk(), alpha), 0.9f);
    }
    // 右：【选…】→ 图标悬浮窗（命中 id 用行基址 + 8）
    const Rect chip(Vec2(r.pos.x + r.size.x - 12.0f * s - 60.0f * s,
                         r.pos.y + (r.size.y - 26.0f * s) * 0.5f),
                    Vec2(60.0f * s, 26.0f * s));
    drawRoundedRect(dev, chip, withA(pRow(), alpha), 6.0f * s);
    drawRoundedBorder(dev, chip, withA(pBlue(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"选…", chip,
                         withA(pBlue(), alpha), TX * 0.9f, 1);
    pushHit(st, body, chip, base + 8);
    // 中：已选什么（png 只显示文件名；shape:xxx 原样）
    std::string note = u8"未选 · 点右边选一张图 / 一个形状";
    if (!cur.empty()) {
        std::string nm = cur;
        const size_t sl = nm.find_last_of("/\\");
        if (sl != std::string::npos) nm = nm.substr(sl + 1);
        note = u8"已选：" + nm;
    }
    const float nx = ic.pos.x + ic.size.x + 8.0f * s;
    const Rect nt(Vec2(nx, r.pos.y),
                  Vec2(std::max(1.0f, chip.pos.x - 8.0f * s - nx),
                       r.size.y));
    wctl::drawTextScaled(dev, g_uiCtx.smallFont, note.c_str(), nt,
                         withA(cur.empty() ? pSub() : pInk(), alpha),
                         TX * 0.9f, 0);
    cellDone();
}

// 下拉参数：选项来自参数表
void PropBody::paramDrop(const wctl::ParamRow& R, int i) {
    // 默认下标走表里的 def（不是恒 0），否则「默认=右/居中」这类行一开就显示成第一项
    const int curReal = (R.id == wctl::P_COLOR_FMT)
                            ? (wctl::g_ctlColorFmt != 0 ? 1 : 0)
                            : (int)st.v.params.num(R.id, R.def);
    const int cur = std::min(std::max(curReal, 0),
                             R.optN > 0 ? R.optN - 1 : 0);
    // 值槽 ↔ 参数袋双向同步（参数袋仍是唯一真值），弹层交 DropdownSystem
    const int slot = std::min(i, 31);
    if (st.pddVal[slot] != st.pddSeen[slot]) {
        if (R.id == wctl::P_COLOR_FMT) {
            // 「色值写法」是全局显示偏好，不写进元素
            wctl::g_ctlColorFmt = (st.pddVal[slot] != 0) ? 1 : 0;
        } else {
            st.v.params.setNum(R.id, (float)st.pddVal[slot]);
        }
        st.pddSeen[slot] = st.pddVal[slot];
        st.dirty = true;
    } else {
        st.pddVal[slot] = cur;
        st.pddSeen[slot] = cur;
    }
    char id[32];
    std::snprintf(id, sizeof(id), "elemp_pdd_%d", i);
    dropRowG(R.label,
             (R.opts && R.optN > 0) ? R.opts[std::min(cur, R.optN - 1)] : u8"",
             R.opts, R.optN, st.pddVal[slot], &st.pddVal[slot], id);
}

// 绑定参数：Lua 绑定 id 下拉
void PropBody::paramBind(const wctl::ParamRow& R, int i) {
    // 绑定（槽 0/槽 1）：候选 = 首项「不绑定」+ 整个画板的元素（只排除自己），
    //   名字 = 类型 · 元素名；第二槽剔掉第一槽已选那块，避免两槽绑同一个。
    const int slotB = (R.id == wctl::P_DIV_BIND2) ? 1 : 0;
    const std::vector<int>&         idsB = slotB ? st.bindIds2 : st.bindIds;
    const std::vector<std::string>& nmsB = slotB ? st.bindNames2 : st.bindNames;
    static thread_local std::vector<const char*> tlBN;
    tlBN.clear();
    tlBN.push_back(u8"不绑定");
    for (const std::string& nm : nmsB) tlBN.push_back(nm.c_str());
    const int curId = (int)std::lround(st.v.params.num(R.id, R.def));
    int cur = 0;
    for (size_t k = 0; k < idsB.size(); k++)
        if (idsB[k] == curId) { cur = (int)k + 1; break; }
    const int slot = std::min(i, 31);
    if (st.pddVal[slot] != st.pddSeen[slot]) {
        const int v = std::min(std::max(st.pddVal[slot], 0), (int)idsB.size());
        st.v.params.setNum(R.id, v == 0 ? 0.0f : (float)idsB[(size_t)(v - 1)]);
        st.pddSeen[slot] = st.pddVal[slot];
        st.dirty = true;
    } else {
        st.pddVal[slot] = cur;
        st.pddSeen[slot] = cur;
    }
    char bid[32];
    std::snprintf(bid, sizeof(bid), "elemp_pdd_%d", i);
    dropRowG(R.label, tlBN[(size_t)cur], tlBN.data(), (int)tlBN.size(),
             st.pddVal[slot], &st.pddVal[slot], bid, 168.0f);
}

// 开关行
void PropBody::paramToggle(const wctl::ParamRow& R, int base) {
    // 「透明度」是全局显示偏好（颜色值文本带不带 A），不读元素参数
    const bool on = (R.id == wctl::P_SHOW_ALPHA)
                        ? (wctl::g_ctlShowAlpha > 0)
                        : (st.v.params.num(R.id, 0) > 0.5f);
    switchRow(R.label, on, base + 3);
}

// 窗口按钮（P_WB_BTNS）：上=系统预设三颗，下=自定义按钮
// 窗口按钮一行：尺寸量一次（预设与自定义严格同宽，靠的就是这一份）。
void PropBody::wbMeasure(WbBox& g) {
    const float gapC   = 8.0f * s;
    const float rowH   = RH * s;
    const float innerW = cw - 8.0f * s;
    const float iconW  = rowH * 0.82f;
    const float nameW  = innerW * 0.26f;
    // 停留色块让位给最后一格：「启用 / 禁用」四个字必须装得下（否则就是「贴图丢了」）
    const float actMin = std::min(innerW * 0.26f, 70.0f * s);
    float colorW = innerW - nameW - iconW - gapC * 3.0f - actMin;
    colorW = std::max(innerW * 0.18f, std::min(colorW, innerW * 0.30f));
    const float actW = std::max(actMin,
                                innerW - nameW - iconW - colorW - gapC * 3.0f);
    const ThemeColors& th = currentColors();
    const Color dftHv(th.accent.r, th.accent.g, th.accent.b, 220.0f / 255.0f);
    (void)dftHv;
    g.gapC = gapC; g.rowH = rowH; g.innerW = innerW; g.iconW = iconW;
    g.nameW = nameW; g.colorW = colorW; g.actW = actW; g.dftHv = dftHv;
}

// 四格从左到右：名称 → 图标 → 停留色 → 末格（末格右边界咬住内容区右边）。
PropBody::WbCells PropBody::wbCellsOf(const WbBox& g, const Rect& rr) {
    WbCells c;
    c.nc = Rect(Vec2(rr.pos.x + 4.0f * s, rr.pos.y + 5.0f * s),
                Vec2(g.nameW, g.rowH - 10.0f * s));
    c.ic = Rect(Vec2(c.nc.pos.x + g.nameW + g.gapC,
                     rr.pos.y + (g.rowH - g.iconW) * 0.5f),
                Vec2(g.iconW, g.iconW));
    c.cc = Rect(Vec2(c.ic.pos.x + g.iconW + g.gapC, rr.pos.y + 6.0f * s),
                Vec2(g.colorW, g.rowH - 12.0f * s));
    const float actLeft = c.cc.pos.x + g.colorW + g.gapC;
    c.ac = Rect(Vec2(actLeft, rr.pos.y + 6.0f * s),
                Vec2(std::max(24.0f * s, std::min(g.actW,
                                                   body.pos.x + cw - 4.0f * s - actLeft)),
                     g.rowH - 12.0f * s));
    return c;
}

// ① 名称：预设 = 纯文本（不可改）；自定义 = 输入框（可点开改名）。
void PropBody::wbPaintName(const WbBox& g, const WbRowRef& r,
                            const WbCells& cells, int i) {
    const TextInputSystem& tis = g_winMgr.textInput();
    if (r.preset) {
        wctl::drawTextScaled(dev, g_uiCtx.font, r.presetName, cells.nc,
             withA(pInk(), 0.92f * alpha), TX * 0.95f, 0);
    } else {
        const bool editing = (st.paramEditRow == i) &&
                             (st.paramEditItem == -(1000 + r.idx)) &&
                             tis.focused(st.paramEdit);
        drawRoundedRect(dev, cells.nc, withA(Color(1, 1, 1, 1), alpha), 6.0f * s);
        drawRoundedBorder(dev, cells.nc,
                          withA(editing ? pBlue() : pLine(), alpha),
                          g_uiCtx.borderWidth(), 6.0f * s);
        const std::string vt = editing ? st.paramEdit.buf : r.f.icon;
        wctl::drawTextScaled(dev, g_uiCtx.font,
             vt.empty() ? u8"名称" : vt.c_str(),
             Rect(Vec2(cells.nc.pos.x + 6.0f * s, cells.nc.pos.y),
                  Vec2(cells.nc.size.x - 12.0f * s, cells.nc.size.y)),
             withA(vt.empty() ? pSub() : pInk(), alpha), TX * 0.92f, 0);
        if (editing && tis.caretOn()) {
            const float cx = cells.nc.pos.x + 6.0f * s +
                wctl::caretXFromByte(g_uiCtx.font, st.paramEdit.buf.c_str(),
                                     st.paramEdit.caret, TX * 0.92f);
            drawRect(dev, Rect(Vec2(cx, cells.nc.pos.y + 4.0f * s),
                               Vec2(1.4f * s, cells.nc.size.y - 8.0f * s)),
                     withA(pInk(), alpha));
        }
        pushHit(st, body, cells.nc, r.hitBase + 1);
    }
}

// ② 图标：预设 = **系统固定图标**（不吃 png、不响应点击）；
//         自定义 = 自己选的 png（按下换图），没设就摆「＋」
void PropBody::wbPaintIcon(const WbBox& g, const WbRowRef& r, const WbCells& cells) {
    // 预览底一律用**深色 chrome 底**：内置图标是白色剪影，
    // 画在浅灰上就等于「图标不显示」（这次的问题）
    const bool hasOwnBg = (!r.preset && r.f.hb);
    const Color bg = hasOwnBg
        ? Color(r.f.bg.r, r.f.bg.g, r.f.bg.b, r.f.bg.a * alpha)
        : Color(0.20f, 0.22f, 0.26f, alpha);
    drawRoundedRect(dev, cells.ic, bg, 4.0f * s);
    const float lum = 0.299f * bg.r + 0.587f * bg.g + 0.114f * bg.b;
    const Color ink = r.f.hi ? Color(r.f.ik.r, r.f.ik.g, r.f.ik.b, r.f.ik.a * alpha)
                           : (lum > 0.55f ? Color(0.20f, 0.22f, 0.26f, alpha)
                                          : Color(1, 1, 1, alpha));
    const std::string key = wbKeyOfName(r.f.icon);
    bool drew = false;
    if (r.preset) {
        if (!key.empty())
            drew = wctl::drawGlyphPng(dev, key.c_str(), cells.ic, alpha, ink, 0.56f);
    } else if (!r.f.png.empty()) {
        // 图标窗里挑的可能是 png，也可能是矢量形状（shape:xxx）
        drew = wctl::drawShapeIcon(dev, r.f.png.c_str(), cells.ic, alpha, ink) ||
               wctl::drawIconPngFile(dev, r.f.png.c_str(), cells.ic, alpha, ink, 0.56f);
    }
    if (!drew && !r.preset) {
        // 自定义还没设图：留一个「＋」提示（按这里去选 png）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"＋", cells.ic,
                             Color(ink.r, ink.g, ink.b, alpha * 0.55f),
                             g.iconW * 0.42f, 1);
    }
    if (!r.preset) pushHit(st, body, cells.ic, r.hitBase + 2);
}

// ③ 停留颜色：纯色块（真实 A 也画出来），点开系统调色板。
void PropBody::wbPaintColor(const WbBox& g, const WbRowRef& r, const WbCells& cells) {
    // 默认停留色跟窗口 chrome 一致：**关闭 = 红**，其余 = accent
    const bool isClose = (wbKeyOfName(r.f.icon) == "close");
    const Color dftStay = isClose
        ? Color(0xFF / 255.0f, 0x6B / 255.0f, 0x6B / 255.0f, 220.0f / 255.0f)
        : g.dftHv;
    const Color stay = r.f.hh ? r.f.hv : dftStay;
    drawRoundedRect(dev, cells.cc,
                    Color(stay.r, stay.g, stay.b, alpha * stay.a), 6.0f * s);
    drawRoundedBorder(dev, cells.cc, withA(pLine(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    pushHit(st, body, cells.cc, r.hitBase + 3);
}

// ④ 末格：预设 = 「启用 / 禁用」；自定义 = 「−」删掉这颗。
void PropBody::wbPaintAct(const WbRowRef& r, const WbCells& cells) {
    if (r.preset) {
        drawRoundedRect(dev, cells.ac, withA(r.f.on ? pBlue() : pRow(), alpha), 6.0f * s);
        if (!r.f.on)
            drawRoundedBorder(dev, cells.ac, withA(pLine(), alpha),
                              g_uiCtx.borderWidth(), 6.0f * s);
        // 字按**实测宽度**缩到格子里，绝不溢出/裁掉（「启用」两个字必须完整）
        const char* stTxt = r.f.on ? u8"启用" : u8"禁用";
        float tpx = TX * 0.82f;
        if (Font* tf = g_uiCtx.font) {
            const float w1 = wctl::measureTextScaled(tf, stTxt, 1.0f);
            if (w1 > 0.0f) tpx = std::min(tpx, cells.ac.size.x * 0.88f / w1);
        }
        wctl::drawTextScaled(dev, g_uiCtx.font, stTxt, cells.ac,
                             withA(r.f.on ? Color(1, 1, 1, 1) : pSub(), alpha),
                             tpx, 1);
        pushHit(st, body, cells.ac, r.hitBase + 7);
    } else {
        drawRoundedRect(dev, cells.ac, withA(pRow(), alpha), 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"−", cells.ac,
                             withA(Color(0.85f, 0.30f, 0.30f, 1.0f), alpha),
                             TX * 1.15f, 1);
        pushHit(st, body, cells.ac, r.hitBase + 5);
    }
}

// 一行（预设 / 自定义共用同一套画法，只有第一格与最后一格不同）；
// 四格顺序固定，位置全靠 wbCellsOf 一套推导。
void PropBody::wbDrawRow(const WbBox& g, const WbRowRef& r, int i) {
    fullRow();
    const Rect rr(Vec2(body.pos.x, y), Vec2(cw, g.rowH));
    drawRoundedRect(dev, rr, withA(pRow(), 0.55f * alpha), kRowR * s);
    const WbCells cells = wbCellsOf(g, rr);
    wbPaintName(g, r, cells, i);
    wbPaintIcon(g, r, cells);
    wbPaintColor(g, r, cells);
    wbPaintAct(r, cells);
    y += g.rowH + 6.0f * s; rowTop = y;
}

void PropBody::paintWbButtons(const wctl::ParamRow& R, int i) {
    // ---- 窗口按钮：**上下两块** ----
    // 上 = 系统自带的预设（关闭 / 最小化 / 最大化：名称是文本，不能改名不能删，
    //      只给「图标 / 停留颜色 / 启用禁用」）
    // 下 = 自己新建的按钮（名称是输入框、图标按下换 png、停留颜色、最后一格「−」删掉）
    std::vector<std::string> items;
    if (const std::string* pv = st.v.params.str(R.id))
        wctl::splitList(*pv, items, false);
    WbBox g;
    wbMeasure(g);

    static const char* const kPKeys[3]  = { "close", "min", "max" };
    static const char* const kPNames[3] = { u8"关闭", u8"最小化", u8"最大化" };

    // 某一段文字里找这颗按钮所在的下标（预设按名字找，没存过就返回 -1 用默认）
    auto wbIndexOfKey = [&](const std::string& key) -> int {
        for (int q = 0; q < (int)items.size(); q++) {
            WbF t;
            wbParse(items[(size_t)q], t);
            if (wbKeyOfName(t.icon) == key) return q;
        }
        return -1;
    };

    // ---- 上：系统预设（固定三颗）----
    {
        fullRow();
        const Rect hr(Vec2(body.pos.x, y), Vec2(cw, RH * 0.5f * s));
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"系统预设", hr,
                             withA(pSub(), alpha), TX * 0.85f, 0);
        y += RH * 0.5f * s + 2.0f * s; rowTop = y;
    }
    for (int p = 0; p < 3; p++) {
        WbRowRef r;
        r.preset = true;
        r.idx = wbIndexOfKey(kPKeys[p]);
        r.hitBase = kCtlWbPresetBase + p * 10;
        r.presetName = kPNames[p];
        if (r.idx >= 0) wbParse(items[(size_t)r.idx], r.f);
        else            r.f.icon = kPNames[p];   // 没存过 = 默认（启用、chrome 色）
        wbDrawRow(g, r, i);
    }

// ---- 下：自己新建的 ----
{
    y += 4.0f * s; rowTop = y;
    fullRow();
    const Rect hr(Vec2(body.pos.x, y), Vec2(cw, RH * 0.5f * s));
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"自定义按钮", hr,
                         withA(pSub(), alpha), TX * 0.85f, 0);
    y += RH * 0.5f * s + 2.0f * s; rowTop = y;
}
    bool anyCustom = false;
    for (int k = 0; k < (int)items.size(); k++) {
        WbRowRef r;
        wbParse(items[(size_t)k], r.f);
        if (!wbKeyOfName(r.f.icon).empty()) continue;   // 预设那几颗在上面的块里
        anyCustom = true;
        r.idx = k;
        r.hitBase = kCtlWbBase + k * 10;
        wbDrawRow(g, r, i);
    }
    if (!anyCustom) {
    fullRow();
    const Rect hr(Vec2(body.pos.x, y), Vec2(cw, RH * 0.6f * s));
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"（还没有，点下面的 + 新建一颗）", hr,
                         withA(pSub(), alpha), TX * 0.85f, 0);
    y += RH * 0.6f * s; rowTop = y;
    }
    // 「＋」新建一颗（名称输入框起手，图标自己换）
{
    fullRow();
    const Rect r(Vec2(body.pos.x, y), Vec2(cw, RH * 0.9f * s));
    drawRoundedRect(dev, r, withA(pRow(), alpha), kRowR * s);
    drawRoundedBorder(dev, r, withA(pBlue(), alpha), g_uiCtx.borderWidth(), kRowR * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"+", r,
                         withA(pBlue(), alpha), TX * 1.1f, 1);
    pushHit(st, body, r, kCtlListItemBase + i * 80 + 78);
    y += RH * 0.9f * s + RG * s; rowTop = y;
}
}


// 选项 / 每段文字（P_OPTS / P_SEG_LABELS）：槽位卡片列表
// 列表型参数：先把这一块的尺寸量完（一项也不画），三段绘制只读 OptBox。
void PropBody::optMeasure(const wctl::ParamRow& R, std::vector<std::string>& items,
                          OptBox& g) {
    if (const std::string* pv = st.v.params.str(R.id))
        wctl::splitList(*pv, items, R.id == wctl::P_SEG_LABELS);
    // 分段/页签：**空 = 脚本**。面板只摆「真有的数据」，一槽都不凭空补，
    // 也绝不在渲染里回写参数（写的唯一时机 = 用户自己点/敲）。
    // 数据超出「段数」的部分不摆出来（那段不存在），但也不删——删是用户的事。
    int segs = (int)st.v.params.num(wctl::P_SEGS, 3.0f);
    segs = std::min(32, std::max(2, segs));
    const bool slotRow = (R.id == wctl::P_SEG_LABELS);
    int nItem = std::max((int)items.size(), 1);   // 空列表也留一行（脚本态）
    // 分段/页签：**按段数把位置全摆出来**（5 段就 5 张槽位卡片，没写的也是空卡），
    // 这样「每个位置都能单独配颜色/透明度」不用先一个个点「＋」。
    if (slotRow) nItem = std::max((int)items.size(), segs);
    const float labH = RH * 0.55f * s;
    const float gapY = 6.0f * s;
    const float itemH = RH * 0.92f * s;
    const float itemGap = 6.0f * s;
    const float btnW = 28.0f * s;
    const float btnGap = 8.0f * s;
    // 分段/页签的槽位卡片布局（随「颜色编辑」模式变）：
    //   集体编辑 = 2 行（文本 / 图标），颜色与透明度都在上面的集体参数里；
    //   每段专属 = 3 行（文本 / 图标 / 四色 + 这一格透明度）。
    const bool perItemColors =
        ((int)st.v.params.num(wctl::P_SEG_COLOR_MODE, 0.0f) == 1);
    const float colH = (slotRow && perItemColors) ? itemH * 0.74f : 0.0f;
    const float gapY2 = 6.0f * s;
    const float cardH = slotRow ? (itemH * 2.0f + gapY2 +
                                   (perItemColors ? gapY2 + colH : 0.0f))
                                : itemH;
    // 「＋」永远有一个入口：满「段数」时是灰的「已满 · 去改段数」，
    // 点了也不写入（追加的拦截仍在点击侧）。不给入口 = 用户以为坏了。
    const bool plusCapped = slotRow && ((int)items.size() >= segs);
    const bool showPlus = true;
    const float plusH = itemH * 0.9f;
    const float totalH = 8.0f * s + labH + gapY +
                         (float)nItem * (cardH + itemGap) + plusH + 8.0f * s;
    g.nItem = nItem;
    g.slotRow = slotRow;
    g.perItemColors = perItemColors;
    g.plusCapped = plusCapped;
    g.labH = labH; g.gapY = gapY;
    g.itemH = itemH; g.itemGap = itemGap;
    g.btnW = btnW; g.btnGap = btnGap;
    g.colH = colH; g.gapY2 = gapY2;
    g.cardH = cardH; g.plusH = plusH; g.totalH = totalH;
}

// 第 1 行：这一项的文本（可点开编辑）+ 右侧「−」。空列表那一行画「脚本」占位。
void PropBody::paintOptItemText(const wctl::ParamRow& R, const OptBox& g, int i, int k,
                                 float iy, bool hasItem, bool canEdit, bool editing,
                                 const std::string& vt) {
    const float rowW0 = g.rr.size.x - 24.0f * s;
    const Rect cell(Vec2(g.rr.pos.x + 12.0f * s, iy),
                    Vec2(rowW0 - g.btnW - g.btnGap, g.itemH));
    drawRoundedRect(dev, cell, withA(pRow(), alpha), 6.0f * s);
    drawRoundedBorder(dev, cell,
                      withA((editing && st.paramEditField == 0) ? pBlue() : pLine(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    Rect dispR(Vec2(cell.pos.x + 8.0f * s, cell.pos.y),
               Vec2(cell.size.x - 16.0f * s, cell.size.y));
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         (!canEdit || vt.empty())
                             ? ((R.id == wctl::P_WB_BTNS)
                                    ? u8"close|#C8C8C8|#FF6B6B|#FFFFFF"
                                    : (g.slotRow ? u8"这一段的文本" : u8"脚本"))
                             : vt.c_str(),
                         dispR,
                         withA((!canEdit || vt.empty()) ? pSub() : pInk(), alpha),
                         TX, 0);
    if (editing && st.paramEditField == 0 && g_winMgr.textInput().caretOn()) {
        const float cx = cell.pos.x + 6.0f * s +
            wctl::caretXFromByte(g_uiCtx.font, st.paramEdit.buf.c_str(),
                                 st.paramEdit.caret, TX);
        drawRect(dev, Rect(Vec2(cx, cell.pos.y + 3.0f * s),
                           Vec2(1.4f * s, cell.size.y - 6.0f * s)),
                 withA(pInk(), alpha));
    }
    pushHit(st, body, cell,
            (g.slotRow ? kCtlSegSlotBase + i * 400 + k * 10 + 0
                     : kCtlListItemBase + i * 80 + k * 2 + 0));
    // 该行的「−」（空列表占位行不画）
    if (hasItem) {
        const Rect del(Vec2(g.rr.pos.x + g.rr.size.x - 12.0f * s - g.btnW, iy),
                       Vec2(g.btnW, g.itemH));
        drawRoundedRect(dev, del, withA(pRow(), alpha), 6.0f * s);
        drawRoundedBorder(dev, del, withA(pLine(), alpha),
                          g_uiCtx.borderWidth(), 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"−", del,
                             withA(pInk(), alpha), TX, 1);
        pushHit(st, body, del,
                (g.slotRow ? kCtlSegSlotBase + i * 400 + k * 10 + 6
                         : kCtlListItemBase + i * 80 + k * 2 + 1));
    }
}

// 第 2 行（仅分段/页签）：图标（可手填，也可按【选…】从素材面板挑）。
void PropBody::paintOptItemIcon(const OptBox& g, int i, int k, float iy,
                                 bool iconEditing, const std::string& vi) {
    const float iy2 = iy + g.itemH + g.gapY2;
    const float rowW0 = g.rr.size.x - 24.0f * s;
    const Rect ic(Vec2(g.rr.pos.x + 12.0f * s, iy2),
                  Vec2(rowW0 - g.btnW * 1.6f - g.btnGap, g.itemH));
    drawRoundedRect(dev, ic, withA(pRow(), alpha), 6.0f * s);
    drawRoundedBorder(dev, ic,
                      withA(iconEditing ? pBlue() : pLine(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    // 左边先画图（png 路径 / shape:xxx 矢量形状 / 内置字形键都认），再画名字
    const float side = g.itemH * 0.72f;
    const Rect icnR(Vec2(ic.pos.x + 4.0f * s,
                         ic.pos.y + (ic.size.y - side) * 0.5f),
                    Vec2(side, side));
    bool drewIco = false;
    if (!vi.empty())
        drewIco = wctl::drawShapeIcon(dev, vi.c_str(), icnR, alpha,
                                      withA(pInk(), alpha)) ||
                  wctl::drawIconPngFile(dev, vi.c_str(), icnR, alpha,
                                        Color(1, 1, 1, 1), 0.95f) ||
                  wctl::drawGlyphPng(dev, vi.c_str(), icnR, alpha,
                                     withA(pInk(), alpha), 0.9f);
    // 显示的是「人看得懂的名字」：形状名 / 文件名；空则给提示。
    // 选完立刻能看到「已选 xxx」，不用靠猜有没有生效。
    std::string shown;
    if (!vi.empty()) {
        shown = u8"已选：";
        const size_t bar = vi.find(':');
        const size_t cut = vi.find_last_of("/\\");
        if (bar != std::string::npos && bar == 4) {          // shape:xxx
            static const char* kN[] = { u8"方形", u8"圆", u8"三角",
                                        u8"多边形", u8"菱形", u8"五角星", u8"箭头", u8"胶囊" };
            static const char* kV[] = { "square", "circle", "triangle",
                                        "polygon", "diamond", "star", "arrow", "capsule" };
            const std::string sname = vi.substr(6);
            shown += sname;
            for (int q = 0; q < 8; q++)
                if (sname == kV[q]) { shown = u8"已选："; shown += kN[q]; break; }
        } else if (cut != std::string::npos) {
            shown += vi.substr(cut + 1);
        } else {
            shown += vi;
        }
    }
    const float tx0 = ic.pos.x + (drewIco ? side + 8.0f * s : 8.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         shown.empty() ? u8"图标（点【选…】挑一个）" : shown.c_str(),
                         Rect(Vec2(tx0, ic.pos.y),
                              Vec2(std::max(4.0f, ic.pos.x + ic.size.x - tx0 - 6.0f * s),
                                   ic.size.y)),
                         withA(shown.empty() ? pSub() : pInk(), alpha),
                         TX * 0.95f, 0);
    if (iconEditing && g_winMgr.textInput().caretOn()) {
        const float cx = tx0 +
            wctl::caretXFromByte(g_uiCtx.font, st.paramEdit.buf.c_str(),
                                 st.paramEdit.caret, TX * 0.95f);
        drawRect(dev, Rect(Vec2(cx, ic.pos.y + 3.0f * s),
                           Vec2(1.4f * s, ic.size.y - 6.0f * s)),
                 withA(pInk(), alpha));
    }
    pushHit(st, body, ic, kCtlSegSlotBase + i * 400 + k * 10 + 7);
    // 【选…】：打开素材面板，选中的图直接写进这一格的图标
    const Rect pick(Vec2(ic.pos.x + ic.size.x + g.btnGap, iy2),
                    Vec2(g.btnW * 1.6f, g.itemH));
    drawRoundedRect(dev, pick, withA(pRow(), alpha), 6.0f * s);
    drawRoundedBorder(dev, pick, withA(pBlue(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"选…", pick,
                         withA(pBlue(), alpha), TX * 0.9f, 1);
    pushHit(st, body, pick, kCtlSegSlotBase + i * 400 + k * 10 + 8);
}

// 第 3 行（仅「每段专属」模式）：这一段的常态/停留/选中/字色 + 透明度。
// 集体编辑模式下这一行整条不画（颜色与透明度都在上面的集体参数里），
// 卡片高度也按 2 行算，不留空白带（用户口径 2026-12-06）。
void PropBody::paintOptItemColors(const OptBox& g, int i, int k, float iy,
                                    const std::vector<std::string>& sf) {
    const float iy2 = iy + g.itemH + g.gapY2;
    const float gapX = 6.0f * s;
    const float rowW = g.rr.size.x - 24.0f * s;
    const float oneW = (rowW - gapX * 4.0f) / 5.0f;
    const float cy2 = iy2 + g.itemH + g.gapY2;
    ThemeColors& tc = currentColors();
    // 1 常态 / 2 停留 / 3 选中 / 4 文字色：色块（没填 = 跟随，画一圈虚线感的边）
    // 字段下标 = 部件号 + 1（部件 1..4 → sf[2..5]）
    for (int fld = 1; fld <= 4; fld++) {
        const Rect sw(Vec2(g.rr.pos.x + 12.0f * s + (oneW + gapX) * (float)(fld - 1), cy2),
                      Vec2(oneW, g.colH));
        int tok = 0;
        Color rgb(1, 1, 1, 1);
        const size_t fi = (size_t)(fld + 1);
        const bool has = wctl::colorParamRead(&sf[fi], tok, rgb);
        const Color shown = has
            ? ((tok > 0) ? ColorItemValue(tok - 1) : rgb)
            : (fld == 1 ? Color(tc.tabBg.r, tc.tabBg.g, tc.tabBg.b, 1.0f)
              : fld == 2 ? Color(tc.btnHover1.r, tc.btnHover1.g, tc.btnHover1.b, 1.0f)
              : fld == 3 ? Color(tc.accent.r, tc.accent.g, tc.accent.b, 1.0f)
                         : Color(tc.text.r, tc.text.g, tc.text.b, 1.0f));
        wctl::drawColorSwatch(dev, sw, shown, alpha, !has, 6.0f * s);
        pushHit(st, body, sw, kCtlSegSlotBase + i * 400 + k * 10 + fld);
    }
    // 5 这一格的透明度（0..100；文字透明度是上面那行参数，两者分开）
    const Rect ap(Vec2(g.rr.pos.x + 12.0f * s + (oneW + gapX) * 4.0f, cy2),
                  Vec2(oneW, g.colH));
    const bool apEditing = st.paramEditRow == i &&
                           st.paramEditItem == k &&
                           g_winMgr.textInput().focused(st.paramEdit) &&
                           st.paramEditField == 5;
    drawRoundedRect(dev, ap, withA(pRow(), alpha), 6.0f * s);
    drawRoundedBorder(dev, ap, withA(apEditing ? pBlue() : pLine(), alpha),
                      g_uiCtx.borderWidth(), 6.0f * s);
    const std::string av = sf[6].empty() ? "100" : sf[6];
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         apEditing ? st.paramEdit.buf.c_str() : av.c_str(),
                         ap, withA(apEditing ? pInk() : pSub(), alpha),
                         TX * 0.9f, 1);
    pushHit(st, body, ap, kCtlSegSlotBase + i * 400 + k * 10 + 5);
}

// 末尾「＋」：满段数时变灰成「段数已满 · 去改段数」（点了不写入）。
void PropBody::paintOptPlus(const OptBox& g, int i, float iy) {
const Rect plus(Vec2(g.rr.pos.x + 12.0f * s, iy),
                Vec2(g.rr.size.x - 24.0f * s, g.plusH));
drawRoundedRect(dev, plus, withA(pRow(), alpha), 6.0f * s);
drawRoundedBorder(dev, plus,
                  withA(g.plusCapped ? pLine() : pBlue(), alpha),
                  g_uiCtx.borderWidth(), 6.0f * s);
wctl::drawTextScaled(dev, g_uiCtx.font,
                     g.plusCapped ? u8"段数已满 · 去改段数" : u8"+  添加一项",
                     plus,
                     withA(g.plusCapped ? pSub() : pBlue(), alpha),
                     TX, 1);
pushHit(st, body, plus, kCtlListItemBase + i * 80 + 78);
}

// ---- 列表型（选项 / 各段文字）：**一项一行**，每项右侧一个「−」，
//      最后一项下面一个「+」；空列表 = 脚本注册态 ----
void PropBody::paintOptList(const wctl::ParamRow& R, int i) {
    std::vector<std::string> items;
    OptBox g;
    optMeasure(R, items, g);

    fullRow();
    g.rr = Rect(Vec2(body.pos.x, y), Vec2(cw, g.totalH));
    drawRoundedRect(dev, g.rr, withA(pRow(), alpha), kRowR * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, R.label,
                         Rect(Vec2(g.rr.pos.x + 12.0f * s, g.rr.pos.y + 5.0f * s),
                              Vec2(g.rr.size.x - 24.0f * s, g.labH)),
                         withA(pSub(), alpha), TX, 0);

    float iy = g.rr.pos.y + 8.0f * s + g.labH + g.gapY;
    for (int k = 0; k < g.nItem; k++) {
        const bool hasItem = (k < (int)items.size());
        // 空列表那一行 = 「脚本」占位（点一下开始写第一项）；分段/页签的数据槽同样可点改
        const bool canEdit = hasItem || g.slotRow || (k == 0 && items.empty());
        const bool editing = canEdit && st.paramEditRow == i &&
                             st.paramEditItem == k &&
                             g_winMgr.textInput().focused(st.paramEdit);
        // 槽位：`图标|文本|常态底|停留底|选中底|字色|透明度`（老档 5 段自动折算）
        std::vector<std::string> sf;
        if (hasItem) wctl::segSlotParse(items[(size_t)k], sf);
        else sf.assign((size_t)wctl::kSegFieldN, std::string());
        // 文本框里只放「文本」；图标单独一行（槽位行才有）
        const std::string vt = editing && st.paramEditField == 0
                             ? st.paramEdit.buf : sf[1];
        const bool iconEditing = editing && st.paramEditField == 7;
        const std::string vi = iconEditing ? st.paramEdit.buf : sf[0];
        paintOptItemText(R, g, i, k, iy, hasItem, canEdit, editing, vt);
        if (g.slotRow) paintOptItemIcon(g, i, k, iy, iconEditing, vi);
        if (g.slotRow && hasItem && g.perItemColors)
            paintOptItemColors(g, i, k, iy, sf);
        iy += g.cardH + g.itemGap;
    }
    paintOptPlus(g, i, iy);

    y += g.totalH + RG * s;
    rowTop = y;
}


// 其余：单行文字参数（上=行名，下=值框）
void PropBody::paramText(const wctl::ParamRow& R, int base, int i) {
    // 单行文字参数：分两段画（上 = 行名，下 = 值框），不挤在同一行
    std::string shown = st.v.text;
    if (R.id != wctl::P_LABEL) {
        const std::string* pv = st.v.params.str(R.id);
        if (pv) shown = *pv;
    }
    const bool editing = (st.paramEditRow == i) && (st.paramEditItem < 0) &&
                         g_winMgr.textInput().focused(st.paramEdit);
    const float labH = RH * 0.5f * s;          // 行名段高
    const float gapY = 5.0f * s;                   // 行名↔值框 的间隔
    const float valH = RH * 0.95f * s;          // 值框段高
    // 按钮的「按钮文字」行：值框占满整行 —— 不再被一枚【选…】切掉一截。
    // 图标单独给一行「图标」画在文字行下面：
    //   ① 不占文字的空间（用户口径：不要为了按钮把文本挤窄）；
    //   ② 入口是它自己的一整行，不会缩在边上找不到。
    const bool btnLabel = (R.id == wctl::P_LABEL && st.v.tpl == wctl::CTL_BUTTON);
    const float iconRowH = btnLabel ? (26.0f * s + 6.0f * s) : 0.0f;
    fullRow();
    const Rect rr(Vec2(body.pos.x, y),
                  Vec2(cw, labH + gapY + valH + 8.0f * s + iconRowH));
    drawRoundedRect(dev, rr, withA(pRow(), alpha), kRowR * s);
    // 行名（小一号的副字色，视觉上不和值抢）
    wctl::drawTextScaled(dev, g_uiCtx.font, R.label,
                         Rect(Vec2(rr.pos.x + 12.0f * s, rr.pos.y + 2.0f * s),
                              Vec2(rr.size.x - 24.0f * s, labH)),
                         withA(pSub(), alpha), TX, 0);
    st.paramBox = Rect(Vec2(rr.pos.x + 12.0f * s, rr.pos.y + labH + gapY),
                       Vec2(rr.size.x - 24.0f * s, valH));
    // 值框里只画文本（图标在下面「图标」行单独预览，不在这里挤文本）
    const float dispPad = 8.0f * s;
    if (editing) {
        drawRoundedRect(dev, st.paramBox,
                        withA(Color(1.0f, 1.0f, 1.0f, 1.0f), alpha), 6.0f * s);
        drawRoundedBorder(dev, st.paramBox, withA(pBlue(), alpha),
                          g_uiCtx.borderWidth(), 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, st.paramEdit.buf.c_str(),
                             st.paramBox, withA(pInk(), alpha), TX, 0);
    } else {
        drawRoundedRect(dev, st.paramBox, withA(pRow(), alpha), 6.0f * s);
        drawRoundedBorder(dev, st.paramBox, withA(pLine(), alpha),
                          g_uiCtx.borderWidth(), 6.0f * s);
        // 按钮行只显示文本那半段（图标已经在左边露出来了）
        std::string val = shown;
        if (btnLabel) {
            const size_t bar = val.find('|');
            if (bar != std::string::npos) val = val.substr(bar + 1);
        }
        Rect dispR(Vec2(st.paramBox.pos.x + dispPad, st.paramBox.pos.y),
                   Vec2(std::max(1.0f, st.paramBox.size.x - dispPad - 8.0f * s),
                        st.paramBox.size.y));
        wctl::drawTextScaled(dev, g_uiCtx.font,
                             val.empty() ? u8"文字（图标|文本 里的后半段）" : val.c_str(),
                             dispR,
                             withA(val.empty() ? pSub() : pInk(), alpha),
                             TX, 0);
    }
    if (editing && g_winMgr.textInput().caretOn()) {
        const float cx = st.paramBox.pos.x + 6.0f * s +
            wctl::caretXFromByte(g_uiCtx.font, st.paramEdit.buf.c_str(),
                                 st.paramEdit.caret, TX);
        drawRect(dev, Rect(Vec2(cx, st.paramBox.pos.y + 3.0f * s),
                           Vec2(1.4f * s, st.paramBox.size.y - 6.0f * s)),
                 withA(pInk(), alpha));
    }
    pushHit(st, body, rr, base + 3);
    // 按钮的「图标」行：左边预览 + 中间说明 + 右边【选图片…】。
    // 值 = `图标|文本` 的前半段（png 路径 / shape:xxx），空 = 未选。
    if (btnLabel) {
        const float rowTop = rr.pos.y + labH + gapY + valH + 8.0f * s;
        std::string lab;
        if (const std::string* pv = st.v.params.str(wctl::P_LABEL)) lab = *pv;
        const size_t bar = lab.find('|');
        const std::string icv = (bar != std::string::npos && bar > 0)
                                    ? lab.substr(0, bar) : std::string();
        // 左：预览方框
        const Rect ic(Vec2(rr.pos.x + 12.0f * s, rowTop),
                      Vec2(26.0f * s, 26.0f * s));
        drawRoundedRect(dev, ic, withA(pRow(), alpha), 6.0f * s);
        drawRoundedBorder(dev, ic, withA(icv.empty() ? pLine() : pBlue(), alpha),
                          g_uiCtx.borderWidth(), 6.0f * s);
        if (!icv.empty()) {
            const Rect ir(Vec2(ic.pos.x + 3.0f * s, ic.pos.y + 3.0f * s),
                          Vec2(ic.size.x - 6.0f * s, ic.size.y - 6.0f * s));
            wctl::drawShapeIcon(dev, icv.c_str(), ir, alpha, withA(pInk(), alpha)) ||
                wctl::drawIconPngFile(dev, icv.c_str(), ir, alpha,
                                      Color(1, 1, 1, 1), 0.95f) ||
                wctl::drawGlyphPng(dev, icv.c_str(), ir, alpha,
                                   withA(pInk(), alpha), 0.9f);
        }
        // 右：【选…】——打开图标悬浮窗（元件 / 矢量图），选中即写回
        const Rect chip(Vec2(rr.pos.x + rr.size.x - 12.0f * s - 66.0f * s, rowTop),
                        Vec2(66.0f * s, 26.0f * s));
        drawRoundedRect(dev, chip, withA(pRow(), alpha), 6.0f * s);
        drawRoundedBorder(dev, chip, withA(pBlue(), alpha),
                          g_uiCtx.borderWidth(), 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"选…", chip,
                             withA(pBlue(), alpha), TX * 0.9f, 1);
        pushHit(st, body, chip, kCtlBtnIconPick);
        // 中：已选什么（png 只显示文件名；shape:xxx 原样）
        std::string note = u8"未选 · 点右边选一张图";
        if (!icv.empty()) {
            std::string nm = icv;
            const size_t sl = nm.find_last_of("/\\");
            if (sl != std::string::npos) nm = nm.substr(sl + 1);
            note = u8"已选：" + nm;
        }
        const float nx = ic.pos.x + ic.size.x + 8.0f * s;
        const Rect nt(Vec2(nx, rowTop),
                      Vec2(std::max(1.0f, chip.pos.x - 8.0f * s - nx),
                           26.0f * s));
        wctl::drawTextScaled(dev, g_uiCtx.smallFont, note.c_str(), nt,
                             withA(icv.empty() ? pSub() : pInk(), alpha),
                             TX * 0.9f, 0);
    }
    y += rr.size.y + RG * s; rowTop = y;
}

} // namespace elemp
} // namespace ui
