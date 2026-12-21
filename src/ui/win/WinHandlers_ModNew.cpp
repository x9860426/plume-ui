// 「新建」浮窗（handler_mod_new）——模组页每区横栏【+】打开
//
// 2026-11-21 用户口径：
//   「+ 按下打开悬浮窗：要求用户新建：设置、AI、文件管理编辑」
//   「按下 + 选择以后：那区域：【文本】」—— 选中即把条目（文本块）加回那一列，
//   本浮窗随即收起；条目本身还没接实际内容（编辑器/AI 未存在）。
//
// 风格与模组页同一套（暗色透明、半脱离引擎构件）：整窗黑 40% 圆角底 + 标题 + 三行；
// 关闭钮走系统 chrome（配置 WIN_HAS_CLOSE），本模块不自画按钮。
#include "WinHandlers.h"
#include "WinControls.h"
#include "UiContext.h"
#include "LayerStack.h"
#include "../Element.h"
#include "../Theme.h"
#include "../../core/Assets.h"
#include <algorithm>
#include <cstdio>

namespace ui {

namespace modnew {

constexpr int   kItemCount = 3;
constexpr float kPad       = 12.0f;   // ×scale
constexpr float kTitleH    = 34.0f;   // 标题带高
constexpr float kItemH     = 48.0f;   // 每个入口行高
constexpr float kItemGap   = 8.0f;    // 行间距
constexpr float kRadius    = 10.0f;

constexpr float kBgAlpha     = 0.40f;  // 整窗黑 40%
constexpr float kRowAlpha    = 0.10f;  // 行底：在自绘底上再压一层（用 fg 派生，不是再用 bg —— 黑上叠黑就看不见了）
constexpr float kRowHoverAlpha = 0.20f;
constexpr float kTitleAlpha  = 0.92f;
constexpr float kItemAlpha   = 0.88f;

inline const char* itemLabel(int i) {
    static const char* kNames[kItemCount] = {
        u8"设置", u8"AI", u8"文件管理编辑"
    };
    return (i >= 0 && i < kItemCount) ? kNames[i] : "";
}

// 行矩形（渲染/命中同源）
inline Rect rowRect(const WindowInstance& win, int i) {
    const float s = g_uiCtx.scale;
    return Rect(Vec2(win.x + kPad * s,
                     win.y + kTitleH * s + 10.0f * s + (float)i * (kItemH + kItemGap) * s),
                Vec2(win.w - 2.0f * kPad * s, kItemH * s));
}

struct State {
    int hover = -1;
};

}  // namespace modnew

void renderModNew(RenderDevice* dev, WindowInstance& win, float alpha) {
    using namespace modnew;
    if (!dev) return;

    const float s = g_uiCtx.scale;
    // 底 / 字取模组页那两个可调单源（file_menu 同口径）：用户把背景色调白、UI 色黑 → 本窗也是白底黑字
    const Color bg = modPageBgColor();
    const Color fg = modPageReadableFg();   // 与底色撞成一色时自动反底

    // 整窗底：背景色 × 与模组页同一档强度（下限 0.45 只为可读性；给系统关闭钮让出右上角）
    const float bgA = std::max(modPageBoxAlpha(), 0.45f);
    drawRoundedRect(dev, Rect(Vec2(win.x, win.y), Vec2(win.w, win.h)),
                    Color(bg.r, bg.g, bg.b, bgA * alpha), kRadius * s);

    // 标题
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"新建",
                         Rect(Vec2(win.x + kPad * s, win.y + (kTitleH * s - 20.0f * s) * 0.5f),
                              Vec2(win.w - kPad * s - 44.0f * s, 20.0f * s)),
                         Color(fg.r, fg.g, fg.b, kTitleAlpha * alpha),
                         14.0f * s, 0);
    // 标题带下细线
    drawRect(dev, Rect(Vec2(win.x + kPad * s, win.y + kTitleH * s),
                       Vec2(win.w - 2.0f * kPad * s, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.10f * alpha));

    // 三个入口：可选中；选中后条目加回模组页那一列，本浮窗自动关
    State& st = win.getState<State>();
    for (int i = 0; i < kItemCount; i++) {
        const Rect r = rowRect(win, i);
        const float a = (st.hover == i) ? kRowHoverAlpha : kRowAlpha;
        drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b, a * alpha), 8.0f * s);

        wctl::drawTextScaled(dev, g_uiCtx.font, itemLabel(i),
                             Rect(Vec2(r.pos.x + 12.0f * s, r.pos.y),
                                  Vec2(r.size.x - 24.0f * s, r.size.y)),
                             Color(fg.r, fg.g, fg.b, kItemAlpha * alpha),
                             13.0f * s, 0);
    }
}

bool clickModNew(WindowInstance& win, const Vec2& m) {
    using namespace modnew;
    for (int i = 0; i < kItemCount; i++) {
        if (!rowRect(win, i).contains(m)) continue;
        // region 传 -1：用模组页【+】时记下的目标列（设置也当成一枚标签加进列里）
        modPageAddItem(-1, i);
        break;
    }
    // 菜单式浮窗：**点窗内任何位置都收起**（选中行 → 加标签 + 收；点空白 → 只收）。
    g_layerStack.closeWindow(win.id);
    return true;   // 窗内点击一律吃掉，不穿透到下面的模组页/游戏
}

void hoverModNew(WindowInstance& win, const Vec2& m) {
    using namespace modnew;
    State& st = win.getState<State>();
    st.hover = -1;
    for (int i = 0; i < kItemCount; i++)
        if (rowRect(win, i).contains(m)) { st.hover = i; break; }
}

// 条目名（模组页画列内「文本」块时用同一份，避免两处各写一遍）
const char* modItemLabel(int itemId) {
    return modnew::itemLabel(itemId);
}

}  // namespace ui
