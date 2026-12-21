#pragma once
namespace plat {
class ICrashReporter {
public:
    virtual ~ICrashReporter() = default;
    virtual void install() = 0;
    virtual void breadcrumb(const char* tag) = 0;
};
ICrashReporter* createCrashReporter();
} // namespace plat