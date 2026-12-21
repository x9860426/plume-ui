#pragma once
// ============================================================
// 字体标记（行内标签 → 逐段变色 / 加粗 / 下划线 / 闪烁）—— 2026-12-14 新增
//
// 归属：**UI 引擎层**（`src/ui/TextTag.*`，编进 `ui_engine`，与 FloatText 同层）。
// 不写进 app / game：这是「把一段带标签的文字画出来」的通用能力，任何页面、
// 悬浮式文本、浮层提示都用同一份；宿主只调 API，模块自己解析与绘制。
//
// 为什么要有它：引擎现有的文字原语一次只能给一种颜色
//   （`ui/Element.h` 的 drawText / `ui/win/WinControls.h` 的 drawTextScaled），
// 一行里想「前半句红、后半句黄加粗」，业务就得自己切字符串、自己量宽、自己排 x
// ——谁用谁重写一遍，就是第二套。这里收成一份。
//
// 标签写法（用户 2026-12-14 定稿，比早期 txt 简化：关标签用 [/x]、颜色序列用 > 连）：
//   [R] [G] [B] [N] [Y] [P] [K] [O]   红 绿 蓝 默认(base) 黄 紫 黑 橙
//   [(255,128,0)]                     自定义 RGB，0..255（与设置页颜色框同一写法）
//   [#5] [#强调色]                     **精确取系统配色**：编号或名字，见下
//   [f=24]                            这段字号 24（逻辑像素，绝对）
//   [f+4] [f-4]                       相对整行字号加减（行内重点用小字/大字最好用这个）
//   [f]                               这段回到整行字号（等于「取消字号覆盖」）
//   [k=2]                             这段的字间距：每个字之间再多留 2 逻辑像素（可为负，负数收紧）
//   [k+2] [k-2]                       在当前字距上加减（可叠加，写成一次绝对值也行）
//   [k]                               这段回到正常字距（0）
//   ※ 字距按「字号」夹取：最紧 -0.5 个字号（再紧字就叠在一起）、最松 3 个字号，
//     且随系统缩放一起放大 —— 写 2 就是 2 个逻辑像素，不是屏幕像素。
//   [b] … [/b]                        加粗开 / 关
//   [u] … [/u]                        下划线开 / 关
//   [s]                               闪：本色 ↔ 全透明，各 0.25 秒
//   [s=0.4]                           闪，每拍 0.4 秒
//   [s=0.4,R>G>B]                     顺色闪：红 0.4 → 透明 → 绿 0.4 → 透明 → 蓝 0.4 → 透明 → 循环
//   [s=0.4,#5>#7]                     顺色闪也可以用系统配色项
//   [/s]                              关闪烁
//   [no]                              全清：回默认色、不加粗、不下划线、不闪
// 认不出的标签按原样显示（打错一个字母不会静默改颜色，肉眼就能看见）。
//
// 【系统配色项 `[#…]`】编号与名字都来自引擎唯一一份色项表 `ui/ThemeItems.h`：
//   · 编号 = 主题工作室「主题色 → 详细」色块列表的顺序，从 1 数（`[#1]` = 背景色1，
//     `[#7]` = 强调色，`[#35]` = 菜单背景…）；与颜色参数串 `t:<n>` 是同一套编号；
//   · 名字 = 那张表里的显示名，一模一样（`[#文字色]` `[#强调色]` `[#按钮文字]`）；
//   · 取值是**每帧现查当前主题**：切主题后同一段文字自动变成新主题的色，不用改代码；
//   · 编号/名字对不上 → 按「认不出的标签」原样显示，不会悄悄用一个别的颜色。
//
// 单源契约（铁律）：
//   · 量宽只调 `wctl::measureTextScaled`、绘制只调 `wctl::drawTextScaled`、
//     字号换算只调 `wctl::textScaleOf` —— 不在这里再写第二套比例；
//   · 闪烁不挂定时器、不存起始时刻：每帧拿 `ui::nowSec()` 算「当前第几色 / 是不是透明拍」，
//     模块里没有第二个计时源；
//   · 颜色不写死在业务里：没写颜色的字用调用方给的 base（通常是主题文字色）。
//
// Lua 同一条规则：脚本里写的也是同一串标签，例如
//   `ui.floatText("[R][s]血量不足")`、`ui.toast("[G]保存成功")` —— 解析在 C++ 这一份。
// ============================================================
#include "../core/Math.h"
#include "Font.h"

#include <string>
#include <vector>

namespace ui {

// 一段同款式的文字（解析产物；换颜色/粗细/下划线/闪烁/字号就切一段）
struct TagRun {
    std::string text;                  // 这段的字（标签已去掉）
    Color color;                       // 这段的颜色（alpha 已乘调用方给的整体透明度）
    bool  bold = false;
    bool  underline = false;
    std::vector<Color> blinkColors;    // 非空 = 这段在闪：按序显示 + 每色后面插一拍透明
    float blinkSec = 0.0f;             // 每拍时长（秒）
    // 字号（逻辑像素）：pxAbs > 0 = 这段用绝对字号；否则 = 整行 px + pxDelta（默认 0 = 与整行同号）
    float pxAbs   = 0.0f;
    float pxDelta = 0.0f;
    // 字间距（逻辑像素，每两个字之间额外留的距；0 = 正常，负数收紧）
    float gapPx   = 0.0f;
};

// 一段的实际字号（绘制/量宽/下划线共用这一处换算，别再各算一份）
float tagRunPx(const TagRun& run, float basePx);

// 一行解析结果
struct TagLine {
    std::vector<TagRun> runs;
};

// 解析：带标签文本 → 段表。base = 没写颜色时的默认色（`[N]` 也是它）；
// alpha 是整行统一透明度（会乘进每一段的 alpha）。
TagLine tagParse(const char* tagged, const Color& base, float alpha = 1.0f);

// 去掉标签的纯文字（日志 / 截断 / 外部量宽用；与解析同一套规则，不另写一份）
std::string tagStrip(const char* tagged);

// 整行宽（逻辑像素，与 drawTextScaled 同口径）
float tagMeasure(Font* f, const TagLine& line, float px);
// 整行里最大的那个字号（宿主按它给胶囊/行框留高度，不然 [f+8] 会把字顶出胶囊）
float tagMaxPx(const TagLine& line, float px);

// 画：box 是整行的框（垂直居中，与 drawTextScaled 一致），从 box.pos.x 起逐段排；
// 闪烁相位按 ui::nowSec() 算，不留状态。box.size.x 只用作右边界参考，不参与裁字。
void tagDraw(RenderDevice* dev, Font* f, const TagLine& line, const Rect& box, float px);

// ---- 一站式（业务最常用的三条：量宽 / 画 / 去标签）----
// align：0=左 1=中 2=右（相对 box.size.x 居中/靠右；box.size.x<=0 视为不约束）
float markMeasure(Font* f, const char* tagged, float px);
// 整行里最大的字号（= max(px, 各段字号)）：给它留高度的宿主用（浮层提示/悬浮式文本的胶囊）
float markMaxPx(const char* tagged, float px);
void  markText(RenderDevice* dev, Font* f, const char* tagged, const Rect& box,
               float px, const Color& base, int align = 0, float alpha = 1.0f);
std::string markStrip(const char* tagged);

} // namespace ui
