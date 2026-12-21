#pragma once
#include <string>

namespace plat {

enum class MsgBoxIcon {
    None,
    Error,
    Warning,
    Info,
};

enum class MsgBoxButtons {
    Ok,
    OkCancel,
    YesNo,
};

enum class MsgBoxResult {
    Ok,
    Cancel,
    Yes,
    No,
};

class IMessageBox {
public:
    virtual ~IMessageBox() = default;
    virtual MsgBoxResult show(
        const std::string& message,
        const std::string& title,
        MsgBoxIcon icon,
        MsgBoxButtons buttons) = 0;
};


} // namespace plat