#pragma once
// ============================================================
// 本机账号表（收编：登入页面 / 底页面共用唯一实现）
//
// 为什么收编：账号的「结构 + 密码方式 + 密码指纹 + 读写 + 登录校验」
// 原先只存在于底页面内部。登入页面成为启动默认页后同样需要这一套语义
// （同一个 local_accounts.json、同一套密码方式、同一套校验规则）。
// 同一段逻辑第二次出现 → 必须收库，否则两处规则漂移
// （登入页能登的账号，底页面登不上 = 两套认知）。
//
// 数据文件：<exe目录>/local_accounts.json
//   读写一律走 Assets（UTF-8 单源，中文路径可用），禁止直接 fopen。
// 形态：完全本机模拟，无网络、无服务端、无令牌。
// ============================================================
#include <string>
#include <vector>

namespace ui {

// 密码保存方式（账号表持久化字段，语义见下）
enum {
    PASS_SAVED   = 0,   // 已保存明文：以后登录必须输入且一致（可代填）
    PASS_NONE    = 1,   // 无密码：以后登录免密码
    PASS_UNSAVED = 2    // 不保存明文：只存指纹，下次仍须输入正确密码
};

struct LocalAccount {
    std::string name;      // 账号名
    std::string password;  // PASS_SAVED 时的明文（本机保存，可代填）
    std::string hash;      // PASS_UNSAVED 时的指纹（不留明文）
    int id = 0;            // 本地分配 ID（1001 起递增）
    int passMode = PASS_SAVED;
};

// 密码指纹（FNV-1a 64 + 固定盐）：不留明文也能校验
std::string localPassHash(const std::string& s);

// 按名查找下标（-1 = 不存在）
int findLocalAccount(const std::vector<LocalAccount>& items, const std::string& name);

// 读/写本机账号表（文件缺失或损坏 → 空表，不阻塞启动）
bool loadLocalAccounts(std::vector<LocalAccount>& items, int& nextId);
bool saveLocalAccounts(const std::vector<LocalAccount>& items);

// 新建账号（按 passMode 决定存明文 / 存指纹 / 都不存），返回新账号引用
LocalAccount& createLocalAccount(std::vector<LocalAccount>& items, int& nextId,
                                 const std::string& name, const std::string& pass,
                                 int passMode);

// 改密码（同时可改密码方式；pass 为空 = 该账号变无密码）
void setLocalAccountPassword(std::vector<LocalAccount>& items, int index,
                             const std::string& pass, int passMode);

// 登录校验结果（业务只切分支提示，不重复写判定逻辑）
enum LocalLoginStatus {
    LOCAL_LOGIN_OK = 0,        // 通过（out 为命中账号）
    LOCAL_LOGIN_NO_NAME,       // 账号名为空
    LOCAL_LOGIN_NO_ACCOUNT,    // 账号不存在
    LOCAL_LOGIN_NEED_PASS,     // 需要密码（含不存明文账号）
    LOCAL_LOGIN_BAD_PASS       // 密码错误
};
LocalLoginStatus verifyLocalLogin(const std::vector<LocalAccount>& items,
                                  const std::string& name, const std::string& pass,
                                  LocalAccount& out);

// 密码方式文案（列表标签 / 提示 / 修改表单共用，单源）
const char* localPassModeLabel(int passMode);

} // namespace ui
