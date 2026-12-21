#pragma once
// ============================================================
// 帧率 / 分辨率策略（src/core · 运行时唯一真源 · UI 引擎单引擎版）
//
// 游戏内核删除后（2026-11-17）本文件只剩 UI 引擎自己的一档：
//   设置层  F4「界面 → 渲染」滑条 / 引擎设置窗经回调读写 state()
//   主循环  每帧一次 waitUiFrame（全局节拍，不是每应用各限一次）
//   设备层  按 state().uiCap 决定 glfwSwapInterval / Vulkan present mode
// 值编码：0=无上限 / -1=垂直同步 / 30..120。
// 时间一律 steady_clock 真实时钟，不假设固定帧率。
//
// 历史：曾并行维护「游戏帧数 / 世界激活 / 引擎实测帧率 / 游戏分辨率档」，
// 这些消费点全部属于游戏内核，已随内核一并删除（不留空壳 API）。
// ============================================================

#include "../Assets.h"      // assetPath / readFileUtf8 / writeFileUtf8（档位持久化）
#include "../Log.h"         // UI_LOG_WARN：写盘失败要留痕
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

namespace wx::shared::fps {

inline constexpr int kUnlimited    = 0;
inline constexpr int kVSync        = -1;
inline constexpr int kMinFps       = 30;
inline constexpr int kMaxFps       = 120;
inline constexpr int kFpsStep      = 10;
inline constexpr int kSpecialCount = 2;                 // 无上限 / 垂直同步
inline constexpr int kFpsCount     = (kMaxFps - kMinFps) / kFpsStep + 1;
inline constexpr int kStepCount    = kSpecialCount + kFpsCount;

// 档位索引 -> 值（配置表：加档只改上面的基准值，调用方零改动）
inline constexpr int capOfIndex(int i) {
    if (i <= 0) return kUnlimited;
    if (i == 1) return kVSync;
    int k = i - kSpecialCount;
    if (k < 0) k = 0;
    if (k >= kFpsCount) k = kFpsCount - 1;
    return kMinFps + k * kFpsStep;
}

// 值 -> 最近档位索引（旧配置文件里的非标准值也能落到合法档，不伪装）
inline int indexOfCap(int cap) {
    if (cap == kUnlimited) return 0;
    if (cap == kVSync) return 1;
    int best = kSpecialCount;
    int bestDist = -1;
    for (int i = 0; i < kFpsCount; ++i) {
        const int v = kMinFps + i * kFpsStep;
        const int d = (v > cap) ? (v - cap) : (cap - v);
        if (bestDist < 0 || d < bestDist) { bestDist = d; best = kSpecialCount + i; }
    }
    return best;
}

inline void capLabel(int cap, char* buf, int size) {
    if (size <= 0) return;
    if (cap == kUnlimited)      std::snprintf(buf, (size_t)size, "%s", "无上限");
    else if (cap == kVSync)     std::snprintf(buf, (size_t)size, "%s", "垂直同步");
    else                        std::snprintf(buf, (size_t)size, "%d FPS", cap);
}
inline bool isVSync(int cap) { return cap == kVSync; }

struct State {
    int uiCap = 30;      // UI 帧数默认 30：动画够用，GPU 占用低
};

inline State& state() { static State s; return s; }
inline void setUiCap(int cap) { state().uiCap = cap; }
// P3.8 帧预算单源：按目标帧率派生（毫秒）；无上限 / 垂直同步 = 0（无预算，超支不告警）
inline float uiFrameBudgetMs() {
    const int cap = state().uiCap;
    if (cap <= 0) return 0.0f;
    return 1000.0f / (float)cap;
}

// 主循环每帧一次：数字档按真实时钟等到下一帧时刻；无上限 / 垂直同步
// 不额外 sleep（垂直同步由设备 swapInterval / present mode 负责，避免双重等待）。
inline void waitUiFrame(std::chrono::steady_clock::time_point frameStart) {
    const int cap = state().uiCap;
    if (cap <= 0) return;
    const auto target = frameStart + std::chrono::duration<double>(1.0 / (double)cap);
    const auto now = std::chrono::steady_clock::now();
    if (now < target) std::this_thread::sleep_until(target);
}

// ============================================================
// 实测帧率与帧时（运行时读数单源）
//
// F2/F4 设置窗、主题工作室、运行读数都显示同一份实测值：
//   sampleFrame(frameStart)  每帧开头一次，传本帧起点（steady_clock 真实时钟）
//   measuredFps()            最近一个满 1 秒窗口的实测帧数（整数）
//   measuredFrameMs()        平滑后的单帧耗时（毫秒）
// 不假设固定帧率、不用帧计数推算秒数（规范 §1.5 时间绑真实时钟）；
// 断点/挂起恢复产生的超长间隔（>1s）直接丢弃，不污染读数。
// ============================================================
struct Meter {
    bool started = false;
    std::chrono::steady_clock::time_point windowStart {};
    std::chrono::steady_clock::time_point lastFrame {};
    int    frames  = 0;      // 当前秒窗口内已积累帧数
    int    fps     = 0;      // 最近一个满秒窗口的实测帧率
    double frameMs = 0.0;    // 单帧耗时（指数平滑，毫秒）
};

inline constexpr double kFrameMsAlpha = 0.2;   // 帧时平滑系数（越小越稳、越迟钝）
inline constexpr double kMeterWindowSec = 1.0; // 帧率刷新窗口（真实秒）

inline Meter& meter() { static Meter m; return m; }

inline void sampleFrame(std::chrono::steady_clock::time_point frameStart) {
    Meter& m = meter();
    if (!m.started) {
        m.started = true;
        m.windowStart = frameStart;
        m.lastFrame   = frameStart;
        m.frames      = 0;
        m.fps         = 0;
        return;
    }
    const double dt = std::chrono::duration<double>(frameStart - m.lastFrame).count();
    m.lastFrame = frameStart;
    if (dt > 0.0 && dt <= 1.0)   // 断点 / 挂起恢复：丢弃异常样本
        m.frameMs += kFrameMsAlpha * (dt * 1000.0 - m.frameMs);

    ++m.frames;
    const double elapsed =
        std::chrono::duration<double>(frameStart - m.windowStart).count();
    if (elapsed >= kMeterWindowSec) {
        m.fps = static_cast<int>(static_cast<double>(m.frames) / elapsed + 0.5);
        m.frames = 0;
        m.windowStart = frameStart;
    }
}

inline int    measuredFps()     { return meter().fps; }
inline double measuredFrameMs() { return meter().frameMs; }

} // namespace wx::shared::fps

// ============================================================
// 分辨率策略（src/core · 运行时唯一真源）
//
// 「分辨率」= UI 引擎真实渲染像素：离屏 MSAA FBO 从这个像素数开始光栅化，
// 逻辑布局仍是窗口尺寸（超采样），窗口尺寸只决定显示缩放。
//   下拉选档 -> 本层 resolve 出 UI 像素
//   UI 侧    -> 离屏 FBO 按该像素光栅化
// 不是「按窗口渲染再压缩到目标」：渲染目标从一开始就是目标像素。
// 游戏档（游戏引擎分辨率）随内核删除，只剩 UI 一档。
// ============================================================
namespace wx::shared::quality {

inline constexpr int kLevelCount    = 8;
inline constexpr int kLevelHeight[kLevelCount] = { 0, 360, 480, 720, 1080, 1440, 2160, 4320 };
inline constexpr const char* const kLevelLabel[kLevelCount] = {
    "跟随窗口", "360p", "480p", "720p", "1080p", "2K", "4K", "8K"
};

// 下拉选项表（选项索引 -> 档位）：控件只认「第几项」，档位 / 像素 / 文案
// 全在本层。UI 引擎最低 480p（再低界面文字不可读）；上限到 8K。
// 档位索引保持不变（新档只追加在末尾），旧持久化值不会错位。
inline constexpr int kUiOptionCount = 7;
inline constexpr int kUiOptionLevel[kUiOptionCount] = { 0, 2, 3, 4, 5, 6, 7 };
inline constexpr const char* const kUiOptionLabel[kUiOptionCount] = {
    kLevelLabel[0], kLevelLabel[2], kLevelLabel[3], kLevelLabel[4], kLevelLabel[5], kLevelLabel[6],
    kLevelLabel[7]
};

inline const char* levelLabel(int level) {
    if (level < 0 || level >= kLevelCount) return kLevelLabel[0];
    return kLevelLabel[level];
}

// 档位有效像素高度：跟随窗口档 = 宿主物理高
inline int levelHeight(int level, int hostH) {
    if (level <= 0 || level >= kLevelCount) return hostH > 0 ? hostH : 0;
    return kLevelHeight[level];
}

// 档位 -> 目标像素尺寸（宽度按宿主宽高比派生，保持画面比例）
inline void sizeOfLevel(int level, int hostW, int hostH, int& w, int& h) {
    if (level <= 0 || level >= kLevelCount || hostW <= 0 || hostH <= 0) {
        w = hostW; h = hostH; return;
    }
    h = kLevelHeight[level];
    w = static_cast<int>(static_cast<double>(h) * hostW / hostH + 0.5);
    if (w < 1) w = 1;
}

struct State {
    int uiLevel = 0;   // 界面离屏目标档（默认：跟随窗口）
    int gameLevel = 3; // 游戏画面（3D 世界渲染目标）档：默认 720p（2026-11-28 用户口径）
    int hostW = 0, hostH = 0;   // 宿主客户区物理像素（AppWindow 唯一写入口）
};
inline State& state() { static State s; return s; }

// 选项索引 <-> 档位（下拉控件只认索引；非法值一律落到默认档，不伪装）
inline int uiOptionOfLevel(int level) {
    for (int i = 0; i < kUiOptionCount; ++i) if (kUiOptionLevel[i] == level) return i;
    return 0;   // 跟随窗口
}
inline int uiLevelOfOption(int i) {
    if (i < 0) i = 0;
    if (i >= kUiOptionCount) i = kUiOptionCount - 1;
    return kUiOptionLevel[i];
}

inline int normalizeUiLevel(int level) { return uiLevelOfOption(uiOptionOfLevel(level)); }

// 档位持久化（唯一落盘口）：assets/config/render.txt，两行 key=value。
// 只在用户改档时写（setUiLevel / setGameLevel），启动时 loadFromDisk() 读回 ——
// 「设置其他档，下次加载导入」。文件缺失 = 用代码里的默认值（界面跟随窗口 / 游戏画面 720p）。
inline constexpr const char* kQualityFile = "assets/config/render.txt";

inline void saveToDisk() {
    State& s = state();
    char buf[160];
    std::snprintf(buf, sizeof(buf),
                  "# Vastbox 渲染档位（uilevel = 界面像素档 / gamelevel = 游戏画面像素档）\n"
                  "uilevel=%d\ngamelevel=%d\n", s.uiLevel, s.gameLevel);
    // 写失败必须吭声：磁盘满 / 目录只读 / 路径被占用时，用户改完档位下次启动发现没生效，
    // 日志里却什么都没有，只能靠猜。这里至少留下一条 Warn（不弹窗，设置不该打断操作）。
    if (!ui::writeFileUtf8(ui::assetPath(kQualityFile).c_str(), std::string(buf)))
        UI_LOG_WARN("quality: 档位写盘失败（%s），本次改动只在内存生效", kQualityFile);
}

inline void loadFromDisk() {
    std::string txt;
    if (!ui::readFileUtf8(ui::assetPath(kQualityFile).c_str(), txt) || txt.empty()) return;
    int ui = -1, game = -1;
    size_t pos = 0;
    while (pos < txt.size()) {
        size_t eol = txt.find('\n', pos);
        if (eol == std::string::npos) eol = txt.size();
        std::string line = txt.substr(pos, eol - pos);
        pos = eol + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        int val = std::atoi(line.c_str() + eq + 1);
        if (key == "uilevel")      ui = val;
        else if (key == "gamelevel") game = val;
    }
    State& s = state();
    if (ui >= 0)   s.uiLevel = normalizeUiLevel(ui);
    if (game >= 0) s.gameLevel = normalizeUiLevel(game);
}

inline void setHostSize(int w, int h) {
    State& s = state();
    if (w == s.hostW && h == s.hostH) return;
    s.hostW = w; s.hostH = h;
    s.uiLevel = normalizeUiLevel(s.uiLevel);
    s.gameLevel = normalizeUiLevel(s.gameLevel);
}
inline void setUiLevel(int level) {
    state().uiLevel = normalizeUiLevel(level);
    saveToDisk();
}
inline void setGameLevel(int level) {
    state().gameLevel = normalizeUiLevel(level);
    saveToDisk();
}
inline int uiLevel()   { return state().uiLevel; }
inline int gameLevel() { return state().gameLevel; }

// 预装预载装配（持久化值 -> 运行时单源；宿主尺寸稍后由 setHostSize 补齐）
inline void install(int uiLevel) {
    state().uiLevel = normalizeUiLevel(uiLevel);
}

// 派生出 UI 真实渲染目标尺寸；宿主尺寸变化时先改选项再重算，永不压缩结果
inline void resolve(int& uiW, int& uiH) {
    State& s = state();
    sizeOfLevel(s.uiLevel, s.hostW, s.hostH, uiW, uiH);
}

// 派生出「游戏画面」渲染目标尺寸（3D 世界按这个像素数真实光栅化，UI 不受影响）
inline void resolveGame(int& w, int& h) {
    State& s = state();
    sizeOfLevel(s.gameLevel, s.hostW, s.hostH, w, h);
}

} // namespace wx::shared::quality
