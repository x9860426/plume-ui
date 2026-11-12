#include "platform/TimerPrecision.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace plat {

TimerPrecision::TimerPrecision(unsigned ms) {
#ifdef _WIN32
    if (ms == 0) return;
    if (timeBeginPeriod(ms) == TIMERR_NOERROR) {
        ms_ = ms;
        active_ = true;
    }
#else
    (void)ms;
#endif
}

TimerPrecision::~TimerPrecision() {
#ifdef _WIN32
    if (active_) timeEndPeriod(ms_);
#endif
}

} // namespace plat
