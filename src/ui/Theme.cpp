#include "Theme.h"
#include "win/UiKernelApi.h"                // kernel::refreshThemeNames（重扫后刷新名称缓存）
#include "../core/Assets.h"
#include "../platform/iface/IFileSystem.hpp"  // 主题目录 openInShell / ensureDir
#include <nlohmann/json.hpp>
#include <cctype>
#include <cstdio>
#include <vector>

namespace ui {

using json = nlohmann::json;

ThemeData g_themes[THEME_COUNT];
ThemeColors g_defaultThemeColors[THEME_COUNT];
int g_currentTheme = 0;
// 运行期主题数：内置 2 + 目录扫描成功的个数（尾部槽位不算主题）
static int g_themeCount = BUILTIN_THEME_COUNT;

int themeCount() { return g_themeCount; }

// 内置 0 号：简单明亮
static void InitSimpleStyle() {
    ThemeData& theme = g_themes[0];
    theme.name = "简单明亮";
    ThemeColors& c = theme.colors;
    c.bg1 = Color::rgb(0xf5, 0xf5, 0xf5);
    c.bg2 = Color::rgb(0xf5, 0xf5, 0xf5);
    c.bg3 = Color::rgb(0xf5, 0xf5, 0xf5);
    c.bg4 = Color::rgb(0xf5, 0xf5, 0xf5);
    c.useGradient = false;
    c.antialias = true;
    c.text = Color::rgb(0x33, 0x33, 0x33);
    c.title = Color::rgb(0x33, 0x33, 0x33);
    c.accent = Color::rgb(0x4a, 0x90, 0xd9);
    c.accent2 = Color::rgb(0x3a, 0x7b, 0xc8);
    c.btnBg1 = Color::rgb(0xe0, 0xe0, 0xe0);
    c.btnBg2 = Color::rgb(0xe0, 0xe0, 0xe0);
    c.btnHover1 = Color::rgb(0xd5, 0xd5, 0xd5);
    c.btnHover2 = Color::rgb(0xd5, 0xd5, 0xd5);
    c.btnPressed = Color::rgb(0xc0, 0xc0, 0xc0);
    c.btnText = Color::rgb(0x33, 0x33, 0x33);
    c.btnBorder = Color::rgb(0xcc, 0xcc, 0xcc);
    c.btnHoverBorder = Color::rgb(0xaa, 0xaa, 0xaa);
    c.btnRadius = 4.0f;
    c.inputBg = Color::rgb(0xff, 0xff, 0xff);
    c.inputBorder = Color::rgb(0xcc, 0xcc, 0xcc);
    c.inputText = Color::rgb(0x33, 0x33, 0x33);
    c.inputRadius = 4.0f;
    c.toggleOffBg = Color::rgb(0xcc, 0xcc, 0xcc);
    c.toggleOnBg = Color::rgb(0x4a, 0x90, 0xd9);
    c.toggleOffBorder = Color::rgb(0xbb, 0xbb, 0xbb);
    c.toggleOnBorder = Color::rgb(0x3a, 0x7b, 0xc8);
    c.toggleOffSlider = Color::rgb(0xff, 0xff, 0xff);
    c.toggleOnSlider = Color::rgb(0xff, 0xff, 0xff);
    c.toggleW = 50.0f;
    c.toggleH = 28.0f;
    c.toggleRadius = 14.0f;
    c.toggleStyle = 0;
    c.sliderGroove = Color::rgb(0xdd, 0xdd, 0xdd);
    c.sliderHandle = Color::rgb(0x4a, 0x90, 0xd9);
    c.sliderHandleBorder = Color::rgb(0x4a, 0x90, 0xd9);
    c.checkBorder = Color::rgb(0xaa, 0xaa, 0xaa);
    c.checkBg = Color::rgb(0xff, 0xff, 0xff);
    c.checkCheckedBg = Color::rgb(0x4a, 0x90, 0xd9);
    c.checkCheckedBorder = Color::rgb(0x3a, 0x7b, 0xc8);
    c.checkRadius = 3.0f;
    c.tabBg = Color::rgb(0xe8, 0xe8, 0xe8);
    c.tabSelBg = Color::rgb(0xff, 0xff, 0xff);
    c.tabText = Color::rgb(0x55, 0x55, 0x55);
    c.tabSelText = Color::rgb(0x33, 0x33, 0x33);
    c.tabRadius = 4.0f;
    c.menuBg = Color::rgb(0xf0, 0xf0, 0xf0);
    c.menuText = Color::rgb(0x33, 0x33, 0x33);
    c.menuSelBg = Color::rgb(0xe0, 0xe0, 0xe0);
    c.menuSelText = Color::rgb(0x33, 0x33, 0x33);
    c.toolbarBg = Color::rgb(0xf8, 0xf8, 0xf8);
    c.toolbarHoverBg = Color::rgb(0xe0, 0xe0, 0xe0);
    c.statusBg = Color::rgb(0xf0, 0xf0, 0xf0);
    c.statusText = Color::rgb(0x55, 0x55, 0x55);
    c.groupBorder = Color::rgb(0xcc, 0xcc, 0xcc);
    c.groupTitleBg = Color::rgb(0xff, 0xff, 0xff);
    c.groupTitle = Color::rgb(0x44, 0x44, 0x44);
    c.groupRadius = 4.0f;
    c.cardBg1 = Color::rgb(0xe0, 0xe0, 0xe0);
    c.cardBg2 = Color::rgb(0xe0, 0xe0, 0xe0);
    c.cardHoverBg1 = Color::rgb(0xd5, 0xd5, 0xd5);
    c.cardHoverBg2 = Color::rgb(0xd5, 0xd5, 0xd5);
    c.cardRadius = 4.0f;
    c.listBg = Color::rgb(0xff, 0xff, 0xff);
    c.listBorder = Color::rgb(0xcc, 0xcc, 0xcc);
    c.listText = Color::rgb(0x33, 0x33, 0x33);
    c.listSelBg = Color::rgb(0x4a, 0x90, 0xd9);

    ThemeTexts& t = theme.texts;
    t.windowTitle = "简单明亮 UI 模板";
    t.titleText = "简单 UI 模板集合";
    t.statusMsg = "就绪";
    t.cardTexts[0] = "登录窗口";
    t.cardTexts[1] = "设置窗口";
    t.cardTexts[2] = "关于窗口";
    t.cardTexts[3] = "消息盒子";
    t.demoGroupTitle = "交互控件演示";
    t.hSliderLabel = "水平滑动条：";
    t.vSliderLabel = "垂直滑动条：";
    t.toggleLabel = "自定义开关：";
    t.check1Text = "选项 1";
    t.check2Text = "选项 2";
    t.comboLabel = "下拉选择：";
    t.comboItems[0] = "选项 A";
    t.comboItems[1] = "选项 B";
    t.comboItems[2] = "选项 C";
    t.comboItems[3] = "选项 D";
    t.tab1Title = "概览";
    t.tab2Title = "列表";
    t.tab1Content = "这里可以放置任何自定义内容，所有控件自动应用极简主题。";
    t.listItems[0] = "项目 1";
    t.listItems[1] = "项目 2";
    t.listItems[2] = "项目 3";
    t.listItems[3] = "项目 4";
    t.refreshBtnText = "刷新样式";
    t.fontName = "Segoe UI";
    t.menuLabels[0] = "文件";
    t.menuLabels[1] = "视图";
    t.menuLabels[2] = "帮助";
    t.loginTitle = "欢迎回来";
    t.loginIcon = "[USER]";
    t.settingsTitle = "设置";
    t.aboutTitle = "关于";

    theme.bgType = 0;
}

// 内置 1 号：简单暗色（与明亮版同一套控件语义，只把明暗翻过来：
// 近黑底 + 亮字 + 同一支蓝强调，保证「简单」两套是同一个设计语言的两面）
static void InitSimpleDark() {
    ThemeData& theme = g_themes[1];
    theme = g_themes[0];                      // 文本/文本目录复用明亮版
    theme.name = "简单暗色";
    theme.texts.windowTitle = "简单暗色 UI 模板";
    theme.texts.titleText = "简单暗色 UI 模板集合";
    theme.bgType = 0;

    ThemeColors& c = theme.colors;
    c.bg1 = Color::rgb(0x1e, 0x1f, 0x22);
    c.bg2 = Color::rgb(0x26, 0x28, 0x2c);
    c.bg3 = Color::rgb(0x2e, 0x31, 0x36);
    c.bg4 = Color::rgb(0x38, 0x3b, 0x41);
    c.useGradient = false;
    c.antialias = true;
    c.text = Color::rgb(0xe6, 0xe8, 0xeb);
    c.title = Color::rgb(0xf2, 0xf4, 0xf7);
    c.accent = Color::rgb(0x4c, 0x8d, 0xf6);
    c.accent2 = Color::rgb(0x6b, 0xa4, 0xff);
    c.btnBg1 = Color::rgb(0x33, 0x37, 0x3d);
    c.btnBg2 = Color::rgb(0x2b, 0x2f, 0x34);
    c.btnHover1 = Color::rgb(0x3d, 0x42, 0x4a);
    c.btnHover2 = Color::rgb(0x36, 0x3a, 0x41);
    c.btnPressed = Color::rgb(0x23, 0x26, 0x2a);
    c.btnText = Color::rgb(0xe6, 0xe8, 0xeb);
    c.btnBorder = Color::rgb(0x45, 0x49, 0x4f);
    c.btnHoverBorder = Color::rgb(0x5a, 0x60, 0x68);
    c.btnRadius = 4.0f;
    c.inputBg = Color::rgb(0x1a, 0x1c, 0x1f);
    c.inputBorder = Color::rgb(0x4a, 0x4f, 0x56);
    c.inputText = Color::rgb(0xe6, 0xe8, 0xeb);
    c.inputRadius = 4.0f;
    c.toggleOffBg = Color::rgb(0x3a, 0x3e, 0x44);
    c.toggleOnBg = Color::rgb(0x4c, 0x8d, 0xf6);
    c.toggleOffBorder = Color::rgb(0x4a, 0x4f, 0x56);
    c.toggleOnBorder = Color::rgb(0x6b, 0xa4, 0xff);
    c.toggleOffSlider = Color::rgb(0xd0, 0xd4, 0xda);
    c.toggleOnSlider = Color::rgb(0xff, 0xff, 0xff);
    c.sliderGroove = Color::rgb(0x3a, 0x3e, 0x44);
    c.sliderHandle = Color::rgb(0x4c, 0x8d, 0xf6);
    c.sliderHandleBorder = Color::rgb(0x6b, 0xa4, 0xff);
    c.checkBorder = Color::rgb(0x5a, 0x60, 0x68);
    c.checkBg = Color::rgb(0x1a, 0x1c, 0x1f);
    c.checkCheckedBg = Color::rgb(0x4c, 0x8d, 0xf6);
    c.checkCheckedBorder = Color::rgb(0x6b, 0xa4, 0xff);
    c.tabBg = Color::rgb(0x2a, 0x2d, 0x32);
    c.tabSelBg = Color::rgb(0x3a, 0x3e, 0x44);
    c.tabText = Color::rgb(0xb8, 0xbe, 0xc7);
    c.tabSelText = Color::rgb(0xf2, 0xf4, 0xf7);
    c.menuBg = Color::rgb(0x24, 0x26, 0x2a);
    c.menuText = Color::rgb(0xe6, 0xe8, 0xeb);
    c.menuSelBg = Color::rgb(0x3a, 0x3e, 0x44);
    c.menuSelText = Color::rgb(0xf2, 0xf4, 0xf7);
    c.toolbarBg = Color::rgb(0x22, 0x24, 0x28);
    c.toolbarHoverBg = Color::rgb(0x33, 0x37, 0x3d);
    c.statusBg = Color::rgb(0x1a, 0x1c, 0x1f);
    c.statusText = Color::rgb(0xa8, 0xae, 0xb8);
    c.groupBorder = Color::rgb(0x45, 0x49, 0x4f);
    c.groupTitleBg = Color::rgb(0x2a, 0x2d, 0x32);
    c.groupTitle = Color::rgb(0xd6, 0xda, 0xe0);
    c.cardBg1 = Color::rgb(0x2a, 0x2d, 0x32);
    c.cardBg2 = Color::rgb(0x26, 0x28, 0x2c);
    c.cardHoverBg1 = Color::rgb(0x33, 0x37, 0x3d);
    c.cardHoverBg2 = Color::rgb(0x2a, 0x2d, 0x32);
    c.listBg = Color::rgb(0x1f, 0x21, 0x25);
    c.listBorder = Color::rgb(0x45, 0x49, 0x4f);
    c.listText = Color::rgb(0xe6, 0xe8, 0xeb);
    c.listSelBg = Color::rgb(0x4c, 0x8d, 0xf6);
}

static json colorToJson(const Color& c) {
    return json::array({c.r, c.g, c.b});
}

static Color jsonToColor(const json& j) {
    if (j.is_array() && j.size() >= 3) {
        return Color::rgb(j[0].get<int>(), j[1].get<int>(), j[2].get<int>());
    }
    return Color::rgb(0, 0, 0);
}

static json themeToJson(const ThemeData& theme) {
    json j;
    j["name"] = theme.name;
    j["bgType"] = theme.bgType;

    const ThemeColors& c = theme.colors;
    json& colors = j["colors"];
    colors["bg1"] = colorToJson(c.bg1);
    colors["bg2"] = colorToJson(c.bg2);
    colors["bg3"] = colorToJson(c.bg3);
    colors["bg4"] = colorToJson(c.bg4);
    colors["useGradient"] = c.useGradient;
    colors["antialias"] = c.antialias;
    colors["text"] = colorToJson(c.text);
    colors["title"] = colorToJson(c.title);
    colors["accent"] = colorToJson(c.accent);
    colors["accent2"] = colorToJson(c.accent2);
    colors["btnBg1"] = colorToJson(c.btnBg1);
    colors["btnBg2"] = colorToJson(c.btnBg2);
    colors["btnHover1"] = colorToJson(c.btnHover1);
    colors["btnHover2"] = colorToJson(c.btnHover2);
    colors["btnPressed"] = colorToJson(c.btnPressed);
    colors["btnText"] = colorToJson(c.btnText);
    colors["btnBorder"] = colorToJson(c.btnBorder);
    colors["btnHoverBorder"] = colorToJson(c.btnHoverBorder);
    colors["btnRadius"] = c.btnRadius;
    colors["inputBg"] = colorToJson(c.inputBg);
    colors["inputBorder"] = colorToJson(c.inputBorder);
    colors["inputText"] = colorToJson(c.inputText);
    colors["inputRadius"] = c.inputRadius;
    colors["toggleOffBg"] = colorToJson(c.toggleOffBg);
    colors["toggleOnBg"] = colorToJson(c.toggleOnBg);
    colors["toggleOffBorder"] = colorToJson(c.toggleOffBorder);
    colors["toggleOnBorder"] = colorToJson(c.toggleOnBorder);
    colors["toggleOffSlider"] = colorToJson(c.toggleOffSlider);
    colors["toggleOnSlider"] = colorToJson(c.toggleOnSlider);
    colors["toggleW"] = c.toggleW;
    colors["toggleH"] = c.toggleH;
    colors["toggleRadius"] = c.toggleRadius;
    colors["toggleStyle"] = c.toggleStyle;
    colors["sliderGroove"] = colorToJson(c.sliderGroove);
    colors["sliderHandle"] = colorToJson(c.sliderHandle);
    colors["sliderHandleBorder"] = colorToJson(c.sliderHandleBorder);
    colors["checkBorder"] = colorToJson(c.checkBorder);
    colors["checkBg"] = colorToJson(c.checkBg);
    colors["checkCheckedBg"] = colorToJson(c.checkCheckedBg);
    colors["checkCheckedBorder"] = colorToJson(c.checkCheckedBorder);
    colors["checkRadius"] = c.checkRadius;
    colors["tabBg"] = colorToJson(c.tabBg);
    colors["tabSelBg"] = colorToJson(c.tabSelBg);
    colors["tabText"] = colorToJson(c.tabText);
    colors["tabSelText"] = colorToJson(c.tabSelText);
    colors["tabRadius"] = c.tabRadius;
    colors["menuBg"] = colorToJson(c.menuBg);
    colors["menuText"] = colorToJson(c.menuText);
    colors["menuSelBg"] = colorToJson(c.menuSelBg);
    colors["menuSelText"] = colorToJson(c.menuSelText);
    colors["toolbarBg"] = colorToJson(c.toolbarBg);
    colors["toolbarHoverBg"] = colorToJson(c.toolbarHoverBg);
    colors["statusBg"] = colorToJson(c.statusBg);
    colors["statusText"] = colorToJson(c.statusText);
    colors["groupBorder"] = colorToJson(c.groupBorder);
    colors["groupTitleBg"] = colorToJson(c.groupTitleBg);
    colors["groupTitle"] = colorToJson(c.groupTitle);
    colors["groupRadius"] = c.groupRadius;
    colors["cardBg1"] = colorToJson(c.cardBg1);
    colors["cardBg2"] = colorToJson(c.cardBg2);
    colors["cardHoverBg1"] = colorToJson(c.cardHoverBg1);
    colors["cardHoverBg2"] = colorToJson(c.cardHoverBg2);
    colors["cardRadius"] = c.cardRadius;
    colors["listBg"] = colorToJson(c.listBg);
    colors["listBorder"] = colorToJson(c.listBorder);
    colors["listText"] = colorToJson(c.listText);
    colors["listSelBg"] = colorToJson(c.listSelBg);
    // 开发叠加层（工具条 / 查看面板）：黑白默认，主题可覆盖
    colors["devOverlayBg"] = colorToJson(c.devOverlayBg);
    colors["devOverlayText"] = colorToJson(c.devOverlayText);
    // 层级图三层底色（警告 / 项目 / 底层）
    colors["layerWarnBg"] = colorToJson(c.layerWarnBg);
    colors["layerProjBg"] = colorToJson(c.layerProjBg);
    colors["layerBaseBg"] = colorToJson(c.layerBaseBg);
    colors["layerBandText"] = colorToJson(c.layerBandText);
    colors["layerCellBg"] = colorToJson(c.layerCellBg);
    colors["layerPlateBg"] = colorToJson(c.layerPlateBg);
    colors["layerPlateAddBg"] = colorToJson(c.layerPlateAddBg);
    colors["layerPlateGameBg"] = colorToJson(c.layerPlateGameBg);

    const ThemeTexts& t = theme.texts;
    json& texts = j["texts"];
    texts["windowTitle"] = t.windowTitle;
    texts["titleText"] = t.titleText;
    texts["statusMsg"] = t.statusMsg;
    texts["cardTexts"] = json::array({t.cardTexts[0], t.cardTexts[1], t.cardTexts[2], t.cardTexts[3]});
    texts["demoGroupTitle"] = t.demoGroupTitle;
    texts["hSliderLabel"] = t.hSliderLabel;
    texts["vSliderLabel"] = t.vSliderLabel;
    texts["toggleLabel"] = t.toggleLabel;
    texts["check1Text"] = t.check1Text;
    texts["check2Text"] = t.check2Text;
    texts["comboLabel"] = t.comboLabel;
    texts["comboItems"] = json::array({t.comboItems[0], t.comboItems[1], t.comboItems[2], t.comboItems[3]});
    texts["tab1Title"] = t.tab1Title;
    texts["tab2Title"] = t.tab2Title;
    texts["tab1Content"] = t.tab1Content;
    texts["listItems"] = json::array({t.listItems[0], t.listItems[1], t.listItems[2], t.listItems[3]});
    texts["refreshBtnText"] = t.refreshBtnText;
    texts["fontName"] = t.fontName;
    texts["menuLabels"] = json::array({t.menuLabels[0], t.menuLabels[1], t.menuLabels[2]});
    texts["loginTitle"] = t.loginTitle;
    texts["loginIcon"] = t.loginIcon;
    texts["settingsTitle"] = t.settingsTitle;
    texts["aboutTitle"] = t.aboutTitle;

    return j;
}

static void jsonToTheme(const json& j, ThemeData& theme) {
    if (j.contains("name")) theme.name = j["name"].get<std::string>();
    if (j.contains("bgType")) theme.bgType = j["bgType"].get<int>();

    if (j.contains("colors")) {
        const json& c = j["colors"];
        ThemeColors& col = theme.colors;
        if (c.contains("bg1")) col.bg1 = jsonToColor(c["bg1"]);
        if (c.contains("bg2")) col.bg2 = jsonToColor(c["bg2"]);
        if (c.contains("bg3")) col.bg3 = jsonToColor(c["bg3"]);
        if (c.contains("bg4")) col.bg4 = jsonToColor(c["bg4"]);
        if (c.contains("useGradient")) col.useGradient = c["useGradient"].get<bool>();
        if (c.contains("antialias")) col.antialias = c["antialias"].get<bool>();
        if (c.contains("text")) col.text = jsonToColor(c["text"]);
        if (c.contains("title")) col.title = jsonToColor(c["title"]);
        if (c.contains("accent")) col.accent = jsonToColor(c["accent"]);
        if (c.contains("accent2")) col.accent2 = jsonToColor(c["accent2"]);
        if (c.contains("btnBg1")) col.btnBg1 = jsonToColor(c["btnBg1"]);
        if (c.contains("btnBg2")) col.btnBg2 = jsonToColor(c["btnBg2"]);
        if (c.contains("btnHover1")) col.btnHover1 = jsonToColor(c["btnHover1"]);
        if (c.contains("btnHover2")) col.btnHover2 = jsonToColor(c["btnHover2"]);
        if (c.contains("btnPressed")) col.btnPressed = jsonToColor(c["btnPressed"]);
        if (c.contains("btnText")) col.btnText = jsonToColor(c["btnText"]);
        if (c.contains("btnBorder")) col.btnBorder = jsonToColor(c["btnBorder"]);
        if (c.contains("btnHoverBorder")) col.btnHoverBorder = jsonToColor(c["btnHoverBorder"]);
        // 按钮形状不归主题管（2026-12-05 用户拍板）：旧版主题 JSON 里写死的
        // btnRadius / toggleStyle 会把「控件风格」页的设置顶掉（历史残留），
        // 这里一律忽略，只按代码默认值走；换主题只换颜色。
        col.btnRadius   = 4.0f;
        col.toggleStyle = 0;
        if (c.contains("inputBg")) col.inputBg = jsonToColor(c["inputBg"]);
        if (c.contains("inputBorder")) col.inputBorder = jsonToColor(c["inputBorder"]);
        if (c.contains("inputText")) col.inputText = jsonToColor(c["inputText"]);
        if (c.contains("inputRadius")) col.inputRadius = c["inputRadius"].get<float>();
        if (c.contains("toggleOffBg")) col.toggleOffBg = jsonToColor(c["toggleOffBg"]);
        if (c.contains("toggleOnBg")) col.toggleOnBg = jsonToColor(c["toggleOnBg"]);
        if (c.contains("toggleOffBorder")) col.toggleOffBorder = jsonToColor(c["toggleOffBorder"]);
        if (c.contains("toggleOnBorder")) col.toggleOnBorder = jsonToColor(c["toggleOnBorder"]);
        if (c.contains("toggleOffSlider")) col.toggleOffSlider = jsonToColor(c["toggleOffSlider"]);
        if (c.contains("toggleOnSlider")) col.toggleOnSlider = jsonToColor(c["toggleOnSlider"]);
        if (c.contains("toggleW")) col.toggleW = c["toggleW"].get<float>();
        if (c.contains("toggleH")) col.toggleH = c["toggleH"].get<float>();
        if (c.contains("toggleRadius")) col.toggleRadius = c["toggleRadius"].get<float>();
        // toggleStyle 已不作为主题字段读取（同上：开关形状归「控件风格」，主题只给颜色）。
        if (c.contains("sliderGroove")) col.sliderGroove = jsonToColor(c["sliderGroove"]);
        if (c.contains("sliderHandle")) col.sliderHandle = jsonToColor(c["sliderHandle"]);
        if (c.contains("sliderHandleBorder")) col.sliderHandleBorder = jsonToColor(c["sliderHandleBorder"]);
        if (c.contains("checkBorder")) col.checkBorder = jsonToColor(c["checkBorder"]);
        if (c.contains("checkBg")) col.checkBg = jsonToColor(c["checkBg"]);
        if (c.contains("checkCheckedBg")) col.checkCheckedBg = jsonToColor(c["checkCheckedBg"]);
        if (c.contains("checkCheckedBorder")) col.checkCheckedBorder = jsonToColor(c["checkCheckedBorder"]);
        if (c.contains("checkRadius")) col.checkRadius = c["checkRadius"].get<float>();
        if (c.contains("tabBg")) col.tabBg = jsonToColor(c["tabBg"]);
        if (c.contains("tabSelBg")) col.tabSelBg = jsonToColor(c["tabSelBg"]);
        if (c.contains("tabText")) col.tabText = jsonToColor(c["tabText"]);
        if (c.contains("tabSelText")) col.tabSelText = jsonToColor(c["tabSelText"]);
        if (c.contains("tabRadius")) col.tabRadius = c["tabRadius"].get<float>();
        if (c.contains("menuBg")) col.menuBg = jsonToColor(c["menuBg"]);
        if (c.contains("menuText")) col.menuText = jsonToColor(c["menuText"]);
        if (c.contains("menuSelBg")) col.menuSelBg = jsonToColor(c["menuSelBg"]);
        if (c.contains("menuSelText")) col.menuSelText = jsonToColor(c["menuSelText"]);
        if (c.contains("toolbarBg")) col.toolbarBg = jsonToColor(c["toolbarBg"]);
        if (c.contains("toolbarHoverBg")) col.toolbarHoverBg = jsonToColor(c["toolbarHoverBg"]);
        if (c.contains("statusBg")) col.statusBg = jsonToColor(c["statusBg"]);
        if (c.contains("statusText")) col.statusText = jsonToColor(c["statusText"]);
        if (c.contains("groupBorder")) col.groupBorder = jsonToColor(c["groupBorder"]);
        if (c.contains("groupTitleBg")) col.groupTitleBg = jsonToColor(c["groupTitleBg"]);
        if (c.contains("groupTitle")) col.groupTitle = jsonToColor(c["groupTitle"]);
        if (c.contains("groupRadius")) col.groupRadius = c["groupRadius"].get<float>();
        if (c.contains("cardBg1")) col.cardBg1 = jsonToColor(c["cardBg1"]);
        if (c.contains("cardBg2")) col.cardBg2 = jsonToColor(c["cardBg2"]);
        if (c.contains("cardHoverBg1")) col.cardHoverBg1 = jsonToColor(c["cardHoverBg1"]);
        if (c.contains("cardHoverBg2")) col.cardHoverBg2 = jsonToColor(c["cardHoverBg2"]);
        if (c.contains("cardRadius")) col.cardRadius = c["cardRadius"].get<float>();
        if (c.contains("listBg")) col.listBg = jsonToColor(c["listBg"]);
        if (c.contains("listBorder")) col.listBorder = jsonToColor(c["listBorder"]);
        if (c.contains("listText")) col.listText = jsonToColor(c["listText"]);
        if (c.contains("listSelBg")) col.listSelBg = jsonToColor(c["listSelBg"]);
        if (c.contains("devOverlayBg")) col.devOverlayBg = jsonToColor(c["devOverlayBg"]);
        if (c.contains("devOverlayText")) col.devOverlayText = jsonToColor(c["devOverlayText"]);
        if (c.contains("layerWarnBg")) col.layerWarnBg = jsonToColor(c["layerWarnBg"]);
        if (c.contains("layerProjBg")) col.layerProjBg = jsonToColor(c["layerProjBg"]);
        if (c.contains("layerBaseBg")) col.layerBaseBg = jsonToColor(c["layerBaseBg"]);
        if (c.contains("layerBandText")) col.layerBandText = jsonToColor(c["layerBandText"]);
        if (c.contains("layerCellBg")) col.layerCellBg = jsonToColor(c["layerCellBg"]);
        if (c.contains("layerPlateBg")) col.layerPlateBg = jsonToColor(c["layerPlateBg"]);
        if (c.contains("layerPlateAddBg")) col.layerPlateAddBg = jsonToColor(c["layerPlateAddBg"]);
        if (c.contains("layerPlateGameBg")) col.layerPlateGameBg = jsonToColor(c["layerPlateGameBg"]);
    }

    if (j.contains("texts")) {
        const json& t = j["texts"];
        ThemeTexts& txt = theme.texts;
        if (t.contains("windowTitle")) txt.windowTitle = t["windowTitle"].get<std::string>();
        if (t.contains("titleText")) txt.titleText = t["titleText"].get<std::string>();
        if (t.contains("statusMsg")) txt.statusMsg = t["statusMsg"].get<std::string>();
        if (t.contains("cardTexts") && t["cardTexts"].is_array()) {
            for (int i = 0; i < 4 && i < (int)t["cardTexts"].size(); i++)
                txt.cardTexts[i] = t["cardTexts"][i].get<std::string>();
        }
        if (t.contains("demoGroupTitle")) txt.demoGroupTitle = t["demoGroupTitle"].get<std::string>();
        if (t.contains("hSliderLabel")) txt.hSliderLabel = t["hSliderLabel"].get<std::string>();
        if (t.contains("vSliderLabel")) txt.vSliderLabel = t["vSliderLabel"].get<std::string>();
        if (t.contains("toggleLabel")) txt.toggleLabel = t["toggleLabel"].get<std::string>();
        if (t.contains("check1Text")) txt.check1Text = t["check1Text"].get<std::string>();
        if (t.contains("check2Text")) txt.check2Text = t["check2Text"].get<std::string>();
        if (t.contains("comboLabel")) txt.comboLabel = t["comboLabel"].get<std::string>();
        if (t.contains("comboItems") && t["comboItems"].is_array()) {
            for (int i = 0; i < 4 && i < (int)t["comboItems"].size(); i++)
                txt.comboItems[i] = t["comboItems"][i].get<std::string>();
        }
        if (t.contains("tab1Title")) txt.tab1Title = t["tab1Title"].get<std::string>();
        if (t.contains("tab2Title")) txt.tab2Title = t["tab2Title"].get<std::string>();
        if (t.contains("tab1Content")) txt.tab1Content = t["tab1Content"].get<std::string>();
        if (t.contains("listItems") && t["listItems"].is_array()) {
            for (int i = 0; i < 4 && i < (int)t["listItems"].size(); i++)
                txt.listItems[i] = t["listItems"][i].get<std::string>();
        }
        if (t.contains("refreshBtnText")) txt.refreshBtnText = t["refreshBtnText"].get<std::string>();
        if (t.contains("fontName")) txt.fontName = t["fontName"].get<std::string>();
        if (t.contains("menuLabels") && t["menuLabels"].is_array()) {
            for (int i = 0; i < 3 && i < (int)t["menuLabels"].size(); i++)
                txt.menuLabels[i] = t["menuLabels"][i].get<std::string>();
        }
        if (t.contains("loginTitle")) txt.loginTitle = t["loginTitle"].get<std::string>();
        if (t.contains("loginIcon")) txt.loginIcon = t["loginIcon"].get<std::string>();
        if (t.contains("settingsTitle")) txt.settingsTitle = t["settingsTitle"].get<std::string>();
        if (t.contains("aboutTitle")) txt.aboutTitle = t["aboutTitle"].get<std::string>();
    }
}

// 内置基线（出厂的两套「简单」）：第一次 InitThemes 在读目录之前拍快照，
// Rescan 靠它回滚内置主题（配色 + 文本 + 名称），再按目录重扫其余主题。
static ThemeData s_builtinThemes[BUILTIN_THEME_COUNT];
static bool s_builtinReady = false;

// 槽位背后的主题文件（绝对路径；内置两套恒空）。数据窗按文件删/改名只读这里。
static std::string g_themeFiles[THEME_COUNT];

// 目录主题清空：槽位回到干净的默认值（不残留上一次加载的配色/名字）
static void ClearFileThemes() {
    for (int i = BUILTIN_THEME_COUNT; i < THEME_COUNT; i++) {
        g_themes[i] = ThemeData{};
        g_themes[i].name.clear();
        g_themeFiles[i].clear();
    }
    g_themeCount = BUILTIN_THEME_COUNT;
}

void InitThemes() {
    InitSimpleStyle();
    InitSimpleDark();
    ClearFileThemes();
    if (!s_builtinReady) {
        for (int i = 0; i < BUILTIN_THEME_COUNT; i++) s_builtinThemes[i] = g_themes[i];
        s_builtinReady = true;
    }
    LoadThemesFromJSON();
    for (int i = 0; i < THEME_COUNT; i++) {
        g_defaultThemeColors[i] = g_themes[i].colors;
    }
    if (g_currentTheme >= g_themeCount) g_currentTheme = 0;
}

// 主题目录扫描：themes/ 下任何 *.json 都当候选，按文件名顺序占 2 号以后的槽；
// 名字优先取 JSON 的 "name" 字段，缺省用文件名（去掉目录和扩展名）。
// 解析失败 / 空文件 / 非 JSON → 直接跳过（不占槽、不报错），坏文件不顶内置主题。
void LoadThemesFromJSON() {
    // 读目录统一走 ui::listFiles（全项目唯一入口），只收 .json
    const std::vector<std::string> files = ui::listFiles("themes", ".json");
    int slot = BUILTIN_THEME_COUNT;
    for (size_t k = 0; k < files.size() && slot < THEME_COUNT; k++) {
        const std::string& f = files[k];
        const size_t dot = f.find_last_of('.');
        if (dot == std::string::npos) continue;
        std::string text;
        if (!readFileUtf8(f.c_str(), text) || text.empty()) continue;
        try {
            json j = json::parse(text);
            ThemeData& t = g_themes[slot];
            jsonToTheme(j, t);
            if (t.name.empty()) {
                const size_t slash = f.find_last_of("/\\");
                const size_t from = (slash == std::string::npos) ? 0 : slash + 1;
                t.name = f.substr(from, dot - from);
            }
            g_themeFiles[slot] = f;   // 槽位 ⇄ 文件的唯一登记处（数据窗读 ThemeFileOf）
            slot++;
        } catch (...) {
            // 无效/损坏的主题：忽略，继续看下一个文件
        }
    }
    g_themeCount = slot;
}

// 重新扫描：内置两套回出厂值，其余槽位清空后按目录重读；坏文件丢弃
void RescanThemes() {
    if (!s_builtinReady) { InitThemes(); return; }
    for (int i = 0; i < BUILTIN_THEME_COUNT; i++) g_themes[i] = s_builtinThemes[i];
    ClearFileThemes();
    LoadThemesFromJSON();
    if (g_currentTheme >= g_themeCount) g_currentTheme = 0;
    kernel::refreshThemeNames();
}

bool OpenThemesDir() {
    // 打开目录统一走 ui::openDirInShell（唯一入口：不存在先建再开）
    return ui::openDirInShell("themes");
}

const char* ThemeFileOf(int index) {
    if (index < 0 || index >= THEME_COUNT) return "";
    return g_themeFiles[index].c_str();
}

// 改昵称：只动 JSON 的 "name"，文件名（= ID）保留 —— 换名字不该让 system/settings 里
// 记着的路径失效。逐字段原样写回（json → 只改 name → 落盘），其余键值与顺序语义不变。
bool SetThemeName(int index, const std::string& name) {
    if (index < 0 || index >= THEME_COUNT || name.empty()) return false;
    const std::string file = g_themeFiles[index];
    if (file.empty()) return false;                  // 内置主题没有文件
    std::string text;
    if (!readFileUtf8(file.c_str(), text) || text.empty()) return false;
    try {
        json j = json::parse(text);
        j["name"] = name;
        if (!writeFileUtf8(file.c_str(), j.dump(2))) return false;
    } catch (...) {
        return false;
    }
    return true;
}

bool ExportThemeToFile(int index, const std::string& filePath) {
    if (index < 0 || index >= g_themeCount || filePath.empty()) return false;
    json j = themeToJson(g_themes[index]);
    return writeFileUtf8(filePath.c_str(), j.dump(2));

}

bool ImportThemeFromFile(int index, const std::string& filePath) {
    if (index < 0 || index >= g_themeCount || filePath.empty()) return false;
    std::string text;
    if (!readFileUtf8(filePath.c_str(), text)) return false;
    try {
        json j = json::parse(text);
        jsonToTheme(j, g_themes[index]);   // 名称/背景类型/颜色/文本整体应用
        return true;
    } catch (...) {
        return false;   // JSON 损坏/格式错误：保持原主题不变
    }
}

// ---- 主题索引切换（唯一写路径，见 Theme.h 声明）----
// 越界（按运行期主题数，不是槽位容量）或未变化返回 false（幂等）；
// 绘制侧读单源，赋值即全引擎生效。
bool setCurrentTheme(int index) {
    if (index < 0 || index >= g_themeCount || index == g_currentTheme) return false;
    g_currentTheme = index;
    return true;
}

// ---- 主题风格循环切换（相对偏移入口）----
// delta 可正可负：先按运行期主题数取模再补一次，保证负偏移也落在
// [0, g_themeCount) —— 直接 `(i + delta) % COUNT` 在 C++ 里对负数得负值，
// 会把 g_currentTheme 写成负数、之后 g_themes[-1] 越界读。
const char* cycleTheme(int delta) {
    const int n = (g_themeCount > 0) ? g_themeCount : 1;
    int next = (g_currentTheme + delta) % n;
    if (next < 0) next += n;
    setCurrentTheme(next);
    return g_themes[g_currentTheme].name.c_str();
}

// ============================================================
// 开发页暗色主题（模组编辑页专用）
// ------------------------------------------------------------
// 设计依据：
//  · Material 暗色主题 —— 层级用「更亮的表面」表达，而不是更重的阴影；
//    高强调文字 87% 不透明、次强调 60%、禁用 38%；暗色底不要用纯黑。
//  · 玻璃/半透明面板的可用性经验 —— 低于 40% 的填充会被背景吃掉，
//    文字容器建议 50% 以上；半透明层底下要先压一层 scrim 把背景压平，
//    否则对比度会随背景飘；浅色玻璃上必须配深色字，白字读不出来。
// 所以这里定成四层结构（越靠前越亮、越不透明）：
//   L0 scrim   rgb(6,8,11)    @0.45   —— 压平游戏画面，稳定对比度
//   L1 panel   rgb(22,27,36)  @0.62   —— 左栏 / 右栏的大圆角包裹
//   L2 card    rgb(28,34,45)  @0.55   —— 面板内部的小块
//   L3 field   rgb(15,20,27)  @0.62   —— 输入框 / 预览视口（深坑）
//   白色控件   rgb(255,255,255)@0.45→0.38 —— 按钮，深色字
// 文字对比（合成后实测区间）：面板上浅字 ≈ 9~11:1，白玻璃上深字 ≈ 4.8:1。
// ============================================================
ThemeColors MakeDevDarkTheme() {
    ThemeColors t = currentColors();

    // ---- L0/L1：底色与面板（近黑 + 蓝调，不是纯黑）----
    t.bg1 = Color(0.024f, 0.031f, 0.043f, 0.40f);
    t.bg2 = Color(0.043f, 0.055f, 0.075f, 0.40f);
    t.bg3 = Color(0.059f, 0.074f, 0.098f, 0.40f);
    t.bg4 = Color(0.075f, 0.094f, 0.125f, 0.40f);
    t.useGradient = false;

    // ---- 文字：不用纯白，按 Material 的强调层级分三档 ----
    t.text       = Color(0.890f, 0.906f, 0.937f, 1.0f);   // 正文 87%
    t.title      = Color(0.953f, 0.961f, 0.976f, 1.0f);   // 标题
    t.accent     = Color(0.298f, 0.522f, 0.949f, 1.0f);   // 主强调 #4C85F2
    t.accent2    = Color(0.447f, 0.627f, 0.980f, 1.0f);   // 同色相更亮一档（渐变别跨色相）
    t.danger     = Color(0.941f, 0.322f, 0.322f, 1.0f);   // 删除/警告 #F05252

    // ---- 白色玻璃控件：填充 ≈60% 透明，字走深色 ----
    t.btnBg1         = Color(0.960f, 0.965f, 0.980f, 1.0f);  // 纯白底，透明度由调用方 kCtlA=0.55 控制
    t.btnBg2         = Color(0.880f, 0.898f, 0.930f, 1.0f);
    t.btnHover1      = Color(1.000f, 1.000f, 1.000f, 1.0f);
    t.btnHover2      = Color(0.940f, 0.950f, 0.970f, 1.0f);
    t.btnPressed     = Color(0.700f, 0.730f, 0.780f, 1.0f);
    t.btnText        = Color(0.000f, 0.000f, 0.000f, 1.0f);   // 按钮字：纯黑，50% 白底上不掺白
    t.btnBorder      = Color(0.055f, 0.070f, 0.090f, 1.0f);   // 浅底上一圈暗边定形
    t.btnHoverBorder = Color(0.447f, 0.627f, 0.980f, 0.60f);  // hover 走蓝边
    // 按钮圆角归「控件风格 / 圆角强度」管，主题（包括这套开发页暗色）不许改形状
    t.btnRadius      = 4.0f;

    // ---- L3：输入框 / 深坑控件（浅字）----
    t.inputBg     = Color(0.059f, 0.078f, 0.106f, 1.0f);   // 深色坑：a 通道被 wctl 忽略，靠调用方 alpha 控制
    t.inputBorder = Color(0.850f, 0.880f, 0.930f, 1.0f);
    t.inputText   = Color(0.937f, 0.953f, 0.976f, 1.0f);
    t.inputRadius = 6.0f;

    // ---- 开关 / 滑块 / 勾选（状态色只用一个强调蓝）----
    t.toggleOffBg     = Color(1.000f, 1.000f, 1.000f, 0.045f);
    t.toggleOnBg      = Color(0.298f, 0.522f, 0.949f, 0.65f);
    t.toggleOffBorder = Color(1.000f, 1.000f, 1.000f, 0.18f);
    t.toggleOnBorder  = Color(0.447f, 0.627f, 0.980f, 0.40f);
    t.toggleOffSlider = Color(0.780f, 0.808f, 0.855f, 1.0f);
    t.toggleOnSlider  = Color(0.980f, 0.985f, 0.995f, 1.0f);
    t.sliderGroove       = Color(0.850f, 0.880f, 0.930f, 0.16f);
    t.sliderHandle       = Color(0.447f, 0.627f, 0.980f, 1.0f);
    t.sliderHandleBorder = Color(0.035f, 0.043f, 0.055f, 0.30f);
    t.checkBorder        = Color(1.000f, 1.000f, 1.000f, 0.20f);
    t.checkBg            = Color(1.000f, 1.000f, 1.000f, 0.045f);
    t.checkCheckedBg     = Color(0.298f, 0.522f, 0.949f, 0.75f);
    t.checkCheckedBorder = Color(0.447f, 0.627f, 0.980f, 0.80f);

    // ---- 页签：未选＝L2 卡片，选中＝强调色 ----
    t.tabBg      = Color(1.000f, 1.000f, 1.000f, 0.035f);
    t.tabSelBg   = Color(0.298f, 0.522f, 0.949f, 0.60f);
    t.tabText    = Color(0.890f, 0.906f, 0.937f, 1.0f);
    t.tabSelText = Color(1.000f, 1.000f, 1.000f, 1.0f);
    t.tabRadius  = 6.0f;

    // ---- 菜单 / 工具条 / 状态栏 ----
    t.menuBg        = Color(0.043f, 0.055f, 0.075f, 0.40f);
    t.menuText      = Color(0.850f, 0.870f, 0.905f, 1.0f);
    t.menuSelBg     = Color(0.298f, 0.522f, 0.949f, 0.40f);
    t.menuSelText   = Color(1.000f, 1.000f, 1.000f, 1.0f);
    t.toolbarBg     = Color(0.043f, 0.055f, 0.075f, 0.40f);
    t.toolbarHoverBg= Color(0.110f, 0.133f, 0.176f, 0.65f);
    t.statusBg      = Color(0.043f, 0.055f, 0.075f, 0.40f);
    t.statusText    = Color(0.720f, 0.750f, 0.800f, 1.0f);

    // ---- 分组线 / 卡片 / 列表 ----
    t.groupBorder   = Color(0.850f, 0.880f, 0.930f, 0.09f);
    t.groupTitleBg  = Color(0.850f, 0.880f, 0.930f, 0.03f);
    t.groupTitle    = Color(0.788f, 0.816f, 0.863f, 1.0f);
    t.groupRadius   = 8.0f;
    t.cardBg1       = Color(1.000f, 1.000f, 1.000f, 0.035f);
    t.cardBg2       = Color(1.000f, 1.000f, 1.000f, 0.025f);
    t.cardHoverBg1  = Color(1.000f, 1.000f, 1.000f, 0.090f);
    t.cardHoverBg2  = Color(1.000f, 1.000f, 1.000f, 0.070f);
    t.cardRadius    = 8.0f;
    t.listBg        = Color(1.000f, 1.000f, 1.000f, 0.060f);   // 包裹：中性白提亮（还原）
    t.listBorder    = Color(0.850f, 0.880f, 0.930f, 0.12f);
    t.listText      = Color(0.855f, 0.878f, 0.914f, 1.0f);
    t.listSelBg     = Color(0.298f, 0.522f, 0.949f, 0.40f);
    return t;
}
} // namespace ui