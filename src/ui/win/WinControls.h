// AI生成
#pragma once
// ============================================================
// 窗口内容共享控件原语（按钮/滑条/复选框）
// 供各窗口处理器复用的内容区控件绘制，全部主题色驱动。
// 控件只负责"画"，不负责交互路由（路由由 WindowManager 统一派发，
// 处理器用布局函数单源计算命中矩形）。
// ============================================================
#include "WinCommon.h"
#include <string>
#include <vector>

namespace ui {

namespace wctl {

// 悬浮窗文字统一放大系数（用户观感偏小，整体 +20%）。单源放头文件：
// 共享控件（步进器）要按「窗口基准 / 页面基准」二选一传参，不能各写一份字面量。
constexpr float kWinFontScale = 1.2f;

// ====== 任意逻辑像素字号文本（矩形内垂直居中；align 0=左 1=中 2=右） ======
// 参考 GDI+ Font(px*g_scale) 的等价实现：单一大字号图集 + 顶点缩放渲染
void drawTextScaled(RenderDevice* dev, Font* f, const char* utf8, const Rect& r,
                    const Color& c, float px, int align = 0);

// ====== 本地 png 图标（窗口按钮 / 悬浮球）=======
// 统一放 assets/images/ui/ui_window/<key>.png（key = ball/close/min/max/pin/lock/collapse_down/collapse_up）。
// 返回相对 exe 的资源路径；key 不认识 = ""。要换图案只换本地 png，不动代码。
const char* glyphPngPath(const char* key);
// 按 png 画图标：按 alpha 实测墨迹占比反折算，保证「图形可见边长」占 box 的 target；
// 图不存在返回 false（调用方退回原来的矢量画法）。
bool drawGlyphPng(RenderDevice* dev, const char* key, const Rect& box, float alpha,
                  const Color& tint, float target = 1.0f);
// 同上，但直接给 png 路径（专属参数里用户自定义的图案用这个）
bool drawIconPngFile(RenderDevice* dev, const char* relPath, const Rect& box, float alpha,
                     const Color& tint, float target = 1.0f);
// 「矢量图形当图标」的唯一画法：值形如 `shape:square|circle|triangle|polygon|diamond|star|arrow`。
// 不是这个前缀返回 false（调用方接着按 png 路径 / 内置键试）。形状与画板/矢量面板同一套原语。
bool drawShapeIcon(RenderDevice* dev, const char* value, const Rect& box, float alpha,
                   const Color& tint);

// ====== 颜色值文本的显示写法（全项目一份） ======
// 0 = `#RRGGBBAA`（8 位，末两位 = 透明度）、1 = `(R,G,B,A)`（0..255，最后一位 = 透明度）。
// 属性面板颜色行点一下切换；沙盘上「调色板/色块」的文字也按这个写法显示同一份色值。
extern int g_ctlColorFmt;

// 颜色值文本是否带透明度：1 = 显示（`#RRGGBBAA` / `(R,G,B,A)`）、0 = 只显示 RGB（`#RRGGBB` / `(R,G,B)`）。
// 默认 1；属性面板「透明度」行切换，沙盘色块文字同步。
extern int g_ctlShowAlpha;

// ====== 控件文字字号单源（屏幕像素控件高 → 逻辑像素字号） ======
// 规则：控件/行高的屏幕像素 ÷ scale 还原设计高，再 × 0.46（留上下内边），
// 下限 11 保证可读。下拉按钮、下拉列表项、样式化下拉预览统一走此函数。
// 返回逻辑像素；drawTextScaled 内部会再乘 scale，调用方禁止再乘。
float textPxForCtrl(float ctrlScreenH);

// ====== 画板控件字号（块高屏幕像素 → 逻辑像素字号） ======
// 与 textPxForCtrl 共用同一个比例核（0.46 已含 em/放大系数，别另起一套），
// 唯一差别：**没有 11px 可读地板** —— 那是浮窗行的规则，套在画板上会让缩小的块「字不缩」。
// 入参 ratioOfCtrlH = 「控件行高 / 块高」（开关模板取 0.62），返回逻辑像素，调用方禁止再乘 scale。
float textPxForBlock(float blockScreenH, float ratioOfCtrlH);


// ====== 侧栏项（三态；窗口处理器唯一实现，参考引擎 Plume-UI 同步） ======
// state：0=普通 1=悬停 2=选中；styleId：0=胶囊（圆角=高/2、hover 用 menuSelBg）
// 1=方角（6px、hover 用 tabBg）；px：>0 按逻辑像素字号渲染；0=用居中默认尺寸。
void drawSideItem(RenderDevice* dev, const Rect& r, const char* utf8,
                  int state, Font* f, float alpha = 1.0f, int styleId = 0,
                  float px = 0.0f);

// ====== 窗口内容页签（调试窗四页签等；state 0普通/1hover/2选中） ======
// 参考引擎 Plume-UI 同步：圆角跟随全局 radiusScale，alpha 参与淡入淡出。
void drawWindowTabItem(RenderDevice* dev, const Rect& r, const char* utf8,
                       int state, float alpha);

// ====== 表单标签（11px text@180 左对齐；标签行高 18×scale） ======
// 同一段三行画法原先在处理器内部各写一遍 → 提为系统原语。
void drawFormLabel(RenderDevice* dev, const Rect& r, const char* utf8, float alpha);

// ====== 主题色按钮（垂直渐变底 + hover 变体 + 边框 + 居中文字） ======
// 对齐参考 FillGradientRoundedRect(btnBg1→btnBg2 / hover btnHover1→btnHover2)。
// px > 0 按逻辑像素字号渲染（参考 12/13px）；px = 0 用字体默认尺寸（兼容旧调用）。
// zoom：沙盘等局部缩放场景传视口倍率（默认 1）；圆角/边框与矩形同比例缩放。
// id：按钮绘制模板「游戏ID」（见 StyleTpl.h）。0=系统跟随（跟随全局 g_uiCtx.btnStyle）；
//     1=系统默认 2=方形 3=圆润。不传即 0（跟随全局）。
// 末尾两参（可选）：tint = 乘色（白 = 原样，画板元件的「颜色」就走这条）；
// disabled = 演示禁用态（底与字一起去饱和 + 压暗，不引入新色值）。
// textCol（再末尾，可选）：专属文字色（画板元件「文字颜色」用；传 nullptr = 主题 btnText）
// hoverFill / hoverText（再末尾两个，可选）：专属「停留颜色 / 停留文字颜色」，
// 传了且 hover=true 时就用它们，否则仍走主题 hover 渐变
// 四态（都是可选，缺省 = 跟随系统）：on = 开启态；selFill/selTextCol = 开启态底色/字色；
// hoverSelFill/hoverSelTextCol = 「鼠标压在已开启按钮上」时的底色/字色
void drawBtn(RenderDevice* dev, const Rect& r, const char* utf8,
             bool hover, float alpha, float px = 0.0f, float zoom = 1.0f,
             int id = 0, const Color* tint = nullptr, bool disabled = false,
             const Color* textCol = nullptr,
             const Color* hoverFill = nullptr, const Color* hoverText = nullptr,
             bool on = false,
             const Color* selFill = nullptr, const Color* selTextCol = nullptr,
             const Color* hoverSelFill = nullptr, const Color* hoverSelTextCol = nullptr,
             int roundMode = 0, float roundVal = 0.0f);

// ====== 次按钮（参考 DrawButton btnIdx!=0：inputBg@220 底 + 细边框） ======
// 边框 hover accent@180 / 普通 inputBorder@120；文字 hover accent / 普通 text；
// 对齐参考警告窗"取消"/设置窗"取消"的画法（L1057-1061）。
// id：同 drawBtn（0=跟随全局 g_uiCtx.btnStyle；1=系统默认 2=方形 3=圆润）
void drawBtnSecondary(RenderDevice* dev, const Rect& r, const char* utf8,
                      bool hover, float alpha, float px = 0.0f, int id = 0);

// ====== 强调按钮（页面唯一主行动：登入 / 开始游戏 等 CTA） ======
// 与 drawBtn 的唯一差别是取色：底 = accent→accent2 垂直渐变（hover 向 btnText
// 提亮），边框 accent，文字 btnText；圆角/线宽仍遵循 btnStyle + radiusScale +
// borderWidth 系统单源，禁止在页面里自画「强调底」。
// 层级约定：一个页面最多一个强调按钮，其余用 drawBtn / drawBtnSecondary。
void drawBtnAccent(RenderDevice* dev, const Rect& r, const char* utf8,
                   bool hover, float alpha, float px = 0.0f);

// ====== 线性进度条原语（胶囊轨道 + 渐变/纯色填充；悬浮窗/页面通用） ======
// t 0~1（越界钳制）；填充色随 g_uiCtx.circGrad 开关联动：
//   开 = accent→accent2 水平渐变（与环形进度同开关），关 = 纯 accent
void drawProgress(RenderDevice* dev, const Rect& r, float t, float alpha = 1.0f,
                  int roundMode = 0, float roundVal = 0.0f);

// ====== 填充型控件（滑条/进度）的「起点端圆角」单源 ======
// 填充从轨道左端生长：左端必须继承轨道胶囊圆角，右端随进度保持直角
// （t=1 时才两端都圆）。禁止页面自画四角同圆的填充——那会把轨道左圆角
// 盖成方角（用户反馈"左端圆角画反了"）。
// fillR = 填充矩形；trackW = 轨道总宽（判定是否满进度）；rad = 左端圆角。
void drawFillGradientH(RenderDevice* dev, const Rect& fillR, float trackW,
                       const Color& left, const Color& right, float rad);
void drawFillSolidH(RenderDevice* dev, const Rect& fillR, float trackW,
                    const Color& c, float rad);

// ====== 条形进度「特别绘制」族（内部 1..3 = 游戏ID 2..4；对照 g_uiCtx.progressStyle）======
// style = 内部风格值：1=分段 2=霓虹 3=斜纹。
// 由 wctl::drawProgress 在 g_uiCtx.progressStyle>0 时统一分发；主题色单源、零裸色。
// 本函数只画「轨道 + 填充」，左上标签 / 右上百分比仍由 pctl::drawProgressBar 在外层绘制。
void drawProgressStyled(RenderDevice* dev, const Rect& r, float t, float alpha, int style);

// ====== 文本输入框原语（表单/搜索框通用；悬浮窗/页面复用） ======
// 底 inputBg@240 + 圆角 inputRadius；边框焦点态 accent@200 / 普通 inputBorder@120；
// value 空且 placeholder 非空 → 灰色占位提示；focused && caretOn → 绘制光标竖线
// caretByte：光标的 UTF-8 字节偏移（-1 = 文末；中间编辑定位用；
//   与 TextInputSystem::placeCaret/moveCaret 配合，单源换算见下方三函数）
// px 逻辑字号（默认 12，与旧表单一致）

// ---- 输入框文本几何/光标换算（单源；drawInput 与 TextInputSystem 共用） ----
// 文字区矩形（左内边 10*scale 单源；改内边距只动此处）
// withIcon：框内左侧要留一枚图标位（几何同样单源，drawInput 画图标与 placeCaret 定位共用，
//   所以 EditText 上有同名字段 inputIcon —— 两处必须同值，否则光标会偏一个图标宽）
Rect inputTextRect(const Rect& r, bool withIcon = false);
// 光标字节偏移 → 光标竖线相对文字区 x（前缀测量，UTF-8 感知）
float caretXFromByte(Font* f, const char* value, int caretByte, float px = 12.0f);
// 文字区相对 x → 最近字符边界字节偏移（鼠标点击定位；UTF-8 感知）
int byteFromCaretX(Font* f, const char* value, float localX, float px = 12.0f);

void drawInput(RenderDevice* dev, const Rect& r, const char* value,
               const char* placeholder, bool focused, bool caretOn,
               float alpha, float px = 12.0f, int caretByte = -1,
               const Color* textCol = nullptr,
               int roundMode = 0, float roundVal = 0.0f,
               const char* iconPng = nullptr);

// ====== 多行文本区（文件页正文/脚本预览；不自动换行，超出由窗口裁剪）======
// 与 drawInput 的区别：无底板无边框（页面自己铺区域），整块区域 = 文本画布，
// 行高 = px × kTextAreaLineH × scale；scrollY 由调用方（RegionSystem）给。
constexpr float kTextAreaLineH = 1.62f;
int  textAreaLineCount(const std::string& buf);
int  textAreaLineStart(const std::string& buf, int line);
void textAreaCaretLine(const std::string& buf, int caretByte, int& line, int& colByte);
// 单行文本（第 line 行内容，不含换行）—— 绘制与点击定位共用同一份
std::string textAreaLineText(const std::string& buf, int line);

// 语法高亮片段：全文件字节区间 [begin,end) + 该段颜色。
// 由调用方（文件页按语言算 token）生成，绘制层只按区间换色，不认识任何语言。
struct TextSpan { int begin; int end; Color color; };

// selA/selB：选区字节区间（[a,b)，-1 = 无选区；调用方传 min/max 归一化后的值）
// spans：可选的语法高亮片段（按 begin 升序；nullptr = 全文单色）
void drawTextArea(RenderDevice* dev, const Rect& area, const std::string& buf,
                  float scrollY, float px, float alpha, const Color& c,
                  bool focused, bool caretOn, int caretByte,
                  int selA = -1, int selB = -1,
                  const std::vector<TextSpan>* spans = nullptr);


// ====== 复选框（全引擎唯一绘制，默认对照参考 DrawCheckBox 1:1） ======
// 选中 = checkCheckedBg + 边框(hover 高亮 accent) + 折线勾；
// 未选 = checkBg@200 + checkBorder@140(hover 高亮 accent)。
// 勾显隐由 g_uiCtx.checkboxShowTick 全局单源控制；勾形由 id（「复选框」游戏ID）单源控制：
//   id=0 跟随全局 g_uiCtx.checkStyle；1=系统默认（原折线勾）；2=参考帧勾（精确三段折线）。
// 所有复选框（主界面/悬浮窗/游戏面板/主题工作室/dock）必须统一调用此函数。
void drawCheck(RenderDevice* dev, const Rect& r, bool checked,
               bool hover, float alpha, int id = 0,
               const Color* offCol = nullptr,      // 未选中底色（nullptr = 主题 checkBg）
               const Color* onCol = nullptr,       // 选中底色（nullptr = 主题 checkCheckedBg）
               const Color* tickCol = nullptr,     // 勾色（nullptr = 主题 btnText）
               const Color* hoverCol = nullptr,    // 未选中 + 停留
               const Color* hoverOnCol = nullptr); // 选中 + 停留

// ====== 下拉按钮：全引擎唯一画法（系统默认 + 两档特别绘制，同一函数同一皮肤表）======
// 原先 DropdownSystem::draw 内联画「系统默认」，WinControls 另画 1..2 档，两处各一套观感；
// 现在收编成一个函数，调用方只传内部风格值（0 系统默认 / 1 圆角胶囊 / 2 空心描边）。
// 颜色一律取主题输入框色，任何档位都不掺强调色（否则全局下拉会被染色）。
//   textCol  = 专属文字色（画板元素参数；窗口传 nullptr）
//   textScale= 字号倍率
//   zoom     = 0 表示屏幕像素调用方（几何乘子 = g_uiCtx.scale）；
//              >0 表示画板块内（坐标是设计单位），几何乘子统一取「控件高 / 32」，
//              线宽再兜一层「不低于 1 屏幕像素」防止缩成亚像素灰线。
void drawDropdownButton(RenderDevice* dev, const Rect& r, const char* text,
                        bool hover, bool open, float alpha, Font* font, int style,
                        const Color* textCol = nullptr, float textScale = 1.0f,
                        float zoom = 0.0f, int roundMode = 0, float roundVal = 0.0f);

// ====== 开关（对照参考悬浮窗 dock 简化版 L1446-1452：胶囊+右滑块，恒开态） ======
// 底形状随 g_uiCtx.switchStyle（0=系统圆润 1=方形 2=半圆润）；
// 扩展图案随 g_uiCtx.switchExtra（在圆形滑块上叠加装饰）。
void drawToggleOn(RenderDevice* dev, const Rect& r, float alpha);

// ====== 开关 on/off 双态（三风格单源：页面与悬浮窗共用） ======
// 风格由 g_uiCtx.switchStyle 单源驱动：0=系统圆润 1=方形 2=半圆润，
// >2 自动委托 drawToggleStyled（「特别绘制」族）。
// 扩展图案随 g_uiCtx.switchExtra（ex=6 整体替换为宝石变色）。
// 页面侧 pctl::drawToggle 只是本函数的薄封装，禁止再写第二套。
// onCol = 自定义「开」态主色（nullptr = 跟随主题 toggleOnBg/Border）；
// 只作用于风格 0/1/2 的底色与描边，特别绘制族与扩展图案仍用主题原色。
// style = 局部风格（-1 = 跟随 g_uiCtx.switchStyle；0 胶囊 / 1 方形 / 2 半圆润 / 3 机械 / 4 渐变），
// extra = 局部图案（-1 = 跟随 g_uiCtx.switchExtra；0/1 = 无图案，2..13 = 滑块图案），
// 给「画板上的开关」用：元素可以自己选模板与图案，页面上不传就保持系统跟随。
void drawToggle(RenderDevice* dev, const Rect& r, bool on, float alpha,
                const Color* onCol = nullptr, bool disabled = false,
                int style = -1, int extra = -1,
                const Color* offCol = nullptr,      // 关闭底色/描边（nullptr = 主题）
                const Color* hoverCol = nullptr,    // 关闭 + 停留
                const Color* hoverOnCol = nullptr,  // 开启 + 停留
                const Color* knobCol = nullptr,     // 滑块色
                bool hover = false);

// ====== 关闭按钮（窗口/面板统一单源） ======
// 常态 tabText@120 圆角4 底；hover 红 0xFF6B6B 底 + 白色矢量 X（SDF 线，抗锯齿）。
// 窗口标题栏（WindowButtons）与页面账号面板共用，禁止再画文字「×」。
void drawCloseBtn(RenderDevice* dev, const Rect& r, bool hover, float alpha);

// ====== 开关「特别绘制」族（内部 3..4 = 游戏ID 4..5；对照 g_uiCtx.switchStyle）=====
// style = 内部风格值：3=机械 4=渐变。
// on/off 双态；全部主题色单源、零裸色。由 drawToggleOn / pctl::drawToggle 统一分发。
// 末尾若 switchExtra>0 且 ≠6，叠加扩展图案于滑块中心（与既有风格行为一致）；
// extra = -1 时读 g_uiCtx.switchExtra（画板元素自己选图案则传值）。
void drawToggleStyled(RenderDevice* dev, const Rect& r, bool on, float alpha,
                      int style, int extra = -1);

// ====== 悬浮球「特别绘制」族（内部 2..3 = 游戏ID 3..4；对照 g_uiCtx.ballStyle）=====
// style = 内部风格值：2=玻璃 3=渐变。
// 由 LayerStack::renderBall 在 g_uiCtx.ballStyle>1 时统一分发；主题色单源、零裸色。
// 各 case 自绘阴影与高光；白色标签由 renderBall 在“两个最上层”统一叠加。
void drawBallStyled(RenderDevice* dev, float cx, float cy, float r, float alpha, int style);

// ====== 开关扩展图案（对照 py 脚本自绘开关，颜色全部主题色派生） ======
// switchExtra: 0=无 1=中心微光(轮回) 2=花朵(春天) 3=雪花(冬天) 4=齿轮(时间)
//              5=星月(塔罗牌) 6=宝石变色(王国) 7=蝙蝠标记(吸血鬼) 8=星辉(星空)
//              9=太阳(潮汐) 10=拨杆(工业化) 11=猫爪(猫2) 12=镜面(液体金属)
// 在滑块中心 (c, 半径 r) 绘制图案；extra==6 时额外覆盖底色（on accent/off bg2）。
// extra: -1 = 跟随 g_uiCtx.switchExtra（默认），≥0 = 调用方指定（画板元素自己的图案）。
void drawSwitchExtra(RenderDevice* dev, const Rect& toggle, const Vec2& c,
                     float r, bool on, float alpha, int extra = -1);

// ====== 滑条（槽+填充+手柄；绘制风格随 g_uiCtx.sliderStyle） ======
// sliderStyle: 0=默认 1=霓虹细轨(暗黑) 2=竖柄霓虹(暗黑垂直) 3=春意描边(春天) 4=像素霓虹(电玩)
// 所有风格填充统一 accent → accent2 左右渐变（与默认公式一致）
// zoom：沙盘等局部缩放场景传视口倍率（默认 1 = 全局一致标准外观）；
// 槽高/手柄/圆角/边框整体 ×zoom 与 groove 矩形同比例，缩放后外观不失调。
void drawSlider(RenderDevice* dev, const Rect& groove, float t,
                bool hover, float alpha, float zoom = 1.0f, int style = -1,
                float trackH = 0.0f, float knobScale = 1.0f,
                const Color* trackCol = nullptr,    // 轨道色（nullptr = 主题 sliderGroove）
                const Color* fillCol = nullptr,     // 填充色（nullptr = 主题 accent→accent2 渐变）
                const Color* knobCol = nullptr,     // 手柄色（nullptr = 主题 sliderHandle）
                const Color* hoverFillCol = nullptr,// 停留填充色
                const Color* hoverKnobCol = nullptr, // 停留手柄色
                const char* knobText = nullptr,      // 值画在滑块内（手宽按字宽加宽；nullptr = 只画手）
                float knobTextPx = 0.0f,
                const Color* knobTextCol = nullptr,
                int roundMode = 0, float roundVal = 0.0f,  // 圆润（仅默认档槽胶囊生效）
                const Rect* clampBox = nullptr);           // 值胶囊的夹取边界（元素框；缺省 = 槽）

// ====== 滑动条「值画在滑块内」的胶囊尺寸（与 drawSlider 内部同一公式） ======
// 调用方按宽度把槽左右各内缩 半宽，就能保证胶囊圆心正好落在填充头而不被两端夹偏。
float sliderKnobTextW(Font* f, const char* text, float px, float barH, float maxW,
                      float padK = 0.55f, float widenK = 1.0f);
float sliderKnobTextH(float px, float barH);        // 胶囊高 = 字号×1.55，夹在 条高×[1.1, 2.2]
float sliderKnobTextFont(Font* f, const char* text, float px, float barH,
                         float availW);             // 字体单独缩放：按内高+可用宽适配，不硬锁字号

// ====== 值胶囊的「模板特色」（每种滑块模板自己的形状，不是一律胶囊） ======
struct SliderChipSkin {
    float roundK;     // 圆角 = 胶囊高 × roundK（0.5 = 胶囊 / 0.12~0.15 = 方块）
    float padK;       // 左右留白 = 字号 × padK × 2
    float widenK;     // 宽度加宽乘子（1 = 不加宽；不适配的模板退回 1）
    bool  border;     // 是否带描边（描边色 = 主题强调色）
    bool  whiteFill;  // 填充白底（春意 / 值-圆柄那类「白芯描边」）
};
SliderChipSkin sliderChipSkinOf(int style);         // style 传**已解析**的内部值（0..7）

// ====== 滑条取值：屏幕 x 坐标 → [0,1]（clamp） ======
float sliderValueAt(const Rect& groove, float x);

// ====== 值文字滑条（对照参考帧滑块主绘制移植：整框 + 高亮抓块 + 居中值文字） ======
// 与 drawSlider 的"槽+手柄"不同：整条就是一个圆角框（输入框质感），
// 抓块占满框高、按 t 在框内滑动（宽 = min(框高×2, 框宽)），
// 值文字绘制在整框中心（不随抓块移动）。valueText 为空则只画滑块。
// zoom：同 drawSlider（沙盘等局部缩放场景整体等比）。
void drawSliderValue(RenderDevice* dev, const Rect& groove, float t,
                     const char* valueText, bool hover, float alpha,
                     float zoom = 1.0f);

// ====== 「中间带值」滑条族（内部 6..7 = 游戏ID 7..8；值文字仍未接） ======
// variant = 内部风格值 - 6（0..1）：
//   0 值-圆柄 1 值-分段
// 共同点：valueText 绘制在整框中心；差异仅在槽/填充/手柄几何与配色。
// 由 wctl::drawSlider（sliderStyle>=6）统一分发；全部主题色单源、零裸色。
// trackH > 0：槽高由调用方给定（画板元素 = 块高 × 0.14），各档手柄按槽高比例派生 ——
//   大圆就是大、圆柄就是中，不会被固定像素上限压成同一个大小；0 = 历史像素上限（页面不变）。
void drawSliderValueBar(RenderDevice* dev, const Rect& groove, float t,
                        const char* valueText, bool hover, float alpha,
                        float zoom, int variant, float trackH = 0.0f,
                        float knobScale = 1.0f,
                        // 值胶囊（与 drawSlider 的「值画在滑块内」同一套尺寸函数）
                        const char* knobText = nullptr, float knobTextPx = 0.0f,
                        const Color* knobTextCol = nullptr,
                        const Rect* clampBox = nullptr);

// ====== 系统文本自适应（字体行高超出可用高 → 自动等比缩小；系统暴力兜底） ======
// 全局开关 g_uiCtx.textAutoFit（关=按原样绘制）；超界时若 g_uiCtx.textAutoFitLog
// 则终端告警一次（报告"哪里字体超了"）。返回"适配后的绘制缩放"：
// 未超界 = baseDrawScale 原样；超界 = 按比例缩小后的缩放（调用方用它同时缩放
// measure/行高，保持居中一致）。
// availH<=0 不约束高度；availW<=0 不约束宽度（旧调用零改动，默认不限宽）。
// 宽 + 高同时约束时取更紧的那个比例——这是「字体偏大压到相邻控件」的系统解，
// 业务只需把布局给的整块矩形交进来，禁止自己量宽/自己改字号。绝对单源。
float uiTextFit(Font* f, const char* utf8, float baseDrawScale,
                float availH, float availW = 0.0f);

// ====== 左对齐/居中文字（垂直居中，窗口内容区排版基础件） ======
// drawTextLeftFit：按矩形宽 + 高双向自适应（唯一实现）。
// drawTextLeftAt：旧签名只给行高，宽度不限 → 转发到 drawTextLeftFit，
// 保证全项目不存在第二套文本绘制缩放口径。
void drawTextLeftFit(RenderDevice* dev, Font* f, const char* utf8,
                     const Rect& r, const Color& c);
void drawTextLeftAt(RenderDevice* dev, Font* f, const char* utf8,
                    const Vec2& pos, float h, const Color& c);
void drawTextCenterAt(RenderDevice* dev, Font* f, const char* utf8,
                      const Rect& r, const Color& c);

// ====== 计数器 / 步进器（− 数值 ＋ 三键一体；唯一实现在本文件） ======
// minus/val/plus 三段矩形由布局方给（布局单源），本函数只画。
// textBase：文字缩放基准——悬浮窗传 kWinFontScale（默认），主界面页面
//   传 1.0f（pctl 转发用），保证两侧各自的历史观感不变、画法只有一份。
// valFocused/valCaretOn/valCaretByte：数值区走 TextInputSystem 时的焦点态；
//   默认全 false/-1 → 仅静态数值（无光标）。
// valHover：数值区悬停（可点击 → 提示"点中间可输入"）。
void drawStepper(RenderDevice* dev, const Rect& minus, const Rect& val,
                 const Rect& plus, const char* valText,
                 bool hoverMinus, bool hoverPlus, Font* f, Font* bigF,
                 bool valFocused = false, bool valCaretOn = false,
                 int valCaretByte = -1, bool valHover = false,
                 float textBase = kWinFontScale,
                 const Color* valCol = nullptr,
                 int roundMode = 0, float roundVal = 0.0f);

// ====== 选项切换器（左 < 按钮 | 当前选项文字 | 右 > 按钮；唯一实现在本文件） ======
// 与计数器同款三段一体框/圆角/主题/触摸抓取（grab::claimRect 已登记）。
// 多格选项：业务存当前下标，左右按钮按下时调用 optionCycleIndex 回绕切换
// （点一下切一格；文字区只显示，不接受输入）。左/右按钮 hover 高亮 accent。
void drawOptionSwitch(RenderDevice* dev, const Rect& left, const Rect& val,
                      const Rect& right, const char* optionText,
                      bool hoverLeft, bool hoverRight, Font* f, Font* bigF,
                      float textBase = kWinFontScale,
                      const Color* valCol = nullptr,
                      int roundMode = 0, float roundVal = 0.0f);
// 选项下标回绕：cur ∈ [0,count) 加 delta（左 -1 / 右 +1），首尾循环；count<=0 返回 0
int optionCycleIndex(int cur, int count, int delta);

// ============================================================
// 步进器「拖动改值」（系统派发，默认关 → 调用方按下时 begin 即申请开启）
//
// 语义：按住 − / ＋ 左右拖动 → 每 kStepperDragPx 屏幕像素追加一个步长，
//   不足半步不跳（防手抖）；步长与上下限仍由调用方按自己的参数表收敛——
//   这套换算以前是各面板各写一份（硬写 12 逻辑像素），现在只留这一处。
// 用法（调用方不许自己算位移）：
//   click  ：stepperDragBegin(d, m.x);
//   drag   ：int n = stepperDragSteps(d, m.x);  // n 可正可负，落地值 = 原值 + n * 步长
//   release：stepperDragEnd(d);
// ============================================================
constexpr float kStepperDragPx = 12.0f;   // 逻辑像素 / 一步（内部再乘 g_uiCtx.scale）

struct StepperDrag {
    bool  active = false;
    float baseX = 0.0f;      // 按下时的鼠标 x（屏幕像素）
    int   lastStep = 0;      // 已经发出去的步数（增量 = 新步数 - 这个）
};

void stepperDragBegin(StepperDrag& d, float mouseX);
int  stepperDragSteps(StepperDrag& d, float mouseX);   // 返回「本次新增的步数」（0 = 没到半步）
void stepperDragEnd(StepperDrag& d);

// ============================================================
// 控件抓取区（触摸仲裁用，系统单源）：
//   滑条 / 步进器这类「按下就要拖」的控件，在**绘制时**登记自己的可按下矩形；
//   WindowManager 收到手指按下时先查这里 —— 命中就不进「容器的轻点/滑动挂起」，
//   直接把事件交给内容处理器（滑条跟随、拖动改值），避免被当成容器滚动。
//   登记用 g_uiCtx.renderWinId（渲染期正在画哪个窗口由 LayerStack 写单源），
//   页面不用改任何调用点；新增控件只要在自己的 draw 里 claim 一次即可。
// ============================================================
namespace grab {
void beginFrame();                                // 帧首清空（WindowManager::frame 调）
void claimRect(const Rect& r);                    // 登记到当前渲染窗口
void claimRectFor(int winId, const Rect& r);      // 明确指定窗口（非渲染期用）
bool hit(int winId, const Vec2& m);               // 按下点是否落在控件抓取区
}

// ====== 量宽口径单源（drawTextLeftFit/At 将使用的绘制缩放） ======
// kWinFontScale 基准 × textAutoFit 高度收缩（宽度不约束，与 availW=0 的
// LeftFit 路径一致）。折行/测量必须用「measureText × 本函数结果」量宽，
// 与绘制严格同口径——禁止用字体位图空间估算（单位错配会提前折行/截断）。
float textScaleForHeight(Font* f, float h);

// ====== 按屏幕像素行高量文本宽（唯一实现，业务禁止自算 measure × 缩放） ======
// 入参 h 是**屏幕像素**（如行高 kRowH*scale），不是逻辑像素：
// 逻辑像素口径的量宽是 measureTextScaled(px)，两者单位不同，混用会让
// 缩放倍率被乘两次（字号/控件随 UI 缩放平方级跑位）。
// 业务只传「布局给的行高」，绘制走 drawTextLeftFit/At 同一口径，全项目一份。
float measureTextForHeight(Font* f, const char* utf8, float h);

// ====== 浓色面上的文字色 ======
// 在白与主题文字色之间取对比更大的那个（浅底取深字、深底取白字）。
// 任何"自定义浓色块"上的文字都应走它，页面不得自算亮度
Color textOnAccent(const Color& bg, const Color& themed);

// ====== 文本宽度（逻辑像素，与 drawTextScaled 同口径） ======
// 行内分段排版必须先量后画（普通文字 + 可点链接同处一行）；页面禁止自算比例
float measureTextScaled(Font* f, const char* utf8, float px);

// ====== 字号换算（px → 绘制缩放）：全引擎唯一实现 ======
// drawTextScaled（画）/ measureTextScaled（量）/ 输入框光标定位 / 字体标记的下划线落点
// 共用这一份；业务与模块都不许再自算「px × 缩放 / 字体像素高」这套比例。
float textScaleOf(Font* f, float px);

// ====== 循环滚动文本（跑马灯）：全引擎唯一实现 ======
// 把 utf8 按「字宽 + gapPx」平铺、按 offsetPx 横向滚动，只画 rect 内。
// 裁剪在这里收口（控件库属系统层，允许开裁剪）；业务禁止自己 pushScissorRect、
// 也禁止自己算平铺份数 —— 主页公告条是第一个用户。
void drawMarqueeText(RenderDevice* dev, Font* f, const char* utf8, const Rect& rect,
                     float offsetPx, float px, const Color& color, float gapPx);

// ====== 色块：全项目唯一画法（面板行 / 调色板预览 / 系统配色卡都走这一条）======
// follow=false：整块铺满颜色（col.a<1 时自动铺棋盘格看清透明度）+ 细边；
// follow=true ：外圈用「跟随到的颜色」描边，中间铺输入底居中写「跟随」（中间不上色）。
// radius < 0 = 系统按钮圆角；业务不要再自己 drawRoundedRect+drawRoundedBorder 拼色块。
void drawColorSwatch(RenderDevice* dev, const Rect& r, const Color& col, float alpha,
                     bool follow, float radius = -1.0f);

// ====== 字号换算单源：屏幕实际像素高 → 可传给 px 参数的值 =====
// 场景：沙盘缩放等需要"文字实际屏幕高度=指定像素"时使用（内部含悬浮窗
// 放大系数与全局 scale 补偿，业务禁止自算）
float fontPxForScreen(float screenPx);

// ====== 交互控件（开关/滑动条/计数器/输入框/复选框/下拉按钮/分段按钮/标签）======
// 系统派发：模板表 + 绘制全在本库唯一实现；业务（布局编辑页/模板选择面板/
// 属性面板）只声明「哪一块、多大、什么状态」，禁止再在处理器里生成三角拼控件。
// 本族复用本库既有控件实现（drawToggle / drawSlider / drawStepper / drawInput /
// drawCheck / drawComboBtnStyled），所以圆润（radiusScale）、线宽、主题色、
// 开关/滑条/复选框风格模板全部自动跟随系统；抗锯齿走 SDF 软边。
// 旋转/翻折走引擎「顶点投影 + 页面坐标 SDF」两个开关（倾斜页面同一套），
// 转过的块仍是正确软边，不是轴对齐贴片。
enum CtlKind {
    CTL_SWITCH = 0,      // 开关（标签 + 胶囊）
    CTL_SLIDER,          // 滑动条（标签 + 轨道 + 填充 + 圆钮）
    CTL_COUNTER,         // 计数器（框 + − 数值 +）
    CTL_INPUT,           // 输入框（框 + 占位文字）
    CTL_CHECK,           // 复选框（方块勾 + 右字）
    CTL_DROPDOWN,        // 下拉按钮（框 + 文字 + ▼）
    CTL_SEGMENTED,       // 分段按钮（n 段，选中段填强调色）
    CTL_TAB_H,           // 页签·横向（一排页签，选中片顶部圆角凸起）
    CTL_TAB_V,           // 页签·竖向（一列页签，选中片左端圆角）
    // ---- 以下为「引擎已有、此前未收进模板」的 10 件（复用既有系统实现，非新画法）----
    CTL_PROGRESS,        // 进度条（wctl::drawProgress：随 progressStyle 分段/霓虹/斜纹）
    CTL_RING,            // 环形进度（pctl::drawCircularProgress 定格到 val%）
    CTL_PALETTE,         // 调色板（取色器同一套 SV 区 + Hue 条，另加预设色格）
    CTL_SEG_V,           // 分段按钮·竖向（pctl::drawSegItem 竖排）
    CTL_WINBTNS,         // 窗口功能按钮（最小化/最大化/wctl::drawCloseBtn）
    CTL_TEXTBTN,         // 文本按钮（无底，仅强调色文字）
    CTL_CELLS,           // 格子（等分单元格阵列）
    CTL_SCROLLBOX,       // 滚轮容器（容器框 + 滚动条轨道/滑块）
    CTL_SANDBOX,         // 沙盘（白板框 + 网格底）
    CTL_DIVIDER,         // 分割线（一条装饰线：样式/方向两参数，视觉由系统分割器统一出）
    CTL_BUTTON,          // 普通按钮（系统按钮：渐变底 + 边框 + 居中文字）
    CTL_FOLD,            // 折叠卡片（标题条 + 折叠三角 + 内容区；点标题收起/展开）
    CTL_FOLD_FRAME,      // 折叠框架（纯逻辑容器，不绘制 UI：只做分组 + 折叠收放子级）
    CTL_SUPER_BTN,       // 超级按钮（交互/状态照抄按钮；内容 = 任意 png 图片或矢量图，不画文字）
    CTL_OPTION_SWITCH,   // 选项切换器（左 < 按钮 | 当前选项文字 | 右 > 按钮，多格循环）
    CTL_COUNT
};

// 模板表单源（名字/默认世界尺寸/默认文字/分段数/属性面板该出哪些行）
struct CtlDef {
    const char* name;     // 模板名（卡片、层级行、属性面板共用）
    float w, h;           // 默认世界尺寸
    const char* text;     // 默认文字
    int   segs;           // 分段按钮的分段数（其余 0）
    bool  hasOn;          // 有「选中」状态（开关 / 复选框）
    bool  hasVal;         // 有数值（滑动条 / 计数器）
    bool  hasIdx;         // 有选中项（下拉 / 分段）
    bool  hasText;        // 有「标签文字」参与绘制（滑条没有：它就是滑条，不带字）
};

const CtlDef& ctlDef(int kind);   // 越界返回兜底项，调用方不用检界
int ctlCount();                   // = CTL_COUNT
// 面板展示顺序（展示位 → kind）：新增模板只往后追加 kind，展示位单独排，
// 免得「插一件新控件」把已存工程里的 tpl 下标全部错位。
int ctlOrder(int pos);

// 稳定键 ↔ CtlKind 桥接（种类表 §6.5）；未知键 controlKindByKey 返回 -1。
int         controlKindByKey(const std::string& key);
const char* controlKeyByKind(int kind);
// 玩家可视化工具控件白名单（第5层限制）：返回该控件是否允许玩家使用

// 一次绘制声明（聚合初始化，新字段只能追加到末尾）
// 分段/页签的一格：`文字|底色|停留底色|文字色|透明度`（颜色写 `#RRGGBB-A`，不含逗号；
// 空文字 = 这一段不存在（不绘制）；颜色没填 = 跟随主题 / 全局参数；透明度没填 = 100）
struct SegSlot {
    const char* text = "";
    Color bg{0.0f, 0.0f, 0.0f, 1.0f};       // 常态底色（未选中 / 没停留）
    Color hover{0.0f, 0.0f, 0.0f, 1.0f};    // 停留底色
    Color sel{0.0f, 0.0f, 0.0f, 1.0f};      // 选中底色（空 = 主题强调色）
    Color ink{0.0f, 0.0f, 0.0f, 1.0f};
    float alpha = 1.0f;            // 这一段的总不透明度（乘进它自己的所有颜色）
    bool  hasBg = false;
    bool  hasHover = false;
    bool  hasSel = false;
    bool  hasInk = false;
    const char* icon = "";         // 图标（png 相对路径，或内置图标键 ball/close/pin…；空 = 没图标）
};

struct CtlSpec {
    Vec2  center;                  // 块中心（屏幕绝对坐标）
    Vec2  size;                    // 块「设计尺寸」（= 世界里的大小；屏幕 = size × zoom）
    float zoom = 1.0f;             // 局部缩放（沙盘视口倍率等）：圆角/线宽/字号/内边 一起等比
    float angle = 0.0f;            // 旋转角（度，顺时针；块内图元整体跟着转）
    bool  flipH = false;           // 水平翻折
    bool  flipV = false;           // 垂直翻折
    int   kind = 0;                // CtlKind
    const char* label = "";        // 标签文字（可为空）
    bool  on = false;              // 开关/复选框状态
    float val = 0.0f;              // 滑动条 0–100 / 计数器数值
    int   idx = 0;                 // 选中项（0 基；分段按下标、下拉只影响高亮）
    int   segs = 0;                // 分段数（0 = 用模板默认）
    Font* font = nullptr;          // 标签字体（nullptr = g_uiCtx.font）
    float alpha = 1.0f;
    Color tint{0.12f, 0.47f, 0.86f, 1.0f};   // 块色（调色板色块/以后带色的控件共用）
    // ---- 专属参数（配置表 CtlParams 的值装填进来；0/空 = 用模板默认）----
    int   cellRows = 0;            // 格子行数（0 = 按高自动）
    // 分段/页签：每段（每页）自己的文字 + 配色 + 透明度（见 SegSlot；nullptr = 没有数据）
    const SegSlot* segSlots = nullptr;
    int   segSlotN = 0;            // 槽数（空文字的槽也在里面，绘制时跳过）
    const char* const* listItems = nullptr;  // 列表型参数（下拉选项）：当前项显示在按钮上
    int   listN = 0;
    bool  showPct = false;         // 进度/环形：显示百分比
int   labelPos = 0;            // 开关：文字位置 0 左 / 1 右 / 2 不显示（0 = 旧工程原样）
int   ctlPos   = 1;            // 开关：开关位置 0 左 / 1 右（默认右 = 旧工程原样；开关本体强制显示）
bool  hasTextColor = false;    // 开关：文字颜色是否自定义（false = 跟随系统 text 令牌）
Color textColor{1, 1, 1, 1};
bool  hasOnColor = false;      // 开关：开关颜色是否自定义（false = 跟随系统 toggleOn* 令牌）
Color onColor{1, 1, 1, 1};
float textScale = 1.0f;        // 开关：文字大小倍率（1.0 = 默认，来自「文字大小」百分比）
bool  disabled = false;        // 按钮：不可用状态（底与字一起灰掉，演禁用态）
bool  hasBtnColor = false;     // 按钮：专属「按钮颜色」是否设过（false = 跟随主题按钮色）
Color btnColor{1, 1, 1, 1};
float toggleScale = 1.0f;      // 开关：按钮大小倍率（1.0 = 默认，来自「按钮大小」百分比）
int   btnStyle = 0;            // 按钮：模板 0 跟随系统 / 1 系统默认 / 2 方形 / 3 圆润
int   swStyle = -1;            // 开关：模板 -1 跟随系统 / 0 胶囊(系统默认) / 1 方形 / 2 半圆润 / 3 机械 / 4 渐变
int   swExtra = -1;            // 开关：图案 -1 跟随系统 / 1..13 = StyleTpl swExtra（画在滑块上）
int   slStyle = -1;            // 滑动条：模板 -1 跟随系统 / 0..10 = drawSlider 内部风格
float knobScale = 1.0f;        // 滑动条：滑块（中间那个手柄）大小倍率，1.0 = 默认
int   showVal = 0;             // 滑动条：显示值 0 不显示 / 1 百分比(10.22%) / 2 分数(10/46) / 3 数值(10.22)
float valMin = 0.0f;           // 滑动条：显示值下限（只影响文字，不影响滑动位置）
float valMax = 100.0f;         // 滑动条：显示值上限
int   valPos = 1;              // 滑动条：显示值位置 0 文本｜滑动条 / 1 滑动条｜文本
float valGap = 0.0f;           // 滑动条：文字与轨道的间隔（块宽比例，0 = 紧贴）
int   ddStyle = 0;             // 下拉按钮：风格 0 跟随系统 / 1 系统默认 / 2 圆角胶囊 / 3 空心描边
int   segVis = 0;              // 分段按钮：显示段数（滑动条模式；0 = 全部显示，>0 且小于段数 = 只显示这么多、其余滚动）
int   tabGap = 2;               // 页签：相邻页签间隔（设计像素，默认 2 = 旧观感）
float segIconGap = 0.0f;        // 分段/页签：一格内「图标 ↔ 文本」的间隔（设计像素 0..64）
float textAlpha = 1.0f;         // 文字透明度（0..1，只作用在文字/图标；格底色走各自的 alpha）
int   iconPos = 0;              // 图标位置 0 左 / 1 右 / 2 上 / 3 下（相对文本）
int   segMode = 0;              // 内容模式 0 混合 / 1 只文本 / 2 只图标（分段·页签·按钮共用）
float segXOff = 0.0f;           // 内容左右偏移（设计像素，正值往右；图标+文本整组一起挪）
bool  underline = false;        // 文本按钮：显示下划线
int   hoverIdx = -1;            // 停留格下标（-1 = 没停）：按钮 = 0；分段/页签 = 停在第几格
bool  hasHoverColor = false;    // 停留底色是否指定（段落/按钮的悬停填充）
Color hoverColor = Color(1,1,1,1);
bool  hasHoverText = false;     // 停留文字色是否指定
Color hoverText = Color(1,1,1,1);
// 通用四态色（未指定 = 跟随系统主题）：关闭/常态 → 停留 → 选中(开启) → 停留+选中
bool  hasSelColor = false;      Color selColor = Color(1,1,1,1);
bool  hasSelText  = false;      Color selText  = Color(1,1,1,1);
bool  hasHoverSelColor = false; Color hoverSelColor = Color(1,1,1,1);
bool  hasHoverSelText  = false; Color hoverSelText  = Color(1,1,1,1);
// 分段 / 页签：颜色编辑模式（0 = 集体编辑：常态/停留/选中/字色 + 集体透明度一次管全部段；
// 1 = 每段专属：颜色/透明度回到「各段文字」卡片里逐段设）
int   segColorMode = 0;
float segAlphaAll  = 1.0f;      // 集体透明度（0..1，来自「透明度（集体）」0..100）
    // ---- 交互控件通用配色（开关 / 滑动条 / 复选框；未指定 = 跟随主题）----
    bool  hover = false;          // 整块是否被鼠标停在上面（开关/滑条/复选框等单块控件用）
    bool  hasOffColor = false;    Color offColor = Color(1,1,1,1);    // 常态（关闭/未选中）底色
    bool  hasTrackColor = false;  Color trackColor = Color(1,1,1,1);  // 滑动条轨道
    bool  hasFillColor = false;   Color fillColor = Color(1,1,1,1);   // 滑动条填充
    bool  hasKnobColor = false;   Color knobColor = Color(1,1,1,1);   // 滑块/手柄
    bool  hasTickColor = false;   Color tickColor = Color(1,1,1,1);   // 复选框勾
    // 圆润（圆角）：mode 0 跟随系统（默认，用主题）/ 1 等比例圆润 / 2 拉伸圆润
    // val = 圆润值（**设计像素**，0 = 不指定 → 用主题；与矢量图 radPx 同一刻度，
    //       由 unitScale 换成世界单位，不再按「短边/32」等比放大）
    int   roundMode = 0;
    float roundVal = 0.0f;
    // 「设计像素 → 世界」比例（= 元素实际的 x/y 缩放；屏幕 UI 调用方留默认 1）。
    // 圆润值 / 主题圆角都按它换算，块被放大时圆角跟着放大，和矢量图同一条口径。
    float unitScale = 1.0f;
    // ---- 窗口按钮（CTL_WINBTNS）----
    // 按钮列表：每项 `图标|底色|停留色|图标色`（空 = 跟随 chrome 默认）。
    // btnItems 为 nullptr / btnN<=0 = 默认只有一个 ✕（关闭）。
    const char* const* btnItems = nullptr;
    int   btnN = 0;
    // 指针在块内的归一化位置（0..1，左上为 0；<0 = 没在块里）。
    // 用于「一个块里有多个子按钮」的控件（窗口按钮）判停在哪一颗。
    Vec2  hoverN{-1.0f, -1.0f};
    float ringW = 0.0f;   // 环形进度：环宽（设计像素，基准 = 环直径 100；0 = 跟随系统）
    int   textPos = 1;    // 进度条：文字位置 0 左 / 1 右 / 2 居中（居中 = 文字按钮跟填充头）
    // ---- 滚轮容器（CTL_SCROLLBOX）----
    int   sbDir = 0;      // 滚动方向 0 竖向（右侧条）/ 1 横向（底部条）/ 2 不限制（两条都出）
    int   sbBar = 0;      // 滚动条绘制 0 跟随系统（其余画法按用户口径陆续加）
    int   sbShow = 0;     // 外观 0 底+描边（默认）/ 1 仅描边 / 2 仅底 / 3 都隐藏
    bool  sbEditorRoot = false; // 内部编辑时这层是当前编辑根：白可视区/灰扩展区已由模块画布铺好，模板不再叠灰底
    // 滚动条滑块的**真实**比例 / 位置（0..1）：由「内容 vs 视口」算出来传进来（编辑器内嵌编辑用）。
    //   缺省 0.42 / 0 = 没接计算时的旧观感（固定一段、钉在起点），不会画不出来。
    float sbThumbRatio = 0.42f;
    float sbThumbPos = 0.0f;    // 竖条滑块位置（0 = 贴顶，1 = 贴底）
    float sbThumbPosH = 0.0f;   // 横条滑块位置（0 = 贴左，1 = 贴右）
    // 这块滚轮容器的元素 id：绘制时把轨道/滑块矩形按它发布出去，命中/拖动读回同一份几何。
    int   sbOwnerId = -1;
    // ---- 沙盘（CTL_SANDBOX）----
    // 世界宽/高：0 = 无限（该轴不封边，白世界铺到框边）；> 1 = 设定边长（设计像素）。
    // 两轴独立：框内世界之外的那圈就是「边缘灰」（用户口径「我设计的沙盘是边缘灰色的」）。
    float sbW = 0.0f;
    float sbH = 0.0f;
    // 沙盘预览「画面平移」（屏幕像素，编辑器拖沙盘 = 移画面时由 wiDrawLayerContent 按世界偏移 × zoom 填进来）：
    //   有限轴：世界矩形整体跟着偏；两轴：网格以「世界原点屏幕位置」为相位跟着走。运行时/未拖过恒为 0。
    float sbOx = 0.0f;
    float sbOy = 0.0f;
    // ---- 分割线（CTL_DIVIDER）= 二分容器（两个槽 + 中间一条缝，2026-11-30 恢复）----
    // divStyle 0 跟随系统（g_uiCtx.splitterStyle），1..5 = 内核 splitterStyle 内部编号 0..4
    //          （胶囊 / 细线 / 双线 / 点状 / 渐变，名表 = StyleTpl.h 的 tpl::splitter::NAMES）。
    // divDir   P_DIV_DIR 原值：0 = 左右（竖线分左右）/ 1 = 上下（横线分上下）。
    // splitRatio 缝位置比例 0..1（第一片占整块的占比；绘制 / 拖缝热区 / 布局解算共用）。
    // divSeam 缝宽（世界单位，= kSplitSeamDesign × 分割线自身缩放）：绘制与布局解算用同一份，保证缝对得齐。
    int   divStyle = 0;
    int   divDir = 0;
    float splitRatio = 0.5f;
    float divSeam = 14.0f;
    // ---- 格子（CTL_CELLS）= 背景板网格：格子宽高固定像素 ----
    float cellSize = 100.0f; // 格子宽（世界单位；装填时已 × 元素缩放）
    float cellH    = 100.0f; // 格子高（世界单位）
    float cellGap  = 4.0f;   // 格子间隔（世界单位）
    float cellRound = 0.0f;  // 格子圆润（世界单位；0 = 跟随系统）
    int   cellCount = 0;     // 格子数量（0 = 自动填满；>0 = 总数，元素高自动调整完整显示）
    bool  hasCellColor = false; // 格子颜色是否设过（false = 黑）
    Color cellColor{0.0f, 0.0f, 0.0f, 1.0f};
    // ---- 折叠卡片（CTL_FOLD）----
    bool  foldOpen = true;      // 展开（true）/ 折叠（false）：折叠时内容区不画、只留标题条
    float foldHead = 34.0f;     // 标题条高（世界单位；装填时 × 元素缩放）
    int   foldMark = 0;         // 折叠三角位置 0 右 / 1 左
    bool  hasFoldCard = false;   Color foldCard{1,1,1,1};    // 卡片底色
    bool  hasFoldHeadBg = false; Color foldHeadBg{1,1,1,1};  // 标题条底色
    bool  hasFoldBody = false;   Color foldBody{1,1,1,1};    // 内容区底色
    bool  hasFoldMarkC = false;  Color foldMarkC{1,1,1,1};   // 折叠三角颜色
    // ---- 超级按钮（CTL_SUPER_BTN）----
    // 底与状态（停留/按下/选中/禁用/圆角/模板/配色）全部照抄 CTL_BUTTON；
    // 不画文字、不画按钮贴图，内容 = 元件那套：任意 png 或矢量图（`shape:xxx`）。
    const char* imgPath = nullptr;   // png 相对路径 或 `shape:...`；空 = 只画按钮底
    int   imgFit = 0;                // 0 适应（等比留白）/ 1 铺满（等比裁切）/ 2 拉伸铺满
    float imgPad = -1.0f;            // 内容内边距（世界单位；<0 = 按短边 × kSuperImgPadRatio）
    // 三层内容各自的位置参数（都在这块内容区里摆）：锚点九宫格 0..8、大小 = 内容框的倍率、
    // 偏移 = 世界单位（装填时按内容框短边 × 面板给的百分比折好）。每层独立透明度/乘色。
    int   imgAnch = 4;               // 主图锚点（默认正中）
    float imgSize = 1.0f;            // 主图大小（1.0 = 整块内容区）
    float imgDx = 0.0f, imgDy = 0.0f;// 主图偏移（世界单位）
    float imgAlpha = 1.0f;           // 主图透明度（乘 spec.alpha）
    bool  hasSupTint = false;   Color supTint{1, 1, 1, 1};   // 主图常态乘色（底图形状的色）
    const char* img2Path = nullptr;  // 副图（png / shape:xxx；空 = 不画）
    int   img2Fit = 0;               // 副图填充（同 imgFit 语义）
    int   img2Anch = 4;
    float img2Size = 0.4f;           // 副图大小（0.4 = 内容区的 40%）
    float img2Dx = 0.0f, img2Dy = 0.0f;
    float img2Alpha = 1.0f;
    bool  hasImg2Tint = false;   Color img2Tint{1, 1, 1, 1};    // 副图常态乘色
    bool  hasImg2Hover = false;  Color img2Hover{1, 1, 1, 1};   // 副图停留乘色
    const char* supText = nullptr;   // 文本（空 = 不画）
    int   supTextAnch = 7;           // 文本锚点（默认下中）
    float supTextSize = 0.18f;       // 文本字号 = 内容区短边 × 这个倍率
    float supTextDx = 0.0f, supTextDy = 0.0f;
    float supTextAlpha = 1.0f;
    bool  hasSupTextColor = false; Color supTextColor{1, 1, 1, 1};   // 文本常态色
    bool  hasSupTextHover = false; Color supTextHover{1, 1, 1, 1};   // 文本停留色
    // 文本层 = 文本元素那套（字体走 spec.font，这几项是它独有的排版/装饰）
    int   supTextAlign = 1;          // 0 左 / 1 中 / 2 右
    bool  supTextShadow = false;     // 阴影开关
    float supShadowDist = 0.0f;      // 阴影距离（世界单位）
    float supShadowAng = 90.0f;      // 阴影角度（0 右 / 90 下）
    bool  hasSupShadowColor = false; Color supShadowColor{0, 0, 0, 1};
    float supTextStroke = 0.0f;      // 描边粗细（世界单位；0 = 不描边）
    bool  hasSupStrokeColor = false; Color supStrokeColor{0, 0, 0, 1};
    // 第四层：数量 / 数值（固定右中、右对齐；金币 1000 / 钻石 10000 那种）
    const char* supNum = nullptr;    // 数量内容（空 = 不画）
    float supNumSize = 0.22f;        // 字号 = 内容区短边 × 这个倍率
    float supNumDx = 0.0f, supNumDy = 0.0f;
    float supNumAlpha = 1.0f;
    bool  hasSupNumColor = false; Color supNumColor{1, 1, 1, 1};
    bool  hasSupNumHover = false; Color supNumHover{1, 1, 1, 1};
};

// ---- 滚轮容器滚动条几何：绘制发布、命中/拖动读回（同一份几何，禁止第二套算法）----
// 之前滚动条只是「画上去的贴图」：滑块固定 42%、钉在起点、点不动也拖不动。
// 现在绘制（ControlDraw_Bodies b17）按 sbThumbRatio/sbThumbPos 画，并把实际轨道/滑块矩形发布到这里；
// 编辑器内嵌编辑的按下/拖动读同一份，滑块长度与位置跟内容/视图真实对应。
struct ScrollBarHit {
    int  ownerId = -1;          // 哪块滚轮容器（元素 id；-1 = 不关心）
    bool vBar = false;          // 有竖条 / 横条
    bool hBar = false;
    Rect vTrack, vThumb;        // 屏幕像素
    Rect hTrack, hThumb;
};
// 绘制侧每帧发布（先发一份空的再发真的：隐藏滚动条时不会留下上一次的几何）
void scrollboxBarPublish(const ScrollBarHit& hit);
// 命中侧按 ownerId 取回最近一次发布的几何；没有 = false
bool scrollboxBarLast(int ownerId, ScrollBarHit& out);

// 沙盘边缘灰（沙盘控件框内世界之外 / 布局页沙盘底，同一个值；用户口径「沙盘是边缘灰色的」）
// 全项目只有这一处；别处要用请引用它，不许再写一个 0.42。
constexpr float kSandboxEdgeGray = 0.42f;

// 分割线（二分容器）的缝宽（设计像素）：布局解算的两片之间留缝、绘制热区、拖缝命中共用这一份。
// 全项目只有这一处；别处要用请引用它，不许再写一个 14。
constexpr float kSplitSeamDesign = 14.0f;

// 折叠框架（自动布局容器）里相邻子折叠卡片之间的垂直间距（设计像素）：
// 布局解算的「向上排序」与框架自动高度共用这一份，别处不许再写一个 8。
constexpr float kFoldFrameGap = 8.0f;

// 灰边相对上限（用户 2026-11-29：最小状态「相对50｜沙盘｜相对50」）：
// 每根有限轴的两端灰边，分别以该轴世界的**当前显示尺寸**为 100%，上限 50%。
// 不是灰区占视口的比例，也不是颜色透明度；SandboxSystem 的可视框 / 平移 / 最小缩放共用。
constexpr float kSandboxGrayMaxFrac = 0.50f;

// 圆润模式统一换算（按钮/文本按钮/下拉/分段/页签/计数器/输入框共用这一条，禁止各写一份）：
//   mode 0 跟随系统 → 原样返回 baseRad（各控件现有算法，与开关同一 32 基准）
//   roundVal > 0 → 以它为半径（roundVal × 短边/32）；= 0 时仍用 baseRad
//   mode 1 等比例圆润 → 封顶「短边一半」，拉多长都保持规整胶囊
//   mode 2 拉伸圆润   → 再按「长边/短边」放大且不封顶（整块 UI 等比放大那种大圆润）
float ctlRoundOf(const Rect& r, float baseRad, int mode, float roundVal);

// 滚轮容器（CTL_SCROLLBOX）圆角半径**单源**：绘制（b17）与编辑器「圆角裁剪」共用，禁止各写一份。
//   box = 容器屏幕矩形；roundMode/roundVal = 元素自己的圆润参数；unitScale = 元素缩放。
//   引擎只有矩形裁剪（没有圆角裁剪），编辑器要按这个半径把子元素在圆角处切掉。
float scrollboxCornerRadius(const Rect& box, int roundMode, float roundVal, float unitScale);

// ====== 窗口按钮（CTL_WINBTNS）布局单源 ======
// 绘制（drawCtlBody 的 CTL_WINBTNS）与运行时命中（页面窗点 ✕ 关闭）共用这一份，
// 按钮解析 / 固定排序 / 排布禁止各写一遍。
struct WinBtnDef {
    std::string icon;    // 原始名称（系统预设 = close/min/max；自定义 = 用户填的名字）
    std::string key;     // close / min / max；空 = 自定义按钮
    std::string png;     // 自定义按钮 png（系统预设恒空）
    bool hb = false, hh = false, hi = false;   // 底 / 停留 / 图标色是否指定
    Color bg{1,1,1,1}, hv{1,1,1,1}, ik{1,1,1,1};
};
// 解析按钮列表：默认补齐 max/min/close 三颗、固定排序（自定义左 / 系统 max→min→close 右）、
// 剔除「启动=0」的禁用钮；返回实际摆出的颗数（0 = 全禁用不画）。
int winBtnsParse(const CtlSpec& spec, std::vector<WinBtnDef>& out);
// 计算每颗按钮的局部矩形（box 坐标；一排正方形靠右）。count = winBtnsParse 返回值。
void winBtnsRects(const Rect& box, int count, Rect* out);

void drawCtl(RenderDevice* dev, const CtlSpec& s);

// 专属「颜色」参数没设过时的系统色（唯一来源）：属性面板色块、调色板初值、写回比对
// 三处都走这里 —— 绘制侧「未指定 = 跟随主题」用的也是同一批字段。
// kind = 控件种类（-1 = 不知道）：同一个参数在不同控件上缺省色不同的（如 P_OFF_BG
// 开关=关闭底 / 分段·页签=轨道 tabBg）靠它区分。
Color paramDefaultColor(int paramId, int kind = -1);

} // namespace wctl
} // namespace ui