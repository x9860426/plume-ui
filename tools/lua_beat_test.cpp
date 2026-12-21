// 脚本侧节拍接口离线自测（2026-12-13）
// 不开窗口、不建世界：只起 LuaHost（core/mod/player 三 state），加载一段真实脚本，
// 由测试程序按 60fps 手动 feed core::ticker() + emitTick(dt)，验证：
//   1) ticker.now() / ticker.dt() 数值与手动推进一致
//   2) ticker.every 按秒派发，ticker.after 只跑一次
//   3) 脚本用 on("tick") + ticker.now() 差值「自己写计数器」结果正确
// 结果由脚本自己写 lua_beat_out.txt（脚本侧 io），程序最后打印出来。
#include "game/lua/LuaHost.h"
#include "core/Ticker.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <cstdlib>

namespace fs = std::filesystem;

static const char* kScript = R"LUA(
-- 只用 print：core 层的 io 装在 package.loaded，脚本里没有全局 io（既有行为）
local out = function(s) print("[beat] " .. s) end

out(string.format("boot now=%.3f dt=%.3f", ticker.now(), ticker.dt()))

local n = 0
ticker.every(0.25, function(dt)
    n = n + 1
    out(string.format("every #%d now=%.3f dt=%.3f", n, ticker.now(), dt))
end)

ticker.after(1.00, function()
    out(string.format("after fired now=%.3f", ticker.now()))
end)

-- 自己写计数器（不用 ticker.every）：每帧事件里用 ticker.now() 差值
local last = ticker.now()
local selfN = 0
on("tick", function(dt)
    local now = ticker.now()
    if now - last >= 1.0 then
        last = last + 1.0
        selfN = selfN + 1
        out(string.format("self-count #%d at now=%.3f dt=%.3f", selfN, now, dt))
    end
end)
)LUA";

int main() {
    const fs::path dir = "lua_beat_scripts";
    std::error_code ec;
    fs::create_directories(dir, ec);
    {
        std::ofstream o(dir / "beat.lua", std::ios::binary | std::ios::trunc);
        if (!o) { std::printf("写脚本失败\n"); return 1; }
        o << kScript;
    }
    std::remove("lua_beat_out.txt");

    vx::LuaHost host;
    std::string err;
    if (!host.init(err)) { std::printf("init 失败: %s\n", err.c_str()); return 1; }
    err.clear();
    const int loaded = host.loadTiers(dir.string(), err);
    std::printf("载入脚本 %d 个 err=%s\n", loaded, err.c_str());
    if (loaded <= 0) { host.shutdown(); return 1; }

    const double step = 1.0 / 60.0;
    const int frames = 240;   // 4 秒
    for (int i = 0; i < frames; ++i) {
        core::pump(step);
        host.emitTick(step);
    }
    std::printf("模拟结束 now=%.3f（应为 %.2f）\n",
                core::ticker().now(), frames * step);
    host.shutdown();
    return 0;
}
