// AI生成
// ============================================================
// Screen 布局操作的撤销/重做包装实现（P3.4）
// 命令类全在本文件匿名命名空间；对外只暴露 undoXxx 包装函数。
// ============================================================
#include "ScreenUndo.h"
#include "../undo/UndoStack.h"
#include "../win/UiEngineContext.h"   // appEmbedded()：嵌入子窗（模拟底）不碰宿主那份全局撤销栈
#include "../../core/Log.h"
#include <memory>
#include <string>
#include <utility>

namespace ui {
namespace screen {
namespace {

// 最大化切换：命令自反（undo/redo 都调 maximizeArea 切换一次）
class ScreenMaxCmd : public undo::Command {
public:
    ScreenMaxCmd(Screen* scr, AreaId id) : scr_(scr), id_(id) {}
    void undo() override { toggle(); }
    void redo() override { toggle(); }
    const char* name() const override { return "screen.maximize"; }
private:
    void toggle() {
        maximizeArea(*scr_, id_);
        UI_LOG_INFO("[screen] maximize toggle area=%d -> max=%d", id_, scr_->maximized);
    }
    Screen* scr_;
    AreaId  id_;
};

// 分割比例：记录前后值，undo/redo 直接写回
class ScreenRatioCmd : public undo::Command {
public:
    ScreenRatioCmd(Screen* scr, int splitId, float before, float after)
        : scr_(scr), splitId_(splitId), before_(before), after_(after) {}
    void undo() override { set(before_); }
    void redo() override { set(after_); }
    const char* name() const override { return "screen.ratio"; }
    // P3.4 复检：合并键实现（同一分割线连续调节合并成一条：保留最初 before 与最终 after）
    const char* key() const override { return "screen.ratio"; }
    bool mergeWith(Command* next) override {
        ScreenRatioCmd* o = dynamic_cast<ScreenRatioCmd*>(next);
        if (!o || o->splitId_ != splitId_) return false;
        after_ = o->after_;
        return true;
    }
private:
    void set(float r) {
        setSplitRatio(*scr_, splitId_, r);
        UI_LOG_INFO("[screen] split ratio id=%d -> %.3f", splitId_, r);
    }
    Screen* scr_;
    int     splitId_;
    float   before_, after_;
};

// 拆分：undo = 合并掉新建 Area；redo = 在原目标上重新拆分（新 id 回填 created_）
class ScreenSplitCmd : public undo::Command {
public:
    ScreenSplitCmd(Screen* scr, AreaId target, int dir, float ratio, std::string type, AreaId created)
        : scr_(scr), target_(target), dir_(dir), ratio_(ratio), type_(std::move(type)), created_(created) {}
    void undo() override {
        if (!findArea(*scr_, created_)) {
            UI_LOG_INFO("[screen] undo split: area %d gone, skipped", created_);
            return;
        }
        mergeArea(*scr_, created_);
    }
    void redo() override {
        created_ = splitArea(*scr_, target_, dir_, ratio_, type_.c_str());
        UI_LOG_INFO("[screen] redo split target=%d -> area=%d", target_, created_);
    }
    const char* name() const override { return "screen.split"; }
private:
    Screen*     scr_;
    AreaId      target_;
    int         dir_;
    float       ratio_;
    std::string type_;
    AreaId      created_;
};

// 合并快照：存前后整份 ScreenDef + maximized；undo/redo 用 applyScreenDef 整体重建
class ScreenLayoutCmd : public undo::Command {
public:
    ScreenLayoutCmd(Screen* scr, const ScreenDef& before, int beforeMax,
                    const ScreenDef& after, int afterMax)
        : scr_(scr), before_(before), beforeMax_(beforeMax), after_(after), afterMax_(afterMax) {}
    void undo() override { applyScreenDef(*scr_, before_, beforeMax_); }
    void redo() override { applyScreenDef(*scr_, after_, afterMax_); }
    const char* name() const override { return "screen.merge(snapshot)"; }
private:
    Screen*   scr_;
    ScreenDef before_;
    int       beforeMax_;
    ScreenDef after_;
    int       afterMax_;
};

} // namespace

void undoMaximize(Screen& scr, AreaId id) {
    if (!findArea(scr, id)) return;
    maximizeArea(scr, id);
    undo::svc().push(std::make_unique<ScreenMaxCmd>(&scr, id));
    UI_LOG_INFO("[screen] op maximize area=%d -> max=%d", id, scr.maximized);
}

bool undoMerge(Screen& scr, AreaId id) {
    const ScreenDef before = scr.def;
    const int beforeMax = scr.maximized;
    if (!mergeArea(scr, id)) return false;
    const ScreenDef after = scr.def;
    const int afterMax = scr.maximized;
    undo::svc().clear();          // 快照重建会销毁旧 Space 实例 → 先清掉可能引用它们的命令
    undo::svc().push(std::make_unique<ScreenLayoutCmd>(&scr, before, beforeMax, after, afterMax));
    return true;
}

AreaId undoSplit(Screen& scr, AreaId target, int dir, float ratio, const char* spaceType) {
    const std::string type = spaceType ? spaceType : "";
    const AreaId created = splitArea(scr, target, dir, ratio, type.c_str());
    if (created == kAreaNone) return kAreaNone;
    undo::svc().push(std::make_unique<ScreenSplitCmd>(&scr, target, dir, ratio, type, created));
    UI_LOG_INFO("[screen] op split target=%d -> area=%d (%s)", target, created, type.c_str());
    return created;
}

bool undoSetSplitRatio(Screen& scr, int splitId, float ratio) {
    float before = 0.0f;
    bool found = false;
    for (const SplitDef& s : scr.def.splits) {
        if (s.id == splitId) { before = s.ratio; found = true; break; }
    }
    if (!found) return false;
    if (!setSplitRatio(scr, splitId, ratio)) return false;
    float after = before;
    for (const SplitDef& s : scr.def.splits) {
        if (s.id == splitId) { after = s.ratio; break; }
    }
    if (after == before) return false;
    undo::svc().push(std::make_unique<ScreenRatioCmd>(&scr, splitId, before, after));
    UI_LOG_INFO("[screen] op split ratio id=%d %.3f -> %.3f", splitId, before, after);
    return true;
}

void clearUndo() {
    // 系统护栏：嵌入子窗（「模拟底」）的宿主销毁不清全局撤销栈——那是真窗口那份的
    if (appEmbedded()) return;
    undo::svc().clear();
}

// 右键菜单·合并一侧：快照撤销（applyScreenDef 重建；push 前清栈，同 undoMerge 口径）
bool undoMergeSide(Screen& scr, int splitId, bool absorbSecond) {
    const ScreenDef before = scr.def;
    const int beforeMax = scr.maximized;
    if (!screenMergeSide(scr, splitId, absorbSecond)) return false;
    const ScreenDef after = scr.def;
    undo::svc().clear();
    undo::svc().push(std::make_unique<ScreenLayoutCmd>(&scr, before, beforeMax, after, scr.maximized));
    return true;
}

// 右键菜单·互换两侧：快照撤销
bool undoSwapSplitSides(Screen& scr, int splitId) {
    const ScreenDef before = scr.def;
    const int beforeMax = scr.maximized;
    if (!screenSwapSplitSides(scr, splitId)) return false;
    const ScreenDef after = scr.def;
    undo::svc().clear();
    undo::svc().push(std::make_unique<ScreenLayoutCmd>(&scr, before, beforeMax, after, scr.maximized));
    return true;
}

} // namespace screen
} // namespace ui