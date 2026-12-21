#pragma once
// WinHandlers_ModPage 内部共享头（2026-11-27 由单文件拆分生成）。
// 只许 ModPage_*.cpp include；对外接口仍走 WinHandlers.h。
// State / 类型 / 常量 / 全部函数原型在此单源，拆分文件里不许再写第二份。
// 顺序铁律：值常量 → 类型 → 前置声明 → extern 可变全局 → 函数原型（默认参数只留在定义处）。

// 模组页（handler_mod_page）——工具条第 2 钮「模组」/ F5 打开的全屏工具页
//
// 2026-11-21 用户口径（最终形态）：
//   · 左侧一条**窄控制条**（不再按 5% 屏宽算 —— 用户「左给的区域太大了」）：
//     条宽 = 一枚方块钮 + 两侧内边距，竖排【1】【2】【关闭】；
//   · 右边三区是**竖着的三列**（左右并排、各自高瘦），不是三行 ——
//     用户「右 3 个区域是竖的不是横的」；两条竖分割线可左右拖动调宽度；
//   · 每列顶部一条横栏（kRegionHeadH），横栏最前面一枚正方形【+】；
//   · 【1】【2】= 列1 / 列2 隐藏显示；竖分割线拖到最小宽也直接隐藏 + 底部提示；
//   · 【+】按下打开「新建」悬浮窗（设置 / AI / 文件管理编辑，三个入口本轮均禁用）。
//
// 区域模型：三列各归一化宽度权重 w[3]（可见列恒和为 1，隐藏列 w=0），屏宽按权重切分。
// 风格：半脱离 UI 引擎 —— 颜色/透明度/圆角走引擎口径（颜色单源取主题），
// 内容照暗色透明调子画，不套引擎的窗口/卡片/标题栏构件。
// 提示胶囊自绘（全局 toast 在悬浮窗之前画，会被本页 40% 底压暗）。
#include "WinHandlers.h"
#include "WinControls.h"
#include "UiContext.h"
#include "UiTime.h"         // kHintStaySec：提示停留时长单源（本页提示胶囊也读它）
#include "LayerStack.h"
#include "RegionSystem.h"
#include "SliderSystem.h"
#include "SandboxSystem.h"
#include "LayerSetPanel.h"
#include "AssetPickPanel.h"
#include "WIVecParams.h"   // 矢量图参数范围唯一来源（面板与画板共用）
#include "ElemPropPanel.h"
#include "CtlParams.h"
#include "UiFonts.h"
#include "WindowManager.h"
#include "../Element.h"
#include "../Theme.h"
#include "../Font.h"
#include "ImageSystem.h"
#include "UiEngineContext.h"
#include "app/ContentRegistry.h"
#include "app/AppContent.h"   // ui::showToast：页内提示的唯一出口（TipSink 转发到这里）
#include "app/FaceTextures.h"
#include "app/IsoIcon.h"
#include "core/Assets.h"
#include "core/Log.h"          // UI_LOG_INFO/WARN（.mod 往返自检结果落日志）
#include "core/CrashReporter.h"
#include "platform/iface/IFileSystem.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <vector>

#include "ModPage_Types.h"   // 常量 + 类型（自包含头：可单独 include）

namespace ui {
namespace modpage {
struct CardItem {
    int         kind = 0;
    std::string id;
    std::string label;
    std::string icon;
    // 模组页分组展示用（内核框架页恒 0 / false，行为与以前完全一致）：
    //   badge 0=无角标 2=已覆盖（本模组有同名 lua） 3=未覆盖（内核独有）
    //   （旧值 1「新增」已废弃：模组自有条目本质是内核条目的复制一份，不打角标）
    int         badge  = 0;
    bool        fromMod = false;
    // 卡片左下角的基础色小圆点（方块 = --@color，道具 = 图标色）；a<=0 表示不画
    float       color[4] = {1.0f, 1.0f, 1.0f, 0.0f};
};

enum WIEditAnchor {
    kWIAncLeftTop = 0,
    kWIAncLeftMid,
    kWIAncLeftBottom,
    kWIAncRightTop,
    kWIAncRightMid,
    kWIAncRightBottom,
    kWIAncCount
};

enum WIEditAction {
    kWIEditActNone = 0,
    kWIEditActBack,
    kWIEditActUIFloat,
    kWIEditActLayerSet,
    kWIEditActUndo,
    kWIEditActRedo,
    kWIEditActAssetImg,     // 【元件】→ 素材选择下拉（图片/图标贴图）
    kWIEditActVector,       // 【矢量图】→ 同一块下拉，但只显示矢量图形（独立类型）
    kWIEditActText,         // 【文本】→ 直接落一块文本（字体/颜色/间距等走属性面板）
    kWIEditActInteract,     // 【交互】→ 交互模板选择面板（开关/滑动条/…）
    kWIEditActTpl,          // 【模板】→ 窗口模板面板（设置/关于/登录…整套层级）
    kWIEditActDemo          // 【演示】→ 以悬浮窗预览当前页（运行时同源绘制，含未保存改动）
};

struct WIEditBtnDef {
    int         anchor;    // 落在哪个锚点
    int         slot;      // 该锚点组内第几枚（0 起：竖排自上、横排自左）
    const char* icon;      // PNG 单源
    float       texFrac;   // 图形 / 纹理 实测占比（反折算用，png 四周有透明边）
    int         action;    // 见 WIEditAction
    const char* label;     // 钮下方常驻文字（图标认不准，必须带名）
    const char* tip;       // 点击提示（动作未定的先出这句）
    float       glyphScale; // 光学放大：bbox 占比一样的图标，笔画细/中空的（齿轮）看着偏小，单独补
};

struct WIEditAnchorStyle { float size; float cornerFrac; bool labelInside; };

struct WIGizBtnDef { const char* ico; const char* label; };

enum WITplKind {
    kTplSwitch    = wctl::CTL_SWITCH,     // 开关
    kTplSlider    = wctl::CTL_SLIDER,     // 滑动条
    kTplCounter   = wctl::CTL_COUNTER,    // 计数器
    kTplInput     = wctl::CTL_INPUT,      // 输入框
    kTplCheck     = wctl::CTL_CHECK,      // 复选框
    kTplDropdown  = wctl::CTL_DROPDOWN,   // 下拉按钮
    kTplSegmented = wctl::CTL_SEGMENTED,  // 分段按钮
    kTplTabH      = wctl::CTL_TAB_H,      // 页签·横向
    kTplTabV      = wctl::CTL_TAB_V,      // 页签·竖向
    // ---- 补收的 10 件（引擎已有实现，模板表扩到 19）----
    kTplProgress  = wctl::CTL_PROGRESS,   // 进度条
    kTplRing      = wctl::CTL_RING,       // 环形进度
    kTplPalette   = wctl::CTL_PALETTE,    // 调色板
    kTplSegV      = wctl::CTL_SEG_V,      // 分段按钮·竖
    kTplWinBtns   = wctl::CTL_WINBTNS,    // 窗口功能按钮
    kTplTextBtn   = wctl::CTL_TEXTBTN,    // 文本按钮
    kTplCells     = wctl::CTL_CELLS,      // 格子
    kTplScrollBox = wctl::CTL_SCROLLBOX,  // 滚轮容器
    kTplSandbox   = wctl::CTL_SANDBOX,    // 沙盘
    kTplDivider   = wctl::CTL_DIVIDER,    // 分割线
    kTplSuperBtn  = wctl::CTL_SUPER_BTN,  // 超级按钮（按钮交互 + 元件内容：png / 矢量图）
    kTplCount     = wctl::CTL_COUNT
};

struct WITqLayout {    Rect card, closeBtn, fontBtn, sizeMinus, sizeVal, sizePlus, colorRow, create;
    bool hasFonts = false;
};

// ---- 前置声明 ----
std::vector<WIFontEntry> wiFontOptions();

void showRegion(State& st, int idx);   // 定义在下方（「在 N 区域打开」要先亮出该列）

size_t wiUtf8End(const std::string& s, size_t i);

// ---- 可变全局（定义在对应 ModPage_*.cpp，此处 extern）----
extern Color g_wiPropPickColor;
extern Color g_wiTqPickColor;
extern float g_boxFillA;
extern Color g_boxColor;
extern Color g_fgColor;
extern int g_addTarget;

// ---- 函数原型（modpage 区；默认参数已剥离，留在定义处）----
std::string wiSystemFontRel();
std::vector<WIFontEntry> wiFontOptions();
std::string wiDefaultFontRel();
ui::Font* wiTextFont(RenderDevice* dev, const std::string& rel);
float bandWidth();
void saveCtl(ModSave& w, const wctl::CtlParams& p);
bool readCtl(ModRead& r, wctl::CtlParams& p);
std::string serializeLayers(const std::vector<State::WILayer>& layers, int canvasW, int canvasH);
bool parseLayers(const std::string& text, std::vector<State::WILayer>& out, int& canvasW, int& canvasH, std::string& err);
bool saveModPage(const std::string& path, const std::vector<State::WILayer>& layers, int w, int h,
                 int fit = 0);
bool loadModPage(const std::string& path, std::vector<State::WILayer>& layers, int& w, int& h,
                 std::string& err, int* fit = nullptr);
// Lua 页面表（契约见 08 分片 §6）→ WILayer 树。与 .mod 通路并列，纯数据解析，不绑玩法回调。
bool loadPageLua(const std::string& path, std::vector<State::WILayer>& layers, int& w, int& h,
                 std::string& err, int* fit = nullptr);
// WILayer 树 → Lua 页面表文本（阶段 3 导出；与加载器字段对称）。
std::string serializePageLua(const std::string& id, const std::string& name,
                             const std::vector<State::WILayer>& layers, int w, int h, int fit = 0);
std::string pageLuaPath(const std::string& id);
// 三级加载：mods/pages/ → userdata/mods/pages/ → assets/ui/pages/
bool loadPageWithFallback(const std::string& pageId, std::vector<State::WILayer>& layers,
                          int& w, int& h, std::string& err, int* fit = nullptr);
bool modSelfTest(std::string& err);
std::string trimSp(std::string s);
std::string serializeState(const State& st);
void applyStateText(State& st, const std::string& txt);
void loadStateFromDisk(State& st);
void saveStateToDisk(State& st);
std::vector<CardItem> cardsForTab(State& st);
// 当前工作区的模组目录（相对 exe；ws<=0 / 越界 → 空串）
std::string wsModRel(const State& st, int ws);
// 目录里的 *.lua → id（去扩展名；_ 开头的模板/注册表不参与）；判「已覆盖」用 hasLuaId
void listLuaIds(const std::string& rel, std::vector<std::string>& out);
bool hasLuaId(const std::string& rel, const std::string& id);
// 标签 → 模组目录里的子目录名（与内核 engine/* 一一对应）
const char* modSubDir(int tab);
// 任意模组目录的相对路径（userdata/mods/<dir>）与预览图绝对路径（无图/不存在 → 空串）
std::string modsDirRel(const std::string& dir);
std::string modCoverAbs(const std::string& dir, const std::string& coverName);
// 模组自有条目的 lua 相对路径（删「模组新建」组时只动这个文件）
std::string modItemRel(const State& st, const std::string& id);
// ---- 模组可视化信息面板（数据 + 几何单源；实现 = ModPage_State.cpp）----
const ModMeta& modMeta(State& st);                       // 清单（带缓存）
bool modMetaSet(State& st, const char* key, const std::string& value, std::string& err);
bool modEnabled(State& st);                              // 启用状态（带缓存）
void modSetEnabled(State& st, bool on);                  // 写 _enabled.txt + 更新缓存
void modCounts(State& st, int& selfN, int& coverN);      // 跨类目条数（带缓存）
const char* modTypeLabel(const std::string& type);       // texture→材质包 等
Rect modInfoRect(const Rect& side);                      // 面板整块（放不下返回零矩形）
Rect modEnableBtnRect(const Rect& side);                 // 启用/停用 钮
Rect modEditBtnRect(const Rect& side, int i);            // 0=改名 1=简介
// 该工作区 + 当前标签下，模组目录里的 lua id（带缓存，换工作区/标签才重扫）
const std::vector<std::string>& modIdsFor(State& st);
// 分组两条的条数：0=模组自有 1=内核（标题上显示用）
int modSelfCount(State& st);
int kernCount(int tab);

// ---- 【模组】页：磁盘全部模组 + 目录级操作（全部按「目录名」寻址，不认 baseWS）----
// 为什么要另一套：信息面板那组（modMeta / modEnabled / modCounts）都读「当前工作区」，
// 页面要一次管理所有模组、还能改别人，所以这里每个参数都带 dir，避免两套语义混用。
void modsRescan(State& st);                                             // 重扫磁盘（同时刷新 wsMods、修 baseWS）
ModMeta modMetaOfDir(const std::string& dir);                           // 读某个目录的 mod.lua（不缓存）
bool modMetaSetDir(const std::string& dir, const char* key,
                   const std::string& value, std::string& err);         // 写 name / desc
bool modEnabledOfDir(const std::string& dir);                           // 启用名单里有它？
void modSetEnabledDir(const std::string& dir, bool on);                 // 写 _enabled.txt
// 把某个模组目录设为当前工作区（等价于工作区下拉里选它），成功返回 true
bool modSetWorkspace(State& st, const std::string& dir);
bool modMoveToTrash(const std::string& dir, std::string& err);          // 移到 userdata/mods/_trash
int  modMoveManyToTrash(const std::vector<std::string>& dirs);          // 批量，返回成功数
// 选择（单选 = 只放 1 个；多选 = 增删）
bool modSelHas(const State& st, const std::string& dir);
void modSelToggle(State& st, const std::string& dir);
void modSelOnly(State& st, const std::string& dir);
void modSelClear(State& st);
int  modSelCount(const State& st);
std::vector<std::string> modSelDirs(const State& st);
// 网格 / 工具条几何（渲染、命中、悬停共用）
ModGrid modGrid(const Rect& area);
Rect modCardRect(const ModGrid& g, int i);
// 卡内分区（渲染 / 命中同源）：16:9 预览图区、左按钮（启用/停用）、右按钮（设为工作区）
Rect modCardCoverRect(const Rect& card);
Rect modCardToggleRect(const Rect& card);
Rect modCardWsRect(const Rect& card);
// 卡内「⋯」落点：名称行最右侧（不压在预览图上，免得垫暗底发黑）
Rect modCardMoreRect(const Rect& card);
int  modBarCount(const State& st);                                      // 1（多选）或 5（全选/启用/停用/删除/完成）
Rect modBarBtnRect(const Rect& area, const State& st, int i);
// 命中：屏幕点 → 卡片下标 + 部位（0 卡片 1 勾选框 2 更多钮）；不中返回 -1
int  modCardHit(const State& st, const Vec2& m, int& part);

// ---- 模组 16:9 预览图（暂时测试版：点图 → 系统选图 → 复制进模组目录 → 写 mod.lua 的 cover）----
// 图名带序号（cover_1.png、cover_2.png…）：ImageSystem 按「路径」缓存纹理，
// 同名覆盖会一直显示旧图，换名字最省事、也不用给图像系统加失效接口。
Rect modCoverRect(const Rect& cont);                                   // 模组设置卡里的 16:9 槽
const std::string& modCoverRel(State& st);                              // 当前工作区预览图的相对路径（无图 = 空）
bool modCoverSet(const std::string& dir, const std::string& srcPath,
                 std::string& err);                                    // 复制选中的图 + 写 cover 字段

// ---- 新建模组（可视化）：建目录 + 写 mod.lua + 加启用名单 ----
// dir 为空 = 按名称自动生成；返回实际目录名（失败返回空，err 里有原因）
std::string modCreate(const std::string& name, const std::string& dir,
                      const std::string& type, const std::string& version,
                      const std::string& desc, const std::string& coverSrc,
                      std::string& err);
std::string modSuggestDir(const std::string& name);                    // 名称 → 目录名（ASCII 化，避重）
// 分组条几何（渲染 / 命中 / 悬停三处共用，单源）
Rect itemGroupRowRect(const Rect& a);
Rect itemGroupBtnRect(const Rect& a, int i);
// 内容卡片右上角的「⋯」更多钮（方块 / 道具 / 3D方块；渲染、命中、悬停三处共用）
Rect itemCardMoreRect(const Rect& card);
// 内容卡片左上角的勾选框（多选模式才画；与【页面】卡片同一落点）
Rect itemCardChkRect(const Rect& card);
// 道具/3D方块多选：勾选集合（按内容 id），渲染、命中、条数共用
bool baseSelHas(const State& st, const std::string& id);
void baseSelToggle(State& st, const std::string& id);
void baseSelClear(State& st);
int  baseSelCount(const State& st);
std::vector<std::string> baseSelIds(const State& st);
// 道具页工具条是否显示（内核框架 + 前三类标签才给多选）
bool baseBarVisible(const State& st);
// 标题行右侧工具条占宽（给标题让位用；0 = 不显示）
float itemBarReservePx(const State& st);
// 伪 3D 缩略图：scope 空 = 内核（engine/blocks + engine/textures/blocks），
// 非空 = 模组包（<scope>/blocks + <scope>/textures/blocks）。列表卡片两种作用域都走这里。
// overlays = 吃不吃「启用模组」的贴图叠加层：
//   开发引擎里要吃（内核修改组看到的就是世界里的图 = 包对内核的覆盖结果）；
//   内核框架页不吃（那是底层本体，显示/修改都不许被包串味）。
uint32_t isoThumbForBlock(RenderDevice* dev, const std::string& id, int size,
                          const std::string& scope = std::string(), bool overlays = false);
// 格子里的方块图标（背包 / 快捷栏 / 创造背包共用）：方块一律按当前贴图现场生成，
// 并且吃「启用模组」的覆盖（= 世界里的样子）。道具 / 3D 方块返回 false，
// 让调用方照旧画各自的 png。
bool drawBlockItemIcon(RenderDevice* dev, const std::string& id, const Rect& dst, float alpha);
float visSum(const State& st);
void normalize(State& st);
bool itemHasPage(int itemId);
                                              // 设置 / 文件管理编辑 / 文件内容

// 该列「带页面」的标签个数：<=1 表示没有可切换对象，点它只能开/关
int pageItemCount(const State& st, int r);
int syncActive(State& st, int r);
int shownItem(const State& st, int r);
void openDocTab(State& st, int i, const std::string& path);
void removeItemAt(State& st, int i, int k);
void resolveDocClose(State& st);
void closeDocTabsFor(State& st, const std::string& path);
void resolveFileDelete(State& st);
void resolveFileOp(State& st, WindowInstance& win);
float contentLeft(const WindowInstance& win);
float regionLeft(const WindowInstance& win, const State& st, int idx);
float regionRight(const WindowInstance& win, const State& st, int idx);
bool regionBoxRect(const WindowInstance& win, const State& st, int i, Rect& out);
void setFraction(State& st, int idx, float frac);
void hideRegion(State& st, int idx, const char* tip);
void showRegion(State& st, int idx);
float bandRowH(int i);
void bandBtnRect(const WindowInstance& win, int i, Rect& out);
Rect addRect(const WindowInstance& win, const State& st, int idx);
std::string chipLabel(const ModItem& it);
float chipWidth(const State& st, int region, int k);
float chipContentW(const State& st, int region);
Rect chipsViewport(const WindowInstance& win, const State& st, int idx);
const char* chipsRegionId(int idx);
float chipsOffset(const WindowInstance& win, int idx);
bool chipRect(const WindowInstance& win, const State& st, int region, int idx, Rect& out, Rect& xBox, float offsetX);
void resolveChipDrop(const WindowInstance& win, const State& st, const Vec2& m, int& outR, int& outI);
void moveChip(State& st, int srcR, int srcI, int dstR, int dstI);
void drawSlotPill(RenderDevice* dev, float x, float y0, float y1, bool hot, const Color& fg, float alpha);
std::vector<std::string> wsModNames();
std::string wsLabel(const State& st);
std::string wsFullName(const State& st);
Rect itemWSDropRect(const Rect& a);
Rect itemWSListRect(const Rect& a, int n);
Rect itemWSItemRect(const Rect& a, int i);
Rect itemArea(const WindowInstance& win);
Rect itemSideRect(const Rect& a);
Rect itemTabRect(const Rect& a, int i);
// 页签表：内核框架 5 个内容类目；开发引擎 4 个（模组 / 标准方块 / 道具 / 3D方块）。
// 渲染、命中、标题三处都读这三个函数，避免"第几个页签对应哪一类"分叉。
int         baseTabCount(const State& st);
int         baseTabAt(const State& st, int i);        // -1 = 模组设置页
const char* baseTabLabel(const State& st, int i);
Rect itemContRect(const Rect& a);
Rect wiEditPageRect(const WindowInstance& win);
Rect wiEditPanelHost(const WindowInstance& win);
// ---- 沙盘画幅（沙盘设置窗与布局页画板共用；文案单源在这里）----
// 编辑画布恒定 1920×1080（16:9）：换窗口 / 换演示比例都不许动编辑布局
//（用户口径 2026-12-06：删掉「改画布比例」这套，但【演示】要能看别的比例）。
constexpr int kSbGuideN = 4;   // 0 关闭 / 1 十字 / 2 3×3 / 3 5×5
constexpr int kSbGuideTopN = 2; // 0 元素之下（最后面）/ 1 元素之上（最前）
constexpr int kSbRatioN = 5;   // 演示窗口比例：0 跟随当前窗口 / 1 16:9 / 2 16:10 / 3 4:3 / 4 21:9
const char* wiSbGuideName(int i);
const char* wiSbGuideTopName(int i);
const char* wiSbRatioName(int i);
Vec2  wiSbRatioSize(int i);                         // 该比例的演示画布尺寸（1920 基准宽 / 1080 基准高）
Vec2  wiDemoArtSize(WindowInstance& win);           // 【演示】用的画布尺寸（按 sbRatio；0 = 跟随显示区）
Vec2  wiEditArtSizeNow(WindowInstance& win);        // 布局页画幅：16:9 档 = 1920×1080；其余 = 模拟窗口画布
int   wiPageFitNow();                               // 当前布局适配档：0 等比留白 / 1 贴边重排
void  wiSetPageFit(int fit);                        // 解算前写入（编辑器按页、运行时按存档）
void  wiDrawComposeGuides(RenderDevice* dev, const Rect& art, int guide,
                          float alpha, float scale); // 沙盘辅助线：按档画 关闭/十字/3×3/5×5
// 16:9 安全区绿框：画布本身不是 16:9 时标出「最大 16:9 区域」。
// 编辑画布恒 16:9 → 编辑器里这个函数自己什么都不画；只有【演示】换成别比例时才看得见。
void  wiDrawSafeRatio(RenderDevice* dev, const Rect& art, float alpha, float scale);
// 「演示窗口比例」= 模拟演示的画幅：非 16:9 档时 wiEditArtSizeNow 直接返回模拟窗口画布，
// 元素按绑定（3×3 / 5×5）解算到模拟窗口的边上 —— 直接看就是预测，那档不许编辑。
const WIEditBtnDef* wiEditBtnDefs(int* outCount);
const WIEditBtnDef* wiEditBtnDefs();
int wiEditBtnCount();
WIEditAnchorStyle wiEditAnchorStyle(int anchor);
int wiEditAnchorSlots(int anchor);
Vec2 wiEditStep(int anchor);
float wiEditLabelRowH();
void drawWIEditLabel(RenderDevice* dev, const char* txt, const Rect& lr, float alpha, float px);
Rect wiEditAnchorRectRaw(const Rect& page, int anchor);
Rect wiEditAnchorRect(const Rect& page, int anchor);
Rect wiEditBtnRect(const Rect& page, int i);
int wiEditBtnHitAny(const Rect& page, const Vec2& m);
int wiEditBtnIndexByAction(int act);
bool wiEditBtnEnabled(const State& st, const WIEditBtnDef& d);
// 元素几何换算：dx/dy/w/h 都存「基准画板 1920×1080 的像素」。
//   整块画板 = 一张模拟窗口的界面，换画幅时**整体只乘一个因子**（等比取小，绝不拉扁）：
//     位置、尺寸、字号、行距、字距、描边、控件全用同一个 k → 缩放后相对关系不变、不会互相压住。
//   posMode 0 相对坐标（默认）→ 乘 k；posMode 1 绝对位置 → 不缩放（屏幕固定 UI 用）
float wiArtScale(int posMode);             // 顶层画板整体缩放因子（容器后代另有父级比例）
float wiArtKx();                           // 画板 x 轴「世界/设计」比例（相对坐标换算用）
float wiArtKy();                           // 画板 y 轴「世界/设计」比例
// 运行时页面窗：设定画板口径 + 整页解算（与编辑器同一套 wiResolveLayer）
void wiSetArtSize(const Vec2& sz);
// 编辑器「演示」：把当前页的内存层表交给 ui_page 悬浮窗预览（不保存、不读磁盘）。
// 关闭规则随 ui_page：页面自己有 winbtns 且 close 显示 → 点关闭钮；没有 → 点窗外关闭。
void openLayersWindow(const std::vector<State::WILayer>& layers, int designW, int designH);
void wiResolveAllLayers(State& st);
float wiLayerScaleNow(const State::WILayer& L); // 元素实际设计→世界比例，文字也用它
Vec2 wiArtSizeNow();                       // 当前画板尺寸（跟随窗口时会变）
Vec2 wiLayerSizeNow(const State::WILayer& L);   // 元素当前世界尺寸（与偏移同一个 k）
Vec2 wiLayerOffPx(const State::WILayer& L);
Vec2 wiLayerCtr(const State::WILayer& L);float wiLayerAngW(const State::WILayer& L);     // 世界角度（父级朝向 + 自己 ang）
float wiAxisStepK(const State::WILayer& L, bool vertical);            // 世界像素→设计像素 的除数（拖动反算）
Vec2 wiLayerPivotW(const State::WILayer& L);    // 旋转轴心的世界坐标（rotPivot 九点）
void wiLayerSetAngleKeepPivot(State::WILayer& L, float newAng);   // 改角度：轴心钉住不动
Vec2 wiLayerOffForCenter(const State::WILayer& L, const Vec2& c);   // 中心 → dx/dy（唯一反算口）
void wiLayerSetCenter(State::WILayer& L, const Vec2& c);
// 布局解算：白色模拟窗口 → 父级 → N 级子级，每帧（及每次输入前）重算一次
//   参考框 = 有父级 ? 父级矩形 : 画板矩形；位置百分比、尺寸整体因子 k、锚点 grid(3/5)
void wiLayoutResolve(State& st);
// 父级姿态跟随：只服务旧的普通父子；滚轮容器后代由 wiLayoutResolve 直接按父参考框解算
void wiChildrenFollow(State& st);
int  wiAncRemap(int fromGrid, int anch, int toGrid);   // 3×3 ↔ 5×5 换网格时就近换算锚点
void wiLayerCornersW(const State::WILayer& L, Vec2 q[4]);
void wiGizDir(int i, float& fx, float& fy);
void wiGizHandlesW(const State::WILayer& L, Vec2 out[8]);
// 多选整组外框（2 块及以上）：所有可见成员的世界 AABB；没成组返回 false
bool wiGroupFrameGet(const State& st, Vec2& mn, Vec2& mx);
// 组外框的 8 个手柄（轴对齐 AABB，顺序同 wiGizDir）
void wiGroupHandlesW(const Vec2& mn, const Vec2& mx, Vec2 out[8]);
// 组旋转柄的屏幕位置（组框上边中点再往上 30*scale 像素）；渲染与命中同一份
Vec2 wiGroupRotScreen(const SandboxHandle& h, const Vec2& mn, const Vec2& mx, float sc);
SandboxHandle wiEditHandle(const WindowInstance& win);
void wiFillQuad(RenderDevice* dev, const Vec2 q[4], const Color& col, uint32_t tex = 0);
// 矢量图的形状参数（只定「画哪种形状」，怎么画归渲染系统 Element.cpp: fillRoundedPolygon）
// 边数范围唯一来源见 WIVecParams.h
constexpr int   kWIVecSidesMin   = wi::kSidesMin;
constexpr int   kWIVecSidesMax   = wi::kSidesMax;
constexpr float kWIVecSqStart    = -45.0f;  // 方形首角角度（四角正好落在元素框四角）
constexpr float kWIVecPolyStart  = -90.0f;  // 三角/多边形首角角度（尖朝上）
constexpr int   kWIVecCircleSides = 64;     // 「圆」用的边数（可拉伸成椭圆）
Color wiLayerTint(const State::WILayer& L, float ea);
void wiStrokeSeg(RenderDevice* dev, const Vec2& a, const Vec2& b, float thick, const Color& col);
const WIGizBtnDef* wiGizBtnDefs();
void wiDrawIconPng(RenderDevice* dev, const char* png, const Rect& box, float alpha, const Color& tint, float target = 0.56f);
void wiGizBarRects(const SandboxHandle& h, const State::WILayer& L, float s, Rect out[7]);
// 按钮条的锚（用户口径 2026-12-07「多项情况下那 6 选项长期显示」）：
//   多选 ≥2 = 整组外框；否则 = 主选中块（wiGizSel 失效时退到多选里第一块）→ 条子不会因点空白消失。
int  wiBarAnchorIdx(const State& st);
bool wiBarAnchorBox(const State& st, Vec2& mn, Vec2& mx);
void wiGizBarRectsBox(const SandboxHandle& h, Vec2 wmn, Vec2 wmx, float s, Rect out[7]);
Vec2 wiScreenToWorld(const SandboxHandle& h, const Vec2& m);
bool wiLayerHitWorld(const State::WILayer& L, const Vec2& w);
void wiGizBegin(State& st, const SandboxHandle& h, const Vec2& m, int sel, int kind, int handle);
int wiEditRowOf(const State& st, int id);
// 滚轮容器内嵌编辑：当前根、作用域过滤、进入/逐层返回、新增行自动挂到根下
int  wiEditRootId(const State& st);
bool wiEditInScope(const State& st, const State::WILayer& L, bool includeRoot = true);
// 渲染口径：主页面锁定后代可见不可选；内部编辑只画作用域（见 ModPage_Layout.cpp 注释）
bool wiEditRenderable(const State& st, const State::WILayer& L);
void wiEditEnterContainer(State& st);
// 【进入】的唯一判定（渲染置灰与点击派发共用这一份）：容器型（滚轮容器/沙盘）或有子元素的元素。
// 文本/元件/矢量图这类叶子不给进——没有内部内容可摆。
bool wiLayerCanEnter(const State& st, const State::WILayer& L);
// 这块是不是容器（滚轮容器 / 沙盘）：绑定排版、裁剪框、可容纳子元素都读这一份。
bool wiLayerIsContainer(const State::WILayer& L);
// 下面五条是解算内部的容器型判定（ModPage_Resolve.cpp 实现，ModPage_Gizmo.cpp 复用）：
// 分割线 / 滚轮容器 / 折叠卡 / 折叠框架 / 是以上任一种。只判类型，不看状态。
bool wiIsSplitContainer(const State::WILayer& L);
bool wiIsScrollContainer(const State::WILayer& L);
bool wiIsFoldContainer(const State::WILayer& L);
bool wiIsFoldFrameContainer(const State::WILayer& L);
bool wiIsContainerLayer(const State::WILayer& L);
// 这一块是不是当前编辑作用域的根（根不可选、不可拖动）
bool wiIsEditRoot(const State& st, int id);
// 这块是不是「被分割线接管的子级」（父级是分割线且在前两槽）：编辑页据此禁止直接移动/拉伸/旋转。
bool wiLayerBoundToSplit(const State& st, const State::WILayer& L);
// 这块是不是「折叠框架的子级」（父级是折叠框架）：位置/宽度由框架自动排序接管，禁止直接移动/拉伸。
bool wiLayerInFoldFrame(const State& st, const State::WILayer& L);
// 这块是不是「被折叠卡片收起来的后代」：祖先有折叠态折叠卡 → 主画板不画、不命中（进入内部编辑则照常显示）。
bool wiLayerFoldedAway(const State& st, const State::WILayer& L);
// 世界点是否落在折叠卡标题条内（考虑旋转）：点标题条 = 切换展开/折叠。
bool wiFoldHeadHit(const State::WILayer& L, const Vec2& wp);
void wiEditExitContainer(State& st);
void wiEditDeleteSel(State& st);
void wiEditCopyLayerRow(State& st, int row);
void wiEditDuplicateSel(State& st);
const wctl::CtlDef& wiTplDef(int tpl);
void wiEditOpenProp(State& st);
// 分割线「绑定1/绑定2」候选：整个画板的元素（排除分割线自己与其祖先，避免成环），面板每帧灌一次。
void wiEditFillBindList(State& st);
void wiEditApplyProp(State& st);
void wiEditEditSel(State& st);
void wiEditToggleMulti(State& st);
// 集体编辑面板（多选 ≥2 点【编辑】）：对齐 6 种 + 等间距 2 种
void wiGroupPanelRender(RenderDevice* dev, WindowInstance& win, const Rect& page, State& st, float alpha);
bool wiGroupPanelClick(State& st, WindowInstance& win, const Rect& page, const Vec2& m);
void wiGroupApply(State& st, int idx);   // 0 左 1 横中 2 右 3 上 4 纵中 5 下 6 横向等距 7 纵向等距
// 矢量「圆角随放大」关闭时的固化半径（设计像素）：Fix 只补没固化的，Reset 按当前比例×短边全重算
void wiVecRadiusFix(State::WILayer& L);
void wiVecRadiusReset(State::WILayer& L);
// 文档级撤销（唯一栈，元素 + 层级树同批快照；撤销/重做不退出编辑页）
void wiDocUndoPush(State& st);           // 改动前压一份（重复调用按一次操作去重由调用方保证）
void wiDocUndoPushTag(State& st, int tag); // 同类连续操作 0.3s 内合并（拖滑块不刷满历史）
bool wiDocUndo(State& st);
bool wiDocRedo(State& st);
bool wiDocCanUndo(const State& st);
bool wiDocCanRedo(const State& st);
int  wiLayerIndexById(const State& st, int id);   // 按元素 id 找下标（撤销后找回选中）
bool wiEditIsMulti(const State& st, int id);
int wiEditBarHit(const SandboxHandle& h, const State& st, const Vec2& m);
bool wiEditBarDispatch(State& st, WindowInstance& win, const SandboxHandle& h, int idx, const Vec2& m);
bool wiEditSelectedPress(State& st, WindowInstance& win, const Vec2& m);
bool wiEditGizmoPress(State& st, WindowInstance& win, const Vec2& m);
bool wiEditGizmoDrag(State& st, WindowInstance& win, const Vec2& m);
// 分割线（二分容器）拖缝：命中缝热区 → 进入 wiGiz=4，拖动改 splitRatio。sel 不是分割线时直接返回 false。
bool wiDivSeamBegin(State& st, const SandboxHandle& h, const Vec2& m, int sel);
void wiEditCreateWidget(State& st, int tpl);
// 窗口模板：一键创建整套预设图层树（底板 + 子控件，带层级关系）。idx 见 kWindowPresets。
int  wiWindowPresetCount();
const char* wiWindowPresetName(int idx);
void wiCreateWindowPreset(State& st, int idx, float scale);
// 模板预览面板：选模板后按倍率预览整套 UI，再创建（避免固定小尺寸、事后手动放大）
void wiRenderWTPreview(RenderDevice* dev, const Rect& page, State& st, float alpha);
bool wiWTPreviewClick(State& st, const Vec2& m);
// 待定放置：点模板卡片直接在画板生成整套（虚拟区域，无父子绑定）并进入待定态，可拖手柄等比缩放/移动，确定固化。
void wiPlaceBegin(State& st, int presetIdx);
void wiPlaceApply(State& st);                  // 按（预设、倍率、区域中心）绝对重算整套（缩放/移动共用）
void wiPlaceScaleBy(State& st, float ratio);   // 按比例等比缩放整套（底板 + 控件 + 字号），中心不动
void wiPlaceCommit(State& st);                 // 确定：退出待定态
void wiPlaceCancel(State& st);                 // 取消：删除整套
void wiPlaceBarRects(const SandboxHandle& h, const State::WILayer& L, float s, Rect out[2]);
int  wiPlaceBarHit(const SandboxHandle& h, const State& st, const Vec2& m);
void wiEditCreateLayer(State& st, int kind, const std::string& rel, const std::string& nm, float w, float h);
void wiEditOpenPage(State& st, const std::string& id);

// ---- 页面库本地持久化（userdata/mods/pages/：index.txt + 每页 <id>.mod）----
// 存 = 页面列表（wiPageList）+ 每页图层（wiPages）；读 = 启动时整库装回。
void wiPagesLoadAll(State& st);                        // 读索引 + 每页 .mod → wiPageList/wiPages
void wiPagesSaveIndex(const State& st);                // 只写索引（改名/新建/删除后）
bool wiPagesSaveOne(State& st, const std::string& id); // 把 wiPages[id] 存成 <id>.mod
void wiPagesDeleteFile(const std::string& id);         // 删除该页 .mod 文件

// ---- 页面卡片几何 / 选择 / 改名 / 删除（唯一实现 = ModPage_Pages.cpp）----
// 卡片内部四块（封面 / 名字 / 勾选框 / 更多钮）一律由这张卡的矩形派生：
// 渲染、命中、悬停三处都调这里，禁止再往 State 里塞三组矩形（旧版的错源）。
struct WIPageCardBox {
    Rect card;      // 整张卡（= itemCardRects[i]）
    Rect cover;     // 封面（卡内缩 6）
    Rect name;      // 卡下方名字行
    Rect chk;       // 左上勾选框
    Rect more;      // 右上「更多」钮
};
WIPageCardBox wiPageCardBox(const Rect& cardRect);

// 多选工具条（多选 / 删除选中(N) / 完成）：固定在左栏左下角，竖向堆叠、底对齐。
// 渲染、点击、悬停三处共用这一份几何（传入 itemSideRect(area)）。
struct WIPageBar {
    Rect multi;  bool hasMulti = false;   // 未进多选模式：「多选」
    Rect del;    bool hasDel = false;     // 多选模式且有选中：「删除选中(N)」
    Rect done;   bool hasDone = false;    // 多选模式：「完成」
};
WIPageBar wiPageBarBox(const Rect& side, int selCount, bool multi);
// 道具 / 3D 方块的同一套工具条（内核框架下）：
WIPageBar itemBaseBarBox(const Rect& area, const State& st);

bool  wiPageSelHas(const State& st, const std::string& id);
void  wiPageSelToggle(State& st, const std::string& id);   // 勾选切换（顺手进入多选模式）
void  wiPageSelClear(State& st);                            // 清空选择 + 退出多选模式
void  wiPageSelPrune(State& st);                            // 剔除已不存在的 id（删除后调）
int   wiPageSelCount(const State& st);                      // 有效选中数
std::vector<std::string> wiPageSelIds(const State& st);     // 有效选中 id 列表

const State::WIPageEntry* wiPageFind(const State& st, const std::string& id);

// ---- UI ID（每页一个主 id；Lua 表键 / .mod 文件名 / index 条目共用，显示名另存）----
// 格式（用户口径）：分类前缀 + "_i_" + 十进制序号（32 位无符号，1..4294967295），
// 如 float_i_1。显示用十进制、不写二进制；序号全局唯一，建页时生成，之后不改。
bool wiPageIdTaken(const State& st, const std::string& id);
std::string wiPagesNewId(const State& st);
unsigned int wiPageIdSerial(const std::string& id);   // 十进制序号 → uint32（命名用）
bool wiPageIdIsNewFormat(const std::string& id);      // 旧档 page_1 这类 → false（读档时迁移）

// 元素 id（子 id）：<页面主id>_<元素稳定序号>，如 float_i_1_5。唯一实现见 ModPage_Pages.cpp。
std::string wiElemUiId(const std::string& pageId, int elemSeq);

// 改名：空名 / 与其他页重名 → false 并填 err（不改数据）；成功写 index.txt
bool wiPagesRename(State& st, const std::string& id, const std::string& rawName, std::string& err);
// 删除：单一实现（正在编辑的页先退出 + 删 .mod + 从列表剔除 + 写 index + 清选择）
int  wiPagesDeleteByIds(State& st, const std::vector<std::string>& ids);
// 复制一份：整页图层原样复制成一个新页（新 id / 原名 +「副本」），落盘并返回新 id；失败返回空串
std::string wiPagesDuplicate(State& st, const std::string& id);

void wiEditSyncLayers(State& st);
void wiEditConsumePick(State& st);
// 槽位图标写回唯一实现（旧素材面板 / 独立图标窗共用）：value = png 相对路径 或 shape:xxx
void wiWriteSlotIcon(State& st, const std::string& value);
void wiWriteButtonIcon(State& st, const std::string& value);   // 按钮：写 `图标|文本` 的前半段
// 一个字符一个字符地画 —— 字间距、描边（八个方向的偏移）、粗体（一次微偏移加粗）
// 都靠这个粒度实现；整段画的话这三样都没处放。
// 返回「下一个字符的起始下标」（不是字节长度）。长度 = 返回值 - 当前下标。
// 名字带 End 就是为了防止再被当长度用——上一版正是这里把长度当成了下标，
// 导致沙盘文本里第 2、3 个字解码成乱码 → 全显示「?」（属性面板却正常）。
size_t wiUtf8End(const std::string& s, size_t i);
void wiDrawTextLayer(RenderDevice* dev, const SandboxHandle& h, const State::WILayer& L, float alpha);
// 单个元素的「画什么」唯一实现：矢量 / 贴图 / 文本 / 控件 / 占位。
// 编辑器布局页与运行时页面窗共用；h = 调用方的沙盘视图（决定世界→屏幕换算）。
void wiDrawLayerContent(RenderDevice* dev, const State::WILayer& L,
                        const SandboxHandle& h, float alpha, bool editorRoot);
Rect wiTplPickerRect(const Rect& page, const Rect& btn);
Rect wiTplCardRect(const Rect& panel, int i);
void wiRenderTplPicker(RenderDevice* dev, const Rect& page, const Rect& btn, State& st, float alpha);
bool wiTplClick(State& st, const Vec2& m);
// 窗口模板面板：右中【模板】钮拉出，点卡片生成整套预设图层树
Rect wiWinTplPickerRect(const Rect& page, const Rect& btn);
void wiRenderWinTplPicker(RenderDevice* dev, const Rect& page, const Rect& btn, State& st, float alpha);
bool wiWinTplClick(State& st, const Vec2& m);
void renderWIEditPage(RenderDevice* dev, WindowInstance& win, State& st, float alpha);
int wiTabCount();
const char* wiTabLabel(int i);
std::vector<CardItem> cardsForWiTab(const State& st);
void drawAddButtons(RenderDevice* dev, const WindowInstance& win, const State& st, float alpha, const Color& fg);
void drawChips(RenderDevice* dev, const WindowInstance& win, const State& st, int i, float alpha, const Color& fg, float offsetX);
float wiFitPx(const char* utf8, float px, float maxW);
WITqLayout wiTqLayout(const Rect& q);
float wiTqHeight();
void wiTqFontPopup(const Rect& btn, const Rect& page, int n, int& vis, Rect& pop);
void wiRenderTextQuick(RenderDevice* dev, WindowInstance& win, State& st, float alpha);
bool wiTqClick(State& st, WindowInstance& win, const Vec2& m);
// ---- 窗口模板预设表（2026-12-03 由 ModPage_Tpl.cpp 拆出单源；表本体定义在
// ModPage_Tpl_WinTpl.cpp，预览渲染/字形预热在 ModPage_Tpl_Draw.cpp 跨文件读）----
// 一个子控件：kind 0 图片 / 1 矢量 / 2 文本 / 3 交互；tpl 交互模板；shape 矢量形状；
// text 文字；x/y/w/h 相对窗口左上设计像素；fs 字号；al 对齐；val 数值/开关；idx 段选；
// seg 分段/页签段数；tint 矢量/文本色。
struct WPC {
    int   kind;
    int   tpl;
    int   shape;
    const char* name;
    const char* text;
    float x, y, w, h;
    float fs;
    int   al;
    float val;
    int   idx;
    int   seg;
    Color col;
};
struct WPreset {
    const char* name;
    const char* id;
    float w, h;
    const WPC* cs;
    int n;
};
extern const WPreset kWindowPresets[];
// ---- 编辑器叠加/工具栏/容器顶条/诊断（ModPage_Tpl_Overlays.cpp 定义，renderWIEditPage 调用）----
void wiEditOverlays(RenderDevice* dev, WindowInstance& win, const Rect& page, State& st, float alpha);
void wiEditToolbar(RenderDevice* dev, const Rect& page, State& st, float alpha);
void wiEditRootChips(RenderDevice* dev, const Rect& page, State& st, float alpha);
void wiEditDiagnostics(State& st);
} // namespace modpage
bool canvasModSave(modpage::State& st);

bool canvasModLoad(modpage::State& st);

constexpr const char* kCanvasModPath = "userdata/mods/canvas.mod";

// ---- 函数原型（ui 区：模组窗 handler 入口等）----
// 2026-12-08：模组页对外接口（renderModPage / clickModPage / modPageFgColor 等 26 条）的原型
// 只在 WinHandlers.h 声明一次（本头已 include 它），此处不再重复第二份。
// 只有「只在本目录 ModPage_*.cpp 之间用」的才留在这个内部头里。
void drawBand(RenderDevice* dev, WindowInstance& win, modpage::State& st, float alpha);
} // namespace ui
