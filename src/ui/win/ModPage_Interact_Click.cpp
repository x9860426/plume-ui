// ModPage_Interact_Click.cpp
// 模组页点击：左侧条 / 卡片网格 / 编辑页工具钮 / 标签片 / 分隔缝。顺序即行为，不许调换。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "WinHandlers.h"                    // modcreate / pageops 的入口声明
#include "platform/iface/IFileDialog.hpp"   // 设置卡 16:9 预览图：系统选图
#include "FilePick.h"                       // 可视化文件选择（文件读取窗里挑，不弹系统框）

namespace ui {


// ============================================================
// 【模组】页（itemMode==3）：卡片网格 + 多选工具条 + 卡片菜单
// 单击卡 = 选中（多选模式下 = 勾选/取消）；「⋯」或右键 = 卡片菜单（pageops::openModCardMenu）
// ============================================================
static bool clickModMode(WindowInstance& win, const Vec2& m) {
    using namespace modpage;
    State& st = win.getState<State>();
    const Rect area = itemArea(win);

    // 1) 工具条：非多选只有「多选」；多选 = 全选 / 启用 / 停用 / 删除(N) / 完成
    const int nb = modBarCount(st);
    for (int i = 0; i < nb; i++) {
        if (!modBarBtnRect(area, st, i).contains(m)) continue;
        if (!st.modMulti) {
            st.modMulti = true;                            // 多选
            st.tip = u8"多选：勾选要处理的模组，点「完成」退出";
            return true;
        }
        if (i == 0) {                       // 全选
            st.modSel.clear();
            for (const ModRow& r : st.modRows) st.modSel.push_back(r.dir);
            return true;
        }
        if (i == 1 || i == 2) {             // 启用 / 停用（写 _enabled.txt，再重扫让卡片跟着变）
            const bool on = (i == 1);
            const int n = (int)st.modSel.size();
            for (const std::string& d : st.modSel) modSetEnabledDir(d, on);
            modsRescan(st);
            const std::string tip = (on ? u8"已启用 " : u8"已停用 ") + std::to_string(n) + u8" 个模组";
            st.tip = tip;
            return true;
        }
        if (i == 3) {                       // 删除(N)：两键确认，执行时移到 _trash
            if (!st.modSel.empty()) pageops::openModDelete(modSelDirs(st));
            return true;
        }
        modSelClear(st);                    // 完成
        return true;
    }

    // 2) 卡片：第 0 张 = 新建，其后才是模组
    int part = 0;
    const int idx = modCardHit(st, m, part);
    if (idx >= 0 && idx < (int)st.modCardDirs.size()) {
        if (idx == 0) {                     // 新建卡：开可视化表单窗
            if (!st.modMulti) { modcreate::open(); return true; }
            return true;                    // 多选态下新建卡不参与勾选
        }
        const std::string dir = st.modCardDirs[(size_t)idx];
        if (dir.empty()) return true;
        if (part == 2) { pageops::openModCardMenu(dir, m); return true; }
        if (part == 3) {                    // 启用 / 停用（当场生效）
            const bool on = !modEnabledOfDir(dir);
            modSetEnabledDir(dir, on);
            modsRescan(st);
            st.tip = std::string(on ? u8"已启用「" : u8"已停用「") + dir + u8"」";
            return true;
        }
        if (part == 4) {                    // 设为工作区
            if (!modSetWorkspace(st, dir)) st.tip = u8"这个模组目录已经不在了";
            return true;
        }
        if (st.modMulti) modSelToggle(st, dir);
        else             modSelOnly(st, dir);
        return true;
    }
    return true;   // 页面其余部分：吃掉（本轮没有别的可点）
}


// （hoverModMode 已移到 ModPage_Interact_Hover.cpp：悬停逻辑集中一处）


// 1) 左侧条内钮（关 / 收球 / 页面）；其余标签与模式已删除（Plume-UI 引擎）
static bool clickLeftBand(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    // 1) 左侧条内钮
    for (int i = 0; i < kBandCount; i++) {
        Rect r;
        bandBtnRect(win, i, r);
        if (!r.contains(m)) continue;
        // 编辑页是本窗内部的一页：这几枚钮的语义就是「离开编辑页」，先交回渲染权
        if (st.editOpen && (i == kBtnClose || i == kBtnPage))
            modPageEditClosed(win);
        if (i == kBtnClose) {               // 关闭
            // 关之前把页面库（当前页图层 + 列表）立即落盘，不等节流
            if (!st.wiLayerOwner.empty()) {
                st.wiPages[st.wiLayerOwner] = st.wiLayers;
                wiPagesSaveOne(st, st.wiLayerOwner);
            }
            wiPagesSaveIndex(st);
            saveStateToDisk(st);            // 关之前把当前布局/标签立即落盘（不等 1.2s 节流）
            g_layerStack.closeWindow(win.id);
            return true;
        }
        if (i == kBtnFree) {                // −：整页收成悬浮球（引擎自带），点球恢复
            win.ball.active = true;
            win.ball.custom = true;          // 球由本模块自画，不用引擎的 accent 圆球
            win.ball.dragging = false;
            // 球半径单源：FloatBallState::kBaseR × scale（跟 UI 缩放同比例）。
            // 2026-11-26 用户报「球不跟随窗口缩放」：此处原来写的是 ×uiScaleUser，
            // 与引擎口径（kBaseR×scale）不一致，且窗口/UI 缩放后球体不跟着变。
            win.ball.r = FloatBallState::kBaseR * g_uiCtx.scale;
            win.ball.x = win.x + win.w - win.ball.r - 8.0f * g_uiCtx.scale;
            win.ball.y = win.y + win.ball.r + 8.0f * g_uiCtx.scale;
            win.ball.hidden = false;
            win.ball.alpha = 1.0f;
            win.ball.idleTime = 0;
            win.ball.label = u8"开发引擎";
            win.syncBallRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);
            return true;
        }
        if (i == kBtnPage) {                // 【页面】：左选项列表 + 右侧卡片（唯一功能标签）
            if (!st.wiLayerOwner.empty()) {
                st.wiPages[st.wiLayerOwner] = st.wiLayers;
                wiPagesSaveOne(st, st.wiLayerOwner);   // 离开布局页 = 落盘
            }
            st.itemMode = 2;
            st.wiEditId.clear();            // 回到页面库卡片列表
            st.wiEditRoots.clear();
            st.drag = -1;
            st.hover = -1;
            st.chipHoverR = -1;
            st.chipHoverI = -1;
            st.wsDropOpen = false;
            return true;
        }
    }
    return false;
}

// 布局页（【编写】且已进入某块）：工具栏按钮 + 各类浮面板 + 沙盘手势，先手吃点击
// 最上层的两块：属性面板（「编辑」）与容器内编辑的顶部按钮条
static bool wiEditClickTop(WindowInstance& win, modpage::State& st, const Vec2& m,
                             const Rect& page) {
    using namespace modpage;
        if (st.elemProp.open) {
            elemp::clickDrop(win, page, st.elemProp, m);   // 内部：面板外 → 提交名称并关面板
            return true;                                   // 关闭后的最后一次提交由 wiEditApplyProp 写回
        }
        // 容器内编辑：顶部那排「我在哪一层 / 退出 / 编辑这个容器」最先吃点击
        if (!st.wiEditRoots.empty()) {
            if (st.hits.wiRootPropRect.size.x > 0.0f && st.hits.wiRootPropRect.contains(m)) {
                // 「编辑这个容器」= 不退出、当场把这一层容器选中：蓝框 + 八手柄 + 整套按钮条立刻出现
                //（复制 / 删除 / 编辑 / 多选 / 移动 / 旋转 / 进入）
                const int rid = wiEditRootId(st);
                for (int i = 0; i < (int)st.wiLayers.size(); i++)
                    if (st.wiLayers[(size_t)i].id == rid) {
                        st.wiGizSel = i;
                        st.wiGiz = 0;
                        st.layerDrop.sel = -1;     // 交给「行 ↔ 画板」同步去定位对应行
                        st.wiSelSyncId = -1;
                        break;
                    }
                st.tip = u8"已选中这个容器：可拖动/拉伸/改参数（还在它内部）";
                st.wiEditBtnHover = -1;
                return true;
            }
            if (st.hits.wiRootExitRect.size.x > 0.0f && st.hits.wiRootExitRect.contains(m)) {
                wiEditExitContainer(st);
                if (!st.wiEditRoots.empty()) st.tip = u8"已返回上一层容器 · 顶部按钮可继续退";
                else                         st.tip = u8"已回到整块沙盘";
                st.wiEditBtnHover = -1;
                return true;
            }
        }
    return false;
}

// 【文本】快捷面板：再按一次【文本】= 收起（面板自己吞掉其余点击）
static bool wiEditClickQuickText(WindowInstance& win, modpage::State& st, const Vec2& m,
                                  int hitBtn) {
    using namespace modpage;
        if (st.wiTextQuick) {
            if (hitBtn >= 0 && wiEditBtnDefs()[hitBtn].action == kWIEditActText) {
                st.wiTextQuick = false;
                return true;
            }
            if (modpage::wiTqClick(st, win, m)) return true;            }
    return false;
}

// 下拉面板**范围内**的点击：先归面板（面板头里的【取消】不许被下面的钮截走）
static bool wiEditClickDropInside(WindowInstance& win, modpage::State& st, const Vec2& m,
                                   const Rect& lbtn, int hitBtn, int layerBtnIdx) {
    using namespace modpage;
        if (st.assetDrop.open &&
            assetpick::panelCovers(wiEditPanelHost(win), st.assetDrop, m)) {
            assetpick::clickDrop(win, wiEditPanelHost(win), st.assetDrop, m);
            return true;
        }
        // 面板展开时，**落在面板范围内的点先交给面板**：否则面板头里的红色【取消】
        // 会先被压在它下面的【层级】钮截走，看着像「透过图层把面板关了、没取消」
        // （用户口径 2026-11-25）。唯一例外：不在移动模式时按【层级】= 收起面板
        if (st.layerDrop.open &&
            layerset::panelCovers(lbtn, wiEditPanelHost(win), st.layerDrop, m)) {
            if (hitBtn == layerBtnIdx && hitBtn >= 0 && !st.layerDrop.moveMode) {
                st.layerDrop.open = false;
                return true;
            }
            layerset::clickDrop(win, wiEditPanelHost(win), lbtn, st.layerDrop, m);
            return true;
        }
    return false;
}

// 工具栏按下一枚钮：每颗钮干什么，全仓只有这一处
static bool wiEditToolAction(WindowInstance& win, modpage::State& st, bool demoSim, int hitBtn) {
    using namespace modpage;
            const WIEditBtnDef& d = wiEditBtnDefs()[hitBtn];
            const bool en = wiEditBtnEnabled(st, d);
            st.wiEditBtnPress = hitBtn;                  // 按下反馈（抬一下才消失）
            st.wiEditPressT = kWIEditPressDur;
            if (!en) {                                   // 灰 = 不可用：只给一句说明，不执行
                if (demoSim && d.action != kWIEditActUndo && d.action != kWIEditActRedo)
                    st.tip = u8"这个比例只是模拟演示：切回 16:9 才能编辑（【演示】可看模拟窗口）";
                else
                    st.tip = (d.action == kWIEditActUndo) ? u8"撤销：没有可撤销的操作"
                                                          : u8"取消：没有可恢复的操作";
                return true;
            }
            if (d.action == kWIEditActBack) {           // 返回 = 先退容器层，退完才回卡片列表
                if (!st.wiEditRoots.empty()) {
                    wiEditExitContainer(st);            // 退一层：画幅回到上一层容器/整块画板
                    st.layerDrop.open = false;
                    st.elemProp.open = false;
                    st.wiEditBtnHover = -1;
                    return true;
                }
                st.wiEditRoots.clear();
                if (!st.wiLayerOwner.empty()) {
                    st.wiPages[st.wiLayerOwner] = st.wiLayers;   // 本页元素存回
                    wiPagesSaveOne(st, st.wiLayerOwner);         // 退出布局页 = 落盘
                }
                st.wiEditId.clear();
                st.wiEditBtnHover = -1;
                st.layerDrop.open = false;
            } else if (d.action == kWIEditActDemo) {    // 演示 = 悬浮窗预览本页（运行时同源绘制）
                if (st.wiLayers.empty()) {
                    st.tip = u8"演示：本页还没有元素";
                    return true;
                }
                st.layerDrop.open = false;
                st.elemProp.open = false;
                st.tip = d.tip;
                // 演示画布 = 「演示窗口比例」那一档（0 跟随当前窗口）；编辑画布不受影响
                const Vec2 dsz = wiDemoArtSize(win);
                openLayersWindow(st.wiLayers, (int)dsz.x, (int)dsz.y);
            } else if (d.action == kWIEditActUIFloat) {  // 设置 = 打开「UI悬浮窗」（居中模态）
                g_layerStack.pendingOpen(FindWindowConfigIndex("ui_float"));
            } else if (d.action == kWIEditActLayerSet) {  // 层级 = 右侧下拉面板（不是窗）
                st.layerDrop.open = !st.layerDrop.open;
                if (st.layerDrop.open && !st.layerDrop.inited) layerset::resetRows(st.layerDrop);
            } else if (d.action == kWIEditActUndo) {     // 撤销 = 文档级退一步（元素 + 层级树，编辑页不退出）
                if (wiDocUndo(st)) { st.tip = d.tip; }
            } else if (d.action == kWIEditActRedo) {     // 取消 = 恢复刚撤销的那一步
                if (wiDocRedo(st)) { st.tip = d.tip; }
            } else if (d.action == kWIEditActAssetImg || d.action == kWIEditActVector) {
                // 【元件】/【矢量图】→ 同一块素材下拉，但矢量图面板只出矢量选项（两个独立入口）
                // 这一下只「装弹」（重新待命），不生成也不收起；再按同一枚 = 继续加同类
                const bool vec = (d.action == kWIEditActVector);
                st.assetDrop.open = true;
                st.assetDrop.title = vec ? u8"矢量图" : u8"元件";
                st.assetDrop.vecOnly = vec;
                st.layerDrop.open = false;
                st.wiPendingKind = 0;
                // 调节中的那块如果还是空「元件」（没有图的占位），选图就填它；
                // 文本 / 交互 / 矢量图永远不填（各是各的类型），一律生成新块
                const bool fill = (!vec && st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size() &&
                                   st.wiLayers[(size_t)st.wiGizSel].kind == 0 &&
                                   st.wiLayers[(size_t)st.wiGizSel].path.empty() &&
                                   st.wiLayers[(size_t)st.wiGizSel].shape == 0);
                st.wiPendingSel = fill ? st.wiGizSel : -1;
            } else if (d.action == kWIEditActText) {
                // 【文本】不再直接落块：先弹快捷面板（字体 / 字号 / 颜色），按「创建」才生成
                st.assetDrop.open = false;
                st.layerDrop.open = false;
                st.wiIntOpen = false;
                st.wiTextQuick = true;
                st.wiWTPreviewOpen = false;
            } else if (d.action == kWIEditActInteract) {
                // 【交互】拉出交互模板面板（开关/滑动条/计数器/输入框/复选框/下拉/分段/标签）
                st.assetDrop.open = false;
                st.layerDrop.open = false;
                st.wiTextQuick = false;
                st.wiWinTplOpen = false;
                st.wiWTPreviewOpen = false;
                st.wiIntOpen = true;
            } else if (d.action == kWIEditActTpl) {
                // 【模板】拉出窗口模板面板（设置/关于/登录…整套层级）
                st.assetDrop.open = false;
                st.layerDrop.open = false;
                st.wiTextQuick = false;
                st.wiIntOpen = false;
                st.wiWTPreviewOpen = false;
                st.wiWinTplOpen = true;
            } else {                                   // 其余动作未定：只出一条提示
                st.tip = d.tip;
            }
            return true;
}

// 下拉面板**范围外**的点击 = 收起面板，并吃掉这一下（不落到沙盘上）
static bool wiEditClickDropOutside(WindowInstance& win, modpage::State& st, const Vec2& m,
                                    const Rect& lbtn) {
    using namespace modpage;
        if (st.assetDrop.open) {
            assetpick::clickDrop(win, wiEditPanelHost(win), st.assetDrop, m);
            return true;
        }
        if (st.layerDrop.open) {
            layerset::clickDrop(win, wiEditPanelHost(win), lbtn, st.layerDrop, m);
            return true;
        }
    return false;
}

// 画布本体：模拟档只许平移；编辑档先手柄、再落块、最后才是沙盘手势
static bool wiEditClickStage(WindowInstance& win, modpage::State& st, const Vec2& m,
                             const Rect& page, bool demoSim) {
    using namespace modpage;
        // 模拟演示档：到这里只剩「点空白平移沙盘」是允许的；元素一个都不许动。
        if (demoSim) {
            if (st.wiGizSel >= 0 || st.wiGiz != 0) { st.wiGizSel = -1; st.wiGiz = 0; }
            if (!page.contains(m)) return false;
            g_sandboxes.handlePress(win, m, true);
            return true;
        }
        if (wiTplClick(st, m)) return true;      // 交互模板面板：点卡片即落块
        if (wiWinTplClick(st, m)) return true;   // 窗口模板面板：点卡片开预览
        if (!page.contains(m)) return false;
        // 调节模式：手柄 / 移动·旋转小钮 / 元素本体 先命中；按中元素即进入调节模式
        if (wiEditGizmoPress(st, win, m)) return true;
        if (st.wiPlacePending) return true;         // 待定放置：点空白不退出、不丢整套
        st.wiGizSel = -1;                            // 点空白 = 退出调节模式
        st.wiGiz = 0;
        g_sandboxes.handlePress(win, m, true);   // 左键拖 = 平移，Ctrl+滚轮 = 缩放
        return true;
}

static bool clickWiBoard(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    const bool asWrite = (st.itemMode == 2);
    // ---- 布局页：工具栏（返回 + 各工具钮）→ 其余整页是沙盘，按下 = 平移 ----
    if (!asWrite || st.wiEditId.empty()) return false;
    const Rect page = wiEditPageRect(win);
    // 非 16:9 档 = 「模拟演示」：画布 = 模拟窗口，元素按绑定预测摆位。
    //   只放行【返回】【设置】【演示】，其余编辑输入（选中、拖动、拉伸、旋转、加块）
    //   一律不许动 —— 画布尺寸换了，任何反算都会把存档里的 dx/dy 写坏。
    const bool demoSim = (st.sbRatio != 1);
    if (wiEditClickTop(win, st, m, page)) return true;
    // 已选中块「先动」：本体 / 八手柄 / 按钮条压在面板下面也照样能拖、能拉、能按
    // （用户口径 2026-11-25：选中后拖动不能被上面的面板抢走）
    // 但**面板本身压在点上时不抢**：否则层级面板里点行（成为子级、撤销、看菜单）
    // 全被下面选中的元素截走 —— 这正是「层级/父子动了没反应」的根因
    const int hitBtn = wiEditBtnHitAny(page, m);   // 圆形命中按圆心距离判
    const int layerBtnIdx = wiEditBtnIndexByAction(kWIEditActLayerSet);
    const Rect lbtn = (layerBtnIdx >= 0) ? wiEditBtnRect(page, layerBtnIdx)
                                        : Rect(Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f));
    const Rect host = wiEditPanelHost(win);
    // 【文本】快捷面板：画在最上层，先吃掉它的点（再按一次【文本】= 收起）
    if (wiEditClickQuickText(win, st, m, hitBtn)) return true;
    const bool overAsset = st.assetDrop.open && assetpick::panelCovers(host, st.assetDrop, m);
    const bool overLayer = st.layerDrop.open && layerset::panelCovers(lbtn, host, st.layerDrop, m);
    // 模板预览面板：画在最上层，先吃掉它的点（定尺寸/创建/关闭）
    if (st.wiWTPreviewOpen && wiWTPreviewClick(st, m)) return true;
    // 集体编辑面板（多选 ≥2 点【编辑】打开）：画在最上层，先吃掉它的点
    if (st.wiGroupEditOpen && modpage::wiGroupPanelClick(st, win, page, m)) return true;
    // 工具栏（返回 / 撤销 / 取消 / 层级 …）压过选中的块：块或它的按钮条正压在工具钮上时，
    // 点的必须是工具钮（用户口径 2026-12-05：重叠在「层级 / 撤回」上按了没反应）
    // 多项（多选）模式下不再走「已选中块优先」：那会无视 z 序先命中主选中（下层）块，
    // 点重叠的上层元素却把下层已选中项摘掉。多项时直接交给下面 z 序命中循环处理。
    if (!overAsset && !overLayer && hitBtn < 0 && !st.wiMulti &&
        wiEditSelectedPress(st, win, m)) return true;
    // 素材选择下拉：落在它范围内的点先归它（它画在最上层）。
    // 面板会压住右侧那几枚钮，所以「再按一次生成」不靠按钮 —— 落块后一直保持待命，
    // 面板开着时再点一张缩略图就直接再落一块
    if (wiEditClickDropInside(win, st, m, lbtn, hitBtn, layerBtnIdx)) return true;
    // 面板外 / 面板没开：工具栏按钮（含左中的撤销、取消）
    if (hitBtn >= 0) {
        wiEditToolAction(win, st, demoSim, hitBtn);
        return true;
    }
    // 面板开着但点在面板外 = 收起（并吃掉这一下，不落到沙盘上）
    if (wiEditClickDropOutside(win, st, m, lbtn)) return true;
    return wiEditClickStage(win, st, m, page, demoSim);
}


// 道具页/编写道具页的左栏：工作区下拉 → 页签 → 模组设置页 → 页面工具条
static bool clickItemLeft(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    const bool asWrite = (st.itemMode == 2);
    const Rect area = itemArea(win);
    // 工作区下拉：展开时列表优先命中（列表画在最上层，命中也要先判它）
    if (st.wsDropOpen) {
        const int n = asWrite ? 1 : 1 + (int)st.wsMods.size();
        if (itemWSListRect(area, n).contains(m)) {
            for (int i = 0; i < n; i++) {
                if (!itemWSItemRect(area, i).contains(m)) continue;
                if (st.baseWS != i) {
                    st.baseWS = i;
                    st.baseGroup = 0;          // 换工作区一律回到「模组新建」组
                    st.baseModPage = false;    // 回内容类目：内核框架没有「模组」页签
                    if (i > 0 && st.baseTab > 2) st.baseTab = 0;   // 开发引擎只有 3 个内容类目
                    st.modCacheWs = -1;        // 模组 id 缓存失效，下一帧重扫
                    baseSelClear(st);          // 换工作区 = 多选集合作废
                    if (i == 0)
                        st.tip = u8"已切到「内核框架」· 改动对所有世界生效，慎改";
                    else
                        st.tip = std::string(u8"已切到「开发引擎：")
                               + st.wsMods[(size_t)(i - 1)] + u8"」";
                }
                st.wsDropOpen = false;
                st.hoverWS = -1;
                return true;
            }
        }
        st.wsDropOpen = false;      // 点列表之外 = 收起（这一下吃掉，不穿透）
        st.hoverWS = -1;
        return true;
    }
    // 下拉按钮：展开时刷新模组名列表（磁盘上新增/删除模组立刻反映）——【页面】页没有工作区，跳过
    if (itemWSDropRect(area).contains(m)) {
        st.wsMods = wsModNames();
        st.wsDropOpen = true;
        return true;
    }
    const int nTab = asWrite ? wiTabCount() : baseTabCount(st);
    for (int i = 0; i < nTab; i++) {
        if (!itemTabRect(area, i).contains(m)) continue;
        // 点标签 = 只切换右侧列表显示哪一类（不直接开编辑页）；
        // 进单独布局由「点卡片」或「点 + 新建」触发。
        if (asWrite) st.wiSel = i;
        else {
            const int tabAt = baseTabAt(st, i);     // -1 = 开发引擎的「模组」设置页
            st.baseModPage = (tabAt < 0);
            if (tabAt >= 0 && st.baseTab != tabAt) {
                st.baseTab = tabAt; st.modCacheTab = -1;   // 换类目 → 模组 id 重扫
            }
            baseSelClear(st);            // 换类目 = 多选集合作废（id 是上一类的）
        }
        st.hits.itemNewRect = Rect{};
        st.hits.itemCardRects.clear();
        st.itemCardIds.clear();
        st.itemCardTypes.clear();
        wiPageSelClear(st);              // 换分类：清空选择并退出多选模式
        return true;
    }
    // 模组设置页（开发引擎第 0 枚页签）：本页只有三枚按钮 + 工作区下拉，其余点击一律吃掉
    if (!asWrite && st.baseWS > 0 && st.baseModPage) {
        const Rect cont = itemContRect(area);
        const Rect en = modEnableBtnRect(cont);
        if (en.size.x > 1.0f && en.contains(m)) {
            const bool on = !modEnabled(st);
            modSetEnabled(st, on);
            st.tip = (on ? u8"已启用：" : u8"已停用：") + modMeta(st).name;
            return true;
        }
        for (int i = 0; i < 2; i++) {
            const Rect b = modEditBtnRect(cont, i);
            if (b.size.x > 1.0f && b.contains(m)) {
                pageops::openModEdit(i);
                return true;
            }
        }
        // 16:9 预览图：可视化选择（文件读取窗里挑），选完复制进模组目录
        const Rect cv = modCoverRect(cont);
        if (cv.size.x > 1.0f && cv.contains(m)) {
            filepick::begin(".png", [](const std::string& rel) {
                WindowInstance* w = g_layerStack.findWindowByConfig("mod_page");
                if (!w) return;                       // 源窗已关 = 放弃这次选择
                modpage::State& s = w->getState<modpage::State>();
                const std::string cur = (s.baseWS > 0 && s.baseWS <= (int)s.wsMods.size())
                    ? s.wsMods[(size_t)(s.baseWS - 1)] : std::string();
                std::string err;
                if (modCoverSet(cur, rel, err)) {
                    s.modMetaWs = -1;              // 让设置卡与卡片读到新 cover
                    s.tip = u8"预览图已换（只写 cover 字段，不动别的）";
                } else {
                    s.tip = u8"换图失败：" + err;
                }
            });
            return true;
        }
        if (cont.contains(m)) return true;      // 模组页没有网格：右栏吃掉点击
    }
    // 模组页分组条：模组新建 / 内核修改（只在内容类目出现，几何与渲染同源）
    if (!asWrite && st.baseWS > 0 && !st.baseModPage) {
        for (int i = 0; i < 2; i++) {
            if (!itemGroupBtnRect(area, i).contains(m)) continue;
            if (st.baseGroup != i) {
                st.baseGroup = i;
                st.tip = (i == 0)
                             ? u8"模组新建：只列这个模组自己的条目（内核里没有的）"
                             : u8"内核修改：内核全部条目 · 已覆盖的带角标，改动下一步生成覆盖副本";
                st.hits.itemNewRect = Rect{};     // 换组 = 卡片表整份重排，旧矩形作废
                st.hits.itemCardRects.clear();
            }
            return true;
        }
    }
    // 【页面】页工具条（左栏左下角）：多选 / 删除选中(N) / 完成。
    // 几何与渲染同源（wiPageBarBox），不读渲染回写的矩形。
    if (asWrite && st.wiSel == 1) {
        const int nSel = wiPageSelCount(st);
        const WIPageBar bar = wiPageBarBox(itemSideRect(area), nSel, st.wiPageMulti);
        if (bar.hasMulti && bar.multi.contains(m)) {
            st.wiPageMulti = true;
            st.tip = u8"多选：勾选要删除的页面，点「完成」退出";
            return true;
        }
        if (bar.hasDel && bar.del.contains(m)) {
            // 删除不是立刻删：统一交给确认窗（那里要连点两次）
            pageops::openDelete(wiPageSelIds(st));
            return true;
        }
        if (bar.hasDone && bar.done.contains(m)) {
            wiPageSelClear(st);
            return true;
        }
    }
    return false;
}

// 道具页/编写道具页的右栏：工具条 → 【+ 新建】 → 内容卡片
static bool clickItemGrid(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    const bool asWrite = (st.itemMode == 2);
    const Rect area = itemArea(win);
    // 【道具】/【3D方块】工具条：多选 / 删除选中(N) / 完成（几何与渲染同源）
    if (!asWrite && baseBarVisible(st)) {
        const WIPageBar bar = itemBaseBarBox(area, st);
        if (bar.hasMulti && bar.multi.contains(m)) {
            st.baseMulti = true;
            st.tip = u8"多选：勾选要删除的条目，点「完成」退出";
            return true;
        }
        if (bar.hasDel && bar.del.contains(m)) {
            int n = 0;
            if (st.baseWS > 0) {
                // 开发引擎 · 模组新建组：只删本模组目录里的 lua，内核文件一个都不碰
                for (const std::string& id : baseSelIds(st)) {
                    const std::string f = modItemRel(st, id);
                    if (f.empty()) continue;
                    if (plat::createFileSystem()->removePath(assetPath(f.c_str()))) n++;
                }
                st.modCacheWs = -1;          // 目录变了，下一帧重扫
                st.modCntWs = -1;            // 信息面板条数同步失效
                baseSelClear(st);
                char tipBuf[64];
                std::snprintf(tipBuf, sizeof tipBuf, u8"已删除 %d 个模组条目", n);
                st.tip = tipBuf;
                return true;
            }
            // 按当前标签页走注册表的删除（lua 与图标一起删，没有「内置」例外）
            for (const std::string& id : baseSelIds(st)) {
                bool ok = false;
                if (st.baseTab == 0)      ok = content::removeBlock(id);
                else if (st.baseTab == 1) ok = content::removeItem(id);
                else if (st.baseTab == 2) ok = content::removeBlock3D(id);
                if (ok) n++;
            }
            content::invalidate();
            baseSelClear(st);
            st.modCacheWs = -1;              // 内容变了，模组 id 缓存也跟着失效
            st.modCntWs = -1;                // 内核 id 没了，覆盖/自有归类也要重算
            char tipBuf[64];
            std::snprintf(tipBuf, sizeof tipBuf, u8"已删除 %d 个条目", n);
            st.tip = tipBuf;
            return true;
        }
        if (bar.hasDone && bar.done.contains(m)) {
            baseSelClear(st);
            return true;
        }
    }
    // 【+ 新建】：按下打开详细编辑页（= 底层修改页里新建的行为，卡片索引 -1）
    if (st.hits.itemNewRect.size.x > 1.0f && st.hits.itemNewRect.contains(m)) {
        if (asWrite) {                   // 页面页：新建一个页面条目（悬浮窗分类）
            if (st.wiSel != 1) {
                st.tip = std::string(u8"新建") + wiTabLabel(st.wiSel) + u8"：功能待接入";
                return true;
            }
            const std::string id = wiPagesNewId(st);           // float_i_<32 位二进制>，全局唯一
            const std::string name = std::string(u8"悬浮窗 ")
                                   + std::to_string((int)wiPageIdSerial(id));
            st.wiPageList.push_back({ id, name, std::string() });
            st.wiPages[id] = {};
            wiPagesSaveIndex(st);        // 页面列表落盘
            wiPagesSaveOne(st, id);      // 空页也写个 .mod，下次读得回
            wiEditOpenPage(st, id);
            st.wiEditId = id;
            st.tip = std::string(u8"已新建「") + name + u8"」 · ID " + id;
            return true;
        }
        if (st.baseTab >= 3) {           // 特色方块 / 生物：61 里就是待实现，这里只给提示
            st.tip = u8"（内容待实现）";
            return true;
        }
        // 模组页：方块 / 道具 / 3D 方块都走同一条写入通道（落到 userdata/mods/<模组>），
        // 读写作用域由编辑页的 devBaseModRel 统一决定，这里不再分标签拦截。
        modEditSetType(st.baseTab);
        modEditSetWorkspace(st.baseWS);
        modEditSetCard(st.baseTab, std::string());   // 空 id = 新建；kind 直接用标签号 0/1/2
        st.editOpen = true;              // 编辑页就在本窗内，打开 = 本窗切到那一页
        return true;
    }
    // 内容卡片：点一条 → 打开同一个详细编辑页，带上这一条的 id（数据/贴图都从注册表来）
    for (size_t k = 0; k < st.hits.itemCardRects.size(); k++) {
        if (!st.hits.itemCardRects[k].contains(m)) continue;
        if (asWrite) {
            const std::string cid = (k < st.itemCardIds.size()) ? st.itemCardIds[k]
                                                                : std::string();
            if (st.wiSel == 1) {
                // 卡片内部三块（勾选框 / 更多钮 / 卡体）共用 wiPageCardBox 的几何
                const WIPageCardBox box = wiPageCardBox(st.hits.itemCardRects[k]);
                if (st.wiPageMulti && box.chk.contains(m)) {   // 勾选框只在多选模式出现
                    wiPageSelToggle(st, cid);
                    return true;
                }
                if (box.more.contains(m)) {         // 更多 = 页面菜单（右键同效）
                    pageops::openMenu(cid, m);
                    return true;
                }
                if (st.wiPageMulti) {               // 多选模式：点卡体也是勾选，避免误进布局
                    wiPageSelToggle(st, cid);
                    return true;
                }
            }
            // 点卡片 = 进它的布局页（页面 UI 由用户自己申请绘制）。
            // 这里只记「进哪一条」，不往状态里塞任何页面控件状态。
            wiPageSelClear(st);                     // 进布局页 = 退出多选模式
            wiEditOpenPage(st, cid);                // 切页：本页元素表换成本页的（新建页必空）
            st.wiEditId = cid;
            return true;
        }
        // 内核框架：点卡片右上角「⋯」= 开内容菜单（复制一份 / 复制 ID / 删除），不进编辑页
        if (st.baseWS <= 0 && !st.baseMulti &&
            itemCardMoreRect(st.hits.itemCardRects[k]).contains(m)) {
            pageops::openItemMenu(st.itemCardTypes[k], st.itemCardIds[k], m);
            return true;
        }
        // 多选模式：点卡体（含勾选框）= 勾选切换，不进编辑页
        if (st.baseMulti) {
            baseSelToggle(st, st.itemCardIds[k]);
            return true;
        }
        // 模组页：条目点开 = 进同一个编辑页，id 带着走；方块/道具/3D 一律按模组包作用域读写，
        // 点内核条目也是「包内生成覆盖副本」，不会碰内核实文件。
        modEditSetType(st.baseTab);
        modEditSetWorkspace(st.baseWS);
        modEditSetCard(st.itemCardTypes[k], st.itemCardIds[k]);
        st.editOpen = true;              // 同一个编辑页，只是带上这一条的 id
        return true;
    }
    return false;
}

// 2) 条目块右侧的 X（从该列移除这一条）
static bool clickChipRemove(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    // 2) 条目块右侧的 X → 从该列移除这一条（删的是活动标签时把活动指针一起修正）
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        if (!chipsViewport(win, st, i).contains(m)) continue;   // 滚出视口的块不参与命中
        const float off = chipsOffset(win, i);
        for (int k = 0; k < (int)st.items[i].size(); k++) {
            Rect cr, xr;
            if (!chipRect(win, st, i, k, cr, xr, off)) continue;
            if (!xr.contains(m)) continue;
            // 文件内容标签且内容改过 → 先问「保存 / 不保存 / 取消」，标签先留着
            if (st.items[i][k].id == 3 && fileDocDirty(st.items[i][k].docPath)) {
                st.docClose = State::PendingDocClose{ i, st.items[i][k].docPath, -1 };  // -1 = 等确认窗结果
                fileConfirmAskUnsaved(st.docClose.path);
                const int ci = FindWindowConfigIndex("file_confirm");
                if (ci >= 0) g_layerStack.pendingOpen(ci);
                st.chipHoverR = -1;
                st.chipHoverI = -1;
                st.chipHoverOnX = false;
                return true;
            }
            const std::string lbl = chipLabel(st.items[i][k]);
            const std::string tip = u8"已移除「" + lbl + u8"」";
            removeItemAt(st, i, k);
            st.tip = tip;
            return true;
        }
    }
    return false;
}

// 3) 每列横栏的【+】（打开「新建」浮窗）
static bool clickChipAdd(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    // 3) 每列横栏的【+】→ 打开「新建」浮窗
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        if (!addRect(win, st, i).contains(m)) continue;
        modPageSetAddTarget(i);              // 记住「是哪一列」，浮窗选中后加回这列
        const int idx = FindWindowConfigIndex("mod_new");
        if (idx >= 0) g_layerStack.pendingOpen(idx);
        return true;
    }

    // 3.5) 条目块本体：切「这一列显示哪枚标签」
    //   · 多个带页面标签 → 点谁显示谁（不关闭，各自 page/hover 原样保留）
    //   · 只有一枚带页面标签 → 没有可切换对象，点它 = 开/关（用户口径：触发关闭）
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        if (!chipsViewport(win, st, i).contains(m)) continue;   // 滚出视口的块不参与命中
        const float off = chipsOffset(win, i);
        for (int k = 0; k < (int)st.items[i].size(); k++) {
            Rect cr, xr;
            if (!chipRect(win, st, i, k, cr, xr, off)) continue;
            if (!cr.contains(m)) continue;
            // 记下「可能被拖走的那一枚」：移动超过阈值才算拖拽，否则本次仍是普通点击
            st.chipPressR = i;
            st.chipPressI = k;
            st.chipPressAt = m;
            st.chipDragging = false;
            st.chipDropR = -1;
            st.chipDropI = -1;
            if (!itemHasPage(st.items[i][k].id)) return true;   // 暂无页面的标签只吃掉点击
            // 点「正在显示」的那枚 = 关掉该页面（多标签列也是）；点别的 = 切过去
            if (st.activeItem[i] == k && st.items[i][k].open) {
                st.items[i][k].open = false;
            } else if (pageItemCount(st, i) <= 1) {
                st.activeItem[i] = k;
                st.items[i][k].open = !st.items[i][k].open;
            } else {
                st.activeItem[i] = k;
                st.items[i][k].open = true;                     // 切过来就显示，别的标签状态不动
            }
            return true;
        }
    }
    return false;
}

// 3.6) 该列正在显示的标签页面（设置=滑条+导航，文件=树）
static bool clickChipPage(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    // 3.6) 该列正在显示的标签页面：按标签类型分派（设置=滑条+导航，文件=树）
    for (int i = 0; i < kRegionCount; i++) {
        syncActive(st, i);
        const int ai = shownItem(st, i);
        if (ai < 0) continue;
        Rect box;
        if (!regionBoxRect(win, st, i, box)) continue;
        if (!box.contains(m)) continue;
        const float inS = 6.0f * g_uiCtx.scale;
        const float headH = (kRegionHeadH - 6.0f) * g_uiCtx.scale;
        const Rect inner(Vec2(box.pos.x + inS, box.pos.y + headH),
                         Vec2(std::max(0.0f, box.size.x - 2.0f * inS),
                              std::max(0.0f, box.size.y - headH - inS)));
        ModItem& it = st.items[i][ai];
        if (it.id == 0) {
            if (g_sliders.handlePress(win, m)) return true;    // 滑条按下即跳值并接住拖动
            clickDevSettingPanel(inner, m, it.page);
        } else if (it.id == 2) {
            // 点文件行 → 在该列新建「文件内容」标签（已开过同一文件则直接切过去）
            std::string outPath;
            clickModFilePanel(win, inner, m, it, ai, &outPath);
            if (!outPath.empty()) {
                // 选择模式（可视化文件选择）：扩展名对上就回传，不再开内容标签
                if (!filepick::accept(outPath)) openDocTab(st, i, outPath);
            }
        } else if (it.id == 3) {
            clickFileDocPanel(win, inner, m, it, ai);
        }
        return true;
    }
    return false;
}

// 4) 竖分割线拖动（拖到最小 = 隐藏 + 提示）
static bool clickSplitSeam(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    // 4) 竖分割线（只认可见边界）
    for (int i = 0; i < kRegionCount - 1; i++) {
        if (!st.vis[i]) continue;
        int nxt = -1;
        for (int j = i + 1; j < kRegionCount; j++) if (st.vis[j]) { nxt = j; break; }
        if (nxt < 0) continue;

        const float x = regionRight(win, st, i);
        if (m.x >= x - kHitPad * g_uiCtx.scale &&
            m.x <= x + kHitPad * g_uiCtx.scale) {
            st.drag = i;
            st.hover = i;
            return true;
        }
    }
    return false;
}

// 4.5) 点在屏幕外（不属于任何一列）→ 关掉各列正在显示的标签页面
static bool clickBlankClose(WindowInstance& win, modpage::State& st, const Vec2& m) {
    using namespace modpage;
    // 4.5) 点在「屏幕外」（不属于任何一列的区域，含列间缝隙/边缘）→
    //      关掉各列正在显示的标签页面（用户口径：点屏幕外即关，不用去点标签）。
    bool inAnyRegion = false;
    for (int i = 0; i < kRegionCount; i++) {
        Rect box;
        if (regionBoxRect(win, st, i, box) && box.contains(m)) { inAnyRegion = true; break; }
    }
    if (!inAnyRegion) {
        bool closed = false;
        for (int i = 0; i < kRegionCount; i++) {
            const int ai = st.activeItem[i];
            if (ai < 0 || ai >= (int)st.items[i].size()) continue;
            if (st.items[i][ai].open) { st.items[i][ai].open = false; closed = true; }
        }
        if (closed) {
            st.tip = u8"已关闭页面（点屏幕外）";
            return true;
        }
    }
    return false;
}

// ============================================================
// 本页点击总入口：顺序即行为（前一步命中就吃掉，不许调换）
// ============================================================
bool clickModPage(WindowInstance& win, const Vec2& m) {
    using namespace modpage;
    State& st = win.getState<State>();

    // 编辑页开着时：条以外的点击全交给编辑页（它画整页、也吃整页的输入）；
    // 条上的点击继续走下面的本页逻辑（关 / 收球 / 编写 / 道具 / 页面）。
    if (st.editOpen && m.x >= bandWidth()) return clickModEdit(win, m);

    // 0) 先落「未保存确认窗」交回来的决定（保存/不保存/取消），再处理本次点击
    resolveDocClose(st);
    resolveFileOp(st, win);    // 右键菜单的选择
    resolveFileDelete(st);     // 删除确认的结果

    if (clickLeftBand(win, st, m)) return true;

    // 【模组】页：卡片网格 / 工具条 / 卡片菜单
    if (st.itemMode == 3) return clickModMode(win, m);

    // 【道具】/【编写道具】：同一套布局与命中；差异只在于「点卡片/点 + 新建」之后去哪儿
    // （道具 → 详细编辑页；编写道具 → 本轮还没接功能，只给提示）
    if (st.itemMode == 1 || st.itemMode == 2) {
        if (clickWiBoard(win, st, m))  return true;    // 布局页：工具栏 + 浮面板 + 沙盘手势
        if (clickItemLeft(win, st, m)) return true;    // 左栏：工作区下拉 / 页签 / 工具条
        if (clickItemGrid(win, st, m)) return true;    // 右栏：工具条 / + 新建 / 内容卡片
        // 右栏（内容外框）吃掉点击，避免穿透到下面的窗；其余情况本页不认
        return itemContRect(itemArea(win)).contains(m);
    }

    if (clickChipRemove(win, st, m)) return true;
    if (clickChipAdd(win, st, m))    return true;
    if (clickChipPage(win, st, m))   return true;
    if (clickSplitSeam(win, st, m))  return true;
    if (clickBlankClose(win, st, m)) return true;
    return false;
}

} // namespace ui



