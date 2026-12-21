#pragma once
// AI生成
// ============================================================
// 全局脚本层（Lua 5.4）—— 三级权重
//
//   层级     权重   能力
//   player   1      只读、toast、切主题索引
//   mod      2      只读、toast、注册窗口/开窗/页面、切主题索引
//   core     3      开关悬浮窗、io/os
//
// 三级各用一个独立 lua_State：互看不到对方的全局变量，越权只在自己的
// state 里被拒（记 warn），不可能拿到其他层级的句柄。
//
// 事件按权重派发：core 先、mod 中、player 后；core 处理器 return false
// 是否决（mod/player 不再收到），mod 处理器 return false 是否决 player。
//
// 目录（<exe>/scripts 下）：
//   scripts/*.lua          → core（沿用旧位置）
//   scripts/core/*.lua     → core
//   scripts/mod/*.lua      → mod
//   scripts/player/*.lua   → player
//
// Lua API：
//   log(fmt, ...)
//   on(event, fn) / emit(event, ...)
//   ui.toast(text) / ui.floatText(...)
//   ui.theme.set(index) / ui.theme.count() / ui.theme.name()
//   ui.window.open(configId) / ui.window.register(id, config)
//   ui.page(pageId) / ui.warning(title, msg)
//   ui.pickFiles / pickCount / pickPath（可视化多选）
//   fs.*（工程内文件读取与修改）、store.*（模组长期数据）
//   ticker.every / after / cancel / now / dt（引擎节拍）
//   mods.enabled / mods.effect（模组自查）
//
// Plume-UI 移植：world.* / sky.* / skybox.* / shade.* / clouds.* / daytime.* /
// player.* / inv.* / 方块钩子 / 区块生成钩子随体素世界一并剥离。
// 事件：tick(dt)

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct lua_State;
namespace core { struct Beat; }   // 引擎节拍反馈（定义见 core/Ticker.h）

namespace vx {

enum class LuaTier : int {
    Player = 1,   // 玩家层级
    Mod    = 2,   // 模组层级
    Core   = 3,   // 游戏开发核心层级
};

// Lua 窗口注册信息（ui.window.register 的参数，通过回调传给 UI 层）
struct LuaWindowRegisterInfo {
    std::string id;
    std::string title;
    float w = 400.0f, h = 300.0f;
    float minW = 200.0f, minH = 150.0f;
    std::vector<std::string> flags;   // flags 字符串数组（"draggable" 等）
    int layer = -1;                   // LayerId；-1 = 未指定，由注册者层级兜底（mod→底层级 / core→软件层级）
    int closePolicy = 0;              // ClosePolicy（默认 CLOSE_BUTTON_ONLY）
    std::string pageId;               // 页面表文件名（空 = 用 id）
    int tier = 3;                     // 注册者层级（3=core, 2=mod, 1=player）
};

class LuaHost {
public:
    ~LuaHost();

    bool init(std::string& err);
    void bindUi(std::function<int(const char*)> openWindow,
                std::function<int(const char*, const char*)> warning);
    // 运行时页面：打开 ui_page 窗 + 把元素 onClick 事件名派发给两级脚本
    void bindUiPage(std::function<void(const char*)> openPage);
    // Lua 窗口注册：ui.window.register(id, config) 通过回调转发给 UI 层
    void bindLuaWindowRegister(std::function<bool(const LuaWindowRegisterInfo&)> registerFunc);
    bool registerLuaWindow(const LuaWindowRegisterInfo& info);
    // （2026-12-14 收编）`ui.toast(text)` 直接调引擎的唯一提示出口 `ui::showToast`，
    // 不再经过宿主回调转发 —— 这条链上不存第二份实现。

    int loadTiers(const std::string& baseDir, std::string& err);
    static std::string resolveScriptDir();

    void shutdown();
    bool ready() const { return core_.L != nullptr; }

    void emitTick(double dt);
    void emitBlock(const char* event, int64_t x, int y, int64_t z, uint8_t type);

    int  openUiWindow(const char* configId);
    int  openUiWarning(const char* title, const char* msg);
    int  openUiPage(const char* pageId);

    // ---- 引擎节拍（core::ticker()，全局唯一计数）的脚本入口 ----
    // 脚本只登记意图，计时与派发都在引擎里（每帧 core::pump）：
    //   ticker.every(sec, fn) → id    每 sec 秒跑一次 fn(dt)
    //   ticker.after(sec, fn) → id    sec 秒后跑一次，自动注销
    //   ticker.cancel(id)
    int  scheduleBeat(lua_State* L, double sec, int fnRef, bool once);
    void cancelBeat(unsigned id);
    void clearBeats();                      // 宿主销毁时把所有脚本节拍摘干净
    // core::Ticker 回调（定义在 cpp，能访问私有 BeatJob）
    static double beatThunk(void* user, const core::Beat& b);
    void emitPageEvent(const char* event, int sourceTier = 3);   // 事件权限分级：sourceTier 决定接收范围
    bool isCoreState(lua_State* L) const { return L == core_.L; }
    bool isModState(lua_State* L) const { return L == mod_.L; }
    bool isCoreOrMod(lua_State* L) const { return L == core_.L || L == mod_.L; }

private:
    // ---- 脚本预算与自愈阈值：取值只此一处，逻辑里不许再写裸数 ----
    static constexpr double kTickBudgetMs    = 2.0;   // 每帧 Lua tick 的总预算（毫秒），三层共用
    static constexpr int    kErrStreakLimit  = 3;     // 同一事件连续出错几次 → 本层该事件停用
    static constexpr int    kOverrunLogEvery = 60;    // 超预算日志节流：每 N 次只说一句

    struct TierState {
        lua_State* L = nullptr;
        LuaTier tier = LuaTier::Core;
        // 同一个事件连续出错 kErrStreakLimit 次 → 本层该事件停用
        //（别让一个坏模组每帧刷日志 + 烧 CPU）
        std::unordered_map<std::string, int> errStreak;
        std::unordered_set<std::string> disabled;
    };

    void registerCommon(TierState& st);
    void registerCoreOnly(TierState& st);
    int  loadTierDir(TierState& st, const std::string& dir);
    bool callEvent(TierState& st, const char* event, int nargs, const int64_t* args,
                   const std::chrono::steady_clock::time_point* deadline = nullptr);
    bool callNumberEvent(TierState& st, const char* event, int nargs, const double* args,
                         const std::chrono::steady_clock::time_point* deadline = nullptr);
    // 出错计数 / 停用判定（callEvent 与 callNumberEvent 共用）
    bool tierDisabled(TierState& st, const char* event) const;
    void noteTierError(TierState& st, const char* event, const char* msg);
    void noteTierOk(TierState& st, const char* event);
    void emitAll(const char* event, int nargs, const int64_t* args);
    int    writeCellsFrame_ = 0;   // 世界已剥离，保留字段兼容 emitTick 重置（不使用）
    int overrunStreak_ = 0;   // 连续超预算次数，只用于日志节流

    TierState core_;
    TierState mod_;
    TierState player_;

    // 脚本节拍任务：id 就是 core::Ticker 的票号；ref 是回调函数的注册表引用。
    // 用指针是因为 Ticker 的 user 要在注册时给定，而票号/回执要在之后才拿到。
    struct BeatJob {
        LuaHost*   host = nullptr;
        lua_State* L = nullptr;
        int        ref = -1;
        bool       once = false;
        unsigned   id = 0;
    };
    std::unordered_map<unsigned, BeatJob*> beatJobs_;

    std::function<int(const char*)> openWindow_;
    std::function<int(const char*, const char*)> warning_;
    std::function<void(const char*)> openPage_;
    std::function<bool(const LuaWindowRegisterInfo&)> registerLuaWindow_;
};

} // namespace vx