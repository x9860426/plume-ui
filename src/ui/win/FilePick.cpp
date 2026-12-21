// 可视化文件选择实现：状态一份，开窗/关窗走 LayerStack，不另建窗口。
// 后缀判断走 core/Assets 的唯一实现（extMatchCsv），本地不再写一份。
#include "FilePick.h"
#include "LayerStack.h"
#include "WindowConfig.h"
#include "WinHandlers_ModPage.h"   // modpage::State / kRegionCount / showRegion（选窗保活）
#include "WinHandlers.h"           // modPageAddItem
#include "core/Assets.h"
#include "Log.h"

#include <algorithm>

namespace ui {
namespace filepick {

namespace {

struct Job {
    bool on = false;
    bool multi = false;                    // 多选：双击 = 勾选切换，点标题带 = 完成
    std::string ext;                       // 单选的单后缀（含点，兼容旧调用）
    std::string exts;                      // 实际用于判定的后缀表（逗号多后缀）
    std::function<void(const std::string&)> cb;
    std::function<void(const std::vector<std::string>&)> cbMulti;
    std::vector<std::string> chosen;       // 多选已勾选（相对 exe 路径）
};

Job& job() { static Job j; return j; }

std::vector<std::string>& lastResults() {
    static std::vector<std::string>* v = new std::vector<std::string>();
    return *v;
}

std::function<void()>& doneSink() { static std::function<void()> f; return f; }

constexpr const char* kPickWindow = "mod_page";   // 文件读取和修改（开发引擎页 · 文件管理编辑标签）
constexpr int kFileTabId = 2;                     // ModItem.id：0=设置 1=AI 2=文件管理编辑

void closePickWindow() {
    if (WindowInstance* w = g_layerStack.findWindowByConfig(kPickWindow))
        g_layerStack.closeWindow(w->id);
}

}  // namespace

// 保证 mod_page 里「文件管理编辑」标签存在、在该区域可见、且是当前显示的那个
void ensurePickUi() {
    Job& j = job();
    if (!j.on) return;

    WindowInstance* mp = g_layerStack.findWindowByConfig(kPickWindow);
    if (!mp || mp->disposed) {
        const int idx = FindWindowConfigIndex(kPickWindow);
        if (idx >= 0) g_layerStack.pendingOpen(idx);   // 帧末建；下一帧这个函数再补齐标签
        return;
    }

    modpage::State& st = mp->getState<modpage::State>();
    for (int r = 0; r < modpage::kRegionCount; r++) {
        for (int k = 0; k < (int)st.items[r].size(); k++) {
            if (st.items[r][(size_t)k].id != kFileTabId) continue;
            if (!st.vis[r]) modpage::showRegion(st, r);
            st.activeItem[r] = k;                   // 显示这一列
            return;
        }
    }
    // 一列都没有：加一个文件管理标签（系统动作，模组/数据窗都不自己造树）
    modPageAddItem(0, kFileTabId);
    UI_LOG_INFO("[filepick] mod_page 里补上「文件管理编辑」标签");
}

void begin(const std::string& ext, std::function<void(const std::string& rel)> cb) {
    Job& j = job();
    j.on = true;
    j.multi = false;
    j.ext = ext;
    j.exts = ext;
    j.cb = std::move(cb);
    j.cbMulti = nullptr;
    j.chosen.clear();
    UI_LOG_INFO("[filepick] 进入单选模式 ext=%s", ext.empty() ? "(任意)" : ext.c_str());
    ensurePickUi();
}

void beginMulti(const std::string& extsCsv,
                std::function<void(const std::vector<std::string>& rels)> cb) {
    Job& j = job();
    j.on = true;
    j.multi = true;
    j.ext = extsCsv;
    j.exts = extsCsv;
    j.cb = nullptr;
    j.cbMulti = std::move(cb);
    j.chosen.clear();
    UI_LOG_INFO("[filepick] 进入多选模式 exts=%s", extsCsv.empty() ? "(任意)" : extsCsv.c_str());
    ensurePickUi();
}

bool active() { return job().on; }
bool multiActive() { return job().on && job().multi; }

bool chosen(const std::string& rel) {
    const Job& j = job();
    if (!j.multi) return false;
    return std::find(j.chosen.begin(), j.chosen.end(), rel) != j.chosen.end();
}

int chosenCount() { return job().multi ? (int)job().chosen.size() : 0; }

bool accept(const std::string& rel) {
    Job& j = job();
    if (!j.on) return false;
    if (!extMatchCsv(rel, j.exts)) return false;

    if (j.multi) {
        auto it = std::find(j.chosen.begin(), j.chosen.end(), rel);
        if (it == j.chosen.end()) j.chosen.push_back(rel);
        else j.chosen.erase(it);                 // 再点一次 = 取消勾选
        UI_LOG_INFO("[filepick] 勾选切换 %s -> 已选 %d 个", rel.c_str(), (int)j.chosen.size());
        return true;
    }

    auto cb = std::move(j.cb);
    j.on = false;
    j.cb = nullptr;
    j.exts.clear();
    j.ext.clear();
    closePickWindow();
    UI_LOG_INFO("[filepick] 选中 %s", rel.c_str());
    if (cb) cb(rel);
    return true;
}

bool finish() {
    Job& j = job();
    if (!j.on || !j.multi) return false;
    if (j.chosen.empty()) {
        UI_LOG_INFO("[filepick] 多选完成：一个都没勾，保持窗口不关");
        return false;
    }
    lastResults() = j.chosen;
    auto cb = std::move(j.cbMulti);
    j.on = false;
    j.multi = false;
    j.cbMulti = nullptr;
    j.exts.clear();
    j.ext.clear();
    closePickWindow();
    UI_LOG_INFO("[filepick] 多选完成：%d 个", (int)lastResults().size());
    if (cb) cb(lastResults());
    if (doneSink()) doneSink();
    return true;
}

void cancel() {
    Job& j = job();
    if (!j.on) return;
    j.on = false;
    j.multi = false;
    j.cb = nullptr;
    j.cbMulti = nullptr;
    j.exts.clear();
    j.ext.clear();
    j.chosen.clear();
    UI_LOG_INFO("[filepick] 选择取消");
}

const std::vector<std::string>& results() { return lastResults(); }

void setDoneSink(std::function<void()> sink) { doneSink() = std::move(sink); }

}  // namespace filepick
}  // namespace ui
