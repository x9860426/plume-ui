// AI生成
// 悬浮式文本实现（声明与口径见 FloatText.h）
// 归属：UI 引擎层（src/ui，编进 ui_engine），不属沙盒/游戏业务；宿主只调 API 与 collect。
#include "FloatText.h"

#include <algorithm>

#include "win/UiTime.h"     // ui::nowSec：全工程唯一时间源

namespace ui {

namespace {

struct Entry {
    unsigned id = 0;
    std::string msg;
    double born = 0.0;        // 触发时刻（nowSec 时间戳）
    FloatTextSpec spec;
};

// 进程内唯一一份在册表（宿主每帧回收过期项，不另建缓存）
std::vector<Entry> g_items;
unsigned g_nextId = 1;

// 平滑曲线：0..1 的平滑起停（两端导数为 0），位移与淡出共用同一形状
float smooth01(float x) {
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

// 收尾余量：最后一段走完后再多留一点，避免「刚淡到 0 就被回收」的跳帧
constexpr double kTailSec = 0.10;

} // namespace

unsigned floatText(const char* msg) {
    return floatText(msg, FloatTextSpec{});
}

unsigned floatText(const char* msg, const FloatTextSpec& spec) {
    if (!msg || !msg[0]) return 0;
    Entry e;
    e.id = g_nextId++;
    e.msg = msg;
    e.born = nowSec();
    e.spec = spec;
    // 负值一律夹到 0：参数无效 ≠ 参数不存在（这里只做边界保护，不改语义）
    e.spec.delaySec = std::max(0.0f, e.spec.delaySec);
    e.spec.holdSec = std::max(0.0f, e.spec.holdSec);
    e.spec.risePct = std::max(0.0f, e.spec.risePct);
    e.spec.riseDist = std::max(0.0f, e.spec.riseDist);
    e.spec.riseSec = std::max(0.0f, e.spec.riseSec);
    e.spec.fadeDelaySec = std::max(0.0f, e.spec.fadeDelaySec);
    e.spec.fadeSec = std::max(0.0f, e.spec.fadeSec);
    e.spec.fontPx = std::max(8.0f, e.spec.fontPx);   // 字号下限 8：再小就不是「焦点文字」了
    g_items.push_back(std::move(e));
    return g_items.back().id;
}

void floatTextClear(unsigned id) {
    if (id == 0) return;
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(),
                                 [id](const Entry& e) { return e.id == id; }),
                  g_items.end());
}

void floatTextClearAll() { g_items.clear(); }

int floatTextCount() { return (int)g_items.size(); }

void floatTextTick() {
    const double now = nowSec();
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(),
                                 [now](const Entry& e) {
                                     // 生命 = 延迟 + 停留 + max(位移用时, 淡出开始延迟+淡出用时) + 收尾余量
                                     const double life = (double)e.spec.delaySec + e.spec.holdSec +
                                                         std::max((double)e.spec.riseSec,
                                                                  (double)e.spec.fadeDelaySec + e.spec.fadeSec) +
                                                         kTailSec;
                                     return now - e.born >= life;
                                 }),
                  g_items.end());
}

void floatTextCollect(std::vector<FloatTextItem>& out) {
    out.clear();
    const double now = nowSec();
    for (const Entry& e : g_items) {
        const double t = now - e.born - (double)e.spec.delaySec;
        if (t < 0.0) continue;               // 还没到出现时刻：不占可见列表
        const float tt = (float)t;
        FloatTextItem it;
        it.msg = e.msg;
        it.fontPx = e.spec.fontPx;
        it.risePct = e.spec.risePct;
        it.riseDist = e.spec.riseDist;
        // 位移：停留段不动，之后按 riseSec 平滑走到 1
        const float tr = tt - e.spec.holdSec;
        it.dy01 = (tr <= 0.0f) ? 0.0f
                 : (e.spec.riseSec > 0.0f ? smooth01(tr / e.spec.riseSec) : 1.0f);
        // 透明度：出现后 fadeDelaySec 内保持全不透明，之后按 fadeSec 平滑到 0
        const float tp = tt - e.spec.fadeDelaySec;
        it.alpha = (tp <= 0.0f) ? 1.0f
                  : (e.spec.fadeSec > 0.0f ? 1.0f - smooth01(tp / e.spec.fadeSec) : 0.0f);
        out.push_back(std::move(it));
    }
}

} // namespace ui
