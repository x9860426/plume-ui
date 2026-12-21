#pragma once
#include "../core/Math.h"
#include <cstdint>
#include <string>

namespace ui {

// 主题槽位容量（数组尺寸）：内置 2 套 + 目录扫描槽位。
// 内置只有 2 套（简单明亮 / 简单暗色），写在 C++ 里；其余主题一律来自
// exe 同级 themes/*.json，名字直接读 JSON 的 "name" 字段（缺省用文件名），
// C++ 不再维护固定名字表——加风格只需要丢一个 json 文件。
#define THEME_COUNT 64
#define BUILTIN_THEME_COUNT 2

struct ThemeColors {
    Color bg1, bg2, bg3, bg4;
    bool useGradient = false;
    bool antialias = true;

    Color text, title, accent, accent2;
    // 危险色（关闭按钮 hover/警告标题等），主题未指定时用统一默认红
    Color danger = Color::rgb(0xd9, 0x45, 0x4a);
    Color success = Color::rgb(0x35, 0xb3, 0x5c);   // 成功/就绪（层级「移动」中正在搬的那棵子树用它）

    Color btnBg1, btnBg2, btnHover1, btnHover2, btnPressed, btnText;
    Color btnBorder, btnHoverBorder;
    float btnRadius = 4.0f;

    Color inputBg, inputBorder, inputText;
    float inputRadius = 4.0f;

    Color toggleOffBg, toggleOnBg, toggleOffBorder, toggleOnBorder;
    Color toggleOffSlider, toggleOnSlider;
    float toggleW = 50.0f, toggleH = 28.0f, toggleRadius = 14.0f;
    int toggleStyle = 0;

    Color sliderGroove, sliderHandle, sliderHandleBorder;

    Color checkBorder, checkBg, checkCheckedBg, checkCheckedBorder;
    float checkRadius = 3.0f;

    Color tabBg, tabSelBg, tabText, tabSelText;
    float tabRadius = 4.0f;

    Color menuBg, menuText, menuSelBg, menuSelText;
    Color toolbarBg, toolbarHoverBg;
    Color statusBg, statusText;
    Color groupBorder, groupTitleBg, groupTitle;
    float groupRadius = 4.0f;

    Color cardBg1, cardBg2, cardHoverBg1, cardHoverBg2;
    float cardRadius = 4.0f;

    Color listBg, listBorder, listText, listSelBg;

    // ---- 开发叠加层配色（左上角工具条 / 查看面板）----
    // 语义：压在游戏画面上的半透黑底 + 白图标白字，刻意不跟主题明暗走
    //   （浅色主题下也要能压住天空，深色主题下也要能透出画面）。
    // 但颜色值仍进主题字段（规范：禁止模块自存裸色）；默认黑白，主题 JSON
    // 可用 "devOverlayBg" / "devOverlayText" 覆盖。透明度是叠加强度，不进颜色，
    // 由各模块的 alpha 常量乘进 Color 的 a 通道。
    Color devOverlayBg   = Color::Black();
    Color devOverlayText = Color::White();

    // ---- 层级图配色（F2 层级页，维护视角）----
    // 语义：三个层级组的浅色底（警告 / 项目 / 底层），按用户指定「浅红 / 浅蓝 / 浅绿」；
    // 默认给低饱和粉彩，主题 JSON 可用 layerWarnBg / layerProjBg / layerBaseBg 覆盖。
    Color layerWarnBg = Color::rgb(0xE8, 0xA3, 0xA3);
    Color layerProjBg = Color::rgb(0xA3, 0xC6, 0xE8);
    Color layerBaseBg = Color::rgb(0xA9, 0xD8, 0xA9);
    // 浅色底上的行文字：默认近黑（浅底 + 深字 = 维护界面要的对比度）
    Color layerBandText = Color::rgb(0x20, 0x20, 0x20);
    // 前三个文本列的「白色包裹」底色（序列ID / 底ID / 昵称各一枚白牌）
    Color layerCellBg = Color::White();
    // 沙盘左侧那块底板的填充（用户拾色器指定 #2783B9，软件层蓝的暗版）
    Color layerPlateBg = Color::rgb(0x27, 0x83, 0xB9);
    // 左起第一条色带：暗红，标记「添加的」那一条
    Color layerPlateAddBg = Color::rgb(0xA1, 0x33, 0x33);
    // 右侧绿板：游戏层级的未使用清单（与红/蓝同一套「暗色板」语义）
    Color layerPlateGameBg = Color::rgb(0x2E, 0x7D, 0x4F);
};

struct ThemeTexts {
    std::string windowTitle = "Simple UI";
    std::string titleText = "Simple UI Template";
    std::string statusMsg = "Ready";
    std::string cardTexts[4] = {"Login", "Settings", "About", "Message"};
    std::string demoGroupTitle = "Interactive Controls";
    std::string hSliderLabel = "Horizontal Slider:";
    std::string vSliderLabel = "Vertical Slider:";
    std::string toggleLabel = "Custom Toggle:";
    std::string check1Text = "Option 1";
    std::string check2Text = "Option 2";
    std::string comboLabel = "Dropdown:";
    std::string comboItems[4] = {"Item A", "Item B", "Item C", "Item D"};
    std::string tab1Title = "Overview";
    std::string tab2Title = "List";
    std::string tab1Content = "Custom content area with simple theme applied.";
    std::string listItems[4] = {"Item 1", "Item 2", "Item 3", "Item 4"};
    std::string refreshBtnText = "Refresh";
    std::string fontName = "Segoe UI";
    std::string menuLabels[3] = {"File", "View", "Help"};
    std::string loginTitle = "Welcome";
    std::string loginIcon = "[USER]";
    std::string settingsTitle = "Settings";
    std::string aboutTitle = "About";
};

struct ThemeData {
    ThemeColors colors;
    ThemeTexts texts;
    int bgType = 0;
    std::string name;
};

void InitThemes();
void LoadThemesFromJSON();
// 用户主题目录（exe 同级 themes/）：把任意 *.json 主题文件丢进去即可被识别，
// 解析失败 / 非 JSON 文件一律忽略（不占槽、不影响其它主题）。
void RescanThemes();
bool OpenThemesDir();

// 主题工作室导入/导出（任意路径 JSON，含名称/背景类型/颜色/文本完整数据）
bool ExportThemeToFile(int index, const std::string& filePath);
bool ImportThemeFromFile(int index, const std::string& filePath);

// 某个主题槽背后的**主题文件绝对路径**（内置两套 = 空串）。
// 「槽位 ⇄ 文件」的对应关系只有 Theme.cpp 知道（解析失败的文件不占槽，所以
// 「槽位 = 文件序号 + 2」必然错）；数据窗按文件删/改名时只准读这里，不许自己推。
const char* ThemeFileOf(int index);

// 改主题**昵称**：只改主题 JSON 里的 "name" 字段，**文件名（= ID）不动**（用户口径 2026-12-14：
// 「重命名怎么重命名 ID，不应该昵称吗」）。写盘成功返回 true，调用方随后自行 RescanThemes()
// 让名称表读到新昵称；内置两套没有文件 → false。
bool SetThemeName(int index, const std::string& name);

extern ThemeData g_themes[THEME_COUNT];
extern ThemeColors g_defaultThemeColors[THEME_COUNT];
extern int g_currentTheme;

// 运行期实际主题数（= 内置 2 + 目录里成功解析的主题数）。
// 所有枚举主题的 UI（下拉、主题工作室列表、Lua）都按这个数循环，
// 不许再按 THEME_COUNT（那是槽位容量，尾部可能是空槽）。
int themeCount();

// 主题风格循环切换（系统单源）：在当前索引上偏移 delta（默认 +1 下一套、
// -1 上一套），环形取模回到 0..themeCount()-1，返回切换后的主题名。
// 只改索引、不改主题数据——绘制侧全部经 currentTheme()/currentColors()
// 读单源，故一次赋值即全引擎（背景/控件/悬浮窗/启动页）同步生效。
// 快捷键、按钮、下拉等任何入口都必须调它，禁止各自写 `(i+1)%COUNT`。
const char* cycleTheme(int delta = 1);

// 指定索引切换（下拉/列表等「绝对选中」入口唯一实现）：越界或未变化返回
// false。cycleTheme 内部复用本函数——主题切换只有这一条写路径。
bool setCurrentTheme(int index);

inline ThemeData& currentTheme() { return g_themes[g_currentTheme]; }
inline ThemeColors& currentColors() { return g_themes[g_currentTheme].colors; }
inline ThemeTexts& currentTexts() { return g_themes[g_currentTheme].texts; }

// ---- 开发页暗色主题（模组编辑页专用）----
// 派生一套「近黑 + 半透明」的配色：原页那堆控件只吃主题色，所以换主题
// 就能整页变暗，不用逐个控件改色。只覆盖 ThemeColors，不改主题索引。
ThemeColors MakeDevDarkTheme();

// 作用域内临时替换全局主题色，析构自动还原（含提前 return 的路径）。
// 只给「整窗独立配色」的页面用，禁止长期改写全局主题。
struct ThemeOverride {
    ThemeColors saved;
    explicit ThemeOverride(const ThemeColors& t) : saved(currentColors()) { currentColors() = t; }
    ~ThemeOverride() { currentColors() = saved; }
    ThemeOverride(const ThemeOverride&) = delete;
    ThemeOverride& operator=(const ThemeOverride&) = delete;
};

// ============================================================
// 面板底色（语义单源）——窗口 / 内容 / 侧栏 / 卡片的「底」只从这里取
//
// 为什么不能用 groupTitleBg / bg3 / cardBg1 当底板：
//   · groupTitleBg 是「分组标题条」的提亮色，多数主题是纯白（#FFFFFF）；
//     拿它当窗口底板，深色主题（如冬天 bg1≈#272727）里设置窗会变成
//     一整块刺眼白板——用户反馈「底色太亮」。
//   · bg3 在部分主题是背景渐变的高光端 / 输入框悬停色，同样偏亮。
//   · cardBg1 是全项目卡片列表共用的独立色（默认主题近白 #E0E0E0），
//     与 bg1→bg2 派生的底板不同色系；设置窗折叠后卡片只剩一条标题条，
//     那块独立色显得突兀（用户反馈「颜色差距、难看」）。
//
// 取主题自带的明暗渐变 bg1→bg2（bg2 恒为亮端）按比例插值，再按语义
// 上下浮动同一档：底板 = 35%（略高于页面底），侧栏 = 底板压暗 7%，
// 卡片 = 底板提亮 5%、卡片 hover / 选中再提亮到 12%。四层同源、只差层次，
// 任何主题都自动一致，不会出现白板或独立色块；比例常量集中在此，业务禁止自算。
// ============================================================
namespace surface {
constexpr float kBaseMix  = 0.35f;  // 底板在 bg1→bg2 上的插值位置
constexpr float kSideLift = 0.93f;  // 侧栏相对底板（压暗一档）
constexpr float kCardLift = 1.05f;  // 卡片相对底板（浮起一档）
constexpr float kCardHoverLift = 1.12f; // 卡片 hover / 选中相对底板（再浮起一档）
inline float clamp01(float v) { return v > 1.0f ? 1.0f : (v < 0.0f ? 0.0f : v); }
} // namespace surface

inline Color surfaceBase(const ThemeColors& c) {
    constexpr float k = surface::kBaseMix;
    return Color(c.bg1.r + (c.bg2.r - c.bg1.r) * k,
                 c.bg1.g + (c.bg2.g - c.bg1.g) * k,
                 c.bg1.b + (c.bg2.b - c.bg1.b) * k, 1.0f);
}
inline Color surfaceAlt(const ThemeColors& c) {
    constexpr float k = surface::kSideLift;
    const Color b = surfaceBase(c);
    return Color(b.r * k, b.g * k, b.b * k, 1.0f);
}
// 卡片色派生唯一实现：在 surfaceBase 上乘一个语义档位系数。
// 浅色主题 bg2 接近白时提亮会溢出，统一钳到 [0,1]（系统派生公式自理）。
inline Color surfaceCardAt(const ThemeColors& c, float lift) {
    const Color b = surfaceBase(c);
    return Color(surface::clamp01(b.r * lift),
                 surface::clamp01(b.g * lift),
                 surface::clamp01(b.b * lift), 1.0f);
}
// 卡片底：与窗口底板 / 侧栏同源于 bg1→bg2，只比底板浮起一档。
inline Color surfaceCard(const ThemeColors& c) {
    return surfaceCardAt(c, surface::kCardLift);
}
// 卡片 hover / 选中：同一条派生链上再浮起一档，供列表行、入口卡、账号行
// 等所有「卡片底」的状态色共用。业务不再各自取 cardHoverBg1 / tabBg。
inline Color surfaceCardHover(const ThemeColors& c) {
    return surfaceCardAt(c, surface::kCardHoverLift);
}

// ====== 结构性语义色（非主题色；全库单点，禁止业务再写裸黑/裸白） ======
// shadow：窗口/控件投影；inverse：深色底上的反色（手柄白芯、棋盘格线、选中环白边）。
// 来源：参考引擎 Plume-UI（2026-11-20 升级），业务侧只调这两个函数。
inline Color uiShadowColor(float alpha)  { return Color(0.0f, 0.0f, 0.0f, alpha); }
inline Color uiInverseColor(float alpha) { return Color(1.0f, 1.0f, 1.0f, alpha); }

} // namespace ui