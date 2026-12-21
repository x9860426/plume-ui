// ============================================================
// 本机账号表实现（唯一实现，见 LocalAccount.h 的收编说明）
//
// 迁移自底页面内部实现，规则逐条保持：
//   - 缺省/异常数据按旧格式推断（有明文=已保存，无=无密码）
//   - 旧版「不保存」账号没有指纹 → 无法校验 → 迁移为无密码
//   - 已保存但明文为空 → 视为无密码
//   - ID 从 1001 起递增，读表后按最大 ID 续位（删账号不会重号）
// ============================================================
#include "LocalAccount.h"
#include "core/Assets.h"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <cstdio>

namespace ui {

using json = nlohmann::json;

// 账号表文件（<exe目录> 下，Assets 解析为 UTF-8 绝对路径）
static const char* kAccountsFile = "local_accounts.json";

std::string localPassHash(const std::string& s) {
    uint64_t h = 1469598103934665603ULL;
    const char* salt = "wanxiang-local-account";
    for (const char* p = salt; *p; ++p) {
        h ^= (uint64_t)(unsigned char)*p;
        h *= 1099511628211ULL;
    }
    for (size_t i = 0; i < s.size(); ++i) {
        h ^= (uint64_t)(unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)h);
    return std::string(buf);
}

int findLocalAccount(const std::vector<LocalAccount>& items, const std::string& name) {
    for (int i = 0; i < (int)items.size(); i++) {
        if (items[i].name == name) return i;
    }
    return -1;
}

void setLocalAccountPassword(std::vector<LocalAccount>& items, int index,
                             const std::string& pass, int passMode) {
    if (index < 0 || index >= (int)items.size()) return;
    LocalAccount& acc = items[index];
    acc.passMode = passMode;
    acc.password.clear();
    acc.hash.clear();
    if (passMode == PASS_SAVED) {
        acc.password = pass;
    } else if (passMode == PASS_UNSAVED) {
        acc.hash = localPassHash(pass);
    }
    // PASS_NONE：两种都不留（该账号以后免密码）
}

LocalAccount& createLocalAccount(std::vector<LocalAccount>& items, int& nextId,
                                 const std::string& name, const std::string& pass,
                                 int passMode) {
    items.push_back(LocalAccount());
    LocalAccount& acc = items.back();
    acc.name = name;
    acc.id = nextId++;                                  // 本地 ID 递增分配（1001 起）
    // 密码落库规则与「改密码」完全同一处（setLocalAccountPassword），不写第二遍
    setLocalAccountPassword(items, (int)items.size() - 1, pass, passMode);
    saveLocalAccounts(items);
    return acc;
}

bool loadLocalAccounts(std::vector<LocalAccount>& items, int& nextId) {
    items.clear();
    nextId = 1001;
    std::string text;
    if (!readFileUtf8(assetPath(kAccountsFile).c_str(), text) || text.empty()) return false;
    try {
        json j = json::parse(text);
        if (j.is_array()) {
            for (const auto& item : j) {
                LocalAccount acc;
                acc.id = item.value("id", 0);
                acc.name = item.value("name", std::string());
                acc.password = item.value("password", std::string());
                acc.hash = item.value("hash", std::string());
                // passMode 缺省时按旧格式推断：有密码 = 已保存，无密码 = 无密码账号
                acc.passMode = item.value("passMode",
                                          acc.password.empty() ? PASS_NONE : PASS_SAVED);
                if (acc.passMode < PASS_SAVED || acc.passMode > PASS_UNSAVED) {
                    acc.passMode = acc.password.empty() ? PASS_NONE : PASS_SAVED;
                }
                if (acc.passMode != PASS_SAVED) acc.password.clear();
                if (acc.passMode != PASS_UNSAVED) acc.hash.clear();
                // 旧版「未保存」账号没有指纹（无法校验）→ 迁移为无密码账号
                if (acc.passMode == PASS_UNSAVED && acc.hash.empty()) {
                    acc.passMode = PASS_NONE;
                }
                if (acc.passMode == PASS_SAVED && acc.password.empty()) {
                    acc.passMode = PASS_NONE;
                }
                if (acc.id > 0 && !acc.name.empty()) items.push_back(acc);
            }
        }
    } catch (...) {
        // 账号表损坏：按空表处理，不阻塞启动
    }
    for (const auto& acc : items) {
        if (acc.id >= nextId) nextId = acc.id + 1;
    }
    return true;
}

bool saveLocalAccounts(const std::vector<LocalAccount>& items) {
    json j = json::array();
    for (const auto& acc : items) {
        j.push_back({ {"id", acc.id}, {"name", acc.name},
                      {"passMode", acc.passMode}, {"password", acc.password},
                      {"hash", acc.hash} });
    }
    return writeFileUtf8(assetPath(kAccountsFile).c_str(), j.dump(2));
}

LocalLoginStatus verifyLocalLogin(const std::vector<LocalAccount>& items,
                                  const std::string& name, const std::string& pass,
                                  LocalAccount& out) {
    if (name.empty()) return LOCAL_LOGIN_NO_NAME;
    int idx = findLocalAccount(items, name);
    if (idx < 0) return LOCAL_LOGIN_NO_ACCOUNT;   // 不做隐式创建，必须走注册
    const LocalAccount& acc = items[idx];
    if (acc.passMode == PASS_SAVED) {
        if (pass.empty()) return LOCAL_LOGIN_NEED_PASS;
        if (acc.password != pass) return LOCAL_LOGIN_BAD_PASS;
    } else if (acc.passMode == PASS_UNSAVED) {
        if (pass.empty()) return LOCAL_LOGIN_NEED_PASS;
        if (localPassHash(pass) != acc.hash) return LOCAL_LOGIN_BAD_PASS;
    }
    // PASS_NONE：无密码，直接通过
    out = acc;
    return LOCAL_LOGIN_OK;
}

const char* localPassModeLabel(int passMode) {
    if (passMode == PASS_NONE) return u8"无密码";
    if (passMode == PASS_UNSAVED) return u8"不存明文";
    return u8"已保存";
}

} // namespace ui
