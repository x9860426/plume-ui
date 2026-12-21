#include "LuaWindowRegistry.h"
#include <cstring>

namespace ui {

LuaWindowRegistry g_luaWindows;

LuaWindowRegistry::~LuaWindowRegistry() {
    for (char* p : allocated_) delete[] p;
}

bool LuaWindowRegistry::registerWindow(const std::string& id, const std::string& title,
                                        const std::string& pageId, int tier,
                                        const char*& idOut, const char*& titleOut) {
    if (id.empty() || entries_.count(id)) return false;
    char* idBuf = new char[id.size() + 1];
    std::memcpy(idBuf, id.c_str(), id.size() + 1);
    char* titleBuf = new char[title.size() + 1];
    std::memcpy(titleBuf, title.c_str(), title.size() + 1);
    allocated_.push_back(idBuf);
    allocated_.push_back(titleBuf);
    idOut = idBuf;
    titleOut = titleBuf;
    LuaWindowEntry e;
    e.id = id;
    e.pageId = pageId.empty() ? id : pageId;
    e.tier = tier;
    entries_[id] = std::move(e);
    return true;
}

const LuaWindowEntry* LuaWindowRegistry::find(const std::string& id) const {
    auto it = entries_.find(id);
    return it != entries_.end() ? &it->second : nullptr;
}

bool LuaWindowRegistry::has(const std::string& id) const {
    return entries_.count(id) > 0;
}

void LuaWindowRegistry::clear() {
    for (char* p : allocated_) delete[] p;
    allocated_.clear();
    entries_.clear();
}

} // namespace ui