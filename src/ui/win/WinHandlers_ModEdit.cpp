// 模组页「详细编辑页」（handler_mod_edit）
//
// 【原样搬运】整页 = src/ui/GameHome.cpp 的 renderDevBaseEditPageImpl（1263 行绘制）
//              + update() 里对应的 417 行输入块（底层修改的详细编辑页）。
// 只改了三件事：坐标宿主从 GameHome 成员改成 State、输入入口从 Input 改成
// 窗口系统的 click/drag/release/wheel 桥接、退出改成关窗。
// 颜色/透明度仍走 currentColors()（原页同一套主题），不再精简任何控件。
//
// 2026-12-03 按功能区拆分：本文件只留窗口处理器（九回调桥接）与对外接口，
// 页面本体在 ModEdit_*.cpp（见 WinHandlers_ModEdit.h 头注释），纯搬家零行为变化。
#include "WinHandlers_ModEdit.h"

namespace ui {

// ============================================================
// 窗口处理器（handler_mod_edit）：输入桥接给原页逻辑
// ============================================================
void renderModEdit(RenderDevice* dev, WindowInstance& win, float alpha) {
    using namespace moded;
    moded::State& st = moded::state();
    devEditRender(dev, win, st);
    if (st.saveTipT_ > 0.0f && !st.saveTip_.empty()) {
        const float sc = g_uiCtx.scale;
        wctl::drawTextScaled(dev, g_uiCtx.font, st.saveTip_.c_str(),
                             Rect(Vec2(44.0f * sc, 54.0f * sc), Vec2(360.0f * sc, 18.0f * sc)),
                             Color(0.55f, 0.95f, 0.62f, alpha), 13.0f * sc, 0);
    }
    (void)alpha;
}

// 左条（关闭/1/2/编写/道具）归模组页自己处理——编辑页是模组页内部的一页，
// 条上的点击不会落到这里（模组页先按 x < 条宽拦下），所以这里不再回传。
void hoverModEdit(WindowInstance& win, const Vec2& m) {
    using namespace moded;
    (void)win;
    moded::state().m = m;
}

bool clickModEdit(WindowInstance& win, const Vec2& m) {
    using namespace moded;
    (void)win;
    moded::State& st = moded::state();
    st.m = m;
    st.pressIn = true;
    st.held = true;
    return true;
}

void dragModEdit(WindowInstance& win, const Vec2& m) {
    using namespace moded;
    (void)win;
    moded::State& st = moded::state();
    st.m = m;
    st.held = true;
}

void releaseModEdit(WindowInstance& win, const Vec2& m) {
    using namespace moded;
    (void)win;
    moded::State& st = moded::state();
    st.m = m;
    st.relIn = true;
    st.held = false;
}

bool wheelModEdit(WindowInstance& win, const Vec2& m, float delta) {
    using namespace moded;
    (void)win;
    moded::State& st = moded::state();
    st.m = m;
    st.wheel += delta;
    return true;
}
void updateModEdit(WindowInstance& win, float dt) {
    using namespace moded;
    moded::State& st = moded::state();
    if (!st.initialized) {
        // 首帧：按打开方指定的类型落地（标准方块 / 道具 / 特色方块 / 生物）
        st.devBaseEditType_ = g_pendingType;
        st.devBaseWs_ = g_pendingWS;
        st.devBaseEditTab_ = 0;
        st.devBaseEditCardIdx_ = -1;
        st.devBaseEditPage_ = true;
        st.initialized = true;
    }
    // 打开方给了新的编辑对象（切回本页再进也按 seedVer 重载，不串数据）
    if (st.seedVer_ != g_seedVer) {
        st.editKind_ = g_pendingKind;
        st.editId_ = g_pendingId;
        loadCard(st);
        st.seedVer_ = g_seedVer;
    }
    st.devBaseEditPage_ = true;
    devEditFrame(win, st, st.m, st.pressIn, st.relIn, st.held, st.wheel, dt);

    // 颜色按 ID 落盘：基本色（方块）/ 图标色（道具·3D 方块）一改就写回**这一条自己的**
    // lua 文件（--@color），各 ID 互不影响；停下 0.5s 再写，避免拖色时反复写盘。
    {
        const Color cur = (st.editKind_ == 0) ? st.devBaseEditBaseColor_ : st.itemEditIconColor_;
        const Color mem = (st.editKind_ == 0) ? st.baseColorSaved_ : st.iconColorSaved_;
        if (cur.r != mem.r || cur.g != mem.g || cur.b != mem.b || cur.a != mem.a)
            st.cardAutosaveT_ = 0.5f;
        if (st.cardAutosaveT_ > 0.0f) {
            st.cardAutosaveT_ -= dt;
            if (st.cardAutosaveT_ <= 0.0f) {
                st.cardAutosaveT_ = -1.0f;
                // 只写已经存在的条目：新建还没落的条目等用户点保存，不在这里凭空建档
                bool exists = false;
                if (st.editKind_ == 1) {
                    content::ItemEntry probe;
                    const std::string modRel = devBaseModRel(st);
                    exists = (!modRel.empty() && content::loadItemFrom(modRel, st.editId_, probe))
                             || (content::findItem(st.editId_) != nullptr);
                } else if (st.editKind_ == 0) {
                    exists = (content::findBlock(st.editId_) != nullptr);
                } else {
                    exists = (content::findBlock3D(st.editId_) != nullptr);
                }
                if (exists && saveCardFromState(st)) {
                    st.baseColorSaved_ = st.devBaseEditBaseColor_;
                    st.iconColorSaved_  = st.itemEditIconColor_;
                    st.saveTip_ = u8"颜色已保存";
                    st.saveTipT_ = ui::kHintStaySec;
                }
            }
        }
    }
    if (st.saveTipT_ > 0.0f) st.saveTipT_ -= dt;
    st.pressIn = false;
    st.relIn = false;
    st.wheel = 0.0f;
    if (st.exit) {
        st.exit = false;
        st.devBaseEditPage_ = false;
        modPageEditClosed(win);          // 编辑页退出 = 模组页收回这一页（不关窗）
    }
}

// 供模组页调用：离开编辑页（返回 / 切编写·道具·页面）时复位页状态
void modEditResetPage() {
    moded::state().devBaseEditPage_ = false;
}

// 打开方（模组页）在 pendingOpen 之前调用，指定这一页编的是哪一类
void modEditSetType(int type) {
    moded::g_pendingType = (type >= 0 && type <= 3) ? type : 0;
}

// 打开方（模组页）在 pendingOpen 之前调用，指定这一页编的是哪个工作区
// 0=内核框架（改动波及所有世界，页内显警示） N>=1=「编辑模组」下的第 N 个模组目录
void modEditSetWorkspace(int ws) {
    moded::g_pendingWS = (ws >= 0) ? ws : 0;
}

// 打开方（模组页）在 pendingOpen 之前调用，指定这一页编哪一条
// kind 0=方块 1=道具；id 空 = 新建（自动分配下一个编号）
void modEditSetCard(int kind, const std::string& id) {
    moded::g_pendingKind = (kind == 1) ? 1 : 0;
    moded::g_pendingId = id;
    moded::g_seedVer++;
}

}  // namespace ui

