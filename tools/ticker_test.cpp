// ============================================================
// 引擎节拍计数器自测（core::Ticker）：验证
//   ① 到点才派发，每次调用都回反馈（fired / interval / elapsed / left）
//   ② 回调可以改下一拍间隔（液体换族：水 1 秒 ↔ 岩浆 2 秒）
//   ③ remove 之后不再派发
// 跑法：0-Release/ticker_test.exe
// ============================================================
#include "core/Ticker.h"
#include <cstdio>

namespace {

int g_beatA = 0;
int g_beatB = 0;

double onA(void* user, const core::Beat& b) {
    ++g_beatA;
    const int* swap = static_cast<const int*>(user);
    std::printf("  [A] fired elapsed=%.2f interval=%.2f left=%.2f -> 下一次 %.2f\n",
                b.elapsed, b.interval, b.left, swap ? 2.0 : 1.0);
    return swap ? 2.0 : 1.0;   // 交给系统：下一拍改成 2 秒
}

double onB(void* user, const core::Beat& b) {
    (void)user;
    ++g_beatB;
    std::printf("  [B] fired elapsed=%.2f interval=%.2f left=%.2f\n", b.elapsed, b.interval, b.left);
    return 0.0;                // 沿用当前间隔
}

// ---- 全局计数器用：A 第一拍里新增 B2，第二拍里把自己注销 ----
int      g_globalA = 0;
int      g_globalB = 0;
bool     g_added = false;
unsigned g_selfTicket = 0;

double onGlobalB(void*, const core::Beat&) {
    ++g_globalB;
    return 0.0;
}

double onGlobalA(void*, const core::Beat&) {
    ++g_globalA;
    if (!g_added) {
        g_added = true;
        core::ticker().add(0.5, &onGlobalB, nullptr, "globalB");   // 回调里新增任务
    }
    if (g_globalA >= 2 && g_selfTicket) {                          // 回调里注销自己
        core::ticker().remove(g_selfTicket);
        g_selfTicket = 0;
    }
    return 0.0;
}

} // namespace

int main() {
    core::Ticker tk;
    int swap = 1;
    const unsigned a = tk.add(1.0, &onA, &swap, "A");
    const unsigned b = tk.add(2.0, &onB, nullptr, "B");
    std::printf("ticker: 注册 2 个任务 count=%d\n", tk.count());

    std::printf("\n每 0.5 秒喂一次，共 12 次（6 秒）:\n");
    for (int i = 0; i < 12; ++i) {
        const core::Beat fb = tk.feed(0.5);
        std::printf("t=%4.1f fired=%d ticks=%d interval=%.2f left=%.2f\n",
                    (i + 1) * 0.5, (int)fb.fired, fb.ticks, fb.interval, fb.left);
    }
    std::printf("\nA 触发 %d 次（改 2 秒后应减少），B 触发 %d 次（2 秒一次，6 秒应 3 次）\n",
                g_beatA, g_beatB);

    tk.remove(b);
    const int before = g_beatB;
    for (int i = 0; i < 4; ++i) tk.feed(0.5);
    std::printf("remove(B) 后再喂 2 秒：B 新增 %d 次（应为 0），count=%d\n",
                g_beatB - before, tk.count());

    // ---- 全局计数器 + 回调里增删（脚本 ticker.every 就是这么用）----
    std::printf("\n=== 全局 core::ticker()：回调里新增/注销自己 ===\n");
    g_added = false;
    g_globalA = 0;
    g_globalB = 0;
    g_selfTicket = core::ticker().add(1.0, &onGlobalA, nullptr, "globalA");
    for (int i = 0; i < 10; ++i) {
        const core::Beat fb = core::pump(0.5);
        std::printf("t=%4.1f fired=%d ticks=%d 任务数=%d\n",
                    (i + 1) * 0.5, (int)fb.fired, fb.ticks, core::ticker().count());
    }
    std::printf("A 触发 %d 次（第 2 拍自己注销，应为 2）；B2 触发 %d 次（1.5 秒起每 0.5 秒）\n",
                g_globalA, g_globalB);

    // ---- 引擎时间接口（脚本 ticker.now / ticker.dt、自己攒计数器用）----
    std::printf("now=%.2f（10 x 0.5 后应为 5.00） dt=%.2f（应为 0.50）\n",
                core::ticker().now(), core::ticker().lastDt());
    return 0;
}
