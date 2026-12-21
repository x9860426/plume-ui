#pragma once

namespace plat {

class IGlLoader {
public:
    virtual ~IGlLoader() = default;
    virtual void* getProcAddress(const char* name) = 0;
};


} // namespace plat