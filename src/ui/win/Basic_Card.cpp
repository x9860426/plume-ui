#include "WinHandlers.h"
#include "UiContext.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "app/AppWindow.h"
#include "ImageSystem.h"
#include "config/FpsQualityApi.hpp"
#include "../Element.h"
#include "../Theme.h"
#include "core/Assets.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui {

namespace base_card {

struct Layout {
    Rect titleRect;   // 卡片标题
    Rect sepRect;     // 标题下分隔线
    Rect closeBtn;    // 底部关闭按钮
};

static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float padX = 24.0f * s;
    L.titleRect = Rect(Vec2(win.x + padX, win.y + 18.0f * s),
                       Vec2(win.w - padX * 2.0f, 28.0f * s));
    L.sepRect = Rect(Vec2(win.x + padX, win.y + 50.0f * s),
                     Vec2(win.w - padX * 2.0f, 1.0f * s));
    float bw = 120.0f * s, bh = 36.0f * s;
    L.closeBtn = Rect(Vec2(win.x + (win.w - bw) * 0.5f,
                           win.y + win.h - bh - 18.0f * s),
                      Vec2(bw, bh));
    return L;
}

struct State {
    bool hoverClose = false;
};

static void render(RenderDevice* dev, WindowInstance& win, float alpha,
                   const char* title, const char* const* lines, int lineCount,
                   bool withQr) {
    ThemeColors& c = currentColors();
    Layout L = layout(win);
    State& st = win.getState<State>();
    float s = g_uiCtx.scale;
    wctl::drawTextScaled(dev, g_uiCtx.font, title, L.titleRect,
                         Color(c.accent.r, c.accent.g, c.accent.b, alpha), 20.0f, 0);
    drawRect(dev, L.sepRect, Color(c.groupBorder.r, c.groupBorder.g, c.groupBorder.b, alpha));
    float y = L.sepRect.pos.y + 16.0f * s;
    for (int i = 0; i < lineCount; i++) {
        Rect r(Vec2(win.x + 24.0f * s, y), Vec2(win.w - 48.0f * s, 24.0f * s));
        wctl::drawTextScaled(dev, g_uiCtx.font, lines[i], r,
                             Color(c.text.r, c.text.g, c.text.b, alpha), 15.0f, 0);
        y += 30.0f * s;
    }

    // 支持卡片：微信 / 支付宝 二维码（两枚横排，居中）
    if (withQr) {
        float qrSize = 120.0f * s, qrGap = 24.0f * s;
        float qrX = win.x + (win.w - (qrSize * 2.0f + qrGap)) * 0.5f;
        float qrY = y + 6.0f * s;
        int bakePx = (int)(qrSize * 2.0f);   // 烘焙 2× 显示尺寸，缩小由系统面积滤波
        const ImageTex& wxImg = g_images.load(dev, "assets/images/qr_wechat.png", bakePx);
        const ImageTex& aliImg = g_images.load(dev, "assets/images/qr_alipay.png", bakePx);
        g_images.draw(dev, wxImg, Rect(Vec2(qrX, qrY), Vec2(qrSize, qrSize)), alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"微信",
                             Rect(Vec2(qrX, qrY + qrSize + 4.0f * s),
                                  Vec2(qrSize, 20.0f * s)),
                             Color(c.text.r, c.text.g, c.text.b, alpha), 14.0f, 1);
        float aliX = qrX + qrSize + qrGap;
        g_images.draw(dev, aliImg, Rect(Vec2(aliX, qrY), Vec2(qrSize, qrSize)), alpha);
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"支付宝",
                             Rect(Vec2(aliX, qrY + qrSize + 4.0f * s),
                                  Vec2(qrSize, 20.0f * s)),
                             Color(c.text.r, c.text.g, c.text.b, alpha), 14.0f, 1);
    }

    wctl::drawBtnSecondary(dev, L.closeBtn, u8"关闭", st.hoverClose, alpha, 14.0f);
}

static bool click(WindowInstance& win, const Vec2& m) {
    Layout L = layout(win);
    if (L.closeBtn.contains(m)) {
        g_layerStack.closeWindow(win.id);
        return true;
    }
    return false;
}

static void hover(WindowInstance& win, const Vec2& m) {
    State& st = win.getState<State>();
    st.hoverClose = layout(win).closeBtn.contains(m);
}

} // namespace base_card

// ============================================================
// 文字卡片（版权 / 支持 / 公告 / 下载 / 开源协议 / 言论规范，同构）
//
// 收编原因：原先这 6 个窗各有 render/click/hover 三个包装函数，
// 内容与绘制逻辑混在包装里 —— 加一个卡片要抄 12 行。
// 现在：内容 = 数据（kTextCards 一行），绘制/交互 = 唯一实现（下方三个函数），
// 窗口与它的关系只在 WindowConfig 里（handlerName 统一 handler_text_card）。
// ============================================================
namespace {

struct TextCard {
    const char* windowId;              // 查表键：与 WindowConfig 的 id 一致
    const char* title;
    const char* const* lines;
    int lineCount;
    bool withQr;
};

const char* const CARD_COPYRIGHT[] = {
    u8"万象沙盒 © 2026",
    u8"本游戏使用 plume-ui 引擎",
    u8"引擎地址：github.com/x9860426/plume-ui",
    u8"技术栈",
    u8"开发语言：C++17",
    u8"图形 API：OpenGL 3.3",
    u8"UI 引擎：plume-ui (MIT)",
};

const char* const CARD_SUPPORT[] = {
    u8"感谢你对万象沙盒的支持",
    u8"QQ 群聊：680849409",
    u8"邮箱：mn19219775585@foxmail.com",
    u8"也可以在游戏内提交反馈与日志",
};

// 公告：暂无内容（只显示标题卡片；有公告时按旧格式填回这一段数组即可）
const char* const* const CARD_NOTICE = nullptr;

const char* const CARD_DOWNLOAD[] = {
    u8"当前平台：Windows x64（正在运行）",
    u8"版本：v26.12.0.31 内测",
    u8"【下载渠道】",
    u8"官网：即将开放，敬请期待",
    u8"QQ 群文件：680849409（群内获取）",
    u8"网盘：暂未开放",
    u8"【安装说明】",
    u8"解压后运行 uiengine_demo.exe；assets / themes 与之同级",
};

// 开源协议（启动页「我已阅读并同意」入口打开）
const char* const CARD_LICENSE[] = {
    u8"【商业化】",
    u8"作者有商业化打算，仅部分代码或特定版本开源。",
    u8"未经作者同意，不得将本作品或其衍生用于商业化。",
    u8"【模组】",
    u8"模组相关规则暂不限定，后续另行公布。",
    u8"【传播】",
    u8"如需大范围传播，须先放弃对该分支代码的所有权。",
    u8"【资源】",
    u8"美术、音频等资源不加密，便于查看与学习；",
    u8"但未经作者同意，禁止用于本项目之外的一切商业化。",
    u8"【其他】",
    u8"引擎 plume-ui 遵循其 MIT 协议。",
    u8"违反上述条款，作者保留追究权利。",
};

// 言论规范（与开源协议同一入口行）
const char* const CARD_SPEECH[] = {
    u8"本游戏为作者个人作品，开发中有开源代码参考与 AI 辅助。",
    u8"【欢迎】",
    u8"喜欢本游戏，作者会很开心，也欢迎分享给朋友。",
    u8"【批评】",
    u8"不喜欢完全没问题，请基于事实评价。",
    u8"可以指出哪里不好、哪里需要改，欢迎具体建议。",
    u8"【禁止】",
    u8"请不要造谣、传谣，也不要恶意诋毁。",
    u8"每个作品都带着作者的心血与想法，请尊重。",
    u8"作者尽力有限，做不到的地方请多包涵。",
    u8"反馈渠道：启动页右上角「客服」。",
};

#define CARD_LINES(a) ((int)(sizeof(a) / sizeof((a)[0])))

const TextCard kTextCards[] = {
    { "base_copyright", u8"版权",     CARD_COPYRIGHT, CARD_LINES(CARD_COPYRIGHT), false },
    { "base_support",   u8"支持",     CARD_SUPPORT,   CARD_LINES(CARD_SUPPORT),   true  },
    { "base_notice",    u8"公告",     CARD_NOTICE,    0,                          false },
    { "base_download",  u8"下载",     CARD_DOWNLOAD,  CARD_LINES(CARD_DOWNLOAD),  false },
    { "base_license",   u8"开源协议", CARD_LICENSE,   CARD_LINES(CARD_LICENSE),   false },
    { "base_speech",    u8"言论规范", CARD_SPEECH,    CARD_LINES(CARD_SPEECH),    false },
};

// 按窗口配置 id 查内容（窗口不知道自己属于哪张卡：关系只在配置表里）
static const TextCard* findCard(const WindowInstance& win) {
    const WindowConfig* cfg = FindWindowConfigByIndex(win.configIndex);
    if (!cfg || !cfg->id) return nullptr;
    for (const TextCard& card : kTextCards) {
        if (std::strcmp(card.windowId, cfg->id) == 0) return &card;
    }
    return nullptr;
}

} // namespace

void renderTextCard(RenderDevice* dev, WindowInstance& win, float alpha) {
    const TextCard* card = findCard(win);
    if (!card) return;   // 未配内容：留空卡（配置漏项应在开发期发现，不猜文案）
    base_card::render(dev, win, alpha, card->title, card->lines,
                      card->lineCount, card->withQr);
}

bool clickTextCard(WindowInstance& win, const Vec2& m) {
    return base_card::click(win, m);
}

void hoverTextCard(WindowInstance& win, const Vec2& m) {
    base_card::hover(win, m);
}

} // namespace ui