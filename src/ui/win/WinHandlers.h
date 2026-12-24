// AI生成
#pragma once
// ============================================================
// 窗口处理器声明（配置表 handlerName 对应的全部实现）
//
// 处理器规范（规范 §一/§九）：
//   - 只画窗口内容区（底板/标题栏/按钮/滚动条/裁剪由系统统一处理）
//   - 布局单源化：每个模块一个 layout() 函数，render/hover/click
//     三处共用同一次几何计算（根治旧架构"三处重复"问题）
//   - 模块私有状态用 win.getState<T>() 存取（零引擎改动）
//   - 需要滚动的内容用 RegionSystem 申请区域（系统自动滚动容器）
//   - 打开新窗口用 g_layerStack.pendingOpen（帧末统一创建）
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"
#include "TextInputSystem.h"   // EditText（键盘窗绑定目标类型）
#include "LayerGraphSystem.h" // LayerGraphPage（层级页数据跨面板共用）
#include <vector>
#include <string>
#include <functional>

namespace ui {
// ---- 模板窗处理器（备份原样还原）----
// 停靠（handler_dock，dock_lr/dock_tb 共用）
void renderDock(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickDock(WindowInstance& win, const Vec2& m);
void  hoverDock(WindowInstance& win, const Vec2& m);
// 调试（handler_debug，可多实例）
void renderDebug(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickDebug(WindowInstance& win, const Vec2& m);
void  hoverDebug(WindowInstance& win, const Vec2& m);
void AddDebugLog(const char* utf8);
// 侧边设置（handler_side_settings）
void renderSideSettings(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickSideSettings(WindowInstance& win, const Vec2& m);
void  hoverSideSettings(WindowInstance& win, const Vec2& m);
// 悬浮球（handler_ball_demo）
void renderBallDemo(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickBallDemo(WindowInstance& win, const Vec2& m);
void  hoverBallDemo(WindowInstance& win, const Vec2& m);
// 3D 倾斜页面（handler_tilt_page）
namespace tiltpage {
void renderTiltPage(RenderDevice* dev, WindowInstance& win, float alpha);
void updateTiltPage(WindowInstance& win, float dt);
bool clickTiltPage(WindowInstance& win, const Vec2& m);
void hoverTiltPage(WindowInstance& win, const Vec2& m);
void dragTiltPage(WindowInstance& win, const Vec2& m);
void releaseTiltPage(WindowInstance& win, const Vec2& m);
} // namespace tiltpage


// ---- 模组页的「标签」状态（模组页与各页组件共用；定义放这里避免两处复制）----
// 用户口径 2026-11-21：分割只负责「显示哪块」，状态与页面数据挂在标签身上。
namespace modpage {
struct ModItem {
    int  id    = 0;      // itemId（0=设置 1=AI 2=文件管理编辑）
    int  page  = 0;      // 该标签停的页（设置页：0=页面风格 1=智能体）
    int  hover = -1;     // 该标签页里左侧导航被悬停的行
    bool open  = true;   // 该标签的页面是否在显示（单标签时当开/关用）
    // 文件管理标签自己的页面状态（只 id==2 用；其它标签不读）
    // 全部按「相对 exe 的目录路径」记，磁盘重扫后索引变了也不失效
    std::vector<std::string> fileClosed;   // 被折叠的目录（空 = 全展开）
    bool fileFoldsInit = false;            // 首次渲染时给挂载点铺「默认折叠」（只做一次）
    std::string fileSel;                   // 选中目录（空 = 无选中）
    std::string fileHover;                 // 悬停目录（空 = 无悬停）
    // 文件内容标签（id==3）绑定的文件：相对 exe 的路径；空 = 不是文件标签
    std::string docPath;
};
}   // namespace modpage

// ---- 警告窗口（handler_warning） ----
void renderWarning(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickWarning(WindowInstance& win, const Vec2& m);
void  hoverWarning(WindowInstance& win, const Vec2& m);

// ---- 退出确认窗口（handler_exit_confirm） ----
void renderExitConfirm(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickExitConfirm(WindowInstance& win, const Vec2& m);
void  hoverExitConfirm(WindowInstance& win, const Vec2& m);

// 游戏菜单（handler_game_menu）/ 运行状态角标（handler_game_hud）随游戏内核
// 删除（2026-11-17）：两者都只在 3D 世界底页存在，UI 引擎没有世界可叠加。

// ---- 调试设置窗（handler_debug_settings）：F2 唤起，与「设置」同款侧边导航大窗 ----
// 四页：运行 / 渲染 / 环境（只读诊断）+ 层级（维护用窗口栈沙盘，见 LayerGraphSystem）
void renderDebugSettings(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickDebugSettings(WindowInstance& win, const Vec2& m);
void  hoverDebugSettings(WindowInstance& win, const Vec2& m);
void  dragDebugSettings(WindowInstance& win, const Vec2& m);
void  releaseDebugSettings(WindowInstance& win, const Vec2& m);
bool  wheelDebugSettings(WindowInstance& win, const Vec2& m, float delta);

// 层级页数据（唯一来源）：F2 调试窗与玩家侧「查看」面板共用同一份数据；
// 绘制靠 LayerGraphSystem::drawRowCard（同一套卡片），两边只差「框多大、列哪些行」。
namespace dbset {
LayerGraphPage buildLayerPageData();
}

// ---- 模组页（handler_mod_page）：工具条第 2 钮「模组」打开的全屏工具页 ----
// 2026-11-21：整屏黑 40% 底；顶部 5% 固定区；下面三区 + 可拖竖分割线；
// 右上【1】【2】= 区域1/区域2 显隐（自绘，在系统关闭钮左侧）；
// 分割线拖到最小 → 该区隐藏 + 底部自绘提示胶囊。三区内部暂无内容。
void renderModPage(RenderDevice* dev, WindowInstance& win, float alpha);
// 模组页左侧控制条单独可画：详细编辑页是全屏窗、自带 40% 压底，
// 压底会把下层的条盖掉，所以编辑页要在自己最上面再补画一次这一条。
void drawModPageBand(RenderDevice* dev, float alpha);
// 编辑页盖住模组页时，条上的按下/悬浮借这两个入口转给模组页处理
// （编辑页是全屏窗，会把点击整窗吞掉并当成拖动，不转过去条就是「摆设」）。
// 【−】调试模式：页面留着、世界可交互（GameContent 用它决定是否放行世界输入）
bool modPageWorldFree();
// 开发者工具·设置（不是独立窗）：给一块矩形就把设置画进去（模组页右内容区用）
// slot = 第几列（滑条 id 按列派生，同窗口内唯一；多列可同时开）
void renderDevSettingPanel(RenderDevice* dev, WindowInstance& win, const Rect& area,
                           int page, int hoverTab, float alpha, int slot);
bool clickDevSettingPanel(const Rect& area, const Vec2& m, int& page);
void hoverDevSettingPanel(const Rect& area, const Vec2& m, int& hoverTab);
// 进阶光影·数据窗（handler_shader_data）随体素天空盒剥离（Plume-UI 移植）。

// ---- 资源数据窗（2026-12-14 新增，两扇窗共用一份实现 WinHandlers_AssetData.cpp）----
//   theme_data「外观·数据」：themes/*.json + 内置两套（内置没有文件，不能删/改名）
//   font_data 「字体·数据」：assets/fonts 里每一档字体（当前 = system.txt 那档）
// 交互（与进阶光影·数据窗同一套手势）：点行 = 更换成这档；行尾 × = 两次点击真删文件；
//   底部「导入」（项目内可视化挑文件，不开系统对话框）/「重命名」（行内输入，回车确认、
//   Esc 取消）/「刷新」。选中行的完整路径与大小常驻窗底状态行 = 详细查看。
// 删的是磁盘上的真文件；删「正在用的」会先切回默认再删（不留悬空引用）。
void renderThemeData(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickThemeData(WindowInstance& win, const Vec2& m);
void hoverThemeData(WindowInstance& win, const Vec2& m);
void updateThemeData(WindowInstance& win, float dt);

void renderFontData(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickFontData(WindowInstance& win, const Vec2& m);
void hoverFontData(WindowInstance& win, const Vec2& m);
void updateFontData(WindowInstance& win, float dt);


// ---- 文件内容标签页（item.id == 3：标签名 = 文件名，正文 = 可编辑文本） ----
// 内存单源：按「相对 exe 路径」存一份编辑缓冲（堆稳定，焦点指针不会因 vector 扩容悬垂）
void renderFileDocPanel(RenderDevice* dev, WindowInstance& win, const Rect& area,
                        modpage::ModItem& item, float alpha, int slot);
bool clickFileDocPanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot);
void hoverFileDocPanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot);
// 正文拖选（鼠标按住后移动 → 扩展选区；由 mod_page 的 dragModPage 转发；命中返回 true 吃掉拖动）
bool fileDocDragSelect(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot);
void fileDocEndSelect();                                 // 松开鼠标：结束本次拖选
bool fileDocOwnsFocus();                                 // 当前文本焦点是否在某个文件正文（宿主热键守卫）
float fileDocZoom(int dir);                              // 正文整体字号 ±1（12~28px，返回新值）
float fileDocFontPx();                                   // 当前正文字号
void  fileDocSetFontPx(float px);                        // 恢复字号（状态存档用）
bool fileDocImageWheelZoom(const std::string& path, float delta);  // 图片标签滚轮缩放（true=已处理）
void fileDocImageBeginDrag(const Vec2& m, int slot);               // 图片正文按下：开始平移
bool fileDocImageDrag(WindowInstance& win, const Vec2& m);         // 拖动中（true=吃掉，防误拖分割线）
void fileDocEndImageDrag();                                        // 松开：结束平移
bool fileDocDirty(const std::string& path);              // 有未保存修改
bool fileDocSave(const std::string& path);               // 写回磁盘
void fileDocDiscard(const std::string& path);            // 丢掉内存改动（关标签用）

// ---- 未保存确认窗（file_confirm）----
void fileConfirmAskUnsaved(const std::string& path);   // 弹窗前指定「在问哪个文件」（保存/不保存/取消）
void fileConfirmAskDelete(const std::string& path);    // 同一窗切「删除确认」文案
void renderFileConfirm(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickFileConfirm(WindowInstance& win, const Vec2& m);
void hoverFileConfirm(WindowInstance& win, const Vec2& m);
// 确认窗把用户选择交回模组页（0=保存并关 1=不保存关 2=取消），标签容器由模组页自己动
void modPageSubmitDocClose(int action);
// 删除确认的选择交回模组页（1=确认删除 0=取消）
void modPageSubmitFileDelete(int ok);

// ---- 页面库卡片管理（【页面】页 ·「悬浮窗」分类：改名 / 删除 / 右键菜单）----
// 三个注册窗（配置表各一条）：
//   page_rename  改名浮窗：输入框 + 取消/确定（Enter 提交、Esc 放弃输入）
//   page_delete  删除确认：删除按钮**连点两次**才执行（第一次只武装）
//   page_menu    卡片右键菜单：ID（只读）/ 打开布局 / 重命名 / 复制一份 / 复制 ID / 多选 / 删除（走通用 ctxmenu）
// 打开入口只有下面三条；窗口只负责问，改名/删除的落地在 modpage（ModPage_Pages.cpp）。
namespace pageops {
void openRename(const std::string& pageId);
void openDelete(const std::vector<std::string>& pageIds);
void openMenu(const std::string& pageId, const Vec2& at);
// 内容卡片（方块 / 道具 / 3D方块）的三点菜单：复制一份 / 复制 ID / 删除
// kind：0=方块 1=道具 2=3D方块（与 CardItem::kind 同口径）
void openItemMenu(int kind, const std::string& id, const Vec2& at);

void renderPageRename(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickPageRename(WindowInstance& win, const Vec2& m);
void hoverPageRename(WindowInstance& win, const Vec2& m);
void updatePageRename(WindowInstance& win, float dt);   // 首次进入：塞当前名 + 聚焦输入框

void renderPageDelete(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickPageDelete(WindowInstance& win, const Vec2& m);
void hoverPageDelete(WindowInstance& win, const Vec2& m);

void renderPageMenu(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickPageMenu(WindowInstance& win, const Vec2& m);
void hoverPageMenu(WindowInstance& win, const Vec2& m);
}   // namespace pageops

// ---- 图标选择悬浮窗（icon_pick，独立窗；绘制自成一版，扫描复用素材面板）----
// 结口在 IconPickWindow.h：iconpick::bindTarget / openPicker。
// 这里只给配置表用的七个回调（render/click/hover/drag/release/wheel/update）。
namespace iconpick {
void renderIconPick(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickIconPick(WindowInstance& win, const Vec2& m);
void hoverIconPick(WindowInstance& win, const Vec2& m);
void dragIconPick(WindowInstance& win, const Vec2& m);
void releaseIconPick(WindowInstance& win, const Vec2& m);
bool wheelIconPick(WindowInstance& win, const Vec2& m, float delta);
void updateIconPick(WindowInstance& win, float dt);
}   // namespace iconpick

// ---- 文件操作菜单（file_menu / file_menu_dir）已删除 ----
// 文件树键盘剪贴板：0=复制 1=剪切 2=粘贴（作用于锁定行；无锁定项返回 false）
bool modPageClipboardOp(int op);
// 模组页右键入口（handler.rightClick）
bool rightClickModPage(WindowInstance& win, const Vec2& m);
// 模组页剪辑板/字号动作入口（handler.clipAction）：0/1/2=复制/剪切/粘贴 3/4=字号±
bool clipActionModPage(WindowInstance& win, int action);
// 开发者工具底的黑度单源（默认 0.40；设置页滑条读写它，模组页三块区域取用）
float  modPageBoxAlpha();
float* modPageBoxAlphaPtr();
// 开发者工具的前景/底色单源（默认 白 / 黑；设置页色块走系统调色板改写）
// 浮窗（page_menu 等）必须跟这两个色走：用户把底色调白、UI 色调黑时，
// 浮窗就是白底黑字，与模组页一致；不允许浮窗自己去取主题 devOverlay 色（会撞成白底白字）。
Color  modPageBgColor();
Color  modPageFgColor();
Color  modPageReadableFg();   // 与底色撞色时自动反底的字色（浮窗专用，正常情况 = modPageFgColor()）
Color* modPageBoxColorPtr();
Color* modPageFgColorPtr();
// 模组页自画的悬浮球（win.ball.custom = true 时由 LayerStack 调用，只画视觉）
void renderModPageBall(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickModPage(WindowInstance& win, const Vec2& m);
void hoverModPage(WindowInstance& win, const Vec2& m);
void dragModPage(WindowInstance& win, const Vec2& m);
bool wheelModPage(WindowInstance& win, const Vec2& m, float delta);
void releaseModPage(WindowInstance& win, const Vec2& m);
void updateModPage(WindowInstance& win, float dt);

// ---- UI 悬浮窗（handler_ui_float）：布局页左上【设置】打开，居中 ----
// 2026-11-24 用户口径：「按下设置打开悬浮窗，叫：UI悬浮窗，居中，绘制模板暂时没有选项」
// 本窗只画模板占位（标题「模板」+ 空槽 + 暂无选项），不加任何选项；
// 标题栏 / 关闭钮走系统 chrome（配置表 WIN_HAS_CLOSE，标题 = 配置表 title）。
void renderUIFloat(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickUIFloat(WindowInstance& win, const Vec2& m);
void hoverUIFloat(WindowInstance& win, const Vec2& m);
void dragUIFloat(WindowInstance& win, const Vec2& m);
void releaseUIFloat(WindowInstance& win, const Vec2& m);
bool wheelUIFloat(WindowInstance& win, const Vec2& m, float delta);

// ---- 层级设置：**不是窗口**（用户口径「不创建悬浮窗显示右边，类似下拉按钮打开的选项」）----
// 布局页右上【层级】钮拉出的下拉面板，独立模块见 LayerSetPanel.h / .cpp，由模组页转调。

// ---- 模组页条目（标签条 / 文件选择补标签共用）----
void modPageAddItem(int region, int itemId);
const char* modItemLabel(int itemId);   // 0=设置 1=AI 2=文件管理编辑 3=文件

// ---- 模组页 ↔「沙盘设置」浮窗（handler_ui_float）的交接 ----
// 布局页画布偏好：guide 0 关闭/1 十字/2 3×3/3 5×5。
// ratio = **演示窗口比例**（0 跟随当前窗口/1 16:9/2 16:10/3 4:3/4 21:9）：
//   只影响【演示】预览的画布，编辑画布恒 1920×1080，永远不会被它带动（用户口径 2026-12-06）。
// 写 = 立刻改档 + 落盘（mod_page.state 的 sb 行）
// 单独编辑的画布范围**不在这里**：归元素自己的专属参数（P_SB_W / P_SB_H，0 = 无限）。
constexpr int kSbGuideCount = 4;
constexpr int kSbRatioCount = 5;
// 页级布局适配（每个页面/悬浮窗各自一份）：0 等比留白（默认）/ 1 贴边重排
constexpr int kLayoutFitCount = 2;
bool modPageLayoutFitView(int* fit);
void modPageSetLayoutFit(int fit);
const char* modPageLayoutFitName(int i);
bool modPageSandboxView(int* guide, int* ratio);
void modPageSetSandboxView(int guide, int ratio);
// 档位文案（设置窗只显示、不自己写一份名字；越界回落到默认档）
const char* modPageSbGuideName(int i);
const char* modPageSbRatioName(int i);
// 红线层级：0 = 元素之下（最后面）/ 1 = 元素之上（最前，盖住 UI 按钮）
bool modPageGuideTopView(int* top);
void modPageSetGuideTop(int top);
bool modPageSafeView(int* on);      // 16:9 安全区绿框：1 开 0 关
void modPageSetSafe(int on);
const char* modPageSbGuideTopName(int i);

// 演示页行为（「演示」按钮打开的整页预览）：
//   dim   0 无遮罩（默认）/ 1 全屏半透明遮罩
//   blank 0 点空白关闭页面（默认）/ 1 点空白无反应但可调层级 / 2 点空白无任何交互
//         三档的前提是页面配了窗口按钮；没配 → 一律点空白关闭（不许出现关不掉的窗）
constexpr int kSbBlankCount = 3;
bool modPageDemoView(int* dim, int* blank);
void modPageSetDemoView(int dim, int blank);

// ---- 颜色选择器（handler_color_picker） ----
void renderColorPicker(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickColorPicker(WindowInstance& win, const Vec2& m);
void  hoverColorPicker(WindowInstance& win, const Vec2& m);
void  dragColorPicker(WindowInstance& win, const Vec2& m);
void  releaseColorPicker(WindowInstance& win, const Vec2& m);
// 取色器绘制原语（系统单源）：SV 拾色区 + Hue 彩虹竖条。
// 取色窗自己用；画板上的「调色板」控件也走它们（禁止另写一套渐变）。
namespace picker {
void  drawColorSVArea(RenderDevice* dev, const Rect& r, float hue, float alpha = 1.0f);
void  drawColorHueBar(RenderDevice* dev, const Rect& r, float alpha = 1.0f);
} // namespace picker
// R/G/B/Alpha/Hex 精确输入：统一走 TextInputSystem（g_winMgr.textInput()），
// click 命中值框时 requestFocus，提交解析在 EditText::onCommit


// ---- 数字键盘（handler_keypad_numeric；0-9 . - + 退格/清空） ----
void renderKeypadNumeric(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickKeypadNumeric(WindowInstance& win, const Vec2& m);
void  hoverKeypadNumeric(WindowInstance& win, const Vec2& m);

// 键盘窗目标输入框绑定（数值输入框点击时注入，仅数字键盘）：
// ownerKind/ownerId = 焦点持有者（TEXT_OWNER_PAGE+页索引 或 TEXT_OWNER_WINDOW+窗实例 id）。
void bindKeypadTarget(EditText* t, int ownerKind, int ownerId);

// 背包（handler_inv）/ 物品操作（handler_inv_item）/ 大地图（handler_big_map）
// 随体素世界与游戏业务一并剥离（Plume-UI 移植）。

// ---- 颜色选择器目标注入（主题工作室 → 颜色选择器，模块间参数传递） ----
// 三种绑定方式（互斥，后写覆盖）：主题工作室点击色块时调用其一，
// 随后 pendingOpen 选择器；帧末 openPending 创建后由 PollColorPickerBinding
// 完成绑定（一次性同步 HSV + 停靠定位）。
//   成员指针版：兼容任意字段直绑
//   55 色项表索引版：主题色「详细」子模式的色块（itemIndex → 成员指针查表）
void BindColorPickerThemeItem(int themeIndex, int itemIndex);
//   自定义背景颜色槽位版（0=纯色 1-4=渐变四角 5=网格底色 6=网格线色）
void BindColorPickerBgSlot(int slot);
//   自定义 Color* 目标版（bindMode=3，写回任意 Color 变量）
void BindColorPickerCustom(Color* target);
// 只许裸色版：绑 Color* 且本次打开不出现「系统配色」页、不接受令牌。
// 用在「基本色 / 图标色」这类要写进文件的数据上——颜色必须是一个具体 RGB，不能跟主题走。
void BindColorPickerCustomBare(Color* target);
//   主题色令牌版（bindMode=4）：目标存 int，0 = 没用主题色，n = 色项下标+1。
//   选择器点主题色块时只写这个 int（不写 RGB）；调用方拿它到系统现查颜色
//   （ColorItemValue），所以元素颜色会跟着主题切换变化。
//   可与 Custom 版同时绑定：点了主题色 → 令牌生效；再动 SV/预设/RGB → 令牌清 0。
void BindColorPickerRole(int* roleTarget);
// 反查当前绑定：调色板正绑着 target（+ roleTarget，可为空）时返回 true。
// 消费方（元素属性面板等）只在 true 时才把取色缓冲写回，避免拿过期值顶掉元素颜色。
bool ColorPickerBoundTo(const Color* target, const int* roleTarget);
bool ColorPickerBoundToTarget(const Color* target);   // 只按颜色缓冲反查（忽略令牌目标）
// 打开位置停靠：参考窗口右侧（越屏翻左、再越屏居中），仅新建/淡入期生效
void SetColorPickerSpawnNear(int refWinId);
void PollColorPickerBinding();
// 55 色项表共享访问：itemIndex → ThemeColors 成员指针（越界返回 nullptr）
// 表定义在主题工作室实现内，颜色选择器/其他模块经此复用（单源零复制）
Color ThemeColors::*ColorItemMember(int itemIndex);
// 主题色令牌取值（55 色项表唯一入口）：
//   ColorItemCount()  项数
//   ColorItemName(i)  显示名（"强调色" 等，越界返回 ""）
//   ColorItemValueAt(c, i) 任意主题解析；ColorItemValue(i) = 当前主题
int ColorItemCount();
const char* ColorItemName(int itemIndex);
Color ColorItemValueAt(const ThemeColors& c, int itemIndex);
Color ColorItemValue(int itemIndex);
// 分组访问（12 组，布局排版用；表仍在主题工作室一处）：
//   ColorItemGroupCount()      组数
//   ColorItemGroupName(gi)     组名（"背景"/"按钮"…）
//   ColorItemGroupStart(gi)    该组首项下标
//   ColorItemGroupSize(gi)     该组项数
int ColorItemGroupCount();
const char* ColorItemGroupName(int groupIndex);
int ColorItemGroupStart(int groupIndex);
int ColorItemGroupSize(int groupIndex);

// HUD 布局编辑器（handler_hud_layout）随体素世界的 hud:hotbar 一并剥离（Plume-UI 移植）。

// 创建世界（handler_create_world）随体素世界剥离（Plume-UI 移植）。

// ---- 游戏设置（handler_game_settings，主页"设置"按钮 / F4 全局 打开） ----
// 侧栏导航（标题+副标题）+ 卡片内容区：内容全部来自 UI 静态行表
// （窗口 / 画面 / 控件风格 / 渲染线程），窗口居中由配置表 ANCHOR_CENTER 声明
void renderGameSettings(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickGameSettings(WindowInstance& win, const Vec2& m);
void  hoverGameSettings(WindowInstance& win, const Vec2& m);
void  dragGameSettings(WindowInstance& win, const Vec2& m);
void  releaseGameSettings(WindowInstance& win, const Vec2& m);
bool  wheelGameSettings(WindowInstance& win, const Vec2& m, float delta);
// 每帧更新：透明全屏模式把窗口几何钉死（不许被拖动/重排拽回小窗）
void  updateGameSettings(WindowInstance& win, float dt);

// 模组参数（handler_mod_params，世界内 F3）依赖体素世界光影，随世界剥离（Plume-UI 移植）。

// 调试设置（handler_debug_settings）随游戏内核删除（2026-11-17）：
// 它的三个页（调试·世界 / 诊断 / 危险）全部由引擎侧设置行表驱动，
// 内核删掉后没有一行可展示。

// ---- 运行时页面窗（handler_ui_page）：编辑器左下【演示】把当前页内存层表交给它整页预览 ----
// 与编辑器共用 wiDrawLayerContent（画什么）和 wiLayoutResolve（怎么摆），不另写一套。
void  openPageWindow(const std::string& pageId);          // 排队打开 ui_page（脚本页 id）
void  renderUIPage(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickUIPage(WindowInstance& win, const Vec2& m);
void  hoverUIPage(WindowInstance& win, const Vec2& m);
void  dragUIPage(WindowInstance& win, const Vec2& m);     // 运行时页面：内容拖拽（沙盘平移 / 滑条拖动）
void  releaseUIPage(WindowInstance& win, const Vec2& m);  // 运行时页面：松手复位
// 元素 onClick 事件名 → 宿主回调（UI 层不直接依赖脚本）
void  setPageEventSink(std::function<void(const char*)> sink);

//   规则：F4 设置里每行带 key 的项自动存取（Row::key，见 WinHandlers_Graphics_Internal.h）。
//   boot  启动早期读回一次（首帧就是上次的设置）；tick 每帧比对，变了且静默 0.6s 落盘；
//   flush 退出前强制落盘。
namespace gset { namespace persist {
void boot();
void flush();
void restoreSession(const char* rid, int& tab, uint64_t* collapsed, uint64_t* sec, int pageCount,
                    int& fsMode, bool& fsTwoCol, float* scrollByPage);
void rememberSession(const char* rid, int tab, const uint64_t* collapsed, const uint64_t* sec, int pageCount);
}}

} // namespace ui
