// ModPage_FileOps.cpp：文件类操作的「确认后落地」（未保存关闭 / 文件菜单 / 删除）。
//   窗口只记「点了哪一项」，真正的容器改动全部落在这里，一次只走一条路。
#include "WinHandlers_ModPage.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace ui {
namespace modpage {

// ---- 待确认请求不在这里：它们是本页 State 的字段（docClose / fileOp / fileDelete），
//      与「谁发起、谁落地」同处一页，不另立一套全局量 ----

void resolveDocClose(State& st) {
    if (st.docClose.action < 0) return;
    const int act = st.docClose.action;
    const int slot = st.docClose.slot;
    const std::string path = st.docClose.path;
    st.docClose = State::PendingDocClose{};   // 取走即清（一次只用一遍）
    if (act == 2 || slot < 0 || slot >= kRegionCount) return;   // 取消：标签与改动都留着

    int idx = -1;
    for (int k = 0; k < (int)st.items[slot].size(); k++)
        if (st.items[slot][k].id == 3 && st.items[slot][k].docPath == path) { idx = k; break; }
    if (idx < 0) { fileDocDiscard(path); return; }              // 标签已不在：只释放内存
    if (act == 0) fileDocSave(path);
    fileDocDiscard(path);
    removeItemAt(st, slot, idx);
}

// 删掉指向某路径的文件内容标签（磁盘删了，标签就不该留着）
void closeDocTabsFor(State& st, const std::string& path) {
    for (int i = 0; i < kRegionCount; i++) {
        for (int k = (int)st.items[i].size() - 1; k >= 0; k--) {
            if (st.items[i][k].id == 3 && st.items[i][k].docPath == path) {
                fileDocDiscard(path);
                removeItemAt(st, i, k);
            }
        }
    }
}

// 复制目标名已收编到 modfile::uniqueName（重名加「名 (2)」，文件保留扩展名），这里不再算

void resolveFileDelete(State& st) {
    if (st.fileDelete.ok < 0) return;
    const bool ok = (st.fileDelete.ok == 1);
    const std::string path = st.fileDelete.path;
    st.fileDelete = State::PendingDelete{};
    if (!ok || path.empty()) return;
    if (!plat::createFileSystem()->removePath(assetPath(path.c_str()))) {
        st.tip = u8"删除失败（文件可能被占用）";
    } else {
        closeDocTabsFor(st, path);
        st.tip = u8"已删除";
    }
}

void resolveFileOp(State& st, WindowInstance& win) {
    if (st.fileOp.op < 0) return;
    const int op = st.fileOp.op;
    const int slot = st.fileOp.slot;
    const std::string path = st.fileOp.path;
    st.fileOp = State::PendingFileOp{};
    if (path.empty() || slot < 0 || slot >= kRegionCount) return;
    // 目标是目录还是文件：由路径本身回答（不另存一份布尔，也不会和磁盘脱节）
    const bool isDir = modFileIsDirPath(path);

    switch (op) {
    case 0:   // 新建文件夹：建在「目标目录」里（目标是文件就建在它父目录），建完进入行内重命名
    case 1: { // 新建文件
        std::string made;
        if (!modFileMakeChild(path, isDir, op == 0, made)) {
            st.tip = u8"新建失败（可能重名或无权限）";
            break;
        }
        // 用户口径：新建完直接进重命名；空名提交 = 取消（空壳会被删掉）
        modFileBeginRename(win, made, true);
        break;
    }
    case 2:   // 删除：不可撤销，先问一遍
        st.fileDelete = State::PendingDelete{ -1, slot, path };
        fileConfirmAskDelete(path);
        {
            const int ci = FindWindowConfigIndex("file_confirm");
            if (ci >= 0) g_layerStack.pendingOpen(ci);
        }
        break;
    case 3:   // 重命名：行内输入框（不是弹窗）
        modFileBeginRename(win, path, false);
        break;
    case 4:   // 复制：只记“要复制谁”，真正落盘在粘贴时
        modFileSetClip(path, isDir);
        st.tip = u8"已复制，去目标目录粘贴";
        break;
    case 5: { // 粘贴：粘到「目标目录」里，撞名自动加序号
        std::string msg;
        modFilePaste(path, isDir, msg);
        st.tip = msg;
        break;
    }
    case 6:   // 打开：文件 → 本列建内容标签；目录 → 就地展开（目录没有「文件内容」可显示）
        if (isDir) {
            syncActive(st, slot);
            const int ai = shownItem(st, slot);
            if (ai >= 0 && st.items[slot][ai].id == 2) modFileReveal(st.items[slot][ai], path);
            st.tip = u8"已展开目录";
        } else {
            openDocTab(st, slot, path);
        }
        break;
    case 7: case 8: case 9: {   // 在 1/2/3 分割区域打开
        const int r = op - 7;
        if (!st.vis[r]) showRegion(st, r);
        if (isDir) {   // 目录：亮出该列并在原列树上展开（不塞进内容标签页）
            syncActive(st, slot);
            const int ai = shownItem(st, slot);
            if (ai >= 0 && st.items[slot][ai].id == 2) modFileReveal(st.items[slot][ai], path);
            st.tip = u8"已展开目录";
        } else {
            openDocTab(st, r, path);
        }
        break;
    }
    case 10:  // 复制相对路径（相对 exe，就是树上的 key）
        plat::createFileSystem()->setClipboardText(path);
        st.tip = u8"已复制相对路径";
        break;
    case 11:  // 复制绝对路径（磁盘上的真实路径）
        plat::createFileSystem()->setClipboardText(assetPath(path.c_str()));
        st.tip = u8"已复制绝对路径";
        break;
    default:
        break;
    }
}

} // namespace modpage
} // namespace ui

