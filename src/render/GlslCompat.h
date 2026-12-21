#pragma once
// 桌面 GLSL 330 core ↔ GLES 300 es 的唯一转换点。
//
// 同一段着色器源码要在两个后端跑，真正的差异只有三条：
//   1. 版本声明不同（#version 330 core / #version 300 es）；
//   2. GLSL ES 片元着色器必须显式声明 float 精度；
//   3. GLSL ES 3.00 不允许 uniform 带初始化值。
// 所以「转换」= 换头 + 去掉 uniform 初始值，其余语法两边都合法
// （in/out、texture()、fwidth、gl_VertexID、layout(location) 都是共同的）。
//
// 用法：把着色器字面量（仍按桌面写法维护，VK 侧也读同一份数学）交给 prepareGlsl，
// 再把返回的 std::string 喂给 glShaderSource。
#include <cstring>
#include <string>

namespace ui {

inline std::string prepareGlsl(const char* body) {
#if defined(__ANDROID__)
    std::string out;
    out.reserve((body ? std::strlen(body) : 0) + 160);
    out += "#version 300 es\n";
    out += "precision highp float;\n";
    out += "precision highp int;\n";
    out += "precision highp sampler2D;\n";
    const char* p = body ? body : "";
    while (*p) {
        const char* eol = std::strchr(p, '\n');
        const size_t len = eol ? (size_t)(eol - p) : std::strlen(p);
        std::string line(p, len);
        const bool isVersion = line.compare(0, 8, "#version") == 0;
        if (!isVersion) {
            const size_t first = line.find_first_not_of(" \t");
            if (first != std::string::npos && line.compare(first, 8, "uniform ") == 0) {
                const size_t eq = line.find('=');
                const size_t semi = line.find(';');
                if (eq != std::string::npos && semi != std::string::npos && eq < semi) {
                    line = line.substr(0, eq);
                    while (!line.empty() && (line.back() == ' ' || line.back() == '\t'))
                        line.pop_back();
                    line += ";";
                }
            }
            out += line;
            out += '\n';
        }
        if (!eol) break;
        p = eol + 1;
    }
    return out;
#else
    return std::string(body ? body : "");
#endif
}

} // namespace ui
