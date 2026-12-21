#pragma once
// ============================================================
// Lua 注册窗口注册表
// Lua 脚本通过 ui.window.register(id, config) 注册自定义窗口，
// 内部调用 RegisterWindowConfig 动态注册窗口配置，handlerName = "handler_lua_window"。
// 渲染/点击复用 ui_page 的页面表驱动逻辑（wiLayoutResolve + wiDrawLayerContent）。
//
// id/title 的持久存储：WindowConfig::id/title 是 const char*，必须指向永不搬迁的
// 内存。registerWindow 用 new char[] 分配，在析构时统一 delete[]，保证生命周期
// 覆盖所有 WindowConfig 引用（g_dynamicConfigs 是 deque，扩容不搬迁已有元素）。
// ============================================================
#include <map>
#include <string>
#include <vector>

namespace ui {

struct LuaWindowEntry {
    std::string id;
    std::string pageId;     // 页面表文件名（pages/<pageId>.lua）；空 = 用 id
    int tier = 3;            // 注册者层级（3=core, 2=mod, 1=player）
};

class LuaWindowRegistry {
public:
    ~LuaWindowRegistry();
    // 注册一个 Lua 窗口。idOut/titleOut 返回持久 C 字符串指针，
    // 用于 WindowConfig::id 和 WindowConfig::title。
    bool registerWindow(const std::string& id, const std::string& title,
                        const std::string& pageId, int tier,
                        const char*& idOut, const char*& titleOut);
    const LuaWindowEntry* find(const std::string& id) const;
    bool has(const std::string& id) const;
    void clear();
private:
    std::vector<char*> allocated_;                  // new char[] 分配的持久字符串
    std::map<std::string, LuaWindowEntry> entries_;
};

extern LuaWindowRegistry g_luaWindows;

} // namespace ui