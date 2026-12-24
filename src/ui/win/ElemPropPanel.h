#pragma once
// ============================================================
// 元素属性面板（画板「编辑」打开的右侧面板）
//
// 版式照用户给的参考：白底卡片 + 左侧竖排三枚标签（样式 / 排列 / 逻辑）+
// 右侧可折叠分组（基础 / 图片 / 颜色 / 不透明度 / 高级；宽高 / 位置 / 旋转 /
// 缩放方式；ID / 显示设置 / 按钮设置 / 移动端按钮设置）。
// 面板自带竖向滚动（滚轮 + 按住拖动），不占用窗口系统。
// 面板只持有「一份值」，改动打 dirty，由模组页写回画板元素 —— 面板不认识元素模型。
// ============================================================
#include "core/Math.h"
#include "render/RenderDevice.h"
#include "TextInputSystem.h"
#include "CtlParams.h"
#include "WinControls.h"   // 步进器拖动改值（wctl::StepperDrag）与系统计数器画法
#include "WIVecParams.h"   // 矢量图参数范围唯一来源（与画板绘制共用）
#include "IconPickWindow.h" // 图标悬浮窗的写回目标（iconpick::Target）
#include <string>

struct WindowInstance;

namespace ui {
namespace elemp {

// 面板显示 / 编辑的一组值（与画板元素字段一一对应；id 只读）
struct Values {
    std::string name;               // 名称（基础分组）
    std::string imgPath;            // 图片（相对资源根；空 = 没图）
    float w = 480.0f, h = 270.0f;   // 宽 / 高（世界像素）
    float dx = 0.0f, dy = 0.0f;     // 位置（相对画板中心；绝对位置 = 中心 + 偏移）
    bool  isBound = false;          // 被分割线接管（位置/大小由分割线算）：面板隐藏「宽/高/位置」
    bool  isInFrame = false;        // 折叠框架子级：宽度/位置由框架接管，面板隐藏「宽/位置」（保留「高」）
    bool  parented = false;         // 有父级（子级跟随父级）：位置相对父级，「绝对距离(px)」对它没意义 → 不显示
    float ang = 0.0f;               // 旋转角度（度）
    int   rotPivot = 4;             // 旋转轴心九点：0..8（4 = 正中，默认）
    int   opacity = 100;            // 不透明度 0..100
    bool  flipH = false, flipV = false;
    bool  visible = true;           // 显示 / 隐藏（眼睛）
    bool  clipOverflow = true;      // 高级：显示超出元件框的子集
    int   posMode = 0;              // 模式：0 相对坐标（按参考框百分比，默认）1 绝对坐标（画板中心 + 像素）
    int   grid = 3;                 // 相对坐标的绑定格：3 = 3×3（九宫格）5 = 5×5（25 点）
    int   anch = 4;                 // 绑定格内下标（grid=3 时 0..8、grid=5 时 0..24；4/12 = 中）
                                    //   （与 WindowConfig::GridAnchor 同序；元素自身该点钉在参考框该点）
    float boardW = 1920.0f, boardH = 1080.0f;   // 父级（画板）尺寸，百分比↔像素的唯一换算依据
    float ox = 0.0f, oy = 0.0f;     // 父级原点（有父级时 = 父块偏移；子级坐标相对它）
    // 绝对距离（px，不缩放；只在绑定非中心的那根轴生效）：正 = 往画布内侧，负 = 朝边外，0 = 纯贴边
    float absDx = 0.0f, absDy = 0.0f;
    Color color{1.0f, 1.0f, 1.0f, 1.0f};   // 颜色（对图片做乘色；白 = 原色）
    // 主题色令牌（0 = 用上面的裸色；n = 55 色项表下标+1）。调色板点「主题色」块只写这个，
    // 颜色由元素到系统现查（ColorItemValue），所以面板色块显示的是主题现值，不是死色值。
    int   colorRole = 0;

    // ---- 文本（kind == 2）----
    int         kind = 0;           // 0 图片 1 按钮 2 文本（决定样式页出哪些行）
    std::string text = u8"文本内容"; // 文本内容（多行）
    std::string fontPath;           // 字体文件（相对资源根；空 = 第一档）
    float fontSize = 48.0f;         // 字号（世界像素）
    float lineGap = 0.0f;           // 行间距（额外，世界像素）
    float charGap = 0.0f;           // 字间距（额外，世界像素）
    int   weight = 400;             // 字体粗细 100–900（400 常规、600 以上按粗体渲染）
    float strokeW = 0.0f;           // 描边宽度（世界像素）
    Color strokeColor{0.0f, 0.0f, 0.0f, 1.0f};
    Color textColor{0.08f, 0.08f, 0.08f, 1.0f};
    // 文本/描边/阴影的主题色令牌（0 = 裸色；n = 色项下标+1，与 colorRole 同一套）
    int   textRole = 0, strokeRole = 0, shadowRole = 0;
    int   alignH = 0, alignV = 1;   // 水平 0左1中2右 / 垂直 0上1中2下
    int   autoSize = 1;             // 0 自动大小 1 自动宽高
    int   textType = 0;             // 0 标准文本 1 特效文本
    // 文本阴影（与 WILayer 同名字段一一对应）
    bool  textShadow = false;       // 阴影开关
    float shadowDist = 6.0f;        // 影距（设计像素）
    float shadowAng = 45.0f;        // 角度（度；0 右 / 90 下）
    Color shadowColor{0.0f, 0.0f, 0.0f, 0.55f};   // 阴影颜色（含透明度）
    std::vector<std::string> fontNames;   // 字体下拉选项（模组页扫目录填进来）
    std::vector<std::string> fontRels;    // 与 fontNames 一一对应的相对路径
    int   fontCur = 0;              // 当前字体在 fontNames 里的下标

    // ---- 交互模板（kind == 3，见模组页 WITplKind）----
    int   tpl = -1;                 // 模板下标（面板只用来显示名字）
    std::string tplName;            // 模板名（「开关」「滑动条」…）
    bool  wOn = false;              // 开关 / 复选框：选中
    float wVal = 60.0f;             // 滑动条 0..100 / 计数器数值
    int   wIdx = 0;                 // 下拉、分段：选中项（0 起）
    bool  wHasOn = false, wHasVal = false, wHasIdx = false;   // 出哪几行
    bool  wHasText = true;         // 这型控件有没有「标签文字」（滑条/计数器没有）
    int   wSegs = 0;                // 分段按钮的分段数（选中项上限）

    // ---- 控件专属参数（唯一来源 = wctl::paramRows(tpl) 表）----
    // 面板只管「按表渲染 + 写这个袋子」，不认识具体控件；增删参数只改表。
    wctl::CtlParams params;
    // 图片/按钮的矢量形态（0 无 1 方形 2 圆 3 三角 4 多边形）——图片类的专属参数
    int   shape = 0;
    // 矢量图专属：圆润值（-1 跟随系统 / 0..1 自定义）、多边形边数（5..64）、抗锯齿开关
    //   （图片的「抗锯齿」也是这一格：开 = 双线性采样，关 = 最近邻硬像素）
    float vround = -1.0f;
    // 方形逐角圆润（4 角，顺序 = 顶点序：右上 / 右下 / 左下 / 左上）：-1 跟随系统 / 0..1 该角专属。
    // 只有 shape 1（方形）用；整体位 vround 在方形下是「四角同值」的镜像（面板「圆润值」行）。
    float crn[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
    // 矢量：圆角是否随尺寸放大（默认关 = 放大时圆角半径不变，不会越拉越圆）。
    // 关闭时的固化半径只存在元素上（WILayer::vradPx），面板不参与、不显示、不做第二个源。
    bool  vradFollow = false;
    // 圆润方式：0 跟随系统（派发）/ 1 自定义（四角各自 px）/ 2 跟随放大
    int   vmode = 0;
    float vpx[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
    bool  vstrokeOn = false;
    bool  vstrokeWidthSys = true;   // 描边宽跟随系统（-1 系统派发）

    int   vsides = 6;
    bool  aa = true;
    // 元件专属：模糊化渲染（开 = 双线性模糊平滑 / 关 = 最近邻硬像素）
    bool  blur = true;
};

struct State {
    bool  open = false;
    int   tab = 0;                  // 0 通用 / 1 专属 / 2 其他（其他 = 主 ID + UI 子 ID）
    int   winId = -1;
    Values v;
    std::string uiId;               // 当前选中的 UI 元素 id（<页面主ID>_<元素序号>）
    bool  uiIdCopied = false;       // 「其他」页复制过一次（画一句反馈）
    bool  dirty = false;            // 值被改过 → 模组页写回元素
    // 绝对距离的显示/输入单位（粘性偏好，不是元素数据）：false = px（绝对值，默认），true = %（千分一档）
    //   只改「怎么显示/怎么敲」，元素里的 absDx/absDy 永远是设计像素 —— 换单位绝不写坏存档。
    bool  absUnitPct = false;
    // 版式（面板自己的排版，不是元素数据）：
    //   cols = 属性行摆几列（1/2/3）—— 面板跟着变宽，一屏同时看到更多可编辑项；
    //   colW = 每格里行名栏占比；compact = 整体紧凑档；uiTune = 居中半透明「布局」卡是否打开。
    bool  compact = false;
    bool  uiTune = false;
    int   cols = 1;
    float colW = 0.40f;
    bool  wantEditImage = false;    // 点了「修改」→ 模组页打开素材面板
    // 分段/页签槽位的「选…」：独立图标悬浮窗（icon_pick）挑中的东西写进这一格的图标
    // （行 = 参数表行，项 = 第几格；value 是 png 相对路径或 shape:xxx）
    bool  wantIconPick = false;     // 点了槽位的【选…】→ 模组页打开图标悬浮窗
    int   iconPickRow = -1;
    int   iconPickItem = -1;
    // 选回来往哪写：0 = 分段/页签某一格的图标，1 = 按钮「按钮文字」里的图标（`图标|文本` 前半段），
    //              3 = 窗口按钮第 iconPickWbK 颗的图标，4 = 参数袋里的图片参数 iconPickParam
    int   iconPickKind = 0;
    int   iconPickWbK = -1;         // kind==3：窗口按钮列表里的第几颗
    int   iconPickParam = 0;        // kind==4：写回哪一条图片参数（P_SUP_IMG）
    iconpick::Target iconPickTarget; // 图标悬浮窗的写回目标（地址稳定，开窗前绑一次）

    float scroll = 0.0f;            // 已废弃：滚动交 RegionSystem（系统按 id 续期）
    float contentH = 0.0f;          // 本次内容总高（渲染时写，交给 g_regions.end）
    float bodyH = 0.0f;             // 可视高（渲染时写）

    int   hoverTab = -1;
    int   hoverCtl = -1;
    bool  listDrag = false;         // 按住拖动滚动（位移由 g_regions.scrollBy 落地）
    float dragLastY = 0.0f;
    float pressY = 0.0f;
    bool  pressMoved = false;

    // 折叠状态：分组标题按序号记（0..19）
    bool  secCollapsed[20] = { false, false, false, false, false, false, false, false,
                               false, false, false, false, false, false, false, false,
                               false, false, false, false };

    // 渲染期登记的命中框（点在面板里时按它派发）
    // 容量 = 行控件 + 下拉选项（字体 9+ 档都要逐项登记，64 会不够 → 后面登记的
    // 选项被静默丢弃，表现为「下拉能开、点选项没反应」）
    Rect  hit[192];
    int   hitId[192];
    int   hitN = 0;
    // 名称输入（走系统的统一文本输入：焦点 / 字符流 / 光标 / Esc 放弃全归 TextInputSystem）
    EditText nameEdit;
    bool  nameEditing = false;      // 名称行正在编辑（渲染用：显示输入框样式）
    bool  wantColorPicker = false;  // 颜色行被点击 → 模组页打开系统调色板
    int   colorTarget = 0;          // 调色板写哪一格：0 图片乘色 1 文字颜色 2 描边颜色                                    //   3 = 专属参数里的颜色（写哪一行看 paramColorRow）
    int   paramColorRow = -1;       // colorTarget==3 时：专属参数表行号（渲染时记）
    // 「绑定 1 / 绑定 2」两行的候选：模组页每帧灌一次（整个画板的元素，只排除自己）。
    //   行与弹层都走系统下拉（dropRowG + DropdownSystem），这里只存「下标 ↔ 元素 id / 显示名」。
    std::vector<int>         bindIds;
    std::vector<std::string> bindNames;
    std::vector<int>         bindIds2;
    std::vector<std::string> bindNames2;
    // colorTarget==4 时：窗口按钮列表里「第 item 颗按钮的第 field 格颜色」（0 底 / 1 停留 / 2 图标）
    int   wbRow = -1;
    int   wbItem = -1;
    int   wbField = 0;
    // colorTarget==6 时：分段/页签「每段专属」模式下的槽位色 —— 第几行参数 + 第几格 + 第几个字段
    int   segRow = -1;
    int   segItem = -1;
    int   segField = 1;
    // 窗口按钮：每颗按钮「图标」下拉的值槽（渲染时喂、点选后同步回列表字符串）
    int   wbIconSel[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    int   wbIconSeen[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    int   paramColorRole = 0;       // 该颜色当前的主题令牌（0 = 裸色；调色板回写时用）
    Color paramColorPick{1, 1, 1, 1};   // 专属参数颜色的取色缓冲（调色板直接绑它）
    Rect  nameBox;                  // 名称值框（渲染时写，点击时按 x 定位光标）

    // 文本内容（多行输入；走同一套 TextInputSystem）
    EditText textEdit;
    bool  textEditing = false;
    Rect  textBox;                  // 文本内容框（渲染时写）

    // 数值输入（不透明度 / 宽 / 高 / X / Y / 角度 共用一份缓冲，靠 numFieldCtl 区分字段）
    EditText numEdit;
    int   numFieldCtl = 0;          // 正在编辑的字段（Ctrl 值；0 = 没有）
    Rect  numBox;                   // 数值框矩形（渲染时写，点击时定位光标）

    // 专属参数页：表驱动行的编辑态（按「表行下标」定位，不按控件身份）
    EditText paramEdit;             // 单行文字参数（各段文字 / 标签）
    int   paramEditRow = -1;        // 正在编辑的表行下标（-1 = 没有）
    int   paramEditItem = -1;       // 列表型参数正在编辑的项下标（-1 = 整串 / 不是列表）
    int   paramEditField = 0;       // 分段/页签槽位：0 = 这一格的文字，4 = 这一格的透明度
    Rect  paramBox;                 // 文字参数框（渲染时写，点击定位光标）

    // 下拉菜单：开合/弹层/滚动/选项命中全部交 DropdownSystem（系统唯一实现）。
    // 这里只留「值槽」：系统直接写槽，帧内由 dropSet 同步回 Values（Values 仍是唯一真值）。
    // ddVal/ddSeen 按 dropSlotOf(ctl) 取；pddVal/pddSeen 按专属参数表行下标取。
    int   ddVal[16] = {};
    int   ddSeen[16] = {};
    int   pddVal[32] = {};
    int   pddSeen[32] = {};

    // 加减钮按住拖动（按下 = 一步，按住左右移 = 连续步进）
    // 位移→步数的换算归系统（wctl::StepperDrag），这里只记「按住的是哪颗钮」。
    int   stepCtl = 0;              // 按住中的加减钮（Ctrl 值；0 = 没有）
    wctl::StepperDrag stepDrag;     // 系统派发的拖动步进状态（begin/steps/end）

};

// 折叠分组编号（面板内部用，同时给命中 id）
enum Ctrl {
    kCtlClose = 1000,
    kCtlTab0, kCtlTab1, kCtlTab2,
    kCtlName, kCtlColor,
    kCtlSecBase, kCtlSecImg, kCtlSecAdv, kCtlSecPos, kCtlSecRot,
    kCtlSecOther,
    kCtlEye,
    kCtlImgEdit,
    kCtlOpMinus, kCtlOpPlus, kCtlOpVal,
    kCtlClip,
    kCtlWMinus, kCtlWPlus, kCtlWVal,
    kCtlHMinus, kCtlHPlus, kCtlHVal,
    kCtlXMinus, kCtlXPlus, kCtlXVal,
    kCtlYMinus, kCtlYPlus, kCtlYVal,
    kCtlRxMinus, kCtlRxPlus, kCtlRxVal,   // 相对坐标：左右 %
    kCtlRyMinus, kCtlRyPlus, kCtlRyVal,   // 相对坐标：上下 %
    // 绝对距离（px，不缩放）：只在绑定非中心的那根轴上出现 —— 位置 = 相对% 落在真实画布上，
    //   ± 这个值再往里/往外推（正 = 往画布内侧，负 = 朝边外，默认 0）
    kCtlAbsXMinus, kCtlAbsXPlus, kCtlAbsXVal,
    kCtlAbsYMinus, kCtlAbsYPlus, kCtlAbsYVal,
    // 绝对距离的单位：0 = px（绝对值，不缩放，默认）/ 1 = %（按画布该轴长度的百分比，千分一档）
    kCtlAbsUnitPx, kCtlAbsUnitPct,
    kCtlAngMinus, kCtlAngPlus, kCtlAngVal,
    kCtlPosMode,
    kCtlAnc0, kCtlAnc1, kCtlAnc2,       // 绑定格：左上 / 上 / 右上（3×3 用 0..8、5×5 用 0..24）
    kCtlAnc3, kCtlAnc4, kCtlAnc5,       //         左   / 中 / 右
    kCtlAnc6, kCtlAnc7, kCtlAnc8,       //         左下 / 下 / 右下
    kCtlAnc9,  kCtlAnc10, kCtlAnc11, kCtlAnc12, kCtlAnc13,   // 5×5 其余
    kCtlAnc14, kCtlAnc15, kCtlAnc16, kCtlAnc17, kCtlAnc18,
    kCtlAnc19, kCtlAnc20, kCtlAnc21, kCtlAnc22, kCtlAnc23, kCtlAnc24,
    kCtlPiv0, kCtlPiv1, kCtlPiv2,       // 旋转轴心九点（默认正中 = kCtlPiv4）
    kCtlPiv3, kCtlPiv4, kCtlPiv5,
    kCtlPiv6, kCtlPiv7, kCtlPiv8,
    kCtlFlipH, kCtlFlipV,
    kCtlCopyId,                          // 「其他」页：复制这个 UI 的 ID
    // ---- 文本（kind==2）----
    kCtlTextContent,
    kCtlFontSizeMinus, kCtlFontSizePlus, kCtlFontSizeVal,
    kCtlFontDrop,                       // 字体下拉（选项 = assets/fonts 扫描结果）
    kCtlTextColor,                      // 文字颜色（开调色板）
    kCtlSecAlign,                       // 分组：文字对齐
    kCtlAutoSize,                       // 下拉：自动大小 / 自动宽度和高度
    kCtlAlignH0, kCtlAlignH1, kCtlAlignH2,
    kCtlAlignV0, kCtlAlignV1, kCtlAlignV2,
    kCtlLineGapMinus, kCtlLineGapPlus, kCtlLineGapVal,
    kCtlCharGapMinus, kCtlCharGapPlus, kCtlCharGapVal,
    kCtlSecStroke,                      // 分组：描边
    kCtlStrokeMinus, kCtlStrokePlus, kCtlStrokeVal,
    kCtlStrokeColor,
    kCtlWeight,                         // 下拉：常规 / 粗体（旧；现改为数值 100–900）
    kCtlWeightMinus, kCtlWeightPlus, kCtlWeightVal,
    kCtlTextType,                       // 下拉：标准文本 / 特效文本
    kCtlSecShadow,                      // 分组：文本阴影（序号 8）
    kCtlShadowOn,                       // 阴影开关
    kCtlShadowDistMinus, kCtlShadowDistPlus, kCtlShadowDistVal,   // 影距（设计像素）
    kCtlShadowAngMinus, kCtlShadowAngPlus, kCtlShadowAngVal,      // 角度（度，0 右 / 90 下）
    kCtlShadowColor,                    // 阴影颜色（开调色板）
    // ---- 交互模板（kind==3）----
    kCtlWvValMinus, kCtlWvValPlus, kCtlWvVal,   // 数值（滑动条 / 计数器）
    kCtlWvIdxMinus, kCtlWvIdxPlus, kCtlWvIdx,   // 选中项（下拉 / 分段）
    kCtlWOn,                                    // 开关 / 复选框：选中
    kCtlShape,                                  // 图片/按钮：矢量形态下拉
    kCtlSecShape,                               // 分组：矢量形状（序号 12）
    kCtlAA,                                     // 专属抗锯齿（开关；图片=采样过滤，矢量=边缘羽化）
    kCtlBlur,                                   // 元件专属：模糊化渲染（开 双线性 / 关 硬像素）
    kCtlSecElem,                                // 分组：元件专属（序号 5）
    kCtlVRoundMinus, kCtlVRoundPlus, kCtlVRoundVal,   // 矢量：圆润值 %（0..100）
    kCtlVRadFollow,                                   // 矢量：圆角随放大（开关，默认关 = 放大不变圆）
    kCtlVRoundMode,                                   // 矢量：圆润方式下拉
    kCtlVStroke,                                      // 矢量：描边开关
    kCtlVStrokeWidthSys,                              // 矢量描边宽：跟随系统 / 自定义
    // 方形逐角圆润：每个角一组「- / 值 / +」（顺序 右上 右下 左下 左上），id 连成三连
    kCtlC0Minus, kCtlC0Plus, kCtlC0Val,               // 右上角
    kCtlC1Minus, kCtlC1Plus, kCtlC1Val,               // 右下角
    kCtlC2Minus, kCtlC2Plus, kCtlC2Val,               // 左下角
    kCtlC3Minus, kCtlC3Plus, kCtlC3Val,               // 左上角

    kCtlVSidesMinus, kCtlVSidesPlus, kCtlVSidesVal,   // 矢量多边形：边数（5..64）
    // 专属参数页的分组（按表里的 section 分段）：序号 13/14/15/16
    kCtlSecP0, kCtlSecP1, kCtlSecP2, kCtlSecP3,
    // 版式：左侧栏（其他页签下面）的【紧凑】【布局】+ 居中半透明布局卡
    kCtlCompact, kCtlTuneOpen, kCtlTuneClose,
    kCtlTuneCols1, kCtlTuneCols2, kCtlTuneCols3,
    kCtlTuneColMinus, kCtlTuneColPlus,
    // ---- 专属参数页（表驱动，id = kCtlParamBase + 表行下标 * 10 + 部件）----
    //   部件 0 = 减 / 1 = 数值格 / 2 = 加 / 3 = 整行（文字行、下拉行、开关行）
    kCtlParamBase = 4000,
    // 窗口按钮列表的可视化编辑（一颗按钮一行）：
    // 自定义按钮：hitId = kCtlWbBase + 该项下标 * 10 + 部件（1 名称文字输入 / 2 选 png / 3 停留色 / 5 删掉这颗 / 7 启用禁用）
    kCtlWbBase = 10000,
    // 上面的「系统预设」区（关闭 / 最小化 / 最大化，固定存在、不可删）：
    // hitId = kCtlWbPresetBase + 第几个预设 * 10 + 部件（2 选 png / 3 停留色 / 7 启用禁用）
    kCtlWbPresetBase = 10800,
    // 专属参数里的「列表型」行（选项 / 各段文字）：每一项单独一行，
    // 命中 id = kCtlListItemBase + 表行下标 * 80 + 项下标 * 2 + 部件（0 = 该项文字，1 = 该项删除「−」），
    // 追加「+」固定在 +78（同一表行内，跟着行下标走）。步长 80 = 每行最多 39 项（分段不限制段数用得上）
    kCtlListItemBase = 6000,
    // 分段/页签「各段（各页）」槽位卡片：一格 = 文字 + 底色 / 停留底色 / 文字色 / 透明度
    //   命中 id = kCtlSegSlotBase + 表行下标 * 400 + 项下标 * 10 + 部件
    //   部件：0 文字输入 / 1 底色块 / 2 停留色块 / 3 文字色块 / 4 透明度值 / 5 删除这一格
    kCtlSegSlotBase = 12000,   // 用到 20000 之前（表行 ≤ 15、项 ≤ 32）
    // 按钮（交互模板）文字行下面的「图标」行：【选…】一个入口。
    // 按钮没有分段那样的多槽位，图标写在「按钮文字」的 `图标|文本` 前半段。
    kCtlBtnIconPick = 11000,
    // 下拉弹层的选项（渲染时登记命中；hitId = kCtlDropOptBase + 选项下标，
    // 长列表可滚动，下标不再固定在 0..3）
    kCtlDropOpt0, kCtlDropOpt1, kCtlDropOpt2, kCtlDropOpt3,
    kCtlDropOptBase = 3000,             // 实际使用：弹层选项命中 = 基址 + idx
};

// 面板矩形（右侧贴页边、上下留边，宽固定 —— 渲染与命中共用一份）
// 面板矩形：宽度随「属性列数」走（1 列 = 原宽；2/3 列按每列同宽加宽），右对齐页面
Rect dropRect(const Rect& pageRect, int cols);

bool panelCovers(const Rect& pageRect, const State& st, const Vec2& m);

void renderDrop(RenderDevice* dev, WindowInstance& win, const Rect& pageRect,
                State& st, float alpha);

bool clickDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m);
bool dragDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m);
void releaseDrop(State& st);
// 专属参数数值行的值域收敛（点击 / 拖动 / 输入提交三条路的唯一实现）
float paramNumClamp(const State& st, const wctl::ParamRow& R, float v);
bool  paramIsOptionIdx(const State& st, const wctl::ParamRow& R);
float paramNumValue(const State& st, const wctl::ParamRow& R);
void  paramNumWrite(State& st, const wctl::ParamRow& R, float shown);
// 方形逐角控件 id → 角序号（0 右上 / 1 右下 / 2 左下 / 3 左上；-1 = 不是逐角控件）
int cornerOf(int ctl);

// 窗口按钮「自定义」那几颗的图标写回（唯一实现）：icon = png 路径 或 shape:xxx，
// 写进 `按钮|底|停留|图标色|png|开关` 的 png 段（形状也存这一段，画的时候先认 shape）。
void wbWriteIcon(State& st, int k, const std::string& icon);
// 只处理「下拉」相关交互：弹层开合/滚动/选项命中都在 DropdownSystem 里；
// 返回 false 表示本次没消费（面板主体滚动交系统区域滚动）。
bool wheelDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m, float delta);

} // namespace elemp
} // namespace ui
