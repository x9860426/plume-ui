// 文件操作上下文菜单（handler_file_menu / file_menu_dir）· 布局组件
//
// 用户口径（2026-11-22）：
//   「新建文件夹 / 新建文件（在这目录创建文件或文件夹，然后进入调用重命名，
//     如果调用重命名发现输入空代表取消） / 删除 / 重命名 / 复制 / 粘贴（复制有数据才高亮，
//     反之暗灰） / 打开 / 在 1·2·3 分割区域打开 / 复制相对路径 / 复制绝对路径」
//   → 文件树里右键一行 → 弹这张菜单，12 项；目录只有 9 项。
//
// 菜单只做两件事：① 把「对哪个路径、点了哪一项」交回模组页（modPageSubmitFileOp）；
// ② 把项表交给通用菜单画出来（灰项由本表按目标算）。
// **它自己不碰磁盘、不建标签、不弹确认窗。**
//
// 位置：落点由打开方决定（模组页算好翻转后走 pendingOpenAt，建窗时钉死）。
// 键「在 render 里 win.x = ...」无效：chrome 早于 handler 画，锚点窗口每帧还会按 rel 重算。
#include "WinHandlers.h"
#include "CtxMenu.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include <algorithm>
#include <string>
#include <vector>

namespace ui {
namespace filemenu {

// 菜单项：文案 + 操作码（操作码由模组页解释，菜单自己不认业务）
// needClip=true 的项在「没有复制数据」时暗灰且不可点（粘贴）
struct Entry { const char* label; int op; bool needClip = false; };

static const Entry kEntries[] = {
    { u8"新建文件夹",        0 },
    { u8"新建文件",          1 },
    { u8"删除",              2 },
    { u8"重命名",            3 },
    { u8"复制",              4 },
    { u8"粘贴",              5, true },   // 复制过东西才亮
    { u8"打开",              6 },
    { u8"在 1 分割区域打开",  7 },
    { u8"在 2 分割区域打开",  8 },
    { u8"在 3 分割区域打开",  9 },
    { u8"复制相对路径",      10 },
    { u8"复制绝对路径",      11 },
};
constexpr int kEntryCount = (int)(sizeof(kEntries) / sizeof(kEntries[0]));

// 目录右键只给 9 项（用户口径：没有「在 1/2/3 分割区域打开」那三项）。
// 下标顺序 = 12 项表剔除 7/8/9，文案与 op 不变。
static const int kDirOrder[] = { 0, 1, 2, 3, 4, 5, 6, 10, 11 };
constexpr int kDirCount = (int)(sizeof(kDirOrder) / sizeof(kDirOrder[0]));

// 目标是三个挂载点之一（内核框架 / 编辑模组 / 下载模组）：
// 只留「新建文件夹 / 新建文件 / 粘贴 / 复制相对路径 / 复制绝对路径」，
// 删除·重命名·复制·打开 一律暗灰（根不能改名，也不该整目录复制）。
// isRoot 是本次打开菜单的入参，按值传给 entryEnabled（不再存文件级 static）。

// 某一项当前能不能点（禁用项画暗灰）
inline bool entryEnabled(const Entry& e, bool isRoot) {
    if (isRoot) {
        if (e.op == 2 || e.op == 3 || e.op == 4 || e.op == 6
            || e.op == 7 || e.op == 8 || e.op == 9) return false;
    }
    if (!e.needClip) return true;
    return modFileClipHasData();
}

}   // namespace filemenu

void fileMenuSetTarget(int slot, const std::string& path, bool isDir, bool isRoot) {
    using namespace filemenu;

    // 12 项 / 9 项同一张表：可见项按目标是否为目录决定（行数由项表长度定，窗高由配置表定）
    std::vector<ctxmenu::Item> items;
    if (isDir) {
        for (int k = 0; k < kDirCount; k++) {
            const Entry& e = kEntries[kDirOrder[k]];
            items.push_back({ e.label, e.op, entryEnabled(e, isRoot), e.op == 2 || e.op == 3 || e.op == 10 });
        }
    } else {
        for (int k = 0; k < kEntryCount; k++) {
            const Entry& e = kEntries[k];
            items.push_back({ e.label, e.op, entryEnabled(e, isRoot), e.op == 2 || e.op == 3 || e.op == 10 });
        }
    }
    // 回调按值抓住本次目标：菜单收起后状态清不清都不影响这次派发
    ctxmenu::setItems(std::move(items),
                      [slot, path](int op) { modPageSubmitFileOp(slot, path, op); });
}

void renderFileMenu(RenderDevice* dev, WindowInstance& win, float alpha) {
    ctxmenu::render(dev, win, alpha);
}

bool clickFileMenu(WindowInstance& win, const Vec2& m) {
    return ctxmenu::click(win, m);
}

void hoverFileMenu(WindowInstance& win, const Vec2& m) {
    ctxmenu::hover(win, m);
}

}   // namespace ui
