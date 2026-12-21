#pragma once
// ModPage_Types.h：模组编辑器常量 + 类型（ModMeta / ModRow / ModGrid / State / ModSave / ModRead / visitLayer 模板）
// 自包含：自带 include 并用 namespace ui { namespace modpage { } } 包裹，可单独 include。
// WinHandlers_ModPage.h 在自身 include 之后 include 本文件，再在同一命名空间续写 CardItem 等。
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


namespace ui {
namespace modpage {
// ---- 常量 / using ----
using WIFontEntry = ui::uifont::Entry;

constexpr int kRegionCount = 3;

constexpr float kPageAlpha = 0.40f;

constexpr float kBandPad    = 5.0f;     // 条内边距（×scale）：贴着容器边，不留大片空

constexpr float kBtnDropY   = 4.0f;     // 条内三钮与条目块里的 X 统一下移（×scale）

// Plume-UI 引擎：可视化编辑页只留【页面】一个功能标签（页面库：底 / 悬浮窗 + 布局编辑），
// 原有【编写】【模组】【道具】【1】【2】【+】等标签与模式已删除。
constexpr int   kBandCount  = 3;        // 关闭 + − + 【页面】

constexpr int   kBtnClose   = 0;

constexpr int   kBtnFree    = 1;        // −  ：整页收成悬浮球

constexpr int   kBtnPage    = 2;        // 【页面】：底 / 悬浮窗 页面库 + 布局编辑

constexpr float kBandTallH  = 38.0f;    // 【页面】包裹高（×scale）：装文字

constexpr float kWI16x9      = 16.0f / 9.0f;

constexpr const char* kWIEditRegionId = "wi_layout";   // 沙盘 id：窗口内唯一，跨帧续期 pan/zoom

constexpr float kWIEditZoomMin  = 0.2f;

constexpr float kWIEditZoomMax  = 4.0f;

constexpr float kWIEditInitZoom = 0.5f;     // 首帧缩放：白底画板占页面大半，不顶边

constexpr float kWIEditBgGray  = wctl::kSandboxEdgeGray;   // 沙盘底灰：值只有一处（WinControls.h）

constexpr float kWIEditWorldW  = 3200.0f;

constexpr float kWIEditWorldH  = 1800.0f;

constexpr float kWIEditArtW    = 1920.0f;

constexpr float kWIEditArtH    = 1080.0f;

// 页面库落盘目录 / 索引（.mod 兼容缓存 + .lua 主落盘，同一目录）。
constexpr const char* kPagesDir    = "userdata/mods/pages";
constexpr const char* kPagesIndex   = "userdata/mods/pages/index.txt";
constexpr const char* kModPagesDir = "mods/pages";   // 模组级页面目录（三级加载的中间层）

// 画板中心 = 世界坐标 (0,0)（沙盘口径 2026-11-30：显示区中心恒为 0,0，x 右正 / y 下正）。
// 世界矩形随之变成 [-W/2,W/2]×[-H/2,H/2]，尺寸仍是 kWIEditWorldW/H。
const Vec2      kWIEditArtCenter(0.0f, 0.0f);

constexpr float kWIEditCrossW   = 1.0f;     // 红线粗细（逻辑像素，×scale）

constexpr float kWIEditBtnScale     = 0.6f;

constexpr float kWIEditBtnD         = 42.0f * kWIEditBtnScale;  // 圆钮直径（×scale；基准 42）

constexpr float kWIEditBtnDSquare   = 66.0f * kWIEditBtnScale;  // 右中那组方块边长（×scale；基准 66）

constexpr float kWIEditBtnSquareCorner = 0.24f;

constexpr float kWIEditInsidePad = 0.5f * kWIEditBtnScale;

constexpr float kWIEditBtnGap       = 10.0f * kWIEditBtnScale;  // 横排两枚之间（×scale；基准「间隔 10」）

constexpr float kWIEditBtnPad       = 18.0f * kWIEditBtnScale;  // 离页面四边的内边距（×scale；基准 18）

constexpr float kWIEditBtnGlyphFrac = 0.58f;  // 想要：图形边长 / 钮径（圆钮；比例不随整体缩放变）

constexpr float kWIEditBoxGlyphFrac = 0.5606f;  // 图形边长 / 方块边长（基准 66 下 = 37 逻辑像素）

constexpr float kWIEditBoxIconNudge = 5.0f * kWIEditBtnScale;   // 基准 5（用户口径「再向下 3 像素」）

constexpr float kWIEditBtnBg    = 0.25f;

constexpr float kWIEditBtnBgHov = 0.38f;   // 悬停再实一档（保持与常态约 1.5 倍的观感差）

constexpr float kWIEditBtnBgPress = 0.58f; // 按下那一档（用户口径「按下有效果」）

constexpr float kWIEditPressDur  = 0.14f;  // 按下反馈保持时长（秒）

constexpr float kWIEditDisabledTone = 0.40f; // 不可用（灰）时的图标/文字压暗系数

constexpr float kWIEditLabelPx    = 19.0f * kWIEditBtnScale;  // 字号（逻辑像素；drawTextScaled 内部乘 scale，这里不许再乘）

constexpr float kWIEditLabelH     = 22.0f * kWIEditBtnScale;  // 文字行高（×scale）

constexpr float kWIEditLabelGap   = -6.0f * kWIEditBtnScale;  // 钮底 → 文字顶（×scale，负值 = 往上贴住钮）

constexpr float kWIEditLabelW     = 96.0f * kWIEditBtnScale;  // 文字框宽（×scale，四字名特例不被切）

constexpr float kWIEditItemVGap   = 6.0f * kWIEditBtnScale;   // 竖排时「上一枚的文字」→「下一枚钮顶」（×scale）

constexpr float kWIEditLabelOutline = 1.2f * kWIEditBtnScale; // 文字黑描边粗细（×scale）

constexpr float kWIEditRedR = 0.86f;

constexpr float kWIEditRedG = 0.18f;

constexpr float kWIEditRedB = 0.18f;

constexpr float kItemPad     = 8.0f;    // 区域内边距（×scale）

constexpr float kItemSideW   = 153.0f;  // 左侧栏宽（与原页同值，×scale）

constexpr float kItemGap     = 6.0f;    // 左栏 ↔ 内容区（×scale）

constexpr float kItemTabH    = 34.0f;   // 标签钮高（×scale）

constexpr float kItemTabGap  = 8.0f;

constexpr float kItemTabPx   = 16.0f;   // 标签字号（×scale）

constexpr float kItemCard    = 92.0f;   // 卡片边长（×scale）

constexpr float kItemCardGap = 12.0f;

constexpr float kItemLblH    = 20.0f;   // 卡片下方名字行高（×scale）

constexpr int   kItemTabs    = 5;      // 与 61 同构：标准方块 / 道具 / 3D方块 / 特色方块 / 生物
// 开发引擎自己的页签（用户 2026-12-09：「单独编辑模组，不要把 UI 写到标准方块…那里，
// 3 个增加到 4 个」）：模组 / 标准方块 / 道具 / 3D方块。第 0 个是模组设置页，后三个是内容类。
constexpr int   kModTabs     = 4;

constexpr int   kItemCards   = 0;       // 测试卡已删除：容器里只留【+ 新建】

constexpr float kItemWSRowH    = 24.0f;   // 下拉按钮高（×scale）：落在标题行里，比标题行 26 矮 2

constexpr float kItemWSItemH   = 24.0f;   // 下拉每一项高（×scale）

constexpr float kItemWSRowPx   = 13.0f;   // 字号（×scale）

constexpr float kItemWSListGap = 4.0f;    // 按钮 ↔ 列表间距（×scale）

constexpr float kItemWSBtnW    = 144.0f;  // 下拉按钮宽（×scale）：右上角一枚，贴内容区右边
constexpr float kItemWSListW   = 240.0f;  // 展开列表宽（×scale）：比按钮宽，右端与按钮对齐向左伸

// 模组页右上角「模组新建 / 内核修改」切换（只在 baseWS>0 时出现；画在标题行右端）
constexpr float kItemGroupH    = 22.0f;   // 按钮高（×scale），与标题行 26 居中后上下各留 2
constexpr float kItemGroupW    = 92.0f;   // 单枚按钮宽（×scale）
constexpr float kItemGroupGap  = 8.0f;    // 两枚按钮间距（×scale）
constexpr float kItemGroupPx   = 12.5f;   // 按钮字号（×scale）
constexpr float kItemBadgePx   = 11.0f;   // 卡片角标字号（×scale）

constexpr float kBandBtn    = 22.0f;    // 方块钮边长（×scale）

constexpr float kBandGap    = 10.0f;     // 钮间距（×scale）：钮已圆角，间距拉开才不粘连

constexpr float kBandBtnAlpha   = 0.40f;

constexpr float kBandBtnHover   = 0.60f;

constexpr float kBandIconAlpha  = 0.92f;

constexpr float kRegionHeadH = 34.0f;   // ×scale

constexpr float kLineW      = 1.0f;

constexpr float kLineHotW   = 2.0f;     // 悬停/拖动中加粗（白色已最亮，靠粗细提示）

constexpr float kLineAlpha  = 0.90f;

constexpr float kHitPad     = 5.0f;     // 命中带半宽（×scale）

constexpr float kMinRegionW = 160.0f;   // 单列最小宽（×scale）：更小即判「隐藏」

constexpr float kAddBox       = 22.0f;  // ×scale

constexpr float kAddPadX      = 7.0f;   // 距该列左边缘（×scale）

constexpr float kAddAlpha     = 0.40f;

constexpr float kAddPlusAlpha = 0.92f;

constexpr float kAddThick     = 1.6f;

// 模组卡：封面以下固定占高（上 8 + 间距 6 + 名称 18 + 简介 14 + 间距 6 + 按钮 24 + 下 8）
constexpr float kModTextH  = 84.0f;
// 模组卡底板内边距：封面、文字、按钮都以内边距为准，卡里所有元素都在这块底板上
constexpr float kModPad     = 8.0f;

constexpr float kChipH     = 20.0f;   // ×scale（横栏高 34，上下各留 7）

constexpr float kChipGap   = 6.0f;    // 块与块之间（横向，×scale）

constexpr float kChipStart = 6.0f;    // 第一个块距【+】右边缘（×scale）

constexpr float kChipPadX  = 8.0f;    // 文字左右内边距（×scale，块宽随文字自适应）

constexpr float kChipSepW  = 1.0f;    // 文本与 X 之间的竖分隔线宽（×scale）

constexpr float kChipXW    = 18.0f;   // 右侧 X 区宽（×scale）

constexpr float kChipXInset = 5.0f;   // X 区距块右边缘的留白（×scale）：贴边会啃圆角

constexpr float kChipXArm  = 3.2f;    // X 的臂长（×scale）

constexpr float kChipSepA  = 0.20f;   // 分隔线透明度

constexpr float kChipXAlpha   = 0.72f;

constexpr float kChipXHotAlpha = 1.00f;

constexpr float kChipAlpha = 0.08f;   // 条目底：白 8%（玻璃块，叠在列面上）

constexpr float kChipActiveAlpha = 0.16f;   // 活动标签 / 悬停：白 16%（同一档，不另设第二档）

constexpr float kChipActiveBorderA = 0.22f; // 活动标签描边（比常态重一档，标「这块在显示」）

constexpr float kChipTextAlpha = 0.92f;

constexpr float kChipPx    = 11.5f;

constexpr float kChipBorderA = 0.12f;  // 块内描边

constexpr float kChipDotW    = 2.5f;   // 块左侧类型竖条（×scale）

constexpr float kChipDotGap  = 7.0f;   // 竖条到文字的间距（×scale）

constexpr float kChipDotA    = 0.50f;

constexpr float kPageTopA    = 0.34f;   // 页面竖向渐变：上 34% 黑

constexpr float kPageBotA    = 0.50f;   //                     下 50% 黑

constexpr float kSlotW       = 2.6f;    // 分割胶囊宽（×scale）

constexpr float kSlotHotW    = 4.0f;    // 悬停/拖动时加粗

constexpr float kSlotLineA   = 0.16f;   // 常态白 16%

constexpr float kSlotHotLineA = 0.34f;  // 悬停/拖动白 34%

constexpr float kSlotTopPad = 14.0f;    // 起于横栏下方 14×scale（不再顶到页面顶）

constexpr float kSlotBotPad = 30.0f;    // 离底 30×scale（不再拖到底边）

constexpr float kBoxInsetX  = 3.0f;     // ×scale：贴边（边缘空间尽量用上）

constexpr float kBoxInsetY  = 4.0f;     // 必须 < 【+】的上沿 6×scale，否则 + 会压在框线上

constexpr float kBoxRadius  = 12.0f;

constexpr float kBoxEdgeA   = 0.14f;    // 包裹描边：白 14%

constexpr float kBoxTopHlA  = 0.05f;    // 包裹顶边内侧一道极淡高光（提示「这是块面」）

constexpr float kBoxFillADefault = 0.40f;   // 默认 40%（用户口径：目前是黑 + 40% 透明）

constexpr float kAddFillA     = 0.10f;  // 【+】底：白 10%

constexpr float kAddFillHotA  = 0.20f;

constexpr float kAddEdgeA     = 0.22f;  // 【+】描边：白 22%

constexpr float kAddEdgeHotA  = 0.36f;

constexpr float kBandBtnFillA    = 0.06f;

constexpr float kBandBtnFillHotA = 0.16f;

constexpr float kBandBtnEdgeA    = 0.18f;

constexpr float kEmptyIconA    = 0.28f;   // 空态线稿图标

constexpr float kEmptyTitleA   = 0.50f;   // 空态标题

constexpr float kEmptySubA     = 0.28f;   // 空态说明

constexpr float kEmptyIconSize = 20.0f;   // ×scale

constexpr float kEmptyGap      = 9.0f;    // 图标 → 标题 → 说明 的间距（×scale）

constexpr float kEmptyTitlePx  = 13.0f;

constexpr float kEmptySubPx    = 11.0f;

// .mod 文档版本：2 = 分割线（二分容器）方向语义改版（0 左右 / 1 上下，旧 0 跟随 / 1 水平 / 2 垂直
// 读档时在 parseLayers 里折算）。旧档（版本 1）打开时自动迁移；新档不再折算。
constexpr int kModDocVersion = 2;

constexpr const char* kStateDir  = "engine/ui_state";

constexpr const char* kStateFile = "engine/ui_state/mod_page.state";

constexpr float kChipDragSlop = 6.0f;   // 标签拖拽阈值（×scale；小于它算点击，不算拖）

// ---- 类型（含 State）与模板 ----
// 模组清单（mod.lua 的 name/version/type/desc；可视化信息面板用，2026-12-09）
struct ModMeta {
    std::string id, name, version, type, desc;
    std::string cover;               // mod.lua 的 cover：相对模组目录的图片名（16:9 预览图）
    bool ok = false;                 // mod.lua 读到才算 ok
};
// 【模组】页（左侧条【模组】钮）一张卡片的数据：目录名 + mod.lua 四项 + 启用 + 条目条数。
// 与 ModMeta 分开：ModMeta 只描述「当前工作区那一个」（带缓存），这里是「磁盘上全部」的快照。
struct ModRow {
    std::string dir, name, version, type, desc;
    std::string cover;               // mod.lua 里的预览图文件名（空 = 无图）
    bool on = false;                 // 启用名单里有它
    int  selfN = 0, coverN = 0;      // 自有（内核没有的 id）/ 覆盖（内核有同名）
};
// 【模组】页卡片网格几何（渲染 / 命中 / 悬停三处共用一份）
struct ModGrid {
    Rect  box;                       // 可滚动内容区（屏幕绝对坐标）
    float cardW = 0, cardH = 0;
    float coverH = 0;                // 卡内 16:9 预览图高度
    float stepY = 0, gap = 0;
    int   perRow = 1;
};
struct State {
    float w[kRegionCount]   = { 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f };  // 宽度权重
    bool  vis[kRegionCount] = { false, false, true };   // 默认只显示区域3（用户口径：1、2 隐藏）
    std::vector<ModItem> items[kRegionCount];   // 每列已添加的标签（自带 page/hover/open）
    // 该列正在显示哪一枚标签（下标；-1=没有可显示的）。分割区只认这一个指针，不存内容状态
    int   activeItem[kRegionCount] = { -1, -1, -1 };
    bool  defaultTabsInit = false;   // 首次渲染铺默认标签（区域3 = 文件管理编辑）
    int   baseTab = 0;      // 内容类目（0=标准方块 1=道具 2=3D方块 3=特色方块 4=生物，仅内核框架用到 3/4）
    int   hoverBaseTab = -1;
    // 开发引擎专用：左栏第 0 枚页签是「模组」设置页（用户 2026-12-09：单独编辑模组，
    // 不要再把模组 UI 塞进内容类目）。true 时内容区画模组信息，不画卡片网格。
    bool  baseModPage = false;
    // 工作区（0=内核框架 1..N=「编辑模组」下的模组目录）。
    // 用户口径 2026-11-22：左栏类型标签上方一个「下拉按钮」，选项只有「内核」+「正在编辑的模组名」，
    // **不要**下载模组 / 第三方那两档。
    int   baseWS = 0;
    bool  wsDropOpen = false;              // 下拉是否展开
    bool  hoverWSBtn = false;              // 悬停在下拉按钮上
    int   hoverWS = -1;                    // 下拉里悬停的项（-1=无）
    std::vector<std::string> wsMods;       // 「编辑模组」下的真实目录名（每次展开下拉时刷新）
    // 模组页右侧分组（内核框架页不显示、不参与）：
    //   0 = 模组新建（只列这个模组自己的条目，角标「新增」）
    //   1 = 内核修改（列内核全部条目，有同名 lua 的角标「已覆盖」，否则「未覆盖」）
    // 切工作区一律回 0；不随 mod_page.state 持久化（每次进页从「模组新建」看起）
    int   baseGroup = 0;
    int   hoverBaseGroup = -1;
    // 道具/3D方块的多选（2026-12-09 用户：「道具添加多选择」）：
    // 只在「内核框架」开；进模式后卡片左上出现勾选框，标题右侧出「删除选中(N)」「完成」。
    // 切标签 / 切工作区一律退出并清空（选择是按当前标签页的内容 id 记的）。
    bool  baseMulti = false;
    std::vector<std::string> baseSel;
    int   baseBarHover = -1;        // 道具工具条悬停：0=多选 1=删除选中 2=完成
    // 当前（工作区, 标签）下模组目录里的 id 缓存：磁盘只扫这一次，
    // 换工作区 / 换标签即失效。渲染、角标、条数都读这一份，不每帧 listDir。
    int   modCacheWs = -1;
    int   modCacheTab = -1;
    // 内容版本号：新建/保存/删除一个条目后 content::contentRev() 会变，缓存跟着作废。
    // 只靠 ws/tab 做键的话，刚新建出来的方块要等切标签才在列表里出现。
    unsigned long long modCacheRev = 0;
    std::vector<std::string> modIds;
    // ---- 模组可视化信息面板（左栏，baseWS>0 才画；全部不持久化）----
    // 清单缓存：换工作区自动重读（键 = baseWS）；改名/改简介后置 -1 强制重读
    int     modMetaWs = -1;
    ModMeta modMetaCache;
    // 启用状态缓存（userdata/mods/_enabled.txt 单源；键 = baseWS）
    int     modOnWs = -1;
    bool    modOn = false;
    // 跨类目条数缓存（自有 / 覆盖；删条目、切工作区时置 -1 重扫）
    int     modCntWs = -1;
    int     modCntSelf = 0;
    int     modCntCover = 0;
    int     modInfoHover = -1;       // 0=启用钮 1=改名 2=简介
    // ---- 【模组】页（itemMode==3）：磁盘上全部模组的清单 + 选择 ----
    // 只在「进页 / 操作完」时重扫（modsRescan），不每帧扫盘，也不随 .state 持久化。
    std::vector<ModRow>      modRows;
    std::vector<Rect>        modCardRects;    // 上一帧每张卡的矩形（命中用；渲染时填）
    std::vector<std::string> modCardDirs;     // 与 modCardRects 一一对应
    std::vector<std::string> modSel;          // 选中集合（目录名；单选时只有 1 个）
    bool modMulti = false;                    // 多选模式：卡片左上出勾选框，工具条出批量钮
    int  modHover = -1;                       // 悬停的卡片下标
    int  modHoverPart = -1;                   // 0=卡片 1=勾选框 2=更多钮
    int  modBarHover = -1;                    // 工具条悬停钮号（见 modBarBtnRect）
    bool modCoverHover = false;               // 模组设置卡的 16:9 预览图悬停
    std::string modCoverPath;                 // 设置卡预览图的相对路径（modMeta 重读时算好，渲染直接用）
    int   drag = -1;        // 正在拖的竖分割线（= 线左侧的列号）
    int   hover = -1;
    int   hoverBand = -1;   // 0=【1】1=【2】2=关闭
    int   hoverAdd = -1;
    int   chipHoverR = -1;  // 悬停在哪个条目块上（区域）
    int   chipHoverI = -1;  // ...该区域里的第几个条目
    bool  chipHoverOnX = false;  // 悬停点是否落在该块的 X 上（X 才变白）
    // ---- 标签拖拽（用户口径：长按标签可拖到别的分割，也可同一条内改顺序）----
    // 按下只记 pending；移动超过阈值才算拖（否则仍是点击切页），松手落地。
    int   chipPressR = -1;   // 按下的列
    int   chipPressI = -1;   // 按下的标签下标
    Vec2  chipPressAt;       // 按下位置（阈值判定用）
    bool  chipDragging = false;   // 已经超过阈值，进入拖拽
    Vec2  chipDragPos;       // 当前鼠标（画跟随浮签用）
    int   chipDropR = -1;    // 落点列（-1 = 不在任何标签条上）
    int   chipDropI = -1;    // 落点插入位置（插在该列第几个之前；= size 表示末尾）
    // 右边画什么：0=编写（三列）1=道具（一整块卡片网格）2=编写道具（左选项 + 右侧 16:9）
    int   itemMode = 2;                     // 默认直接进入【页面】页（值 2 = 页面库 + 布局编辑）
    // ---- 沙盘画幅偏好（「沙盘设置」窗写、布局页画板读；随 mod_page.state 持久化）----
    // 不另开进程级全局：这扇窗的 State 就是唯一真值（一扇窗一个 State 的红线）
    int   sbGuide = 1;      // 沙盘辅助线：0=关闭 1=十字 2=3×3 3=5×5
    // 页级「布局适配」（每个页面 = 一个悬浮窗，各自一份）：
    //   0 等比留白（默认）= 位置与尺寸共用一个等比因子，整块 UI 居中，比例不符时四周留白 → 永不重叠；
    //   1 贴边重排 = 位置按画布各轴百分比分布（贴边仍贴边、居中仍居中），尺寸仍等比。
    int   pageFit = 0;
    std::map<std::string, int> wiPageFit;   // 各页的适配档（读档时填，切页时套用）
    // 「演示窗口比例」：**只决定【演示】预览那块画布的比例**，编辑画布永远是 1920×1080。
    //   0 跟随当前窗口 / 1 16:9（默认）/ 2 16:10 / 3 4:3 / 4 21:9
    int   sbRatio = 1;
    int   sbGuideTop = 0;   // 红线层级：0=元素之下（最后面，默认） 1=元素之上（最前，盖住 UI 按钮）
    int   sbSafe = 1;       // 16:9 安全区绿框：1=开（默认） 0=关（沙盘设置里可关）
    // ---- 演示页（「演示」按钮打开的整页预览）行为，同样只此一份 ----
    int   sbDemoDim   = 0;  // 全屏半透明遮罩：0=关（默认） 1=开
    int   sbDemoBlank = 0;  // 点空白处：0=关闭页面（默认） 1=无反应但可调层级 2=无任何交互
    //                         三档只在页面配了窗口按钮时生效；没配则一律按「点空白关闭」兜底
    // 单独编辑（沙盘式）的画布范围不再挂页面状态：宽/高由元素自己的专属参数
    // P_SB_W / P_SB_H 决定（0 = 无限，>1 = 设定边长），一元素一份，不再有第二个来源。
    // 上一次已适配过的档（-1 = 还没算过）；档一变就做一次 fit，让新画幅完整落进视口
    int   sbFitGuide = -1;
    // 上一次 fit 时的画板尺寸：窗口一改大小，视口就变，同样要重新 fit
    float sbFitW = -1.0f, sbFitH = -1.0f;
    // 上一次 fit 定的倍率（-1 = 没算过）。仍是这个倍率 = 用户还没手动缩放 →
    // 逐帧把世界 (0,0) 钉回视口中心（窗口/栏宽一变就对齐，不需要用户再点一次「适应」）。
    float sbFitZoom = -1.0f;
    // 【页面】页（原「编写道具」）左栏只有两枚按钮：底 / 悬浮窗
    int   wiSel = 0;
    int   hoverWiSel = -1;
    // ---- 【页面】页 → 某个悬浮窗条目的「布局页」（空 = 停在卡片列表）----
    // 只存「进没进这一页」；页面内的控件状态一律不在这里堆（UI 由用户亲自画）
    std::string wiEditId;
    int  wiEditBtnHover = -1;       // 工具栏哪一枚在悬停（-1 = 无；下标 = 按钮表序号）
    int  wiEditBtnPress = -1;       // 刚按下、还在「按下反馈」窗口内的那枚（-1 = 无）
    float wiEditPressT  = 0.0f;     // 按下反馈剩余时间（秒；用户口径「按下有效果」）
    // 滚轮容器内嵌编辑：栈底是外层容器，栈顶是当前正在编辑的容器。
    // 返回一次只退一层；元素仍统一存在 wiLayers，父子关系就是 parentId。
    std::vector<int> wiEditRoots;
    bool wiEditRootFit = false;      // 刚进入/退出容器：把当前参考框重新铺满视口

    // ---- 帧内命中缓存（渲染写、点击/滚轮读；只活一帧，不存档）----
    // 单独成组：和持久化状态分开，避免「渲染顺手写的矩形」被当成配置存进档。
    struct Hits {
        Rect wiRootExitRect;             // 容器内编辑：顶部「✕ 退出」按钮
        Rect wiRootPropRect;             // 容器内编辑：顶部「编辑这个容器」按钮
        Rect itemNewRect;                // 道具栏【+ 新建】那一格
        std::vector<Rect> itemCardRects; // 内容卡片（一条 = 一个 lua）
        Rect wiIntRect;                  // 交互面板
        Rect wiWinTplRect;               // 窗口模板面板
        Rect wiWTPreviewRect;            // 模板预览面板
        Rect wiTqFontPop;                // 【文本】快捷面板的字体弹层
        Rect wiTqRect;                   // 【文本】快捷面板本身
    };
    Hits hits;

    std::vector<std::string> itemCardIds;
    std::vector<int>         itemCardTypes;   // 0=方块 1=道具
    // 页内提示的唯一出口（2026-12-14 收编）：`st.tip = 文案` 当场转给引擎全局 toast
    // （ui::showToast，屏幕底部那条，停留时长单源 UiTime.h）。本页不再存文案、不再自己计时、
    // 不再自绘胶囊 —— 原来那套 drawTipCapsule 与 toast 是同一段视觉的抄写。
    struct TipSink {
        TipSink& operator=(const std::string& t) {
            if (!t.empty()) ui::showToast(t.c_str());
            return *this;
        }
        TipSink& operator=(const char* t) {
            if (t && *t) ui::showToast(t);
            return *this;
        }
    };
    TipSink tip;
    // ---- 待确认请求（同一时刻只可能有一条：点击 → 确认窗 → 回来落地）----
    // 为什么不放确认窗的 State：确认窗是帧末 pendingOpen 才建出来的，写负载时它还不存在；
    // 而这几个请求本来就属于本页流程（谁发起、谁落地都在 modpage 里），所以跟本页 State 走。
    struct PendingDocClose { int slot = -1; std::string path; int action = -1; };  // action: 0 保存并关 / 1 不保存 / 2 取消
    struct PendingFileOp   { int op = -1; int slot = -1; std::string path; };
    struct PendingDelete   { int ok = -1; int slot = -1; std::string path; };
    PendingDocClose docClose;
    PendingFileOp   fileOp;
    PendingDelete   fileDelete;
    // ---- 状态持久化（engine/ui_state/mod_page.state，随项目走）----
    float saveAccum = 0.0f;      // 落盘节流
    std::string savedSnap;       // 上次写盘内容（无变化不写）
    // 详细编辑页开没开：它**不是独立窗口**（用户口径「我要求一个悬浮窗」），
    // 就是本窗内部的一页，开着时整页让给编辑页、只保留左侧控制条。
    bool  editOpen = false;
    // 层级设置下拉：**不是窗**（用户口径「不创建悬浮窗显示右边，类似下拉按钮打开的选项」），
    // 是布局页右上【层级】钮拉出的一块面板，状态就跟本窗走（一扇窗一个 State 的红线）。
    layerset::State layerDrop;
    // 素材选择下拉：与层级面板同款（不是窗）：布局页右中【图片】/【按钮】拉出，
    // 里面是 assets/images 下的软件图片；两个下拉互斥，同时只开一块
    assetpick::State assetDrop;
    // ---- 布局页画板内容（用户口径「层级清空，按下图片或按钮沙盘生成，层级有数据」）----
    // 每按一次【图片】/【按钮】就往画板中心放一块元素，并在层级面板追加一行；
    // 之后在素材面板里点一张图 = 给刚放的那块元素换图（选中即赋值）。
    struct WILayer {
        std::string name;                  // 层级显示名（选图后会换成图片名）
        std::string path;                  // 图片相对资源根路径（空 = 还没选图，画占位框）
        int   kind = 0;                    // 0 = 图片 1 = 按钮
        float w = 480.0f, h = 270.0f;      // 设计尺寸，单位 = 基准画板 1920×1080 的像素
                                           //   （posMode 0 时与位置乘同一个整体因子，见 wiLayerSizeNow）
        float dx = 0.0f, dy = 0.0f;        // 相对画板中心的偏移，单位 = 基准画板 1920×1080 的像素
                                           //   （posMode 0 时乘同一个整体因子，见 wiLayerOffPx）
        // 绝对距离（px，**不缩放**）：只在绑定非中心的那根轴起作用 ——
        //   位置 = 相对百分比落在真实画布上，再 ± 这个值（正 = 往画布内侧，负 = 朝边外，0 = 纯贴边）
        float absDx = 0.0f, absDy = 0.0f;
        float ang = 0.0f;                  // 旋转角（度，绕 rotPivot 那一点；0 = 正放）
        int   rotPivot = 4;                // 旋转轴心九点：0..8（4 = 正中，默认），与 GridAnchor 同序
        int   id = 0;                      // 稳定 id：层级行靠它反查这一块（删行 = 删块）
        int   opacity = 100;               // 不透明度 0..100（属性面板「不透明度」）
        bool  flipH = false, flipV = false;
        bool  visible = true;              // 眼睛：隐藏时画板不画（面板里可再打开）
        bool  clipOverflow = true;         // 高级：显示超出元件框的子集（先作存储）
        int   posMode = 0;                 // 排列：0 相对坐标（按参考框的百分比，默认）1 绝对坐标（画板中心 + 像素）
        int   grid = 3;                    // 相对坐标的锚点格数：3 = 3×3（九宫格）5 = 5×5（25 点）
        int   anch = 4;                    // 锚点下标（按 grid 排：3×3 时 0..8、5×5 时 0..24，4/12 = 中）：
                                           //   元素自己身上这个点，钉在参考框对应点上
        int   parentId = -1;               // 父级块 id（层级行缩进推导；-1 = 直属画板）
        // ---- 布局解算结果（每帧 wiLayoutResolve 重算，不存档）----
        // 参考框 = 有父级 ? 父级矩形 : 画板矩形；位置按参考框百分比，尺寸按画板整体因子
        struct LRes {
            float cx = 0.0f, cy = 0.0f;    // 元素世界中心
            float w  = 0.0f, h  = 0.0f;    // 元素世界尺寸
            float angW = 0.0f;             // 世界角度 = 父级世界角度 + 自己的 ang（朝向继承）
            float rcx = 0.0f, rcy = 0.0f;  // 参考框世界中心
            float rw = 0.0f, rh = 0.0f;    // 参考框世界尺寸
            float rsx = 1.0f, rsy = 1.0f;  // 画板「世界/设计」比例（百分比口径，反算用）
            bool  ok = false;              // 本帧已解算
            bool  busy = false;            // 递归防环
            bool  nested = false;          // 滚轮容器后代：参考框/缩放来自父级，不再走画板绝对口径
            float pcx = 0.0f, pcy = 0.0f;  // 容器内元素：父容器中心（世界）
            float pang = 0.0f;             // 容器内元素：父容器世界角度
            // 子级（相对坐标，走「相对父级」解算）：父级中心的设计稿坐标（相对画板中心），
            //   拖动反算 wiLayerOffForCenter 用它把世界中心换回 dx/dy —— 与解算严格互逆。
            float pgx = 0.0f, pgy = 0.0f;
            bool  childRel = false;        // 本帧走的是「相对父级」子级口径（反算据此选同一条公式）
        } res;
        // 父级姿态快照（内存，不存档）：父级一移动/转向，就把子级一次性搬过去。
        //   位置：绕父级「旋转轴心」做刚体变换（父级旋转 → 子级跟着转位置，不是原地转）
        //   尺寸：父级拉伸不碰子级（用户口径 2026-11-28）
        float pwx = 0.0f, pwy = 0.0f;      // 上次见到的父级轴心世界坐标
        float pang = 0.0f;                 // 上次见到的父级世界角度
        bool  pInit = false;               // 已记过基准（新挂上的子级第一帧只记不搬）
        Color tint{1, 1, 1, 1};            // 属性面板「颜色」：对图片乘色（白 = 原色）
        // 主题色令牌（0 = 用上面的裸色 tint；n = 55 色项表下标+1）：
        // 存的是下标不是颜色，绘制时经 ColorItemValue 到系统现查 → 主题一换这块跟着变。
        int   tintRole = 0;
        int   shape = 0;                   // 矢量图形（kind 1 专用）：0 无 1 方形 2 圆 3 三角形 4 多边形
                                           // 非 0 时不画贴图，直接按矢量填充（与素材面板的
                                           // 「矢量图方形 / 矢量圆」一一对应）
        float vround = -1.0f;              // 矢量：整体圆润值 -1 跟随系统（默认）/ 0..1 自定义（0 = 尖角，1 = 最圆）
        // 方形逐角圆润（4 角，顺序 = 顶点序：右上 / 右下 / 左下 / 左上）：
        // 每角 -1 跟随系统 / 0..1 该角专属。整体位 vround 仍是「四角同值」的镜像（旧档也用它对上）。
        float crn[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
        // 矢量：圆角是否随尺寸放大（默认关）。关着的时候圆角半径取下面这套固化值，
        // 元素拉大只变长、不变圆（用户口径 2026-12-05）。
        bool  vradFollow = false;
        float vradPx[4] = { -1.0f, -1.0f, -1.0f, -1.0f };   // 固化半径（设计像素，四角序；-1 = 未固化）

        int   vsides = 6;                  // 矢量多边形：边数 5..64（5 = 最少边，往上越来越接近圆）
        bool  aa = true;                   // 专属抗锯齿（默认开）：
                                           //   图片 = 纹理采样过滤（开 双线性平滑 / 关 最近邻硬像素）
                                           //   矢量 = 边缘羽化（开 1px 过渡 / 关 硬边）
        bool  blur = true;                 // 元件专属「模糊化渲染」：开 = 双线性采样（缩放时模糊平滑），
                                           //   关 = 最近邻（保持原像素格，放大就是硬像素块）

        // ---- 文本（kind == 2）----
        // 上面 path 复用成「文本的图片」：有图就先铺在文字底下（参考面板的「图片」行）
        std::string text = u8"文本内容";
        std::string fontPath;              // 空 = 默认字体（assets/fonts 第一档）
        float fontSize = 48.0f;            // 字号（世界像素）
        float lineGap  = 0.0f;             // 行间距（额外，世界像素）
        float charGap  = 0.0f;             // 字间距（额外，世界像素）
        int   weight = 400;                // 字体粗细 100–900（600 以上按粗体渲染）
        float strokeW = 0.0f;              // 描边宽度（世界像素，0 = 不描）
        Color strokeColor{0.0f, 0.0f, 0.0f, 1.0f};
        Color textColor{0.08f, 0.08f, 0.08f, 1.0f};
        // 文本/描边/阴影的主题色令牌（0 = 用上面的裸色；n = 55 色项表下标+1）。
        // 与 tint/tintRole 同一套语义：调色板点「系统配色」写令牌，绘制时现查 → 换主题跟着变。
        int   textRole = 0, strokeRole = 0, shadowRole = 0;
        int   alignH = 0;                  // 0 左 1 中 2 右
        int   alignV = 1;                  // 0 上 1 中 2 下
        int   autoSize = 1;                // 0 自动大小（框跟字）1 自动宽高（默认）
        int   textType = 0;                // 0 标准文本 1 特效文本
        // 文本阴影（可调）：关 = 不画；开 = 按「距离 + 角度 + 颜色」在字后面投一层
        bool  textShadow = false;          // 阴影开关（默认关，行为与旧版一致）
        float shadowDist = 6.0f;           // 影距（设计像素，0 = 贴着字）
        float shadowAng  = 45.0f;          // 角度（度；0 = 向右，90 = 向下，顺时针）
        Color shadowColor{0.0f, 0.0f, 0.0f, 0.55f};   // 阴影颜色（含透明度）

        // ---- 交互模板（kind == 3，tpl 见 WITplKind）----
        int   tpl  = -1;                   // 0 开关 1 滑动条 2 计数器 3 输入框 4 复选框
                                           // 5 下拉按钮 6 分段按钮 7 标签
        bool  wOn  = false;                // 开关 / 复选框：选中
        float wVal = 60.0f;                // 滑动条 0..100 / 计数器数值
        int   wIdx = 0;                    // 下拉、分段：选中项（0 起）
        // 控件专属参数（权威存储，唯一来源 = wctl::paramRows(tpl) 表）：
        // 段数 / 各段文字 / 格子行列 / 分割线样式 / 选项列表…都在这一个袋子里，
        // WILayer 不再为每个控件长字段；上面的 wOn/wVal/wIdx 只作旧档兼容的快照。
        wctl::CtlParams ctlParams;
        // 事件名（存储层字段，只存不派发）：格式 <主ID>.<元素名>.<事件>，如 float_1.use.click。
        // 函数在交互层（Lua 后端）注册；本字段随 .lua 页面表往返，不接点击派发通路。
        std::string onClick;
        // ---- 分割线（CTL_DIVIDER）= 二分容器（两个槽 + 中间一条缝，2026-11-30 恢复）----
        // 分割线自身是一块矩形区域（dx/dy/w/h），把这块区域按方向切成两片，两片之间让一条缝；
        // 前两个子级（层级里挂在它下面的前两行）分别填进两片，位置尺寸全部由分割线算，
        // 子级自己的 dx/dy/w/h 作废。缝可拖动改比例。
        // 方向（0 左右 / 1 上下）在专属参数袋 P_DIV_DIR 里（走参数表，不在这里长字段）。
        float splitRatio = 0.5f;          // 缝位置比例 0..1（第一片占整块的占比，0.5 = 对半分）
    };
    std::vector<WILayer> wiLayers;
    int   wiLayerSeq = 0;                  // 命名序号（图片 1、按钮 1…）
    // 父子跟随的画布指纹：换档（模拟画布变）≠ 用户拖父级 —— 变了只刷基准、不搬数据。
    uint64_t wiFollowArtStamp = 0;
    int   wiLayerPick = -1;                // 等待选图的那块元素（-1 = 没有）
    int   wiLayerPickSeen = -1;            // 上次处理过的素材选中下标（同一张不重复赋值）
    // 按下【图片】/【按钮】只开面板、不占位；选中图之后才真正生成元素
    int   wiPendingKind = -1;              // 0 图片 1 按钮（-1 = 没在等）
    int   wiPendingSel = -2;               // -2 没在等；-1 生成新块；>=0 填这块（老的占位块）

    // ---- 调节模式（按下画板元素进入）：蓝框围 UI 大小 + 八个 + 手柄 + 移动/旋转 ----
    int   wiGizSel = -1;                   // 处于调节模式的元素（-1 = 没进）
    int   wiGiz = 0;                       // 正在拖：1 移动 2 拉伸 3 旋转 4 拖缝 5 集体缩放 6 集体旋转
    int   wiGizH = -1;                     // 拉伸手柄序号（0..7：四角 + 四边中点）
    Vec2  wiGizPress;                      // 按下时鼠标屏幕坐标
    Vec2  wiGizPressW;                     // 按下时鼠标世界坐标
    float wiGizW = 0.0f, wiGizH_ = 0.0f;   // 按下时元素的宽高（拉伸基准）
    float wiGizDx = 0.0f, wiGizDy = 0.0f;  // 按下时元素的**锚点**偏移（画板像素，已按画幅缩放）
    float wiGizCx = 0.0f, wiGizCy = 0.0f;  // 按下时元素的**中心**世界坐标（拉伸的固定基准）
    float wiGizPvx = 0.0f, wiGizPvy = 0.0f; // 按下时元素的**旋转轴心**世界坐标（rotPivot 九点）
                                           //   拉伸期间尺寸每帧变，中心不能现算（会跟着尺寸漂 → 看着像整体在移动）
    float wiGizAng = 0.0f;                 // 按下时元素的旋转角
    float wiGizA0 = 0.0f;                  // 按下瞬间「中心→鼠标」的角度（旋转基准）
    bool  wiMulti = false;                 // 多选模式（按钮条上的「多选」）
    std::vector<int> wiMultiIds;           // 多选中的块（按元素 id）
    // 多选整组移动：一次拖动 = 组内每块各自平移同一个 delta（父子关系不再插手）
    bool  wiGroupMove = false;             // 这次移动是不是「整组一起走」
    std::vector<int>  wiGroupIds;          // 组里有哪些块（元素 id）
    std::vector<Vec2> wiGroupBase;         // 各自按下瞬间的 dx/dy
    // 多选整组「集体编辑」：组外框 + 集体缩放 / 集体旋转（2 块及以上才有）
    std::vector<Vec2>  wiGroupCtr;         // 各成员按下瞬间的世界中心
    std::vector<Vec2>  wiGroupSz;          // 各成员按下瞬间的世界尺寸
    std::vector<float> wiGroupAng;         // 各成员按下瞬间的角度
    Vec2  wiGroupC0{0.0f, 0.0f};           // 按下瞬间组外框 min（世界 AABB）
    Vec2  wiGroupC1{0.0f, 0.0f};           // 按下瞬间组外框 max
    Vec2  wiGroupAnchor{0.0f, 0.0f};       // 集体缩放的固定锚点（世界）
    float wiGroupAng0 = 0.0f;              // 集体旋转：按下瞬间「组中心→鼠标」角度
    bool  wiGroupEditOpen = false;         // 集体编辑面板（多选 ≥2 点【编辑】打开：对齐 / 分布）
    int   wiToggleOffId = -1;              // 多选里按住「已选中块」时记下它：松手没拖动 = 退出多选
    // ---- 文档级撤销（唯一栈）：元素数据 + 层级树一起快照，撤销不再让编辑页退出 ----
    struct DocSnap {
        std::vector<WILayer>        layers;
        int                         seq = 0;
        std::vector<layerset::Row>  rows;
        std::vector<char>           collapsed;
        std::vector<char>           hidden;
        std::vector<char>           checked;
        int                         rowSel = -1;
    };
    std::vector<DocSnap> docUndo;
    std::vector<DocSnap> docRedo;
    bool wiDragSnapDone = false;           // 本次拖动/输入是否已压过快照（一次操作只压一份）
    int   wiSnapTag = -1;                  // 上一次压栈的操作类别（同类 + 0.3s 内合并成一步）
    double wiSnapT = -1.0;                 // 上一次压栈时刻（秒）
    // 中键平移画布：已由系统派发（WindowManager），页面侧不再持有状态
    int   wiSelSyncId = -1;                // 画板选中 ↔ 层级行选中的上一次同步 id（双向同步用）

    // ---- 【交互】模板选择面板（右中【交互】拉出，8 张卡片）----
    bool  wiIntOpen = false;
    bool  wiWTPreviewOpen = false;         // 模板预览面板（选模板后先定尺寸再创建）
    int   wiWTPreviewIdx = -1;             // 正在预览的模板下标
    float wiWTScale = 1.0f;                // 预览/创建倍率（1 = 预设原始尺寸，可调大）
    bool  wiWinTplOpen = false;            // 窗口模板面板开关（右中【模板】钮拉出）
    // ---- 待定放置（用户口径：点模板 → 画板出现整套 → 拖手柄等比缩放 / 拖动移动 → 确定固化）----
    bool  wiPlacePending = false;          // 待定态：正在摆放一套新模板（虚拟区域）
    int   wiPlaceRootIdx = -1;             // 底板（虚拟区域）在 wiLayers 的下标：选中它当区域手柄
    int   wiPlacePresetIdx = -1;           // 预设表下标（重算用）
    float wiPlaceScale = 1.0f;             // 当前整套设计倍率（1 = 预设原始尺寸）
    float wiPlaceBaseScale = 1.0f;         // 按下拉伸瞬间的倍率（拖动按它做相对增量，不重算）
    float wiPlaceCX = 0.0f, wiPlaceCY = 0.0f;   // 虚拟区域中心（设计坐标，移动整套时改）
    std::vector<int> wiPlaceIds;           // 整套生成的图层 id（扁平，无 parentId 绑定）
    std::vector<int> wiPlaceSrc;           // 与 wiPlaceIds 对齐：-1=底板，0..n-1=控件下标

    // ---- 【文本】快捷选项（先选字体 / 字号 / 颜色，再落块）----
    bool  wiTextQuick = false;             // 面板开着
    int   wiTqFont = 0;                    // 选中的字体下标（wiFontOptions 顺序；0=默认）
    int   wiTqTop  = 0;                    // 字体下拉：列表第一项下标（长列表滚动）
    bool  wiTqFontOpen = false;            // 字体下拉展开
    int   wiTqFontVis = 0;                 // 本次弹层显示几行
    float wiTqSize = 48.0f;                // 字号
    Color wiTqColor{0.08f, 0.08f, 0.08f, 1.0f};   // 文字颜色
    bool  wiTqWantColor = false;           // 刚点了颜色行 → 打开系统调色板

    // ---- 属性面板（按钮条上的「编辑」打开）----
    elemp::State elemProp;
    int wiPropIdx = -1;                    // 面板正在编辑哪一块（画板下标）

    // ---- 页面归属：每个布局页有自己的元素表，切页不串（新建页一定是空的）----
    std::string wiLayerOwner;                                  // 当前布局页（卡片 id）
    std::map<std::string, std::vector<WILayer>> wiPages;       // 各页元素（离开时存回）
    std::map<int, WILayer> wiTrash;                            // 删掉的块（撤销删行时按 id 拿回来）

    // ---- 【页面】页条目管理（悬浮窗分类的卡片：新建 / 重命名 / 多选 / 删除）----
    // 卡片列表数据源：wiPageList；标签页/渲染/点击/持久化都读这一份。
    // 选择集合按 **页面 id** 记，不按下标 —— 新建/删除/切分类之后下标会整体漂移，
    // 按下标存是旧版的错源（删一张后勾选就错位）。改名/删除/选择三件事的落地函数
    // 统一在 ModPage_Pages.cpp，别在渲染或点击里各写一遍。
    struct WIPageEntry { std::string id; std::string name; std::string icon; };
    std::vector<WIPageEntry> wiPageList;   // 页面条目（本地 index.txt 读回，无档 = 空）
    bool  wiPageInited = false;            // 是否已从本地读回（只读一次）
    std::vector<std::string> wiPageSel;    // 多选：勾选中的页面 id（按 id，不按下标）
    bool  wiPageMulti = false;             // 多选模式（工具条常驻；有选中时自动进入）
    int   wiPageHover = -1;                // 悬停的卡片下标（-1 = 无）
    int   wiPageHoverPart = 0;             // 0=卡体 1=勾选框 2=更多钮
    int   wiPageBarHover = -1;             // 标题行工具条悬停：0=多选 1=删除选中 2=完成
};

struct ModSave {
    std::string out;
    void op(const char* k, const std::string& v) {
        out += k; out += ' '; out += std::to_string(v.size()); out += ':'; out += v; out += '\n';
    }
    void op(const char* k, int v) { out += k; out += ' '; out += std::to_string(v); out += '\n'; }
    void op(const char* k, float v) {
        char b[48]; std::snprintf(b, sizeof b, "%.7g", (double)v);
        out += k; out += ' '; out += b; out += '\n';
    }
    void op(const char* k, bool v) { out += k; out += (v ? " 1\n" : " 0\n"); }
    void op(const char* k, const Color& c) {
        char b[96]; std::snprintf(b, sizeof b, "%.7g %.7g %.7g %.7g",
                                  (double)c.r, (double)c.g, (double)c.b, (double)c.a);
        out += k; out += ' '; out += b; out += '\n';
    }
    void operator()(const char* k, const std::string& v) { op(k, v); }
    void operator()(const char* k, int v) { op(k, v); }
    void operator()(const char* k, float v) { op(k, v); }
    void operator()(const char* k, bool v) { op(k, v); }
    void operator()(const char* k, const Color& v) { op(k, v); }
    // 写侧「有这个键吗」恒 true：可选键在写路径上永远输出（读侧才需要判断存在性）
    bool has(const char*) const { return true; }
};

struct ModRead {
    const std::string& in;
    size_t pos = 0;
    bool ok = true;
    std::string err;
    explicit ModRead(const std::string& s) : in(s) {}

    bool peekKey(const char* k) {
        const size_t sp = in.find(' ', pos);
        if (sp == std::string::npos) { ok = false; err = "缺空格"; return false; }
        if (in.compare(pos, sp - pos, k) != 0) {
            ok = false; err = std::string("期望 ") + k + " 得到 " + in.substr(pos, sp - pos);
            return false;
        }
        pos = sp + 1;
        return true;
    }
    // 「有这个键吗」：**只看不吃**（纯前瞻）。真读值仍走后面的 v(key, value) ——
    // 旧版这里会把键名连同空格一起吃掉，调用方紧接着再 v(key,...) 就会把「值」当成键比，
    // 报「期望 vradPx 得到 0:」（2026-12-06 修的 .mod 往返失败）。
    bool has(const char* k) {
        if (!ok) return false;
        const size_t sp = in.find(' ', pos);
        if (sp == std::string::npos) return false;
        return in.compare(pos, sp - pos, k) == 0;
    }

    // 整行标记（如 L / E，独占一行、后面没有空格）
    bool peekLine(const char* k) {
        const size_t n = std::string(k).size();
        if (in.compare(pos, n, k) != 0) { ok = false; err = std::string("期望行 ") + k; return false; }
        const size_t p = pos + n;
        if (p < in.size() && in[p] == '\n') { pos = p + 1; return true; }
        ok = false; err = std::string("缺换行 ") + k;
        return false;
    }
    bool readRestOfLine(std::string& s) {
        const size_t e = in.find('\n', pos);
        if (e == std::string::npos) { ok = false; err = "缺行尾"; return false; }
        s.assign(in, pos, e - pos);
        pos = e + 1;
        return true;
    }
    bool readStr(std::string& v) {
        const size_t c = in.find(':', pos);
        if (c == std::string::npos) { ok = false; err = "字符串缺长度"; return false; }
        const size_t n = (size_t)std::strtoul(in.substr(pos, c - pos).c_str(), nullptr, 10);
        pos = c + 1;
        if (pos + n > in.size()) { ok = false; err = "字符串越界"; return false; }
        v.assign(in, pos, n);
        pos += n;
        if (pos >= in.size() || in[pos] != '\n') { ok = false; err = "字符串缺换行"; return false; }
        ++pos;
        return true;
    }
    bool readNum(double& d) {
        std::string ln;
        if (!readRestOfLine(ln)) return false;
        d = std::strtod(ln.c_str(), nullptr);
        return true;
    }

    void operator()(const char* k, std::string& v) {
        if (!ok) return; if (!peekKey(k)) return; readStr(v);
    }
    void operator()(const char* k, int& v) {
        if (!ok) return; if (!peekKey(k)) return;
        double d = 0; if (readNum(d)) v = (int)d;
    }
    void operator()(const char* k, float& v) {
        if (!ok) return; if (!peekKey(k)) return;
        double d = 0; if (readNum(d)) v = (float)d;
    }
    void operator()(const char* k, bool& v) {
        if (!ok) return; if (!peekKey(k)) return;
        double d = 0; if (readNum(d)) v = (d != 0.0);
    }
    void operator()(const char* k, Color& c) {
        if (!ok) return; if (!peekKey(k)) return;
        std::string ln; if (!readRestOfLine(ln)) return;
        float r = 0, g = 0, b = 0, a = 1;
        std::sscanf(ln.c_str(), "%f %f %f %f", &r, &g, &b, &a);
        c = Color(r, g, b, a);
    }
};

template <class V>
void visitLayer(State::WILayer& L, V& v) {
    v("name", L.name); v("path", L.path); v("kind", L.kind);
    v("w", L.w); v("h", L.h); v("dx", L.dx); v("dy", L.dy); v("ang", L.ang);
    // 绝对距离（可选键：老档没有这行 → 保持默认 0，等于纯贴边）
    if (v.has("absDx")) v("absDx", L.absDx);
    if (v.has("absDy")) v("absDy", L.absDy);
    v("rotPivot", L.rotPivot);
    v("id", L.id); v("opacity", L.opacity);
    v("flipH", L.flipH); v("flipV", L.flipV); v("visible", L.visible);
    v("clipOverflow", L.clipOverflow); v("posMode", L.posMode);
    v("grid", L.grid); v("anch", L.anch);
    v("parentId", L.parentId);
    v("tint", L.tint); v("tintRole", L.tintRole); v("shape", L.shape);
    v("vround", L.vround);
    // 方形逐角圆润：稀疏串 "i:v"；旧档没有这一行时，用整体 vround 展开成四角同值（迁移，不是第二个源）。
    if (L.shape == 1) {
        std::string cs = wi::cornerText(L.crn, wi::kCornerRectCount);
        if (v.has("crn")) v("crn", cs);
        wi::cornerParse(cs, wi::kCornerRectCount, L.crn);
        if (cs.empty() && L.vround >= 0.0f)
            for (int ci = 0; ci < wi::kCornerRectCount; ci++) L.crn[ci] = L.vround;
        const float u = wi::cornerUniform(L.crn, wi::kCornerRectCount);
        L.vround = (u == wi::kRoundMixed) ? wi::kRoundFollow : u;   // 整体位 = 四角同值镜像
    }
    // 圆角是否随放大 + 关闭跟随后固化的半径（稀疏串，绝对长度；缺字段 = 关 + 未固化）
    v("vradFollow", L.vradFollow);
    {
        std::string rs = wi::radText(L.vradPx, wi::kCornerRectCount);
        if (v.has("vradPx")) v("vradPx", rs);
        wi::radParse(rs, wi::kCornerRectCount, L.vradPx);
    }

    v("vsides", L.vsides); v("aa", L.aa); v("blur", L.blur);
    v("text", L.text); v("fontPath", L.fontPath);
    v("fontSize", L.fontSize); v("lineGap", L.lineGap); v("charGap", L.charGap);
    v("weight", L.weight); v("strokeW", L.strokeW);
    v("strokeColor", L.strokeColor); v("textColor", L.textColor);
    v("textRole", L.textRole); v("strokeRole", L.strokeRole); v("shadowRole", L.shadowRole);
    v("alignH", L.alignH); v("alignV", L.alignV); v("autoSize", L.autoSize);
    v("textType", L.textType);
    v("textShadow", L.textShadow); v("shadowDist", L.shadowDist);
    v("shadowAng", L.shadowAng); v("shadowColor", L.shadowColor);
    v("tpl", L.tpl); v("wOn", L.wOn); v("wVal", L.wVal); v("wIdx", L.wIdx);
    v("splitRatio", L.splitRatio);
}

} // namespace modpage
} // namespace ui
