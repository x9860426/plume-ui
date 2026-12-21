#pragma once
// 诊断开关单源（core/Diag.h）
//
// 以前 20 来处 std::getenv("VX_xxx") 散在渲染、资源、页面、编辑器的各个角落：
// 名字拼错一个字，开关就永远不生效，而且没人知道到底有哪些开关。
// 现在：**所有**变量名只出现在本文件的结构体里，启动读一次，调用点只读字段。
//
// 用法：
//   if (ui::diag().meshLog) printf(...);
//   const std::string& dump = ui::diag().texDump;   // 空 = 未设置
//
// 说明：
//   - 函数内 static 初始化是线程安全的（C++11 起），多线程首帧也不会读两遍。
//   - 只读：运行期改环境变量不生效（本来也没这么用过，改这个值只用于临时诊断）。
//   - 新增开关：在这里加一个字段 + 一行读取，别再往业务代码里塞 getenv。
#include <cstdlib>
#include <string>

namespace ui {

namespace detail {
// 环境变量 → 字符串（未设置返回空串）
inline std::string envStr(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
}
// 环境变量是否存在且非空（"0" 也算设置：诊断开关一律「设了就开」，与旧行为一致）
inline bool envOn(const char* name) {
    const char* v = std::getenv(name);
    return v && v[0] != '\0';
}
}   // namespace detail

struct Diag {
    // ---- 界面录制 / 回放跟踪（GL 侧）----
    bool trace = false;        // UI_TRACE=1
    int  traceFrom = 0;        // UI_TRACE_FROM_FRAME=<帧号>
    int  traceMax = 4000;      // UI_TRACE_MAX=<行数>

    // ---- 字体 ----
    bool fontInc = true;       // UI_FONT_INC=0 → 关掉增量烘焙（定位字体偏差用）

    // ---- 世界侧自检 ----
    bool meshLog = false;      // VX_MESHLOG：每次构块打印顶点数
    bool worldPerf = false;    // VX_WORLDPERF：世界帧耗时统计
    bool drawLog = false;      // VX_DRAWLOG：每秒打印一行 draw call / 贴图绑定数
    bool spin = false;         // VX_SPIN：镜头自动抬头（截图用）

    // ---- 界面侧自检 ----
    bool pageTest = false;     // VX_PAGETEST：启动即开示例页并跑装载/布局/命中自检
    bool canvasTest = false;   // VX_CANVASTEST：布局画布自检
    bool modTest = false;      // VX_MODTEST：模组页存档格式自检
    bool gizTest = false;      // VX_GIZTEST：拉伸通路的算数自检
    bool sbLayer = false;      // VX_SBLAYER：造三块样例层 / 画幅变化时打印越界
    bool sbNest = false;       // VX_SBNEST：造「父级 → 子级」
    bool sbPanel = false;      // VX_SBPANEL：选中最后一块并打开属性面板

    // ---- 带值的手工开关 ----
    std::string scripts;       // VX_SCRIPTS=<脚本目录>
    std::string texDump;       // VX_TEXDUMP=<前缀>：方块贴图甩成 PPM
    std::string sbView;        // VX_SBVIEW=g,r：三维视图的列/行
    std::string sbDiv;         // VX_SBDIV=1：竖分割线（缺省横线）
    float       sbRot = 0.0f;  // VX_SBROT=<角度>：父级朝向
    bool        hasSbRot = false;
};

inline const Diag& diag() {
    static const Diag d = [] {
        using detail::envStr;
        using detail::envOn;
        Diag r;
        r.trace     = envStr("UI_TRACE") == "1";
        r.traceFrom = std::atoi(envStr("UI_TRACE_FROM_FRAME").c_str());
        {
            const int n = std::atoi(envStr("UI_TRACE_MAX").c_str());
            r.traceMax = (n > 0) ? n : 4000;
        }
        r.fontInc = envStr("UI_FONT_INC") != "0";

        r.meshLog   = envOn("VX_MESHLOG");
        r.worldPerf = envOn("VX_WORLDPERF");
        r.drawLog   = envOn("VX_DRAWLOG");
        r.spin      = envOn("VX_SPIN");

        r.pageTest   = envOn("VX_PAGETEST");
        r.canvasTest = envOn("VX_CANVASTEST");
        r.modTest    = envOn("VX_MODTEST");
        r.gizTest    = envOn("VX_GIZTEST");
        r.sbLayer    = envOn("VX_SBLAYER");
        r.sbNest     = envOn("VX_SBNEST");
        r.sbPanel    = envOn("VX_SBPANEL");

        r.scripts = envStr("VX_SCRIPTS");
        r.texDump = envStr("VX_TEXDUMP");
        r.sbView  = envStr("VX_SBVIEW");
        r.sbDiv   = envStr("VX_SBDIV");
        const std::string rot = envStr("VX_SBROT");
        if (!rot.empty()) { r.hasSbRot = true; r.sbRot = (float)std::atof(rot.c_str()); }
        return r;
    }();
    return d;
}

}   // namespace ui
