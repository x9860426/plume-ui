#pragma once
// ============================================================
// 启动页（AppContent "start"，启动默认打开）
//
// 主区只有两个控件，全部居中画在下半屏：
//   1) 账号下拉（DropdownSystem 系统派发；选项 = 本机账号表账号）
//   2) 进入游戏（统一按钮系统，强调变体）
//   3) 协议同意行（复选框 + 《开源协议》《言论规范》两个可点链接）：
//      未勾选时进入按钮为禁用态、点击不进入；协议正文是系统文字卡片窗
// 右上角另有五个图标入口（公告 / 账号 / 下载 / 版权 / 客服）：
//   图标 = assets/images/icons 下的 PNG（编译后随 assets 自动随包），
//   绘制走 ImageSystem（解码时面积平均抗锯齿），底板走 SDF 圆润包裹，
//   点击一律打开系统窗口（页面不自己造表单，也不自己造窗）。
// 页面不做背景图、不做装饰、不做表单；登录态由下拉选中的账号决定。
//
// 规范对照：
//   系统派发  → 下拉走 g_dropdowns（禁自绘按钮/自管展开/自画滚动条）；
//               按钮走 wctl::drawBtnAccent（禁自画底与边框）
//   几何单源  → computeLayout 一次算齐，render/update 只读
//   零硬编码  → 颜色全部 ThemeColors；圆角/线宽取 UiContext 派生值
//   账号单源  → 账号列表来自 account/LocalAccount（与底页面同一份表）
// ============================================================
#include "Element.h"
#include "Font.h"
#include "account/AccountPanel.h"
#include "../core/Input.h"
#include "../render/RenderDevice.h"
#include "win/UiContext.h"
#include "win/WindowInstance.h"
#include <chrono>
#include <string>
#include <vector>

namespace ui {

class StartPage {
public:
    StartPage();
    ~StartPage();

    void init(Font* font, Font* smallFont, Font* bigFont, int w, int h);
    void resize(int w, int h);
    void update(Input& in);
    void render(RenderDevice* dev);
    void collectText(std::string& out) const;

private:
    void computeLayout();       // 版式唯一计算点（下半屏居中栈 + 右上角入口）
    void reloadAccounts();      // 读本机账号表 → 下拉选项
    void applySelection();      // 选中账号 → 写全局登录态（单源）
    void enterGame();           // 进入游戏（切 "game"）
    void openTool(int index);   // 右上角入口 → 打开对应系统窗口
    void toggleAgree();         // 勾选切换（同时清掉上一轮提示）
    float agreeRowWidth() const; // 协议行总宽（纯查询：只读字体与缩放，不改状态）

    Font* font_ = nullptr;
    Font* smallFont_ = nullptr;
    Font* bigFont_ = nullptr;
    int w_ = 0;
    int h_ = 0;
    float scale_ = 1.0f;
    float lastUiScale_ = 0.0f;
    float lastBarH_ = 0.0f;

    // 帧时钟（steady_clock 真实步长）：悬浮窗淡入/弹出动画要真实 dt，
    // 传 0 会让窗口永远停在 alpha=0「看不见但占着」——必须逐帧取真值
    std::chrono::steady_clock::time_point lastFrameClock_;
    bool  hasLastFrameClock_ = false;
    float frameDt_ = 0.0f;

    AccountPanelState acctPanel_;   // 登录/注册面板（account/AccountPanel 唯一实现）

    WindowInstance vwin_;       // 页面虚拟窗（下拉系统按窗口归属续期状态）
    Rect dropRect_;             // 账号下拉按钮
    Rect enterRect_;            // 进入游戏按钮

    // ---- 协议同意行（进入游戏正下方：勾选框 + 一段可分段点击的说明文字）----
    // 分段矩形由 computeLayout 量宽后落位（行内既有普通文字又有链接，必须先量后画）
    Rect  agreeBox_;            // 勾选框
    Rect  agreeRow_;            // 整行可点区（勾选框 + 普通文字）
    Rect  agreeSeg_[4];         // 前缀 / 链接1 / 顿号 / 链接2
    Rect  agreeLinkHits_[2];    // 两个链接的可点区（上下略放宽，好点）
    bool  agreed_ = false;      // 是否已勾选同意（内存态：每次启动重新确认）
    bool  hoverAgree_ = false;
    int   hoverAgreeLink_ = -1;
    float agreeFontPx_ = 13.0f; // 当前协议行字号（窄窗口自动降字号）
    float layoutMeasureW_ = -1.0f; // 上次排版时量到的行宽（字宽一变就重排）
    float agreeShake_ = 0.0f;   // 未同意就点进入 → 整行轻微抖动（秒，衰减到 0）
    float agreeHintT_ = 0.0f;   // 提示剩余显示时间（秒，末段淡出）

    // ---- 右上角快捷入口（公告 / 账号 / 下载 / 版权 / 客服）----
    // 版式产物：一块可点区域（底板 + 文案）与图标绘制区，顺序与入口表一致
    std::vector<Rect> toolHits_;
    std::vector<Rect> toolPlates_;
    int hoverTool_ = -1;

    std::vector<std::string> names_;      // 账号名（下拉选项文本源）
    std::vector<const char*> items_;      // 选项指针数组（DropdownRequest 要求）
    std::vector<int> ids_;                // 账号本地 ID（选中写登录态用）
    int sel_ = 0;                         // 当前选中索引
    int lastAccountId_ = -1;              // 上次同步的登录账号（账号窗登录后刷新下拉）

    bool enterHover_ = false;
};

} // namespace ui
