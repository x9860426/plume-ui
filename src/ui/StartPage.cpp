// ============================================================
// 启动页实现（极简：底色 + 下半屏两个控件）
//
// 绘制顺序：底色 → 进入游戏按钮 → 账号下拉按钮 → 下拉浮层（覆盖在上）。
// 交互顺序：下拉系统优先（吞点击防穿透）→ 进入游戏按钮。
// ============================================================
#include "StartPage.h"
#include "Theme.h"
#include "account/LocalAccount.h"
#include "win/DropdownSystem.h"
#include "win/ImageSystem.h"
#include "win/LayerStack.h"
#include "win/WinControls.h"
#include "win/UiTime.h"      // kHintStaySec：提示停留时长单源
#include "win/WindowManager.h"
#include "../app/AppWindow.h"
#include "../app/AppContent.h"
#include <algorithm>
#include <cmath>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {

namespace {

constexpr int kStartVirtualWinId = -3;   // 页面虚拟窗（负值，避开真实悬浮窗 id）

// 版式（设计单位 × scale_ 落地）
constexpr float kCtrlW   = 260.0f;   // 两个控件同宽
constexpr float kDropH   = 40.0f;
constexpr float kEnterH  = 52.0f;
constexpr float kCtrlGap = 16.0f;
constexpr float kHalfMid = 0.75f;    // 下半屏竖向中心（0.5=屏心，0.75=下半屏心）

// ---- 右上角快捷入口（设计单位）----
constexpr float kToolPlate   = 48.0f;    // 圆润底板边长（正方形 → 圆角/正圆都好看）
constexpr float kToolGap     = 16.0f;    // 入口间距
constexpr float kToolRight   = 28.0f;    // 距右边界
constexpr float kToolTop     = 18.0f;    // 距顶部（标题栏占位之下）
constexpr float kToolLabelGap = 6.0f;    // 底板与文案间距
constexpr float kToolLabelH  = 17.0f;    // 文案行高
constexpr float kToolIconRatio = 0.54f;  // 图标占底板比例（留白 = 圆润包裹的呼吸感）

// ---- 协议同意行（设计单位）----
constexpr float kAgreeGap    = 14.0f;   // 与进入按钮的间距
constexpr float kAgreeBox    = 15.0f;   // 复选框边长
constexpr float kAgreeBoxGap = 8.0f;    // 复选框与文字间距
constexpr float kAgreeRowH   = 20.0f;   // 行高
constexpr float kAgreeFontPx = 13.0f;   // 文字字号
constexpr float kAgreeHintDur  = ui::kHintStaySec;   // 提示显示时长（秒）：单源见 UiTime.h
constexpr float kAgreeShakeDur = 0.35f; // 抖动时长（秒）

// 协议链接表（数据）：文案 + 点击打开的系统文字卡片，正文在 kTextCards 表里
struct AgreeLink {
    const char* label;
    const char* windowId;
};
const AgreeLink kAgreeLinks[] = {
    { u8"《开源协议》", "base_license" },
    { u8"《言论规范》", "base_speech" },
};
constexpr int kAgreeLinkCount = (int)(sizeof(kAgreeLinks) / sizeof(kAgreeLinks[0]));
// 版式按「前缀 + 链接1 + 顿号 + 链接2」四段排：改表必须先改这里（编译期挡住漏改）
static_assert(kAgreeLinkCount == 2, "协议链接数变化：请同步调整 agreeSeg_ 分段排布");
const char* const kAgreePrefix = u8"我已阅读并同意";
const char* const kAgreeSep    = u8"和";
const char* const kAgreeHint   = u8"请先勾选并同意《开源协议》和《言论规范》";

// 入口表（配置数据，不是绘制逻辑）：图标 / 文案 / 点击打开的系统窗口
// 换图标或改跳转只改这张表；窗口本体一律在 WindowConfig 里，页面不造窗
struct ToolEntry {
    const char* icon;
    const char* label;
    const char* windowId;
};
const ToolEntry kTools[] = {
    { UI_ICON("notice.png"),    u8"公告", "base_notice" },
    { UI_ICON("account.png"),   u8"账号", "" },   // 空 = 页面内打开账号面板
    { UI_ICON("download.png"),  u8"下载", "base_download" },
    { UI_ICON("copyright.png"), u8"版权", "base_copyright" },
    { UI_ICON("support.png"),   u8"支持", "base_support" },
};
constexpr int kToolCount = (int)(sizeof(kTools) / sizeof(kTools[0]));

} // namespace

StartPage::StartPage() {
    vwin_.id = kStartVirtualWinId;
    vwin_.visible = true;
}
StartPage::~StartPage() = default;

// ============================================================
// 生命周期
// ============================================================

void StartPage::init(Font* font, Font* smallFont, Font* bigFont, int w, int h) {
    font_ = font;
    smallFont_ = smallFont;
    bigFont_ = bigFont;
    w_ = w;
    h_ = h;
    // 接缝：注入全局 UI 上下文（文字原语 / 主题色单源）
    // 字体指针不在这里写：单源在 AppWindow::frame()（重建后不会留旧应用的悬空 Font）
    reloadAccounts();     // 先有数据再排版（选项数决定下拉是否有内容）
    // 跨重启悬浮窗 rescale（与 MainUI/GameHome 同一接缝）：
    // 必须在写新 ctx.winW/winH 之前调用——旧值即上一轮逻辑尺寸
    computeLayout();
    g_layerStack.syncToPage(scale_, w, h);
    g_uiCtx.winW = w;
    g_uiCtx.winH = h;
    g_winMgr.init();      // 注册全部悬浮窗处理器 + 文本输入系统
}

void StartPage::resize(int w, int h) {
    w_ = w;
    h_ = h;
    g_uiCtx.winW = w;
    g_uiCtx.winH = h;
    computeLayout();
    // 悬浮窗跟随缩放：宿主 AppWindow::relayoutOverlays 唯一实现
}

// ============================================================
// 数据 / 版式
// ============================================================

void StartPage::reloadAccounts() {
    // 登录态是全局单源（账号窗写入）：重载后优先选中「已登录的那个账号」
    const int preferId = g_businessCtx.accountLoggedIn ? g_businessCtx.accountId : 0;

    std::vector<LocalAccount> table;
    int nextId = 1001;
    loadLocalAccounts(table, nextId);

    names_.clear();
    ids_.clear();
    for (const auto& acc : table) {
        names_.push_back(acc.name);
        ids_.push_back(acc.id);
    }
    if (names_.empty()) {
        // 无账号：给一条占位选项，下拉仍有可见内容（选它不写登录态）
        names_.push_back(u8"暂无本地账号");
        ids_.push_back(0);
    }
    // 选项指针数组最后统一取：names_ 扩容/搬移会让先前取的 c_str() 失效
    items_.clear();
    for (const auto& n : names_) items_.push_back(n.c_str());

    sel_ = 0;
    if (preferId > 0) {
        for (int i = 0; i < (int)ids_.size(); i++) {
            if (ids_[i] == preferId) { sel_ = i; break; }
        }
    }
    if (sel_ >= (int)names_.size()) sel_ = 0;
    lastAccountId_ = g_businessCtx.accountId;
    applySelection();
}

void StartPage::applySelection() {
    // 选中哪个账号 = 以哪个账号进入（登录态全局单源，页面不另存一份）
    if (sel_ < 0 || sel_ >= (int)ids_.size()) return;
    const bool valid = ids_[sel_] > 0;
    g_businessCtx.accountLoggedIn = valid;
    g_businessCtx.accountName = valid ? names_[sel_] : std::string();
    g_businessCtx.accountId = valid ? ids_[sel_] : 0;
}

void StartPage::computeLayout() {
    scale_ = g_uiCtx.pageScale(h_);   // 逻辑高/600（下限 0.5）× 用户缩放（单源）
    g_uiCtx.scale = scale_;

    const float s = scale_;
    const float top = g_uiCtx.appTitleBarH;

    const float ctrlW = std::min(kCtrlW * s, (float)w_ - 80.0f * s);
    const float dropH = kDropH * s;
    const float enterH = kEnterH * s;
    const float gap = kCtrlGap * s;
    const float rowH = kAgreeRowH * s;
    const float stackH = dropH + gap + enterH + kAgreeGap * s + rowH;

    // 下半屏居中：竖向中心 = 可用高度的 3/4
    const float cy = top + ((float)h_ - top) * kHalfMid;
    float y = cy - stackH * 0.5f;
    const float x = ((float)w_ - ctrlW) * 0.5f;

    dropRect_ = Rect(x, y, ctrlW, dropH);
    y += dropH + gap;
    enterRect_ = Rect(x, y, ctrlW, enterH);
    y += enterH + kAgreeGap * s;

    // ---- 协议同意行：进入按钮正下方，整行水平居中 ----
    // 行内先量宽再落位：普通文字与链接同处一行，可点区必须与字形严格对齐
    const float boxW = kAgreeBox * s;
    const float boxGap = kAgreeBoxGap * s;

    // 自适应：窗口很窄时整行放不下 → 按比例降字号（下限 10），
    // 宁可字小一点也不让文字越界或被裁（不换行：一行到底语义更清楚）
    const float avail = (float)w_ - 40.0f * s;
    agreeFontPx_ = kAgreeFontPx;
    float rowW = agreeRowWidth();
    if (rowW > avail && rowW > 0.0f) {
        agreeFontPx_ = std::max(10.0f, agreeFontPx_ * avail / rowW);
        rowW = agreeRowWidth();
    }
    layoutMeasureW_ = rowW;   // 记下这次排版用的宽度（字宽一变 update 会重排）

    const float prefW = wctl::measureTextScaled(font_, kAgreePrefix, agreeFontPx_);
    const float sepW  = wctl::measureTextScaled(font_, kAgreeSep, agreeFontPx_);
    float linkW[kAgreeLinkCount];
    for (int i = 0; i < kAgreeLinkCount; i++) {
        linkW[i] = wctl::measureTextScaled(font_, kAgreeLinks[i].label, agreeFontPx_);
    }
    const float rowX = ((float)w_ - rowW) * 0.5f;

    agreeBox_ = Rect(rowX, y + (rowH - boxW) * 0.5f, boxW, boxW);
    agreeRow_ = Rect(rowX, y, rowW, rowH);
    float segX = rowX + boxW + boxGap;
    agreeSeg_[0] = Rect(segX, y, prefW, rowH);        segX += prefW;
    agreeSeg_[1] = Rect(segX, y, linkW[0], rowH);     segX += linkW[0];
    agreeSeg_[2] = Rect(segX, y, sepW, rowH);         segX += sepW;
    agreeSeg_[3] = Rect(segX, y, linkW[1], rowH);
    for (int i = 0; i < kAgreeLinkCount; i++) {
        // 可点区：字形框上下各放宽 3 个设计单位（纯字行太窄，鼠标不好点）
        const Rect& seg = agreeSeg_[i * 2 + 1];
        agreeLinkHits_[i] = Rect(seg.pos.x, seg.pos.y - 3.0f * s,
                                 seg.size.x, seg.size.y + 6.0f * s);
    }

    // ---- 右上角入口：右对齐一排（图标在上、文案在下，整块可点） ----
    const float plate = kToolPlate * s;
    const float tgap = kToolGap * s;
    const float totalW = (float)kToolCount * plate + (float)(kToolCount - 1) * tgap;
    const float tx = (float)w_ - kToolRight * s - totalW;
    const float ty = top + kToolTop * s;
    toolHits_.assign(kToolCount, Rect());
    toolPlates_.assign(kToolCount, Rect());
    for (int i = 0; i < kToolCount; i++) {
        float ix = tx + (float)i * (plate + tgap);
        toolPlates_[i] = Rect(ix, ty, plate, plate);
        toolHits_[i] = Rect(ix, ty, plate, plate + (kToolLabelGap + kToolLabelH) * s);
    }

    // 页面虚拟窗几何（下拉系统按窗口归属续期状态）
    vwin_.x = 0.0f;
    vwin_.y = 0.0f;
    vwin_.w = (float)w_;
    vwin_.h = (float)h_;

    lastUiScale_ = g_uiCtx.uiScaleEff();
    lastBarH_ = g_uiCtx.appTitleBarH;
}

// 协议行总宽：只依赖「当前字号 + 字体度量 + 缩放」，纯查询。
// 两个用途：排版落位、以及 update 里检测字宽是否变化（图集补齐后要重排）
float StartPage::agreeRowWidth() const {
    const float s = scale_;
    float w = kAgreeBox * s + kAgreeBoxGap * s;
    w += wctl::measureTextScaled(font_, kAgreePrefix, agreeFontPx_);
    w += wctl::measureTextScaled(font_, kAgreeSep, agreeFontPx_);
    for (int i = 0; i < kAgreeLinkCount; i++) {
        w += wctl::measureTextScaled(font_, kAgreeLinks[i].label, agreeFontPx_);
    }
    return w;
}

void StartPage::enterGame() {
    // 兜底：任何路径都不得绕过协议确认（按钮禁用只是提示层）
    if (!agreed_) return;
    // 游戏内核已整体删除（2026-11-17）：3D 世界内容处理器不存在，
    // 这里只切到 UI 首页（game 内容页 = GameHome），不再进入世界。
    if (AppWindow* app = currentApp()) app->requestContentSwitch("main");
}

void StartPage::toggleAgree() {
    agreed_ = !agreed_;
    agreeShake_ = 0.0f;
    agreeHintT_ = 0.0f;   // 勾了就把「请先勾选」提示收掉
}

void StartPage::openTool(int index) {
    if (index < 0 || index >= kToolCount) return;
    const char* target = kTools[index].windowId;
    if (target && target[0]) {
        // 入口只负责「开哪个窗」：窗体、遮罩、关闭策略全在 WindowConfig/handler
        g_winMgr.openWindow(target);
        return;
    }
    // 空目标 = 页面内动作：账号 → 打开登录/注册面板（唯一实现在 account/AccountPanel）
    account_panel::open(acctPanel_, ACCOUNT_LOGIN);
}

// ============================================================
// 交互
// ============================================================

void StartPage::update(Input& in) {
    // 0. 帧时钟：真实步长（秒），钳制 0~0.1s（动画与帧率解耦）
    auto nowClock = std::chrono::steady_clock::now();
    if (hasLastFrameClock_) {
        std::chrono::duration<float> d = nowClock - lastFrameClock_;
        frameDt_ = d.count();
        if (frameDt_ > 0.1f) frameDt_ = 0.1f;
        if (frameDt_ < 0.0f) frameDt_ = 0.0f;
    } else {
        frameDt_ = 0.0f;
    }
    lastFrameClock_ = nowClock;
    hasLastFrameClock_ = true;

    // 协议提示 / 抖动计时（真实 dt 驱动，与帧率解耦）
    if (agreeShake_ > 0.0f) {
        agreeShake_ -= frameDt_;
        if (agreeShake_ < 0.0f) agreeShake_ = 0.0f;
    }
    if (agreeHintT_ > 0.0f) {
        agreeHintT_ -= frameDt_;
        if (agreeHintT_ < 0.0f) agreeHintT_ = 0.0f;
    }

    // 账号窗登录/注册成功会改全局登录态 → 本页下拉跟随（页面不缓存账号表副本）
    if (g_businessCtx.accountId != lastAccountId_) {
        lastAccountId_ = g_businessCtx.accountId;
        reloadAccounts();
    }

    // 全局缩放 / 标题栏占位变化 → 一帧内重排（比生效倍率，含屏幕兜底压低）
    if (std::abs(lastUiScale_ - g_uiCtx.uiScaleEff()) > 0.0001f ||
        std::abs(lastBarH_ - g_uiCtx.appTitleBarH) > 0.5f) {
        computeLayout();
    }

    // 字体图集按需扩容：中文首次入图集前量不到真实字宽，那一次排出的
    // 协议行各分段会挤在同一 x（看起来就是「文字重叠」）。字宽一变就重排，
    // 稳定后每帧只多两次短串测量，不再重排。
    if (std::abs(agreeRowWidth() - layoutMeasureW_) > 0.5f) {
        computeLayout();
    }

    // 系统帧首：悬浮窗交互 + 文本字符流
    g_winMgr.handleInput(in);

    Vec2 m = in.mouse();
    bool uiHit = g_layerStack.hitTest(m) != nullptr ||
                 g_layerStack.hitTestBall(m) != nullptr ||
                 g_winMgr.consumedThisFrame();

    // 账号面板打开：整页锁住，输入全交面板（遮罩语义）
    if (acctPanel_.open) {
        account_panel::update(acctPanel_, in, w_, h_, uiHit);
        // 登录成功会改全局登录态 → 下拉跟随
        if (g_businessCtx.accountId != lastAccountId_) {
            lastAccountId_ = g_businessCtx.accountId;
            reloadAccounts();
        }
        enterHover_ = false;
        hoverTool_ = -1;
        return;
    }

    // 右上角入口：hover + 点击（先于主区控件，避免同帧双响应）
    hoverTool_ = -1;
    if (!uiHit) {
        for (int i = 0; i < (int)toolHits_.size(); i++) {
            if (toolHits_[i].contains(m)) { hoverTool_ = i; break; }
        }
    }
    if (hoverTool_ >= 0 && in.mousePressed(0)) {
        openTool(hoverTool_);
        return;   // 已开窗：本帧不再处理主区交互
    }

    // 下拉系统：hover / 滚轮 / 点击（命中判定全在系统内，页面不自测展开态）
    if (!uiHit) {
        g_dropdowns.updateHover(vwin_, m);
        float wheel = in.wheelDelta();
        if (wheel != 0.0f) g_dropdowns.handleWheel(vwin_, m, wheel);
        if (in.mousePressed(0)) {
            DropdownHit hit = g_dropdowns.handlePress(vwin_, m);
            if (hit.consumed) {
                if (hit.newIndex >= 0 && hit.newIndex != sel_) {
                    sel_ = hit.newIndex;
                    applySelection();
                }
                return;   // 吞点击防穿透
            }
        }
    } else {
        g_dropdowns.updateHover(vwin_, Vec2(-1e9f, -1e9f));   // 全 false = 清空 hover
    }

    // 协议行：链接优先（开窗），其次勾选框/文字（切换勾选）
    hoverAgree_ = false;
    hoverAgreeLink_ = -1;
    if (!uiHit) {
        for (int i = 0; i < kAgreeLinkCount; i++) {
            if (agreeLinkHits_[i].contains(m)) { hoverAgreeLink_ = i; break; }
        }
        if (hoverAgreeLink_ < 0) hoverAgree_ = agreeRow_.contains(m);
    }
    if (!uiHit && in.mousePressed(0)) {
        if (hoverAgreeLink_ >= 0) {
            // 协议正文是系统文字卡片窗（WindowConfig + kTextCards），页面不画正文
            g_winMgr.openWindow(kAgreeLinks[hoverAgreeLink_].windowId);
            return;
        }
        if (hoverAgree_) {
            toggleAgree();
            return;
        }
    }

    // 进入游戏：未勾选同意 → 不进入，抖一下 + 提示（严格拦截在 enterGame 内兜底）
    enterHover_ = !uiHit && enterRect_.contains(m);
    if (enterHover_ && in.mousePressed(0)) {
        if (!agreed_) {
            agreeShake_ = kAgreeShakeDur;
            agreeHintT_ = kAgreeHintDur;
        } else {
            enterGame();
        }
    }
}

// ============================================================
// 绘制
// ============================================================

void StartPage::render(RenderDevice* dev) {
    if (!dev) return;
    dev->setAAEnabled(g_uiCtx.sdfAA && g_uiCtx.baseAA);
    ThemeColors& c = currentColors();

    // 1. 底色（无背景图、无装饰）
    drawRect(dev, Rect(0.0f, 0.0f, (float)w_, (float)h_), c.bg1);

    // 2. 右上角入口：圆润底板（SDF 软边）+ 图标（ImageSystem 抗锯齿）+ 文案
    const float s = scale_;
    const float plateS = kToolPlate * s;
    float rad = plateS * 0.5f * g_uiCtx.radiusScale();   // 正圆底板（圆润参数可调）
    const float iconSize = plateS * kToolIconRatio;
    for (int i = 0; i < (int)toolPlates_.size(); i++) {
        const bool hv = (hoverTool_ == i);
        Rect plate = toolPlates_[i];
        if (hv) plate.pos.y -= 2.0f * s;   // hover 轻微上浮（只浮底板与图标，文案不动）

        // 底板：主题浅面 + 描边 + 系统阴影（承载「圆润包裹」；软边由 SDF 系统负责）
        drawShadow(dev, plate, g_uiCtx.shadowBlur(), 2.0f * s,
                   Color(0.0f, 0.0f, 0.0f, g_uiCtx.shadowAlpha() * (hv ? 1.0f : 0.7f)),
                   rad);
        drawRoundedRect(dev, plate, c.inputBg, rad);
        const Color& bc = hv ? c.accent : c.inputBorder;
        drawRoundedBorder(dev, plate, Color(bc.r, bc.g, bc.b, hv ? 0.95f : 0.85f),
                          g_uiCtx.borderWidth() * (hv ? 1.6f : 1.0f), rad);

        // 图标：烘焙 2× 显示尺寸，缩小时的面积平均滤波已消掉锯齿
        Rect iconR(plate.pos.x + (plate.size.x - iconSize) * 0.5f,
                   plate.pos.y + (plate.size.y - iconSize) * 0.5f, iconSize, iconSize);
        const ImageTex& img = g_images.load(dev, kTools[i].icon, (int)(iconSize * 2.0f));
        const Color& ic = hv ? c.accent : c.text;
        g_images.draw(dev, img, iconR, hv ? 1.0f : 0.88f, ic);

        // 文案（跟随入口块，不跟随 hover 上浮）
        // 设计字号 13：绘制层 drawTextScaled 内部已按 g_uiCtx.scale 统一缩放，
        // 此处禁止再乘 s，否则窗口越大字号按 s² 二次放大（“按比例放大有点夸张”的根因）
        float labelPx = 13.0f;
        Rect lab(toolHits_[i].pos.x,
                 toolHits_[i].pos.y + plateS + kToolLabelGap * s,
                 plate.size.x, kToolLabelH * s);
        const Color& lc = hv ? c.accent : c.text;
        wctl::drawTextScaled(dev, font_, kTools[i].label, lab,
                             Color(lc.r, lc.g, lc.b, hv ? 1.0f : 0.78f), labelPx, 1);
    }

    // 3. 进入游戏：已同意 = 强调按钮；未同意 = 禁用态（系统次按钮 + 降透明度）
    if (agreed_) {
        wctl::drawBtnAccent(dev, enterRect_, u8"进入游戏", enterHover_, 1.0f, 17.0f);
    } else {
        wctl::drawBtnSecondary(dev, enterRect_, u8"进入游戏", enterHover_, 0.6f, 17.0f);
    }

    // 3b. 协议同意行：勾选框 + 「我已阅读并同意《开源协议》《言论规范》」
    //     书名号是可点链接（打开系统文字卡片窗）；未勾选点进入 → 本行抖动 + 提示
    {
        float dcx = 0.0f;
        if (agreeShake_ > 0.0f) {
            float k = agreeShake_ / kAgreeShakeDur;                  // 1 → 0
            dcx = std::sin(agreeShake_ * 55.0f) * 4.0f * s * k;       // 幅度随剩余时间衰减
        }
        Rect box = agreeBox_;
        box.pos.x += dcx;
        wctl::drawCheck(dev, box, agreed_, hoverAgree_, 1.0f);

        const Color normal(c.text.r, c.text.g, c.text.b, 0.78f);
        const Color linkIdle(c.accent.r, c.accent.g, c.accent.b, 0.95f);
        const Color linkHot(c.accent.r, c.accent.g, c.accent.b, 1.0f);
        const float px = agreeFontPx_;   // 与版式同一字号（窄窗口会缩）
        auto shifted = [&](const Rect& r) { return Rect(r.pos.x + dcx, r.pos.y, r.size.x, r.size.y); };

        wctl::drawTextScaled(dev, font_, kAgreePrefix, shifted(agreeSeg_[0]), normal, px, 0);
        for (int i = 0; i < kAgreeLinkCount; i++) {
            wctl::drawTextScaled(dev, font_, kAgreeLinks[i].label, shifted(agreeSeg_[i * 2 + 1]),
                                 hoverAgreeLink_ == i ? linkHot : linkIdle, px, 0);
        }
        wctl::drawTextScaled(dev, font_, kAgreeSep, shifted(agreeSeg_[2]), normal, px, 0);

        // 拒绝提示（限时显示，末段淡出；位置固定在协议行下方，不推动按钮）
        if (agreeHintT_ > 0.0f) {
            float a = agreeHintT_ > 0.35f ? 1.0f : agreeHintT_ / 0.35f;
            Rect hint((float)w_ * 0.5f - 220.0f * s,
                      agreeRow_.pos.y + kAgreeRowH * s + 6.0f * s,
                      440.0f * s, 18.0f * s);
            wctl::drawTextScaled(dev, font_, kAgreeHint, hint,
                                 Color(c.danger.r, c.danger.g, c.danger.b, a), 12.5f, 1);
        }
    }

    // 4. 账号下拉（系统派发：按钮三态 + 展开浮层 + 列表滚动全归系统）
    DropdownRequest req;
    req.btnRect = dropRect_;
    req.items = items_.data();
    req.itemCount = (int)items_.size();
    req.selected = sel_;
    req.target = &sel_;          // 改选由系统直接写值（业务零代码）
    req.id = "start_account";
    req.font = font_;
    req.itemH = 32.0f * scale_;  // 列表行高（设计 32：文字按行高换算，比默认行舒服）
    // 弹出约束：不让浮层向下盖住「进入游戏」——下边界 = 按钮自身底边，
    // 系统判定向下无空间即自动翻转向上（翻转/裁剪都在系统内，页面不算位置）
    req.upBound = g_uiCtx.appTitleBarH + 8.0f * scale_;
    req.downBound = dropRect_.pos.y + dropRect_.size.y;
    g_dropdowns.draw(dev, vwin_, req, 1.0f);

    // 5. 下拉浮层（覆盖在按钮下方/上方，必须在内容之后画）
    g_dropdowns.renderPopups(dev, vwin_, 1.0f);

    // 6. 账号面板（登录/注册）：遮罩 + 白卡，压在页面之上、悬浮窗之下
    if (acctPanel_.open) account_panel::render(dev, acctPanel_, font_, 1.0f);

    // 7. 帧尾：悬浮窗系统时序
    dev->setAAEnabled(g_uiCtx.sdfAA);
    g_winMgr.frame(dev, frameDt_);
}

// ============================================================
// 文案预热（字体图集；AppWindow::frame 逐帧 ensureGlyphs）
// ============================================================

void StartPage::collectText(std::string& out) const {
    out += u8"进入游戏暂无本地账号";
    out += kAgreePrefix;
    out += kAgreeSep;
    out += kAgreeHint;
    for (int i = 0; i < kAgreeLinkCount; i++) out += kAgreeLinks[i].label;
    for (int i = 0; i < kToolCount; i++) out += kTools[i].label;
    account_panel::collectText(acctPanel_, out);
    for (const auto& n : names_) out += n;
}

} // namespace ui


