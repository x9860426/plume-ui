// 文件操作确认窗（handler_file_confirm）· 布局组件
//
// 一个窗口两种问法（同一套骨架、同一套按钮，只换文案与动作）：
//   kind = 0 未保存确认：文件内容标签按 X 时，内容改过 → 保存 / 不保存 / 取消
//   kind = 1 删除确认：文件树右键「删除」→ 删除 / 取消（不可撤销的手势先问一遍）
//
// 几何/按钮全部走 uidlg 的对话框骨架（标题 + 分隔线 + 正文 + 按钮行），
// 本文件只写"问什么、按哪个按钮做什么"——不再自己算 padX / titleY / btnY。
//
// 交互结果不在这里动模组页的标签容器，只把「用户的选择」交回模组页
// （modPageSubmitDocClose / modPageSubmitFileDelete），容器由它自己按自己的 State 删。
#include "WinHandlers.h"
#include "core/Text.h"
#include "UiDialog.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include "UiContext.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace ui {
namespace fileconfirm {

constexpr int kKindUnsaved = 0;
constexpr int kKindDelete  = 1;

// 确认窗要问什么：只留「哪种问法 + 显示的名字」。
// 槽位/路径不在这里再存一份——回执由模组页按自己的 State 落地，重复存就是第二套事实。
struct Prompt { int kind = kKindUnsaved; std::string name; };
static Prompt g_prompt;

constexpr float kBodyH = 46.0f;   // 两行正文（22 + 22 + 2 行距）

struct State { bool hovA = false; bool hovB = false; bool hovC = false; };

}   // namespace fileconfirm

namespace {
// 分隔符可能 / 也可能 \：取最后一段当显示名
std::string baseNameOf(const std::string& path) {
    const size_t p = path.find_last_of("/\\");
    return (p == std::string::npos) ? path : path.substr(p + 1);
}
}   // namespace

// 未保存确认：告诉确认窗在问哪个文件
void fileConfirmAskUnsaved(const std::string& path) {
    fileconfirm::g_prompt.kind = fileconfirm::kKindUnsaved;
    fileconfirm::g_prompt.name = baseNameOf(path);
}

// 删除确认：告诉确认窗要删哪个
void fileConfirmAskDelete(const std::string& path) {
    fileconfirm::g_prompt.kind = fileconfirm::kKindDelete;
    fileconfirm::g_prompt.name = baseNameOf(path);
}

void renderFileConfirm(RenderDevice* dev, WindowInstance& win, float alpha) {
    using namespace fileconfirm;
    const ThemeColors& c = currentColors();
    const bool del = (g_prompt.kind == kKindDelete);
    const float s = g_uiCtx.scale;

    const uidlg::Layout L = uidlg::layout(win, del ? 2 : 3, kBodyH);
    State& st = win.getState<State>();

    uidlg::drawTitle(dev, win, L, del ? u8"删除确认" : u8"未保存的修改", alpha);

    const std::string body = del ? ui::fmt(u8"确定删除「%s」吗？", g_prompt.name.empty() ? u8"它" : g_prompt.name.c_str())
                                 : ui::fmt(u8"「%s」的改动还没有保存。", g_prompt.name.empty() ? u8"文件" : g_prompt.name.c_str());
    const Rect line1(L.body.pos, Vec2(L.body.size.x, 22.0f * s));
    wctl::drawTextScaled(dev, g_uiCtx.font, body.c_str(), line1,
                         Color(c.text.r, c.text.g, c.text.b, 0.78f * alpha), 13.0f, 1);

    const Rect line2(Vec2(L.body.pos.x, L.body.pos.y + 24.0f * s),
                     Vec2(L.body.size.x, 22.0f * s));
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         del ? u8"删除后不可撤销（目录会连同内容一起删）" : u8"要保存吗？",
                         line2, Color(c.text.r, c.text.g, c.text.b, 0.45f * alpha), 12.0f, 1);

    // 主操作 = 危险（删除）/ 主行动（保存）；其余一律次按钮
    if (del) {
        uidlg::drawAction(dev, L.btn[0], u8"删除", 2, st.hovA, alpha);
        uidlg::drawAction(dev, L.btn[1], u8"取消", 1, st.hovC, alpha);
    } else {
        uidlg::drawAction(dev, L.btn[0], u8"保存", 0, st.hovA, alpha);
        uidlg::drawAction(dev, L.btn[1], u8"不保存", 1, st.hovB, alpha);
        uidlg::drawAction(dev, L.btn[2], u8"取消", 1, st.hovC, alpha);
    }
}

bool clickFileConfirm(WindowInstance& win, const Vec2& m) {
    using namespace fileconfirm;
    const bool del = (g_prompt.kind == kKindDelete);
    const uidlg::Layout L = uidlg::layout(win, del ? 2 : 3, kBodyH);

    if (L.btn[0].contains(m)) {
        if (del) modPageSubmitFileDelete(1);
        else     modPageSubmitDocClose(0);
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (!del && L.btn[1].contains(m)) {
        modPageSubmitDocClose(1);
        g_layerStack.closeWindow(win.id);
        return true;
    }
    const Rect& cancelR = del ? L.btn[1] : L.btn[2];
    if (cancelR.contains(m)) {
        if (del) modPageSubmitFileDelete(0);
        else     modPageSubmitDocClose(2);
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

void hoverFileConfirm(WindowInstance& win, const Vec2& m) {
    using namespace fileconfirm;
    const bool del = (g_prompt.kind == kKindDelete);
    const uidlg::Layout L = uidlg::layout(win, del ? 2 : 3, kBodyH);
    State& s = win.getState<State>();
    s.hovA = L.btn[0].contains(m);
    s.hovB = (!del) && L.btn[1].contains(m);
    s.hovC = (del ? L.btn[1] : L.btn[2]).contains(m);
}

}   // namespace ui
