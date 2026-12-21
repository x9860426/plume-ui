// 图标选择悬浮窗（模块头）
//
// 用户口径（2026-12-06）：
//   「无法选择图标因为没有设计，如果选择图标打开悬浮窗在悬浮窗选择（元件 / 矢量图），
//     单独设计一套悬浮窗布局，注意扫描可能多个项目」
//   「悬浮窗注册到软件层级，绘制单独写，扫描不有代码可以复用吗（元件有一堆扫描）」
//   「2.都要（关 / 最小化 / 球…，方 / 圆 / 三角 / 多边形）」
//
// 它是**独立窗**（WindowConfig 一行 + HandlerRegistry 一行），不是模组页里的面板：
//   · 版面（2026-12-07 重写）：左栏 = 选项项目（最近使用 / 矢量图 / 每个取图根及其分类），
//     右侧 = 图片目标（5 列图墙，单击即选中）；不再有顶部页签与横排来源行
//   · 扫描复用 assetpick::scanRoot（与素材面板同一份枚举，不写第二套）
//   · 选中 → 写进绑定目标（iconpick::Target），由调用方（属性面板槽位）每帧取走
#pragma once
#include <string>

namespace ui {
namespace iconpick {

// 选择结果：done=true 表示刚选了一个（调用方读完自己清掉）。
// value 写法：png 相对路径（如 assets/images/icons/white/x.png）或 "shape:square" 这类矢量形状。
struct Target {
    bool        done  = false;
    std::string value;
};

// 绑定结果目标（地址由调用方持有，必须稳定；0 = 解绑）
void bindTarget(Target* t);
// 开窗（帧末统一创建；单例窗已存在则复显 + 置顶）
//   · openPicker()      ：按 assets/config/icon_roots.txt 的多根走（老行为）
//   · openPickerIn(dir) ：只读调用方给的这一个文件夹（相对 exe 目录或绝对路径），
//                         子目录自动成为左栏分类；空串 = 同 openPicker()
void openPicker();
void openPickerIn(const std::string& dirRel);

}  // namespace iconpick
}  // namespace ui
