// AI生成
// ============================================================
// 统一 undo / redo 命令栈实现（P3.4）
// ============================================================
#include "UndoStack.h"
#include "../diag/ViolationSystem.h"
#include "../../core/Log.h"
#include <cstring>

namespace ui {
namespace undo {

void UndoStack::setLimit(int limit) {
    limit_ = limit > 0 ? limit : 1;
    while ((int)undo_.size() > limit_) undo_.erase(undo_.begin());
}

void UndoStack::push(std::unique_ptr<Command> cmd) {
    if (!cmd) {
        UI_VIOLATION("UNDO_NULL_CMD", u8"UndoStack::push 传了空命令：push(std::make_unique<你的命令>(...)) 前先判空");
        return;
    }
    // 相邻同键合并（如连续拖比例：只保留一条，undo 回到拖拽前）
    const char* k = cmd->key();
    if (k && k[0] && !undo_.empty()) {
        Command* top = undo_.back().get();
        const char* tk = top ? top->key() : "";
        if (tk && std::strcmp(tk, k) == 0 && top->mergeWith(cmd.get())) {
            redo_.clear();
            gen_++;
            UI_LOG_INFO("[undo] merge key=%s (depth=%d)", k, undoDepth());
            return;
        }
    }
    undo_.push_back(std::move(cmd));
    redo_.clear();                       // 新操作截断 redo 分支
    gen_++;
    while ((int)undo_.size() > limit_) undo_.erase(undo_.begin());
    UI_LOG_INFO("[undo] push %s (depth=%d redo=0)", undo_.back()->name(), undoDepth());
}

bool UndoStack::undo() {
    if (undo_.empty()) {
        UI_LOG_INFO("[undo] undo ignored (empty)");
        return false;
    }
    std::unique_ptr<Command> cmd = std::move(undo_.back());
    undo_.pop_back();
    const int g0 = gen_;
    UI_LOG_INFO("[undo] undo %s (depth=%d)", cmd->name(), undoDepth());
    cmd->undo();
    if (gen_ != g0) {                    // 回调里 clear()/push() 改了栈：命令已执行完，不再回填
        UI_LOG_INFO("[undo] undo %s finished after stack reset (not pushed to redo)", cmd->name());
        return true;
    }
    redo_.push_back(std::move(cmd));
    return true;
}

bool UndoStack::redo() {
    if (redo_.empty()) {
        UI_LOG_INFO("[undo] redo ignored (empty)");
        return false;
    }
    std::unique_ptr<Command> cmd = std::move(redo_.back());
    redo_.pop_back();
    const int g0 = gen_;
    UI_LOG_INFO("[undo] redo %s (depth=%d)", cmd->name(), undoDepth());
    cmd->redo();
    if (gen_ != g0) {
        UI_LOG_INFO("[undo] redo %s finished after stack reset (not pushed to undo)", cmd->name());
        return true;
    }
    undo_.push_back(std::move(cmd));
    while ((int)undo_.size() > limit_) undo_.erase(undo_.begin());
    return true;
}

void UndoStack::clear() {
    const bool any = !undo_.empty() || !redo_.empty();
    undo_.clear();
    redo_.clear();
    gen_++;
    if (any) UI_LOG_INFO("[undo] clear");
}

UndoStack& svc() {
    static UndoStack s;
    return s;
}

} // namespace undo
} // namespace ui