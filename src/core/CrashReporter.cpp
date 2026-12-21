#include "CrashReporter.h"

#ifndef _WIN32

namespace ui {

void installCrashReporter() {}
void crashBreadcrumb(const char*) {}

} // namespace ui

#endif
