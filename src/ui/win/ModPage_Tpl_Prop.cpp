// ModPage_Tpl_Prop.cpp：属性面板取值/写回助手 + 模板转发（从 ModPage_Tpl_Edit.cpp 拆出，P1 ≤1000 行，纯搬家）
#include "WinHandlers_ModPage.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "core/Num.h"    // parseFloat：输入框数值解析单源
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）
#include <cstring>        // memcmp：四角圆润是否被改过


namespace ui {
namespace modpage {


// 打开属性面板（「编辑」）：把这块元素的值装进面板
// 几何 + 颜色（宽高/位置/旋转/透明度/翻转/可见/裁剪/定位/九宫格/锚点/绝对距离/父级尺寸）
static void wiValuesGeometry(const State& st, const State::WILayer& L, elemp::Values& v) {
    v.name        = L.name;
    v.imgPath     = L.path;
    v.w           = L.w;
    v.h           = L.h;
    v.dx          = L.dx;
    v.dy          = L.dy;
    v.ang         = L.ang;
    v.rotPivot    = L.rotPivot;
    v.opacity     = L.opacity;
    v.flipH       = L.flipH;
    v.flipV       = L.flipV;
    v.visible     = L.visible;
    v.clipOverflow = L.clipOverflow;
    v.posMode     = L.posMode;
    v.grid        = L.grid;
    v.anch        = L.anch;
    v.absDx       = L.absDx;
    v.absDy       = L.absDy;
    // 父级 = 坐标原点：有父级时百分比按父块尺寸算、原点取父块中心（子级跟随父级）
    {
        const State::WILayer* P = nullptr;
        if (L.parentId >= 0)
            for (const State::WILayer& X : st.wiLayers)
                if (X.id == L.parentId) { P = &X; break; }
        v.boardW = P ? std::max(4.0f, P->w) : kWIEditArtW;
        v.boardH = P ? std::max(4.0f, P->h) : kWIEditArtH;
        v.ox     = P ? P->dx : 0.0f;
        v.oy     = P ? P->dy : 0.0f;
    }
    v.color       = (L.tintRole > 0) ? ColorItemValue(L.tintRole - 1) : L.tint;
    v.colorRole   = L.tintRole;
}

// 文字 + 形状（kind/shape/圆角/边数/抗锯齿/模糊/字体字号/字距行距/描边/阴影/对齐）
static void wiValuesText(const State::WILayer& L, elemp::Values& v) {
    // ---- 文本 ----
    v.kind        = L.kind;
    // 旧档的「按钮」= kind 1 且没有矢量形态：按图片对待（合并类型不改老工程外观）
    if (v.kind == 1 && L.shape == 0) v.kind = 0;
    v.shape       = L.shape;
    v.vround      = L.vround;
    v.vradFollow  = L.vradFollow;
    v.vstrokeOn   = (L.vstrokeOn || L.strokeW > 0.0f) ? (L.vstrokeOn || L.strokeW > 0.0f) : false;
    v.vstrokeWidthSys = L.vstrokeWidthSys;   // true = 描边宽系统派发
    v.vmode       = (L.vmode >= 0) ? L.vmode
                    : ((L.vradFollow) ? 2
                       : ((L.vround < 0.0f && L.crn[0] < 0.0f && L.crn[1] < 0.0f &&
                           L.crn[2] < 0.0f && L.crn[3] < 0.0f && L.vradPx[0] < 0.0f) ? 0 : 1));
    for (int ci = 0; ci < wi::kCornerRectCount; ci++) { v.crn[ci] = L.crn[ci]; v.vpx[ci] = L.vradPx[ci]; }

    v.vsides      = L.vsides;
    v.aa          = L.aa;
    v.blur        = L.blur;
    v.text        = L.text;
    v.fontPath    = L.fontPath;
    v.fontSize    = L.fontSize;
    v.lineGap     = L.lineGap;
    v.charGap     = L.charGap;
    v.weight      = L.weight;
    v.strokeW     = L.strokeW;
    if (L.kind == 1) v.strokeW = L.vstrokeWidthSys ? -1.0f : L.strokeW;   // 矢量：-1 = 系统派发
    v.strokeColor = (L.strokeRole > 0) ? ColorItemValue(L.strokeRole - 1) : L.strokeColor;
    v.textColor   = (L.textRole > 0) ? ColorItemValue(L.textRole - 1) : L.textColor;
    v.textRole    = L.textRole;
    v.strokeRole  = L.strokeRole;
    if (L.kind == 1 && L.strokeRole <= 0 && L.strokeColor.r < 0.02f && L.strokeColor.g < 0.02f && L.strokeColor.b < 0.02f)
        v.strokeRole = -1;   // 矢量默认黑色 → 视为「系统派发」
    v.shadowRole  = L.shadowRole;
    v.alignH      = L.alignH;
    v.alignV      = L.alignV;
    v.autoSize    = L.autoSize;
    v.textType    = L.textType;
    v.textShadow  = L.textShadow;
    v.shadowDist  = L.shadowDist;
    v.shadowAng   = L.shadowAng;
    v.shadowColor = (L.shadowRole > 0) ? ColorItemValue(L.shadowRole - 1) : L.shadowColor;
}

// 交互模板（kind 3）：模板名 + 状态/数值/选中项；老元素没有参数袋时用旧字段补一份
static void wiValuesTpl(const State::WILayer& L, elemp::Values& v) {
    // 交互模板（kind 3）：模板名 + 状态/数值/选中项，面板按模板决定出哪几行
    if (L.kind == 3) {
        const wctl::CtlDef& d = wiTplDef(L.tpl);
        v.tpl      = L.tpl;
        v.tplName  = d.name;
        v.wOn      = L.wOn;
        v.wVal     = L.wVal;
        v.wIdx     = L.wIdx;
        v.wHasOn   = d.hasOn;
        v.wHasVal  = d.hasVal;
        v.wHasIdx  = d.hasIdx;
        v.wHasText = d.hasText;
        v.wSegs    = d.segs;
        // 专属参数袋：老元素还没袋子 → 用旧字段补一份，面板才有初始值
        v.params = L.ctlParams;
        if (v.params.nums.empty() && v.params.strs.empty()) {
            if (d.hasOn)  v.params.setNum(wctl::P_ON,  L.wOn ? 1.0f : 0.0f);
            if (d.hasVal) v.params.setNum(wctl::P_VAL, L.wVal);
            if (d.hasIdx) v.params.setNum(wctl::P_IDX, (float)L.wIdx);
        }
    }
}

// 字体下拉：0 号「默认（跟随系统）」+ assets/fonts 目录里的每一档
static void wiValuesFonts(const State::WILayer& L, elemp::Values& v) {
    // 字体下拉：0 号「默认（跟随系统）」+ assets/fonts 目录里的每一档
    {
        v.fontNames.clear();
        v.fontRels.clear();
        v.fontCur = 0;
        const auto fl = wiFontOptions();
        for (size_t k = 0; k < fl.size(); k++) {
            v.fontNames.push_back(fl[k].name);
            v.fontRels.push_back(fl[k].rel);          // 0 号是空串 = 跟随系统
            if (fl[k].rel == L.fontPath) v.fontCur = (int)k;
        }
    }
}

// 把一块元素的值装进面板（四组各装一段，互不打听对方的字段）
static elemp::Values wiValuesFromLayer(const State& st, const State::WILayer& L) {
    elemp::Values v;
    wiValuesGeometry(st, L, v);
    wiValuesText(L, v);
    if (L.kind == 3) wiValuesTpl(L, v);
    wiValuesFonts(L, v);
    return v;
}

// 文本输入框：一份缓冲 + 提交回写（面板只存值，提交后打 dirty 交给写回路径）
static void wiBindTextEdit(State& st, const State::WILayer& L) {
    st.elemProp.textEdit.buf = L.text;
    st.elemProp.textEdit.orig = L.text;
    st.elemProp.textEdit.multiline = true;
    st.elemProp.textEdit.maxBytes = 2048;
    st.elemProp.textEdit.onCommit = [&st](const std::string& t) {
        st.elemProp.v.text = t;
        st.elemProp.dirty = true;
    };
}

// 名称输入框：同上（提交只改名字，不碰几何）
static void wiBindNameEdit(State& st, const State::WILayer& L) {
    st.elemProp.nameEdit.buf  = L.name;
    st.elemProp.nameEdit.orig = L.name;
    st.elemProp.nameEdit.maxBytes = 64;
    st.elemProp.nameEdit.placeholder = u8"名称";
    st.elemProp.nameEdit.onCommit = [&st](const std::string& text) {
        st.elemProp.v.name = text;
        st.elemProp.dirty  = true;
    };
}

// 数值提交：按字段解析回写（每一档在这里收自己的值域，面板别处不再夹一遍）
static void wiOnNumCommit(State& st, const std::string& text) {
    const int f = st.elemProp.numFieldCtl;
    st.elemProp.numFieldCtl = 0;
    if (f == 0 || text.empty()) return;
    // 解析失败（"12abc" / "--5" / 空）直接放弃，保持元素原值：
    // 用 atof 的话失败得 0，宽度会被悄悄改成 0，元素当场消失，人根本不知道是输入框干的。
    float val = 0.0f;
    if (!ui::parseFloat(text, val)) return;
        switch (f) {
        case elemp::kCtlOpVal:  st.elemProp.v.opacity = std::min(100, std::max(0, (int)std::round(val))); break;
        case elemp::kCtlWVal:   st.elemProp.v.w = std::min(8192.0f, std::max(4.0f, val)); break;
        case elemp::kCtlHVal:   st.elemProp.v.h = std::min(8192.0f, std::max(4.0f, val)); break;
        case elemp::kCtlXVal:   st.elemProp.v.dx = val + st.elemProp.v.ox; break;
        case elemp::kCtlYVal:   st.elemProp.v.dy = val + st.elemProp.v.oy; break;
        case elemp::kCtlRxVal:  st.elemProp.v.dx = st.elemProp.v.ox +
            (std::min(100.0f, std::max(0.0f, val)) - 50.0f) * 0.01f * st.elemProp.v.boardW; break;
        case elemp::kCtlRyVal:  st.elemProp.v.dy = st.elemProp.v.oy +
            (std::min(100.0f, std::max(0.0f, val)) - 50.0f) * 0.01f * st.elemProp.v.boardH; break;
        // 绝对距离（不缩放）：±8000 兜底，正 = 往画布内侧。
        //   输入单位跟着面板的单位走：px 直接存；% 先换算成设计像素（按画布该轴长度）再存。
        case elemp::kCtlAbsXVal:
            st.elemProp.v.absDx = std::min(8000.0f, std::max(-8000.0f,
                st.elemProp.absUnitPct ? val * 0.01f * std::max(1.0f, st.elemProp.v.boardW) : val));
            break;
        case elemp::kCtlAbsYVal:
            st.elemProp.v.absDy = std::min(8000.0f, std::max(-8000.0f,
                st.elemProp.absUnitPct ? val * 0.01f * std::max(1.0f, st.elemProp.v.boardH) : val));
            break;
        case elemp::kCtlAngVal: st.elemProp.v.ang = std::fmod(std::fmod(val, 360.0f) + 360.0f, 360.0f); break;
        case elemp::kCtlFontSizeVal: st.elemProp.v.fontSize = std::min(400.0f, std::max(6.0f, val)); break;
        case elemp::kCtlLineGapVal:  st.elemProp.v.lineGap = std::min(400.0f, std::max(-40.0f, val)); break;
        case elemp::kCtlCharGapVal:  st.elemProp.v.charGap = std::min(200.0f, std::max(-20.0f, val)); break;
        case elemp::kCtlStrokeVal:
        if (st.elemProp.v.kind == 1) {
            if (val < 0.0f) { st.elemProp.v.vstrokeWidthSys = true; st.elemProp.v.strokeW = 0.0f; }
            else { st.elemProp.v.vstrokeWidthSys = false; st.elemProp.v.strokeW = std::min(40.0f, val); }
        } else st.elemProp.v.strokeW = std::min(40.0f, std::max(0.0f, val));
        break;
        case elemp::kCtlWeightVal:   st.elemProp.v.weight = std::min(900, std::max(100, (int)std::round(val))); break;
        case elemp::kCtlWvVal: {
            const float lim = (st.elemProp.v.tpl == kTplSlider) ? 100.0f : 999.0f;
            st.elemProp.v.wVal = std::min(lim, std::max(0.0f, val));
            break;
        }
        case elemp::kCtlWvIdx: {
            const int n = std::max(2, st.elemProp.v.wSegs > 0 ? st.elemProp.v.wSegs : 3);
            st.elemProp.v.wIdx = std::min(n - 1, std::max(0, (int)std::round(val) - 1));
            break;
        }
        case elemp::kCtlVRoundVal:                        // 圆润值按 % 输入；负值 = 跟随系统，否则存 0..1
            if (st.elemProp.v.shape == 1) {               // 方形：这一行 = 一键设四角同值
                const float r = (val < 0.0f) ? wi::kRoundFollow
                    : std::min(wi::kRoundMax, std::max(wi::kRoundMin, val / wi::kRoundPct));
                for (int ci = 0; ci < wi::kCornerRectCount; ci++) st.elemProp.v.crn[ci] = r;
                st.elemProp.v.vround = r;
                break;
            }
            st.elemProp.v.vround = (val < 0.0f) ? wi::kRoundFollow
                : std::min(wi::kRoundMax, std::max(wi::kRoundMin, val / wi::kRoundPct)); break;
        case elemp::kCtlC0Val: case elemp::kCtlC1Val:
        case elemp::kCtlC2Val: case elemp::kCtlC3Val: {   // 某一角：只改这一个角
            const int ci = elemp::cornerOf(f);
            st.elemProp.v.crn[ci] = (val < 0.0f) ? wi::kRoundFollow
                : std::min(wi::kRoundMax, std::max(wi::kRoundMin, val / wi::kRoundPct));
            const float u = wi::cornerUniform(st.elemProp.v.crn, wi::kCornerRectCount);
            st.elemProp.v.vround = (u == wi::kRoundMixed) ? wi::kRoundFollow : u;
            break;
        }
        case elemp::kCtlVSidesVal:                        // 多边形边数（范围唯一来源 WIVecParams.h）
            st.elemProp.v.vsides = std::min(wi::kSidesMax,
                std::max(wi::kSidesMin, (int)std::round(val))); break;
        default: {
            // 专属参数数值格（id = 表基址 + 表行 * 10 + 1）：按那一行的值域落地（收敛单源在面板）
            if (f >= elemp::kCtlParamBase && f < elemp::kCtlParamBase + 900 &&
                (f - elemp::kCtlParamBase) % 10 == 1) {
                const int rowIdx = (f - elemp::kCtlParamBase) / 10;
                const int n = wctl::paramRowCount(st.elemProp.v.tpl);
                const wctl::ParamRow* prs = wctl::paramRows(st.elemProp.v.tpl);
                if (prs && rowIdx >= 0 && rowIdx < n && prs[rowIdx].type == wctl::PR_NUM) {
                    elemp::paramNumWrite(st.elemProp, prs[rowIdx],
                                  elemp::paramNumClamp(st.elemProp, prs[rowIdx], val));
                    st.elemProp.dirty = true;
                }
            }
            return;
        }
        }
    st.elemProp.dirty = true;
}

// 数值输入框：数字过滤 + 字节上限放行大数（各字段仍按自己的值域收敛）
static void wiBindNumEdit(State& st) {
    // 数值格可输入的字节上限：8 会挡住大数（沙盘宽/高可到六位以上）。
    // 各字段仍按自己的值域收敛（paramNumClamp / wiOnNumCommit 的 switch），这里只放行「打得进去」。
    st.elemProp.numEdit.maxBytes = 12;
    st.elemProp.numEdit.filter = TEXT_NUM;
    st.elemProp.numFieldCtl = 0;
    // 下拉的开合态由 DropdownSystem 按窗口/帧管理（不再有 dropCtl 需要复位）
    st.elemProp.numEdit.onCommit = [&st](const std::string& text) {
        wiOnNumCommit(st, text);
    };
}

// 打开属性面板（「编辑」）：把这块元素的值装进面板
void wiEditOpenProp(State& st) {
    if (st.wiGizSel < 0 || st.wiGizSel >= (int)st.wiLayers.size()) return;
    const State::WILayer& L = st.wiLayers[(size_t)st.wiGizSel];
    st.wiPropIdx = st.wiGizSel;
    // 换元素时若名称还停在编辑态：先放弃这次编辑（Esc 语义，恢复旧值，不污染新元素）
    if (g_winMgr.textInput().focused(st.elemProp.nameEdit)) g_winMgr.textInput().cancelFocus();
    if (g_winMgr.textInput().focused(st.elemProp.numEdit))  g_winMgr.textInput().cancelFocus();
    if (g_winMgr.textInput().focused(st.elemProp.textEdit)) g_winMgr.textInput().cancelFocus();
    // 属性面板「其他」页只显示当前选中元素的 id（子 id），页面主 id 归页面库显示。
    st.elemProp.uiId = wiElemUiId(st.wiLayerOwner, L.id);
    st.elemProp.uiIdCopied = false;
    st.elemProp.v = wiValuesFromLayer(st, L);
    st.elemProp.colorTarget = 0;
    wiBindTextEdit(st, L);
    g_wiPropPickColor = L.tint;
    wiBindNameEdit(st, L);
    st.elemProp.wantColorPicker = false;
    wiBindNumEdit(st);
    st.elemProp.open = true;
    st.elemProp.tab = 0;
    st.elemProp.scroll = 0;
    st.elemProp.dirty = false;
    st.elemProp.wantEditImage = false;
    st.assetDrop.open = false;
    st.layerDrop.open = false;
}


// 分割线「绑定1/绑定2」候选：整个画板的元素（排除分割线自己 + 它的祖先，避免成环）。
// 面板每帧灌一次，下拉候选永远最新；名字 = 类型 · 元素名。第二槽再排除第一槽已绑那块。
void wiEditFillBindList(State& st) {
    const int selfId = (st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size())
                       ? st.wiLayers[(size_t)st.wiPropIdx].id : -1;
    const int b1 = (st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size())
                   ? (int)st.wiLayers[(size_t)st.wiPropIdx].ctlParams.num(wctl::P_DIV_BIND, 0.0f) : 0;
    // X 是不是 selfId 的祖先（绑祖先会把分割线挂进自己，成环）
    auto isAncestor = [&](int X) {
        int pid = -1;
        for (const State::WILayer& L : st.wiLayers) if (L.id == selfId) { pid = L.parentId; break; }
        for (int g = 0; pid >= 0 && g < 32; g++) {
            if (pid == X) return true;
            int next = -1;
            for (const State::WILayer& L : st.wiLayers) if (L.id == pid) { next = L.parentId; break; }
            if (next == pid) break;
            pid = next;
        }
        return false;
    };
    st.elemProp.bindIds.clear();
    st.elemProp.bindNames.clear();
    st.elemProp.bindIds2.clear();
    st.elemProp.bindNames2.clear();
    for (const State::WILayer& X : st.wiLayers) {
        if (X.id == selfId || isAncestor(X.id)) continue;   // 不绑自己、不绑祖先
        const char* tn = u8"图片";
        if (X.kind == 1) tn = u8"矢量图";
        else if (X.kind == 2) tn = u8"文本";
        else if (X.kind == 3) tn = wctl::ctlDef(X.tpl).name;
        const std::string nm = std::string(tn) + u8" · " + X.name;
        st.elemProp.bindIds.push_back(X.id);
        st.elemProp.bindNames.push_back(nm);
        if (X.id != b1) {                    // 第二槽排除第一槽已绑
            st.elemProp.bindIds2.push_back(X.id);
            st.elemProp.bindNames2.push_back(nm);
        }
    }
}

// 矢量圆角「不随放大」的唯一固化口：半径 = 比例 × 设计短边（-1 跟随时取系统基准）。
// force = true 按当前大小重算全部角（改圆润值/关掉开关时）；false 只补还没固化的角。
static void vecRadFix(State::WILayer& L, bool force) {
    if (L.kind != 1 || L.shape == 0 || L.vradFollow) return;
    const float dShort = std::min(L.w, L.h);
    const float base = wi::kRoundFollowBase * g_uiCtx.radiusScale();
    if (L.shape == 1) {
        for (int i = 0; i < wi::kCornerRectCount; i++) {
            const float r = (L.crn[i] < 0.0f) ? base : L.crn[i];
            if (force || L.vradPx[i] < 0.0f) L.vradPx[i] = r * dShort;
        }
    } else {
        const float r = (L.vround < 0.0f) ? base : L.vround;
        if (force || L.vradPx[0] < 0.0f) L.vradPx[0] = r * dShort;
    }
}

void wiVecRadiusFix(State::WILayer& L)   { vecRadFix(L, false); }
void wiVecRadiusReset(State::WILayer& L) { vecRadFix(L, true); }

// 面板改了值 → 写回画板元素（面板不直接认识元素模型）
// 面板没脏时的补救：令牌色 / 令牌文字色每帧现查（主题切了，面板色块立刻显示新值），
// 一比对发现和元素快照不一样 → 补一个「脏」。返回 false = 这一帧没有要写的东西。
static bool wiApplyColorTokens(State& st) {
    const State::WILayer& Lc = st.wiLayers[(size_t)st.wiPropIdx];
    // 令牌色每帧现查：主题切了，面板色块立刻显示新值（顺带把快照刷新回元素）
    if (Lc.tintRole > 0) st.elemProp.v.color = ColorItemValue(Lc.tintRole - 1);
    // 文本/描边/阴影的令牌同理：每帧按当前主题现查，面板色块跟着换
    if (Lc.textRole > 0)   st.elemProp.v.textColor   = ColorItemValue(Lc.textRole - 1);
    if (Lc.strokeRole > 0) st.elemProp.v.strokeColor = ColorItemValue(Lc.strokeRole - 1);
    if (Lc.shadowRole > 0) st.elemProp.v.shadowColor = ColorItemValue(Lc.shadowRole - 1);
        const Color& pc = st.elemProp.v.color;
        const Color& pt = st.elemProp.v.textColor;
        const Color& ps = st.elemProp.v.strokeColor;
        if (pc.r != Lc.tint.r || pc.g != Lc.tint.g || pc.b != Lc.tint.b ||
            pt.r != Lc.textColor.r || pt.g != Lc.textColor.g || pt.b != Lc.textColor.b ||
            ps.r != Lc.strokeColor.r || ps.g != Lc.strokeColor.g || ps.b != Lc.strokeColor.b ||
            st.elemProp.v.colorRole != Lc.tintRole ||
            st.elemProp.v.textRole != Lc.textRole ||
            st.elemProp.v.strokeRole != Lc.strokeRole ||
            st.elemProp.v.shadowRole != Lc.shadowRole)
        st.elemProp.dirty = true;
    return st.elemProp.dirty;   // 进这里之前一定是「不脏」，所以真脏 = 刚比对出来
}

// 几何与外观：参考框刷新 → 宽高 → 锚点/网格/坐标模式 → 偏移/绝对距离 → 旋转/透明度/翻转 → 裁剪/颜色
static void wiApplyGeometry(State& st, State::WILayer& L, const elemp::Values& v) {
    // 父级参考框随时可能变（父级被拖动 / 改尺寸 / 换层级）：每次提交都按现值刷新，
    // 否则面板上的百分比是打开那一刻的旧父级算的，一改别的属性就会把元素拽回旧位置
    {
        const State::WILayer* P = nullptr;
        if (L.parentId >= 0)
            for (const State::WILayer& X : st.wiLayers)
                if (X.id == L.parentId) { P = &X; break; }
        st.elemProp.v.boardW = P ? std::max(4.0f, P->w) : kWIEditArtW;
        st.elemProp.v.boardH = P ? std::max(4.0f, P->h) : kWIEditArtH;
        st.elemProp.v.ox     = P ? P->dx : 0.0f;
        st.elemProp.v.oy     = P ? P->dy : 0.0f;
    }
    L.w = std::max(4.0f, v.w);
    L.h = std::max(4.0f, v.h);
    wiLayoutResolve(st);                     // 尺寸变了 → 中心跟着重算
    // 换锚点 / 换网格 / 换坐标模式：换的这一刻让元素停在原地，否则一点就跳一格，
    // 用户分不清是锚点还是位置（默认「保持中心不动」）
    const int newGrid = (v.grid == 5) ? 5 : 3;
    int newAnch = (newGrid == 5) ? ((v.anch >= 0 && v.anch <= 24) ? v.anch : 12)
                                 : ((v.anch >= 0 && v.anch <= 8)  ? v.anch : 4);
    const int newMode = (v.posMode == 1) ? 1 : 0;
    const bool bindChanged = (newGrid != L.grid) || (newMode != L.posMode);
    if (bindChanged) newAnch = wiAncRemap(L.grid, L.anch, newGrid);   // 换网格：按原相对位置就近落点
    const bool anchChanged = (newAnch != L.anch);
    if (bindChanged || anchChanged) {
        const Vec2 keepC = wiLayerCtr(L);      // 旧绑定下的中心
        L.grid = newGrid;
        L.posMode = newMode;
        L.anch = newAnch;
        wiLayoutResolve(st);
        wiLayerSetCenter(L, keepC);            // 新绑定下同一个中心
        st.elemProp.v.dx = L.dx;               // 面板百分比立刻显示新偏移
        st.elemProp.v.dy = L.dy;
    } else {
        L.dx = v.dx;
        L.dy = v.dy;
    }
    // 绝对距离（px）：只在绑定非中心的那根轴上参与落点（解算里读，见 wiAxisPos）
    L.absDx = std::min(8000.0f, std::max(-8000.0f, v.absDx));
    L.absDy = std::min(8000.0f, std::max(-8000.0f, v.absDy));
    L.rotPivot = (v.rotPivot >= 0 && v.rotPivot <= 8) ? v.rotPivot : 4;
    // 滚轮容器一律禁止旋转（用户口径 2026-12-25）：画板手柄禁转 + 属性面板改角度也不生效（钉回 0）
    if (wiLayerNoRotate(st, L)) {
        if (fabsf(L.ang) > 1e-4f) wiLayerSetAngleKeepPivot(L, 0.0f);
        st.elemProp.v.ang = 0.0f;
    } else if (fabsf(v.ang - L.ang) > 1e-4f) {
        wiLayerSetAngleKeepPivot(L, v.ang);   // 改角度：轴心钉住，（默认中心 = 中心不动）
    } else {
        L.ang = v.ang;
    }
    L.opacity = std::min(100, std::max(0, v.opacity));
    L.flipH = v.flipH;
    L.flipV = v.flipV;
    L.visible = v.visible;
    L.clipOverflow = v.clipOverflow;
    L.tint = v.color;
    // 主题色令牌：0 = 裸色；n = 色项下标+1（存令牌，绘制时现查）
    L.tintRole = (v.colorRole > 0) ? v.colorRole : 0;
    if (L.tintRole > 0) st.elemProp.v.color = ColorItemValue(L.tintRole - 1);  // 面板色块显示现值
}

// 文本（kind 2 才写，别的类型保持原值）
static void wiApplyText(State& st, State::WILayer& L, const elemp::Values& v) {
    if (v.kind == 2) {
        L.kind = 2;
        L.path.clear();               // 文本层不保留任何底图（用户口径 2026-11-26）
        L.text = v.text;
        L.fontPath = v.fontPath;
        L.fontSize = std::min(400.0f, std::max(6.0f, v.fontSize));
        L.lineGap  = v.lineGap;
        L.charGap  = v.charGap;
        L.weight   = std::min(900, std::max(100, v.weight));
        L.strokeW  = std::max(0.0f, v.strokeW);
        L.strokeColor = v.strokeColor;
        L.textColor   = v.textColor;
        // 主题色令牌：0 = 裸色；n = 色项下标+1（存令牌、绘制现查，换主题跟着变）
        L.textRole   = (v.textRole   > 0) ? v.textRole   : 0;
        L.strokeRole = (v.strokeRole > 0) ? v.strokeRole : 0;
        L.shadowRole = (v.shadowRole > 0) ? v.shadowRole : 0;
        if (L.textRole > 0)   st.elemProp.v.textColor   = ColorItemValue(L.textRole - 1);
        if (L.strokeRole > 0) st.elemProp.v.strokeColor = ColorItemValue(L.strokeRole - 1);
        L.alignH = v.alignH;
        L.alignV = v.alignV;
        L.autoSize = v.autoSize;
        L.textType = v.textType;
        L.textShadow  = v.textShadow;
        L.shadowDist  = std::min(64.0f, std::max(0.0f, v.shadowDist));
        L.shadowAng   = std::fmod(std::fmod(v.shadowAng, 360.0f) + 360.0f, 360.0f);
        L.shadowColor = v.shadowColor;
        if (L.shadowRole > 0) st.elemProp.v.shadowColor = ColorItemValue(L.shadowRole - 1);
    }
}

// 交互模板（kind 3）：模板 / 标签文字 / 状态；专属参数袋是权威存储，整袋写回
static void wiApplyCtl(State& st, State::WILayer& L, const elemp::Values& v) {
    if (v.kind == 3) {
        L.kind = 3;
        L.tpl  = v.tpl;
        L.text = v.text;
        L.wOn  = v.wOn;
        L.wVal = (v.tpl == kTplSlider) ? std::min(100.0f, std::max(0.0f, v.wVal))
                                       : std::min(999.0f, std::max(0.0f, v.wVal));
        L.wIdx = std::max(0, v.wIdx);
        // 专属参数是权威存储：整袋写回，绘制侧全部从它现查（旧字段留作兼容快照）
        L.ctlParams = v.params;
        if (const auto it = v.params.nums.find(wctl::P_ON); it != v.params.nums.end())
            L.wOn = it->second > 0.5f;
        if (const auto it = v.params.nums.find(wctl::P_VAL); it != v.params.nums.end())
            L.wVal = std::min(999.0f, std::max(0.0f, it->second));
        if (const auto it = v.params.nums.find(wctl::P_IDX); it != v.params.nums.end())
            L.wIdx = std::max(0, (int)it->second);
    }
}

// 图片 / 矢量图两种类型 + 矢量专属参数（圆润值/四角/边数/抗锯齿/模糊）
static void wiApplyKindAndVector(State& st, State::WILayer& L, const elemp::Values& v) {
    // 图片 / 矢量图是两种类型（用户口径 2026-11-26）：图片不带形态、不贴矢量；
    // 矢量图必须有形态且不贴图。这条分支只认类型，不做「形态当属性」的老玩法。
    if (v.kind == 1) {
        L.kind  = 1;
        L.shape = (v.shape >= 1 && v.shape <= 8) ? v.shape : 1;   // 1 方 2 圆 3 三角 4 多边形 5 菱形 6 星形 7 箭头 8 胶囊
        L.path.clear();
    } else if (v.kind == 0) {
        L.kind  = 0;
        L.shape = 0;
    }
    // 矢量专属参数：圆润值 -1 跟随系统 / 0..1 自定义、多边形边数 5..64；抗锯齿是图片/矢量共用的一格
    // 圆角随放大：只有「圆润值 / 四角」被改时才按当前比例 × 当前短边重新固化；
    // 拨这个开关本身**不动**固化值 —— 关掉的瞬间圆角回到这枚元素自己的固定像素（出生/上次设定时算的），
    // 于是「开→关」肉眼能明显看到圆角变小变硬，拉大也不会跟着变圆（用户口径 2026-12-05）。
    const bool radValEdit = (std::fabs(v.vround - L.vround) > 1e-6f) ||
                            (std::memcmp(v.crn, L.crn, sizeof L.crn) != 0);
    L.vround = (v.vround < 0.0f) ? wi::kRoundFollow
        : std::min(wi::kRoundMax, std::max(wi::kRoundMin, v.vround));
    // 方形逐角圆润：四角各夹到 0..1（负 = 跟随）；整体位 vround 仍存「四角同值」镜像
    for (int ci = 0; ci < wi::kCornerRectCount; ci++)
        L.crn[ci] = (v.crn[ci] < 0.0f) ? wi::kRoundFollow
            : std::min(wi::kRoundMax, std::max(wi::kRoundMin, v.crn[ci]));
    if (L.shape == 1) {
        const float u = wi::cornerUniform(L.crn, wi::kCornerRectCount);
        L.vround = (u == wi::kRoundMixed) ? wi::kRoundFollow : u;
    }
    // 圆润方式（用户口径 2026-12-24）：0 系统派发 / 1 自定义（四角各自 px）/ 2 跟随放大
    L.vmode = std::min(2, std::max(0, v.vmode));
    L.vstrokeOn = v.vstrokeOn;
    L.vstrokeWidthSys = v.vstrokeWidthSys;
    if (L.vmode == 0) {
        L.vradFollow = false;
        L.vround = wi::kRoundFollow;
        for (int ci = 0; ci < wi::kCornerRectCount; ci++) { L.crn[ci] = wi::kRoundFollow; L.vradPx[ci] = -1.0f; }
    } else if (L.vmode == 2) {
        L.vradFollow = true;
        if (L.vround < 0.0f) L.vround = 0.25f;
        for (int ci = 0; ci < wi::kCornerRectCount; ci++)
            L.vradPx[ci] = -1.0f;
    } else {
        L.vradFollow = false;
        for (int ci = 0; ci < wi::kCornerRectCount; ci++) L.vradPx[ci] = (v.vpx[ci] >= 0.0f) ? v.vpx[ci] : -1.0f;
    }
    (void)radValEdit;

    L.vsides = std::min(kWIVecSidesMax, std::max(kWIVecSidesMin, v.vsides));
    L.aa     = v.aa;
    L.blur   = v.blur;   // 元件专属：模糊化渲染（开 双线性 / 关 硬像素）
    // 矢量描边：颜色 / 颜色令牌 id / 自定义宽度（只在矢量类型下写回；文本走 wiApplyText）
    if (v.kind == 1) {
        // 描边宽：-1 = 系统派发（system borderWidth）/ ≥0 自定义设计像素
        L.vstrokeWidthSys = (v.strokeW < 0.0f);
        L.strokeW     = (v.strokeW < 0.0f) ? 0.0f : std::min(40.0f, v.strokeW);
        L.strokeColor = v.strokeColor;
        if (v.strokeRole < 0) { L.strokeRole = 5; }        // -1 = 系统派发（系统色项：文字色）
        else L.strokeRole = (v.strokeRole > 0) ? v.strokeRole : 0;
        if (L.strokeRole > 0) st.elemProp.v.strokeColor = ColorItemValue(L.strokeRole - 1);
    }
}

// 隐藏 = 彻底退场（不留在多选/调节里）；改名 = 层级行同步
static void wiApplyVisibility(State& st, State::WILayer& L, const elemp::Values& v) {
    // 隐藏 = 彻底退场：不能再被沙盘选中、不留在多选里（画板本身也不画它）
    if (!L.visible) {
        const int hid = L.id;
        for (size_t k = 0; k < st.wiMultiIds.size();) {
            if (st.wiMultiIds[k] == hid) st.wiMultiIds.erase(st.wiMultiIds.begin() + k);
            else k++;
        }
        if (st.wiGizSel == st.wiPropIdx) { st.wiGizSel = -1; st.wiGiz = 0; }
    }
    if (!v.name.empty() && L.name != v.name) {
        L.name = v.name;                                   // 层级行同步改名
        const int row = wiEditRowOf(st, L.id);
        if (row >= 0) layerset::setRowName(st.layerDrop, row, L.name);
    }
}

// 分割线（二分容器）绑定：被绑元素不是它的子级时，把层级行搬到分割线下
static void wiApplyDivider(State& st, const State::WILayer& L) {
    // 分割线（二分容器）绑定：参数袋点明槽 0/槽 1 绑谁。被绑元素必须是分割线的子级 ——
    // 若不是，把它（连带子树）的层级行搬到分割线下；下一帧 sync 会把 parentId 推导成它。
    if (L.kind == 3 && L.tpl == wctl::CTL_DIVIDER) {
        const int binds[2] = { (int)L.ctlParams.num(wctl::P_DIV_BIND, 0.0f),
                               (int)L.ctlParams.num(wctl::P_DIV_BIND2, 0.0f) };
        for (int bid : binds) {
            if (bid <= 0) continue;
            const State::WILayer* B = nullptr;
            for (const State::WILayer& X : st.wiLayers) if (X.id == bid) { B = &X; break; }
            if (!B || B->parentId == L.id) continue;   // 已是子级 / 找不到，跳过
            layerset::moveRowUnder(st.layerDrop, wiEditRowOf(st, bid), L.id);
        }
    }
}

// 面板改了值 → 写回画板元素（面板不直接认识元素模型）
void wiEditApplyProp(State& st) {
    const bool open = st.elemProp.open;
    // 面板已关但还有一次待提交（关它时先提交名称再收窗）→ 这一帧也要写进去
    if (!open && !st.elemProp.dirty) { st.wiPropIdx = -1; return; }
    if (st.wiPropIdx < 0 || st.wiPropIdx >= (int)st.wiLayers.size()) {
        st.elemProp.open = false;
        st.elemProp.dirty = false;
        st.wiPropIdx = -1;
        return;
    }
    // 颜色由系统调色板直接写进面板值（不经过 clickDrop），这里比对一次补齐「脏」
    if (!st.elemProp.dirty && !wiApplyColorTokens(st)) return;

    const elemp::Values& v = st.elemProp.v;
    State::WILayer& L = st.wiLayers[(size_t)st.wiPropIdx];
    wiDocUndoPushTag(st, 1);                 // 属性提交前压一份（拖滑块连改合并成一步）
    wiLayoutResolve(st);                     // 改之前先解算：参考框/比例必须是本帧的
    wiApplyGeometry(st, L, v);
    wiApplyText(st, L, v);
    wiApplyCtl(st, L, v);
    wiApplyKindAndVector(st, L, v);
    wiApplyVisibility(st, L, v);
    wiApplyDivider(st, L);
    st.elemProp.dirty = false;
    if (!open) st.wiPropIdx = -1;          // 关面板那一下的提交完成后才放开目标
}


// 「编辑」按钮：单块 = 打开属性面板；多选 ≥2 = 打开集体编辑面板（对齐 / 分布），不再进单块属性

} // namespace modpage
} // namespace ui
