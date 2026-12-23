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
class Input;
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
    // 末尾追加：共享标记 —— true = 共享型 Space（全进程同类型宿主共用同一个 SpaceInstance：一份状态、处处同步）；
    //   false（默认）= 每个宿主 Area 各一份独立实例。共享实例表 / 引用计数归 ScreenShare 系统统一管。
    //   只有被标记共享的 Space 才共享（配置表驱动；改这里一行即可，系统按标记派发）。
    bool  shared = false;
    // 末尾追加：每帧驱动 —— screenUpdate 内、本帧指针派发之后每帧调一次（in = 宿主输入，坐标仍是窗口绝对坐标；
    //   blocked = 悬浮窗层盖住 / 选区域态：此时不投指针事件，只推进自身状态）。内嵌 AppContent 底页这类
    //   需要「每帧 update」的 Space 用（见 SpaceAppContent.cpp）；不需要可留空。
    void  (*tick)(Area&, void*, Input& in, float dt, bool blocked) = nullptr;
};

// 显式 service：进程唯一的 SpaceType 注册表（跨窗共享，见《UI骨架规范》§2）
void registerSpace(const SpaceType& type);
const SpaceType* findSpace(const char* id);
// 长存 Space id 字符串（SpaceType.id 存指针）：生成型 id（如共享窗 "win.<配置id>"）登记前先 intern
const char* internSpaceId(const std::string& id);
std::vector<std::string> listSpaceIds();
void registerBuiltinSpaces();   // 幂等：登记内置 Space（view.3d / props / ime.test）

// 加新 Space 就写这一行（放 registerBuiltinSpaces 里）
#define REGISTER_SPACE(spaceType) ::ui::screen::registerSpace(spaceType)

} // namespace screen
} // namespace ui