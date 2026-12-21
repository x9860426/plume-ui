// AI生成
// 字体标记离线自测（不开窗口）：只验证「标签解析 + 去标签」这一层，
// 量宽/绘制需要真实 Font 与设备，留给肉眼验收（宿主 AppWindow 两条通路）。
// 运行方式：在 build 根目录下 .\tests\texttag_test.exe
// P1-B 换成熟生态：expect() 手写计数换 doctest（deps/doctest/doctest.h；原用例名保留为 INFO 消息）
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "../src/ui/TextTag.h"
#include "../src/ui/ThemeItems.h"   // 色项表（[#n] 的唯一数据源，自测要核对编号）

#include <cstdio>
#include <string>
#include <vector>

using namespace ui;

namespace {

// 原 expect(用例名, 条件, 详情)：转成 doctest 断言（INFO 带用例名+详情；CHECK 失败不中断继续跑）
#define expect(what, ok, detail) do { INFO((what) << " " << (detail)); const bool _ok_ = (ok); CHECK(_ok_); } while (0)

bool nearEq(const Color& c, const Color& b) {
    return c.r == b.r && c.g == b.g && c.b == b.b && c.a == b.a;
}

// 段表 → 「颜色/粗细/下划线/闪烁条数」的可读串，便于日志核对
std::string dump(const TagLine& line) {
    std::string s;
    for (const TagRun& r : line.runs) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "{'%s' rgb=%.3f,%.3f,%.3f a=%.2f bold=%d ul=%d blink=%zu@%.2fs px=%.1f+%.1f gap=%.1f} ",
                      r.text.c_str(), r.color.r, r.color.g, r.color.b, r.color.a,
                      r.bold ? 1 : 0, r.underline ? 1 : 0, r.blinkColors.size(), r.blinkSec,
                      r.pxAbs, r.pxDelta, r.gapPx);
        s += buf;
    }
    return s;
}

} // namespace

TEST_CASE("texttag: 标签解析与去标签") {
    const Color base = Color::rgb(220, 225, 235);

    // 1. 纯文字：一段、默认色、无样式
    {
        const TagLine l = tagParse(u8"普通文字", base);
        expect(u8"纯文字=1段", l.runs.size() == 1 && l.runs[0].text == u8"普通文字" &&
               nearEq(l.runs[0].color, base) && !l.runs[0].bold, dump(l));
    }

    // 2. 颜色 + 加粗开 / 关：样式变了就切段
    {
        const TagLine l = tagParse(u8"[R]红[b]字[/b]尾", base);
        expect(u8"[R][b]切3段", l.runs.size() == 3, dump(l));
        expect(u8"[R]是红", nearEq(l.runs[0].color, Color::Red()), dump(l));
        expect(u8"[b]只影响中段", !l.runs[0].bold && l.runs[1].bold && !l.runs[2].bold, dump(l));
        expect(u8"去标签=红字尾", tagStrip(u8"[R]红[b]字[/b]尾") == u8"红字尾",
               tagStrip(u8"[R]红[b]字[/b]尾"));
    }

    // 3. 下划线 + 复位 [no]
    {
        const TagLine l = tagParse(u8"[u]下[/u][R]红[no]常", base);
        expect(u8"[u]开+[/u]关", l.runs[0].underline && !l.runs[2].underline, dump(l));
        expect(u8"[no]回默认色", nearEq(l.runs[2].color, base) && !l.runs[2].bold, dump(l));
    }

    // 4. 自定义 RGB
    {
        const TagLine l = tagParse(u8"[(255,128,0)]橙", base);
        expect(u8"RGB 角标", l.runs.size() == 1 &&
               nearEq(l.runs[0].color, Color::rgb(255, 128, 0)), dump(l));
    }

    // 5. 闪烁：默认 / 自定义间隔 / 顺色序列 / 关
    {
        const TagLine a = tagParse(u8"[s]闪", base);
        expect(u8"[s] 默认0.25s + 本色", a.runs.size() == 1 && a.runs[0].blinkSec == 0.25f &&
               a.runs[0].blinkColors.size() == 1, dump(a));
        const TagLine b = tagParse(u8"[s=0.4]闪", base);
        expect(u8"[s=0.4] 间隔0.4", b.runs.size() == 1 && b.runs[0].blinkSec == 0.4f, dump(b));
        const TagLine c = tagParse(u8"[s=0.4,R>G>B]闪", base);
        expect(u8"[s=0.4,R>G>B] 三色", c.runs.size() == 1 && c.runs[0].blinkColors.size() == 3 &&
               nearEq(c.runs[0].blinkColors[1], Color::Green()), dump(c));
        const TagLine d = tagParse(u8"[s][/s]静", base);
        expect(u8"[/s] 关闪烁", d.runs.size() == 1 && d.runs[0].blinkColors.empty(), dump(d));
    }

    // 6. 认不出的标签原样显示（打错字母不静默改色）
    {
        const TagLine l = tagParse(u8"[q]文字", base);
        expect(u8"未知标签原样", tagStrip(u8"[q]文字") == u8"[q]文字", tagStrip(u8"[q]文字"));
        const TagLine m = tagParse(u8"[s>>no]旧写法", base);
        expect(u8"旧写法原样", tagStrip(u8"[s>>no]旧写法") == u8"[s>>no]旧写法",
               tagStrip(u8"[s>>no]旧写法"));
    }

    // 7. 未闭合：'[' 当普通字，不吞后面的内容
    {
        expect(u8"未闭合保留", tagStrip(u8"abc[def") == u8"abc[def", tagStrip(u8"abc[def"));
        expect(u8"空标签保留", tagStrip(u8"a[]b") == u8"a[]b", tagStrip(u8"a[]b"));
    }

    // 8. 整行统一透明度：alpha 乘进每段与闪烁色
    {
        const TagLine l = tagParse(u8"[R][s=0.3,R>G]半透", base, 0.5f);
        bool ok = l.runs.size() == 1 && l.runs[0].color.a == 0.5f;
        for (const Color& c : l.runs[0].blinkColors) ok = ok && c.a == 0.5f;
        expect(u8"alpha 0.5 落到段与闪烁色", ok, dump(l));
    }

    // 9. 系统配色项 [#n] / [#名字]：取的是引擎色项表现值（与 ColorItemValue 同一份）
    {
        expect(u8"色项表 55 项", theme::colorItemCount() == 55,
               "count=" + std::to_string(theme::colorItemCount()));
        const TagLine byNum = tagParse(u8"[#7]强调", base);
        expect(u8"[#7] = 强调色", byNum.runs.size() == 1 &&
               nearEq(byNum.runs[0].color, theme::colorItemValue(6)), dump(byNum));
        const TagLine byName = tagParse(u8"[#强调色]名字", base);
        expect(u8"[#强调色] 同色", byName.runs.size() == 1 &&
               nearEq(byName.runs[0].color, theme::colorItemValue(6)), dump(byName));
        const TagLine byText = tagParse(u8"[#文字色]字", base);
        expect(u8"[#文字色] = text 项", byText.runs.size() == 1 &&
               nearEq(byText.runs[0].color, theme::colorItemValue(theme::colorItemFind(u8"文字色"))),
               dump(byText));
        // 越界编号 / 不存在名字 → 认不出（原样显示），不悄悄换色
        expect(u8"[#0] 原样", tagStrip(u8"[#0]零") == u8"[#0]零", tagStrip(u8"[#0]零"));
        expect(u8"[#99] 原样", tagStrip(u8"[#99]越界") == u8"[#99]越界", tagStrip(u8"[#99]越界"));
        expect(u8"[#没这个色] 原样", tagStrip(u8"[#没这个色]x") == u8"[#没这个色]x",
               tagStrip(u8"[#没这个色]x"));
        // 闪烁序列里也能写色项
        const TagLine blink = tagParse(u8"[s=0.4,#7>#1]闪", base);
        expect(u8"[s=..#7>#1] 两色", blink.runs.size() == 1 &&
               blink.runs[0].blinkColors.size() == 2 &&
               nearEq(blink.runs[0].blinkColors[0], theme::colorItemValue(6)), dump(blink));
        // 色项色随 alpha 一起缩
        const TagLine half = tagParse(u8"[#7]半", base, 0.5f);
        expect(u8"色项 alpha 0.5", half.runs.size() == 1 && half.runs[0].color.a == 0.5f, dump(half));
    }

    // 10. 字号：绝对 / 相对 / 复位；tagRunPx 是量宽与绘制的同一处换算
    {
        const TagLine a = tagParse(u8"[f=30]大", base);
        expect(u8"[f=30] 绝对字号", a.runs.size() == 1 && a.runs[0].pxAbs == 30.0f &&
               tagRunPx(a.runs[0], 20.0f) == 30.0f, dump(a));
        const TagLine b = tagParse(u8"[f+6]大", base);
        expect(u8"[f+6] 相对 +6", b.runs.size() == 1 && b.runs[0].pxAbs == 0.0f &&
               b.runs[0].pxDelta == 6.0f && tagRunPx(b.runs[0], 20.0f) == 26.0f, dump(b));
        const TagLine c = tagParse(u8"[f-5]小", base);
        expect(u8"[f-5] 相对 -5", c.runs.size() == 1 && tagRunPx(c.runs[0], 20.0f) == 15.0f, dump(c));
        const TagLine d = tagParse(u8"[f=30]大[f]常", base);
        expect(u8"[f] 复位成两段", d.runs.size() == 2 &&
               tagRunPx(d.runs[0], 20.0f) == 30.0f && tagRunPx(d.runs[1], 20.0f) == 20.0f, dump(d));
        // 越界 / 写错 → 原样显示
        expect(u8"[f=2] 原样(太小)", tagStrip(u8"[f=2]x") == u8"[f=2]x", tagStrip(u8"[f=2]x"));
        expect(u8"[f=999] 原样(太大)", tagStrip(u8"[f=999]x") == u8"[f=999]x", tagStrip(u8"[f=999]x"));
        expect(u8"[fx] 原样", tagStrip(u8"[fx]x") == u8"[fx]x", tagStrip(u8"[fx]x"));
        // 字号与颜色/加粗同段共存（切段按样式变化，不重复切）
        const TagLine e = tagParse(u8"[#7][f+4][b]重点[/b][f]普通", base);
        expect(u8"色+号+粗 组合", e.runs.size() == 2 &&
               tagRunPx(e.runs[0], 12.5f) == 16.5f && e.runs[0].bold &&
               nearEq(e.runs[0].color, theme::colorItemValue(6)) &&
               tagRunPx(e.runs[1], 12.5f) == 12.5f && !e.runs[1].bold, dump(e));
        // 下限保护：相对减到负数也被夹到最小字号
        const TagLine g = tagParse(u8"[f-100]x", base);
        expect(u8"字号夹到下限", g.runs.size() == 1 && tagRunPx(g.runs[0], 20.0f) == 6.0f, dump(g));
    }

    // 11. 字间距：绝对 / 加减 / 叠加 / 复位 / 越界原样
    {
        const TagLine a = tagParse(u8"[k=2]宽", base);
        expect(u8"[k=2] 绝对字距", a.runs.size() == 1 && a.runs[0].gapPx == 2.0f, dump(a));
        const TagLine b = tagParse(u8"[k+1]宽", base);
        expect(u8"[k+1] 相对 +1", b.runs.size() == 1 && b.runs[0].gapPx == 1.0f, dump(b));
        const TagLine c = tagParse(u8"[k-0.5]紧", base);
        expect(u8"[k-0.5] 收紧 0.5", c.runs.size() == 1 && c.runs[0].gapPx == -0.5f, dump(c));
        const TagLine d = tagParse(u8"[k+2][k+1]叠", base);
        expect(u8"[k+2][k+1] 叠加=3", d.runs.size() == 1 && d.runs[0].gapPx == 3.0f, dump(d));
        const TagLine e = tagParse(u8"[k=2]宽[k]常", base);
        expect(u8"[k] 复位成两段", e.runs.size() == 2 && e.runs[0].gapPx == 2.0f &&
               e.runs[1].gapPx == 0.0f, dump(e));
        expect(u8"[k=999] 原样(手滑)", tagStrip(u8"[k=999]x") == u8"[k=999]x", tagStrip(u8"[k=999]x"));
        expect(u8"[kx] 原样", tagStrip(u8"[kx]x") == u8"[kx]x", tagStrip(u8"[kx]x"));
        // [no] 把字距一起清掉（与颜色/粗细/下划线/字号同一条全清规则）
        const TagLine g = tagParse(u8"[k=3][no]x", base);
        expect(u8"[no] 清字距", g.runs.size() == 1 && g.runs[0].gapPx == 0.0f, dump(g));
        // 字号 + 字距 + 加粗 + 颜色 同段共存
        const TagLine h = tagParse(u8"[#7][f+6][k+1][b]重点[/b]", base);
        expect(u8"色+号+距+粗 组合", h.runs.size() == 1 && h.runs[0].gapPx == 1.0f &&
               tagRunPx(h.runs[0], 12.5f) == 18.5f && h.runs[0].bold &&
               nearEq(h.runs[0].color, theme::colorItemValue(6)), dump(h));
    }

    // 结果统计/退出码由 doctest 输出（=== result: N passed, M failed ===）
}
