// 页面库卡片管理（【页面】页 ·「悬浮窗」分类）· 三个注册窗的处理器
//
//   page_rename  改名浮窗：输入框 + 取消/确定；Enter 提交，Esc 放弃本次输入（TextInputSystem 管）
//   page_delete  删除确认：删除按钮**连点两次**才执行（第一次点只武装，文案变「再点一次，确认删除」；
//                鼠标移开按钮即复位，防误触）
//   page_menu    卡片右键菜单：ID（只读）/ 打开布局 / 重命名 / 复制一份 / 复制 ID / 多选 / 删除
//                （画法与命中走通用 ctxmenu；7 行 × 26 = 182 高）
//
// 分工：本文件只负责「问用户」；改名与删除的落地都在 modpage（ModPage_Pages.cpp 单份实现），
// 不在这里碰 wiPages / wiPageList / .mod 文件。
#include "WinHandlers.h"
#include "WinHandlers_ModPage.h"
#include "UiDialog.h"
#include "CtxMenu.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include "UiContext.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {
namespace pageops {

namespace {

// 当前目标（打开入口时写；窗口处理器只读）
std::string              g_renameId;
// 模组清单编辑（复用同一枚改名窗）：-1 = 页面改名；0 = 模组名称；1 = 模组简介
int                      g_renameField = -1;
std::string              g_renameMod;      // 目标模组目录名（field>=0 时有效）
bool                     g_renameAny = false;   // true = 目标来自【模组】页（任意目录，不认 baseWS）
std::vector<std::string> g_deleteIds;
std::vector<std::string> g_deleteModDirs;  // 非空 = 删模组（移到 _trash），空 = 删页面

// ---- 改名窗状态（窗口私有，堆稳定）----
struct RenameState {
    std::string id;            // 这份状态当前对应的目标（页面 id 或模组目录名；换目标时重新初始化）
    int         field = -1;    // -1 页面 / 0 模组名称 / 1 模组简介
    EditText    edit;          // 输入框（TextInputSystem 唯一写入点）
    std::string err;           // 校验错误提示（画在输入框下方，不关窗）
    bool        inited = false;
    bool        pending = false;   // Enter 提交标志（onCommit 只置位，实际提交在 update 里做）
    bool        hovCancel = false;
    bool        hovOk = false;
};

// ---- 删除确认窗状态 ----
struct DeleteState {
    std::vector<std::string> ids;   // 这份状态对应的目标集合（换目标时重新初始化）
    bool armed = false;             // 已点过一次「删除」：第二次点才真删
    bool inited = false;
    bool hovCancel = false;
    bool hovDel = false;
};

// 模组页状态（页面库住在这里）；页不在 → 这几个窗都不该继续开
modpage::State* mpState() {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return nullptr;
    return &mp->getState<modpage::State>();
}

void closePageWindows(const char* configId) {
    for (WindowInstance* w : g_layerStack.allWindows()) {
        const WindowConfig* wc = FindWindowConfigByIndex(w->configIndex);
        if (wc && wc->id && std::string(wc->id) == configId) g_layerStack.closeWindow(w->id);
    }
}

// 输入框矩形（渲染与命中共用）
Rect renameInputRect(const uidlg::Layout& L) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(L.body.pos.x, L.body.pos.y + 20.0f * s),
                Vec2(L.body.size.x, 34.0f * s));
}

// 真正提交改名（按钮 / Enter / 失焦都走这一条）
void submitRename(WindowInstance& win, RenameState& st) {
    st.pending = false;
    modpage::State* mp = mpState();
    if (!mp) { g_layerStack.closeWindow(win.id); return; }

    std::string err;
    // 模组名称 / 简介：写 mod.lua 的对应行（其余行原样保留），不碰页面库
    if (st.field >= 0) {
        const char* key = st.field == 0 ? "name" : "desc";
        const bool ok = g_renameAny ? modpage::modMetaSetDir(st.id, key, st.edit.buf, err)
                                    : modpage::modMetaSet(*mp, key, st.edit.buf, err);
        if (ok) {
            modpage::modsRescan(*mp);           // 列表里的名字立刻跟着变（不重扫就还是旧值）
            mp->tip = st.field == 0 ? u8"模组名称已保存" : u8"模组简介已保存";
            st.edit.onCommit = nullptr;
            g_winMgr.textInput().releaseFocus(st.edit);
            g_layerStack.closeWindow(win.id);
            return;
        }
        st.err = err;
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.edit);
        return;
    }
    if (modpage::wiPagesRename(*mp, st.id, st.edit.buf, err)) {
        mp->tip = u8"已重命名";
        st.edit.onCommit = nullptr;                       // 先摘回调，再释放焦点（避免回调重入）
        g_winMgr.textInput().releaseFocus(st.edit);
        g_layerStack.closeWindow(win.id);
        return;
    }
    st.err = err;
    // 名字不合规：窗不关、文案留着，焦点塞回输入框让用户直接改
    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.edit);
}

// 真正执行删除（删除窗第二次点击才走到这里）
void doDelete(WindowInstance& win) {
    modpage::State* mp = mpState();
    if (mp && !g_deleteModDirs.empty()) {
        // 删模组 = 移到 userdata/mods/_trash（用户口径 2026-12-09：先回收，不真删）
        const int n = modpage::modMoveManyToTrash(g_deleteModDirs);
        modpage::modsRescan(*mp);       // 列表、工作区下拉、baseWS 一起重新对齐
        char tip[96];
        std::snprintf(tip, sizeof(tip), u8"已删除 %d 个模组（在 mods/_trash 里）", n);
        mp->tip = tip;
        g_deleteModDirs.clear();
        g_layerStack.closeWindow(win.id);
        return;
    }
    if (mp) {
        const int n = modpage::wiPagesDeleteByIds(*mp, g_deleteIds);
        if (n > 0) {
            char tip[96];
            std::snprintf(tip, sizeof(tip), u8"已删除 %d 个页面", n);
            mp->tip = tip;
        }
    }
    g_deleteIds.clear();
    g_layerStack.closeWindow(win.id);
}

// 菜单项落地（菜单本身不认识业务）
//   op：0 打开布局 / 1 重命名 / 2 复制 ID / 3 多选 / 4 删除 / 5 复制一份
void onMenuPick(const std::string& pageId, int op) {
    modpage::State* mp = mpState();
    if (!mp) return;
    switch (op) {
    case 0:   // 打开布局
        modpage::wiEditOpenPage(*mp, pageId);
        mp->wiEditId = pageId;
        break;
    case 1:   // 重命名
        openRename(pageId);
        break;
    case 2: { // 复制 ID：Lua 侧要靠这个 id 找布局，直接进系统剪贴板
        plat::IFileSystem* fs = plat::createFileSystem();
        const bool ok = fs && fs->setClipboardText(pageId);
        mp->tip = ok ? (std::string(u8"已复制 ID：") + pageId)
                     : (std::string(u8"复制失败：") + pageId);
        break;
    }
    case 3: { // 多选：进模式并把这一张先勾上
        mp->wiPageMulti = true;
        if (!modpage::wiPageSelHas(*mp, pageId)) modpage::wiPageSelToggle(*mp, pageId);
        mp->tip = u8"多选：勾选要删除的页面，点「完成」退出";
        break;
    }
    case 4:   // 删除（先问两遍）
        openDelete(std::vector<std::string>{ pageId });
        break;
    case 5: { // 复制一份：整页复制成新页
        const std::string nid = modpage::wiPagesDuplicate(*mp, pageId);
        mp->tip = nid.empty() ? (std::string(u8"复制失败：") + pageId)
                              : (std::string(u8"已复制一份：") + nid);
        break;
    }
    default: break;
    }
}

}   // namespace

// ============================================================
// 打开入口（模组页只调这三条）
// ============================================================
void openRename(const std::string& pageId) {
    if (pageId.empty()) return;
    const int ci = FindWindowConfigIndex("page_rename");
    if (ci < 0) return;
    g_renameId = pageId;
    g_renameField = -1;
    // 目标换了：同刻只留一枚改名窗（旧窗带着旧目标，状态不能复用）
    closePageWindows("page_rename");
    g_layerStack.pendingOpen(ci);
}

// 模组名称 / 简介（信息面板的「改名」「简介」钮）：目标 = 当前工作区的模组。
// 复用 page_rename 窗，不另开一套输入框（用户口径：系统派发，不野写）。
void openModEdit(int field) {
    modpage::State* mp = mpState();
    if (!mp || mp->baseWS <= 0) return;
    const int k = mp->baseWS - 1;
    if (k < 0 || k >= (int)mp->wsMods.size()) return;
    const int ci = FindWindowConfigIndex("page_rename");
    if (ci < 0) return;
    g_renameField = (field == 1) ? 1 : 0;
    g_renameMod = mp->wsMods[(size_t)k];
    g_renameAny = false;              // 目标 = 当前工作区（提交时会校验它还是当前那个）
    closePageWindows("page_rename");
    g_layerStack.pendingOpen(ci);
}

// 【模组】页：对任意一个模组目录做改名 / 改简介（同一扇 page_rename 窗，
// 只是提交时写的是 st.id 指向的目录，没有「必须仍是当前工作区」这条限制）。
void openModEditDir(const std::string& dir, int field) {
    if (dir.empty()) return;
    const int ci = FindWindowConfigIndex("page_rename");
    if (ci < 0) return;
    g_renameField = (field == 1) ? 1 : 0;
    g_renameMod = dir;
    g_renameAny = true;
    closePageWindows("page_rename");
    g_layerStack.pendingOpen(ci);
}

// 删除模组（走同一枚 page_delete 两键确认窗；执行时移到 mods/_trash）
void openModDelete(const std::vector<std::string>& dirs) {
    if (dirs.empty()) return;
    const int ci = FindWindowConfigIndex("page_delete");
    if (ci < 0) return;
    g_deleteModDirs = dirs;
    g_deleteIds.clear();
    closePageWindows("page_delete");
    g_layerStack.pendingOpen(ci);
}

// ============================================================
// 【模组】页卡片菜单：设为当前模组 / 改名 / 改简介 / 复制目录名 / 多选 / 删除
// 与页面菜单、内容菜单共用同一个 ctxmenu 窗（page_menu），只是项表与落地不同。
// ============================================================
namespace {

void onModMenuPick(const std::string& dir, int op) {
    modpage::State* mp = mpState();
    if (!mp || dir.empty()) return;
    switch (op) {
    case 0: {                        // 设为当前模组（用户口径：单击只选中，切换走菜单）
        int ws = 0;
        for (size_t i = 0; i < mp->wsMods.size(); i++)
            if (mp->wsMods[i] == dir) { ws = (int)i + 1; break; }
        if (ws <= 0) { mp->tip = u8"这个模组已经不在磁盘上"; return; }
        mp->baseWS = ws;
        mp->baseModPage = false;
        mp->modMetaWs = -1;
        mp->modOnWs = -1;
        mp->modCntWs = -1;
        mp->modCacheWs = -1;
        mp->tip = std::string(u8"已切到：") + modpage::modMetaOfDir(dir).name;
        break;
    }
    case 1: openModEditDir(dir, 0); break;          // 改名
    case 2: openModEditDir(dir, 1); break;          // 改简介
    case 3: {                                       // 复制目录名（加载器按目录名认模组）
        plat::IFileSystem* fs = plat::createFileSystem();
        const bool ok = fs && fs->setClipboardText(dir);
        mp->tip = ok ? (std::string(u8"已复制目录名：") + dir)
                     : (std::string(u8"复制失败：") + dir);
        break;
    }
    case 4: {                                       // 多选：进模式并把这一张先勾上
        mp->modMulti = true;
        if (!modpage::modSelHas(*mp, dir)) modpage::modSelToggle(*mp, dir);
        mp->tip = u8"多选：勾选要处理的模组，点「完成」退出";
        break;
    }
    case 5: openModDelete(std::vector<std::string>{ dir }); break;
    default: break;
    }
}

}   // namespace

void openModCardMenu(const std::string& dir, const Vec2& at) {
    if (dir.empty()) return;
    const int ci = FindWindowConfigIndex("page_menu");
    const WindowConfig* c = FindWindowConfigByIndex(ci);
    if (ci < 0 || !c) return;

    std::vector<ctxmenu::Item> items;
    items.push_back({ dir, -1, false, false });              // 只读：这张卡是谁
    items.push_back({ u8"设为当前模组", 0, true, true });
    items.push_back({ u8"改名",        1, true, false });
    items.push_back({ u8"改简介",      2, true, false });
    items.push_back({ u8"复制目录名",  3, true, false });
    items.push_back({ u8"多选",        4, true, false });
    items.push_back({ u8"删除",        5, true, false });
    ctxmenu::setItems(std::move(items), [dir](int op) { onModMenuPick(dir, op); });

    closePageWindows("page_menu");   // 同刻只留一枚菜单

    // 落点在建窗时钉死（靠右向左翻、靠下向上翻），不能在 render 里改坐标
    const float mw = c->defaultW * g_uiCtx.scale;
    const float mh = c->defaultH * g_uiCtx.scale;
    const float sw = (float)g_uiCtx.winW, sh = (float)g_uiCtx.winH;
    float px = at.x, py = at.y;
    if (px + mw > sw) px = at.x - mw;
    if (py + mh > sh) py = at.y - mh;
    px = std::min(std::max(px, 0.0f), std::max(0.0f, sw - mw));
    py = std::min(std::max(py, 0.0f), std::max(0.0f, sh - mh));
    g_layerStack.pendingOpenAt(ci, px, py);
}

void openDelete(const std::vector<std::string>& pageIds) {
    if (pageIds.empty()) return;
    const int ci = FindWindowConfigIndex("page_delete");
    if (ci < 0) return;
    g_deleteIds = pageIds;
    closePageWindows("page_delete");
    g_layerStack.pendingOpen(ci);
}

void openMenu(const std::string& pageId, const Vec2& at) {
    if (pageId.empty()) return;
    const int ci = FindWindowConfigIndex("page_menu");
    const WindowConfig* c = FindWindowConfigByIndex(ci);
    if (ci < 0 || !c) return;

    // 项表 + 回调：多选/删除等语义在这里翻译，通用菜单只回传 op
    // 第一行是只读的 ID（灰项，点了只收起菜单不执行）——这是这个 UI 的 Lua 表键。
    std::vector<ctxmenu::Item> items;
    items.push_back({ std::string(u8"ID  ") + pageId, -1, false, false });
    items.push_back({ u8"打开布局",  0, true, true });
    items.push_back({ u8"重命名",    1, true, false });
    items.push_back({ u8"复制一份",  5, true, false });
    items.push_back({ u8"复制 ID",   2, true, false });
    items.push_back({ u8"多选",      3, true, true });
    items.push_back({ u8"删除",      4, true, false });
    ctxmenu::setItems(std::move(items),
                      [pageId](int op) { onMenuPick(pageId, op); });

    closePageWindows("page_menu");   // 同刻只留一枚菜单

    // 落点在建窗时钉死（靠右向左翻、靠下向上翻），不能在 render 里改坐标
    const float mw = c->defaultW * g_uiCtx.scale;
    const float mh = c->defaultH * g_uiCtx.scale;
    const float sw = (float)g_uiCtx.winW, sh = (float)g_uiCtx.winH;
    float px = at.x, py = at.y;
    if (px + mw > sw) px = at.x - mw;
    if (py + mh > sh) py = at.y - mh;
    px = std::min(std::max(px, 0.0f), std::max(0.0f, sw - mw));
    py = std::min(std::max(py, 0.0f), std::max(0.0f, sh - mh));
    g_layerStack.pendingOpenAt(ci, px, py);
}

// ============================================================
// 内容卡片（【道具】/【3D方块】）的三点菜单：复制一份 / 复制 ID / 删除
// 与页面菜单共用同一个 ctxmenu 窗（page_menu），只是项表与落地不同。
// ============================================================
namespace {

// 复制一条内容：新 id 由注册表分配，名字后面加「副本」；图标不跟着复制（避免两份共用一张 png）
bool duplicateContent(int kind, const std::string& id, std::string& outId) {
    outId.clear();
    if (kind == 0) {
        const content::BlockEntry* src = content::findBlock(id);
        if (!src) return false;
        content::BlockEntry c = *src;
        c.id = content::nextBlockId();
        c.name = c.name.empty() ? c.id : (c.name + u8" 副本");
        c.iconPath.clear();
        outId = c.id;
        return content::saveBlock(c);
    }
    if (kind == 1) {
        const content::ItemEntry* src = content::findItem(id);
        if (!src) return false;
        content::ItemEntry c = *src;
        c.id = content::nextItemId(c.type);
        c.name = c.name.empty() ? c.id : (c.name + u8" 副本");
        c.iconPath.clear();
        outId = c.id;
        return content::saveItem(c);
    }
    const content::Block3DEntry* src = content::findBlock3D(id);
    if (!src) return false;
    content::Block3DEntry c = *src;
    c.id = content::nextBlock3DId();
    c.name = c.name.empty() ? c.id : (c.name + u8" 副本");
    c.iconPath.clear();
    outId = c.id;
    return content::saveBlock3D(c);
}

void onItemMenuPick(int kind, const std::string& id, int op) {
    modpage::State* mp = mpState();
    if (!mp) return;
    if (op == 0) {                    // 复制一份
        std::string nid;
        const bool ok = duplicateContent(kind, id, nid);
        content::invalidate();
        mp->tip = ok ? (std::string(u8"已复制一份：") + nid)
                     : (std::string(u8"复制失败：") + id);
        return;
    }
    if (op == 1) {                    // 复制 ID
        plat::IFileSystem* fs = plat::createFileSystem();
        const bool ok = fs && fs->setClipboardText(id);
        mp->tip = ok ? (std::string(u8"已复制 ID：") + id)
                     : (std::string(u8"复制失败：") + id);
        return;
    }
    if (op == 2) {                    // 删除（lua + 图标，任何块的 lua 都能删，没有「内置」例外）
        bool ok = false;
        if (kind == 0)      ok = content::removeBlock(id);
        else if (kind == 1) ok = content::removeItem(id);
        else                ok = content::removeBlock3D(id);
        content::invalidate();
        mp->tip = ok ? (std::string(u8"已删除：") + id)
                     : (std::string(u8"删不了（文件不存在）：") + id);
    }
}

}   // namespace

void openItemMenu(int kind, const std::string& id, const Vec2& at) {
    if (id.empty()) return;
    const int ci = FindWindowConfigIndex("page_menu");
    const WindowConfig* c = FindWindowConfigByIndex(ci);
    if (ci < 0 || !c) return;

    const char* kindName = (kind == 0) ? u8"方块" : (kind == 1) ? u8"道具" : u8"3D方块";
    std::vector<ctxmenu::Item> items;
    items.push_back({ std::string(kindName) + u8"  " + id, -1, false, false });
    items.push_back({ u8"复制一份", 0, true, true });
    items.push_back({ u8"复制 ID",  1, true, false });
    items.push_back({ u8"删除",     2, true, false });
    ctxmenu::setItems(std::move(items),
                      [kind, id](int op) { onItemMenuPick(kind, id, op); });

    closePageWindows("page_menu");

    const float mw = c->defaultW * g_uiCtx.scale;
    const float mh = c->defaultH * g_uiCtx.scale;
    const float sw = (float)g_uiCtx.winW, sh = (float)g_uiCtx.winH;
    float px = at.x, py = at.y;
    if (px + mw > sw) px = at.x - mw;
    if (py + mh > sh) py = at.y - mh;
    px = std::min(std::max(px, 0.0f), std::max(0.0f, sw - mw));
    py = std::min(std::max(py, 0.0f), std::max(0.0f, sh - mh));
    g_layerStack.pendingOpenAt(ci, px, py);
}

// ============================================================
// page_rename
// ============================================================
void updatePageRename(WindowInstance& win, float dt) {
    (void)dt;
    RenameState& st = win.getState<RenameState>();
    modpage::State* mp = mpState();
    if (!mp) { g_layerStack.closeWindow(win.id); return; }

    // 首次进入 / 目标换了：把当前名字塞进输入框并聚焦（不用用户再点一下）
    if (!st.inited || st.field != g_renameField ||
        st.id != (g_renameField < 0 ? g_renameId : g_renameMod)) {
        st.field = g_renameField;
        st.id = (st.field < 0) ? g_renameId : g_renameMod;
        st.inited = true;
        st.err.clear();
        st.pending = false;
        if (st.field >= 0) {
            // 目标可能是「当前工作区那个」，也可能是【模组】页点的任意一个（g_renameAny）
            const modpage::ModMeta meta = g_renameAny ? modpage::modMetaOfDir(st.id)
                                                      : modpage::modMeta(*mp);
            st.edit.buf = (st.field == 0) ? meta.name : meta.desc;
            st.edit.placeholder = (st.field == 0) ? u8"模组名称" : u8"模组简介";
            st.edit.maxBytes = (st.field == 0) ? 96 : 240;
        } else {
            const modpage::State::WIPageEntry* p = modpage::wiPageFind(*mp, st.id);
            st.edit.buf  = p ? p->name : std::string();
            st.edit.placeholder = u8"页面名称";
            st.edit.maxBytes = 96;
        }
        st.edit.orig = st.edit.buf;
        st.edit.caret = (int)st.edit.buf.size();
        st.edit.filter = TEXT_ANY;
        st.edit.multiline = false;
        st.edit.onCommit = [&st](const std::string&) { st.pending = true; };
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.edit);
    }

    if (st.field >= 0) {
        // 目标模组没了：窗跟着关。
        //   当前工作区模式：它必须仍是「当前选中的那个」（modMetaSet 写的是 baseWS，不能写错包）；
        //   【模组】页模式：目录还在磁盘上就行（它本来就不是当前工作区）。
        bool alive = false;
        if (g_renameAny) {
            for (const std::string& d : mp->wsMods)
                if (d == st.id) { alive = true; break; }
        } else {
            const int k = mp->baseWS - 1;
            alive = k >= 0 && k < (int)mp->wsMods.size() && mp->wsMods[(size_t)k] == st.id;
        }
        if (!alive) { g_layerStack.closeWindow(win.id); return; }
    } else if (!modpage::wiPageFind(*mp, st.id)) {   // 目标被别处删了
        g_layerStack.closeWindow(win.id);
        return;
    }
    if (st.pending) submitRename(win, st);
}

void renderPageRename(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    RenameState& st = win.getState<RenameState>();
    const ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;

    const uidlg::Layout L = uidlg::layout(win, 2, 74.0f);
    const char* title = (st.field == 0) ? u8"修改模组名称"
                      : (st.field == 1) ? u8"修改模组简介" : u8"重命名页面";
    const char* hint  = (st.field == 0) ? u8"给这个模组起个新名字："
                      : (st.field == 1) ? u8"一句话说明这个模组做什么："
                                        : u8"给这个页面起个新名字：";
    const char* ph    = (st.field == 0) ? u8"模组名称"
                      : (st.field == 1) ? u8"模组简介" : u8"页面名称";
    uidlg::drawTitle(dev, win, L, title, alpha);

    wctl::drawTextScaled(dev, g_uiCtx.font, hint,
                         Rect(L.body.pos, Vec2(L.body.size.x, 18.0f * s)),
                         Color(c.text.r, c.text.g, c.text.b, 0.66f * alpha), 12.0f, 0);

    const Rect input = renameInputRect(L);
    const bool focused = g_winMgr.textInput().focused(st.edit);
    wctl::drawInput(dev, input, st.edit.buf.c_str(), ph, focused,
                    focused && g_winMgr.textInput().caretOn(), alpha, 13.0f,
                    focused ? st.edit.caret : -1);

    const Rect errR(Vec2(L.body.pos.x, L.body.pos.y + 56.0f * s),
                    Vec2(L.body.size.x, 18.0f * s));
    if (!st.err.empty())
        wctl::drawTextScaled(dev, g_uiCtx.font, st.err.c_str(), errR,
                             Color(c.danger.r, c.danger.g, c.danger.b, 0.92f * alpha), 12.0f, 0);

    uidlg::drawAction(dev, L.btn[0], u8"取消", 1, st.hovCancel, alpha);
    uidlg::drawAction(dev, L.btn[1], u8"确定", 0, st.hovOk, alpha);
}

bool clickPageRename(WindowInstance& win, const Vec2& m) {
    RenameState& st = win.getState<RenameState>();
    const uidlg::Layout L = uidlg::layout(win, 2, 74.0f);

    if (renameInputRect(L).contains(m)) {
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.edit);
        g_winMgr.textInput().placeCaret(st.edit, renameInputRect(L), m.x);
        return true;
    }
    if (L.btn[0].contains(m)) {
        st.edit.onCommit = nullptr;
        g_winMgr.textInput().releaseFocus(st.edit);
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (L.btn[1].contains(m)) {
        submitRename(win, st);
        return true;
    }
    return true;   // 模态窗：其余点击一律吃掉
}

void hoverPageRename(WindowInstance& win, const Vec2& m) {
    RenameState& st = win.getState<RenameState>();
    const uidlg::Layout L = uidlg::layout(win, 2, 74.0f);
    st.hovCancel = L.btn[0].contains(m);
    st.hovOk = L.btn[1].contains(m);
}

// ============================================================
// page_delete
// ============================================================
namespace {

// 删除窗每次渲染/点击用的骨架（body 三行：数量 / 名单 / 警示）
uidlg::Layout deleteLayout(const WindowInstance& win) {
    return uidlg::layout(win, 2, 66.0f, 140.0f);
}

// 名单文案：最多列 3 个名字，多的折成「等 N 个」
std::string deleteNameText() {
    modpage::State* mp = mpState();
    if (!mp) return std::string();
    if (!g_deleteModDirs.empty()) {     // 删模组：名字取 mod.lua（没写 name 就是目录名）
        std::string out;
        int shown = 0;
        for (const std::string& d : g_deleteModDirs) {
            if (shown >= 3) break;
            if (!out.empty()) out += u8"、";
            out += modpage::modMetaOfDir(d).name;
            ++shown;
        }
        if ((int)g_deleteModDirs.size() > shown) {
            char more[32];
            std::snprintf(more, sizeof(more), u8" 等 %d 个", (int)g_deleteModDirs.size());
            out += more;
        }
        return out;
    }
    std::string out;
    int shown = 0;
    int total = 0;
    for (const std::string& id : g_deleteIds) {
        const modpage::State::WIPageEntry* p = modpage::wiPageFind(*mp, id);
        if (!p) continue;
        ++total;
        if (shown < 3) {
            if (!out.empty()) out += u8"、";
            out += p->name;
            ++shown;
        }
    }
    if (total > shown) {
        char more[32];
        std::snprintf(more, sizeof(more), u8" 等 %d 个", total);
        out += more;
    }
    return out;
}

int deleteCount() {
    modpage::State* mp = mpState();
    if (!mp) return 0;
    if (!g_deleteModDirs.empty()) return (int)g_deleteModDirs.size();
    int n = 0;
    for (const std::string& id : g_deleteIds)
        if (modpage::wiPageFind(*mp, id)) ++n;
    return n;
}

}   // namespace

void renderPageDelete(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    DeleteState& st = win.getState<DeleteState>();
    const ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const uidlg::Layout L = deleteLayout(win);

    const bool mods = !g_deleteModDirs.empty();
    uidlg::drawTitle(dev, win, L, mods ? u8"删除模组" : u8"删除页面", alpha);

    const int n = deleteCount();
    char line1Buf[160];
    if (mods)
        std::snprintf(line1Buf, sizeof(line1Buf), u8"将删除 %d 个模组，目录移到 mods/_trash：", n);
    else
        std::snprintf(line1Buf, sizeof(line1Buf), u8"将删除 %d 个页面，页面内元素一并删除：", n);
    wctl::drawTextScaled(dev, g_uiCtx.font, line1Buf,
                         Rect(L.body.pos, Vec2(L.body.size.x, 22.0f * s)),
                         Color(c.text.r, c.text.g, c.text.b, 0.80f * alpha), 13.0f, 0);

    wctl::drawTextScaled(dev, g_uiCtx.font, deleteNameText().c_str(),
                         Rect(Vec2(L.body.pos.x, L.body.pos.y + 24.0f * s),
                              Vec2(L.body.size.x, 22.0f * s)),
                         Color(c.text.r, c.text.g, c.text.b, 0.92f * alpha), 13.0f, 0);

    wctl::drawTextScaled(dev, g_uiCtx.font,
                         mods ? u8"移到回收目录，原位置不再加载；需要时手动捞回。"
                              : u8"此操作不可撤销。",
                         Rect(Vec2(L.body.pos.x, L.body.pos.y + 48.0f * s),
                              Vec2(L.body.size.x, 18.0f * s)),
                         Color(c.danger.r, c.danger.g, c.danger.b, 0.85f * alpha), 12.0f, 0);

    uidlg::drawAction(dev, L.btn[0], u8"取消", 1, st.hovCancel, alpha);
    uidlg::drawAction(dev, L.btn[1], st.armed ? u8"再点一次，确认删除" : u8"删除",
                      st.armed ? 3 : 2, st.hovDel, alpha);
}

bool clickPageDelete(WindowInstance& win, const Vec2& m) {
    DeleteState& st = win.getState<DeleteState>();
    const uidlg::Layout L = deleteLayout(win);
    if (!st.inited) { st.inited = true; st.ids = g_deleteIds; st.armed = false; }

    if (L.btn[0].contains(m)) {          // 取消
        st.armed = false;
        g_deleteIds.clear();
        g_deleteModDirs.clear();
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (L.btn[1].contains(m)) {          // 删除：第一次只武装，第二次才执行
        if (!st.armed) {
            st.armed = true;
            return true;
        }
        doDelete(win);
        return true;
    }
    return true;   // 模态窗：其余点击吃掉
}

void hoverPageDelete(WindowInstance& win, const Vec2& m) {
    DeleteState& st = win.getState<DeleteState>();
    const uidlg::Layout L = deleteLayout(win);
    st.hovCancel = L.btn[0].contains(m);
    st.hovDel = L.btn[1].contains(m);
    // 鼠标离开「删除」就复位武装态：误点一下、然后再点别处不会留下"待确认"状态
    if (!st.hovDel) st.armed = false;
}

// ============================================================
// page_menu（画法与命中走通用 ctxmenu）
// ============================================================
void renderPageMenu(RenderDevice* dev, WindowInstance& win, float alpha) {
    ctxmenu::render(dev, win, alpha);
}

bool clickPageMenu(WindowInstance& win, const Vec2& m) {
    return ctxmenu::click(win, m);
}

void hoverPageMenu(WindowInstance& win, const Vec2& m) {
    ctxmenu::hover(win, m);
}

}   // namespace pageops
}   // namespace ui


