#pragma once
// ============================================================
// 账号面板（登录 / 注册）——全引擎唯一实现
//
// 来历：这块面板原先长在「多版本启动器底页面」里（模态白卡 +
// 阴影 + 关闭、账号/密码/确认密码、无密码/下次不保存/显示密码、本地
// 账号行点击代填）。底页面已随停用项一并删除（2026-11-26），启动页的「账号」要同一
// 张卡片——同一件事第二次出现，按规范收编成模块，谁要谁宿主：
//
//   启动页 StartPage    → 右上角「账号」打开（当前唯一宿主）
//   新底页若需要         → 直接 new 一个 State 再调同一套函数
//
// 模块边界：
//   管：面板几何（随模式/账号数自适应高度）、绘制、hover/点击、登录注册
//       校验与落库、错误提示、本地账号行代填
//   不管：宿主页面/窗口的其它布局；字符串交给 TextInputSystem；
//         账号表读写与密码指纹交给 account/LocalAccount
//
// 规范：
//   几何单源  → layout() 一次算齐，render/update 只读 State 里的矩形
//   状态单源  → 登录态写 g_uiCtx（accountLoggedIn/Name/Id），面板不自存
//   输入派发  → TextInputSystem（焦点/字符流/光标/提交/Esc）
//   零硬编码  → 颜色全取 ThemeColors，圆角/线宽取 UiContext
// ============================================================
#include "core/Input.h"
#include "render/RenderDevice.h"
#include "../Element.h"
#include "../Font.h"
#include "LocalAccount.h"
#include "../win/TextInputSystem.h"
#include <string>
#include <vector>

namespace ui {

// 面板模式（修改密码已随旧实现删除：账号入口只需要登录/注册两态）
enum AccountPanelMode {
    ACCOUNT_LOGIN = 0,
    ACCOUNT_REGISTER = 1
};

struct AccountPanelState {
    bool open = false;
    int  mode = ACCOUNT_LOGIN;

    EditText account;     // 账号名
    EditText password;    // 密码（掩码 / 可显示）
    EditText confirm;     // 确认密码（仅注册态）

    bool noPass = false;      // 注册：无密码账号
    bool unsavePass = false;  // 注册：本次密码不写盘（只存指纹）
    bool showPass = false;    // 明文显示密码

    std::string feedback;     // 空 = 走默认提示
    bool feedbackErr = false;

    std::vector<LocalAccount> accounts;   // 本地账号表（打开时刷新）
    int  nextLocalId = 1001;              // 本机 ID 分配游标（随账号表一起读）

    // ---- 版式产物（layout() 单源填写，render/update 只读） ----
    Rect panel, closeBtn, title, separator;
    Rect accountR, passwordR, confirmR;
    Rect passOptRow, noPassR, unsaveR, showR;
    Rect primaryBtn, secondaryBtn, feedbackR, listTitle;
    std::vector<Rect> rows;

    // ---- 交互态 ----
    bool hoverClose = false, hoverPrimary = false, hoverSecondary = false;
    bool hoverNoPass = false, hoverUnsave = false, hoverShow = false;
    int  hoverRow = -1;

    bool bound = false;   // 回车提交回调只挂一次

    // 上帧缓冲快照：用户一改字就清掉上一轮提示
    std::string lastAccount, lastPassword, lastConfirm;

    AccountPanelState();
};

namespace account_panel {

// 打开面板（会重读本机账号表；已登录时预填当前账号名，省一次手输）
void open(AccountPanelState& st, int mode);
// 关闭（提交焦点由调用方或本函数内部完成）
void close(AccountPanelState& st);

// 版式：屏幕尺寸 + 当前模式/账号数 → 全部矩形（高度自适应，避免固定大窗留白）
void layout(AccountPanelState& st, int screenW, int screenH);

// 绘制（含全屏遮罩；先遮罩后卡片，画在宿主内容之上、悬浮窗之下）
void render(RenderDevice* dev, AccountPanelState& st, Font* font, float alpha);

// 交互：hover / 点击 / 输入框焦点。返回 true = 本帧点击已被面板消费（宿主别再响应）
// uiHit = 宿主算好的「这一点已被悬浮窗/窗口吃掉」标志（模块不碰窗口系统）
bool update(AccountPanelState& st, Input& in, int screenW, int screenH, bool uiHit);

// 文案预热（字体图集：宿主 collectText 里调用）
void collectText(const AccountPanelState& st, std::string& out);

} // namespace account_panel
} // namespace ui
