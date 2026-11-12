// AI生成
// ============================================================
// 模板悬浮窗：版权卡片（文字卡片族） + 登录/注册卡片
//
// 来源：0-sandbox game 的 base_card（版权/支持/公告/下载/协议共用一套文字
// 卡片）与 AccountPanel（登录/注册表单）。移植时按本引擎规范重写：
//   - 几何单源：layout() 一次算齐，render/click/hover 只读同一份矩形
//   - 状态单源：输入内容/勾选态存 WindowInstance::getState<T>()，
//     焦点交给 TextInputSystem（禁止自绘光标/自解析字符）
//   - 零硬编码：颜色全取 ThemeColors（含 danger），尺寸全乘 g_uiCtx.scale
//   - 卡片族无标题栏（WIN_NO_TITLE_BAR + WIN_MODAL），关闭按钮画在卡内
//
// 新增同族卡片（公告/协议等）只需在 text_card::kCards 追加一条内容表，
// 再在 WindowConfig 加一行 handler_text_card 配置，零绘制代码改动。
// ============================================================
#include "WinHandlers.h"
#include "LayerStack.h"
#include "TextInputSystem.h"
#include "WinControls.h"
#include "WindowConfig.h"
#include "WindowManager.h"
#include "UiContext.h"
#include "../Element.h"
#include "../../app/AppFwd.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace ui {

// ============================================================
// 一、文字卡片族（版权/公告/协议…）
// ============================================================
namespace text_card {

struct Layout {
    Rect title;   // 卡片标题（accent，20px）
    Rect sep;     // 标题下分隔线
    Rect close;   // 底部居中「关闭」
};

static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    const float pad = 24.0f * s;
    L.title = Rect(Vec2(win.x + pad, win.y + 18.0f * s),
                   Vec2(win.w - pad * 2.0f, 28.0f * s));
    L.sep = Rect(Vec2(win.x + pad, win.y + 50.0f * s),
                 Vec2(win.w - pad * 2.0f, 1.0f * s));
    const float bw = 120.0f * s, bh = 36.0f * s;
    L.close = Rect(Vec2(win.x + (win.w - bw) * 0.5f,
                        win.y + win.h - bh - 18.0f * s),
                   Vec2(bw, bh));
    return L;
}

struct State {
    bool hoverClose = false;
};

// ---- 卡片内容表（配置 id → 文案；未配内容 = 空卡，不猜文案） ----
struct Content {
    const char* id;
    const char* title;
    const char* const* lines;
    int lineCount;
};

// 版权：引擎自身的版权声明（不含任何游戏内容）
static const char* kCopyrightLines[] = {
    u8"本程序为自研 UI 引擎（Plume-UI）的演示与模板集。",
    u8"引擎内核、控件库、主题系统均为本项目原创实现。",
    u8"第三方组件：GLFW / GLAD / stb / nlohmann-json，遵循各自许可证。",
    u8"字体与图标版权归各自作者所有，仅用于演示。",
    u8"© 2026 Plume-UI · 保留所有权利。",
};

static const Content kCards[] = {
    { "about", u8"版权", kCopyrightLines,
      (int)(sizeof(kCopyrightLines) / sizeof(kCopyrightLines[0])) },
};

static const Content* contentFor(const WindowInstance& win) {
    const char* id = win.config() ? win.config()->id : "";
    for (const Content& c : kCards)
        if (strcmp(c.id, id) == 0) return &c;
    return nullptr;
}

} // namespace text_card

void renderTextCard(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    text_card::Layout L = text_card::layout(win);
    text_card::State& st = win.getState<text_card::State>();
    const text_card::Content* card = text_card::contentFor(win);
    if (!card) return;

    float s = g_uiCtx.scale;
    // 标题（accent）+ 分隔线
    wctl::drawTextScaled(dev, g_uiCtx.font, card->title, L.title,
                         Color(c.accent.r, c.accent.g, c.accent.b, alpha), 20.0f, 0);
    drawRect(dev, L.sep, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, alpha));

    // 正文行（15px / 行距 30，左右 24 内边）
    float y = L.sep.pos.y + 16.0f * s;
    for (int i = 0; i < card->lineCount; i++) {
        Rect r(Vec2(win.x + 24.0f * s, y), Vec2(win.w - 48.0f * s, 24.0f * s));
        wctl::drawTextScaled(dev, g_uiCtx.font, card->lines[i], r,
                             Color(c.text.r, c.text.g, c.text.b, alpha), 15.0f, 0);
        y += 30.0f * s;
    }

    wctl::drawBtnSecondary(dev, L.close, u8"关闭", st.hoverClose, alpha, 14.0f);
}

bool clickTextCard(WindowInstance& win, const Vec2& m) {
    if (text_card::layout(win).close.contains(m)) {
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

void hoverTextCard(WindowInstance& win, const Vec2& m) {
    text_card::State& st = win.getState<text_card::State>();
    st.hoverClose = text_card::layout(win).close.contains(m);
}

// ============================================================
// 二、账号卡片（登录 / 注册，同一套绘制，按 config id 分叉）
// ============================================================
namespace account_card {

enum Mode { MODE_LOGIN = 0, MODE_REGISTER = 1 };

struct Layout {
    Rect title, sep;
    Rect userLabel, userInput;
    Rect passLabel, passInput;
    Rect confirmLabel, confirmInput;   // 仅注册态使用
    Rect showBox, showLbl;             // 显示密码
    Rect rememberBox, rememberLbl;     // 记住登录（登录）/ 无密码账号（注册）
    Rect feedback;                     // 提示行（错误/成功）
    Rect primary, secondary;           // 主按钮（登录/注册）/ 次按钮（切换）
};

// 同一份布局公式按模式算出全部矩形（几何单源）
static Layout layout(const WindowInstance& win, int mode) {
    Layout L;
    float s = g_uiCtx.scale;
    const float pad = 24.0f * s;
    const float labelH = 16.0f * s;
    const float inputH = 32.0f * s;
    const float rowGap = 14.0f * s;

    L.title = Rect(Vec2(win.x + pad, win.y + 18.0f * s),
                   Vec2(win.w - pad * 2.0f, 28.0f * s));
    L.sep = Rect(Vec2(win.x + pad, win.y + 50.0f * s),
                 Vec2(win.w - pad * 2.0f, 1.0f * s));

    float y = win.y + 62.0f * s;
    auto row = [&](Rect& lbl, Rect& in) {
        lbl = Rect(Vec2(win.x + pad, y), Vec2(win.w - pad * 2.0f, labelH));
        in  = Rect(Vec2(win.x + pad, y + labelH + 4.0f * s),
                   Vec2(win.w - pad * 2.0f, inputH));
        y += labelH + 4.0f * s + inputH + rowGap;
    };
    row(L.userLabel, L.userInput);
    row(L.passLabel, L.passInput);
    if (mode == MODE_REGISTER) row(L.confirmLabel, L.confirmInput);

    // 选项行：左「显示密码」，右「记住登录 / 无密码账号」
    const float boxS = 16.0f * s;
    L.showBox = Rect(Vec2(win.x + pad, y + 2.0f * s), Vec2(boxS, boxS));
    L.showLbl = Rect(Vec2(win.x + pad + boxS + 6.0f * s, y),
                     Vec2(90.0f * s, boxS + 4.0f * s));
    float rw = 110.0f * s;
    L.rememberBox = Rect(Vec2(win.x + win.w - pad - rw, y + 2.0f * s), Vec2(boxS, boxS));
    L.rememberLbl = Rect(Vec2(win.x + win.w - pad - rw + boxS + 6.0f * s, y),
                         Vec2(rw - boxS - 6.0f * s, boxS + 4.0f * s));

    // 底部：提示行 + 主/次按钮
    const float btnH = 36.0f * s;
    const float btnW = 120.0f * s;
    const float btnY = win.y + win.h - btnH - 20.0f * s;
    L.primary = Rect(Vec2(win.x + win.w - pad - btnW, btnY), Vec2(btnW, btnH));
    L.secondary = Rect(Vec2(win.x + pad, btnY), Vec2(btnW, btnH));
    L.feedback = Rect(Vec2(win.x + pad, btnY - 26.0f * s),
                      Vec2(win.w - pad * 2.0f, 20.0f * s));
    return L;
}

struct State {
    EditText user{u8"账号", 32, TEXT_ANY};
    EditText pass{u8"密码", 32, TEXT_ANY};
    EditText confirm{u8"再次输入密码", 32, TEXT_ANY};
    bool showPass = false;
    bool remember = true;   // 登录：记住登录 / 注册：无密码账号
    bool inited = false;    // 首帧按模式纠正默认勾选（注册态默认「无密码账号」不勾）
    std::string feedback;   // 空 = 不显示
    bool feedbackErr = false;
    bool hoverPrimary = false, hoverSecondary = false;
    bool hoverShow = false, hoverRemember = false;
};

// 跨窗口预填（登录 → 注册 → 回来时保留账号名；模块内唯一一份）
static std::string g_prefillUser;

static int modeOf(const WindowInstance& win) {
    const char* id = win.config() ? win.config()->id : "login";
    return strcmp(id, "register") == 0 ? MODE_REGISTER : MODE_LOGIN;
}

// 密码掩码：按字节数换成实心圆点（ASCII 密码够用；UTF-8 密码会偏短，可接受）
static std::string masked(const std::string& src) {
    return std::string(src.size(), '*');
}

} // namespace account_card

void renderAccount(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    account_card::State& st = win.getState<account_card::State>();
    const int mode = account_card::modeOf(win);
    account_card::Layout L = account_card::layout(win, mode);
    TextInputSystem& tis = g_winMgr.textInput();
    char fb[64] = {0};

    // 首帧默认值：登录态「记住登录」默认勾上；注册态「无密码账号」默认不勾
    if (!st.inited) {
        st.inited = true;
        st.remember = (mode == account_card::MODE_LOGIN);
    }

    // 跨窗口预填：注册成功回到登录时把账号带回来（只填一次）
    if (mode == account_card::MODE_LOGIN && st.user.buf.empty() &&
        !account_card::g_prefillUser.empty()) {
        st.user.buf = account_card::g_prefillUser;
        account_card::g_prefillUser.clear();
    }

    const Color titleCol(c.accent.r, c.accent.g, c.accent.b, alpha);
    const Color textCol(c.text.r, c.text.g, c.text.b, alpha);
    const Color dimCol(c.text.r, c.text.g, c.text.b, 150.0f / 255.0f * alpha);

    // 标题 + 分隔线
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         mode == account_card::MODE_LOGIN ? u8"登录" : u8"注册",
                         L.title, titleCol, 20.0f, 0);
    drawRect(dev, L.sep, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, alpha));

    // 输入行（焦点/光标全部由 TextInputSystem 单源）
    auto drawRow = [&](const Rect& lbl, const Rect& in, EditText& et,
                       const char* label, bool mask) {
        wctl::drawTextScaled(dev, g_uiCtx.font, label, lbl, dimCol, 13.0f, 0);
        const bool fn = tis.focused(et);
        const std::string shown = mask ? account_card::masked(et.buf) : et.buf;
        wctl::drawInput(dev, in, shown.c_str(), et.placeholder.c_str(),
                        fn, fn && tis.caretOn(), alpha, 13.0f,
                        fn ? (int)shown.size() : -1);
    };
    drawRow(L.userLabel, L.userInput, st.user, u8"账号", false);
    drawRow(L.passLabel, L.passInput, st.pass, u8"密码", !st.showPass);
    if (mode == account_card::MODE_REGISTER)
        drawRow(L.confirmLabel, L.confirmInput, st.confirm, u8"确认密码", !st.showPass);

    // 选项行
    wctl::drawCheck(dev, L.showBox, st.showPass, st.hoverShow, alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"显示密码", L.showLbl, textCol, 13.0f, 0);
    wctl::drawCheck(dev, L.rememberBox, st.remember, st.hoverRemember, alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         mode == account_card::MODE_LOGIN ? u8"记住登录" : u8"无密码账号",
                         L.rememberLbl, textCol, 13.0f, 0);

    // 提示行（错误红 / 成功 accent）
    if (!st.feedback.empty()) {
        const Color fc = st.feedbackErr
                             ? Color(c.danger.r, c.danger.g, c.danger.b, alpha)
                             : titleCol;
        wctl::drawTextScaled(dev, g_uiCtx.font, st.feedback.c_str(), L.feedback, fc, 13.0f, 1);
    }

    // 主/次按钮
    snprintf(fb, sizeof(fb), "%s",
             mode == account_card::MODE_LOGIN ? u8"登录" : u8"注册");
    wctl::drawBtn(dev, L.primary, fb, st.hoverPrimary, alpha, 14.0f);
    wctl::drawBtnSecondary(dev, L.secondary,
                           mode == account_card::MODE_LOGIN ? u8"注册新账号" : u8"返回登录",
                           st.hoverSecondary, alpha, 14.0f);
}

bool clickAccount(WindowInstance& win, const Vec2& m) {
    account_card::State& st = win.getState<account_card::State>();
    const int mode = account_card::modeOf(win);
    account_card::Layout L = account_card::layout(win, mode);
    TextInputSystem& tis = g_winMgr.textInput();

    // 输入框聚焦（帧首 blurAll 已提交旧焦点，这里重新获焦即「点击聚焦」）
    auto focus = [&](const Rect& r, EditText& et) {
        if (!r.contains(m)) return false;
        tis.requestFocus(TEXT_OWNER_WINDOW, win.id, et);
        return true;
    };
    if (focus(L.userInput, st.user)) return true;
    if (focus(L.passInput, st.pass)) return true;
    if (mode == account_card::MODE_REGISTER && focus(L.confirmInput, st.confirm)) return true;

    // 勾选
    if (L.showBox.contains(m) || L.showLbl.contains(m)) {
        st.showPass = !st.showPass;
        return true;
    }
    if (L.rememberBox.contains(m) || L.rememberLbl.contains(m)) {
        st.remember = !st.remember;
        return true;
    }

    // 次按钮：登录 ⇄ 注册 切换（走待打开队列，避免遍历中建窗）
    if (L.secondary.contains(m)) {
        const char* target = (mode == account_card::MODE_LOGIN) ? "register" : "login";
        if (mode == account_card::MODE_REGISTER) account_card::g_prefillUser = st.user.buf;
        else                                     account_card::g_prefillUser = st.user.buf;
        const int idx = FindWindowConfigIndex(target);
        g_layerStack.closeWindow(win.id);
        if (idx >= 0) g_layerStack.pendingOpen(idx);
        return true;
    }

    // 主按钮：校验（演示：不落库、不联网）
    if (L.primary.contains(m)) {
        if (st.user.buf.empty()) {
            st.feedback = u8"请输入账号";
            st.feedbackErr = true;
            return true;
        }
        if (mode == account_card::MODE_LOGIN) {
            if (st.pass.buf.empty()) {
                st.feedback = u8"请输入密码";
                st.feedbackErr = true;
                return true;
            }
            st.feedback = u8"登录成功（演示：不校验真实账号）";
            st.feedbackErr = false;
            g_layerStack.closeWindow(win.id);
            return true;
        }
        // 注册态：无密码账号跳过强度校验，其余要求 ≥6 位且两次一致
        if (st.remember) {
            if (st.pass.buf.size() < 6) {
                st.feedback = u8"密码至少 6 位";
                st.feedbackErr = true;
                return true;
            }
            if (st.pass.buf != st.confirm.buf) {
                st.feedback = u8"两次密码不一致";
                st.feedbackErr = true;
                return true;
            }
        } else if (st.pass.buf != st.confirm.buf) {
            st.feedback = u8"两次密码不一致";
            st.feedbackErr = true;
            return true;
        }
        account_card::g_prefillUser = st.user.buf;
        st.feedback = u8"注册成功（演示）";
        st.feedbackErr = false;
        const int idx = FindWindowConfigIndex("login");
        g_layerStack.closeWindow(win.id);
        if (idx >= 0) g_layerStack.pendingOpen(idx);
        return true;
    }
    return true;   // 卡片内其它位置一律消费（模态，不穿透）
}

void hoverAccount(WindowInstance& win, const Vec2& m) {
    account_card::State& st = win.getState<account_card::State>();
    const int mode = account_card::modeOf(win);
    account_card::Layout L = account_card::layout(win, mode);
    st.hoverPrimary = L.primary.contains(m);
    st.hoverSecondary = L.secondary.contains(m);
    st.hoverShow = L.showBox.contains(m) || L.showLbl.contains(m);
    st.hoverRemember = L.rememberBox.contains(m) || L.rememberLbl.contains(m);
}

} // namespace ui
