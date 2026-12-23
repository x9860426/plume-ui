// AI生成
// ============================================================
// P4 引擎核心离线单测（headless，不建窗口不碰 GPU）
// 覆盖：单位换算 / Screen 布局（拆分·比例·最大化·合并·序列化往返·迁移）/
//       UndoStack（撤销·重做·深度上限·合并键）/ i18n（切语言·缺省回退）
// 运行：在 0-Release 目录下执行 .\tests\ui_core_test.exe（退出码 0 = 全过；非 0 = 失败项数）
// P1-B 换成熟生态：断言框架由手写 check() 换为 doctest（MIT 单头 deps/doctest/doctest.h）
//   —— 36 项断言逐条等价迁移（CHECK_MESSAGE 保留原用例名），可用 --test-case= 过滤 / --list-test-cases
// ============================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "ui/Units.h"
#include "ui/screen/Screen.h"
#include "ui/screen/SpaceRegistry.h"
#include "ui/screen/BuiltinSpaces.h"
#include "ui/undo/UndoStack.h"
#include "ui/i18n/I18n.h"
#include "core/Log.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

using namespace ui;
using namespace ui::screen;

namespace {

// doctest 不允许断言表达式里出现 && / ||（Expression Too Complex）：先算成 bool 再 CHECK
#define CHECK_OK(cond, msg) do { const bool _ok_ = (cond); CHECK_MESSAGE(_ok_, msg); } while (0)

bool approx(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

// ---- UndoStack 测试命令：记录值变化，可选合并键 ----
class Counter;
struct Counter { int v = 0; };
class AddCmd : public undo::Command {
public:
    AddCmd(Counter* c, int delta, const char* key = "")
        : c_(c), delta_(delta), key_(key) {}
    void undo() override { c_->v -= delta_; }
    void redo() override { c_->v += delta_; }
    const char* name() const override { return "test.add"; }
    const char* key() const override { return key_; }
    bool mergeWith(Command* next) override {
        AddCmd* o = dynamic_cast<AddCmd*>(next);
        if (!o) return false;
        delta_ += o->delta_;   // 同键相邻合并：净效果 = 一条
        return true;
    }
private:
    Counter* c_;
    int delta_;
    const char* key_;
};

} // namespace

TEST_CASE("units") {
    CHECK_OK(approx(toPx(Dp{ 10.0f }, 1.5f).v, 15.0f), "units: toPx 10dp @1.5 = 15px");
    CHECK_OK(approx(toDp(Px{ 15.0f }, 1.5f).v, 10.0f), "units: toDp 15px @1.5 = 10dp");
    CHECK_OK(approx(toDp(Px{ 9.0f }, 0.0f).v, 9.0f), "units: toDp scale=0 不除零");
}

TEST_CASE("screen") {
    registerBuiltinSpaces();
    Screen scr;
    scr.def.id = "unit";
    scr.bounds = Rect(0.0f, 0.0f, 1000.0f, 600.0f);
    scr.scale = 1.0f;
    const AreaId a0 = addArea(scr, 0.0f, 0.0f, 1000.0f, 600.0f, "");
    CHECK_OK(a0 >= 0 && (int)scr.areas.size() == 1, "screen: addArea -> 1 area");
    const AreaId a1 = splitArea(scr, a0, DIR_VERTICAL, 0.72f, "");
    CHECK_OK(a1 != kAreaNone && (int)scr.areas.size() == 2 && (int)scr.def.splits.size() == 1,
                  "screen: splitArea -> 2 areas 1 split");
    const Area* pa0 = findArea(scr, a0);
    const Area* pa1 = findArea(scr, a1);
    CHECK_OK(pa0 && pa1 && approx(pa0->rect.size.x, 720.0f, 0.5f) && approx(pa1->rect.size.x, 280.0f, 0.5f),
                  "screen: layout 0.72 vertical -> 720 / 280");
    CHECK_OK(!scr.edges.empty(), "screen: shared edge topology built");

    // 比例夹取 + 改比例
    const int sid = scr.def.splits.empty() ? -1 : scr.def.splits[0].id;
    const bool changed = setSplitRatio(scr, sid, 0.5f);
    pa0 = findArea(scr, a0); pa1 = findArea(scr, a1);
    CHECK_OK(changed && pa0 && pa1 && approx(pa0->rect.size.x, 500.0f, 0.5f) && approx(pa1->rect.size.x, 500.0f, 0.5f),
                  "screen: setSplitRatio 0.5 -> 500 / 500");
    setSplitRatio(scr, sid, 0.01f);    // 夹到最小比例
    const float rMin = scr.def.splits.empty() ? -1.0f : scr.def.splits[0].ratio;
    CHECK_OK(rMin >= kSplitMinRatio - 0.0001f && rMin <= 1.0f - kSplitMinRatio + 0.0001f,
                  "screen: ratio clamped to [kSplitMinRatio, 1-kSplitMinRatio]");
    setSplitRatio(scr, sid, 0.72f);

    // 最大化 / 还原
    maximizeArea(scr, a1);
    pa0 = findArea(scr, a0); pa1 = findArea(scr, a1);
    CHECK_OK(scr.maximized == a1 && pa1 && pa1->visible && pa0 && !pa0->visible &&
                  approx(pa1->rect.size.x, 1000.0f, 0.5f), "screen: maximize a1 -> full width, other hidden");
    restoreMaximized(scr);
    pa0 = findArea(scr, a0); pa1 = findArea(scr, a1);
    CHECK_OK(scr.maximized == kAreaNone && pa0 && pa1 && pa0->visible && pa1->visible &&
                  approx(pa1->rect.size.x, 280.0f, 0.5f), "screen: restoreMaximized -> 720 / 280 back");

    // 序列化往返
    const std::string rel = "userdata/tests/ui_core_test.layout";
    CHECK_OK(saveScreenLayout(scr, rel), "screen: saveScreenLayout ok");
    Screen loaded;
    loaded.bounds = Rect(0.0f, 0.0f, 800.0f, 400.0f);
    loaded.scale = 1.0f;
    CHECK_OK(loadScreenLayout(loaded, rel), "screen: loadScreenLayout ok");
    CHECK_OK((int)loaded.areas.size() == 2 && (int)loaded.def.splits.size() == 1 &&
                  loaded.def.id == "unit" && loaded.def.version == kScreenLayoutVersion &&
                  loaded.areas[0].spaceType.empty() && loaded.areas[1].spaceType.empty(),
                  "screen: save/load roundtrip keeps areas/splits (blank spaceType)");
    const Area* la0 = findArea(loaded, a0);
    const Area* la1 = findArea(loaded, a1);
    CHECK_OK(la0 && la1 && approx(la0->rect.size.x, 800.0f * 0.72f, 0.5f) && approx(la1->rect.size.x, 800.0f * 0.28f, 0.5f),
                  "screen: loaded layout re-flows to new bounds (800x400)");

    // 合并
    const bool merged = mergeArea(scr, a1);
    CHECK_OK(merged && (int)scr.areas.size() == 1 && (int)scr.def.splits.empty() && scr.def.areas[0].id == a0,
                  "screen: mergeArea a1 into a0 -> 1 area 0 splits");

    // 迁移 v0 → v1
    ScreenDef oldDef;
    oldDef.version = 0;
    AreaDef oa;
    oa.id = 0; oa.spaceType = ""; oa.name = "root";
    oldDef.areas.push_back(oa);
    const int nv = migrateScreen(oldDef, 0);
    CHECK_OK(nv == kScreenLayoutVersion && oldDef.areas[0].spaceType.empty(),
                  "screen: migrateScreen v0 -> v1 keeps blank spaceType");

    screenShutdown(scr);
    screenShutdown(loaded);
}

TEST_CASE("shared space") {
    registerBuiltinSpaces();
    // 共享窗 Space（配置表驱动）：debug_settings 配置带 WIN_SHARED → 自动登记 "win.debug_settings"，不共享
    const SpaceType* sw = findSpace("win.debug_settings");
    CHECK_OK(sw && !sw->shared && sharedWindowSpaceId("debug_settings") == "win.debug_settings",
             "shared space: window 'debug_settings' (WIN_SHARED) auto-registers Space 'win.debug_settings'");
    const SpaceType* ime = findSpace("ime.test");
    CHECK_OK(ime && !ime->shared, "shared space: 'ime.test' not marked shared");
    // 底页 Space（配置表驱动）：AppContent 注册表里每个底页 → 自动登记 "app.<底页名>"，不共享（每区一份独立模拟底）
    const SpaceType* appMain = findSpace("app.main");
    CHECK_OK(appMain && !appMain->shared && appMain->tick != nullptr &&
             appContentSpaceId("main") == "app.main" &&
             findSpace("app.ime_test") && findSpace("app.screen_demo"),
             "shared space: AppContent registry auto-registers 'app.<content>' spaces (tick set, not shared)");

    // 共享窗 Space（非共享）：两个同类型 Area 各拿独立实例（各自一份内嵌窗状态）
    Screen scr;
    scr.def.id = "unit_shared";
    scr.bounds = Rect(0.0f, 0.0f, 1000.0f, 600.0f);
    scr.scale = 1.0f;
    const AreaId a0 = addArea(scr, 0.0f, 0.0f, 1000.0f, 600.0f, "win.debug_settings");
    const AreaId a1 = splitArea(scr, a0, DIR_VERTICAL, 0.5f, "win.debug_settings");
    Area* p0 = findArea(scr, a0);
    Area* p1 = findArea(scr, a1);
    CHECK_OK(p0 && p1 && p0->inst && p1->inst && p0->inst != p1->inst &&
             p0->inst->refs == 1 && p1->inst->refs == 1,
             "shared space: non-shared 'win.debug_settings' areas get independent instances (refs=1 each)");
    screenShutdown(scr);

    // 共享标记 Space（配置表驱动）：同类型 Area 共用同一实例（refs 计数），全释放后可重建
    static const SpaceType kSharedUnit = { "unit.shared", "shared unit", nullptr, nullptr, nullptr,
                                           nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                           nullptr, nullptr, nullptr, true };
    registerSpace(kSharedUnit);
    Screen scr2;
    scr2.def.id = "unit_shared2";
    scr2.bounds = Rect(0.0f, 0.0f, 1000.0f, 600.0f);
    scr2.scale = 1.0f;
    const AreaId b0 = addArea(scr2, 0.0f, 0.0f, 1000.0f, 600.0f, "unit.shared");
    const AreaId b1 = splitArea(scr2, b0, DIR_VERTICAL, 0.5f, "unit.shared");
    Area* q0 = findArea(scr2, b0);
    Area* q1 = findArea(scr2, b1);
    CHECK_OK(q0 && q1 && q0->inst && q0->inst == q1->inst && q0->inst->shared && q0->inst->refs == 2,
             "shared space: marked-shared type shares one instance (refs=2)");
    screenShutdown(scr2);

    // 全释放后再建 → 走新实例（旧实例 refs 归零已 shutdown 并摘表）
    Screen scr3;
    scr3.def.id = "unit_shared3";
    scr3.bounds = Rect(0.0f, 0.0f, 1000.0f, 600.0f);
    scr3.scale = 1.0f;
    const AreaId c0 = addArea(scr3, 0.0f, 0.0f, 1000.0f, 600.0f, "unit.shared");
    Area* r0 = findArea(scr3, c0);
    CHECK_OK(r0 && r0->inst && r0->inst->shared && r0->inst->refs == 1,
             "shared space: recreated after shutdown refs=1");
    screenShutdown(scr3);
}

TEST_CASE("undo") {
    Counter c;
    undo::UndoStack st(64);
    st.push(std::make_unique<AddCmd>(&c, 5));
    st.push(std::make_unique<AddCmd>(&c, 3));
    c.v = 8;   // 应用层已执行；栈只负责回滚/重放
    CHECK_OK(st.undoDepth() == 2 && !st.canRedo(), "undo: push x2 depth=2");
    CHECK_OK(st.undo() && c.v == 5, "undo: undo -> 5");
    CHECK_OK(st.undo() && c.v == 0, "undo: undo -> 0");
    CHECK_OK(!st.undo(), "undo: empty undo ignored");
    CHECK_OK(st.redoDepth() == 2, "undo: redo depth=2");
    CHECK_OK(st.redo() && c.v == 5, "undo: redo -> 5");
    CHECK_OK(st.redo() && c.v == 8, "undo: redo -> 8");
    CHECK_OK(st.undoDepth() == 2 && !st.canRedo(), "undo: redo exhausted back at top");
    // 新操作截断 redo 分支
    st.undo();
    st.push(std::make_unique<AddCmd>(&c, 1));
    c.v += 1;
    CHECK_OK(!st.canRedo() && st.undoDepth() == 2, "undo: new push clears redo branch");
    // 深度上限
    undo::UndoStack lim(3);
    for (int i = 0; i < 5; ++i) lim.push(std::make_unique<AddCmd>(&c, i));
    CHECK_OK(lim.undoDepth() == 3 && lim.limit() == 3, "undo: limit=3 keeps newest 3");
    // 合并键：相邻同键合并成一条
    Counter m;
    undo::UndoStack ms(64);
    for (int i = 0; i < 4; ++i) ms.push(std::make_unique<AddCmd>(&m, 2, "ratio"));
    m.v = 8;
    CHECK_OK(ms.undoDepth() == 1, "undo: same-key x4 merged -> depth 1");
    CHECK_OK(ms.undo() && m.v == 0, "undo: merged undo jumps back to before drag");
    CHECK_OK(ms.redo() && m.v == 8, "undo: merged redo restores net 8");
    // clear
    ms.clear();
    CHECK_OK(!ms.canUndo() && !ms.canRedo(), "undo: clear -> empty");
}

TEST_CASE("i18n") {
    i18n::setLang("zh_CN");
    const std::string zhTitle = i18n::tr("ime_test.title");
    CHECK_OK(std::strcmp(i18n::lang(), "zh_CN") == 0 && zhTitle.find("IME") != std::string::npos,
                  "i18n: zh_CN title");
    i18n::setLang("en_US");
    const std::string enTitle = i18n::tr("ime_test.title");
    CHECK_OK(std::strcmp(i18n::lang(), "en_US") == 0 && enTitle != zhTitle &&
                  enTitle.find("Chinese") != std::string::npos, "i18n: en_US switches text at runtime");
    // 目标语言缺项 → 回退 zh_CN
    const char* onlyZh = i18n::tr("test.only_zh");
    CHECK_OK(onlyZh && std::strstr(onlyZh, u8"仅中文") != nullptr, "i18n: en_US missing entry falls back to zh_CN");
    // 表里没有的键 → 原样返回 key
    CHECK_OK(std::strcmp(i18n::tr("no.such.key"), "no.such.key") == 0, "i18n: missing key returns key");
    // 未知语言按前缀回退 zh
    i18n::setLang("fr_FR");
    CHECK_OK(std::strcmp(i18n::lang(), "zh_CN") == 0, "i18n: unknown lang falls back zh_CN");
    i18n::setLang("zh_CN");
}
