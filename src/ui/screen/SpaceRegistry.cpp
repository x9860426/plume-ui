// Screen 骨架 · Space 注册表实现（显式 service：进程唯一）
#include "SpaceRegistry.h"
#include "BuiltinSpaces.h"
#include "../diag/ViolationSystem.h"
#include <cstring>

namespace ui {
namespace screen {
namespace {

// 显式 service 单例：SpaceType 注册表（进程唯一，跨窗共享；见《UI骨架规范》§2 跨窗共享服务）
std::vector<SpaceType>& spaceTable() {
    static std::vector<SpaceType> reg;
    return reg;
}

} // namespace

void registerSpace(const SpaceType& type) {
    if (!type.id || !type.id[0]) {
        UI_VIOLATION("SPACE_BAD_ID", u8"registerSpace 传了空 id：SpaceType.id 必须是非空唯一字符串（如 \"my.space\"）");
        return;
    }
    std::vector<SpaceType>& t = spaceTable();
    for (SpaceType& s : t) {
        if (std::strcmp(s.id, type.id) == 0) { s = type; return; }   // 重复登记 = 覆盖（幂等）
    }
    t.push_back(type);
}

const SpaceType* findSpace(const char* id) {
    if (!id || !id[0]) return nullptr;
    for (const SpaceType& s : spaceTable()) {
        if (s.id && std::strcmp(s.id, id) == 0) return &s;
    }
    return nullptr;
}

std::vector<std::string> listSpaceIds() {
    std::vector<std::string> out;
    for (const SpaceType& s : spaceTable()) {
        if (s.id) out.push_back(s.id);
    }
    return out;
}

void registerBuiltinSpaces() {
    // 幂等：已登记过就不再重复（不另存 static 布尔，直接问注册表）
    if (findSpace(kSpaceView3d.id)) return;
    REGISTER_SPACE(kSpaceView3d);
    REGISTER_SPACE(kSpaceProps);
    REGISTER_SPACE(kSpaceTestText);
    REGISTER_SPACE(kSpaceImeTest);
}

} // namespace screen
} // namespace ui