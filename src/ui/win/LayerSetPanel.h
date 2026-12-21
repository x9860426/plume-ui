// 层级设置下拉面板（模块头）
//
// 2026-11-24 用户口径：
//   「按一下层级打开，给几个选项测试」→「参考布局」（给了「层级设置」截图）
//   →「不创建悬浮窗显示右边，类似下拉按钮打开的选项」
//   →「算了我自己规划，里面选项和按钮计划全部删除，就保留层级设置文本」
//   →「不固定大小可以可以向左拉距离」
//
// 所以这块**不是窗口**：布局页右上【层级】按一下，就贴着那枚钮拉出一块面板，
// 再按一下 / 点面板外 = 收起。状态挂在模组页的 State 里（一扇窗一个 State 的红线）。
//
// 当前面板内容 = 只有「层级设置」标题；宽度不钉死：按住左边缘往左拉 = 变宽，往右拉 = 变窄，
// 右边缘始终与【层级】钮右边缘对齐。行数据 / 多选 / 行菜单 / 移动条已按
// 《代码规范》§1.4 无状态删除（不留半套、不留开关）。
#pragma once
#include "../../core/Math.h"
#include <string>
#include <vector>

namespace ui {

class RenderDevice;
struct WindowInstance;

namespace layerset {

// 一行 = 图片(类型图标) + 文本(`昵称_测试_编号`) + 按钮(⋯)
struct Row {
    std::string name;    // 昵称（如「测试111」）
    int depth = 0;       // 缩进层级（0 = 顶层）
    int id = -1;         // 业务侧元素 id（-1 = 不关联）；删行时按它找回画板上那块
};


struct State {
    bool  open = false;          // 下拉面板展开中
    bool  inited = false;        // 首次展开时复位过
    float wLogical = 384.0f;     // 面板宽（逻辑像素；默认 = 最小 = 480 减 20%，拖左边缘改）
    bool  dragEdge = false;      // 正在拖左边缘改宽
    bool  hoverEdge = false;     // 光标停在左边缘（握把提亮）
    std::vector<Row> rows;       // 层级树（扁平 + depth 表示父子）
    std::vector<char> collapsed; // 每行是否折叠（与 rows 同长；只有父行有意义）
    int   hoverRow = -1;         // 悬停中的行
    int   hoverTri = -1;         // 悬停中的折叠区（父行三角那一块，画出来给人看才清楚点哪儿）
    int   sel = -1;              // 选中的行（单选模式）
    // 【多选】模式（头部左侧文字按钮）：开着时点行 = 切换该行勾选，可同时勾多行
    bool  multi = false;
    std::vector<char> checked;   // 每行是否勾选（与 rows 同长；只有多选模式下有意义）
    bool  hoverMulti = false;    // 光标停在头部【多选】按钮上
    // 隐藏（隐藏含子级）：每行一个标记，与 rows 同长；被隐藏的行与子树都不画、不可点
    std::vector<char> hidden;
    // 层级侧改过「隐藏/显示」（含撤销/重做）→ 模组页据此把结果落到画板元素；
    // 没置位时反向同步：以元素 visible 为准回写层级行，保证两边永远一个口径
    bool  visDirty = false;
    // 层级行「复制」请求：行数据归层级、画板元素归模组页 —— 面板只登记，
    // 由模组页把「这一行的子树」连元素一起复制出来（否则只多一行、画板不变，像没反应）
    int   copyReqRow = -1;
    // 层级行「编辑」请求：面板只登记行号，模组页据此选中该元素并打开属性面板
    int   editReqRow = -1;
    // 行尾 ⋯ 打开的行菜单：menuRow = 哪一行开着（-1 = 没开）；menuHover = 悬停项
    int   menuRow = -1;
    int   menuHover = -1;
    bool  menuConfirmDel = false;   // 删除已按过一次，等第二次「确认删除」
    // 移动模式：点菜单里的「移动」进入 —— 该行及其子树整块变绿（行尾不出按钮），
    // 点别的行 → 那行旁弹「图标 + 文字」三项（成为子级 / 移动到上面 / 移动到下方），
    // 右上角出红色「取消」钮退出
    bool  moveMode = false;
    int   moveRow = -1;             // 正在移动的行（绿色那棵子树的根，行尾不放按钮）
    bool  hoverCancel = false;      // 悬停「取消」钮
    // 移动时点别的行（非自己子树）→ 在该行弹出三枚图标：成为子级 / 移到上面 / 移到下方，
    // 处理对象是**被点的那个目标行**，源块（绿色那棵子树）按选择落到目标的上/下/子级
    int   moveTarget = -1;
    int   movePickHover = -1;
    bool  listDrag = false;      // 正按着列表拖（触摸式上下滑，不靠滚动条）
    float dragLastY = 0.0f;      // 上次拖动光标 y（算位移）
    float flingV = 0.0f;         // 松手后的惯性速度（屏幕像素/秒，衰减到 0）
    int   winId = -1;            // 当前所在窗口（惯性滚动要按 winId 找区域）
    // 点选与拖动分开：选择只在「按下后没移动」的松手时落定，
    // 拖动 = 滚列表，绝不许顺手把选择换到拖着走的那一行（用户口径「我拖动怎么更换选择了」）
    int   pressRow = -1;         // 按下落到的行
    float pressX = 0.0f;         // 按下起点 x
    float pressY = 0.0f;         // 按下起点 y
    bool  pressMoved = false;    // 按下后移动超过阈值（= 拖动，不当点选）
    // 移动反馈动画（真实 dt 驱动，见 LayerSetPanel.cpp 的 updateDrop）
    float moveInT = 0.0f;        // 进移动模式：绿色源块的淡入进度 0→1
    int   flashStart = -1;       // 刚落地的整块：起始行（-1 = 没有）
    int   flashCount = 0;        // 落地整块的行数
    float flashT = 0.0f;         // 落地高亮剩余时间（秒）
    // 撤销统一收编到文档级单一栈（modpage::wiDocUndo*，元素 + 层级树一起快照）。
    // 面板只负责在「真正改动树之前」回调一次，不再自建第二套历史。
    void* owner = nullptr;                 // 回调时回传（= modpage::State*）
    void (*beforeChange)(void* owner) = nullptr;
};

// 复位（首次展开时调用；宽度保留上次拖的值）。初始为空树 —— 画板上有元素才会有一行
void resetRows(State& st);
// 追加一行（画板上按下【图片】/【按钮】新增元素时调用），可撤销
void addRow(State& st, const std::string& name, int depth = 0, int id = -1);
// 容器内嵌编辑新增：插到父行子树末尾，depth=父行+1；找不到父行则退回普通追加
void addRowUnder(State& st, const std::string& name, int parentId, int id);
// 把一行（连带子树）搬到父行下面成为子级（分割线「绑定」时用）；成环/已是子级则不动
void moveRowUnder(State& st, int rowIdx, int parentId);
// 改某一行的显示名（画板元素换了图 → 层级名跟着换），可撤销
void setRowName(State& st, int i, const std::string& name);
// 删一行（连带子树），可撤销 —— 画板的「删除」按钮也走这里，保证两边一致
void deleteRow(State& st, int i);

// 面板矩形：右边与【层级】钮右边缘对齐、上下铺满整页，宽取 State::wLogical（渲染与命中共用）
Rect dropRect(const Rect& btnRect, const Rect& pageRect, const State& st);

// 这个点算不算「落在面板上」（含左边缘那条拉宽握把）：
// 布局页据此先给面板、再给工具栏按钮，免得压在面板底下的钮抢走面板自己的按钮
bool panelCovers(const Rect& btnRect, const Rect& pageRect, const State& st, const Vec2& m);

// 渲染（pageRect = 布局页整页；btnRect = 【层级】钮方框）
void renderDrop(RenderDevice* dev, WindowInstance& win, const Rect& pageRect,
                const Rect& btnRect, State& st, float alpha);

// 命中：返回 true = 这一下被面板处理（左边缘=进入拖宽；面板外=收起并吃掉）
bool clickDrop(WindowInstance& win, const Rect& pageRect, const Rect& btnRect,
               State& st, const Vec2& m);
// 拖左边缘改宽：返回 true = 本次拖动被面板吃（模组页据此不再转给沙盘/分割线）
bool dragDrop(WindowInstance& win, const Rect& pageRect, const Rect& btnRect,
              State& st, const Vec2& m);
void releaseDrop(State& st);
void hoverDrop(WindowInstance& win, const Rect& pageRect, const Rect& btnRect,
               State& st, const Vec2& m);
bool wheelDrop(WindowInstance& win, const Vec2& m, float delta);
void updateDrop(State& st, float dt);



}  // namespace layerset
}  // namespace ui


