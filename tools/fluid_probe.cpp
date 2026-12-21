// ============================================================
// 液体真实配置探针（不开窗口）：直接从 <exe>/engine/blocks/*.lua 读注册表，
// 按 SandboxWorld::buildBlockPalette 同一套规则灌 BlockProps，然后：
//   1) 打印所有液体块的属性（type / 源或流动 / 互指 id / 距离 / 速度 / 族）
//   2) 用真实 type 在平地上放一格源水，跑 10 拍，看水到底流不流
//
// 跑法：0-Release/fluid_probe.exe
// ============================================================
#include "app/ContentRegistry.h"
#include "game/voxel/world.h"
#include "game/voxel/fluid.h"
#include "game/voxel/blocks.h"
#include <cstdio>
#include <string>
#include <vector>

using namespace vx;

int main() {
    const auto& bl = ui::content::blocks();
    std::printf("registry blocks = %d\n", (int)bl.size());
    if (bl.empty()) {
        std::printf("!! 注册表为空：engine/blocks 没读到（cwd=%s）\n", "");
        return 1;
    }

    // id → type（与 buildBlockPalette 一致：从 2 开始按注册表顺序）
    std::vector<std::pair<std::string, uint8_t>> idType;
    int t = 2;
    for (const auto& b : bl) {
        idType.push_back({ b.id, (uint8_t)t });
        ++t;
    }
    auto typeOf = [&](const std::string& id) -> uint8_t {
        for (const auto& e : idType) if (e.first == id) return e.second;
        return BLOCK_AIR;
    };

    // 与 SandboxWorld.cpp 第二趟同一套液体字段
    uint8_t waterSrc = BLOCK_AIR, waterFlow = BLOCK_AIR, ground = BLOCK_AIR;
    for (size_t i = 0; i < bl.size(); ++i) {
        const auto& b = bl[i];
        const uint8_t type = (uint8_t)(2 + i);
        const auto* lp = ui::content::liquidParentOf(b);
        const auto& src = lp ? *lp : b;

        BlockProps p;
        p.solid      = (b.collision == 1 || b.collision >= 3);
        p.alpha      = (float)b.transparency / 100.0f;
        p.liquidType = (uint8_t)((b.liquidType >= 0 && b.liquidType <= 2) ? b.liquidType : 0);
        p.liquidFamily = (uint8_t)((src.liquidFamily > 0 && src.liquidFamily < 256) ? src.liquidFamily : 0);
        p.liquidFlowingId = typeOf(b.liquidFlowingBlock);
        p.liquidSourceId  = typeOf(b.liquidSourceBlock);
        if (lp) {
            p.liquidSourceId = typeOf(lp->id);
            if (p.liquidFlowingId == BLOCK_AIR) p.liquidFlowingId = type;
        }
        if (b.liquidType == 1 && p.liquidFlowingId == BLOCK_AIR) {
            for (const auto& c : bl) {
                if (c.liquidType == 2 && c.liquidSourceBlock == b.id) {
                    p.liquidFlowingId = typeOf(c.id);
                    break;
                }
            }
        }
        p.liquidRange     = (uint8_t)((src.liquidFlowDist > 0 && src.liquidFlowDist < 256) ? src.liquidFlowDist : 8);
        p.liquidTime      = src.liquidFlowTime;
        p.liquidViscosity = src.liquidViscosity;
        p.liquidRenewable = (src.liquidRenewable != 0);
        p.floodable       = (src.floodable != 0);
        setBlockProps(type, p);

        if (b.liquidType == 1 || b.liquidType == 2) {
            std::printf("[liquid] id=%-10s type=%3d kind=%d family=%d flowId=%3d srcId=%3d dist=%3d time=%.2f push=%.2f parent=%s\n",
                        b.id.c_str(), (int)type, (int)b.liquidType, (int)src.liquidFamily,
                        (int)p.liquidFlowingId, (int)p.liquidSourceId, (int)p.liquidRange,
                        p.liquidTime, src.liquidPush, lp ? lp->id.c_str() : "-");
        }
        if (b.liquidType == 1 && src.liquidFamily == 1 && waterSrc == BLOCK_AIR) waterSrc = type;
        if (b.liquidType == 2 && src.liquidFamily == 1 && waterFlow == BLOCK_AIR) waterFlow = type;
        if (ground == BLOCK_AIR && p.solid && b.liquidType == 0 && b.collision == 1) ground = type;
    }
    std::printf("water src=%d flow=%d ground=%d\n", (int)waterSrc, (int)waterFlow, (int)ground);
    if (waterSrc == BLOCK_AIR) { std::printf("!! 没有 water 源块\n"); return 1; }
    if (ground == BLOCK_AIR) { std::printf("!! 没有可用地面块（取任意 solid）\n"); }

    World w(12345);
    for (int64_t cz = -1; cz <= 1; ++cz) {
        for (int64_t cx = -1; cx <= 1; ++cx) {
            w.ensureChunk(cx, cz);
            for (int lz = 0; lz < CHUNK; ++lz)
                for (int lx = 0; lx < CHUNK; ++lx) {
                    const int64_t x = cx * CHUNK + lx, z = cz * CHUNK + lz;
                    for (int y = 0; y <= 10; ++y) w.setBlock(x, y, z, ground);
                }
        }
    }
    w.setBlock(8, 11, 8, waterSrc);

    FluidFlow f;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                f.enqueue(8 + dx, 11 + dy, 8 + dz);

    std::printf("\ntick processed pending waterCells\n");
    for (int k = 0; k < 10; ++k) {
        const int done = f.beat(w);
        int cells = 0;
        for (int64_t z = 0; z < 24; ++z)
            for (int64_t x = 0; x < 24; ++x) {
                const uint8_t b = w.blockAt(x, 11, z);
                if (b != BLOCK_AIR) ++cells;
            }
        std::printf("%2d    %6d  %6zu   %2d\n", k, done, f.pending(), cells);
    }

    std::printf("\nmap y=11:\n");
    for (int z = 0; z < 24; ++z) {
        for (int x = 0; x < 24; ++x) {
            const uint8_t b = w.blockAt(x, 11, z);
            std::putchar(b == BLOCK_AIR ? '.' : (b == waterSrc ? 'S' : (b == waterFlow ? 'F' : '#')));
        }
        std::putchar('\n');
    }
    return 0;
}
