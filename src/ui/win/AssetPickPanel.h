// 素材选择面板（模块头）
//
// 2026-11-25 用户口径：
//   「侧面按钮好像少了，应该是 按钮 图片 添加上」
//   「按钮/图片按下打开这个页面，里面选项就是软件的图片」
//   「这个页面怎么呈现」→「和层级一样」；「分类怎么分」→「你自己看着」；「四个标签都做」
//
// 所以这块和层级设置一样**不是窗**：布局页右中【图片】/【按钮】按一下，贴着页右/下边缘
// 拉出一块面板，再按一下 / 点面板外 = 收起。状态挂在模组页的 State 里（一扇窗一个 State 的红线）。
//
// 内容 = 顶部标签 + 中间缩略图网格 + 右侧一列分类钮。
// 目录即配置：顶层每个文件夹 = 一个标签，标签下每个子文件夹 = 一个分类；
// 代码里没有任何目录名/分类名，新建文件夹（展开面板时）自动出现。
#pragma once
#include "../../core/Math.h"
#include <string>
#include <vector>

namespace ui {

class RenderDevice;
struct WindowInstance;

namespace assetpick {

struct State {
    bool  open = false;          // 面板展开中
    bool  inited = false;        // 首次展开时扫过盘
    float wLogical = 384.0f;     // 面板宽（逻辑像素；拖左边缘改，最小同层级面板）
    bool  dragEdge = false;      // 正在拖左边缘改宽
    bool  hoverEdge = false;     // 光标停在左边缘
    std::string title;           // 头部标题（「元件」/「矢量图」，由点的那枚钮决定）
    bool  vecOnly = false;       // 只看矢量图形：不扫盘、不显示图片缩略图与分类列（用户口径 2026-11-26）
    int   tab = 0;               // 顶部标签下标（顺序 = assets/images 第一层目录名排序）
    int   hoverTab = -1;
    // 目录结构（层 1 = 标签，层 2 = 分类）：扫盘时填，新建文件夹自动出现，代码不含任何目录名
    std::vector<std::string>              tabLabels;
    std::vector<std::vector<std::string>> tabCats;
    std::vector<std::string> paths;
    std::vector<std::string> names;   // 文件名（提示 / 以后排版用）
    std::vector<int>         fileTabs;   // 每个文件属于哪个标签
    std::vector<int>         cats;    // 每个文件属于哪个分类（该标签内的下标）
    int   cat = 0;               // 当前分类（该标签内的下标）
    int   hoverCat = -1;
    int   sel = -1;              // 选中的文件（全局下标）
    int   hoverIdx = -999;       // 悬停的缩略图（全局下标；-999 = 无。负数下标是矢量选项，不能拿 -1 当「无」）
    bool  listDrag = false;      // 按住网格拖动 = 滚动
    float dragLastY = 0.0f;
    float flingV = 0.0f;
    int   winId = -1;
    int   pressIdx = -1;         // 按下落到的缩略图
    float pressX = 0.0f;
    float pressY = 0.0f;
    bool  pressMoved = false;
    bool  picked = false;        // 刚在缩略图上落了一次选择（业务读完自己清掉，避免旧选择被反复套用）
    // ---- 「矢量图」两枚固定入口（图片/按钮面板顶部那一行）----
    // 点了不挑文件：直接把这块生成为矢量图形（方形/圆），不是贴图。
    bool  vecPicked = false;     // 刚点了矢量入口（业务读完清掉）
    int   vecShape = 0;          // 1 方形 2 圆
    int   vecHover = -1;         // 悬停的矢量入口（0/1；-1 = 无）
};

// 扫盘（首次展开调用；分类表也在这里填）
void resetList(State& st);

// ---- 扫盘共享口（图标窗复用同一套枚举，禁止写第二份）----
// 绝对路径 → 相对资源根（g_images / 元素 path 都用这个写法，按 exe 目录解析）
std::string toRelAssets(const std::string& fullAbs);
// 扫一个「取图根」：第一层子目录 = 分类，该根直接摊着的 png 归「本层」；
// 输出 catLabels 为空 = 这个根里没有图（调用方别生成标签）。
void scanRoot(const std::string& rootAbs,
              std::vector<std::string>& paths, std::vector<std::string>& names,
              std::vector<int>& cats, std::vector<std::string>& catLabels);

// 面板矩形（右边贴页右边缘、上下铺满，宽取 State::wLogical）
Rect dropRect(const Rect& pageRect, const State& st);
// 这个点算不算落在面板上（含左边缘那条拉宽握把）
bool panelCovers(const Rect& pageRect, const State& st, const Vec2& m);

void renderDrop(RenderDevice* dev, WindowInstance& win, const Rect& pageRect,
                State& st, float alpha);
bool clickDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m);
bool dragDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m);
void releaseDrop(State& st);
void hoverDrop(WindowInstance& win, const Rect& pageRect, State& st, const Vec2& m);
bool wheelDrop(WindowInstance& win, const Vec2& m, float delta);
void updateDrop(State& st, float dt);

}  // namespace assetpick
}  // namespace ui
