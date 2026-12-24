#pragma once
// ============================================================
// 控件专属参数（配置表驱动，2026-11-26）
//
// 为什么有这个文件：以前 20 个控件靠 CtlDef 的 hasOn/hasVal/hasIdx/hasText
// 四个布尔位拼属性面板，等于「图片 + 按钮 + 几个开关」，控件真正独有的参数
// （下拉选项、分段段数与文字、格子行列、分割线样式）根本没有入口，只能改代码。
//
// 现在的规矩（三条，写新控件时照做）：
//   1. 一个参数只在一处声明 —— paramRows(kind) 这张表。
//      面板、绘制、存档都按同一个 id 读，禁止第二份定义。
//   2. 参数 id 稳定、永不复用、不重排；新控件只追加 id 段 + 追加一张表。
//   3. 面板禁止 if (tpl == n) 身份分支；只允许按行类型（PR_NUM/PR_DROP…）分支。
//
// 存储与语义分离：CtlParams 只存「id → 值」，不认识控件。
// ============================================================
#include <map>
#include <string>
#include <vector>
#include "../../core/Math.h"   // Color（颜色参数串的 cpu 侧表示）

namespace ui {
namespace wctl {

// 参数 id：每个区间留给一类语义，新增只往后加
enum Pid : int {
    // 状态
    P_ON        = 1,    // 选中（开关 / 复选框）
    P_VAL       = 2,    // 数值（滑条 0-100 / 计数器 / 进度 / 环形）
    P_IDX       = 3,    // 选中项（下拉 / 分段 / 页签）
    // 文字
    P_LABEL     = 10,   // 标签 / 占位文字（权威字段是元素的 text，这里是别名参数）
    P_SEG_LABELS = 11,  // 分段 / 页签：各段文字（逗号分隔）
    P_OPTS      = 12,   // 下拉：选项列表（逗号分隔）
    // 结构
    P_SEGS      = 20,   // 段数 / 页数 / 格子列数
    P_CELL_ROWS = 21,   // 格子行数
    // 外观
    P_DIV_STYLE   = 30, // 分割线：样式 0 跟随系统（g_uiCtx.splitterStyle）/ 1..5 = 内核 splitterStyle 内部编号 0..4（胶囊/细线/双线/点状/渐变）
    P_SHOW_PCT  = 31,   // 进度 / 环形：显示百分比
    P_LABEL_POS = 32,   // 开关：文字位置 0 左 / 1 右 / 2 不显示
    P_ON_POS    = 33,   // 开关：开关位置 0 右 / 1 左（开关本体强制显示，没有「不显示」档）
    P_TEXT_COLOR = 34,  // 开关：文字颜色（颜色参数串；空 = 跟随系统 text 令牌）
    P_CTL_COLOR  = 35,  // 开关：开关颜色（颜色参数串；空 = 跟随系统 toggleOn* 令牌）
    P_TEXT_FONT  = 36,  // 开关：文字字体（字体相对路径；空 = 跟随元素/系统字体）
    P_TEXT_SCALE = 37,  // 开关：文字大小（百分比 50..300，100 = 1.0 倍）
    P_DISABLED   = 38,  // 按钮：不可用状态（演示禁用态：底与字一起灰掉）
    P_BTN_COLOR  = 39,  // 按钮：按钮颜色（颜色参数串；空 = 跟随系统按钮色）
    P_TOGGLE_SIZE = 40, // 开关：按钮大小（百分比 50..200，100 = 1.0 倍，等比缩放胶囊）
    P_BTN_STYLE   = 41, // 按钮：模板（0 跟随系统 / 1 系统默认 / 2 方形 / 3 圆润）
    P_ON_SIDE     = 42, // 开关：选项位置（0 左 / 1 右，一行两个口选一个；P_ON_POS 只做旧档迁移）
    P_SW_STYLE    = 43, // 开关：模板（0 跟随系统 / 1 方形 / 2 半圆润 / 3 机械 / 4 渐变）
    P_SW_EXTRA    = 44, // 开关：图案（0 跟随系统 / 1..13 = StyleTpl 的 swExtra 图案，写在滑块上）
    P_SL_STYLE    = 45, // 滑条：模板（0 跟随系统 / 1..11 = StyleTpl 的 slider 游戏ID）
    P_SHOW_VAL    = 46, // 滑条：显示值（0 不显示 / 1 百分比「当前/最大」/ 2 数值）
    P_VAL_FMT     = 47, // 滑条：数值格式（0 数值 / 1 百分比）
    P_SL_KNOB     = 48, // 滑条：滑块大小（百分比 50..300，100 = 1.0 倍；只缩放中间那个手柄，槽不动）
    P_SL_MIN      = 49, // 滑条：最小值（显示值下限，默认 0）
    P_SL_MAX      = 50, // 滑条：最大值（显示值上限，默认 100）
    P_SL_VALPOS   = 51, // 滑条：显示值位置（0 文本|滑动条 / 1 滑动条|文本）
    P_SL_GAP      = 52, // 滑条：显示值与滑动条的间隔（块宽百分比 0..60，默认 0 = 紧贴）
    P_SEL_TEXT    = 53, // 下拉按钮：选中项（直接填具体选项值，按选项表精确匹配；不再用步进器）
    P_DD_STYLE    = 54, // 下拉按钮：风格（0 跟随系统 / 1 系统默认 / 2 圆角胶囊 / 3 空心描边）
    P_SEG_VIS     = 55, // 分段按钮：显示段数（滑动条模式；0 = 全部显示，2.. 段数 = 只露这么多、其余滚动）
    P_TAB_GAP     = 56, // 分段/页签：间隔（相邻格/片之间的缝，设计像素 0..320，分段默认 0 / 页签默认 2）
    P_UNDERLINE   = 57, // 文本按钮：是否显示下划线（0/1）
    P_HOVER_COLOR = 58, // 停留：按钮底色（悬停时的填充/片底色）
    P_HOVER_TEXT  = 59, // 停留：文字颜色（悬停时的字色）
    P_SEL_BG      = 60, // 选中/开启：底色
    P_SEL_TEXT_COLOR = 61, // 选中/开启：文字颜色
    P_HOVER_SEL_BG = 62, // 停留 + 选中/开启：底色（鼠标压在已选中格上）
    P_HOVER_SEL_TEXT = 63, // 停留 + 选中/开启：文字颜色
    // ---- 交互控件的通用配色（开关 / 滑动条 / 复选框；空 = 跟随系统主题）----
    P_OFF_BG      = 64, // 常态（关闭 / 未选中）底色
    P_TRACK_COLOR = 65, // 滑动条：轨道颜色
    P_FILL_COLOR  = 66, // 滑动条：填充颜色
    P_KNOB_COLOR  = 67, // 滑块（手柄）颜色：滑动条手柄、开关滑块
    P_TICK_COLOR  = 68, // 复选框：勾的颜色
    // ---- 圆润（圆角）参数：按钮/文本按钮/下拉按钮/分段/页签共用 ----
    P_ROUND_MODE  = 69, // 圆润模式 0 跟随系统（默认）/ 1 等比例圆润 / 2 拉伸圆润
    P_ROUND       = 70, // 圆润值（设计像素 0..64；0 = 不指定，用主题）
    P_RING_W      = 71, // 环形进度：环宽（设计像素 0..40；0 = 跟随系统）
    P_TXT_POS     = 72, // 进度条：文字位置 0 左 / 1 右 / 2 居中（居中 = 文字按钮跟在填充头）
    P_SHOW_ALPHA  = 73, // 颜色值文本：是否显示透明度（1 = 显示 A / 0 = 只显示 RGB；全局显示偏好）
    P_COLOR_FMT   = 74, // 颜色值文本：写法（0 = #RRGGBB(AA) / 1 = (R,G,B(,A))；全局显示偏好）
    P_WB_BTNS     = 75, // 窗口按钮：按钮列表，每项 `名称|底|停留|图标色|png|启用`（名称 关闭/最小化/最大化 或自定义）
    P_SB_DIR      = 76, // 滚轮容器：滚动方向 0 竖向 / 1 横向 / 2 不限制（两条都出）
    P_SB_BAR      = 77, // 滚轮容器：滚动条绘制 0 跟随系统 / 1.. = 各画法（逐条往下加）
    P_SB_W        = 78, // 沙盘：世界宽（设计像素；0 = 无限，>1 = 设定值）
    P_SB_H        = 79, // 沙盘：世界高（设计像素；0 = 无限，>1 = 设定值）
    // ---- 分割线（CTL_DIVIDER）= 二分容器（两个槽 + 中间一条缝）----
    P_DIV_DIR     = 80, // 方向 0 左右（竖线分左右）/ 1 上下（横线分上下）；旧档「0 跟随 / 1 水平 / 2 垂直」读档时折算
    // 槽绑定（0 = 不绑定）：存被绑子级的元素 id。绑定 = 该元素是分割线的子级 + 这里点明它填哪个槽；
    // 位置/尺寸由分割线算（resolveSplitContainerChild 按 id 定槽），几何单源，无反馈环。
    P_DIV_BIND    = 81, // 槽 0（左/上）绑定的元素 id（0 = 不绑定）
    P_DIV_BIND2   = 82, // 槽 1（右/下）绑定的元素 id（0 = 不绑定）
    // ---- 格子（CTL_CELLS）= 背景板网格：格子宽高固定像素、间隔/圆润/数量/颜色 ----
    P_CELL_SIZE   = 83, // 格子宽（设计像素，固定大小可微调）
    P_CELL_GAP    = 84, // 格子间隔（格与格之间的缝，设计像素 0..320）
    P_CELL_SQUARE = 85, // 已废弃（格子宽高独立，不再强制正方形）
    P_CELL_BASE   = 86, // 已废弃（不再有基准轴）
    P_CELL_ROUND  = 87, // 格子圆润（设计像素 0..64；0 = 跟随系统）
    P_CELL_COUNT  = 88, // 格子数量（0 = 自动填满；>0 = 总数，元素高自动调整完整显示）
    P_CELL_COLOR  = 89, // 格子颜色（颜色参数串；空 = 黑色）
    P_CELL_H      = 90, // 格子高（设计像素，固定大小可微调）
    // ---- 折叠卡片（CTL_FOLD）----
    P_FOLD_OPEN   = 91, // 默认展开（1 展开 / 0 折叠）：折叠时内容区不画、只留标题条
    P_FOLD_HEAD   = 92, // 标题条高（设计像素 24..96，默认 34；折叠时整卡收成这一条）
    P_FOLD_MARK   = 93, // 折叠三角位置 0 右（默认）/ 1 左
    P_FOLD_CARD   = 94, // 卡片底色（颜色参数串；空 = 主题 surfaceCard）
    P_FOLD_HEADBG = 95, // 标题条底色（空 = 卡片底再浮起一档 surfaceCardHover）
    P_FOLD_BODY   = 96, // 内容区底色（空 = 卡片底同色）
    P_FOLD_MARKC  = 97, // 折叠三角颜色（空 = 主题强调色）
    P_SEG_IGAP    = 98, // 分段/页签：一格内「图标 ↔ 文本」的间隔（设计像素 0..64，默认 0）
    P_TEXT_ALPHA  = 99, // 文字透明度（0..100；只作用在文字/图标，和整块/格底色分家）
    P_ICON_POS    = 100, // 图标位置 0 左（默认）/ 1 右 / 2 上 / 3 下
    P_SEG_MODE    = 101, // 内容模式 0 混合（图标+文本）/ 1 只文本 / 2 只图标
    P_SEG_XOFF    = 102, // 内容左右偏移（设计像素 -200..200，正值往右）
    // ---- 超级按钮（CTL_SUPER_BTN）：按钮的交互 + 元件的内容 ----
    P_SUP_IMG     = 103, // 内容图（png 相对路径 或 `shape:xxx` 矢量；空 = 未选）
    P_SUP_FIT     = 104, // 图片填充 0 适应（等比留白）/ 1 铺满（等比裁切）/ 2 拉伸铺满
    P_SUP_PAD     = 105, // 内容内边距（短边百分比 0..40，默认 6）
    // 超级按钮 = 三层内容（主图 / 副图 / 文本），每层自己的锚点、大小、偏移、透明度、停留色
    P_SUP_ANCH    = 106, // 主图锚点（九宫格 0..8，默认 4 中）
    P_SUP_SIZE    = 107, // 主图大小（相对内容框的百分比 5..200，默认 100）
    P_SUP_DX      = 108, // 主图左右偏移（短边百分比 -100..100）
    P_SUP_DY      = 109, // 主图上下偏移（短边百分比）
    P_SUP_ALPHA   = 110, // 主图透明度 0..100（默认 100）
    P_SUP2_IMG    = 111, // 副图（png / shape:xxx；空 = 不画）
    P_SUP2_FIT    = 112, // 副图填充 0 适应（默认）/ 1 铺满 / 2 拉伸
    P_SUP2_ANCH   = 113, // 副图锚点（默认 4 中）
    P_SUP2_SIZE   = 114, // 副图大小%（默认 40）
    P_SUP2_DX     = 115,
    P_SUP2_DY     = 116,
    P_SUP2_ALPHA  = 117,
    P_SUP2_TINT   = 118, // 副图常态乘色
    P_SUP2_HOVER  = 119, // 副图停留乘色
    P_SUP_TEXT    = 120, // 文本内容
    P_SUP_TANCH   = 121, // 文本锚点（默认 7 下中）
    P_SUP_TDX     = 122,
    P_SUP_TDY     = 123,
    P_SUP_TSIZE   = 124, // 文本大小（短边百分比 4..100，默认 18）
    P_SUP_TALPHA  = 125,
    P_SUP_TCOLOR  = 126, // 文本常态色
    P_SUP_THOVER  = 127, // 文本停留色
    P_SUP_TINT    = 128, // 主图常态乘色（底图形状的色；没设 = 白 = 不动原色）
    // 超级按钮的文本层：与「文本」元素同一套（字体 / 对齐 / 阴影 / 描边），颜色另见 tcolor / thover
    P_SUP_TALIGN  = 129, // 文本水平对齐 0 左 / 1 中 / 2 右（默认 1）
    P_SUP_TSHADOW = 130, // 文本阴影开关（0 关 / 1 开）
    P_SUP_TSHDIST = 131, // 阴影距离（短边百分比 0..20，默认 2）
    P_SUP_TSHANG  = 132, // 阴影角度（0 右 / 90 下，默认 90）
    P_SUP_TSHCOLOR = 133,// 阴影颜色（没设 = 黑）
    P_SUP_TSTROKE = 134, // 描边粗细（短边百分比 0..10，默认 0 = 不描边）
    P_SUP_TSTROKEC = 135,// 描边颜色（没设 = 黑）
    // 第四层：数量 / 数值（金币 1000、钻石 10000 这种）——固定右中、右对齐，只给大小/偏移/色
    P_SUP_NUM     = 136, // 数量内容（纯文本，如 1000、10000）
    P_SUP_NSIZE   = 137, // 数量大小（短边百分比 4..100，默认 22）
    P_SUP_NDX     = 138, // 数量左右偏移（短边百分比 -100..100，默认 -10 = 往左收一点，不贴右边缘）
    P_SUP_NDY     = 139, // 数量上下偏移（短边百分比）
    P_SUP_NALPHA  = 140, // 数量透明度 0..100（默认 100）
    P_SUP_NCOLOR  = 141, // 数量常态色
    P_SUP_NHOVER  = 142, // 数量停留色
    // ---- 分段 / 页签：颜色编辑模式 + 集体透明度（2026-12-06）----
    P_SEG_COLOR_MODE = 143, // 0 = 集体编辑（四色 + 透明度一次管全部段）/ 1 = 每段专属（段卡片里逐段设色）
    P_SEG_ALPHA_ALL  = 144, // 集体透明度 0..100（默认 100；集体模式下替代每格自己的透明度）
    // ---- 滚轮容器外观（2026-12-24）----
    P_SB_SHOW = 145   // 0 底+描边（默认）/ 1 仅描边 / 2 仅底 / 3 都隐藏
};

// 参数袋（稀疏存储：没设过的 id = 用表里的默认值）
struct CtlParams {
    std::map<int, float> nums;
    std::map<int, std::string> strs;

    float num(int id, float def) const {
        auto it = nums.find(id);
        return (it == nums.end()) ? def : it->second;
    }
    void setNum(int id, float v) { nums[id] = v; }
    const std::string* str(int id) const {
        auto it = strs.find(id);
        return (it == strs.end()) ? nullptr : &it->second;
    }
    void setStr(int id, const std::string& v) { strs[id] = v; }
    void eraseStr(int id) { strs.erase(id); }
};

// 行类型：面板按这个分支渲染，不按控件身份分支
enum PRowType : int {
    PR_NUM    = 0,   // 数值（− 值 ＋）
    PR_DROP   = 1,   // 下拉（选项表，点行 = 下一个）
    PR_TEXT   = 2,   // 单行文字（逗号分隔的列表也用这个）
    PR_TOGGLE = 3,   // 开关
    PR_COLOR  = 4,   // 颜色（色块 + 系统调色板；值存 strs 里的颜色参数串）
    PR_FONT   = 5,   // 字体（下拉；值存 strs 里的字体相对路径，空 = 跟随）
    PR_OPT2   = 6,   // 两选（一行里并排两个「口」，点哪个选哪个；值 = 行里的 mn / mx）
    PR_BIND   = 7,   // 绑定（下拉；选项 = 本画板元素 + 首项「不绑定」，清单由模组页每帧灌）
    PR_IMAGE  = 8    // 图片 / 矢量图（左预览 + 右边【选…】开图标悬浮窗；值存 strs 里的路径或 shape:xxx）
};

struct ParamRow {
    const char* label;        // 行标签
    int   id;                 // 参数 id（Pid）
    int   type;               // PRowType
    float mn, mx, step;       // PR_NUM 的范围与步长（step<=0 视为 1）
    int   optN;               // PR_DROP 选项数
    const char* const* opts;  // PR_DROP 选项表
    int   section;            // 0 基础 / 1 结构 / 2 外观（面板分组用）
    float def;                // PR_NUM 默认值（没设过时显示/步进的起点；聚合初始化省略 = 0）
};

// 该控件有没有专属参数（0 = 没有，专属页显示「此控件没有专属参数」）
int paramRowCount(int kind);
const ParamRow* paramRows(int kind);

// 分组名（数据驱动）：参数表可在 params.<种类> 里写 secs = { "主图", "副图", … }（最多 4 段）。
// 没写 = 回落通用三段「参数 / 结构 / 外观」。返回 nullptr = 该段没有自定义名。
const char* paramSectionName(int kind, int sec);

// ---- 参数行表（阶段 4b）：controls.lua 的 params 段 → 内存行表，paramRows 的唯一来源 ----
// 返回 0 / nullptr = 该类在数据里没写参数行（种类表漏项 / Lua 加载失败），面板显示「没有专属参数」。
// 行内 const char* 指向镜像自己的常驻存储，生命周期 = 进程。
int luaParamRowCount(int kind);
const ParamRow* luaParamRows(int kind);

// 选项组桥接：数据行写 opts = "@组键" 时，C++ 按组键取单源文案。
// 只用于「与游戏 ID 绑定的样式 / 图案选项」（文案真源在 StyleTpl.h）；
// 纯展示的本地选项直接写在 Lua 数组里，不走这里。返回 nullptr = 未知组键。
const char* const* optionGroup(const char* key, int& count);

// 参数键 ↔ Pid 双向桥接（页面表 params 袋读写用；键表在 ControlMeta_Lua.cpp 的 kPidBridge）。
// pid 从 1 起，0 = 未知键；空串 = 该 Pid 还没有登记键。
int         paramPidByKey(const std::string& key);
const char* paramKeyByPid(int pid);

// 逗号 / 顿号分隔 ↔ 列表（分段文字、下拉选项共用一份解析）
// keepEmpty = 位置保留模式：空槽不丢弃（分段/页签「各段文字」按槽位对齐，空槽 = 该段回落默认文字）。
void splitList(const std::string& s, std::vector<std::string>& out, bool keepEmpty = false);
std::string joinList(const std::vector<std::string>& v);

// 单分隔符切分（槽位字段用：`文字|底|停留|字色|透明度`）：
// 全角「｜」先归一到 '|'，keepEmpty = 位置保留（字段空着也要占位）。
void splitDelim(const std::string& s, char delim, std::vector<std::string>& out,
                bool keepEmpty = true);

// ---- 分段 / 页签一格的字段（唯一编解码，绘制 / 面板 / 调色板回写三处共用）----
//   v2（末尾带 `@2` 标记）：图标|文本|常态底|停留底|选中底|文字色|透明度
//   老档（没有 @2，5 段）：文本|底|停留|文字色|透明度
//      → 图标空、常态底 = 底、选中底 = 底（老档的「底」同时当常态和选中用，观感不变）
// 「图标」= png 相对路径（assets/images/... 或用户素材库路径）或内置图标键（ball/close/pin/lock…），
//   空 = 这一段没有图标；「文本」可以空（只画图标）。
const int kSegFieldN = 7;      // 图标 0 / 文本 1 / 常态 2 / 停留 3 / 选中 4 / 字色 5 / 透明度 6
void        segSlotParse(const std::string& slot, std::vector<std::string>& f);
std::string segSlotJoin(const std::vector<std::string>& f);

// ---- 颜色参数串（配置表里 PR_COLOR 行的唯一编解码，面板写 / 绘制读都走这两条）----
// 写法：令牌 "t:<1 基色项下标>"（跟随主题，主题换了色跟着换）；裸色 "c:<r>,<g>,<b>"（0..1）。
// 读：token>0 = 令牌（调用方用 ColorItemValue(token-1) 现查）；token=0 = 裸色 rgb。
// 没有值 = 没设过（调用方用系统默认色）。
std::string colorParamWrite(const Color& c, int token);
bool colorParamRead(const std::string* s, int& token, Color& rgb);

} // namespace wctl
} // namespace ui
