#pragma once
// ============================================================
// UI 内核参数对外查询接口（设置行表登记期唯一出入口）
//
// 内核参数的真身在 UiContext（UiContext.h → WinCommon.h → Font.h → stb），
// 设置行表在游戏侧登记，本接口以「参数编号 + 纯 float」暴露，避免登记代码
// 直接包含 UI 渲染头：
//   · 内核参数读写 → 转发到当前应用的 UiContext 字段（单源，无第二份状态）
//   · 主题名表/索引 → 转发到 Theme 单源（setCurrentTheme 唯一写路径）
//   · 控件风格名表 → 转发到 StyleTpl 单源
// 单树单引擎后同处一棵树，本接口是**直连函数**（不再是函数指针表 / 注入桥）。
// ============================================================

namespace ui {
namespace kernel {

// 内核参数编号（与 UiContext 字段一一对应；新增参数 = 这里加一项 +
// UiKernelApi.cpp 的成员表加一行，业务侧零改动）
//   连续量（float）与开关（bool）统一走 paramGet/paramSet：开关按 0/1 读写，
//   设置面板的 Slider/Toggle 行不必再分两套接口。
enum Param : int {
    PARAM_ROUND       = 0,   // 圆润强度 radiusScaleUser（0=直角，1=默认，2=极圆）
    PARAM_SHADOW      = 1,   // 阴影强度 shadowStrength（0=无阴影，1=默认）
    PARAM_THICKNESS   = 2,   // 线框粗细 thicknessUser（0=无线框，1=默认，2=极粗）
    PARAM_PAGE_ZOOM   = 3,   // 页面缩放 uiScaleUser（0.8~1.5，改后全应用自动重排）
    // ---- 内核开关（0/1；默认均为 1）----
    PARAM_SDF_AA       = 4,  // SDF 软边抗锯齿总开关 sdfAA
    PARAM_BASE_AA      = 5,  // 主界面层抗锯齿 baseAA
    PARAM_FLOATWIN_AA  = 6,  // 悬浮窗层抗锯齿 floatWinAA
    PARAM_CHECK_TICK   = 7,  // 复选框显示勾 checkboxShowTick
    PARAM_CIRC_GRAD    = 8,  // 圆形进度渐变 circGrad
    PARAM_TEXT_AUTOFIT = 9,  // 文本超界自动缩小 textAutoFit
    PARAM_COUNT        = 10,
};

// 读/写当前应用的内核参数（越界安全：读返回 0，写忽略）。
// 每帧现查「当前正在驱动的应用」——多应用架构下不会写到别的应用。

// ---- 控件风格族（编号 ⇄ StyleTpl.h 一一对应）----
// 「风格名表 + 档数」唯一单源 = StyleTpl.h；这里只做转发，禁止另建副本。
// 下拉语义：选项表**跳过游戏ID 0「系统跟随」**（全局字段没有更上层可跟随），
// 因此「下拉下标 == UiContext 存储的内部 0 基变体值」，读写零换算。
enum Style : int {
    STYLE_BUTTON       = 0,   // 按钮 btnStyle
    STYLE_SWITCH       = 1,   // 开关 switchStyle
    STYLE_SWITCH_EXTRA = 2,   // 开关图案 switchExtra
    STYLE_SLIDER       = 3,   // 滑条 sliderStyle
    STYLE_RING         = 4,   // 环形进度 ringStyle
    STYLE_SPLITTER     = 5,   // 分割线 splitterStyle
    STYLE_BALL         = 6,   // 悬浮球 ballStyle
    STYLE_SCROLLBAR    = 7,   // 滚动条 scrollbarStyle
    STYLE_CHECK        = 8,   // 复选框 checkStyle
    STYLE_DROPDOWN     = 9,   // 下拉按钮 dropdownStyle
    STYLE_PROGRESS     = 10,  // 条形进度 progressStyle
    STYLE_COUNT        = 11,
};

// 风格选项表（可直接用作 Item.options；静态持久指针）

// 主题：名称表（静态持久，直接用作 Item.options；注册期调用一次即可）
// + 当前索引读写（写走 ui::setCurrentTheme 唯一路径，越界忽略）
const char* const* themeNames();
int  themeCount();
int  themeIndex();
void setThemeIndex(int index);
// **用户主动切主题的唯一入口**（设置页外观的两颗按钮、外观风格下拉都走这里）：
// 内部仍是 setCurrentTheme 单源写入，成功（真的换了）后弹一条悬浮式文本
// 「切换成功：<主题名>」；失败/同名不弹。开机恢复存档（settings 的 win.theme）
// 不要用这个，否则每启动一次都会弹。
bool switchThemeByUser(int index);
// 重扫主题目录后调用：名称缓存作废，下一帧 themeNames() 重建（名字可能被新 JSON 改过）
void refreshThemeNames();

} // namespace kernel
} // namespace ui
