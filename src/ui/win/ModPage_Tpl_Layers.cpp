// ModPage_Tpl_Layers.cpp：ModPage_Tpl.cpp 按功能区拆分（2026-12-03）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Math.h"   // kPi 等数学常数单源
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）
#include <functional>
#include <unordered_map>

namespace ui {
namespace modpage {

void wiEditCreateLayer(State& st, int kind, const std::string& rel,
                              const std::string& nm, float w, float h) {
    wiDocUndoPush(st);                            // 新建元素前压一份（撤销 = 整块消失）
    State::WILayer L;
    L.kind = kind;
    L.path = rel;
    if (!nm.empty()) L.name = nm;
    else {
        L.name = (kind == 2) ? u8"文本" : ((kind == 1) ? u8"矢量图" : u8"图片");
        char num[8];
        snprintf(num, sizeof(num), " %d", st.wiLayerSeq + 1);
        L.name += num;
    }
    L.id = ++st.wiLayerSeq;                       // 稳定 id：层级删行按它找回这一块
    L.w = (w > 0.0f) ? w : ((kind == 2) ? 420.0f : ((kind != 0) ? 320.0f : 480.0f));
    L.h = (h > 0.0f) ? h : ((kind == 2) ? 120.0f : ((kind != 0) ? 96.0f : 270.0f));
    if (kind == 2) L.fontPath = wiDefaultFontRel();   // 默认第一档本地字体（扫目录得到）
    const int n = (int)st.wiLayers.size();
    L.dx = ((float)(n % 3) - 1.0f) * 24.0f;        // 错开摆：三格一圈，免得全叠在中心
    L.dy = ((float)((n / 3) % 3) - 1.0f) * 24.0f;
    const int rootId = wiEditRootId(st);           // 容器内编辑 → 自动挂到当前容器下
    if (rootId >= 0) {
        L.parentId = rootId;
        for (const State::WILayer& X : st.wiLayers) if (X.id == rootId) {
            L.w = std::min(L.w, std::max(60.0f,  X.w * 0.55f));   // 默认不超过容器一半
            L.h = std::min(L.h, std::max(40.0f,  X.h * 0.55f));
            break;
        }
    }
    st.wiLayers.push_back(L);
    st.wiGizSel = (int)st.wiLayers.size() - 1;     // 新块直接进调节模式（蓝框+手柄立刻可见）
    st.wiGiz = 0;
    st.wiLayerPick = st.wiGizSel;
    if (rootId >= 0) layerset::addRowUnder(st.layerDrop, L.name, rootId, L.id);
    else             layerset::addRow(st.layerDrop, L.name, 0, L.id);
}

// 切到某个布局页：先把上一页的元素存回，再装这一页的元素并重建层级行。
// 用户口径「打开新建，怎么自动生成图片」→ 新页必须是空的，绝不继承别的页
void wiEditOpenPage(State& st, const std::string& id) {
    if (st.wiLayerOwner == id) return;
    // 进编辑 = 回 16:9（只有 16:9 画布能摆；其余档只是「模拟演示」，不是编辑态）。
    // 这一步在装页之前，免得用演示画布尺寸做 fit。
    st.sbRatio = 1;
    if (!st.wiLayerOwner.empty()) {
        st.wiPages[st.wiLayerOwner] = st.wiLayers;
        wiPagesSaveOne(st, st.wiLayerOwner);   // 切页 = 上一页落盘（本地存储）
    }
    st.wiLayerOwner = id;
    st.docUndo.clear();              // 换页 = 换文档：撤销历史不跨页
    st.docRedo.clear();
    wiScrollResetSim(st);            // 换页 = 滚轮容器模拟滚动偏移全部归零（旧页容器 id 不串到新页）
    wiSandboxViewReset(st);          // 换页 = 沙盘预览画面平移偏移归零（同上，防旧 id 串到新页）
    auto it = st.wiPages.find(id);
    st.wiLayers = (it != st.wiPages.end()) ? it->second : std::vector<State::WILayer>();
    // 这页自己的布局适配档（每个悬浮窗独立）
    {
        auto fIt = st.wiPageFit.find(id);
        st.pageFit = (fIt != st.wiPageFit.end()) ? fIt->second : 0;
    }
    st.wiLayerSeq = 0;
    for (const State::WILayer& L : st.wiLayers) st.wiLayerSeq = std::max(st.wiLayerSeq, L.id);
    st.wiGizSel = -1;
    st.wiGiz = 0;
    st.wiLayerPick = -1;
    st.wiLayerPickSeen = -1;
    st.layerDrop.open = false;
    // 装新页 = 重新记父子基准：不能把上一页的轴心位置当基准去减
    for (auto& L : st.wiLayers) L.pInit = false;
    st.wiFollowArtStamp = 0;
    st.wiEditRoots.clear();          // 换页 = 退出所有容器内嵌编辑（新页是空的）
    st.wiEditRootFit = true;
    layerset::resetRows(st.layerDrop);
    // 父子层级**跟着页面一起回来**（用户口径 2026-12-06）：
    //   以前这里把整页元素一律按 depth 0 补行 —— 下一帧「层级行 → parentId」的推导
    //   又按 depth 重写 parentId，于是刚读回来的父子关系当场被拍平（= 看着像「压根不存/不读」）。
    //   现在按 parentId 建树，再按「根 → 整棵子树」的顺序补行（父永远在子前面、子树连续），
    //   这样「最近的更浅上一行」一定就是真父级，depth 与 parentId 严格互推。
    {
        const int n = (int)st.wiLayers.size();
        std::vector<char> inScope((size_t)n, 0);
        std::unordered_map<int, int> idxOf;
        for (int i = 0; i < n; i++) {
            inScope[(size_t)i] = wiEditInScope(st, st.wiLayers[(size_t)i], true) ? 1 : 0;
            idxOf[st.wiLayers[(size_t)i].id] = i;
        }
        std::vector<std::vector<int>> kids((size_t)n);
        std::vector<int> roots;
        for (int i = 0; i < n; i++) {
            const int pid = st.wiLayers[(size_t)i].parentId;
            auto it = (pid >= 0) ? idxOf.find(pid) : idxOf.end();
            if (it != idxOf.end() && it->second != i) kids[(size_t)it->second].push_back(i);
            else                                      roots.push_back(i);   // 父级不在本页/自己 → 当根
        }
        std::vector<char> seen((size_t)n, 0);
        std::function<void(int, int)> emit = [&](int i, int depth) {
            if (i < 0 || i >= n || seen[(size_t)i]) return;
            seen[(size_t)i] = 1;
            if (inScope[(size_t)i])
                layerset::addRow(st.layerDrop, st.wiLayers[(size_t)i].name, depth,
                                 st.wiLayers[(size_t)i].id);
            for (int k : kids[(size_t)i]) emit(k, depth + 1);
        };
        for (int r : roots) emit(r, 0);
        for (int i = 0; i < n; i++) if (!seen[(size_t)i]) emit(i, 0);   // 环兜底：剩下的当根
    }
}

// 层级行被删/被改过 → 画板元素跟它对齐（行没了那块就删；下标可能整体前移）
void wiEditSyncLayers(State& st) {
    // ① 行没了 → 块挪进回收表（撤销删行还能按 id 拿回来）
    if (!st.wiLayers.empty()) {
        const int selId  = (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size())
                           ? st.wiLayers[(size_t)st.wiGizSel].id : -1;
        const int pickId = (st.wiLayerPick >= 0 && st.wiLayerPick < (int)st.wiLayers.size())
                           ? st.wiLayers[(size_t)st.wiLayerPick].id : -1;
        std::vector<State::WILayer> keep;
        keep.reserve(st.wiLayers.size());
        for (const State::WILayer& L : st.wiLayers) {
            bool found = false;
            for (const layerset::Row& r : st.layerDrop.rows) {
                if (r.id == L.id) { found = true; break; }
            }
            if (found) keep.push_back(L);
            else       st.wiTrash[L.id] = L;
        }
        if (keep.size() != st.wiLayers.size()) {
            st.wiLayers.swap(keep);
            st.wiGizSel = -1;
            st.wiGiz = 0;
            st.wiLayerPick = -1;
            for (size_t i = 0; i < st.wiLayers.size(); i++) {
                if (st.wiLayers[i].id == selId)  st.wiGizSel = (int)i;
                if (st.wiLayers[i].id == pickId) st.wiLayerPick = (int)i;
            }
        }
    }
    // ② 行又回来了（撤销删除）→ 从回收表把块拿回来，层级和画板重新一致
    for (const layerset::Row& r : st.layerDrop.rows) {
        if (r.id < 0) continue;
        bool has = false;
        for (const State::WILayer& L : st.wiLayers) { if (L.id == r.id) { has = true; break; } }
        if (has) continue;
        auto it = st.wiTrash.find(r.id);
        if (it == st.wiTrash.end()) continue;
        st.wiLayers.push_back(it->second);
        st.wiTrash.erase(it);
    }

    // ③ 叠放次序跟着层级行：面板里把行往上/往下挪，画板上的前后遮挡立刻变
    //    （行在越下面 = 画得越晚 = 压在上面，和「新建的行落在列表末尾」保持一致）
    {
        const int selId  = (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size())
                           ? st.wiLayers[(size_t)st.wiGizSel].id : -1;
        const int pickId = (st.wiLayerPick >= 0 && st.wiLayerPick < (int)st.wiLayers.size())
                           ? st.wiLayers[(size_t)st.wiLayerPick].id : -1;
        const int propId = (st.wiPropIdx >= 0 && st.wiPropIdx < (int)st.wiLayers.size())
                           ? st.wiLayers[(size_t)st.wiPropIdx].id : -1;
        std::vector<State::WILayer> ord;
        ord.reserve(st.wiLayers.size());
        for (const layerset::Row& r : st.layerDrop.rows) {
            for (const State::WILayer& L : st.wiLayers)
                if (L.id == r.id) { ord.push_back(L); break; }
        }
        for (const State::WILayer& L : st.wiLayers) {   // 回收表里的（没行）排最后，只留着不显示
            bool has = false;
            for (const State::WILayer& X : ord) if (X.id == L.id) { has = true; break; }
            if (!has) ord.push_back(L);
        }
        bool same = ord.size() == st.wiLayers.size();
        if (same) {
            for (size_t i = 0; i < ord.size(); i++)
                if (ord[i].id != st.wiLayers[i].id) { same = false; break; }
        }
        if (!same && !ord.empty()) {
            st.wiLayers.swap(ord);
            st.wiGizSel = -1;
            st.wiLayerPick = -1;
            st.wiPropIdx = -1;
            for (size_t i = 0; i < st.wiLayers.size(); i++) {
                const int id = st.wiLayers[i].id;
                if (id == selId)  st.wiGizSel = (int)i;
                if (id == pickId) st.wiLayerPick = (int)i;
                if (id == propId) st.wiPropIdx = (int)i;
            }
        }
    }

    // ④ 父子 + 跟随 + 显隐：层级行是「结构」的唯一说明，画板是「值」的唯一说明
    //    父子按 depth 推导：向上找最近一个比本行浅的行 = 父行
    {
        const auto& rows = st.layerDrop.rows;
        if ((int)st.layerDrop.hidden.size() != (int)rows.size())
            st.layerDrop.hidden.assign(rows.size(), 0);
        const bool fromPanel = st.layerDrop.visDirty;   // 这次是层级侧刚改的隐藏
        st.layerDrop.visDirty = false;
        for (int i = 0; i < (int)rows.size(); i++) {
            if (rows[i].id < 0) continue;
            State::WILayer* L = nullptr;
            for (auto& X : st.wiLayers) if (X.id == rows[i].id) { L = &X; break; }
            if (!L) continue;
            // 显隐：层级刚改 → 落到元素；否则元素（属性面板眼睛）→ 回写层级
            if (fromPanel) L->visible = (st.layerDrop.hidden[(size_t)i] == 0);
            else st.layerDrop.hidden[(size_t)i] = L->visible ? 0 : 1;
            // 父行
            int pIdx = -1;
            for (int k = i - 1; k >= 0; k--)
                if (rows[(size_t)k].depth < rows[i].depth) { pIdx = k; break; }
            const int pid = (pIdx >= 0) ? rows[(size_t)pIdx].id : -1;
            // 待定态（虚拟区域组）的控件：depth 缩进只用于图层面板显示层级，不做 parentId 绑定
            // —— 缩放/移动/复制由 wiPlaceApply 按虚拟区域重算，避免父级绑定带来的散乱。
            bool inTpl = false;
            for (int gid : st.wiPlaceIds) if (gid == rows[(size_t)i].id) { inTpl = true; break; }
            const int np = inTpl ? -1 : pid;  // 父级只说明「谁跟着谁走」：跟随统一在 wiChildrenFollow
            if (L->parentId != np) L->pInit = false;   // 换父级/拍平 → 重新记跟随基准，避免按旧父级位移误搬
            L->parentId = np;
        }
        wiChildrenFollow(st);       // 父级姿态变了 → 子级搬过去（N 级传到底；唯一实现）
    }

    // ④ 选中双向：点层级行 = 选中画板那块；点画板 = 层级行跟着高亮
    {
        const auto& rows = st.layerDrop.rows;
        const int gizId = (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size())
                          ? st.wiLayers[(size_t)st.wiGizSel].id : -1;
        const int rowId = (st.layerDrop.sel >= 0 && st.layerDrop.sel < (int)rows.size())
                          ? rows[(size_t)st.layerDrop.sel].id : -1;
        if (gizId != rowId) {
            if (rowId != st.wiSelSyncId) {
                // 层级侧先变：把画板选中切到这一行（隐藏块不选）
                int ni = -1;
                for (size_t i = 0; i < st.wiLayers.size(); i++)
                    if (st.wiLayers[i].id == rowId) { ni = (int)i; break; }
                if (ni >= 0 && st.wiLayers[(size_t)ni].visible &&
                    wiEditInScope(st, st.wiLayers[(size_t)ni], true)) {
                    st.wiGizSel = ni;
                    st.wiGiz = 0;
                } else {
                    st.layerDrop.sel = -1;   // 锁在容器内的后代不允许从层级行选中
                }
                st.wiSelSyncId = rowId;         // 隐藏/已删：只记住，不选中
            } else {
                // 画板侧先变：把层级行选中跟过去
                st.layerDrop.sel = -1;
                for (size_t i = 0; i < rows.size(); i++)
                    if (rows[i].id == gizId) { st.layerDrop.sel = (int)i; break; }
                st.wiSelSyncId = gizId;
            }
        }
    }
}

// 槽位图标写回（唯一实现）：value 写进 iconPickRow/Item 那一格的 f[0]，并清掉等待。
// 两条来源（旧素材面板 / 独立图标窗）都调这里，不再各写一份「取参数→拆槽→拼槽」。
void wiWriteSlotIcon(State& st, const std::string& value) {
    const int rowIdx = st.elemProp.iconPickRow, k = st.elemProp.iconPickItem;
    st.elemProp.iconPickRow  = -1;
    st.elemProp.iconPickItem = -1;
    if (rowIdx < 0 || k < 0 || value.empty()) return;
    const int nn = wctl::paramRowCount(st.elemProp.v.tpl);
    const wctl::ParamRow* pr = wctl::paramRows(st.elemProp.v.tpl);
    if (!pr || rowIdx >= nn || pr[rowIdx].id != wctl::P_SEG_LABELS) return;
    std::vector<std::string> all;
    if (const std::string* cv = st.elemProp.v.params.str(wctl::P_SEG_LABELS))
        wctl::splitList(*cv, all, true);
    while ((int)all.size() <= k) all.push_back(std::string());
    std::vector<std::string> f;
    wctl::segSlotParse(all[(size_t)k], f);
    f[0] = value;                                  // 图标 = 相对路径 或 shape:xxx（矢量形状）
    all[(size_t)k] = wctl::segSlotJoin(f);
    st.elemProp.v.params.setStr(wctl::P_SEG_LABELS, wctl::joinList(all));
    st.elemProp.dirty = true;
}

// 按钮（交互模板）的图标：写进「按钮文字」的 `图标|文本` 前半段（没有竖线就把原串当文本）。
// 注意：画布上的按钮读的是**元素 text**（ModPage_Tpl_Draw: wspec.label = L.text），
// 不是参数袋里的 P_LABEL —— 两处都要写，只写参数会「选完没反应」。
void wiWriteButtonIcon(State& st, const std::string& value) {
    if (value.empty()) return;
    // 现行文字：参数里有就用参数，否则用元素 text（面板对 P_LABEL 就是显示 text）
    std::string lab;
    if (const std::string* pv = st.elemProp.v.params.str(wctl::P_LABEL)) lab = *pv;
    if (lab.empty()) lab = st.elemProp.v.text;
    std::string txt = lab;
    const size_t bar = lab.find('|');
    if (bar != std::string::npos) txt = lab.substr(bar + 1);
    // 原来没有文字（按钮显示的是缺省「按钮」）→ 别让「选个图标」把文字一起弄没了：
    // 混合模式要的是图标 + 文本，这里把屏幕上原本就有的那两个字固化成文本。
    if (txt.empty()) txt = u8"按钮";
    const std::string joined = value + "|" + txt;
    st.elemProp.v.text = joined;                                   // ← 画布读的就是这个
    st.elemProp.v.params.setStr(wctl::P_LABEL, joined);            // ← 参数袋同步，落档一致
    st.elemProp.dirty = true;
}

// 落块的口径集中在一处：素材面板「真的点中了一张图」→ 生成一块 / 填老占位块。
// 松手、每帧更新都调它 —— 不依赖某一条鼠标事件一定送达（少一条事件也不会「只能生成一块」）
void wiEditConsumePick(State& st) {
    // 模拟演示档：任何「落块/改参数」都不许执行（演示不是编辑，布局数据不能被动）。
    if (st.sbRatio != 1) return;
    // ---- 分段/页签槽位的【选…】：只取一张图当图标，和「落块」是两条路，先处理 ----
    if (st.elemProp.iconPickRow >= 0) {
        // 旧素材面板路径（保留兼容）：面板开着才轮到这里
        if (st.assetDrop.open) {
            if (st.assetDrop.listDrag) return;
            if (!st.assetDrop.picked) return;
            st.assetDrop.picked = false;
            const int gi = st.assetDrop.sel;
            if (gi < 0 || gi >= (int)st.assetDrop.paths.size()) {
                st.elemProp.iconPickRow  = -1;
                st.elemProp.iconPickItem = -1;
                st.assetDrop.open = false;
                return;
            }
            wiWriteSlotIcon(st, st.assetDrop.paths[(size_t)gi]);
            st.assetDrop.open = false;
            return;
        }
        // 新图标悬浮窗路径：行号**不在这里清**。
        // 这里在 updateModPage 的第 71 行就被调用，而「选…」的开窗在 246 行之后 ——
        // 按下那一帧窗还没建出来，一看「窗不存在」就清行号，等选中回来时行号已经是 -1，
        // 写回直接 return，表现得就是「选了没反应」。行号只归两处管：
        // 请求开窗时（写死新的行/格）和真正写回后（wiWriteSlotIcon 自己清）。
        return;
    }
    if (st.wiPendingSel == -2) return;
    if (!st.assetDrop.open) {                      // 面板被关掉 = 这次没选，清掉等待
        st.wiPendingKind = -1;
        st.wiPendingSel  = -2;
        st.elemProp.iconPickRow  = -1;
        st.elemProp.iconPickItem = -1;
        return;
    }
    if (st.assetDrop.listDrag) return;             // 还按着/在滚列表：等松手
    // 「矢量图」入口（素材面板顶部两枚）：直接生成为矢量图形，不挑文件
    if (st.assetDrop.vecPicked) {
        st.assetDrop.vecPicked = false;
        const int rawShp = st.assetDrop.vecShape;
        const int shp = (rawShp >= 1 && rawShp <= 8) ? rawShp : 1;
        static const char* kShpName[9] = { u8"", u8"矢量方形", u8"矢量圆",
                                           u8"矢量三角", u8"矢量多边形",
                                           u8"矢量菱形", u8"矢量五角星", u8"矢量箭头",
                                           u8"矢量胶囊" };
        const std::string nm = kShpName[shp];
        const ThemeColors& cc = currentColors();
        const Color vecTint(cc.accent.r, cc.accent.g, cc.accent.b, 1.0f);
        const bool canFillV = (st.wiPendingSel >= 0 && st.wiPendingSel < (int)st.wiLayers.size() &&
                               st.wiLayers[(size_t)st.wiPendingSel].kind != 2 &&
                               st.wiLayers[(size_t)st.wiPendingSel].kind != 3 &&
                               st.wiLayers[(size_t)st.wiPendingSel].path.empty() &&
                               st.wiLayers[(size_t)st.wiPendingSel].shape == 0 &&
                               st.wiLayers[(size_t)st.wiPendingSel].kind != 1);
        if (canFillV) {                            // 填老占位块：变成矢量块
            State::WILayer& L = st.wiLayers[(size_t)st.wiPendingSel];
            L.kind  = 1;                           // 1 = 矢量图（独立类型，不是图片的形态）
            L.shape = shp;
            L.path.clear();
            wiVecRadiusFix(L);                     // 圆角不随放大：按出生尺寸固化一次
            L.tint = vecTint;
            L.tintRole = 7;   // 默认颜色 = 跟随系统（强调色色项 id，换主题跟着变）
            L.name = nm;
            if (st.wiPendingSel < (int)st.layerDrop.rows.size())
                layerset::setRowName(st.layerDrop, st.wiPendingSel, nm);
            st.wiPendingKind = -1;
            st.wiPendingSel  = -2;
            st.assetDrop.open = false;
        } else {                                   // 新建一块矢量元素
            wiEditCreateLayer(st, 1, "", nm, 320.0f, 320.0f);
            if (!st.wiLayers.empty()) {
                State::WILayer& L = st.wiLayers.back();
                L.shape = shp;
                L.tint  = vecTint;
                L.tintRole = 7;   // 默认颜色 = 跟随系统（强调色色项 id）
                wiVecRadiusFix(L);                 // 圆角不随放大：按出生尺寸固化一次
            }
            st.wiPendingKind = -1;
            st.wiPendingSel  = -2;
            st.assetDrop.open = false;
        }
        return;
    }
    if (!st.assetDrop.picked) return;
    const int gi = st.assetDrop.sel;
    st.assetDrop.picked = false;                   // 一次落块只认一次选择
    if (gi < 0 || gi >= (int)st.assetDrop.paths.size()) return;
    const std::string& rel = st.assetDrop.paths[(size_t)gi];
    std::string nm = st.assetDrop.names[(size_t)gi];
    const size_t dot = nm.find_last_of('.');
    if (dot != std::string::npos) nm = nm.substr(0, dot);
    int tw = 0, th = 0;                            // 图片真实像素：框一次到位
    g_images.probeSize(rel.c_str(), tw, th);
    // 文本层不接底图（用户口径 2026-11-26「文本是文本，图片是图片或按钮」）：
    // 选中的是文本时，这一下按【图片】/【按钮】不填它，改成新建一块同类元素
    const bool canFill = (st.wiPendingSel >= 0 && st.wiPendingSel < (int)st.wiLayers.size() &&
                          st.wiLayers[(size_t)st.wiPendingSel].kind != 2 &&
                          st.wiLayers[(size_t)st.wiPendingSel].kind != 3 &&
                          st.wiLayers[(size_t)st.wiPendingSel].kind != 1);   // 矢量图是独立类型：不接底图
    if (canFill) {
        State::WILayer& L = st.wiLayers[(size_t)st.wiPendingSel];
        L.kind = 0;                    // 统一成图片（按钮类型已合并）
        L.shape = 0;
        L.path = rel;
        if (tw > 0 && th > 0) { L.w = (float)tw; L.h = (float)th; }
        if (!nm.empty()) {
            L.name = nm;
            if (st.wiPendingSel < (int)st.layerDrop.rows.size()) {
                layerset::setRowName(st.layerDrop, st.wiPendingSel, nm);
            }
        }
    } else {
        wiEditCreateLayer(st, 0, rel, nm, (float)tw, (float)th);
    }
    st.wiLayerPickSeen = gi;
    if (canFill) {                       // 填老占位块：一次性，填完收摊
        st.wiPendingKind = -1;
        st.wiPendingSel  = -2;
    } else {                             // 生成新块：面板还开着就**继续等下一张**
        st.wiPendingSel = -1;            // 再点一张缩略图 = 再生成一块（不用每次回去按按钮）
    }
}


    // 画文本层（kind==2）：字体 / 字号 / 行距 / 字距 / 颜色 / 描边 / 粗细 / 对齐 / 文本类型
// 一个字符一个字符地画 —— 字间距、描边（八个方向的偏移）、粗体（一次微偏移加粗）
// 都靠这个粒度实现；整段画的话这三样都没处放。
// 返回「下一个字符的起始下标」（不是字节长度）。长度 = 返回值 - 当前下标。
// 名字带 End 就是为了防止再被当长度用——上一版正是这里把长度当成了下标，
// 导致沙盘文本里第 2、3 个字解码成乱码 → 全显示「?」（属性面板却正常）。
size_t wiUtf8End(const std::string& s, size_t i) {
    if (i >= s.size()) return s.size();
    const unsigned char c = (unsigned char)s[i];
    size_t n = 1;
    if (c >= 0xF0) n = 4;
    else if (c >= 0xE0) n = 3;
    else if (c >= 0xC0) n = 2;
    return std::min(s.size(), i + n);
}

void wiDrawTextLayer(RenderDevice* dev, const SandboxHandle& h,
                            const State::WILayer& L, float alpha) {
    ui::crashBreadcrumb("draw-text");
    ui::Font* f = wiTextFont(dev, L.fontPath);
    if (!f || !f->isReady()) return;
    if (L.text.empty()) return;
    f->ensureGlyphs(dev, L.text.c_str());
    // 逐字兜底：批量烘焙只要漏一个就补一个（缺字最终才画成「?」）。
    for (size_t i = 0; i < L.text.size(); ) {
        const size_t end = wiUtf8End(L.text, i);
        const size_t n = end - i;
        uint32_t cp = 0;
        const unsigned char c0 = (unsigned char)L.text[i];
        if (c0 < 0x80) cp = c0;
        else if (c0 >= 0xF0) cp = c0 & 0x07;
        else if (c0 >= 0xE0) cp = c0 & 0x0F;
        else cp = c0 & 0x1F;
        for (size_t k = 1; k < n && i + k < L.text.size(); k++)
            cp = (cp << 6) | ((unsigned char)L.text[i + k] & 0x3F);
        if (cp != '\n' && cp != '\r' && !f->hasGlyph(cp)) f->ensureOne(dev, cp);
        i = end;
    }
    if (!f->isReady()) return;
    // 世界 1 单位 = 屏幕上多少像素（沙盘等比缩放；x/y 同倍）
    const Vec2 o = g_sandboxes.worldToScreen(h, Vec2(0.0f, 0.0f));
    const Vec2 u = g_sandboxes.worldToScreen(h, Vec2(1.0f, 1.0f));
    const float z  = std::max(0.01f, u.x - o.x);
    // 字号/行距/字距/描边都是「设计像素」，跟整块界面乘同一个 k（一个因子，不分成两轴）
    const float k  = wiLayerScaleNow(L);
    const Vec2  sz = wiLayerSizeNow(L);
    const float fs = std::min(400.0f, std::max(6.0f, L.fontSize)) * k;
    const float uS = fs / std::max(1.0f, f->pixelHeight());   // 1 字体像素 = uS 世界单位

    const float lhW  = f->lineHeight() * uS + L.lineGap * k;   // 行高（世界单位）
    const float gapW = L.charGap * k;                          // 字距（同一个 k）
    auto cpOf = [](const std::string& s, size_t i, size_t n) -> uint32_t {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x80) return c;
        uint32_t r;
        if (c >= 0xF0)      r = c & 0x07;
        else if (c >= 0xE0) r = c & 0x0F;
        else                r = c & 0x1F;
        for (size_t k = 1; k < n && i + k < s.size(); k++)
            r = (r << 6) | ((unsigned char)s[i + k] & 0x3F);
        return r;
    };

    // 行：先按显式换行（\n / \r）切段，再按元素框宽（sz.x，世界单位）自动换行。
    //   · 行宽口径与下面绘制同源：字形 advance × uS + 字距 gapW（N 字只有 N-1 条缝）；
    //   · 单个字比框还宽时也单独占一行（不丢字、不死循环）；
    //   · 上限保护：超长文本只画前 32 行，避免一帧堆出几万个 quad。
    const float maxLW = std::max(1.0f, sz.x);
    std::vector<std::string> lines;
    {
        std::string cur;
        float curW = 0.0f;
        for (size_t i = 0; i < L.text.size() && lines.size() < 32; ) {
            const size_t end = wiUtf8End(L.text, i);
            const std::string ch = L.text.substr(i, end - i);
            i = end;
            if (ch == "\n" || ch == "\r") {
                lines.push_back(cur); cur.clear(); curW = 0.0f;
                continue;
            }
            GlyphQuad q;
            const float adv = f->getQuad(cpOf(ch, 0, ch.size()), q) ? q.advance * uS : 0.0f;
            const float needW = cur.empty() ? adv : curW + gapW + adv;
            if (!cur.empty() && needW > maxLW) {   // 放不下 → 这个字起新行
                lines.push_back(cur);
                cur = ch;
                curW = adv;
            } else if (cur.size() + ch.size() <= 1024) {
                cur += ch;
                curW = needW;
            }
        }
        if (lines.size() < 32) lines.push_back(cur);
    }
    if (lines.empty()) return;

    const Vec2  ctr  = wiLayerCtr(L);
    const Vec2  cs   = g_sandboxes.worldToScreen(h, ctr);
    const float rad  = wiLayerAngW(L) * kPi / 180.0f;
    const float ca   = cosf(rad), sa = sinf(rad);

    // 块内局部坐标（相对块中心）→ 屏幕：先按翻转取镜像，再按角度旋转
    auto mapP = [&](float lx, float ly) {
        const float mx = L.flipH ? -lx : lx;
        const float my = L.flipV ? -ly : ly;
        return Vec2(cs.x + (mx * ca - my * sa) * z,
                    cs.y + (mx * sa + my * ca) * z);
    };

    // 令牌色先到系统现查（主题一换，这三个色跟着换；裸色照旧用自己存的）
    const Color tcol = (L.textRole   > 0) ? ColorItemValue(L.textRole - 1)   : L.textColor;
    const Color scol = (L.strokeRole > 0) ? ColorItemValue(L.strokeRole - 1) : L.strokeColor;
    const Color hcol = (L.shadowRole > 0) ? ColorItemValue(L.shadowRole - 1) : L.shadowColor;
    const Color fill  (tcol.r, tcol.g, tcol.b, tcol.a * alpha);
    const Color stroke(scol.r, scol.g, scol.b, scol.a * alpha);
    const float srW  = std::max(0.0f, std::min(40.0f, L.strokeW)) * k;   // 描边半径（世界单位）
    const bool  bold = (L.weight >= 600);
    const bool  heavy = (L.weight >= 800);
    const bool  fx   = (L.textType >= 1);
    // 文本阴影：距离 + 角度（0 = 向右，90 = 向下，顺时针；屏幕 y 轴向下）+ 颜色
    const bool  shadowOn = L.textShadow;
    const float shDist = std::max(0.0f, std::min(64.0f, L.shadowDist)) * k;
    const float shRad  = std::fmod(std::fmod(L.shadowAng, 360.0f) + 360.0f, 360.0f) * kPi / 180.0f;
    const float shDx   = std::cos(shRad) * shDist;
    const float shDy   = std::sin(shRad) * shDist;
    const Color shCol  (hcol.r, hcol.g, hcol.b, hcol.a * alpha);

    // 整层字形一次成批（上限 2048 个 quad），最后一次 draw call：
    // 旋转/翻转靠顶点坐标变换实现（旧实现逐字调 drawText，字块轴对齐，转不动也镜像不了）
    static thread_local std::vector<Vertex> vs;
    static thread_local std::vector<uint32_t> ix;
    vs.clear(); ix.clear();
    static const size_t kMaxQuads = 2048;
    auto emitQuad = [&](float x0, float y0, float x1, float y1,
                        float u0, float v0, float u1, float v1, const Color& col) {
        if (vs.size() >= kMaxQuads * 4) return;
        const uint32_t b = (uint32_t)vs.size();
        vs.push_back({ mapP(x0, y0), Vec2(u0, v0), col });
        vs.push_back({ mapP(x1, y0), Vec2(u1, v0), col });
        vs.push_back({ mapP(x1, y1), Vec2(u1, v1), col });
        vs.push_back({ mapP(x0, y1), Vec2(u0, v1), col });
        ix.push_back(b + 0); ix.push_back(b + 1); ix.push_back(b + 2);
        ix.push_back(b + 0); ix.push_back(b + 2); ix.push_back(b + 3);
    };
    const float blockH = lhW * (float)lines.size();
    float topY = -sz.y * 0.5f;
    if (L.alignV == 1)      topY += (sz.y - blockH) * 0.5f;
    else if (L.alignV == 2) topY += (sz.y - blockH);
    const float ascentW = f->ascent() * uS;

    // 八个方向的偏移表（描边 / 特效暗影共用一份）
    static const float kOff[8][2] = {
        { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
        { 0.7f, 0.7f }, { -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f }
    };

    for (size_t li = 0; li < lines.size(); li++) {
        const std::string& ln = lines[li];
        // 行宽（含字间距）
        float lwW = 0.0f;
        int   cnt = 0;
        for (size_t i = 0; i < ln.size(); ) {
            const size_t end = wiUtf8End(ln, i);   // 注意：返回的是**下一个下标**，不是长度
            const size_t n = end - i;
            GlyphQuad q;
            if (f->getQuad(cpOf(ln, i, n), q)) lwW += q.advance * uS;
            cnt++; i = end;
        }
        lwW += gapW * (float)std::max(0, cnt - 1);

        float x0 = -sz.x * 0.5f;
        if (L.alignH == 1)      x0 += (sz.x - lwW) * 0.5f;
        else if (L.alignH == 2) x0 += sz.x - lwW;
        const float base = topY + (float)li * lhW + ascentW;

        float pen = x0;
        for (size_t ci = 0; ci < ln.size(); ) {
            const size_t end = wiUtf8End(ln, ci);
            const size_t n = end - ci;
            GlyphQuad q;
            if (!f->getQuad(cpOf(ln, ci, n), q)) { ci = end; continue; }
            const bool blank = (n == 1 && ln[ci] == ' ');
            ci = end;
            if (!blank) {
                auto g = [&](float dx, float dy, const Color& col) {
                    emitQuad(pen + q.x0 * uS + dx, base + q.y0 * uS + dy,
                             pen + q.x1 * uS + dx, base + q.y1 * uS + dy,
                             q.u0, q.v0, q.u1, q.v1, col);
                };
                if (shadowOn) {                 // 文本阴影：整字平移一层（在描边/正文之前铺）
                    g(shDx, shDy, shCol);
                }
                if (fx) {                       // 特效文本：先铺一层更散的暗影
                    const float r2 = std::max(srW, 2.0f);
                    const Color sc(stroke.r, stroke.g, stroke.b, stroke.a * 0.35f);
                    for (int k = 0; k < 8; k++) g(kOff[k][0] * r2, kOff[k][1] * r2, sc);
                }
                if (srW > 0.0f) {               // 描边：八方向先铺底色
                    for (int k = 0; k < 8; k++) g(kOff[k][0] * srW, kOff[k][1] * srW, stroke);
                }
                g(0.0f, 0.0f, fill);            // 正文
                if (bold) {                     // 粗体：往右下再压一遍
                    g(0.9f, 0.0f, fill);
                    g(0.45f, 0.45f, fill);
                }
                if (heavy) g(0.6f, 0.3f, fill);
            }
            pen += q.advance * uS + gapW;
        }
    }
    if (!vs.empty())
        dev->drawTriangles(vs.data(), (int)vs.size(), ix.data(), (int)ix.size(),
                           f->textureId(), true);
}

} // namespace modpage
} // namespace ui


