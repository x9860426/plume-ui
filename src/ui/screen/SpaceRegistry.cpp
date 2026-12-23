// Screen 骨架 · Space 注册表实现（显式 service：进程唯一）
#include "SpaceRegistry.h"
#include "BuiltinSpaces.h"
#include "../diag/ViolationSystem.h"
#include <cstring>
#include <deque>

namespace ui {
namespace screen {
namespace {

// 显式 service 单例：SpaceType 注册表（进程唯一，跨窗共享；见《UI骨架规范》§2 跨窗共享服务）
std::vector<SpaceType>& spaceTable() {
    static std::vector<SpaceType> reg;
    return reg;
}

// 生成型 Space id 字符串长存区（deque：push_back 不失效已有元素引用 → c_str 指针长期有效）
std::deque<std::string>& spaceIdStore() {
    static std::deque<std::string> store;
    return store;
}

} // namespace

const char* internSpaceId(const std::string& id) {
    spaceIdStore().push_back(id);
    return spaceIdStore().back().c_str();
}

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
    if (!findSpace(kSpaceImeTest.id)) REGISTER_SPACE(kSpaceImeTest);
    // 共享窗 Space（配置表驱动）：窗配置标了 WIN_SHARED → 自动登记 id "win.<配置id>" 的 Space（幂等，可重跑）
    registerSharedWindowSpaces();
    // 底页 Space（配置表驱动）：AppContent 注册表里的每个底页 → 自动登记 id "app.<底页名>" 的 Space（幂等，可重跑）
    registerAppContentSpaces();
}

} // namespace screen
} // namespace ui