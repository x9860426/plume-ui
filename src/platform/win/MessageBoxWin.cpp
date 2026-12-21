#include "IMessageBox.hpp"

#define WIN32_LEAN_AND_MEAN

#include <windows.h>

#include <cstdio>

namespace plat {

namespace {

// UTF-8 → 宽字符的唯一实现。MultiByteToWideChar 返回 0（转换失败）或 1（空串）
// 时直接返回空串 —— 绝不拿「长度 - 1」去构造 wstring（那是 (size_t)-1，必然崩）。
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring out((size_t)n, L'\0');          // n 含结尾 0，正好放下
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), n);
    out.resize((size_t)n - 1);                   // 去掉结尾 0，交给 c_str() 自己补
    return out;
}

} // namespace

class MessageBoxWin : public IMessageBox {
public:
    MsgBoxResult show(
        const std::string& message,
        const std::string& title,
        MsgBoxIcon icon,
        MsgBoxButtons buttons) override
    {
        int wicon = 0;
        switch (icon) {
            case MsgBoxIcon::Error:   wicon = MB_ICONERROR; break;
            case MsgBoxIcon::Warning: wicon = MB_ICONWARNING; break;
            case MsgBoxIcon::Info:    wicon = MB_ICONINFORMATION; break;
            default: break;
        }
        int wbtn = 0;
        switch (buttons) {
            case MsgBoxButtons::Ok:       wbtn = MB_OK; break;
            case MsgBoxButtons::OkCancel: wbtn = MB_OKCANCEL; break;
            case MsgBoxButtons::YesNo:    wbtn = MB_YESNO; break;
        }
        const std::wstring wtitle = utf8ToWide(title);
        const std::wstring wmsg   = utf8ToWide(message);
        int ret = MessageBoxW(nullptr, wmsg.c_str(), wtitle.c_str(), wicon | wbtn);
        switch (ret) {
            case IDOK:     return MsgBoxResult::Ok;
            case IDCANCEL: return MsgBoxResult::Cancel;
            case IDYES:    return MsgBoxResult::Yes;
            case IDNO:     return MsgBoxResult::No;
            default:       return MsgBoxResult::Ok;
        }
    }


};

} // namespace plat