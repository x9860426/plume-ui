// 新建模组（mod_create）· 一枚可视化表单窗
//
// 为什么不复用「新建」浮窗（mod_new，设置/AI/文件管理编辑）：那是列横栏【+】的条目菜单，
// 只管「往这一列加个东西」；模组是磁盘实体（目录 + mod.lua + 四个子目录），要收名称 /
// 版本 / 简介 / 预览图，才建得出来 —— 单独一扇表单窗，用户看得见自己填了什么。
//
// 模组是统称（用户口径 2026-12-09）：表单里没有「材质包/方块包/界面包」这种类型三选，
// mod.lua 也不写 type（写空），卡片上自然只显示「模组」。
//
// 分工：本窗只收「填了什么」；建目录 / 写 mod.lua / 进启用名单全在
// modpage::modCreate（ModPage_State.cpp 单份实现），本窗不碰文件。
#include "WinHandlers.h"
#include "WinHandlers_ModPage.h"
#include "UiDialog.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include "UiContext.h"
#include "ImageSystem.h"
#include "platform/iface/IFileDialog.hpp"
#include "FilePick.h"      // 可视化选预览图（在文件读取窗里挑，不弹系统框）
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {
namespace modcreate {

namespace {

struct CreateState {
    bool     inited = false;
    EditText eName, eVer, eDesc;
    int      focus = 0;              // 0 名称 / 1 版本 / 2 简介
    std::string coverPath;           // 已选的源图（绝对路径）；空 = 不要预览图
    std::string dirCache;            // 名称 → 目录名的缓存（避免每帧扫盘判重）
    std::string dirFor;              // dirCache 是哪个名称算出来的
    std::string err;
    bool     pending = false;        // Enter 提交标志（onCommit 只置位，update 里真建）
    bool     hovCancel = false, hovCreate = false;
    bool     hovChoose = false, hovClear = false;
};

modpage::State* mpState() {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return nullptr;
    return &mp->getState<modpage::State>();
}

EditText* fieldOf(CreateState& st, int i) {
    return i == 0 ? &st.eName : (i == 1 ? &st.eVer : &st.eDesc);
}

// ---- 几何（渲染 / 命中 / 悬停同源）----
struct Geo {
    Rect labName, inName;
    Rect labDir,  txDir;
    Rect labVer, inVer, labDesc, inDesc;
    Rect labCover, cover, btnChoose, btnClear;
    Rect err;
};

Geo geo(const uidlg::Layout& L) {
    const float s = g_uiCtx.scale;
    const Vec2 o = L.body.pos;
    const float w = L.body.size.x;
    Geo g;
    g.labName = Rect(Vec2(o.x, o.y),                 Vec2(w, 16.0f * s));
    g.inName  = Rect(Vec2(o.x, o.y + 18.0f * s),     Vec2(w, 30.0f * s));

    g.labDir  = Rect(Vec2(o.x, o.y + 54.0f * s),     Vec2(w, 16.0f * s));
    g.txDir   = Rect(Vec2(o.x, o.y + 72.0f * s),     Vec2(w, 18.0f * s));

    g.labVer  = Rect(Vec2(o.x, o.y + 98.0f * s), Vec2(110.0f * s, 16.0f * s));
    g.inVer   = Rect(Vec2(o.x, o.y + 116.0f * s), Vec2(110.0f * s, 30.0f * s));
    g.labDesc = Rect(Vec2(o.x + 122.0f * s, o.y + 98.0f * s),
                     Vec2(std::max(0.0f, w - 122.0f * s), 16.0f * s));
    g.inDesc  = Rect(Vec2(o.x + 122.0f * s, o.y + 116.0f * s),
                     Vec2(std::max(0.0f, w - 122.0f * s), 30.0f * s));

    g.labCover = Rect(Vec2(o.x, o.y + 154.0f * s), Vec2(w, 16.0f * s));
    g.cover    = Rect(Vec2(o.x, o.y + 172.0f * s), Vec2(160.0f * s, 90.0f * s));
    g.btnChoose = Rect(Vec2(o.x + 172.0f * s, o.y + 172.0f * s), Vec2(110.0f * s, 28.0f * s));
    g.btnClear  = Rect(Vec2(o.x + 290.0f * s, o.y + 172.0f * s), Vec2(80.0f * s, 28.0f * s));
    g.err      = Rect(Vec2(o.x, o.y + 268.0f * s), Vec2(w, 18.0f * s));
    return g;
}

// 真正建模组：modCreate 建盘，然后刷新列表、把新模组设为当前并选中它
void doCreate(WindowInstance& win, CreateState& st) {
    std::string err;
    // 类型留空：模组是统称，mod.lua 里不写 type
    const std::string dir = modpage::modCreate(st.eName.buf, std::string(),
                                               std::string(), st.eVer.buf,
                                               st.eDesc.buf, st.coverPath, err);
    if (dir.empty()) { st.err = err; return; }

    modpage::State* mp = mpState();
    if (mp) {
        modpage::modsRescan(*mp);
        for (size_t i = 0; i < mp->wsMods.size(); i++)
            if (mp->wsMods[i] == dir) { mp->baseWS = (int)i + 1; break; }
        mp->baseModPage = false;
        mp->baseGroup = 0;
        mp->modMetaWs = -1;
        mp->modOnWs = -1;
        mp->modCntWs = -1;
        mp->modCacheWs = -1;
        modpage::modSelOnly(*mp, dir);
        mp->tip = std::string(u8"已新建模组「") + st.eName.buf + u8"」 · 目录 " + dir;
    }
    g_layerStack.closeWindow(win.id);
}

}   // namespace

// ============================================================
// 入口
// ============================================================
void open() {
    const int ci = FindWindowConfigIndex("mod_create");
    if (ci < 0) return;
    for (WindowInstance* w : g_layerStack.allWindows()) {   // 同刻只留一扇
        const WindowConfig* wc = FindWindowConfigByIndex(w->configIndex);
        if (wc && wc->id && std::string(wc->id) == "mod_create") g_layerStack.closeWindow(w->id);
    }
    g_layerStack.pendingOpen(ci);
}

// ============================================================
// update：首次聚焦「名称」；名称变了重算自动目录名；Enter 提交
// ============================================================
void updateModCreate(WindowInstance& win, float dt) {
    (void)dt;
    CreateState& st = win.getState<CreateState>();
    if (!st.inited) {
        st.inited = true;
        st.eName.placeholder = u8"例：更多石头";
        st.eName.maxBytes = 96;
        st.eName.filter = TEXT_ANY;
        st.eName.multiline = false;
        st.eName.onCommit = [&st](const std::string&) { st.pending = true; };

        st.eVer.buf = "0.1";
        st.eVer.placeholder = u8"0.1";
        st.eVer.maxBytes = 24;
        st.eVer.filter = TEXT_ANY;
        st.eVer.multiline = false;
        st.eVer.onCommit = [&st](const std::string&) { st.pending = true; };

        st.eDesc.placeholder = u8"一句话说明（可空）";
        st.eDesc.maxBytes = 240;
        st.eDesc.filter = TEXT_ANY;
        st.eDesc.multiline = false;
        st.eDesc.onCommit = [&st](const std::string&) { st.pending = true; };

        st.focus = 0;
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.eName);
    }
    if (st.dirFor != st.eName.buf) {                 // 名称 → 目录名（名称变了才算一次）
        st.dirFor = st.eName.buf;
        st.dirCache = modpage::modSuggestDir(st.eName.buf);
    }
    if (st.pending) {
        st.pending = false;
        doCreate(win, st);
    }
}

// ============================================================
// render
// ============================================================
void renderModCreate(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    CreateState& st = win.getState<CreateState>();
    const ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const uidlg::Layout L = uidlg::layout(win, 2, 294.0f, 108.0f);
    const Geo g = geo(L);

    uidlg::drawTitle(dev, win, L, u8"新建模组", alpha);

    const Color labC(c.text.r, c.text.g, c.text.b, 0.66f * alpha);

    wctl::drawTextScaled(dev, g_uiCtx.font, u8"名称", g.labName, labC, 12.0f, 0);
    const bool f0 = g_winMgr.textInput().focused(st.eName);
    wctl::drawInput(dev, g.inName, st.eName.buf.c_str(), st.eName.placeholder.c_str(), f0,
                    f0 && g_winMgr.textInput().caretOn(), alpha, 13.0f,
                    f0 ? st.eName.caret : -1);

    wctl::drawTextScaled(dev, g_uiCtx.font, u8"目录名（按名称自动生成，只收 ASCII）",
                         g.labDir, labC, 12.0f, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         st.dirCache.empty() ? u8"—" : st.dirCache.c_str(),
                         g.txDir, Color(c.accent.r, c.accent.g, c.accent.b, 0.85f * alpha),
                         12.0f, 0);

    wctl::drawTextScaled(dev, g_uiCtx.font, u8"版本", g.labVer, labC, 12.0f, 0);
    const bool f1 = g_winMgr.textInput().focused(st.eVer);
    wctl::drawInput(dev, g.inVer, st.eVer.buf.c_str(), st.eVer.placeholder.c_str(), f1,
                    f1 && g_winMgr.textInput().caretOn(), alpha, 13.0f,
                    f1 ? st.eVer.caret : -1);

    wctl::drawTextScaled(dev, g_uiCtx.font, u8"简介", g.labDesc, labC, 12.0f, 0);
    const bool f2 = g_winMgr.textInput().focused(st.eDesc);
    wctl::drawInput(dev, g.inDesc, st.eDesc.buf.c_str(), st.eDesc.placeholder.c_str(), f2,
                    f2 && g_winMgr.textInput().caretOn(), alpha, 13.0f,
                    f2 ? st.eDesc.caret : -1);

    // ---- 16:9 预览图（可空）----
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"预览图（16:9，可空）", g.labCover, labC, 12.0f, 0);
    drawRoundedRect(dev, g.cover, Color(c.text.r, c.text.g, c.text.b, 0.06f * alpha), 6.0f * s);
    if (!st.coverPath.empty()) {
        const ImageTex& tx = g_images.load(dev, st.coverPath.c_str(),
                                           (int)(g.cover.size.x * 2.0f));
        if (tx.ok())
            g_images.draw(dev, tx, g.cover, 0.96f * alpha, Color(1, 1, 1, 1));
        else
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"图读不出来", g.cover,
                                 Color(c.danger.r, c.danger.g, c.danger.b, 0.85f * alpha),
                                 10.5f, 1);
    } else {
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"未选图", g.cover,
                             Color(c.text.r, c.text.g, c.text.b, 0.40f * alpha), 10.5f, 1);
    }
    drawRoundedBorder(dev, g.cover, Color(c.text.r, c.text.g, c.text.b, 0.14f * alpha),
                      1.0f * s, 6.0f * s);
    uidlg::drawAction(dev, g.btnChoose, u8"选择图片", 1, st.hovChoose, alpha);
    if (!st.coverPath.empty())
        uidlg::drawAction(dev, g.btnClear, u8"清除", 1, st.hovClear, alpha);

    if (!st.err.empty())
        wctl::drawTextScaled(dev, g_uiCtx.font, st.err.c_str(), g.err,
                             Color(c.danger.r, c.danger.g, c.danger.b, 0.92f * alpha),
                             12.0f, 0);

    uidlg::drawAction(dev, L.btn[0], u8"取消", 1, st.hovCancel, alpha);
    uidlg::drawAction(dev, L.btn[1], u8"创建", 0, st.hovCreate, alpha);
}

// ============================================================
// click
// ============================================================
bool clickModCreate(WindowInstance& win, const Vec2& m) {
    CreateState& st = win.getState<CreateState>();
    const uidlg::Layout L = uidlg::layout(win, 2, 294.0f, 108.0f);
    const Geo g = geo(L);

    // 三个输入框：点了就接管焦点；同一个框内按 x 落光标
    for (int i = 0; i < 3; i++) {
        const Rect r = (i == 0) ? g.inName : (i == 1 ? g.inVer : g.inDesc);
        if (!r.contains(m)) continue;
        EditText* e = fieldOf(st, i);
        st.focus = i;
        g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, *e);
        g_winMgr.textInput().placeCaret(*e, r, m.x);
        return true;
    }

    if (g.btnChoose.contains(m) || g.cover.contains(m)) {
        // 可视化选择：打开「文件读取和修改」窗，双击图片即回填（不再弹系统对话框）
        filepick::begin(".png", [](const std::string& rel) {
            if (WindowInstance* w = g_layerStack.findWindowByConfig("mod_create")) {
                CreateState& s = w->getState<CreateState>();
                s.coverPath = rel;
                s.err.clear();
            }
        });
        return true;
    }
    if (!st.coverPath.empty() && g.btnClear.contains(m)) {
        st.coverPath.clear();
        return true;
    }

    if (L.btn[0].contains(m)) {                 // 取消
        for (int i = 0; i < 3; i++) fieldOf(st, i)->onCommit = nullptr;
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (L.btn[1].contains(m)) {                 // 创建
        doCreate(win, st);
        return true;
    }
    return true;   // 模态窗：其余点击一律吃掉
}

// ============================================================
// hover
// ============================================================
void hoverModCreate(WindowInstance& win, const Vec2& m) {
    CreateState& st = win.getState<CreateState>();
    const uidlg::Layout L = uidlg::layout(win, 2, 294.0f, 108.0f);
    const Geo g = geo(L);
    st.hovChoose = g.btnChoose.contains(m) || g.cover.contains(m);
    st.hovClear  = !st.coverPath.empty() && g.btnClear.contains(m);
    st.hovCancel = L.btn[0].contains(m);
    st.hovCreate = L.btn[1].contains(m);
}

}   // namespace modcreate
}   // namespace ui

