// ============================================================
// 液体系统离线自测（不开窗口）：直接驱动 World + FluidFlow，
// 看在平地上放一格源水之后，水能不能按「流动距离」一格一格铺开。
//
// 跑法：构建后执行 0-Release/fluid_test.exe
// 输出：每拍处理数 / 队列长度 / 水面扩散格数，最后打一张 y=11 的平面图
//   S = 源水  F = 流动水  . = 空气  # = 固体
// ============================================================
#include "game/voxel/world.h"
#include "game/voxel/fluid.h"
#include "game/voxel/blocks.h"
#include <cstdio>

using namespace vx;

int main() {
    // 物性表：1 = 地面（实心），30 = 源水，32 = 流动水（与 engine/blocks/*.lua 同参数）
    BlockProps ground;
    ground.solid = true;
    ground.alpha = 1.0f;
    setBlockProps(1, ground);

    BlockProps src;
    src.solid = false;
    src.alpha = 0.55f;
    src.liquid[0] = 0.70f; src.liquid[1] = 0.70f; src.liquid[2] = 0.70f;
    src.liquidPush = 1.50f;
    src.liquidDist = 8;
    src.liquidTime = 1.00f;
    src.liquidType = BlockProps::LIQ_SOURCE;
    src.liquidFlowingId = 32;
    src.liquidSourceId  = 30;
    src.liquidFamily    = 1;
    src.liquidViscosity = 1;
    src.liquidRange     = 8;
    src.liquidRenewable = true;
    src.floodable       = false;
    setBlockProps(30, src);

    BlockProps flow = src;
    flow.liquidType = BlockProps::LIQ_FLOWING;
    flow.floodable  = true;
    setBlockProps(32, flow);

    World w(12345);

    // 3×3 区块的平地：y = 0..10 全石头，y = 11 是空气层
    for (int64_t cz = -1; cz <= 1; ++cz) {
        for (int64_t cx = -1; cx <= 1; ++cx) {
            w.ensureChunk(cx, cz);
            for (int lz = 0; lz < CHUNK; ++lz) {
                for (int lx = 0; lx < CHUNK; ++lx) {
                    const int64_t x = cx * CHUNK + lx, z = cz * CHUNK + lz;
                    for (int y = 0; y <= 10; ++y) w.setBlock(x, y, z, 1);
                }
            }
        }
    }

    // 玩家在 (8, 11, 8) 放一格源水
    w.setBlock(8, 11, 8, 30);

    FluidFlow f;
    // 模拟 fluidKick：3×3×3 邻居全排一次
    for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                f.enqueue(8 + dx, 11 + dy, 8 + dz);

    std::printf("tick processed pending waterCells\n");
    for (int t = 0; t < 20; ++t) {
        const int done = f.beat(w);   // 手动一拍（引擎里由 core::Ticker 按 1 秒派发这一拍）
        int cells = 0;
        for (int64_t z = 0; z < 24; ++z)
            for (int64_t x = 0; x < 24; ++x) {
                const uint8_t b = w.blockAt(x, 11, z);
                if (b == 30 || b == 32) ++cells;
            }
        std::printf("%2d    %6d  %6zu   %2d\n", t, done, f.pending(), cells);
    }

    std::printf("\nmap y=11 (x 0..23, z 0..23):\n");
    for (int z = 0; z < 24; ++z) {
        for (int x = 0; x < 24; ++x) {
            const uint8_t b = w.blockAt(x, 11, z);
            std::putchar(b == 30 ? 'S' : b == 32 ? 'F' : b == BLOCK_AIR ? '.' : '#');
        }
        std::putchar('\n');
    }
    return 0;
}
