#include "ILogSink.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mutex>

namespace plat {

class LogSinkWin : public ILogSink {
public:
    void initConsoleUtf8() override {
        static std::once_flag once;
        std::call_once(once, [] {
            SetConsoleOutputCP(CP_UTF8);
            SetConsoleCP(CP_UTF8);
        });
    }
};

} // namespace plat

plat::ILogSink* plat::createLogSink() {
    static LogSinkWin instance;
    return &instance;
}
