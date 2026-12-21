// AI生成
// ============================================================
// UI 引擎主循环（游戏内核已删，2026-11-17）
//
// 架构：一个 AppWindow = 一个完整独立 UI 应用（含分离的悬浮窗栈）。
// 默认创建 1 个应用窗口；F4 开关设置窗、X/Esc 关闭单个应用、全部关闭 = 退出程序。
//
// ★主子级应用窗口：
//   - 调试面板「扩展应用窗口」→ 子窗口请求（NewAppRequest）：
//     绑定父级（父关子关）+ 480x320 + "test" 内容 + 禁悬浮窗
//   - 子窗口默认渲染位置 = 父窗口屏幕位置 + 级联偏移；
//     请求可显式指定 x/y（渲染位置）与 w/h（窗口大小）
//   - 父子关系跨重启保持：快照重建按 parentIdx 下标重绑
//
// 全局动作（帧末统一处理，遍历中不修改容器——规范铁律）：
//   后端切换（快照重建）：全部应用打快照 → 销毁 → 按快照数重建
//     （悬浮窗栈整体迁移，不丢布局；内容/父子/许可全保持；当前无按键触发，
//      命令行 --vk/--gl 仍可指定后端）
//   画质变更：帧边界只改设备离屏光栅尺寸，不重启窗口、不动快照
//   F4（GLFW 293）/扩展按钮新应用窗口：帧末按请求参数创建
// ============================================================
#include "app/AppWindow.h"
#include "app/AppContent.h"
#include "app/AppFwd.h"
#include "render/ThreadScheduler.h"
#include "config/FpsQualityApi.hpp"   // 帧率单源（UI 主循环节拍）
#include "core/Log.h"
#include "core/Ticker.h"   // 引擎节拍（全局唯一计数，主循环每帧 pump 一次）
#include "core/CrashReporter.h"
#include "core/Version.h"   // 引擎版本号（版本标记唯一源）
#include "ui/win/WinHandlers.h"   // gset::persist::flush（退出前把设置落盘）
#include "ui/screen/Screen.h"   // P2.3：--screenshared / --screensplit / --screenmergeafter 验证入口
#include "ui/screen/ScreenFloatWin.h"   // P2.3：--floatsplit 悬浮窗分支拆分验证入口
#include "ui/focus/FocusManager.h"   // P3.1：--focustest 统一焦点链验证入口
#include "ui/tip/TipSystem.h"        // P3.3：--tiptest tooltip/光标 自测入口
#include "ui/undo/UndoStack.h"       // P3.4：--undotest 撤销/重做 自测入口
#include "ui/screen/ScreenUndo.h"    // P3.4：布局撤销包装（undoMaximize/undoMerge/undoSplit/undoSetSplitRatio）
#include "ui/i18n/I18n.h"            // P3.5：--i18ntest 多语言自测入口
#include "ui/Font.h"                 // P3.5：--i18ntest 字体回退链探针（lookupGlyph/fallbackForGlyph）
#include "ui/diag/ViolationSystem.h" // 运行期违规自检：--violationtest 自测入口

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using namespace ui;

static const char* backendName(Backend b) {
    return b == Backend::OpenGL ? "OpenGL" : "Vulkan";
}

// ============================================================
// 启动参数：命令行选项的单一映射表。主循环各段只读这里，不再各自翻 argv。
// ============================================================
struct Cli {
    Backend backend = Backend::OpenGL;
    int initialApps = 1;            // --apps N：初始应用窗口数（默认 1）
    int threadModeInit = -1;        // --threads N：0-3；-1 = 未指定，沿用默认单线程
    std::string openWin;            // --open <configId>：启动即打开的悬浮窗（如 theme_studio）
    int forceW = 0, forceH = 0;     // --winsize WxH：启动后强制窗口逻辑尺寸（走完整适配链）
    std::string shotTag;            // --shot <tag>：延时后首窗口帧缓冲直读落盘 shot-<tag>.png，
                                    // 替代系统级 CopyFromScreen——无任务栏/遮挡/DPI 噪声
    double shotDelay = 5.0;         // --shotdelay N：拍照延时秒（等动画/烘焙稳定）
    double switchAfter = -1.0;      // --switchafter S:mode1[:mode2...]：S 秒后按序切换到 mode1、
                                    // 再 S 秒 mode2…模拟用户在主题工作室下拉切换
    std::vector<int> switchModes;   // 切换目标模式序列
    int frameModeInit = 0;          // --framemode 0/1：建窗初始边框形态
    double frameToggleAfter = -1.0; // --frametoggleafter S：S 秒后翻转首应用 frameMode，
                                    // 与「窗口卡复选框」逐位同源（验证运行期装饰切换链路）
    double fsAfter = -1.0;          // --fsafter S：S 秒后首应用 toggleFullscreen
    std::string contentCli;         // --content <name>：启动后自动切内容页
    double contentAfter = 1.5;      // --contentafter S：切页延时（等首帧/字体图集就绪）
    // --backendswitchafter S：S 秒后请求切渲染后端（等价于 F4「渲染后端」下拉选另一项）。
    // 存在的意义：切后端是「快照重建」链路，只能整体重建才能验；没有这条入口就只能靠人手点。
    double backendSwitchAfter = -1.0;
    bool hideBarCli = false;        // --hidebar：预置「全屏隐藏顶部 UI」开关
    bool screenSharedCli = false;   // --screenshared：启动即打开 Screen 共享模式（验证入口：悬浮窗与底共用 Space 实例）
    double screenSplitAfter = -1.0; // --screensplit S：S 秒后对主 Screen 的 area0 执行一次 splitArea（验证共享分支自动绑定）
    double screenMergeAfter = -1.0; // --screenmergeafter S：S 秒后把主 Screen 最后一个 Area 合并回去（验证合并维护宿主登记/引用计数）
    double floatSplitAfter = -1.0;  // --floatsplit S：S 秒后对悬浮窗共享窗口内部分支执行一次 splitArea（验证悬浮窗分支自动绑定）
    double focusTestAfter = -1.0;   // --focustest S：S 秒后跑统一焦点链脚本（Tab 前进/反向 + Enter 激活切换，验证 P3.1）
    double focusDiagAfter = -1.0;   // --focusdiag S：S 秒后补诊断分支（旧悬浮窗整窗 bringToFront 激活 + Area 合并后焦点项消失自动清焦点）
    double imeTestAfter = -1.0;     // --imetest S：S 秒后跑 IME 中文输入自测（组合 / 提交 / 取消 三路，验证 P3.2）
    // ---- P3.3 ~ P3.8 自测入口（逐项日志实证，配 --content screen_demo / main 使用见检查方案 §3）----
    double tipTestAfter = -1.0;     // --tiptest S：tooltip 延时显示 / 边界翻转 / 光标形状枚举
    double undoTestAfter = -1.0;    // --undotest S：布局撤销/重做 + 栈空/上限/合并快照（需 --content screen_demo）
    double i18nTestAfter = -1.0;    // --i18ntest S：多语言切换/缺省回退 + 字体回退链命中
    double dpiTestAfter = -1.0;     // --dpitest S：DPI 变化 + 安全区 inset 参与布局
    double lifeTestAfter = -1.0;    // --lifetest S：生命周期 Pause/Resume/LowMemory/ConfigChanged/Back
    double perfTestAfter = -1.0;    // --perftest S：超预算分项告警 + 无超支零噪声
    double violationTestAfter = -1.0; // --violationtest S：运行期违规自检逐类触发（日志 + 屏幕红条 + F2 违规页）
};

// 解析命令行。所有开关集中在这里，主循环不再出现 argv 下标。
static Cli parseCli(int argc, char** argv) {
    Cli cli;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--vk" || a == "--vulkan") cli.backend = Backend::Vulkan;
        if (a == "--gl" || a == "--opengl") cli.backend = Backend::OpenGL;
        if (a == "--apps" && i + 1 < argc) cli.initialApps = std::max(1, atoi(argv[++i]));
        if (a == "--threads" && i + 1 < argc) cli.threadModeInit = atoi(argv[++i]);
        if (a == "--framemode" && i + 1 < argc) cli.frameModeInit = atoi(argv[++i]) != 0 ? 1 : 0;
        if (a == "--frametoggleafter" && i + 1 < argc) {
            double d = atof(argv[++i]);
            if (d > 0.0) cli.frameToggleAfter = d;
        }
        if (a == "--fsafter" && i + 1 < argc) {
            double d = atof(argv[++i]);
            if (d > 0.0) cli.fsAfter = d;
        }
        if (a == "--hidebar") cli.hideBarCli = true;
        if (a == "--screenshared") cli.screenSharedCli = true;
        if (a == "--screensplit" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.screenSplitAfter = d; }
        if (a == "--screenmergeafter" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.screenMergeAfter = d; }
        if (a == "--floatsplit" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.floatSplitAfter = d; }
        if (a == "--focustest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.focusTestAfter = d; }
        if (a == "--focusdiag" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.focusDiagAfter = d; }
        if (a == "--imetest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.imeTestAfter = d; }
        if (a == "--tiptest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.tipTestAfter = d; }
        if (a == "--undotest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.undoTestAfter = d; }
        if (a == "--i18ntest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.i18nTestAfter = d; }
        if (a == "--violationtest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.violationTestAfter = d; }
        if (a == "--dpitest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.dpiTestAfter = d; }
        if (a == "--lifetest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.lifeTestAfter = d; }
        if (a == "--perftest" && i + 1 < argc) { double d = atof(argv[++i]); if (d > 0.0) cli.perfTestAfter = d; }
        if (a == "--open" && i + 1 < argc) cli.openWin = argv[++i];
        if (a == "--shot" && i + 1 < argc) cli.shotTag = argv[++i];
        // --content <name> / --contentafter S：启动后自动切到指定内容页
        // （测试入口：等价于点界面进页，走同一条 requestContentSwitch 链）
        if (a == "--content" && i + 1 < argc) cli.contentCli = argv[++i];
        if (a == "--contentafter" && i + 1 < argc) {
            double d = atof(argv[++i]);
            if (d >= 0.0) cli.contentAfter = d;
        }
        if (a == "--backendswitchafter" && i + 1 < argc) {
            double d = atof(argv[++i]);
            if (d > 0.0) cli.backendSwitchAfter = d;
        }
        if (a == "--shotdelay" && i + 1 < argc) {
            double d = atof(argv[++i]);
            if (d >= 0.0) cli.shotDelay = d;
        }
        if (a == "--switchafter" && i + 1 < argc) {
            // 格式 S:mode1[:mode2...]（如 5:1:0 = 5秒切双线程、再5秒回单线程）
            std::string s = argv[++i];
            size_t c = s.find(':');
            if (c != std::string::npos) {
                double d = atof(s.substr(0, c).c_str());
                if (d > 0.0) {
                    cli.switchAfter = d;
                    std::string rest = s.substr(c + 1);
                    size_t p = 0;
                    while (p != std::string::npos) {
                        size_t q = rest.find(':', p);
                        std::string m = (q == std::string::npos) ? rest.substr(p) : rest.substr(p, q - p);
                        if (!m.empty()) cli.switchModes.push_back(atoi(m.c_str()));
                        p = (q == std::string::npos) ? q : q + 1;
                    }
                }
            }
        }
        if (a == "--winsize" && i + 1 < argc) {
            // 格式 WxH（如 960x540）：解析失败忽略（保持创建尺寸）
            std::string s = argv[++i];
            size_t p = s.find('x');
            if (p != std::string::npos) {
                int w = atoi(s.substr(0, p).c_str());
                int h = atoi(s.substr(p + 1).c_str());
                if (w > 0 && h > 0) { cli.forceW = w; cli.forceH = h; }
            }
        }
    }
    return cli;
}

// 创建应用组：--apps 指定 / 快照数恢复（保序），默认 1 个。
// 快照恢复全属性沿用：尺寸/标题/内容处理器/悬浮窗许可；
// 父子关系按 parentIdx（快照数组内下标）重绑——先父后子，父重建后拿到新 id，
// 子的 parentId 即指向新实例（链不断）。
static bool createAppGroup(std::vector<AppSnapshot>& snapshots, const Cli& cli,
                           Backend backend, int frameMode, std::vector<AppWindow*>& outApps) {
    int n = (int)snapshots.size() > 0 ? (int)snapshots.size() : cli.initialApps;
    const bool fromSnapshots = !snapshots.empty();   // 快照轮次：--threads 不覆盖用户配置
    for (int i = 0; i < n; i++) {
        AppSnapshot* snap = (i < (int)snapshots.size() && snapshots[i].valid)
                                ? &snapshots[i] : nullptr;
        int w = snap ? snap->winW : 1280;
        int h = snap ? snap->winH : 720;
        // 标题：快照沿用（子窗口「子窗 #x」等命名保持）；空则默认生成。
        // 后端切换后：标题里的旧后端名替换为新后端名——否则切换成功
        // 但标题仍显示旧后端，用户无法感知切换（子串替换只动首个；
        // 业务自定义标题不含后端名则零影响）
        std::string title;
        if (snap && !snap->title.empty()) {
            title = snap->title;
            for (const char* nm : { "OpenGL", "Vulkan" }) {
                size_t p = title.find(nm);
                if (p != std::string::npos) {
                    title.replace(p, std::strlen(nm), backendName(cli.backend));
                    break;
                }
            }
        } else {
            title = std::string("Plume-UI - ") + backendName(cli.backend);
            if (n > 1) title += " #" + std::to_string(i + 1);
        }
        // 默认内容 = kDefaultAppContent（当前启动页 "start"，单源定义于
        // AppContent.cpp）；快照轮次沿用用户切换后的内容
        const char* content = snap ? snap->content.c_str() : kDefaultAppContent;
        bool allowWin = snap ? snap->allowSuspendWindows : true;
        // 父 id 重绑：parentIdx 指向本轮已重建完成的更早应用
        int parentId = (snap && snap->parentIdx >= 0 &&
                        snap->parentIdx < (int)outApps.size())
                           ? outApps[snap->parentIdx]->id() : -1;
        AppWindow* app = AppManager::createApp(w, h, title.c_str(), cli.backend, snap,
                                               content, parentId, allowWin, frameMode);
        if (!app) {
            UI_LOG_ERROR("app create failed");
            AppManager::destroyAll();
            Window::terminateGLFW();
            return 1;
        }
        // 多应用级联摆放（首个居默认位置，后续错位避免完全重叠）
        if (i > 0) app->setWindowPos(80 + 40 * i, 80 + 40 * i);
        outApps.push_back(app);
    }
    return true;
}

// 首轮启动动作：--open / --winsize / --hidebar（快照轮次不重复，窗口已恢复）。
static void applyStartupCli(Cli& cli, bool fromSnapshots) {
    // --open <configId>：首轮启动即打开指定悬浮窗（验证入口：截图/
    // 自动化测试免人工点击；快照轮次不重复——快照里窗口已恢复）
    if (!cli.openWin.empty() && !fromSnapshots && AppManager::first()) {
        AppManager::setCurrent(AppManager::first());
        AppManager::first()->winMgr.openWindow(cli.openWin.c_str());
    }
    cli.openWin.clear();

    // --winsize WxH：首轮强制窗口逻辑尺寸（模拟用户拖拽 resize：
    // framebufferSize 回调驱动设备 resize/渲染缩放/字体重烘焙全链
    // ——多线程模式下该链路的录制时序即「随窗口大小字体偏差」
    // 的疑点验证入口）
    if (cli.forceW > 0 && cli.forceH > 0 && !fromSnapshots && AppManager::first()) {
        AppManager::first()->window().setSize(cli.forceW, cli.forceH);
        UI_LOG_INFO("winsize: forced %dx%d", cli.forceW, cli.forceH);
    }

    // --hidebar：预置「全屏（F11）隐藏顶部 UI」开关（与「其他页开关」同源字段，
    // 仅首轮置位；验证入口——配合 --fsafter 截图核对顶栏确已让位）
    if (cli.hideBarCli && !fromSnapshots && AppManager::first())
        AppManager::first()->ctx.fullscreenHideBar = true;
}

// ---- 重建完成：线程模式对齐 + 恢复渲染线程 ----
// 命令行 --threads N：首轮强制指定（快照轮次沿用快照恢复值，用户运行期经主题
// 工作室所改配置优先）；随后与 RenderThread 当前模式对齐生效。后端切换的 pause
// 自帧末结构段保持至此（销毁全部→重建期间渲染线程挂起，设备/GL 上下文操作全在
// 主线程）；常规启动轮次 resume 为无害空操作。
static void alignThreadMode(const Cli& cli, bool fromSnapshots, Backend backend) {
    ThreadScheduler& rt = ThreadScheduler::get();
    // ---- 后端多线程许可对齐（OpenGL 强制单线程）----
    // OpenGL 内核不支持多线程（GL "上下文跨线程不安全），切后端
    // 后必须立即设置许可：GL→false（若当前多线程会自动切回单线程）；
    // VK→true（允许多线程，用户可经主题工作室下拉启用）
    rt.setMultithreadAllowed(cli.backend == Backend::Vulkan);
    if (cli.threadModeInit >= 0 && !fromSnapshots && AppManager::first())
        AppManager::first()->ctx.threadMode = cli.threadModeInit;
    int want = AppManager::first() ? AppManager::first()->ctx.threadMode : 0;
    if (want != rt.mode()) {
        glfwMakeContextCurrent(nullptr);   // 主线程让出 GL（同帧末切换语义）
        rt.configure(want);
    }
    rt.resume();
}

// 命令行定时动作的进度（--shot / --backendswitchafter / --content / --switchafter /
// --frametoggleafter / --fsafter）：同一套「到点做一次」语义只写一份。
struct CliTimer {
    std::chrono::steady_clock::time_point start;
    bool shotDone = false;          // 单次拍照（--shot：延时到达后下一帧 present 内消费）
    bool contentDone = false;       // --content 单次切页（跨重建只触发一次）
    // 切后端是「整套重建」：外循环会重进一遍，这里的 done 标记必须跨轮保留，
    // 否则每轮都会再触发一次 → OpenGL/Vulkan 反复互切（踩过）。
    bool backendSwitchDone = false;
    bool frameToggled = false;      // --frametoggleafter 全进程只触发一次
    bool fsToggled = false;         // --fsafter 全进程只触发一次
    bool screenSplitDone = false;   // --screensplit 全进程只触发一次
    bool screenMergeDone = false;   // --screenmergeafter 全进程只触发一次
    bool floatSplitDone = false;    // --floatsplit 全进程只触发一次
    bool focusTestDone = false;     // --focustest 全进程只触发一次
    bool focusDiagDone = false;     // --focusdiag 全进程只触发一次
    int switchIdx = 0;              // --switchafter 已切到的序号（同一时间轴编排）
    // ---- P3.2 --imetest S 状态机（组合→提交→取消 三路自测入口）----
    EditText imeEdit{u8"请输入", 64, TEXT_ANY};   // 自测用的页面焦点框（堆稳定：随主循环栈存活）
    int imeStep = 0;                // 0..5 = 当前步；-1 = 已跑完
    double imeNextAt = -1.0;        // 下一步触发时刻（秒；<0 = 等 --imetest S 到点）
    // ---- P3.3 ~ P3.8 自测状态机（到点单次推进；step=-1 已结束）----
    int    tipStep = 0;  double tipNextAt = -1.0;
    int    undoStep = 0; double undoNextAt = -1.0;
    double undoOrigRatio = 0.72;
    bool   i18nTestDone = false;
    int    dpiStep = 0;  double dpiNextAt = -1.0;
    int    lifeStep = 0; double lifeNextAt = -1.0;
    int    perfStep = 0; double perfNextAt = -1.0;
    int    violStep = 0;   // 运行期违规自检状态（--violationtest）：0=未跑 1=已触发已打印

    double elapsed() const {
        std::chrono::duration<double> d = std::chrono::steady_clock::now() - start;
        return d.count();
    }
};

// P3.4 --undotest：空命令（深度上限测试用）+ 布局状态签名（撤销/重做逐项一致对比）
struct DummyUndoCmd : ui::undo::Command {
    void undo() override {}
    void redo() override {}
    const char* name() const override { return "dummy"; }
};
static std::string layoutSig(const ui::screen::Screen& scr) {
    std::string s = "areas=" + std::to_string(scr.areas.size()) +
                    " splits=" + std::to_string(scr.def.splits.size()) +
                    " max=" + std::to_string(scr.maximized);
    for (const ui::screen::SplitDef& sp : scr.def.splits) {
        char b[48];
        std::snprintf(b, sizeof(b), " r%.3f", sp.ratio);
        s += b;
    }
    for (const ui::screen::Area& a : scr.areas) {
        char b[64];
        std::snprintf(b, sizeof(b), " a%d(w%.0f,h%.0f,vis%d)", a.id, a.rect.size.x, a.rect.size.y,
                      a.visible ? 1 : 0);
        s += b;
    }
    return s;
}

static void cliTimersTick(CliTimer& t, const Cli& cli) {
    // ---- 引擎内自动拍照（--shot：延时到期对首窗口发请求；
    //      设备在下一次 present swap 前读帧缓冲落盘） ----
    if (!t.shotDone && !cli.shotTag.empty() && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.shotDelay) {
            AppManager::first()->device()->requestScreenshot(cli.shotTag.c_str());
            t.shotDone = true;   // 单次拍照（多次/定时可按需扩展）
        }
    }
    // ---- 启动切后端（--backendswitchafter：等价 F4「渲染后端」下拉选另一项）----
    if (!t.backendSwitchDone && cli.backendSwitchAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.backendSwitchAfter) {
            AppManager::first()->requestBackendSwitch();
            t.backendSwitchDone = true;
        }
    }
    // ---- 启动切页（--content：延时到期对首应用请求切内容页；
    //      与界面点击进页走同一条 requestContentSwitch 链） ----
    if (!cli.contentCli.empty() && !t.contentDone && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.contentAfter) {
            AppManager::first()->requestContentSwitch(cli.contentCli);
            t.contentDone = true;
            UI_LOG_INFO("content: app %d -> %s", AppManager::first()->id(),
                        cli.contentCli.c_str());
        }
    }
    // ---- 运行时线程模式切换（--switchafter：到点对首应用置
    //      threadMode+dirty——与主题工作室下拉完全同路，帧末
    //      pause/configure/resume 消费链零改动复用，保证测试
    //      路径与用户人工切换逐位同源） ----
    if (t.switchIdx < (int)cli.switchModes.size() && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.switchAfter * (double)(t.switchIdx + 1)) {
            int mode = cli.switchModes[t.switchIdx++];
            auto& ctx = AppManager::first()->ctx;
            ctx.threadMode = mode;
            ctx.threadModeDirty = true;
            UI_LOG_INFO("switchafter: app %d -> thread mode %d",
                        AppManager::first()->id(), mode);
        }
    }
    // ---- 运行时边框模式切换（--frametoggleafter：到点对首应用
    //      ctx.setFrameMode —— 与「窗口卡复选框」逐位同源：
    //      业务只声明形态，AppWindow 帧边界改装饰，不重启窗口） ----
    if (!t.frameToggled && cli.frameToggleAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.frameToggleAfter) {
            auto& ctx = AppManager::first()->ctx;
            ctx.setFrameMode(ctx.frameMode() == 0 ? 2 : 0);
            t.frameToggled = true;
            UI_LOG_INFO("frametoggleafter: app %d -> frameMode %d",
                        AppManager::first()->id(), ctx.frameMode());
        }
    }
    // ---- 运行时进入全屏（--fsafter：验证「全屏隐藏顶部 UI」开关——
    //      与 F11 人工按键同路，toggleFullscreen 走系统 WM 通路）----
    if (!t.fsToggled && cli.fsAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.fsAfter) {
            AppManager::first()->window().toggleFullscreen();
            t.fsToggled = true;
            UI_LOG_INFO("fsafter: app %d -> fullscreen toggle (hideBar=%d)",
                        AppManager::first()->id(),
                        AppManager::first()->ctx.fullscreenHideBar ? 1 : 0);
        }
    }
    // ---- Screen 骨架验证入口（--screensplit / --floatsplit / --screenmergeafter）：
    //      与界面同路：主 Screen area0 拆分 / 悬浮窗共享窗口内分支拆分 / 合并最后一个 Area（验证共享分支自动绑定与引用计数）----
    if (!t.screenSplitDone && cli.screenSplitAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.screenSplitAfter) {
            t.screenSplitDone = true;
            ui::screen::Screen* p = ui::screen::primaryScreen();
            if (p && !p->areas.empty()) {
                const std::string ty = p->areas[0].spaceType;
                const ui::screen::AreaId nid = ui::screen::splitArea(*p, p->areas[0].id, ui::screen::DIR_HORIZONTAL, 0.5f, ty.c_str());
                UI_LOG_INFO("screensplit: primary area0 split -> %d (%s)", nid, ty.c_str());
                ui::screen::screenShareLog(*p, "primary after split");
            } else {
                UI_LOG_INFO("screensplit: no primary screen");
            }
        }
    }
    if (!t.floatSplitDone && cli.floatSplitAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.floatSplitAfter) {
            t.floatSplitDone = true;
            ui::screen::screenFloatSplitForCheck();
        }
    }
    if (!t.screenMergeDone && cli.screenMergeAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.screenMergeAfter) {
            t.screenMergeDone = true;
            ui::screen::Screen* p = ui::screen::primaryScreen();
            if (p && p->areas.size() >= 2) {
                const ui::screen::AreaId last = p->areas.back().id;
                const bool ok = ui::screen::mergeArea(*p, last);
                UI_LOG_INFO("screenmergeafter: merge last area %d -> %s", last, ok ? "ok" : "refused");
                ui::screen::screenShareLog(*p, "primary after merge");
            } else {
                UI_LOG_INFO("screenmergeafter: no primary screen / <2 areas");
            }
        }
    }
    // ---- P3.1 统一焦点链验证入口（--focustest S）：与真人按 Tab/Enter 走同一条 focus::stepActive / activateActive ----
    if (!t.focusTestDone && cli.focusTestAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.focusTestAfter) {
            t.focusTestDone = true;
            ui::focus::logState("focustest before");
            ui::focus::stepActive(1);          // 第 1 项
            ui::focus::stepActive(1);          // 第 2 项（demo 默认 = props.grid）
            ui::focus::activateActive();       // 切换「显示网格」
            ui::focus::stepActive(1);          // 第 3 项（demo 默认 = props.snap）
            ui::focus::activateActive();       // 切换「吸附对齐」
            ui::focus::stepActive(1);          // 第 4 项（悬浮窗控件 / 或环回）
            ui::focus::stepActive(1);          // 第 5 项
            ui::focus::activateActive();
            ui::focus::stepActive(-1);         // 反向一步
            ui::focus::logState("focustest after");
        }
    }
    // ---- P3.1 焦点诊断分支（--focusdiag S）：补 --focustest 未覆盖的两条路径的日志实证 ----
    //   ① 旧悬浮窗整窗节点激活 → bringToFront（--open settings 等旧窗）；② 焦点项消失（Area 被合并）→ 自动清焦点
    if (!t.focusDiagDone && cli.focusDiagAfter > 0.0 && AppManager::first()) {
        std::chrono::duration<double> el = std::chrono::steady_clock::now() - t.start;
        if (el.count() >= cli.focusDiagAfter) {
            t.focusDiagDone = true;
            ui::focus::logState("focusdiag before");
            bool hitWindow = false;
            for (int i = 0; i < 16 && !hitWindow; ++i) {
                if (!ui::focus::stepActive(1)) break;
                const std::string cur = ui::focus::describe();
                const bool isWin = (cur.find(":-1:window") != std::string::npos);
                const bool ok = ui::focus::activateActive();
                if (isWin) { hitWindow = true; UI_LOG_INFO("focusdiag: window item activate=%s ok=%d", cur.c_str(), ok ? 1 : 0); }
            }
            if (!hitWindow) UI_LOG_INFO("focusdiag: no legacy window item in focus list");
            ui::screen::Screen* p = ui::screen::primaryScreen();
            if (p && p->areas.size() >= 2) {
                for (int i = 0; i < 8; ++i) {
                    if (ui::focus::describe().find(":props.snap") != std::string::npos) break;
                    if (!ui::focus::stepActive(1)) break;
                }
                const ui::screen::AreaId aid = p->areas.back().id;
                UI_LOG_INFO("focusdiag: before merge current=%s merging area=%d", ui::focus::describe().c_str(), aid);
                ui::screen::mergeArea(*p, aid);
                ui::focus::refresh();
                ui::focus::logState("focusdiag after merge");
            }
        }
    }
    // ---- P3.2 IME 中文输入验证入口（--imetest S）：组合 / 提交 / 取消 三路日志实证 ----
    // 经平台窗口 imeTestComposition / imeTestEndComposition 推 Event → Input →
    // TextInputSystem 同一条事件通路（与真实 WM_IME_COMPOSITION / ENDCOMPOSITION 同语义）。
    if (cli.imeTestAfter > 0.0 && t.imeStep >= 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (t.imeNextAt < 0.0 && el >= cli.imeTestAfter) t.imeNextAt = el;
        if (t.imeNextAt >= 0.0 && el >= t.imeNextAt) {
            AppWindow* app = AppManager::first();
            TextInputSystem& ti = app->winMgr.textInput();
            switch (t.imeStep) {
            case 0:
                ti.requestFocus(TEXT_OWNER_PAGE, 0, t.imeEdit);
                UI_LOG_INFO("imetest: focus -> page edit (hasFocus=%d)", ti.hasFocus() ? 1 : 0);
                t.imeStep = 1; t.imeNextAt = el + 0.20; break;
            case 1:
                // ① 组合：preedit "nihao"（未上屏，buf 保持不变）
                app->window().imeTestComposition("", "nihao", 5);
                t.imeStep = 2; t.imeNextAt = el + 0.20; break;
            case 2:
                UI_LOG_INFO("imetest: after preedit buf=\"%s\" preedit=\"%s\" caret=%d composing=%d",
                            t.imeEdit.buf.c_str(), ti.preedit().c_str(), ti.preeditCaret(),
                            ti.composing() ? 1 : 0);
                // ② 提交：上屏 "你好" + 组合串清空
                app->window().imeTestComposition(u8"你好", "", 0);
                t.imeStep = 3; t.imeNextAt = el + 0.20; break;
            case 3:
                UI_LOG_INFO("imetest: after commit buf=\"%s\" caret=%d preedit=\"%s\" composing=%d",
                            t.imeEdit.buf.c_str(), t.imeEdit.caret, ti.preedit().c_str(),
                            ti.composing() ? 1 : 0);
                // ③ 取消：先组合 "shi"，再 ENDCOMPOSITION 取消（buf 保持上屏结果）
                app->window().imeTestComposition("", "shi", 3);
                t.imeStep = 4; t.imeNextAt = el + 0.20; break;
            case 4:
                app->window().imeTestEndComposition();
                t.imeStep = 5; t.imeNextAt = el + 0.20; break;
            case 5:
                UI_LOG_INFO("imetest: after cancel buf=\"%s\" preedit=\"%s\" composing=%d",
                            t.imeEdit.buf.c_str(), ti.preedit().c_str(), ti.composing() ? 1 : 0);
                ti.releaseFocus(t.imeEdit);
                t.imeStep = -1; break;
            default: break;
            }
        }
    }

    // ---- P3.3 tooltip / 光标形状验证入口（--tiptest S）：延时显示 / 边界翻转 / 光标切换 / 清除 ----
    if (cli.tipTestAfter > 0.0 && t.tipStep >= 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (t.tipNextAt < 0.0 && el >= cli.tipTestAfter) t.tipNextAt = el;
        if (t.tipNextAt >= 0.0 && el >= t.tipNextAt) {
            switch (t.tipStep) {
            case 0:
                ui::tip::testInject("tip.btn", Rect(100.0f, 100.0f, 120.0f, 32.0f),
                                    u8"这是一个按钮悬停提示（延时 0.45s）", ui::tip::ShapeHand, 150.0f, 116.0f);
                ui::tip::logState("tiptest inject hover hand");
                t.tipStep = 1; t.tipNextAt = el + 0.10; break;
            case 1:
                ui::tip::logState("tiptest +0.1s (hover, not shown yet)");
                t.tipStep = 2; t.tipNextAt = el + 0.55; break;
            case 2:
                ui::tip::logState("tiptest +0.65s (should show: [tip] show tip.btn)");
                // 边界翻转：贴底矩形（y=690..720，下方放不下）+ 工字光标 → 悬停重新计时，到点应翻到矩形上方（flipUp=1）
                ui::tip::testInject("tip.bottom", Rect(500.0f, 690.0f, 140.0f, 30.0f),
                                    u8"底部悬停提示（应翻到上方）", ui::tip::ShapeText, 540.0f, 705.0f);
                t.tipStep = 3; t.tipNextAt = el + 0.55; break;
            case 3:
                ui::tip::logState("tiptest bottom +0.55s (should show flipped above, cursor text)");
                ui::tip::testClear();
                t.tipStep = 4; t.tipNextAt = el + 0.12; break;
            case 4:
                ui::tip::logState("tiptest cleared (hit=0 cursor arrow no hide/show noise)");
                t.tipStep = -1; break;
            default: break;
            }
        }
    }

    // ---- P3.4 undo/redo 验证入口（--undotest S，需 --content screen_demo）----
    if (cli.undoTestAfter > 0.0 && t.undoStep >= 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (t.undoNextAt < 0.0 && el >= cli.undoTestAfter) t.undoNextAt = el;
        if (t.undoNextAt >= 0.0 && el >= t.undoNextAt) {
            ui::screen::Screen* p = ui::screen::primaryScreen();
            switch (t.undoStep) {
            case 0: {
                UI_LOG_INFO("undotest: start primary=%s areas=%d", p ? p->def.id.c_str() : "(none)",
                            p ? (int)p->areas.size() : 0);
                if (!p || p->areas.size() < 2 || p->def.splits.empty()) {
                    UI_LOG_INFO("undotest: need --content screen_demo with 2 areas (skipped)");
                    t.undoStep = -1; break;
                }
                ui::screen::clearUndo();
                const ui::screen::AreaId a1 = p->areas[1].id;
                const std::string sigBefore = layoutSig(*p);
                ui::screen::undoMaximize(*p, a1);
                const std::string sigMax = layoutSig(*p);
                ui::undo::svc().undo();
                const std::string sigUndo = layoutSig(*p);
                ui::undo::svc().redo();
                const std::string sigRedo = layoutSig(*p);
                UI_LOG_INFO("undotest: maximize a%d before=[%s]", a1, sigBefore.c_str());
                UI_LOG_INFO("undotest: maximize a%d afterOp=[%s]", a1, sigMax.c_str());
                UI_LOG_INFO("undotest: maximize a%d afterUndo=[%s] matchBefore=%d", a1, sigUndo.c_str(),
                            sigUndo == sigBefore ? 1 : 0);
                UI_LOG_INFO("undotest: maximize a%d afterRedo=[%s] matchAfterOp=%d", a1, sigRedo.c_str(),
                            sigRedo == sigMax ? 1 : 0);
                ui::undo::svc().undo();   // 还原正常布局，继续下一项
                t.undoStep = 1; t.undoNextAt = el + 0.30; break;
            }
            case 1: {
                if (!p) { t.undoStep = -1; break; }
                const int sid = p->def.splits.empty() ? -1 : p->def.splits[0].id;
                const float r0 = p->def.splits.empty() ? 0.0f : p->def.splits[0].ratio;
                t.undoOrigRatio = r0;
                const bool ok = ui::screen::undoSetSplitRatio(*p, sid, 0.5f);
                const float r1 = p->def.splits.empty() ? -1.0f : p->def.splits[0].ratio;
                ui::undo::svc().undo();
                const float r2 = p->def.splits.empty() ? -1.0f : p->def.splits[0].ratio;
                ui::undo::svc().redo();
                const float r3 = p->def.splits.empty() ? -1.0f : p->def.splits[0].ratio;
                ui::undo::svc().undo();   // 还原原比例
                const float r4 = p->def.splits.empty() ? -1.0f : p->def.splits[0].ratio;
                UI_LOG_INFO("undotest: ratio id=%d ok=%d r0=%.3f -> set0.5=%.3f -> undo=%.3f -> redo=%.3f -> undo=%.3f",
                            sid, ok ? 1 : 0, r0, r1, r2, r3, r4);
                t.undoStep = 2; t.undoNextAt = el + 0.30; break;
            }
            case 2: {
                // 栈空行为 + 深度上限（本地栈，不动全局栈）
                ui::undo::svc().clear();
                ui::undo::svc().undo();
                ui::undo::svc().redo();
                ui::undo::UndoStack local(3);
                for (int i = 0; i < 5; ++i) local.push(std::make_unique<DummyUndoCmd>());
                UI_LOG_INFO("undotest: limit stack(3) push5 -> undoDepth=%d (expect 3)", local.undoDepth());
                UI_LOG_INFO("undotest: empty stack undo/redo -> ignored logged above");
                t.undoStep = 3; t.undoNextAt = el + 0.30; break;
            }
            case 3: {
                if (!p || p->areas.size() < 2) { t.undoStep = -1; break; }
                const ui::screen::AreaId last = p->areas.back().id;
                const std::string sigBefore = layoutSig(*p);
                const bool ok = ui::screen::undoMerge(*p, last);
                const std::string sigMerged = layoutSig(*p);
                ui::undo::svc().undo();
                const std::string sigUndo = layoutSig(*p);
                ui::undo::svc().redo();
                const std::string sigRedo = layoutSig(*p);
                ui::undo::svc().undo();   // 还原合并前
                const std::string sigEnd = layoutSig(*p);
                UI_LOG_INFO("undotest: merge a%d ok=%d merged=[%s]", last, ok ? 1 : 0, sigMerged.c_str());
                UI_LOG_INFO("undotest: merge undo=[%s] matchBefore=%d", sigUndo.c_str(),
                            sigUndo == sigBefore ? 1 : 0);
                UI_LOG_INFO("undotest: merge redo=[%s] matchMerged=%d", sigRedo.c_str(),
                            sigRedo == sigMerged ? 1 : 0);
                UI_LOG_INFO("undotest: merge undo2=[%s] matchBefore=%d", sigEnd.c_str(),
                            sigEnd == sigBefore ? 1 : 0);
                t.undoStep = 4; t.undoNextAt = el + 0.30; break;
            }
            case 4: {
                // P3.4 复检补充：拆分（undo=合并新 Area / redo=重新拆分）逐项对比
                if (!p || p->areas.empty()) { t.undoStep = -1; break; }
                const ui::screen::AreaId target = p->areas[0].id;
                const std::string type = p->areas[0].spaceType;
                const std::string sigBefore = layoutSig(*p);
                const ui::screen::AreaId nid = ui::screen::undoSplit(*p, target, ui::screen::DIR_VERTICAL, 0.5f, type.c_str());
                const std::string sigSplit = layoutSig(*p);
                ui::undo::svc().undo();
                const std::string sigUndo = layoutSig(*p);
                ui::undo::svc().redo();
                const std::string sigRedo = layoutSig(*p);
                ui::undo::svc().undo();
                const std::string sigEnd = layoutSig(*p);
                UI_LOG_INFO("undotest: split target=a%d(%s) -> new a%d", target, type.c_str(), nid);
                UI_LOG_INFO("undotest: split undo=[%s] matchBefore=%d", sigUndo.c_str(),
                            sigUndo == sigBefore ? 1 : 0);
                UI_LOG_INFO("undotest: split redo=[%s] matchAfterOp=%d", sigRedo.c_str(),
                            sigRedo == sigSplit ? 1 : 0);
                UI_LOG_INFO("undotest: split undo2=[%s] matchBefore=%d", sigEnd.c_str(),
                            sigEnd == sigBefore ? 1 : 0);
                t.undoStep = 5; t.undoNextAt = el + 0.30; break;
            }
            case 5: {
                // P3.4 复检补充：Space 级命令（PropsToggleCmd / View3dResetCmd）走真实 Space 回调入栈
                if (p) {
                    for (ui::screen::Area& a : p->areas) {
                        if (!a.space || !a.state || a.spaceType != "props" || !a.space->focusActivate) continue;
                        ui::undo::svc().clear();
                        const bool ok = a.space->focusActivate(a, a.state, "props.grid");
                        const int d1 = ui::undo::svc().undoDepth();
                        ui::undo::svc().undo();
                        ui::undo::svc().redo();
                        ui::undo::svc().undo();
                        UI_LOG_INFO("undotest: props.grid focusActivate ok=%d pushDepth=%d endUndoDepth=%d (props undo/redo logs above)",
                                    ok ? 1 : 0, d1, ui::undo::svc().undoDepth());
                        break;   // 只测第一个 props
                    }
                    for (ui::screen::Area& a : p->areas) {
                        if (!a.space || !a.state || a.spaceType != "view.3d" ||
                            !a.space->wheel || !a.space->focusActivate) continue;
                        ui::undo::svc().clear();
                        ui::screen::PointerEvent we;
                        we.pos = Vec2(a.content.pos.x + a.content.size.x * 0.5f,
                                      a.content.pos.y + a.content.size.y * 0.5f);
                        we.scroll = 1.0f;
                        const bool wok = a.space->wheel(a, a.state, we);           // 改 zoom（制造非默认视角）
                        const bool ok = a.space->focusActivate(a, a.state, "view3d"); // 复位并入栈
                        ui::undo::svc().undo();   // -> 回 wheel 后视角（zoom 1.10）
                        ui::undo::svc().redo();   // -> 默认视角（1.00）
                        ui::undo::svc().undo();   // -> 保持 wheel 后视角（恢复测试前状态）
                        UI_LOG_INFO("undotest: view3d wheel ok=%d reset ok=%d endUndoDepth=%d (view3d undo/redo logs above)",
                                    wok ? 1 : 0, ok ? 1 : 0, ui::undo::svc().undoDepth());
                        break;
                    }
                }
                ui::undo::svc().clear();
                t.undoStep = 6; t.undoNextAt = el + 0.30; break;
            }
            case 6:
                UI_LOG_INFO("undotest: done");
                t.undoStep = -1; break;
            default: break;
            }
        }
    }
    // ---- 运行期违规自检入口（--violationtest S）：逐类触发 [VIOLATION] + 屏幕红条 + F2「违规」页 ----
    if (cli.violationTestAfter > 0.0 && t.violStep == 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (el >= cli.violationTestAfter) {
            t.violStep = 1;
            UI_LOG_INFO("violationtest: start (expect [VIOLATION] lines + red banner on screen + F2 违规页)");
            ui::violation::clear();
            // 1) Space 注册空 id
            ui::screen::registerSpace(ui::screen::SpaceType{});
            // 2) 用未注册的 spaceType 建 Area
            {
                ui::screen::Area bad;
                bad.id = 99;
                bad.spaceType = "no.such.space";
                ui::screen::initAreaSpace(bad);
            }
            // 3) Screen 布局 API 参数/状态违规（不依赖主 Screen 是否存在）
            ui::screen::Screen* p = ui::screen::primaryScreen();
            if (p) {
                ui::screen::setSplitRatio(*p, 90000, 0.5f);                          // SCREEN_UNKNOWN_SPLIT
                ui::screen::maximizeArea(*p, 90000);                                 // SCREEN_UNKNOWN_AREA
                ui::screen::splitArea(*p, 90000, ui::screen::DIR_VERTICAL, 0.5f, "props"); // SCREEN_UNKNOWN_AREA
                ui::screen::screenSetRendering(true);                                // 模拟渲染期改布局
                ui::screen::maximizeArea(*p, p->areas.empty() ? 0 : p->areas[0].id); // SCREEN_MUTATE_IN_RENDER（被拒绝，不改真实布局）
                ui::screen::screenSetRendering(false);
            }
            // 3b) 越界比例（在临时 Screen 上触发，不污染主 Screen）
            {
                ui::screen::Screen tmp;
                tmp.bounds = ui::Rect(0, 0, 800, 600);
                tmp.scale = 1.0f;
                const ui::screen::AreaId t0 = ui::screen::addArea(tmp, 0, 0, 800, 600, "props");
                (void)ui::screen::splitArea(tmp, t0, ui::screen::DIR_VERTICAL, 2.0f, "props"); // SCREEN_BAD_RATIO
                if (!tmp.def.splits.empty())
                    ui::screen::setSplitRatio(tmp, tmp.def.splits[0].id, -1.0f);           // SCREEN_BAD_RATIO
                ui::screen::screenShutdown(tmp);
            }
            // 4) tooltip 声明违规
            ui::tip::declare("", ui::Rect(0, 0, 10, 10), u8"空 id", ui::tip::ShapeArrow);        // TIP_BAD_ID
            ui::tip::declare("violation.badshape", ui::Rect(0, 0, 10, 10), u8"非法形状", 99);   // TIP_BAD_SHAPE
            // 5) i18n 缺 key
            (void)ui::i18n::tr("no.such.key");                                                  // I18N_MISSING_KEY
            // 6) undo 空命令
            ui::undo::svc().push(nullptr);                                                      // UNDO_NULL_CMD
            ui::violation::logState("violationtest");
            UI_LOG_INFO("violationtest: done total=%d unique=%d (banner stays until clear/exit)",
                        ui::violation::totalCount(), ui::violation::uniqueCount());
        }
    }

    // ---- P3.5 多语言 + 字体回退链验证入口（--i18ntest S）----
    if (cli.i18nTestAfter > 0.0 && !t.i18nTestDone && AppManager::first()) {
        const double el = t.elapsed();
        if (el >= cli.i18nTestAfter) {
            t.i18nTestDone = true;
            AppWindow* app = AppManager::first();
            ui::i18n::logState("i18ntest start");
            ui::i18n::setLang("en_US");
            ui::i18n::logState("i18ntest en_US (only_zh should fall back to zh_CN)");
            ui::i18n::setLang("zh_CN");
            ui::i18n::logState("i18ntest back zh_CN");
            // 字体回退链探针：U+0400（Ѐ）主字体 SourceHanSansSC-Bold 无、回退得意黑有
            Font* mainF = app->font();
            Font* fbF = app->fallbackFont();
            if (mainF && fbF && app->device()) {
                const uint32_t cp = 0x0400;
                const char* utf8 = "\xD0\x80";   // U+0400
                GlyphQuad q; const bool mainHas = mainF->lookupGlyph(cp, q);
                mainF->ensureGlyphs(app->device(), utf8);       // 主字体缺 → 委托回退字体烘焙
                Font* owner = mainF->fallbackForGlyph(cp, q);   // 命中打 [font] fallback hit
                UI_LOG_INFO("[i18ntest] font fallback probe cp=U+%04X mainHas=%d owner=%s glyphAdvance=%.1f",
                            cp, mainHas ? 1 : 0, owner ? "fallbackFont" : "none", q.advance);
            } else {
                UI_LOG_INFO("[i18ntest] font fallback probe skipped (no fallback font/device)");
            }
        }
    }

    // ---- P3.6 高 DPI + 安全区验证入口（--dpitest S，配 --content screen_demo 看 [screen] safe inset 日志）----
    if (cli.dpiTestAfter > 0.0 && t.dpiStep >= 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (t.dpiNextAt < 0.0 && el >= cli.dpiTestAfter) t.dpiNextAt = el;
        if (t.dpiNextAt >= 0.0 && el >= t.dpiNextAt) {
            AppWindow* app = AppManager::first();
            switch (t.dpiStep) {
            case 0:
                UI_LOG_INFO("dpitest: before dpiScale=%.2f uiScaleEff=%.2f", app->ctx.dpiScale, app->ctx.uiScaleEff());
                app->window().setDpiScaleForTest(1.5f);
                t.dpiStep = 1; t.dpiNextAt = el + 0.30; break;
            case 1:
                UI_LOG_INFO("dpitest: after DpiChange ctx.dpiScale=%.2f uiScaleEff=%.2f (fonts rebaked by dirty)",
                            app->ctx.dpiScale, app->ctx.uiScaleEff());
                app->window().setSafeAreaForTest(24.0f, 12.0f, 24.0f, 12.0f);
                UI_LOG_INFO("dpitest: inject safe inset l=24 t=12 r=24 b=12 (host layout should shrink & log)");
                t.dpiStep = 2; t.dpiNextAt = el + 0.35; break;
            case 2: {
                ui::screen::Screen* p = ui::screen::primaryScreen();
                UI_LOG_INFO("dpitest: with inset ctx.safe=(%.0f,%.0f,%.0f,%.0f) primary.bounds=(%.0f,%.0f,%.0fx%.0f)",
                            app->ctx.safeL, app->ctx.safeT, app->ctx.safeR, app->ctx.safeB,
                            p ? p->bounds.pos.x : -1.0f, p ? p->bounds.pos.y : -1.0f,
                            p ? p->bounds.size.x : -1.0f, p ? p->bounds.size.y : -1.0f);
                app->window().setSafeAreaForTest(0.0f, 0.0f, 0.0f, 0.0f);
                app->window().setDpiScaleForTest(1.0f);
                t.dpiStep = 3; t.dpiNextAt = el + 0.35; break;
            }
            case 3: {
                ui::screen::Screen* p = ui::screen::primaryScreen();
                UI_LOG_INFO("dpitest: restored dpiScale=%.2f uiScaleEff=%.2f primary.bounds=(%.0fx%.0f)",
                            app->ctx.dpiScale, app->ctx.uiScaleEff(),
                            p ? p->bounds.size.x : -1.0f, p ? p->bounds.size.y : -1.0f);
                t.dpiStep = -1; break;
            }
            default: break;
            }
        }
    }

    // ---- P3.7 生命周期验证入口（--lifetest S）：Pause→Resume→LowMemory→ConfigChanged→Back ----
    if (cli.lifeTestAfter > 0.0 && t.lifeStep >= 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (t.lifeNextAt < 0.0 && el >= cli.lifeTestAfter) t.lifeNextAt = el;
        if (t.lifeNextAt >= 0.0 && el >= t.lifeNextAt) {
            AppWindow* app = AppManager::first();
            switch (t.lifeStep) {
            case 0: app->window().postLifecycleForTest(1); UI_LOG_INFO("lifetest: post Pause");
                    t.lifeStep = 1; t.lifeNextAt = el + 0.30; break;
            case 1: UI_LOG_INFO("lifetest: while paused ctx.renderPaused=%d", app->ctx.renderPaused ? 1 : 0);
                    app->window().postLifecycleForTest(2); UI_LOG_INFO("lifetest: post Resume");
                    t.lifeStep = 2; t.lifeNextAt = el + 0.30; break;
            case 2: app->window().postLifecycleForTest(3); UI_LOG_INFO("lifetest: post LowMemory");
                    t.lifeStep = 3; t.lifeNextAt = el + 0.30; break;
            case 3: app->window().postLifecycleForTest(4); UI_LOG_INFO("lifetest: post ConfigChanged");
                    t.lifeStep = 4; t.lifeNextAt = el + 0.30; break;
            case 4: app->window().postLifecycleForTest(5); UI_LOG_INFO("lifetest: post Back");
                    t.lifeStep = 5; t.lifeNextAt = el + 0.40; break;
            case 5: UI_LOG_INFO("lifetest: done (renderPaused=%d)", app->ctx.renderPaused ? 1 : 0);
                    t.lifeStep = -1; break;
            default: break;
            }
        }
    }

    // ---- P3.8 性能门限验证入口（--perftest S）：强制超小预算 → 超支分项告警；归零 → 正常预算零噪声 ----
    if (cli.perfTestAfter > 0.0 && t.perfStep >= 0 && AppManager::first()) {
        const double el = t.elapsed();
        if (t.perfNextAt < 0.0 && el >= cli.perfTestAfter) t.perfNextAt = el;
        if (t.perfNextAt >= 0.0 && el >= t.perfNextAt) {
            AppWindow* app = AppManager::first();
            switch (t.perfStep) {
            case 0:
                app->ctx.frameBudgetForceMs = 0.001f;
                UI_LOG_INFO("perftest: force budget=0.001ms (expect over-budget log with worst item)");
                t.perfStep = 1; t.perfNextAt = el + 1.20; break;
            case 1:
                UI_LOG_INFO("perftest: forced overrunCount=%d item=%d seg=(content=%.2f float=%.2f hud=%.2f font=%.2f present=%.2f) layers=%d",
                            app->ctx.frameOverrunCount, app->ctx.frameOverrunItem,
                            app->ctx.segContentMs, app->ctx.segFloatMs, app->ctx.segHudMs,
                            app->ctx.segFontMs, app->ctx.segPresentMs, app->ctx.overdrawLayers);
                app->ctx.frameBudgetForceMs = 0.0f;
                UI_LOG_INFO("perftest: restore derived budget");
                t.perfStep = 2; t.perfNextAt = el + 1.50; break;
            case 2:
                UI_LOG_INFO("perftest: normal budget=%.1fms item=%d (0=no overrun; no new over-budget log expected)",
                            app->ctx.frameBudgetMs, app->ctx.frameOverrunItem);
                t.perfStep = -1; break;
            default: break;
            }
        }
    }
}

// 帧内生命期请求（遍历中不改容器：只收集，帧末统一处理）。
struct FrameReqs {
    std::vector<NewAppRequest> newApps;   // 各应用帧内发出的新建请求（可多个）
    std::vector<AppWindow*> close;        // 请求关闭的应用
    bool backendSwitch = false;           // 请求切渲染后端
    int  threadMode = -1;                 // 线程模式切换请求（-1 = 无）
};

static void collectFrameReqs(FrameReqs& r) {
    for (auto& up : AppManager::apps()) {
        AppWindow* app = up.get();
        app->frame();
        if (app->shouldClose())            r.close.push_back(app);
        if (app->backendSwitchRequested()) r.backendSwitch = true;
        if (app->newAppRequest().valid)    r.newApps.push_back(app->newAppRequest());
        // 线程模式（主题工作室「其他UI」下拉置 dirty）：帧内任意
        // 时刻置位 → 此处消费复位 → 帧末结构段生效；多应用同时
        // dirty 时后者覆盖（RenderThread 进程级，取最终一致）
        if (app->ctx.threadModeDirty) {
            app->ctx.threadModeDirty = false;
            // OpenGL 后端强制单线程：用户可能在主题工作室选了多线程，
            // 但当前后端是 GL → 强制修正为单线程（与 configure 内部
            // 限制双保险，避免 ctx.threadMode 与实际模式长期不一致
            // 导致每帧重复 configure 尝试 + 刷屏 warning）
            int reqMode = app->ctx.threadMode;
            if (app->backend() == Backend::OpenGL && reqMode > 0) {
                reqMode = 0;
                app->ctx.threadMode = 0;   // 修正源值，消除后续重复触发
            }
            r.threadMode = reqMode;
        }
    }
}

// 关闭请求：destroyApp 内部级联子窗口（父关子关，已防同帧重复销毁）。
static void destroyClosed(const std::vector<AppWindow*>& toClose) {
    // ---- 关闭请求：销毁单个应用（destroyApp 内部级联子窗口——
    // 父关子关；内部已防同帧悬空指针重复销毁） ----
    for (AppWindow* app : toClose) {
        AppManager::destroyApp(app);
    }
}

// 新应用窗口：按请求参数创建（尺寸/位置/内容/父子/悬浮窗许可，零硬编码）。
static void createRequested(std::vector<NewAppRequest>& reqs, Backend backend) {
    // ---- 新应用窗口：按请求参数创建（请求完整描述「开什么样的
    // 窗口」——尺寸/位置/内容/父子/悬浮窗许可，零硬编码） ----
    for (NewAppRequest& req : reqs) {
        // 父已亡（同帧被关闭）→ 降级为独立窗口，不绑定悬空 id
        int parentId = req.parentId;
        if (parentId > 0 && !AppManager::findById(parentId)) parentId = -1;
        // 新应用窗口沿用当前外壳形态：唯一真源是应用 ctx（父优先，
        // 无父取首应用），不再用启动时的全局初值——运行期切换后
        // 新建窗口才与现有窗口一致（每应用 ctx 独立，符合架构）。
        AppWindow* ref = parentId > 0 ? AppManager::findById(parentId) : nullptr;
        if (!ref) ref = AppManager::first();
        int reqFrameMode = ref && ref->ctx.frameMode() != 0 ? 1 : 0;
        std::string title = std::string("Plume-UI - ") + backendName(backend);
        title += (parentId > 0 ? " 子窗 #" : " #") +
                 std::to_string(AppManager::count() + 1);
        AppWindow* na = AppManager::createApp(
            req.w, req.h, title.c_str(), backend, nullptr,
            req.content.c_str(), parentId, req.allowSuspendWindows, reqFrameMode);
        if (!na) continue;
        if (req.x >= 0 && req.y >= 0) {
            na->setWindowPos(req.x, req.y);            // 请求显式指定渲染位置
        } else if (parentId > 0) {
            AppWindow* p = AppManager::findById(parentId);
            int px = 0, py = 0;
            p->windowPos(px, py);
            na->setWindowPos(px + 40, py + 40);        // 默认：父窗口位置+偏移
        } else {
            int idx = AppManager::count();
            na->setWindowPos(80 + 40 * idx, 80 + 40 * idx);  // 独立窗口级联
        }
        UI_LOG_INFO("app %d created (parent=%d, content=%s, %dx%d, "
                    "suspendWindows=%s, total %d)",
                    na->id(), parentId, req.content.c_str(), req.w, req.h,
                    req.allowSuspendWindows ? "on" : "off", AppManager::count());
    }
}

// 结构变更段（创建/销毁/后端切换/线程模式切换）：渲染线程 pause 包裹——
// 设备生命周期与 GL 上下文归属只在主线程变动。
static void applyStructural(FrameReqs& r, Backend backend) {
    const bool structural = r.backendSwitch || !r.close.empty() ||
                            !r.newApps.empty() || r.threadMode >= 0;
    if (structural) {
        ThreadScheduler& rt = ThreadScheduler::get();
        rt.pause();
        // ---- 后端切换：先确定新后端，OpenGL 时先切单线程 ----
        // OpenGL 内核不支持多线程，若当前处于多线程（Vulkan 下启用）
        // 直接销毁/重建会出问题——必须在销毁前先 configure(0)
        // 切回单线程（渲染线程 join 掉），再走后端切换流程
        if (r.backendSwitch) {
            Backend actual = AppManager::first() ? AppManager::first()->backend() : backend;
            Backend newBackend = (actual == Backend::OpenGL) ? Backend::Vulkan : Backend::OpenGL;
            if (newBackend == Backend::OpenGL) {
                rt.setMultithreadAllowed(false);  // 自动 configure(0) 若当前多线程
            }
        }
        if (r.threadMode >= 0) {
            // 主线程让出当前 GL 上下文（single→multi：上下文归属
            // 移交渲染线程 replay 接管；multi→single：直通路径
            // frame 内自行 makeCurrent，无需预占）
            glfwMakeContextCurrent(nullptr);
            rt.configure(r.threadMode);   // 排空旧管线后按新模式重建线程组
        }
    }
    destroyClosed(r.close);
    createRequested(r.newApps, backend);
    if (r.backendSwitch) return;   // pause 保持跨外循环，出口恢复
    ThreadScheduler::get().resume();
}

// 帧率单源落地（全局一次）：档位变化留一条可验证日志；
// 沙盒世界底页激活时跳过 UI 节流（否则世界帧数被 UI 上限锁死）。
static void tickFps(int& lastUiCap, const std::chrono::steady_clock::time_point& uiFrameStart) {
    // ---- 帧率单源落地（全局一次）：档位变化留一条可验证日志，
    //      数字档按真实时钟等下一帧时刻；无上限/垂直同步不额外等待 ----
    const int uiCap = wx::shared::fps::state().uiCap;
    if (uiCap != lastUiCap) {
        lastUiCap = uiCap;
        UI_LOG_INFO("frame cap: ui=%d", uiCap);
    }
    // 沙盒世界底页激活时跳过 UI 节流：UI 帧数上限会把世界一起锁死
    // （历史账，见 想法 [019] 的 21 fps 根因）。世界帧率由渲染耗时决定。
    bool worldActive = false;
    if (AppWindow* a = AppManager::first()) {
        const AppContentHandler* c = a->content();
        worldActive = c && c->name && std::strcmp(c->name, "sandbox") == 0;
    }
    if (!worldActive) wx::shared::fps::waitUiFrame(uiFrameStart);
}

// 全部应用打快照（悬浮窗栈/区域状态/视觉参数/内容/许可/标题整体迁移），
// 父子关系由 parentId 转成 parentIdx（重建时按下标先父后子重绑）。
static void takeSnapshots(std::vector<AppSnapshot>& out) {
    std::vector<AppSnapshot> snaps;
    {
        const auto& apps = AppManager::apps();
        std::vector<std::pair<int, int>> idToIdx;   // (应用id, 容器下标)
        idToIdx.reserve(apps.size());
        for (size_t i = 0; i < apps.size(); ++i)
            idToIdx.push_back({ apps[i]->id(), (int)i });
        for (size_t i = 0; i < apps.size(); ++i) {
            AppWindow* app = apps[i].get();
            snaps.push_back(app->takeSnapshot());
            int pid = app->parentId();
            snaps.back().parentIdx = -1;
            for (const auto& kv : idToIdx)
                if (kv.first == pid) { snaps.back().parentIdx = kv.second; break; }
        }
    }
}

int uiengine_main(int argc, char** argv) {
// 崩溃报告先行：之后的任何一路致命错误（原生异常/terminate/abort/CRT）
// 都会弹报错窗口并落盘 crash.log，不再静默消失
ui::installCrashReporter();

// 控制台编码先对齐（UTF-8）：必须早于任何一条日志/中文输出，
// 否则 Windows 默认 936 代码页会把 UTF-8 中文解成乱码
ui::InitConsoleUtf8();
    Cli cli = parseCli(argc, argv);
    Log::setLevel(LogLevel::Info);
    // 版本指纹：出问题时第一件事是确认「跑的是不是这次编的 exe」，
    // 这一行就是答案（编译器写入的编译日期时间）。
    UI_LOG_INFO("[build] compiled %s %s", __DATE__, __TIME__);
    UI_LOG_INFO("[engine] Plume UI %s (%s)", PLUME_UI_VERSION, PLUME_UI_VERSION_DATE);

    // 重启迁移快照（外循环跨轮保留；空 = 全新创建默认 1 个应用）
    std::vector<AppSnapshot> snapshots;

    // 应用窗口建窗初始形态（0=系统边框 1=无系统装饰）：只用于外循环建窗。
    // 取值优先级：快照（用户切换后的 ctx）> 启动参数（默认 0）。
    // 运行期切换不重启窗口：由 AppWindow 帧边界改装饰，状态真源是各应用 ctx。
    int frameMode = cli.frameModeInit;
    CliTimer timer;   // 定时开关跨外循环保持（重启轮次不得复位，否则反复切换）

    while (true) {
        // 快照轮次：边框模式沿用快照首应用的值（切换后重启据此保持新模式）
        if (!snapshots.empty() && snapshots[0].valid)
            frameMode = snapshots[0].ctx.frameMode() != 0 ? 1 : 0;

        const bool fromSnapshots = !snapshots.empty();   // 快照轮次：--threads 不覆盖用户配置
        std::vector<AppWindow*> group;
        if (!createAppGroup(snapshots, cli, cli.backend, frameMode, group)) return 1;
        snapshots.clear();

        applyStartupCli(cli, fromSnapshots);
        if (cli.screenSharedCli && !fromSnapshots) {
            ui::screen::setSharedMode(true);
            UI_LOG_INFO("screenshared: sharedMode=1 (cli)");
        }
        alignThreadMode(cli, fromSnapshots, cli.backend);

        // ============================================================
        // 帧循环：逐应用驱动（多线程模式：计算线程录制 + 渲染线程回放；
        // currentApp 在计算线程栈帧内单值；多窗口包按提交序串行回放 =
        // 窗口间绘制顺序与单线程完全一致）
        // ============================================================
        timer.start = std::chrono::steady_clock::now();   // 定时开关同一计时起点
        timer.shotDone = false;
        timer.switchIdx = 0;
        // 帧率单源：整个进程每帧只节流一次（多应用共用节拍，不能各限一次）。
        // 上次上报的档位用于「变化时才打日志」，初值 +1 保证首帧留一条证据。
        int lastUiCap = wx::shared::fps::state().uiCap + 1;
        bool quit = false;          // 全部应用关闭 → 程序退出
        bool backendSwitch = false; // 后端切换 → 外循环全部重启
        // 引擎节拍（core::ticker，全局唯一计数）的进程级帧步长：
        // 多应用共用一次推进，不能每个应用各推一次（否则 N 个窗口 = N 倍速）。
        std::chrono::steady_clock::time_point beatLast;
        bool beatHasLast = false;
        while (!quit && !backendSwitch) {
            const auto uiFrameStart = std::chrono::steady_clock::now();

            // ---- 引擎节拍派发：整个进程每帧一次（液体、诊断、脚本 ticker.every 都挂在这）----
            {
                double beatDt = 0.0;
                if (beatHasLast)
                    beatDt = std::chrono::duration<double>(uiFrameStart - beatLast).count();
                beatLast = uiFrameStart;
                beatHasLast = true;
                if (beatDt < 0.0) beatDt = 0.0;
                if (beatDt > 0.1) beatDt = 0.1;   // 与帧步长同口径：卡顿不补很多拍
                core::pump(beatDt);
            }
            // ---- 事件泵：全局一次（多窗口各自 drainEvents，避免 N 倍空泵） ----
            Window::pollAll();
            cliTimersTick(timer, cli);

            // ---- 帧驱动（收集生命周期请求，遍历中不改容器） ----
            FrameReqs reqs;
            collectFrameReqs(reqs);
            backendSwitch = reqs.backendSwitch;

            // ---- 结构变更段（窗口创建/销毁/后端切换/线程模式切换）：渲染线程
            //      pause 包裹——设备生命周期与 GL 上下文归属只在主线程变动；
            //      pause 语义 = 排空队列 + 渲染线程挂起且不持任何 GL 上下文
            //      （replay 用毕即还），主线程可安全接管 ----
            if (reqs.backendSwitch || !reqs.close.empty() ||
                !reqs.newApps.empty() || reqs.threadMode >= 0)
                applyStructural(reqs, cli.backend);

            // ---- 结构段收尾：恢复渲染线程已由 applyStructural 内部完成
            //      （后端切换除外——pause 保持跨外循环，外循环出口恢复） ----
            tickFps(lastUiCap, uiFrameStart);
            // ---- 全部应用关闭 → 程序退出 ----
            if (AppManager::count() == 0) quit = true;
        }

        // ============================================================
        // 外循环出口：真退出 or 全部重启切后端
        // ============================================================
        if (quit && !backendSwitch) break;

        if (backendSwitch) {
            // 按首个应用的实际后端取反（VK 失败自动回退 GL 后实际为 GL）
            Backend actual = AppManager::first() ? AppManager::first()->backend() : cli.backend;
            cli.backend = (actual == Backend::OpenGL) ? Backend::Vulkan : Backend::OpenGL;
            UI_LOG_INFO("backend switch: %s -> %s", backendName(actual), backendName(cli.backend));
        }
        // 全部应用打快照（悬浮窗栈/区域状态/视觉参数/内容/许可/标题整体迁移）
        // → 父子关系转换：parentId（id）→ parentIdx（快照数组下标，
        //    重建时按下标顺序先父后子拿到新 id 重绑，链保持）
        takeSnapshots(snapshots);
        AppManager::destroyAll();
    }

    // 布局记忆：默认关闭，仅代码显式开启 rememberLayout 才落盘
    // （首应用承载 layout.json 读写；悬浮窗布局随应用销毁不强制保存）
    if (AppManager::first()) {
        AppManager::setCurrent(AppManager::first());
        ui::gset::persist::flush();   // 设置强制落盘（应用还活着，g_uiCtx 有效）
        if (g_uiCtx.rememberLayout && g_layerStack.saveLayout("layout.json"))
            UI_LOG_INFO("layout: saved");
    }
    AppManager::destroyAll();
    Window::terminateGLFW();
    return 0;
}
