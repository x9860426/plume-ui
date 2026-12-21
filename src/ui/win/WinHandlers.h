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

// ---- 宽屏首次提示（handler_wide_hint） ----
// 设备比例 >16:9 时首次进游戏自动设 120% 缩放并告知；不同意一键改回。
namespace widehint {
void maybePrompt(int screenW, int screenH);   // 宿主 frameBegin 每帧调（内部只探测一次）
void renderWideHint(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickWideHint(WindowInstance& win, const Vec2& m);
void hoverWideHint(WindowInstance& win, const Vec2& m);
}

// 游戏菜单（handler_game_menu）/ 运行状态角标（handler_game_hud）随游戏内核
// 删除（2026-11-17）：两者都只在 3D 世界底页存在，UI 引擎没有世界可叠加。

// ---- 设置窗口（handler_settings / handler_login / handler_about 各一处理器） ----
// 三变体由配置表 handlerName 分派，渲染代码内零 if(id=="xxx") 分支。
void renderSettings(RenderDevice* dev, WindowInstance& win, float alpha);
void renderAbout(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickSettings(WindowInstance& win, const Vec2& m);
void  hoverSettings(WindowInstance& win, const Vec2& m);
void  dragSettings(WindowInstance& win, const Vec2& m);
void  releaseSettings(WindowInstance& win, const Vec2& m);

// ---- 停靠窗口（handler_dock，dock_lr/dock_tb 共用） ----
void renderDock(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickDock(WindowInstance& win, const Vec2& m);
void  hoverDock(WindowInstance& win, const Vec2& m);

// ---- 调试窗口（handler_debug，可多实例） ----
void renderDebug(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickDebug(WindowInstance& win, const Vec2& m);
void  hoverDebug(WindowInstance& win, const Vec2& m);
// 调试日志收集（业务方随时调用，所有调试窗口共享展示）
void AddDebugLog(const char* utf8);

// ---- 背包/大地图/游戏菜单/物品操作：随体素世界与游戏业务一并剥离（Plume-UI 移植） ----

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

// 开发者工具·文件管理编辑（不是独立窗）：同一块内容区，画一棵「内核框架 / 编辑模组 / 下载模组」树
// slot = 第几列（RegionSystem 区域 id 与选中态按标签下标派生）
void renderModFilePanel(RenderDevice* dev, WindowInstance& win, const Rect& area,
                        modpage::ModItem& item, float alpha, int slot);
// outFile 非空且点到「文件」行时，回填该文件的相对路径（调用方据此新建文件标签）
bool clickModFilePanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot, std::string* outFile = nullptr);
void hoverModFilePanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot);
// 右键命中：outPath 填被右键的行、outIsDir 填它是目录还是文件（菜单据此决定新建/粘贴落点）；
// outRoot 填「这一行是不是三个挂载点之一」（根上不给删除/重命名/复制/打开，只给新建·粘贴·复制路径）
// 返回 true = 命中了可操作的行（模组页据此弹 file_menu）
bool rightClickModFilePanel(WindowInstance& win, const Rect& area, const Vec2& m,
                            modpage::ModItem& item, int slot, std::string* outPath,
                            bool* outIsDir, bool* outRoot = nullptr);
// 行内重命名（树列表里那一行直接变输入框，提交即改名，不是弹框）
// burnIfEmpty=true：这一行是刚新建的空壳，输入框留空提示默认名；空名提交 = 取消新建并删掉它
void modFileBeginRename(WindowInstance& win, const std::string& path, bool burnIfEmpty = false);

// ---- 新建 / 复制 / 粘贴（右键菜单那三项的落地；全项目只这里碰盘）----
// 路径是不是三个挂载点之一（内核框架 engine / 编辑模组 userdata/mods / 下载模组 content/downloads）：
// 根上不允许删除/重命名/整目录复制/打开，菜单侧与执行侧都用它做判断。
bool modFileIsMountRoot(const std::string& rel);
// 列某个目录的直接子目录名（工作区下拉要拿「正在编辑的模组名」列表；走 plat 的唯一枚举口）
int  modFileListChildDirs(const std::string& rel, std::vector<std::string>& out);
// target 是右键的行，targetIsDir 说明它是目录还是文件（文件 → 落到父目录）
bool modFileMakeChild(const std::string& target, bool targetIsDir, bool folder, std::string& outPath);
void modFileSetClip(const std::string& path, bool isDir, bool cut = false);   // 记进程内剪贴板（复制）
bool modFileClipHasData();                                  // 粘贴项是否可点（无数据则菜单里灰）
bool modFilePaste(const std::string& target, bool targetIsDir, std::string& outNotice);
bool modFilePasteToSel(const std::string& sel, bool selIsDir, std::string& outNotice);   // 粘到锁定项所在目录
bool modFileIsDirPath(const std::string& rel);              // 路径是否目录（树扫描结果优先，查不到探盘）
// 展开并选中某路径（「打开 / 在 N 区域打开」落到目录上时 = 把它展开，不建内容标签）
void modFileReveal(modpage::ModItem& item, const std::string& path);
// 文件树对模组页的提示（重命名成功/失败等），模组页渲染时取一次
bool modFileTakeNotice(std::string& out);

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
// 模组清单编辑（复用 page_rename 窗）：field 0=名称 1=简介；目标 = 当前工作区的模组
void openModEdit(int field);
// 【模组】页：对「磁盘上任意一个模组目录」做同样的事（同一扇 page_rename 窗，目标换成目录名）
void openModEditDir(const std::string& dir, int field);
// 【模组】页的卡片菜单（走 page_menu）：设为当前模组 / 改名 / 简介 / 复制目录名 / 多选 / 删除
void openModCardMenu(const std::string& dir, const Vec2& at);
// 删除模组（走 page_delete 两键确认；执行时移到 userdata/mods/_trash，不真删）
void openModDelete(const std::vector<std::string>& dirs);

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

// ---- 文件操作上下文菜单（file_menu，右键弹出）----
// 菜单落点由打开方确定：模组页算好「靠右向左翻、靠下向上翻」后走 pendingOpenAt，
// 这里只记「对哪个文件、哪一列、它是目录还是文件」——不要再传坐标（在 render 里改位置无效）。
void fileMenuSetTarget(int slot, const std::string& path, bool isDir, bool isRoot = false);
void renderFileMenu(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickFileMenu(WindowInstance& win, const Vec2& m);
void hoverFileMenu(WindowInstance& win, const Vec2& m);
// 菜单项的选择交回模组页：
//   0=新建文件夹 1=新建文件 2=删除 3=重命名 4=复制 5=粘贴
//   6=打开 7/8/9=在 1/2/3 区域打开 10=复制相对路径 11=复制绝对路径
void modPageSubmitFileOp(int slot, const std::string& path, int op);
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
// 浮窗（file_menu / mod_new）必须跟这两个色走：用户把底色调白、UI 色调黑时，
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

// ---- 「新建」浮窗（handler_mod_new）：模组页每区横栏【+】打开 ----
// 2026-11-21：设置 / AI / 文件管理编辑 三个入口，**全部禁用态**（灰字 + 锁，不响应点击），
// 只为先把入口位立住；接入行为等用户指挥。关闭钮走系统 chrome。
void renderModNew(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickModNew(WindowInstance& win, const Vec2& m);
void hoverModNew(WindowInstance& win, const Vec2& m);

// ---- 新建模组（mod_create）：【模组】页工具条「新建」打开的可视化表单窗 ----
// 与上面的「新建」浮窗（mod_new）不是一回事：那枚往列里加条目，这枚建磁盘实体模组。
namespace modcreate {
void open();
void renderModCreate(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickModCreate(WindowInstance& win, const Vec2& m);
void hoverModCreate(WindowInstance& win, const Vec2& m);
void updateModCreate(WindowInstance& win, float dt);
}   // namespace modcreate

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
// ---- 模组·详细编辑页：**不是独立窗口**（用户口径「我要求一个悬浮窗」）----
// 它并进 mod_page 那一扇窗里，是模组页内部的一页（modpage::State::editOpen）：
//   模组页 render/click/hover/drag/wheel 在该页开着时整帧转给下面的函数。
// 绘制仍是 1:1 搬运 src/ui/GameHome.cpp 的 renderDevBaseEditPageImpl（1263 行）
// + update() 对应的 417 行输入块，只把坐标宿主/输入入口换成窗口系统。
void renderModEdit(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickModEdit(WindowInstance& win, const Vec2& m);
void hoverModEdit(WindowInstance& win, const Vec2& m);
void dragModEdit(WindowInstance& win, const Vec2& m);
void releaseModEdit(WindowInstance& win, const Vec2& m);
bool wheelModEdit(WindowInstance& win, const Vec2& m, float delta);
void updateModEdit(WindowInstance& win, float dt);
// 模组页收回编辑页时调用（编辑页自己按返回 / 条上切了编写·道具·页面 也走这条）：
// 清 mod_page 的 editOpen + 复位编辑页的页状态，不关任何窗口。
void modPageEditClosed(WindowInstance& win);
void modEditResetPage();
void modEditSetType(int type);   // 0=标准方块 1=道具 2=特色方块 3=生物（打开前指定）
// 打开前指定「这一页编的是哪个工作区」（0=内核 1=我的模组 2=下载模组）：
// 内核内容改动对所有世界生效，编辑页要显警示，模组区的改动只影响该模组。
void modEditSetWorkspace(int ws);
// 打开前指定「编哪一条」：kind 0=方块 1=道具，id 空 = 新建。
// 数据从 engine/blocks|items/<id>.lua 读，保存写回同一文件（见 app/ContentRegistry.h）。
void modEditSetCard(int kind, const std::string& id);

// ---- 模组页 ↔「新建」浮窗 的交接（两个 .cpp 之间只走这两条显式接口）----
// 模组页点【+】时记住「是哪一列」，浮窗选中后把条目加回那一列。
void modPageSetAddTarget(int region);
void modPageAddItem(int region, int itemId);
const char* modItemLabel(int itemId);   // 0=设置 1=AI 2=文件管理编辑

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

// ---- 开发面板（handler_dev_panel）：叠加在游戏页，非模态，可与其它悬浮窗同时交互 ----
// 头部自绘：折叠圆钮 | 模组 / 资源 / 基础 / 帮助 / 查看（关闭钮已删）
// 2026-11-20：图标白色 + 底 50% 灰 + 圆钮下方中文标签（见 .cpp 头注释）
void renderDevPanel(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickDevPanel(WindowInstance& win, const Vec2& m);
void  hoverDevPanel(WindowInstance& win, const Vec2& m);

// ---- 开发工具条几何单源（配置表 / 处理器 / 宿主建窗共用同一套派生公式）----
// h = 窗口高（屏幕像素，= WindowConfig::defaultH × scale）。改按钮大小只改配置表
// 的 defaultH，这里全部按比例派生，禁止在业务侧另写宽度公式。
namespace dev_bar {
float barWidth(float h);        // 展开态整条宽
float collapsedWidth(float h);  // 折叠态：只剩第一枚
float padX(float h);            // 左内边距（首枚圆钮左缘 = win.x + padX）
// 把「完整一套」工具条画到任意区域（模组页【道具】复用同一份绘制/图标/标签）
}

// ---- 查看面板（handler_view_panel）：工具条「查看」打开，层级视图 ----
// 40% 透明黑悬浮窗；左栏「层级 / 沙盘」两页：
//   层级 = 查看当前 → 开发悬浮窗 → 官方 UI 悬浮窗 → 游戏页面（类型/层/id/参数），
//          内容走 RegionSystem 滚动；
//   沙盘 = 调 UI 引擎 SandboxSystem，把层级关系铺成可缩放/可平移的节点画布。
// 关闭：右上角系统关闭钮 / 再点「查看」/ Esc。实现见 WinHandlers_ViewPanel.cpp
void renderViewPanel(RenderDevice* dev, WindowInstance& win, float alpha);
bool clickViewPanel(WindowInstance& win, const Vec2& m);
void hoverViewPanel(WindowInstance& win, const Vec2& m);
void dragViewPanel(WindowInstance& win, const Vec2& m);
void releaseViewPanel(WindowInstance& win, const Vec2& m);
bool wheelViewPanel(WindowInstance& win, const Vec2& m, float delta);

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

// ---- 图片编辑器（handler_image_editor） ----
void renderImageEditor(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickImageEditor(WindowInstance& win, const Vec2& m);
void  hoverImageEditor(WindowInstance& win, const Vec2& m);
void  dragImageEditor(WindowInstance& win, const Vec2& m);
void  releaseImageEditor(WindowInstance& win, const Vec2& m);

// ---- 数字键盘（handler_keypad_numeric；0-9 . - + 退格/清空） ----
void renderKeypadNumeric(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickKeypadNumeric(WindowInstance& win, const Vec2& m);
void  hoverKeypadNumeric(WindowInstance& win, const Vec2& m);

// ---- 身份证输入器（handler_keypad_idcard；0-9 X + 退格，上限 18 位） ----
void renderKeypadIdcard(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickKeypadIdcard(WindowInstance& win, const Vec2& m);
void  hoverKeypadIdcard(WindowInstance& win, const Vec2& m);

// 键盘窗目标输入框绑定（页面输入框 / 窗口输入区点击时注入）：
// idMode = false 数字键盘 / true 身份证输入器；ownerKind/ownerId = 焦点
// 持有者（TEXT_OWNER_PAGE+页索引 或 TEXT_OWNER_WINDOW+窗实例 id）。
// 绑定后键盘显示区读该框缓冲、按键直接写回同一缓冲，并在按键后重建焦点，
// 保证物理键盘可继续输入；未绑定时键盘窗退回自有缓冲（独立打开行为不变）。
void bindKeypadTarget(bool idMode, EditText* t, int ownerKind, int ownerId);

// ---- 主题工作室（handler_theme_studio） ----
void renderThemeStudio(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickThemeStudio(WindowInstance& win, const Vec2& m);
void  hoverThemeStudio(WindowInstance& win, const Vec2& m);
void  dragThemeStudio(WindowInstance& win, const Vec2& m);
void  releaseThemeStudio(WindowInstance& win, const Vec2& m);
bool  wheelThemeStudio(WindowInstance& win, const Vec2& m, float delta);


// ---- 侧边设置（handler_side_settings） ----
void renderSideSettings(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickSideSettings(WindowInstance& win, const Vec2& m);
void  hoverSideSettings(WindowInstance& win, const Vec2& m);

// ---- 分割器测试（handler_splitter，SplitterSystem 系统派发样板） ----
void renderSplitterDemo(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickSplitterDemo(WindowInstance& win, const Vec2& m);
void  hoverSplitterDemo(WindowInstance& win, const Vec2& m);
void  dragSplitterDemo(WindowInstance& win, const Vec2& m);
void  releaseSplitterDemo(WindowInstance& win, const Vec2& m);

// 背包（handler_inv）/ 物品操作（handler_inv_item）/ 大地图（handler_big_map）
// 随体素世界与游戏业务一并剥离（Plume-UI 移植）。

// ---- 沙盘测试（handler_sandbox，SandboxSystem 系统派发样板） ----
void renderSandboxDemo(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickSandboxDemo(WindowInstance& win, const Vec2& m);
void  hoverSandboxDemo(WindowInstance& win, const Vec2& m);
void  dragSandboxDemo(WindowInstance& win, const Vec2& m);
void  releaseSandboxDemo(WindowInstance& win, const Vec2& m);
bool  wheelSandboxDemo(WindowInstance& win, const Vec2& m, float delta);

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

// ---- 悬浮球测试（handler_ball_demo，LayerStack 悬浮球系统派发样板） ----
void renderBallDemo(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickBallDemo(WindowInstance& win, const Vec2& m);
void  hoverBallDemo(WindowInstance& win, const Vec2& m);

// HUD 布局编辑器（handler_hud_layout）随体素世界的 hud:hotbar 一并剥离（Plume-UI 移植）。

// ---- 3D 倾斜页面（handler_tilt_page；2D 模拟 3D，参考引擎 Plume-UI 移植）----// 逻辑更新走 updateTiltPage（宿主 dt，LayerStack::updateAll 统一调用）。
namespace tiltpage {
void renderTiltPage(RenderDevice* dev, WindowInstance& win, float alpha);
void  updateTiltPage(WindowInstance& win, float dt);   // 宿主 dt：方向键+弹簧推进
bool  clickTiltPage(WindowInstance& win, const Vec2& m);
void  hoverTiltPage(WindowInstance& win, const Vec2& m);
void  dragTiltPage(WindowInstance& win, const Vec2& m);
void  releaseTiltPage(WindowInstance& win, const Vec2& m);
} // namespace tiltpage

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

// ---- 文字卡片（handler_text_card，一个处理器覆盖全部同构卡片窗）----
// 内容（版权/支持/公告/下载/开源协议/言论规范）在 kTextCards 表里，
// 按窗口配置 id 查；新增卡片 = 表里加一行 + WindowConfig 加一条，不改代码。
void renderTextCard(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickTextCard(WindowInstance& win, const Vec2& m);
void  hoverTextCard(WindowInstance& win, const Vec2& m);

// ---- UI 引擎设置（handler_ui_engine，底页「更多」的引擎设置按钮打开）----
void renderUiEngineSettings(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickUiEngineSettings(WindowInstance& win, const Vec2& m);
void  hoverUiEngineSettings(WindowInstance& win, const Vec2& m);
void  dragUiEngineSettings(WindowInstance& win, const Vec2& m);
void  releaseUiEngineSettings(WindowInstance& win, const Vec2& m);
bool  wheelUiEngineSettings(WindowInstance& win, const Vec2& m, float delta);

// ---- 运行时页面窗（handler_ui_page）：ui.page(id) 打开，按页面表 .lua 渲染 ----
// 与编辑器共用 wiDrawLayerContent（画什么）和 wiResolveAllLayers（怎么摆），不另写一套。
void  openPageWindow(const std::string& pageId);          // 排队打开 ui_page
void  renderUIPage(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickUIPage(WindowInstance& win, const Vec2& m);
void  hoverUIPage(WindowInstance& win, const Vec2& m);
// 元素 onClick 事件名 → 脚本层回调（宿主绑定；UI 层不直接依赖 Lua）
void  setPageEventSink(std::function<void(const char*)> sink);

// ---- Lua 注册窗口（handler_lua_window）：ui.window.register 注册，页面表驱动渲染 ----
void  renderLuaWindow(RenderDevice* dev, WindowInstance& win, float alpha);
bool  clickLuaWindow(WindowInstance& win, const Vec2& m);
void  hoverLuaWindow(WindowInstance& win, const Vec2& m);
void  setLuaWindowEventSink(std::function<void(const char*, int)> sink);

// ---- 设置持久化（assets/config/ui_settings.txt）----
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