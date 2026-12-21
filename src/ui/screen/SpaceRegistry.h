#pragma once
// ============================================================
// Screen 骨架 · Space 注册表（系统派发：加新东西 = 加表行）
//
// 一个新页面 / 新区域内容类型 = 写 6~9 个回调 + 新建 1 个文件 + 在
// registerBuiltinSpaces() 里加一行 REGISTER_SPACE(kSpaceXxx)。
// 引擎核心不做 if (id == "...") 分派：全部经 findSpace(id) 查表。
// ============================================================
#include "ScreenTypes.h"
#include <string>
#include <vector>

namespace ui {
class RenderDevice;
}

namespace ui {
namespace screen {

struct Area;

// SpaceType：一种 Space（渲染内容）的派发契约（字段顺序同《设计-骨架爆改计划》§3.2；新字段只末尾追加）
struct SpaceType {
    const char* id;                              // 唯一键，如 "view.3d" / "props"
    const char* name;                            // 显示名
    void* (*init)(Area&);                        // 创建私有状态，挂到 Space 实例
    void  (*shutdown)(Area&, void*);
    void  (*render)(Area&, void*, RenderDevice*); // 只画 area.content 内；裁剪由系统设好，不写裁剪
    bool  (*click)(Area&, void*, const PointerEvent&);
    void  (*hover)(Area&, void*, const PointerEvent&);   // phase = Enter / Move / Leave（成对）
    bool  (*wheel)(Area&, void*, const PointerEvent&);
    void  (*drag)(Area&, void*, const PointerEvent&);
    void  (*release)(Area&, void*, const PointerEvent&);
    void  (*collectText)(Area&, void*, std::string&);
    // 末尾追加：键盘焦点链通知（true = 获得焦点 / false = 失去焦点）；不需要可留空
    void  (*focus)(Area&, void*, bool focused) = nullptr;
    // 末尾追加（P3.1）：键盘焦点链 —— 收集本 Space 可聚焦控件（rect = 屏幕绝对逻辑坐标，可留空 = 无可聚焦控件）
    void  (*collectFocus)(Area&, void*, std::vector<FocusEntry>& out) = nullptr;
    // 末尾追加（P3.1）：键盘焦点链 —— Enter/Space 激活指定控件（返回 true = 已处理）；不需要可留空
    bool  (*focusActivate)(Area&, void*, const char* id) = nullptr;
};

// 显式 service：进程唯一的 SpaceType 注册表（跨窗共享，见《UI骨架规范》§2）
void registerSpace(const SpaceType& type);
const SpaceType* findSpace(const char* id);
std::vector<std::string> listSpaceIds();
void registerBuiltinSpaces();   // 幂等：登记内置 Space（view.3d / props / text.test）

// 加新 Space 就写这一行（放 registerBuiltinSpaces 里）
#define REGISTER_SPACE(spaceType) ::ui::screen::registerSpace(spaceType)

} // namespace screen
} // namespace ui