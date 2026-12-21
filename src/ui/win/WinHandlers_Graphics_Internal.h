#pragma once
#include "WinHandlers.h"
#include "UiContext.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "LayerStack.h"
#include "WindowManager.h"
#include "WinControls.h"
#include "StyleTpl.h"
#include "UiFonts.h"
#include "UiKernelApi.h"   // 主题名表 / 主题索引（F4「外观 · 风格」下拉）
#include "WindowButtons.h"
#include "app/AppWindow.h"
#include "config/FpsQualityApi.hpp"
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ui {

namespace gset {

static constexpr int MAX_PAGES = 8;
static constexpr int MAX_ROWS = 256;   // 界面页 + 操作页全量序列化共用；加新行时留余量（陀螺仪 +7 行）
static constexpr int MAX_CARDS = 48;

namespace metrics {
constexpr float kNavW        = 150.0f;
constexpr float kNavInset    = 10.0f;
constexpr float kNavTop      = 64.0f;
constexpr float kNavItemH    = 54.0f;
constexpr float kNavItemGap  = 6.0f;
constexpr float kPad         = 20.0f;
constexpr float kContentTop  = 34.0f;
constexpr float kContentBot  = 10.0f;
constexpr float kTitleTop    = 16.0f;
constexpr float kTitleH      = 30.0f;
constexpr float kCardPad     = 16.0f;
constexpr float kCardBgAlpha     = 210.0f;
constexpr float kCardBorderAlpha = 70.0f;
constexpr float kCardTitleH  = 30.0f;
constexpr float kCardRadius  = 10.0f;
constexpr float kCardGap     = 12.0f;
constexpr float kRowH        = 34.0f;
constexpr float kSectionH    = 30.0f;
constexpr float kHintH       = 26.0f;
constexpr float kCtrlW       = 210.0f;
constexpr float kValW        = 56.0f;
constexpr float kLabelGap    = 12.0f;
constexpr float kSliderTrackH = 8.0f;
constexpr float kSliderHitPad = 8.0f;
constexpr float kToggleW     = 50.0f;
constexpr float kToggleH     = 26.0f;
constexpr float kCheckSize   = 22.0f;
constexpr float kCheckTextGap = 6.0f;
constexpr float kComboH      = 26.0f;
constexpr float kStepW       = 150.0f;
constexpr float kStepBtnW    = 30.0f;
constexpr float kBtnW        = 120.0f;
constexpr float kBtnH        = 26.0f;
constexpr float kStepRowBtnW = 56.0f;
constexpr float kStepRowValW = 84.0f;
constexpr float kStripGap    = 8.0f;
constexpr float kFontNav       = 15.0f;
constexpr float kFontNavSub    = 10.5f;
constexpr float kFontHeadTitle = 19.0f;
constexpr float kFontCardTitle = 14.5f;
constexpr float kFontSection   = 12.5f;
constexpr float kFontValue     = 12.0f;
constexpr float kLabelGapAfter    = 6.0f;
constexpr float kStepGroupRatio   = 0.45f;
constexpr float kSliderFixedRatio = 0.60f;
constexpr float kHintTextPad  = 4.0f;
constexpr int   kMaxHintLines = 8;
constexpr int   kHintBufBytes = 512;
constexpr float kCardHeadH   = 34.0f;
constexpr float kMarkW       = 22.0f;
constexpr float kNavTextPadX = 12.0f;
constexpr float kNavTextTop  = 8.0f;
constexpr float kNavTextH    = 20.0f;
constexpr float kNavSubTop   = 28.0f;
constexpr float kNavSubH     = 16.0f;
constexpr float kNavBarW     = 3.0f;
constexpr float kNavBarInsetY = 12.0f;
constexpr float kNavBarGapX  = 4.0f;
constexpr float kNavRadius   = 8.0f;
constexpr float kNavPanelRadius = 12.0f;
// 卡片头的问号按钮（说明文字的家）：边长与折叠标记同档，位置在标记左边一格
constexpr float kHelpSize    = 18.0f;
constexpr float kHelpGap     = 8.0f;
constexpr float kHelpBubblePad = 10.0f;
} // namespace metrics

struct PageDef {
    const char* nav;
    const char* sub;
    const char* key;
};

struct SettingsVariant {
    const PageDef* pages;
    int pageCount;
    const char* headTitle;
    const char* regionId;
    // 右上角「标准 ↔ 透明全屏」形态开关 + 全屏态的「一行 2 选项」开关挂不挂。
    // 由变体自己声明（设置页、模组参数页 = true；沙盘设置那种嵌在别处的页 = false），
    // 渲染 / 点击 / 悬停三处都只读这一位 —— 不再在系统派发里按变体名逐个判断。
    bool fsToggle = false;
};

struct Layout {
    Rect nav;
    Rect navItem[MAX_PAGES];
    Rect title;
    Rect foldBtn;
    Rect scrollR;
    float contentX = 0.0f;
    float contentW = 0.0f;
};

enum RowKind { RK_GROUP, RK_SECTION, RK_DROPDOWN, RK_SLIDER, RK_TOGGLE, RK_CHECKS, RK_BUTTON, RK_READOUT, RK_HINT,
               RK_STEPPER, RK_SLIDERSTEP, RK_BTNSTRIP, RK_STEPQUICK };
enum RowAct  { RA_NONE = 0, RA_MODE, RA_FULLSCREEN,
               RA_FRAME_WIN, RA_FRAME_ENGINE, RA_FRAME_NONE };

struct Row {
    RowKind kind = RK_GROUP;
    const char* label = nullptr;
    const char* const* items = nullptr;
    int itemCount = 0;
    int* itarget = nullptr;
    bool* idirty = nullptr;
    RowAct act = RA_NONE;
    float* ftarget = nullptr;
    float fmin = 0.0f, fmax = 1.0f;
    float fstep = 1.0f;
    float vscale = 1.0f;
    const char* fmt = "%.1f";
    bool defer = false;
    bool* btarget = nullptr;
    const RowAct* acts = nullptr;
    void* self = nullptr;
    float (*get)(void*) = nullptr;
    void (*set)(void*, float) = nullptr;
    void (*reset)(void*) = nullptr;
    void (*press)(void*) = nullptr;
    void (*read)(void*, char*, int) = nullptr;
    void (*const* presses)(void*) = nullptr;
    bool em = false;
    bool secOpen = false;
    // 条件显示：非空时，只有 *showIf 为真才渲染/可点这一行（整行不占高度）。
    // 用途：开关关闭时把它的调节滑条一起收起来，避免"关着还能拖"的无效项。
    const bool* showIf = nullptr;
    // 持久化键（assets/config/ui_settings.txt 的 key）：非空即自动存取，
    // 空 = 不持久化（按钮/提示/只读行，或已由别处单源落盘的项）。
    const char* key = nullptr;
};

struct State {
    int hoverNav = -1;
    int hoverCard = -1;
    int hoverSection = -1;
    int mode = -1;
    bool modeDirty = false;
    int themeSel = 0;            // 「外观 · 风格」下拉的当前主题索引（写回走 setCurrentTheme 单源）
    bool themeDirty = false;
    int res = 0;
    bool resDirty = false;
    int gameRes = 0;
    bool gameResDirty = false;
    int cap = 1;
    bool capDirty = false;
    int  backend = 0;
    bool backendDirty = false;
    int dragRow = -1;
    int  fontSel = -1;
    bool fontDirty = false;
    bool hoverSlider = false;
    int hoverRow = -1;
    int hoverPart = -1;
    int hoverCheck = -1;
    int hoverStripRow = -1;
    bool hoverFold = false;
    // ---- 悬浮窗形态（用户 2026-12-10）----
    // 0 = 标准模式（当前小窗，系统底板 + 标题栏）
    // 1 = 透明全屏模式（铺满视口、不画系统底板、自己画整屏 40% 黑底）
    int   fsMode = 0;
    bool  hoverFs = false;        // 光标在右上角形态开关上
    // 全屏态「右侧参数区一行 2 选项」开关（右上角形态开关左边一格，用户 2026-12-10）
    bool  fsTwoCol = false;
    bool  hoverFsTwoCol = false;
    // 说明文字（原 RK_HINT 那堆"废话文学"）收进卡片头的问号里（用户 2026-12-10）：
    // hoverHelp = 鼠标停留的卡片；helpCard = 触摸点开后钉住显示的卡片（再点一次收起）
    int   hoverHelp = -1;
    int   helpCard = -1;
    float fsKeepX = 0.0f, fsKeepY = 0.0f, fsKeepW = 0.0f, fsKeepH = 0.0f;  // 进全屏前的几何
    int   fsKeepAnchor = 0;
    float pendingScale = 1.0f;
    uint64_t collapsed[MAX_PAGES] = {};
    uint64_t secCollapsed[MAX_PAGES] = {};
    bool secInit[MAX_PAGES] = {};
    bool sessRestored = false;   // 上次页签 / 折叠掩码 / 全屏形态 / 滚动位置只在新窗口首帧读回一次
    int   lastTickPage = -1;
    float pendingScroll = -1.0f;  // 待恢复的滚动位置（内容总高交给 RegionSystem 后应用一次）
    EditText counterEdit{"", 24, TEXT_NUM};
    int counterRow = -1;
    int counterPage = -1;
    Row counterRowData;
};

struct CheckSeg { Rect box; Rect text; };

struct CapLabels {
    char buf[wx::shared::fps::kStepCount][16];
    const char* ptr[wx::shared::fps::kStepCount];
    CapLabels() {
        for (int i = 0; i < wx::shared::fps::kStepCount; ++i) {
            wx::shared::fps::capLabel(wx::shared::fps::capOfIndex(i), buf[i], 16);
            ptr[i] = buf[i];
        }
    }
};

struct RowGeom {
    Rect label;
    Rect ctrl;
    Rect value;
    Rect hit;
    Rect minus;
    Rect plus;
    Rect mark;
};

struct CardGeom {
    Rect box;
    Rect head;
    Rect titleR;
    Rect markR;
    Rect helpR;          // 问号按钮（卡片头右侧、折叠标记左边一格）
    const char* title;
    int first = 0;
    int count = 0;
    bool collapsed = false;
    bool em = false;
};

struct Geo {
    CardGeom card[MAX_CARDS];
    int cardN = 0;
    RowGeom row[MAX_ROWS];
    int hintLines[MAX_ROWS] = {0};
    int secIdx[MAX_ROWS];
    bool secFold[MAX_ROWS];
    int secN = 0;
    float totalH = 0.0f;
};

extern const PageDef PAGES_PLAYER[];
extern const SettingsVariant kPlayerVariant;
// 沙盘设置（ui_float 窗）：与 F4 设置页同一套版式（左导航 + 卡片行），数据换沙盘参数
extern const PageDef PAGES_SANDBOX[];
extern const SettingsVariant kSandboxVariant;
int buildSandboxRows(Row* r, State& st, int page);
// 模组参数（ESC 菜单 →「模组参数」，F3 开）：版式与设置页同一套（左页签 + 右行表），
// 左边一页 = 一个模组（名字 + 状态/类型），右边 = 这个模组暴露给界面的参数。
// 页表内容运行时扫 userdata/mods 生成，模组增删不用改代码、也不写死名字。
extern SettingsVariant kModVariant;
void refreshModPages();                      // 重扫模组清单，重建页表（清单没变就什么都不做）
const std::string& modPageDir(int page);     // 第 page 页对应哪个模组目录（空 = 没这一页）
extern const char* const MODE_LABELS[];
extern const char* const THREAD_LABELS[];
extern const char* const BACKEND_LABELS[];
extern const char* const kFsaaScopeLabel[];
extern const CapLabels g_capLabels;
extern char ddIds[MAX_ROWS][48];
extern int optVal[MAX_ROWS];
extern bool optDirty[MAX_ROWS];

Layout layout(const WindowInstance& win, const SettingsVariant& v);
// ---- 悬浮窗两种形态（用户 2026-12-10）----
// 判定只看几何：铺满视口 = 全屏态。这样做的好处是窗口几何是唯一状态源，
// 任何时候被系统重排过都能自洽，不用另外记一份「是不是全屏」。
bool fsFullscreen(const WindowInstance& win);
Rect fsSwitchRect(const WindowInstance& win);   // 左上角形态开关（标准 ↔ 透明全屏）
Rect fsTwoColRect(const WindowInstance& win);   // 全屏态「一行 2 选项」开关（形态开关左边一格）
Rect fsCloseRect(const WindowInstance& win);    // 全屏态自绘关闭钮（无系统 chrome 时必须自备）
void fsSetMode(WindowInstance& win, State& st, bool on);
void update(WindowInstance& win, float dt);     // 每帧：全屏态把几何钉死
float contentWidthFor(const WindowInstance& win, const SettingsVariant& v);
float scrollFor(const WindowInstance& win, const SettingsVariant& v);
int buildUiRows(Row* r, State& st);int buildRows(Row* r, State& st, int page, const SettingsVariant& v);

// 调试设置（F2）：与设置窗同一套系统派发（SettingsVariant + Row 行表 + gset::render/click/hover/...）
//   页 0「UI引擎层级」：行表 0 行（内容由 LayerGraph 画在系统版式 layout().scrollR 里）
extern const SettingsVariant kDebugVariant;
int buildDebugRows(Row* r, State& st, int page);
// 操作页（触屏 / 键鼠）行表 + 持久化用的全量行表（界面页 + 操作页）
int buildCtlRows(Row* r, State& st);
int buildPlayerRows(Row* r, State& st);
void layoutContent(const WindowInstance& win, const Row* rows, int n, float contentW, float top, Geo& G, const SettingsVariant& v, State& st, int page);
int hintNextLine(const char** p, float maxW, float lineH);
int hintLineCount(const char* text, float maxW, float lineH);
void drawHintLines(RenderDevice* dev, const char* text, const Rect& r, const Color& col, float lineH);
Color col(const Color& base, float a255, float alpha);
void drawCardBox(RenderDevice* dev, const Rect& r, float alpha, bool square = false);
void drawFoldIcon(RenderDevice* dev, const Rect& r, bool expand, float alpha);
float sliderValue(const Row& r, const State& st, int rowIdx);
void rowSetFloat(const Row& r, float v);
bool rowBool(const Row& r);
bool actChecked(RowAct a);
int frameIndexOf(RowAct a);
float rowLabelW(const char* label, float rowH);
Rect btnStripSeg(const Rect& strip, int itemCount, int i);
bool stripItemHover(const State& st, int row, int item);
CheckSeg checkStripSeg(const Rect& strip, int itemCount, int i);
void beginCounterEdit(WindowInstance& win, State& st, const Row* rows, int i);
void render(RenderDevice* dev, WindowInstance& win, float alpha, const SettingsVariant& v);
bool click(WindowInstance& win, const Vec2& m, const SettingsVariant& v);
void hover(WindowInstance& win, const Vec2& m, const SettingsVariant& v);
void drag(WindowInstance& win, const Vec2& m, const SettingsVariant& v);
void release(WindowInstance& win, const Vec2& m, const SettingsVariant& v);
bool wheel(WindowInstance& win, const Vec2& m, float delta);

// 设置持久化（实现见 WinHandlers_Graphics_Model.cpp）：boot/flush 对外，tick 由设置页 render 驱动
namespace persist {
void boot();
void tick(const Row* rows, int n, const char* rid, int tab,
          const uint64_t* collapsed, const uint64_t* sec, int pageCount,
          int fsMode, bool fsTwoCol, float scrollY);
void flush();
void restoreSession(const char* rid, int& tab, uint64_t* collapsed, uint64_t* sec, int pageCount,
                    int& fsMode, bool& fsTwoCol, float* scrollByPage);
void rememberSession(const char* rid, int tab, const uint64_t* collapsed, const uint64_t* sec, int pageCount);
}

}} // namespace gset / ui