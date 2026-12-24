// ModPage_Interact.cpp：模组页的「状态」层（每帧预同步 / 计时 / 属性面板回填）。
// 点击在 ModPage_Interact_Click.cpp、悬停在 _Hover.cpp、拖拽松手滚轮在 _Drag.cpp ——
// 四件事互不牵连，改点击不必再看悬停 700 行。
// 共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "WinHandlers.h"                    // pageops 的入口声明
#include "FilePick.h"                       // 选择模式保活（文件管理标签在场）
#include "platform/iface/IFileDialog.hpp"   // 设置卡 16:9 预览图：系统选图

namespace ui {

// 取色缓冲 → 参数串里的 `#RRGGBB-A`（**无逗号**：整条参数是逗号分隔的列表，
// 写成 `r,g,b,a` 会把一项劈成好几项 —— 弹一拉开调色板就凭空长出一堆按钮）。
static std::string hexColorA(const Color& pc) {
    auto q8 = [](float v) {
        int i8 = (int)(v * 255.0f + 0.5f);
        return std::min(255, std::max(0, i8));
    };
    char cbuf[32];
    std::snprintf(cbuf, sizeof cbuf, "#%02X%02X%02X-%d",
                  q8(pc.r), q8(pc.g), q8(pc.b), q8(pc.a));
    return std::string(cbuf);
}

static bool modPageTickPre(WindowInstance& win, float dt, modpage::State& st);
static void modPagePropColorBack(modpage::State& st);

static bool modPageTickPre(WindowInstance& win, float dt, modpage::State& st) {
    using namespace modpage;
    // 层级面板的「改动前」回调：撤销统一走文档级单栈（元素 + 层级树一起快照）
    st.layerDrop.owner = &st;
    st.layerDrop.beforeChange = [](void* o) { wiDocUndoPush(*static_cast<State*>(o)); };

    // 页面库：开窗即从本地读回一次（含旧 id 迁移）。放在 update 而不是渲染里，
    // 保证没进【页面】页之前 id 就已经是新格式，属性面板/卡片不会先看到 page_1。
    if (!st.wiPageInited) wiPagesLoadAll(st);

    layerset::updateDrop(st.layerDrop, dt);   // 层级下拉：列表惯性滚动衰减（真实 dt）
    assetpick::updateDrop(st.assetDrop, dt);  // 素材下拉：同上

    // 布局页中键平移画布：已收编到系统派发（WindowManager::beginMidPan/midPanDrag），
    // 统一按「指针落在沙盘 → 平移；落在滚轮容器 → 滚内容；空白 → 不响应」处理。
    // 页面侧不再读中键推进，避免与系统各推一次造成双倍位移。
    // 层级行「复制」请求 → 连元素一起复制（面板只登记，元素只有这里能动）
    if (st.layerDrop.copyReqRow >= 0) {
        wiEditCopyLayerRow(st, st.layerDrop.copyReqRow);
        st.layerDrop.copyReqRow = -1;
    }
return true;
}

static void modPageLayerReq(modpage::State& st) {
    using namespace modpage;
    // 层级行「编辑」请求 → 选中该元素并打开属性面板（面板只登记行号，选中/开面板都在这）
    if (st.layerDrop.editReqRow >= 0) {
        const int er = st.layerDrop.editReqRow;
        st.layerDrop.editReqRow = -1;
        if (er >= 0 && er < (int)st.layerDrop.rows.size()) {
            const int id = st.layerDrop.rows[(size_t)er].id;
            for (int i = 0; i < (int)st.wiLayers.size(); i++) {
                if (st.wiLayers[(size_t)i].id == id) {
                    st.wiGizSel = i;
                    st.wiLayerPick = i;
                    wiEditOpenProp(st);
                    break;
                }
            }
        }
    }
    // 素材选中 → 落块：每帧也查一次（松手事件若没送到这条路径，也不会漏掉生成）
    if (st.itemMode == 2 && !st.wiEditId.empty()) wiEditConsumePick(st);
}

static void modPagePropFocus(modpage::State& st) {
    using namespace modpage;
    if (!st.elemProp.open && g_winMgr.textInput().focused(st.elemProp.textEdit))
        g_winMgr.textInput().releaseFocus(st.elemProp.textEdit);
}

static void propColorBackParam(modpage::State& st) {
    using namespace modpage;
        // 专属参数里的颜色（开关的文字色 / 开关色）：取色缓冲变化就写回参数袋
        const Color& pc = st.elemProp.paramColorPick;
        const int pn = wctl::paramRowCount(st.elemProp.v.tpl);
        const wctl::ParamRow* prs = wctl::paramRows(st.elemProp.v.tpl);
        const int row = st.elemProp.paramColorRow;
        if (prs && row >= 0 && row < pn && prs[row].type == wctl::PR_COLOR) {
            int tok = 0;
            Color rgb(1, 1, 1, 1);
            const bool has = wctl::colorParamRead(st.elemProp.v.params.str(prs[row].id), tok, rgb);
            // 没设过时的「当前值」与点开时喂给取色器的一致（否则会凭空写一次默认色）
            const Color sysDef = wctl::paramDefaultColor(prs[row].id, st.elemProp.v.tpl);
            const Color cur = has ? (tok > 0 ? ColorItemValue(tok - 1) : rgb) : sysDef;
            if (pc.r != cur.r || pc.g != cur.g || pc.b != cur.b || pc.a != cur.a) {
                st.elemProp.v.params.setStr(prs[row].id,
                                            wctl::colorParamWrite(pc, st.elemProp.paramColorRole));
                st.elemProp.dirty = true;
            }
        }
}

static void propColorBackWb(modpage::State& st) {
    using namespace modpage;
        // 窗口按钮行里的「停留颜色」色块：取色缓冲变了就写回那一颗的第 2 段
        const Color& pc = st.elemProp.paramColorPick;
        const int k = st.elemProp.wbItem, field = st.elemProp.wbField;
        std::vector<std::string> items;
        if (const std::string* pv = st.elemProp.v.params.str(wctl::P_WB_BTNS))
            wctl::splitList(*pv, items, false);
        if (k >= 0 && k < (int)items.size() && field >= 1 && field <= 3) {
            std::string line = items[(size_t)k];
            for (size_t q = 0; (q = line.find(u8"｜", q)) != std::string::npos; ) line.replace(q, 3, "|");
            std::string seg[6];
            int fi = 0;
            for (char ch : line) {
                if (ch == '|') { if (fi < 5) fi++; continue; }
                seg[fi] += ch;
            }
            const size_t which = (size_t)field;           // 段 1 = 底 / 2 = 停留 / 3 = 图标色
            int tok = 0;
            Color cur(1, 1, 1, 1);
            const bool has = wctl::colorParamRead(&seg[which], tok, cur);
            if (!has || pc.r != cur.r || pc.g != cur.g || pc.b != cur.b || pc.a != cur.a) {
                // **必须写无逗号的形态**：这一整条参数是「逗号分隔的按钮列表」，
                // 写成 `c:r,g,b,a` 会把一项劈成好几项（用户报「开个调色板凭空长出一堆自定义按钮」）
                    seg[which] = hexColorA(pc);
                std::string line2 = seg[0];
                for (int q2 = 1; q2 < 6; q2++) line2 += "|" + seg[q2];
                items[(size_t)k] = line2;
                st.elemProp.v.params.setStr(wctl::P_WB_BTNS, wctl::joinList(items));
                st.elemProp.dirty = true;
            }
        }
}

static void propColorBackSeg(modpage::State& st) {
    using namespace modpage;
        // 分段/页签「每段专属」模式：某一格的「常态 / 停留 / 选中 / 字色」，
        // 取色变了就写回那一行的 `图标|文本|常态|停留|选中|字色|透明度`
        const Color& pc = st.elemProp.paramColorPick;
        const int k = st.elemProp.segItem, field = st.elemProp.segField;
        std::vector<std::string> items;
        if (const std::string* pv = st.elemProp.v.params.str(wctl::P_SEG_LABELS))
            wctl::splitList(*pv, items, true);
        if (k >= 0 && k < (int)items.size() + 32 &&
            field >= 2 && field <= 5 && field < wctl::kSegFieldN) {
            while ((int)items.size() <= k) items.push_back(std::string());   // 新位置补空槽
            std::vector<std::string> sf;
            wctl::segSlotParse(items[(size_t)k], sf);
            int tok = 0;
            Color cur(1, 1, 1, 1);
            const bool has = wctl::colorParamRead(&sf[(size_t)field], tok, cur);
            if (!has || pc.r != cur.r || pc.g != cur.g || pc.b != cur.b || pc.a != cur.a) {
                // 必须写无逗号的 `#RRGGBB-A`（整条参数是逗号分隔的槽位列表）
                    sf[(size_t)field] = hexColorA(pc);
                items[(size_t)k] = wctl::segSlotJoin(sf);
                st.elemProp.v.params.setStr(wctl::P_SEG_LABELS, wctl::joinList(items));
                st.elemProp.dirty = true;
            }
        }
}

static void propColorBackOwn(modpage::State& st) {
    using namespace modpage;
        const Color& pc = g_wiPropPickColor;
        Color& vc = (st.elemProp.colorTarget == 1) ? st.elemProp.v.textColor
                  : (st.elemProp.colorTarget == 2) ? st.elemProp.v.strokeColor
                  : (st.elemProp.colorTarget == 5) ? st.elemProp.v.shadowColor
                                                   : st.elemProp.v.color;
        if (pc.r != vc.r || pc.g != vc.g || pc.b != vc.b || pc.a != vc.a) {
            vc = pc;
            st.elemProp.dirty = true;
        }
}

static void modPagePropSync(modpage::State& st) {
    using namespace modpage;
    // 「其他」页显示的是当前 UI 的 id：面板开着时每帧跟元素走（换选中/重排后不残留旧 id）
    if (st.elemProp.open && st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size()) {
        const std::string want = wiElemUiId(st.wiLayerOwner, st.wiLayers[(size_t)st.wiPropIdx].id);
        if (st.elemProp.uiId != want) {
            st.elemProp.uiId = want;
            st.elemProp.uiIdCopied = false;      // 换了元素，"已复制"提示就该收掉
        }
    }
    // 分割线属性面板开着：每帧灌一次「绑定1/绑定2」候选（元素增删后下拉不残留旧 id）
    if (st.elemProp.open && st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size() &&
        st.wiLayers[(size_t)st.wiPropIdx].kind == 3 &&
        st.wiLayers[(size_t)st.wiPropIdx].tpl == wctl::CTL_DIVIDER) {
        wiEditFillBindList(st);
    }
    wiEditApplyProp(st);
}

// 属性面板「颜色」被点 → 开系统调色板（目标 = 面板值里的颜色，取色即写、下面再写回元素）
static void modPageOpenColorPicker(WindowInstance& win, modpage::State& st) {
    using namespace modpage;
    st.elemProp.wantColorPicker = false;
    if (st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size()) {
        const elemp::Values& pv = st.elemProp.v;
        if (st.elemProp.colorTarget == 3 || st.elemProp.colorTarget == 4 ||
            st.elemProp.colorTarget == 6) {
            // 专属参数颜色 / 窗口按钮卡片颜色：调色板直接绑面板的取色缓冲（地址在 State 里，稳定）
            BindColorPickerCustom(&st.elemProp.paramColorPick);
            if (st.elemProp.colorTarget == 3) BindColorPickerRole(&st.elemProp.paramColorRole);
        } else {
            int* rolePtr = (st.elemProp.colorTarget == 1) ? &st.elemProp.v.textRole
                         : (st.elemProp.colorTarget == 2) ? &st.elemProp.v.strokeRole
                         : (st.elemProp.colorTarget == 5) ? &st.elemProp.v.shadowRole
                                                          : &st.elemProp.v.colorRole;
            // 令牌色优先（跟随主题）：解析成现值喂给调色板，同时记下「上一个颜色」= 现值
            auto withRole = [](int role, const Color& bare) {
                return (role > 0) ? ColorItemValue(role - 1) : bare;
            };
            const int curRole = (st.elemProp.colorTarget == 1) ? pv.textRole
                              : (st.elemProp.colorTarget == 2) ? pv.strokeRole
                              : (st.elemProp.colorTarget == 5) ? pv.shadowRole
                                                               : pv.colorRole;
            g_wiPropPickColor = withRole(curRole, (st.elemProp.colorTarget == 1) ? pv.textColor
                                                      : (st.elemProp.colorTarget == 2) ? pv.strokeColor
                                                      : (st.elemProp.colorTarget == 5) ? pv.shadowColor
                                                                                       : pv.color);
            BindColorPickerCustom(&g_wiPropPickColor);
            // 四格**全部**认主题色令牌：点「系统配色」存令牌，换主题跟着换（原先只有图片乘色认）
            BindColorPickerRole(rolePtr);
        }
        SetColorPickerSpawnNear(win.id);
        g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
    }
}

static void modPageIconPick(modpage::State& st) {
    using namespace modpage;
    if (st.elemProp.wantIconPick) {
        // 【选…】一律打开**图标悬浮窗**（icon_pick：元件 / 矢量图两页），
        // 选中即写回调用处登记的那一格（槽位图标 / 按钮 `图标|文本` / 窗口按钮某颗），
        // 不新建元素、不改选中元素，也不弹系统选图框。
        st.elemProp.wantIconPick = false;
        st.elemProp.iconPickTarget.done = false;
        iconpick::bindTarget(&st.elemProp.iconPickTarget);
        iconpick::openPickerIn("assets/images");   // 只读 UI 图标库这一个目标文件夹
        st.wiPendingSel = -2;              // 不落块
        st.wiPendingKind = -1;
    }
    // 图标窗选中了 → 每帧取走（直接关窗 = done 一直 false，槽位保持原样）
    if (st.elemProp.iconPickTarget.done) {
        st.elemProp.iconPickTarget.done = false;
        if (st.elemProp.iconPickKind == 1)
            wiWriteButtonIcon(st, st.elemProp.iconPickTarget.value);
        else if (st.elemProp.iconPickKind == 3)
            elemp::wbWriteIcon(st.elemProp, st.elemProp.iconPickWbK, st.elemProp.iconPickTarget.value);
        else if (st.elemProp.iconPickKind == 4) {
            // 参数袋里的图片参数（超级按钮的内容图）：选中即写，空值 = 清掉（回到「未选」）
            if (st.elemProp.iconPickParam > 0) {
                st.elemProp.v.params.setStr(st.elemProp.iconPickParam,
                                            st.elemProp.iconPickTarget.value);
                st.elemProp.dirty = true;
            }
        } else
            wiWriteSlotIcon(st, st.elemProp.iconPickTarget.value);
    }
}

static void modPageEditImage(modpage::State& st) {
    using namespace modpage;
    if (st.elemProp.wantEditImage) {
        st.elemProp.wantEditImage = false;
        // 文本是文本，图片是图片/按钮：文本层与交互模板都**不接**底图（用户口径 2026-11-26）。
        // 文本上按「修改图片」= 不响应，避免文本块底下长出一张图。
        const bool isText = (st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size() &&
                             (st.wiLayers[(size_t)st.wiPropIdx].kind == 2 ||
                              st.wiLayers[(size_t)st.wiPropIdx].kind == 3));
        if (st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size() && !isText) {
            st.assetDrop.open = true;
            st.assetDrop.title = u8"图片";
            st.wiIntOpen = false;            // 面板互斥：避免与交互面板重叠
            st.wiWinTplOpen = false;
            st.wiTextQuick = false;
            st.wiPendingKind = 0;
            st.wiPendingSel  = st.wiPropIdx;
            st.elemProp.open = false;      // 先收起属性面板，让出右侧给素材面板
        }
    }
}

// 【文本】快捷面板取色：调色板写进进程级色槽，这里搬回面板值
static void modPageTextQuick(WindowInstance& win, modpage::State& st) {
    using namespace modpage;
    if (st.wiTextQuick) {
        const Color& tc = g_wiTqPickColor;
        if (tc.r != st.wiTqColor.r || tc.g != st.wiTqColor.g || tc.b != st.wiTqColor.b)
            st.wiTqColor = tc;
    }
    if (st.wiTqWantColor) {
        st.wiTqWantColor = false;
        g_wiTqPickColor = st.wiTqColor;
        BindColorPickerCustom(&g_wiTqPickColor);
        SetColorPickerSpawnNear(win.id);
        g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
    }
    // 画板上的「调色板」是**标记型 UI**（口 + 文本），按下不开取色窗：
    // 它不接交互，颜色只由属性面板「颜色」改（用户口径 2026-11-26）。
}

// 工具栏「按下反馈」：到点就收（真实 dt，不按帧数算）；提示计时 + 1.2s 节流落盘
static void modPageTimers(modpage::State& st, float dt) {
    using namespace modpage;
    if (st.wiEditPressT > 0.0f) {
        st.wiEditPressT = std::max(0.0f, st.wiEditPressT - dt);
        if (st.wiEditPressT <= 0.0f) st.wiEditBtnPress = -1;
    }

    // 提示不再由本页计时：`st.tip = 文案` 已当场交给引擎 toast（停留时长也归 toast 系统）
    // 状态落盘：1.2s 节流 + 内容比对，只有布局/标签/折叠真的变了才写盘
    st.saveAccum += dt;
    if (st.saveAccum >= 1.2f) {
        st.saveAccum = 0.0f;
        saveStateToDisk(st);
    }
}

// 属性面板开着时，把系统调色板的取色缓冲搬回面板值（只在真的绑着这一格时搬）
static void modPagePropColorBack(modpage::State& st) {
    using namespace modpage;
        // **只在调色板确实开着、且正绑着这一格时**才把取色缓冲搬回面板。
        // 以前这里每帧无条件搬：面板一开、colorTarget 还是 0，就把上次残留的取色缓冲
        // 顶掉元素自己的颜色（表现为「打开面板颜色被改成白色、上一个颜色也没了」）。
        int* roleOfTarget = (st.elemProp.colorTarget == 1) ? &st.elemProp.v.textRole
                          : (st.elemProp.colorTarget == 2) ? &st.elemProp.v.strokeRole
                          : (st.elemProp.colorTarget == 5) ? &st.elemProp.v.shadowRole
                          : (st.elemProp.colorTarget == 0) ? &st.elemProp.v.colorRole
                                                           : nullptr;
        // 三档判定：专属参数色 / 窗口按钮色 / 元素自身的四种颜色，各看各的绑定
        const bool pick3 = (st.elemProp.colorTarget == 3) &&
                           ColorPickerBoundTo(&st.elemProp.paramColorPick, &st.elemProp.paramColorRole);
        const bool pick4 = (st.elemProp.colorTarget == 4) &&
                           ColorPickerBoundTo(&st.elemProp.paramColorPick, nullptr);
        const bool pick6 = (st.elemProp.colorTarget == 6) &&
                           ColorPickerBoundTo(&st.elemProp.paramColorPick, nullptr);
        const bool pickN = (st.elemProp.colorTarget != 3 && st.elemProp.colorTarget != 4 &&
                            st.elemProp.colorTarget != 6) &&
                           ColorPickerBoundTo(&g_wiPropPickColor, roleOfTarget);
    if (pick3) propColorBackParam(st);
    else if (pick4) propColorBackWb(st);
    else if (pick6) propColorBackSeg(st);
    else if (pickN) propColorBackOwn(st);
}

// ============================================================
// 交互：条内钮 → 每列【+】→ 竖分割线拖动（拖到最小 = 隐藏 + 提示）
// ============================================================
void updateModPage(WindowInstance& win, float dt) {
    using namespace modpage;
    State& st = win.getState<State>();

    filepick::ensurePickUi();   // 选择模式期间：保证「文件管理编辑」标签在场并显示
    if (!modPageTickPre(win, dt, st)) return;
    modPageLayerReq(st);
    // 属性面板的滚动/惯性已交 RegionSystem（updateDrop 已删，不再有帧内衰减）
    // 调色板取到的新色 → 搬进面板值（面板只认自己那份，写回统一走 dirty）
    // 面板已关但文本内容还停在焦点里：先提交（否则这次输入会丢）
    modPagePropFocus(st);
    if (st.elemProp.open) modPagePropColorBack(st);
    modPagePropSync(st);
    if (st.elemProp.open && st.elemProp.wantColorPicker)
        modPageOpenColorPicker(win, st);
    // 属性面板 / 文本快捷面板关了：绑在它们身上的调色板一并关闭（不留孤窗）
    if (!st.elemProp.open && !st.wiTextQuick) {
        if (WindowInstance* cp = g_layerStack.findWindowByConfig("color_picker")) {
            if (ColorPickerBoundToTarget(&g_wiPropPickColor) ||
                ColorPickerBoundToTarget(&g_wiTqPickColor) ||
                ColorPickerBoundToTarget(&st.elemProp.paramColorPick))
                g_layerStack.closeWindow(cp->id);
        }
    }
    modPageIconPick(st);
    modPageEditImage(st);
    modPageTextQuick(win, st);
    modPageTimers(st, dt);
}

} // namespace ui

