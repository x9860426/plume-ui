#include "IGlLoader.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace plat {

class GlLoaderWin : public IGlLoader {
public:
    void* getProcAddress(const char* name) override {
        void* proc = (void*)wglGetProcAddress(name);
        if (!proc) {
            proc = (void*)GetProcAddress(GetModuleHandleA("opengl32.dll"), name);
        }
        return proc;
    }
};

} // namespace plat
