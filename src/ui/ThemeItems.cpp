// AI生成
// 系统配色项表实现（口径与编号约定见 ThemeItems.h）
// 归属：UI 引擎层（src/ui，编进 ui_engine）。表只有这一份，业务页与字体标记都读它。
#include "ThemeItems.h"

#include <cstring>

namespace ui {
namespace theme {

namespace {

// ====== 可编辑颜色项配置表（55 项，成员指针驱动，零硬编码颜色） ======
// 新增可编辑颜色 = 表里加一行（顺序即 `[#n]` 的编号，改顺序等于改编号，别乱动）。
const ColorItem kColorItems[] = {
    { "背景色1",       &ThemeColors::bg1 },   { "背景色2",       &ThemeColors::bg2 },
    { "背景色3",       &ThemeColors::bg3 },   { "背景色4",       &ThemeColors::bg4 },
    { "文字色",        &ThemeColors::text },  { "标题色",        &ThemeColors::title },
    { "强调色",        &ThemeColors::accent },{ "次强调色",      &ThemeColors::accent2 },
    { "按钮背景1",     &ThemeColors::btnBg1 },{ "按钮背景2",     &ThemeColors::btnBg2 },
    { "按钮悬停1",     &ThemeColors::btnHover1 },{ "按钮悬停2",  &ThemeColors::btnHover2 },
    { "按钮按下",      &ThemeColors::btnPressed },{ "按钮文字",  &ThemeColors::btnText },
    { "按钮边框",      &ThemeColors::btnBorder },{ "按钮悬停边框", &ThemeColors::btnHoverBorder },
    { "输入框背景",    &ThemeColors::inputBg },{ "输入框边框",   &ThemeColors::inputBorder },
    { "输入框文字",    &ThemeColors::inputText },
    { "开关-关背景",   &ThemeColors::toggleOffBg },{ "开关-开背景", &ThemeColors::toggleOnBg },
    { "开关-关边框",   &ThemeColors::toggleOffBorder },{ "开关-开边框", &ThemeColors::toggleOnBorder },
    { "开关-关滑块",   &ThemeColors::toggleOffSlider },{ "开关-开滑块", &ThemeColors::toggleOnSlider },
    { "滑槽色",        &ThemeColors::sliderGroove },{ "滑块色",   &ThemeColors::sliderHandle },
    { "滑块边框",      &ThemeColors::sliderHandleBorder },
    { "复选框边框",    &ThemeColors::checkBorder },{ "复选框背景", &ThemeColors::checkBg },
    { "复选框选中背景", &ThemeColors::checkCheckedBg },{ "复选框选中边框", &ThemeColors::checkCheckedBorder },
    { "标签背景",      &ThemeColors::tabBg },{ "标签选中背景", &ThemeColors::tabSelBg },
    { "标签文字",      &ThemeColors::tabText },{ "标签选中文字", &ThemeColors::tabSelText },
    { "菜单背景",      &ThemeColors::menuBg },{ "菜单文字",     &ThemeColors::menuText },
    { "菜单选中背景",  &ThemeColors::menuSelBg },{ "菜单选中文字", &ThemeColors::menuSelText },
    { "工具栏背景",    &ThemeColors::toolbarBg },{ "工具栏悬停", &ThemeColors::toolbarHoverBg },
    { "状态栏背景",    &ThemeColors::statusBg },{ "状态栏文字",  &ThemeColors::statusText },
    { "分组边框",      &ThemeColors::groupBorder },{ "分组标题背景", &ThemeColors::groupTitleBg },
    { "分组标题",      &ThemeColors::groupTitle },
    { "卡片背景1",     &ThemeColors::cardBg1 },{ "卡片背景2",    &ThemeColors::cardBg2 },
    { "卡片悬停1",     &ThemeColors::cardHoverBg1 },{ "卡片悬停2", &ThemeColors::cardHoverBg2 },
    { "列表背景",      &ThemeColors::listBg },{ "列表边框",     &ThemeColors::listBorder },
    { "列表文字",      &ThemeColors::listText },{ "列表选中背景", &ThemeColors::listSelBg },
};
const int kColorItemCount = (int)(sizeof(kColorItems) / sizeof(kColorItems[0]));

// ====== 12 颜色分组（详细子模式卡片网格；startIndex/count 引用上表） ======
struct ColorGroupDef {
    const char* name;
    int startIndex;
    int count;
};
const ColorGroupDef kColorGroups[] = {
    { "背景", 0, 4 },    { "主色", 4, 4 },      { "按钮", 8, 8 },
    { "输入", 16, 3 },   { "开关", 19, 6 },     { "滑块", 25, 3 },
    { "复选", 28, 4 },   { "标签", 32, 4 },     { "菜单", 36, 4 },
    { "状态", 40, 4 },   { "分组卡片", 44, 7 }, { "列表", 51, 4 },
};
const int kColorGroupCount = (int)(sizeof(kColorGroups) / sizeof(kColorGroups[0]));

} // namespace

int colorItemCount() { return kColorItemCount; }

const ColorItem* colorItemAt(int itemIndex) {
    if (itemIndex < 0 || itemIndex >= kColorItemCount) return nullptr;
    return &kColorItems[itemIndex];
}

const char* colorItemName(int itemIndex) {
    const ColorItem* it = colorItemAt(itemIndex);
    return it ? it->name : "";
}

Color ThemeColors::*colorItemMember(int itemIndex) {
    const ColorItem* it = colorItemAt(itemIndex);
    return it ? it->ptr : nullptr;
}

Color colorItemValueAt(const ThemeColors& c, int itemIndex) {
    const Color ThemeColors::*p = colorItemMember(itemIndex);
    if (!p) return Color::White();       // 越界给白：调用方画面不断链，也不会画成黑块
    return c.*p;
}

Color colorItemValue(int itemIndex) { return colorItemValueAt(currentColors(), itemIndex); }

int colorItemFind(const char* name) {
    if (!name || !*name) return -1;
    for (int i = 0; i < kColorItemCount; ++i) {
        if (std::strcmp(kColorItems[i].name, name) == 0) return i;
    }
    return -1;
}

int colorGroupCount() { return kColorGroupCount; }

const char* colorGroupName(int groupIndex) {
    if (groupIndex < 0 || groupIndex >= kColorGroupCount) return "";
    return kColorGroups[groupIndex].name;
}

int colorGroupStart(int groupIndex) {
    if (groupIndex < 0 || groupIndex >= kColorGroupCount) return 0;
    return kColorGroups[groupIndex].startIndex;
}

int colorGroupSize(int groupIndex) {
    if (groupIndex < 0 || groupIndex >= kColorGroupCount) return 0;
    return kColorGroups[groupIndex].count;
}

} // namespace theme

// ---- 55 色项表旧接口名（调色板 / 元素属性面板 / 字体标记复用；实现转发到 theme 表）----
Color ThemeColors::*ColorItemMember(int itemIndex) { return theme::colorItemMember(itemIndex); }
int ColorItemCount() { return theme::colorItemCount(); }
const char* ColorItemName(int itemIndex) { return theme::colorItemName(itemIndex); }
Color ColorItemValueAt(const ThemeColors& c, int itemIndex) {
    return theme::colorItemValueAt(c, itemIndex);
}
Color ColorItemValue(int itemIndex) { return ColorItemValueAt(currentColors(), itemIndex); }
int ColorItemGroupCount() { return theme::colorGroupCount(); }
const char* ColorItemGroupName(int groupIndex) { return theme::colorGroupName(groupIndex); }
int ColorItemGroupStart(int groupIndex) { return theme::colorGroupStart(groupIndex); }
int ColorItemGroupSize(int groupIndex) { return theme::colorGroupSize(groupIndex); }

} // namespace ui