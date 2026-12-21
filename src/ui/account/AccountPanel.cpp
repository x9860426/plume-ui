// ============================================================
// 账号面板实现（登录 / 注册）——从底页面搬来并收编
//
// 画法、文案、字号、色号与底页面原面板一致（同一张卡片），
// 差别只有三处结构性的：
//   1) 修改密码整体删除（账号入口只需要登录/注册，那两个模式没有入口）；
//   2) 登录态写 g_uiCtx（全局单源），不再在页面里另存 loggedIn_/currentId_；
//   3) 面板高度随「模式 + 本地账号条数」自适应，不留固定大窗的空白。
// ============================================================
#include "AccountPanel.h"
#include "../win/UiContext.h"
#include "../win/BusinessCtx.h"
#include "../win/WinControls.h"
#include "../win/WindowManager.h"   // g_winMgr（宏转发到当前应用）
#include "../Theme.h"
#include <cstdio>

namespace ui {

namespace {

// 密码选项勾选框（方框 + 勾；选项行：无密码 / 下次不保存 / 显示密码）
void drawCheckOption(RenderDevice* dev, Font* font, const Rect& r,
                     const char* label, bool checked, bool enabled,
                     bool hovered, const ThemeColors& c, float s) {
    float box = 14.0f * s;
    Rect boxR(r.pos.x, r.pos.y + (r.size.y - box) * 0.5f, box, box);
    drawRoundedRect(dev, boxR, checked ? c.checkCheckedBg : c.checkBg, 3.0f * s);
    drawRoundedBorder(dev, boxR,
                      checked ? c.checkCheckedBorder
                              : (enabled && hovered ? c.accent : c.checkBorder),
                      1.0f * s, 3.0f * s);
    if (checked) {
        float x0 = boxR.pos.x + box * 0.22f, y0 = boxR.pos.y + box * 0.52f;
        float x1 = boxR.pos.x + box * 0.42f, y1 = boxR.pos.y + box * 0.74f;
        float x2 = boxR.pos.x + box * 0.80f, y2 = boxR.pos.y + box * 0.28f;
        drawLine(dev, x0, y0, x1, y1, 2.0f * s, c.checkBg);
        drawLine(dev, x1, y1, x2, y2, 2.0f * s, c.checkBg);
    }
    Rect textR(r.pos.x + box + 6.0f * s, r.pos.y,
               r.size.x - box - 6.0f * s, r.size.y);
    Color col;
    if (!enabled)      col = Color(c.text.r, c.text.g, c.text.b, 0.35f);
    else if (checked)  col = c.accent;
    else               col = hovered ? c.text : Color(c.text.r, c.text.g, c.text.b, 0.7f);
    wctl::drawTextScaled(dev, font, label, textR, col, 12.0f, 0);
}

// 密码框（掩码显示 / 显示密码，光标按字符数换算）
void drawPassInput(RenderDevice* dev, AccountPanelState& st, const Rect& r,
                   EditText& edit, const char* placeholderWhenOff,
                   bool off, float alpha) {
    TextInputSystem& sys = g_winMgr.textInput();
    const bool focused = !off && sys.focused(edit);
    std::string shown;
    int caretChars = 0;
    const bool hasText = !off && !edit.buf.empty();
    if (hasText) {
        if (st.showPass) {
            shown = edit.buf;
            caretChars = utf8CharsBeforeByte(edit.buf, edit.caret);
        } else {
            shown = maskTextPassword(edit.buf, edit.caret, caretChars);
        }
    }
    wctl::drawInput(dev, r, shown.c_str(),
                    off ? placeholderWhenOff : edit.placeholder.c_str(),
                    focused, focused && sys.caretOn(),
                    off ? 0.55f : alpha, 14.0f,
                    focused ? (hasText ? caretChars : 0) : -1);
}

// 提交：登录校验 / 注册落库（结果只写 feedback，不弹二次窗口）
void submit(AccountPanelState& st) {
    const std::string& name = st.account.buf;
    const std::string& pass = st.password.buf;
    if (name.empty()) {
        st.feedback = u8"请输入账号名";
        st.feedbackErr = true;
        return;
    }

    if (st.mode == ACCOUNT_REGISTER) {
        if (findLocalAccount(st.accounts, name) >= 0) {
            st.feedback = u8"该账号已注册，请直接登录";
            st.feedbackErr = true;
            return;
        }
        if (!st.noPass && pass.empty()) {
            st.feedback = u8"请输入密码，或勾选「无密码」";
            st.feedbackErr = true;
            return;
        }
        if (!st.noPass) {
            if (st.confirm.buf.empty()) {
                st.feedback = u8"请再次输入密码确认";
                st.feedbackErr = true;
                return;
            }
            if (st.confirm.buf != pass) {
                st.feedback = u8"两次输入的密码不一致";
                st.feedbackErr = true;
                return;
            }
        }
        // 无密码 / 下次不保存：密码不写盘（后者只留指纹）
        const int pm = st.noPass ? PASS_NONE : (st.unsavePass ? PASS_UNSAVED : PASS_SAVED);
        LocalAccount& ref = createLocalAccount(st.accounts, st.nextLocalId, name, pass, pm);
        LocalAccount acc = ref;        // 取副本：下面要关面板，引用随时失效
        g_businessCtx.accountLoggedIn = true;
        g_businessCtx.accountName = acc.name;
        g_businessCtx.accountId = acc.id;
        st.confirm.buf.clear();
        st.confirm.caret = 0;
        st.open = false;
        st.feedback.clear();
        st.feedbackErr = false;
        g_winMgr.textInput().blurAll();
        return;
    }

    // 登录
    LocalAccount hit;
    switch (verifyLocalLogin(st.accounts, name, pass, hit)) {
    case LOCAL_LOGIN_OK:
        g_businessCtx.accountLoggedIn = true;
        g_businessCtx.accountName = hit.name;
        g_businessCtx.accountId = hit.id;
        st.open = false;
        st.feedback.clear();
        st.feedbackErr = false;
        g_winMgr.textInput().blurAll();
        return;
    case LOCAL_LOGIN_NO_NAME:
        st.feedback = u8"请输入账号名";
        break;
    case LOCAL_LOGIN_NO_ACCOUNT:
        // 不做隐式创建：必须走注册（注册态有密码二次确认）
        st.feedback = u8"账号不存在，请先注册";
        break;
    case LOCAL_LOGIN_NEED_PASS:
        st.feedback = u8"请输入密码";
        break;
    case LOCAL_LOGIN_BAD_PASS:
    default:
        st.feedback = u8"密码错误，请重试";
        break;
    }
    st.feedbackErr = true;
}

void switchMode(AccountPanelState& st, int mode) {
    if (st.mode == mode) return;
    st.mode = mode;
    if (mode == ACCOUNT_LOGIN) {
        st.confirm.buf.clear();
        st.confirm.caret = 0;
    }
    st.feedback.clear();
    st.feedbackErr = false;
    g_winMgr.textInput().blurAll();
}

} // namespace

AccountPanelState::AccountPanelState() {
    account = EditText(u8"账号名", 32, TEXT_ANY);
    password = EditText(u8"密码", 64, TEXT_ANY);
    confirm = EditText(u8"再次输入密码", 64, TEXT_ANY);
}

namespace account_panel {

void open(AccountPanelState& st, int mode) {
    st.open = true;
    st.mode = mode;
    st.feedback.clear();
    st.feedbackErr = false;
    st.noPass = false;
    st.unsavePass = false;
    st.showPass = false;
    st.confirm.buf.clear();
    st.confirm.caret = 0;
    loadLocalAccounts(st.accounts, st.nextLocalId);
    // 已登录时预填当前账号名（省一次手输；密码仍要自己敲）
    if (g_businessCtx.accountLoggedIn && st.account.buf.empty()) {
        st.account.buf = g_businessCtx.accountName;
        st.account.caret = (int)st.account.buf.size();
    }
    st.lastAccount = st.account.buf;
    st.lastPassword = st.password.buf;
    st.lastConfirm = st.confirm.buf;
    g_winMgr.textInput().blurAll();
}

void close(AccountPanelState& st) {
    st.open = false;
    st.password.buf.clear();
    st.password.caret = 0;
    st.feedback.clear();
    st.feedbackErr = false;
    g_winMgr.textInput().blurAll();
}

void layout(AccountPanelState& st, int screenW, int screenH) {
    const float s = g_uiCtx.scale;
    const float mpPad = 20.0f * s;
    float mpW = 440.0f * s;
    if (mpW > (float)screenW - 40.0f * s) mpW = (float)screenW - 40.0f * s;
    if (mpW < 200.0f * s) mpW = 200.0f * s;
    if (mpW < 1.0f) mpW = 1.0f;
    const float innerW = mpW - mpPad * 2.0f;

    const bool reg = (st.mode == ACCOUNT_REGISTER);
    int shownRows = (int)st.accounts.size();
    if (shownRows > 3) shownRows = 3;

    // 高度 = 标题区 + 字段 + 选项 + 按钮 + 反馈 + 本地账号列表（按条数）
    float mpH = 16.0f * s + 26.0f * s + 10.0f * s + 10.0f * s;
    mpH += 38.0f * s + 10.0f * s;                        // 账号名
    mpH += 38.0f * s + 10.0f * s;                        // 密码
    if (reg) mpH += 38.0f * s + 10.0f * s;               // 确认密码
    mpH += 22.0f * s + 10.0f * s;                        // 选项行
    mpH += 38.0f * s + 10.0f * s;                        // 按钮行
    mpH += 20.0f * s + 10.0f * s;                        // 反馈行
    mpH += 18.0f * s + 8.0f * s;                         // 本地账号标题
    mpH += (float)shownRows * 30.0f * s;
    if (shownRows > 1) mpH += (float)(shownRows - 1) * 6.0f * s;
    mpH += 16.0f * s;                                    // 下边距

    const float pageTop = g_uiCtx.appTitleBarH;
    float mpY = pageTop + ((float)screenH - pageTop - mpH) * 0.5f;
    if (mpY < pageTop + 8.0f * s) mpY = pageTop + 8.0f * s;

    st.panel = Rect(((float)screenW - mpW) * 0.5f, mpY, mpW, mpH);
    st.closeBtn = Rect(st.panel.pos.x + mpW - 34.0f * s,
                       st.panel.pos.y + 10.0f * s, 24.0f * s, 24.0f * s);

    const float ix = st.panel.pos.x + mpPad;
    float cy = st.panel.pos.y + 16.0f * s;
    st.title = Rect(ix, cy, innerW - 34.0f * s, 26.0f * s);
    cy += 26.0f * s + 10.0f * s;
    st.separator = Rect(ix, cy, innerW, 1.0f);
    cy += 10.0f * s;

    st.accountR = Rect(ix, cy, innerW, 38.0f * s);
    cy += 38.0f * s + 10.0f * s;
    st.passwordR = Rect(ix, cy, innerW, 38.0f * s);
    cy += 38.0f * s + 10.0f * s;
    if (reg) {
        st.confirmR = Rect(ix, cy, innerW, 38.0f * s);
        cy += 38.0f * s + 10.0f * s;
    } else {
        st.confirmR = Rect(0.0f, 0.0f, 0.0f, 0.0f);
    }

    const float optH = 22.0f * s;
    st.passOptRow = Rect(ix, cy, innerW, optH);
    if (reg) {
        const float optW = innerW / 3.0f;
        st.noPassR = Rect(ix, cy, optW, optH);
        st.unsaveR = Rect(ix + optW, cy, optW, optH);
        st.showR = Rect(ix + optW * 2.0f, cy, optW, optH);
    } else {
        // 登录态：无密码 / 下次不保存属于注册时选项，不显示也不可点
        st.noPassR = Rect(0.0f, 0.0f, 0.0f, 0.0f);
        st.unsaveR = Rect(0.0f, 0.0f, 0.0f, 0.0f);
        st.showR = Rect(ix, cy, innerW, optH);
    }
    cy += optH + 10.0f * s;

    const float halfW = (innerW - 10.0f * s) * 0.5f;
    st.primaryBtn = Rect(ix, cy, halfW, 38.0f * s);
    st.secondaryBtn = Rect(ix + halfW + 10.0f * s, cy, halfW, 38.0f * s);
    cy += 38.0f * s + 10.0f * s;
    st.feedbackR = Rect(ix, cy, innerW, 20.0f * s);
    cy += 20.0f * s + 10.0f * s;

    st.rows.clear();
    st.listTitle = Rect(ix, cy, innerW, 18.0f * s);
    cy += 18.0f * s + 8.0f * s;
    for (int i = 0; i < shownRows; i++) {
        st.rows.push_back(Rect(ix, cy, innerW, 30.0f * s));
        cy += 30.0f * s + 6.0f * s;
    }
}

void render(RenderDevice* dev, AccountPanelState& st, Font* font, float alpha) {
    if (!st.open) return;
    ThemeColors& c = currentColors();
    const float s = g_uiCtx.scale;
    const float bw = g_uiCtx.borderWidth();
    const float w = (float)g_uiCtx.winW;
    const float h = (float)g_uiCtx.winH;
    TextInputSystem& sys = g_winMgr.textInput();
    Color hintCol(c.text.r, c.text.g, c.text.b, 0.55f);

    // 遮罩（主题文字色低透明，避免裸黑）
    drawRect(dev, Rect(0.0f, 0.0f, w, h), Color(c.text.r, c.text.g, c.text.b, 0.28f));

    // 阴影 + 白卡 + 关闭按钮
    Rect shadowR(st.panel.pos.x, st.panel.pos.y + 3.0f * s,
                 st.panel.size.x, st.panel.size.y);
    drawRoundedRect(dev, shadowR, Color(c.text.r, c.text.g, c.text.b, 0.12f), 12.0f * s);
    drawRoundedRect(dev, st.panel, c.inputBg, 12.0f * s);
    drawRoundedBorder(dev, st.panel, c.groupBorder, bw, 12.0f * s);
    wctl::drawCloseBtn(dev, st.closeBtn, st.hoverClose, 1.0f);

    // 标题 + 分隔线
    wctl::drawTextScaled(dev, font,
                         st.mode == ACCOUNT_REGISTER ? u8"注册本地账号" : u8"登录",
                         st.title, c.accent, 17.0f, 0);
    drawLine(dev, st.separator.pos.x, st.separator.pos.y,
             st.separator.pos.x + st.separator.size.x, st.separator.pos.y,
             bw, c.groupBorder);

    // 账号
    {
        const bool f = sys.focused(st.account);
        wctl::drawInput(dev, st.accountR, st.account.buf.c_str(),
                        st.account.placeholder.c_str(), f, f && sys.caretOn(),
                        alpha, 14.0f, f ? st.account.caret : -1);
    }

    // 密码（登录态选中无密码账号 / 注册态勾了无密码 → 置灰只给提示）
    bool noneLogin = false;
    if (st.mode == ACCOUNT_LOGIN) {
        int idx = findLocalAccount(st.accounts, st.account.buf);
        noneLogin = (idx >= 0 && st.accounts[idx].passMode == PASS_NONE);
    }
    const bool passOff = st.noPass || noneLogin;
    drawPassInput(dev, st, st.passwordR, st.password,
                  passOff ? u8"无密码 · 无需输入" : u8"密码", passOff, alpha);

    // 确认密码（仅注册）
    if (st.mode == ACCOUNT_REGISTER) {
        drawPassInput(dev, st, st.confirmR, st.confirm,
                      u8"无密码 · 无需确认", st.noPass, alpha);
    }

    // 选项行
    if (st.mode == ACCOUNT_REGISTER) {
        drawCheckOption(dev, font, st.noPassR, u8"无密码", st.noPass, true,
                        st.hoverNoPass, c, s);
        drawCheckOption(dev, font, st.unsaveR, u8"下次不保存", st.unsavePass,
                        !st.noPass, st.hoverUnsave, c, s);
    }
    drawCheckOption(dev, font, st.showR, u8"显示密码", st.showPass,
                    !st.noPass, st.hoverShow, c, s);

    // 按钮行：登录/注册 或 注册/返回
    wctl::drawBtn(dev, st.primaryBtn,
                  st.mode == ACCOUNT_REGISTER ? u8"注册" : u8"登录",
                  st.hoverPrimary, alpha, 15.0f);
    wctl::drawBtnSecondary(dev, st.secondaryBtn,
                           st.mode == ACCOUNT_REGISTER ? u8"返回" : u8"注册",
                           st.hoverSecondary, alpha, 15.0f);

    // 反馈行（错误红 / 成功 accent / 默认本地保存提示）
    if (!st.feedback.empty()) {
        wctl::drawTextScaled(dev, font, st.feedback.c_str(), st.feedbackR,
                             st.feedbackErr ? c.danger : c.accent, 13.0f, 1);
    } else {
        wctl::drawTextScaled(dev, font, u8"本地模拟 · 账号数据保存在本机",
                             st.feedbackR, hintCol, 13.0f, 1);
    }

    // 本地账号列表（最多 3 条；点行填入，已保存密码的账号同时代填）
    if (st.accounts.empty()) {
        Color emptyCol(c.text.r, c.text.g, c.text.b, 0.45f);
        wctl::drawTextScaled(dev, font, u8"暂无本地账号 · 请先注册",
                             st.listTitle, emptyCol, 13.0f, 1);
    } else {
        char title[64];
        std::snprintf(title, sizeof(title), u8"本地账号（%d）· 点击填入",
                      (int)st.accounts.size());
        wctl::drawTextScaled(dev, font, title, st.listTitle, c.title, 13.0f, 0);
        for (int i = 0; i < (int)st.rows.size() && i < (int)st.accounts.size(); i++) {
            const Rect& row = st.rows[i];
            const bool hovered = (st.hoverRow == i);
            drawRoundedRect(dev, row, hovered ? surfaceCardHover(c) : surfaceCard(c), 5.0f * s);
            drawRoundedBorder(dev, row, hovered ? c.accent : c.listBorder,
                              1.0f * s, 5.0f * s);

            char idText[32];
            std::snprintf(idText, sizeof(idText), "ID %d", st.accounts[i].id);
            Rect idR(row.pos.x + 12.0f * s, row.pos.y, 68.0f * s, row.size.y);
            wctl::drawTextScaled(dev, font, idText, idR,
                                 Color(c.text.r, c.text.g, c.text.b, 0.6f), 12.0f, 0);

            Rect nameR(row.pos.x + 82.0f * s, row.pos.y,
                       row.size.x - 94.0f * s - 56.0f * s, row.size.y);
            wctl::drawTextScaled(dev, font, st.accounts[i].name.c_str(),
                                 nameR, c.text, 14.0f, 0);
            Rect tagR(row.pos.x + row.size.x - 68.0f * s, row.pos.y,
                      56.0f * s, row.size.y);
            wctl::drawTextScaled(dev, font,
                                 localPassModeLabel(st.accounts[i].passMode), tagR,
                                 Color(c.text.r, c.text.g, c.text.b, 0.65f), 11.0f, 2);
        }
    }
}

bool update(AccountPanelState& st, Input& in, int screenW, int screenH, bool uiHit) {
    if (!st.open) return false;
    layout(st, screenW, screenH);
    TextInputSystem& sys = g_winMgr.textInput();

    // 回车 = 提交（三个输入框共用）：EditText 的 onCommit 只带字符串，
    // 这里直接捕获本面板 State，避免再走窗口 id 反查那一层
    if (!st.bound) {
        st.bound = true;
        AccountPanelState* p = &st;
        auto kick = [p](const std::string&) { submit(*p); };
        st.account.onCommit = kick;
        st.password.onCommit = kick;
        st.confirm.onCommit = kick;
    }

    // 用户一改字：清掉上一轮提示（提示只针对刚发生的操作）
    if (st.account.buf != st.lastAccount ||
        st.password.buf != st.lastPassword ||
        st.confirm.buf != st.lastConfirm) {
        st.lastAccount = st.account.buf;
        st.lastPassword = st.password.buf;
        st.lastConfirm = st.confirm.buf;
        if (!st.feedback.empty()) {
            st.feedback.clear();
            st.feedbackErr = false;
        }
    }

    const Vec2 m = in.mouse();
    const bool canHit = !uiHit;
    st.hoverClose = canHit && st.closeBtn.contains(m);
    st.hoverPrimary = canHit && st.primaryBtn.contains(m);
    st.hoverSecondary = canHit && st.secondaryBtn.contains(m);
    st.hoverNoPass = canHit && st.noPassR.contains(m);
    st.hoverUnsave = canHit && !st.noPass && st.unsaveR.contains(m);
    st.hoverShow = canHit && !st.noPass && st.showR.contains(m);
    st.hoverRow = -1;
    if (canHit) {
        for (int i = 0; i < (int)st.rows.size(); i++) {
            if (st.rows[i].contains(m)) { st.hoverRow = i; break; }
        }
    }

    if (!in.mousePressed(0) || uiHit) return false;

    // 点面板外 / 关闭按钮 → 收起
    if (!st.panel.contains(m) || st.closeBtn.contains(m)) {
        close(st);
        return true;
    }

    // ---- 输入框 ----
    if (st.accountR.contains(m)) {
        sys.requestFocus(TEXT_OWNER_PAGE, 1, st.account);
        sys.placeCaret(st.account, st.accountR, m.x);
        return true;
    }
    if (st.passwordR.contains(m)) {
        if (st.mode == ACCOUNT_REGISTER && st.noPass) {
            st.feedback = u8"已选无密码 · 取消勾选后可设置密码";
            st.feedbackErr = false;
            return true;
        }
        if (st.mode == ACCOUNT_LOGIN) {
            int idx = findLocalAccount(st.accounts, st.account.buf);
            if (idx >= 0 && st.accounts[idx].passMode == PASS_NONE) {
                st.feedback = u8"该账号无密码 · 直接点击登录";
                st.feedbackErr = false;
                return true;
            }
        }
        sys.requestFocus(TEXT_OWNER_PAGE, 2, st.password);
        sys.placeCaret(st.password, st.passwordR, m.x);
        return true;
    }
    if (st.mode == ACCOUNT_REGISTER && st.confirmR.contains(m)) {
        if (st.noPass) {
            st.feedback = u8"无密码账号 · 无需确认密码";
            st.feedbackErr = false;
            return true;
        }
        sys.requestFocus(TEXT_OWNER_PAGE, 3, st.confirm);
        sys.placeCaret(st.confirm, st.confirmR, m.x);
        return true;
    }

    // ---- 选项 ----
    if (st.noPassR.contains(m)) {
        st.noPass = !st.noPass;
        if (st.noPass) {
            st.unsavePass = false;
            st.showPass = false;
            st.password.buf.clear();
            st.password.caret = 0;
            st.confirm.buf.clear();
            st.confirm.caret = 0;
            sys.blurAll();
            st.feedback = u8"无密码账号 · 以后登录免密码";
        } else {
            st.feedback = u8"请设置密码，或勾选「无密码」";
        }
        st.feedbackErr = false;
        return true;
    }
    if (!st.noPass && st.unsaveR.contains(m)) {
        st.unsavePass = !st.unsavePass;
        st.feedback = st.unsavePass ? u8"本次密码不保存到本机" : u8"密码将保存到本机";
        st.feedbackErr = false;
        return true;
    }
    if (!st.noPass && st.showR.contains(m)) {
        st.showPass = !st.showPass;
        st.feedback = st.showPass ? u8"密码已显示" : u8"密码已隐藏";
        st.feedbackErr = false;
        return true;
    }

    // ---- 按钮 ----
    if (st.primaryBtn.contains(m)) { submit(st); return true; }
    if (st.secondaryBtn.contains(m)) {
        switchMode(st, st.mode == ACCOUNT_LOGIN ? ACCOUNT_REGISTER : ACCOUNT_LOGIN);
        return true;
    }

    // ---- 本地账号行：点行填入（已保存密码的账号同时代填）----
    for (int i = 0; i < (int)st.rows.size() && i < (int)st.accounts.size(); i++) {
        if (!st.rows[i].contains(m)) continue;
        st.account.buf = st.accounts[i].name;
        st.account.caret = (int)st.account.buf.size();
        if (st.accounts[i].passMode == PASS_SAVED) {
            st.password.buf = st.accounts[i].password;
        } else {
            st.password.buf.clear();
        }
        st.password.caret = (int)st.password.buf.size();
        st.confirm.buf.clear();
        st.confirm.caret = 0;
        st.noPass = false;
        st.unsavePass = false;
        st.showPass = false;
        if (st.mode != ACCOUNT_LOGIN) st.mode = ACCOUNT_LOGIN;
        if (st.accounts[i].passMode == PASS_SAVED) {
            st.feedback = u8"已填入账号与保存的密码，点击登录";
        } else if (st.accounts[i].passMode == PASS_NONE) {
            st.feedback = u8"该账号无密码，点击登录";
        } else {
            st.feedback = u8"该账号不保存明文密码，请输入密码";
        }
        st.feedbackErr = false;
        sys.blurAll();
        return true;
    }

    // 面板内空白处：保持面板打开，不做页面命中
    sys.blurAll();
    return true;
}

void collectText(const AccountPanelState& st, std::string& out) {
    out += u8"登录注册本地账号密码无密码下次不保存显示密码账号名再次输入密码"
           u8"本地模拟 · 账号数据保存在本机暂无本地账号 · 请先注册"
           u8"已填入账号与保存的密码，点击登录该账号无密码，点击登录"
           u8"该账号不保存明文密码，请输入密码无密码 · 无需输入无密码 · 无需确认"
           u8"已保存不存明文本地账号（3）· 点击填入";
    out += st.account.buf;
    out += st.password.buf;
    for (const auto& a : st.accounts) out += a.name;
}

} // namespace account_panel
} // namespace ui
