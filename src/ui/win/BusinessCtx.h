#pragma once
#include <string>

namespace ui {

struct BusinessCtx {
    bool  hideHud = false;
    bool  autoOpenModPage = false;
    bool accountLoggedIn = false;
    std::string accountName;
    int  accountId = 0;
};

} // namespace ui