#pragma once
// ============================================================
// UTF-8 资源 IO 单源（全引擎唯一文件读写入口）
//
// 存在的根因：MinGW CRT 的 fopen/ifstream 走 ANSI 代码页，
// Windows 中文用户名/中文目录下 UTF-8 路径直接打开失败
// （"no regular font" 的根源）。本模块统一提供：
//   assetsRoot()   资源根目录（exe 所在目录；非 Windows = CWD）
//   assetPath()    相对路径 → 资源根下完整路径（绝对路径直通）
//   openFileUtf8() UTF-8 路径 FILE* 打开（内部转宽字符 _wfopen）
//   readFileUtf8() 整文件读入字符串（JSON/文本统一入口）
//   writeFileUtf8() 字符串整文件写出
//
// 使用规则：任何资源/配置读写禁止直接 fopen/ifstream——
// 一律走本模块（中文路径全平台可用，一处修全局修）。
// ============================================================
#include <cstdio>
#include <string>
#include <vector>

// ---- 图标库目录单源（白实心图标 PNG 库）----
// 用法：UI_ICON("play.png")；相邻字面量编译期拼接，零运行期开销，也不破坏静态初始化。
// 目录只在这里写一次 —— 历史上「72 条失效图标路径」就是这段前缀被手抄了二十多遍，
// 改目录时漏改一处就静默变成空白图。
#define UI_ICON_DIR "assets/images/icons/white/"
#define UI_ICON(name) UI_ICON_DIR name
// 同一目录的 u8 版（表里原本是 u8"..." 的保持 u8 语义，不与窄字面量混拼）
#define UI_ICON_DIR_U8 u8"assets/images/icons/white/"
#define UI_ICON_U8(name) UI_ICON_DIR_U8 name

namespace ui {

// 资源根（首次调用锁定：Windows = exe 所在目录，其他平台 = 当前目录）。
// 修复 CWD 非资源根（IDE/脚本启动）时相对路径全部失效的问题。
const std::string& assetsRoot();

// 相对路径拼接：rel 相对资源根；绝对路径原样返回；空串返回根
std::string assetPath(const char* rel);

// UTF-8 路径打开（mode 语义同 fopen："rb"/"wb" 等）；
// Windows 内部 UTF-8→UTF-16 走 _wfopen，其他平台直通 fopen
FILE* openFileUtf8(const char* path, const char* mode);

// 整文件读入 out（二进制安全）；成功返回 true（空文件也成功）
bool readFileUtf8(const char* path, std::string& out);

// 字符串整体写出（二进制安全）；成功返回 true
bool writeFileUtf8(const char* path, const std::string& content);

// 递归列目录里指定扩展名的文件（UTF-8 绝对路径，深度优先、同级按名升序）。
// 全项目唯一的「递归枚举」实现：只走 plat::IFileSystem::listDir，
// 内部不碰 std::filesystem（那套在中文路径下按 ANSI 解释，会扫空）。
// ext = ".png" 这类带点扩展名，**支持逗号分隔多个**（".ttf,.otf"），大小写不敏感；
// nullptr / 空串 = 全部文件。maxDepth 防软链成环。
void listFilesRecursive(const std::string& absDir, const char* ext,
                        std::vector<std::string>& out, int maxDepth = 8);

// 后缀过滤（公开版，全工程唯一一份判断）：exts 逗号分隔多后缀、大小写不敏感、空 = 全部。
// 谁要「这个文件是不是我要的后缀」都调这里（listFiles 内部也走同一份静态实现）。
bool extMatchCsv(const std::string& path, const std::string& extsCsv);

// ---- 读文件/目录的唯一业务入口（2026-12-14 收编）----
// 业务不许自己拼目录 + listDir + 判后缀：一律调这两个（底下枚举/打开仍走 IFileSystem）。
//   dir 可为资源相对路径（"assets/fonts"、"themes"）或绝对路径（"C:/…"，贴图快捷目录那种）。
//   ui::listFiles("assets/fonts", ".ttf,.otf")           → 该目录下所有字体文件（绝对路径）
//   ui::listFiles("themes", ".json", 0)                  → 只看这一层
//   ui::openDirInShell("themes")                          → 资源管理器打开（不存在先建）
std::vector<std::string> listFiles(const std::string& dir,
                                   const std::string& exts = std::string(), int maxDepth = 8);
bool openDirInShell(const std::string& dir);

// 删文件（唯一删除入口）：相对路径按运行根、绝对直通；不存在返回 false。
// 注意：模组的写白名单在 Lua 侧（fs.remove）；这里是 C++ 内部工具用，不做层级判断。
bool removeFile(const std::string& path);

// 解码图片字节 → RGBA（全项目唯一 stbi_load_from_memory 入口）。
// bytes/size = 任意来源的字节流（文件读入、GLB 内嵌 buffer 等）；
// 输出 w×h×4 的 RGBA 像素，失败返回 false。
// 使用规则：禁止在 Assets 以外的地方直接调用 stbi_load_from_memory。
bool decodeImageBytes(const void* bytes, int size, int& w, int& h,
                      std::vector<unsigned char>& rgba);

// 只读图片宽高（不解码全像素、不建纹理）：画板「按图片真实大小摆元素」用
bool probeImageSize(const void* bytes, int size, int& w, int& h);

} // namespace ui