// AI生成
#pragma once
// ============================================================
// 统一 undo / redo 命令栈（P3.4 · 系统层，进程唯一 service）
//
// 规则：
//   · 命令 = 可逆对象（undo/redo 自反）；push 后自动清 redo 分支；深度上限丢最旧。
//   · 合并键 key() 非空且相邻同键 → 调用栈顶 mergeWith(next) 吸收（拖拽连续调节合并成一条）。
//   · 执行 undo/redo 时先把命令移出栈到局部再调用；若回调内 clear()/push() 改了代次
//     （generation）→ 不再回填对侧栈（防重入破坏栈结构）。
//   · 日志：[undo] push/undo/redo/clear/merge/ignored（自测与验收日志实证）。
//   · Ctrl+Z / Ctrl+Y 键位在 WinHandlers_BusinessConfig 全局档接 svc().undo()/redo()。
// ============================================================
#include <memory>
#include <vector>

namespace ui {
namespace undo {

class Command {
public:
    virtual ~Command() = default;
    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual const char* name() const = 0;
    // 合并键（空串 = 不与相邻命令合并）
    virtual const char* key() const { return ""; }
    // 同键相邻合并：把 next 吸收进本命令返回 true（next 随后销毁）；默认不合并
    virtual bool mergeWith(Command* next) { (void)next; return false; }
};

class UndoStack {
public:
    explicit UndoStack(int limit = 64) : limit_(limit > 0 ? limit : 1) {}
    void setLimit(int limit);                   // 收紧时立即裁最旧
    int limit() const { return limit_; }
    void push(std::unique_ptr<Command> cmd);
    bool undo();
    bool redo();
    void clear();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    int undoDepth() const { return (int)undo_.size(); }
    int redoDepth() const { return (int)redo_.size(); }
    int generation() const { return gen_; }
private:
    std::vector<std::unique_ptr<Command>> undo_;
    std::vector<std::unique_ptr<Command>> redo_;
    int limit_ = 64;
    int gen_ = 0;
};

// 进程唯一命令栈（显式 service，不新增全局散变量）
UndoStack& svc();

} // namespace undo
} // namespace ui