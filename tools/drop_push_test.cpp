// ============================================================
// 掉落物液体推力离线自测（不开窗口）
//
// 目的：验证「流动水能推动掉落物」，并且用的推力值与玩家是同一个
// BlockProps::liquidPush（不是第二套参数）。
//
// 做法：
//   1) 平地（y=0..10 实心），(8,11,8) 放一格源水，推 40 拍让水铺开成坡；
//   2) 在水面边缘 spawn 一个掉落物（pickupDelay 拉长，保证不会被捡）；
//   3) 按 60fps 跑 3 秒 drops.update，看它有没有被水推出 x 位移；
//   4) 同一位置把 liquidPush 改成 0 再跑一遍，作为对照组（应几乎不动）。
//
// 跑法：0-Release/drop_push_test.exe
// ============================================================
#include "game/voxel/blocks.h"
#include "game/voxel/drops.h"
#include "game/voxel/fluid.h"
#include "game/voxel/world.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace vx;

static void buildMatter() {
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
}

static void buildFlat(World& w) {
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
}

// 跑一次：返回 3 秒后掉落物的水平位移
static double runOnce(double pushValue) {
    BlockProps src = g_blockProps[30];
    BlockProps flow = g_blockProps[32];
    src.liquidPush = (float)pushValue;
    flow.liquidPush = (float)pushValue;
    setBlockProps(30, src);
    setBlockProps(32, flow);

    World w(12345);
    buildFlat(w);
    w.setBlock(8, 11, 8, 30);   // 一格源水

    FluidFlow f;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                f.enqueue(8 + dx, 11 + dy, 8 + dz);
    for (int i = 0; i < 40; ++i) f.tick(w, 4096);

    // 水面剖面（y=11），确认真的铺成了坡
    std::printf("  y=11 水面剖面 x=2..14: ");
    for (int x = 2; x <= 14; ++x) {
        const uint8_t t = w.blockAt(x, 11, 8);
        if (!blockIsLiquid(t)) { std::printf(" -- "); continue; }
        const int lvl = (g_blockProps[t].liquidType == BlockProps::LIQ_SOURCE)
                      ? 127 : (w.metaAt(x, 11, 8) & 0x7F);
        std::printf("%3d ", lvl);
    }
    std::printf("\n");

    DropItems drops;
    // 放在 +x 边缘（水面更低的一侧），脚底 = 地面顶面 11.0
    drops.spawn(1, 12.5, 11.0, 8.5, 0.0, 0.0, 0.0, 999.0f, 1);

    std::vector<PickupStack> picked;
    const Vec3d farPos(1e6, 1e6, 1e6);   // 玩家在很远：不会被捡
    const double dt = 1.0 / 60.0;
    for (int i = 0; i < 180; ++i) drops.update(w, dt, farPos, picked);

    std::vector<DropView> views;
    drops.collectViews(views);
    if (views.empty()) { std::printf("  （掉落物没了）\n"); return 0.0; }
    const double moved = (double)views[0].x - 12.5;
    std::printf("  3 秒后位置 x=%.3f（起点 12.500），x 位移 %+.3f 格\n", views[0].x, moved);
    return moved;
}

int main() {
    buildMatter();
    std::printf("=== A组：physLiquidPush = 1.50（与玩家同一个值）===\n");
    const double movedA = runOnce(1.50);
    std::printf("=== B组：physLiquidPush = 0.00（对照）===\n");
    const double movedB = runOnce(0.00);

    std::printf("\n结论：推力组 %+.3f 格，对照组 %+.3f 格。", movedA, movedB);
    const bool ok = movedA > 0.30 && std::fabs(movedB) < 0.05;
    std::printf("%s\n", ok ? "PASS：流动水能把掉落物推走，且参数与玩家同值。"
                           : "FAIL：位移不符合预期。");
    return ok ? 0 : 1;
}
