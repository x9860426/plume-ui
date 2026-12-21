// 文件内容标签页（模组页 item.id == 3）· 布局组件
//
// 用户口径（2026-11-22）：
//   「点击lua或exe或md，分割新建标签（标签名字就是文件名字），下方里面显示文本，
//     可以改，如果按x提示是否保存（新建悬浮窗）」
//   → 点文件行 = 在该列标签条新建一枚标签，标签名 = 文件名（含扩展名）；
//     页面正文 = 该文件的文本（多行编辑，回车换行、上下键按行移动）；
//     标签 X 关闭时若内容改过 → 弹 file_confirm 悬浮窗问「保存 / 不保存 / 取消」。
//
// 数据单源：文件不放在 ModItem 里（ModItem 存在 vector 中，扩容会让 EditText 地址变化，
// 文本输入系统的 EditText* 焦点会悬垂），所以按「相对 exe 路径」存进 std::map，
// map 节点地址稳定，删标签时显式释放焦点再 erase。
//
// 二进制（如 .exe）不猜编码：检出 NUL/控制字符即判为只读，只显示一行提示，不吃输入。
#include "WinHandlers.h"
#include "WinControls.h"
#include "WindowButtons.h"
#include "WindowConfig.h"
#include "LayerStack.h"
#include "RegionSystem.h"
#include "TextInputSystem.h"
#include "WindowManager.h"
#include "ImageSystem.h"
#include "UiContext.h"
#include "../Element.h"
#include "../Theme.h"
#include "UiEngineContext.h"
#include "core/Assets.h"
#include "platform/iface/IFileSystem.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace ui {
namespace filedoc {

struct Doc {
    EditText edit;             // 多行编辑缓冲（multiline = true）
    std::string saved;         // 磁盘上的原文（判「未保存」用）
    bool binary = false;       // 非文本/过大 → 只读
    bool image  = false;       // 图片文件 → 正文区直接看图（不进编辑）
    bool loaded = false;

    // ---- 看图状态（仅 image）----
    float zoom = 0.0f;         // 0 = 自动适应视口（小图不放大）；>0 = 用户倍率
    float autoZoom = 1.0f;     // 上一帧算出的适应倍率（滚轮从这一步起步）
    bool  smooth = true;       // 抗锯齿（true 双线性平滑 / false 最近邻锐利像素）
    Rect  btnOut, btnIn, btnFit, btn11, btnAA;   // 标题行缩放工具条（渲染时埋，点击判定用）
    float viewW = 0.0f, viewH = 0.0f;     // 上一帧正文视口 → 滚轮算「适应」用

    // ---- 语法高亮缓存（buf 变了才重算；每帧只算一次哈希）----
    unsigned hlHash = 0;
    bool     hlValid = false;
    std::vector<wctl::TextSpan> spans;

    // ---- 最长行宽缓存（横向滚动条的存在与否、滑块比例都靠它）----
    float    maxLineW = 0.0f;
    float    maxWPx = 0.0f;
    unsigned maxWHash = 0;
    bool     maxWValid = false;
};

// ---- 文件查看器服务（跨标签共享的单一服务对象；收编原 store().docs 与散落 static）----
// ---- 正文整体字号（Ctrl + 加号 / 减号调节；下限=默认 12，上限 28）----
constexpr float kDocPxMin = 12.0f;
constexpr float kDocPxMax = 28.0f;
struct Store {
    std::map<std::string, Doc> docs;     // 路径（相对 exe）→ 编辑缓冲；map 节点地址稳定（焦点指针不会失效）
    // 拖选状态：鼠标在正文按下（记锚点）后移动 = 扩展选区；松开清
    bool selDrag = false;
    int  selSlot = -1;
    std::string selPath;
    // 图片平移状态：正文按下即拖动，内容跟随光标（滚动偏移由 RegionSystem 统一 clamp）
    bool imgDrag = false;
    int  imgDragSlot = -1;
    Vec2 imgDragLast;
    float docPx = kDocPxMin;             // 用户口径：「当前是最小值」
};
Store& store() { static Store s; return s; }

// ============================================================
// 语法高亮（按扩展名选语言 → 按字节扫出「着色片段」）
// 颜色不写死最终值：色相 ×0.62 + 前景（modPageReadableFg）×0.38，
// 黑底自动得到亮色、白底（UI 色设黑时）自动压深，换底色不用改代码。
// 用户口径：「lua c++ 的 // 是注释显示绿色，py 是 #」。
// ============================================================
enum Lang { L_NONE = 0, L_LUA, L_PY, L_CPP, L_JSON, L_SLASH, L_MD, L_TXT };

// 「// + /* */ 双注释族」：js/ts/css 与 C/C++ 共用一套扫描，只差 # 预处理与关键字表；
// 通用文本 L_TXT 也走这一族（多认 -- 与 #，见行注释段）
inline bool isSlashLang(Lang l) { return l == L_CPP || l == L_SLASH || l == L_TXT; }

struct HighColors {
    Color comment, str, keyword, number, preproc;
};

inline Color mixFg(float r, float g, float b) {
    const Color fg = modPageReadableFg();
    // 掺前景色的比例按底的明暗走：
    //   深底（前景白）—— 只掺 0.18，保住色相饱和度，否则绿/蓝被白冲成灰白（用户「一直是白色」）；
    //   浅底（前景黑）—— 掺 0.42 压深，黑字底上彩色也读得清。
    // 亮度用 0.299/0.587/0.114 的常规权重，阈值 0.5 = 「前景比中灰亮」。
    const float lum = 0.299f * fg.r + 0.587f * fg.g + 0.114f * fg.b;
    const float w = (lum > 0.5f) ? 0.18f : 0.42f;
    return Color((1.0f - w) * r + w * fg.r,
                 (1.0f - w) * g + w * fg.g,
                 (1.0f - w) * b + w * fg.b);
}

inline HighColors highColors() {
    HighColors h;
    h.comment = mixFg(0.35f, 0.85f, 0.45f);   // 注释：绿
    h.str     = mixFg(0.95f, 0.68f, 0.35f);   // 字符串：橙
    h.keyword = mixFg(0.48f, 0.66f, 1.00f);   // 关键字：蓝
    h.number  = mixFg(0.80f, 0.55f, 0.95f);   // 数字：紫
    h.preproc = mixFg(0.40f, 0.85f, 0.95f);   // 预处理（#include/#define）：青
    return h;
}

inline bool endsWith(const std::string& s, const char* suf) {
    const size_t n = std::strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

// 图片文件：打开标签后正文区直接看图（不走文本编辑）
inline bool isImagePath(const std::string& path) {
    static const char* kExt[] = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".gif", ".webp", ".psd"};
    for (const char* e : kExt) if (endsWith(path, e)) return true;
    return false;
}

inline Lang langOf(const std::string& path) {
    if (endsWith(path, ".lua")) return L_LUA;
    if (endsWith(path, ".py")) return L_PY;
    if (endsWith(path, ".c") || endsWith(path, ".h") || endsWith(path, ".cpp") ||
        endsWith(path, ".hpp") || endsWith(path, ".cc") || endsWith(path, ".hh")) return L_CPP;
    if (endsWith(path, ".json")) return L_JSON;
    if (endsWith(path, ".js") || endsWith(path, ".jsx") || endsWith(path, ".ts") ||
        endsWith(path, ".tsx") || endsWith(path, ".mjs") || endsWith(path, ".cjs") ||
        endsWith(path, ".css") || endsWith(path, ".scss") || endsWith(path, ".less") ||
        endsWith(path, ".glsl") || endsWith(path, ".vert") || endsWith(path, ".frag"))
        return L_SLASH;                       // 只是 // 与 /* */ 双注释族，不认 # 预处理
    if (endsWith(path, ".md") || endsWith(path, ".markdown")) return L_MD;
    // 通用文本：新建文件的默认扩展名就是 .txt，这些也必须有颜色，不能落 L_NONE 全白
    if (endsWith(path, ".txt") || endsWith(path, ".log") || endsWith(path, ".ini") ||
        endsWith(path, ".cfg") || endsWith(path, ".conf") || endsWith(path, ".yaml") ||
        endsWith(path, ".yml") || endsWith(path, ".toml")) return L_TXT;
    if (path.find('.') == std::string::npos) return L_TXT;   // 无扩展名（新建空文件）也当通用文本
    return L_NONE;
}

inline bool wordIn(const char* const* list, size_t n, const std::string& w) {
    for (size_t i = 0; i < n; i++) if (w == list[i]) return true;
    return false;
}

inline bool isIdentStart(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
inline bool isIdentChar(unsigned char c) {
    return isIdentStart(c) || (c >= '0' && c <= '9');
}
inline bool isDigit(unsigned char c) { return c >= '0' && c <= '9'; }

// 全量扫描（只在 buf 变化时跑）：注释 → 字符串 → 正则/数字 → 标识符（关键字）
inline void tokenize(const std::string& b, Lang lang, const HighColors& hc,
                     std::vector<wctl::TextSpan>& out) {
    out.clear();
    if (lang == L_NONE) return;
    const int n = (int)b.size();
    int i = 0;
    bool blockCmt = false;   // /* */ 或 --[[ ]] 的跨行状态

    // 关键字表
    static const char* kLua[] = { "and","break","do","else","elseif","end","false","for","function",
        "goto","if","in","local","nil","not","or","repeat","return","then","true","until","while" };
    static const char* kPy[]  = { "False","None","True","and","as","break","class","continue","def",
        "elif","else","except","finally","for","from","global","if","import","in","is","lambda",
        "nonlocal","not","or","pass","raise","return","try","while","with","yield","self" };
    static const char* kCpp[] = { "alignas","auto","bool","break","case","catch","char","class","const",
        "constexpr","continue","default","delete","do","double","else","enum","explicit","export","extern",
        "false","float","for","friend","goto","if","inline","int","long","mutable","namespace","new",
        "noexcept","nullptr","operator","private","protected","public","register","return","short",
        "signed","sizeof","static","struct","switch","template","this","throw","true","try","typedef",
        "typename","union","unsigned","using","virtual","void","volatile","while" };
    static const char* kJson[] = { "true","false","null" };
    static const char* kJs[] = { "as","async","await","break","case","catch","class","const",
        "continue","debugger","default","delete","do","else","enum","export","extends","false",
        "finally","for","from","function","get","if","implements","import","in","instanceof",
        "interface","let","new","null","of","package","private","protected","public","readonly",
        "return","set","static","super","switch","this","throw","true","try","typeof","var",
        "void","while","with","yield" };

    while (i < n) {
        const unsigned char c = (unsigned char)b[(size_t)i];

        // 换行（块注释状态保留）
        if (c == '\n') { i++; continue; }

        // —— 块注释延续 ——
        if (blockCmt) {
            const int s = i;
            if (lang == L_MD) {                    // <!-- … -->
                while (i < n && !(b[(size_t)i] == '-' && i + 2 < n &&
                                  b[(size_t)i + 1] == '-' && b[(size_t)i + 2] == '>')) i++;
                if (i + 2 < n) { i += 3; blockCmt = false; }
            } else if (isSlashLang(lang)) {        // /* … */
                while (i < n && !(b[(size_t)i] == '*' && i + 1 < n && b[(size_t)i + 1] == '/')) i++;
                if (i < n) { i += 2; blockCmt = false; }
            } else {   // lua --[[ ]]
                while (i < n && !(b[(size_t)i] == ']' && i + 1 < n && b[(size_t)i + 1] == ']')) i++;
                if (i < n) { i += 2; blockCmt = false; }
            }
            if (i > s) out.push_back({ s, i, hc.comment });
            continue;
        }

        // —— 行注释 ——
        if (lang == L_LUA && c == '-' && i + 1 < n && b[(size_t)i + 1] == '-') {
            if (i + 3 < n && b[(size_t)i + 2] == '[' && (b[(size_t)i + 3] == '[' || b[(size_t)i + 3] == '=')) {
                blockCmt = true;                    // --[[ … ]]
                i += 3;                              // 起始标记按注释色一起吃掉（下面统一 push）
                continue;
            }
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.comment });
            continue;
        }
        // 用户口径：「lua c++ 文件 // 就是注释显示绿色」——lua 里 // 也当注释认
        // （真 lua 里 // 不合法，但用户就是拿它当注释写，跟着用户口径走）
        if (lang == L_LUA && c == '/' && i + 1 < n && b[(size_t)i + 1] == '/') {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.comment });
            continue;
        }
        // 通用文本（.txt/.log/.ini/无扩展名）：-- / # 都当行注释，宽口径不漏色
        if (lang == L_TXT && c == '-' && i + 1 < n && b[(size_t)i + 1] == '-') {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.comment });
            continue;
        }
        if (lang == L_PY && c == '#') {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.comment });
            continue;
        }
        if (lang == L_TXT && c == '#') {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.comment });
            continue;
        }
        if (isSlashLang(lang) && c == '/' && i + 1 < n && b[(size_t)i + 1] == '/') {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.comment });
            continue;
        }
        if (isSlashLang(lang) && c == '/' && i + 1 < n && b[(size_t)i + 1] == '*') {
            blockCmt = true;
            i += 2;
            const int s = i - 2;
            while (i < n && !(b[(size_t)i] == '*' && i + 1 < n && b[(size_t)i + 1] == '/')) i++;
            if (i < n) { i += 2; blockCmt = false; }
            out.push_back({ s, i, hc.comment });
            continue;
        }

        // —— Markdown：行首 # 标题（关键字色）、<!-- --> 注释、`code` 反引号 ——
        if (lang == L_MD && c == '<' && i + 3 < n && b[(size_t)i + 1] == '!' &&
            b[(size_t)i + 2] == '-' && b[(size_t)i + 3] == '-') {
            const int s = i;
            i += 4;
            while (i < n && !(b[(size_t)i] == '-' && i + 2 < n &&
                              b[(size_t)i + 1] == '-' && b[(size_t)i + 2] == '>')) i++;
            if (i + 2 < n) i += 3;                 // 没闭合就吃到尾（下次不再是注释态）
            out.push_back({ s, i, hc.comment });
            continue;
        }
        if (lang == L_MD && c == '#' && (i == 0 || b[(size_t)i - 1] == '\n')) {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.keyword });
            continue;
        }
        if (lang == L_MD && c == '`') {
            const int s = i;
            i++;
            while (i < n && b[(size_t)i] != '`' && b[(size_t)i] != '\n') i++;
            if (i < n && b[(size_t)i] == '`') i++;
            out.push_back({ s, i, hc.str });
            continue;
        }

        // —— 字符串（单/双引号；转义 \ 跳过；到行尾强制结束）——
        if (c == '"' || c == '\'') {
            const int s = i;
            const char q = (char)c;
            i++;
            while (i < n) {
                const char ch = b[(size_t)i];
                if (ch == '\\' && i + 1 < n) { i += 2; continue; }
                if (ch == q) { i++; break; }
                if (ch == '\n') break;              // 不跨行（三引号/原始串按普通串处理）
                i++;
            }
            out.push_back({ s, i, hc.str });
            continue;
        }

        // —— 预处理（C/C++：#include / #define … 到行尾）——
        if (lang == L_CPP && c == '#') {
            const int s = i;
            while (i < n && b[(size_t)i] != '\n') i++;
            out.push_back({ s, i, hc.preproc });
            continue;
        }

        // —— 数字 ——
        if (isDigit(c)) {
            const int s = i;
            i++;
            while (i < n) {
                const unsigned char d = (unsigned char)b[(size_t)i];
                if (isDigit(d) || (d >= 'a' && d <= 'f') || (d >= 'A' && d <= 'F') ||
                    d == 'x' || d == 'X' || d == '.' || d == '_') i++;
                else break;
            }
            out.push_back({ s, i, hc.number });
            continue;
        }

        // —— 标识符 / 关键字 ——
        if (isIdentStart(c)) {
            const int s = i;
            while (i < n && isIdentChar((unsigned char)b[(size_t)i])) i++;
            const std::string w = b.substr((size_t)s, (size_t)(i - s));
            bool kw = false;
            if (lang == L_LUA) kw = wordIn(kLua, sizeof(kLua) / sizeof(kLua[0]), w);
            else if (lang == L_PY) kw = wordIn(kPy, sizeof(kPy) / sizeof(kPy[0]), w);
            else if (lang == L_CPP) kw = wordIn(kCpp, sizeof(kCpp) / sizeof(kCpp[0]), w);
            else if (lang == L_SLASH) kw = wordIn(kJs, sizeof(kJs) / sizeof(kJs[0]), w);
            else if (lang == L_JSON) kw = wordIn(kJson, sizeof(kJson) / sizeof(kJson[0]), w);
            if (kw) out.push_back({ s, i, hc.keyword });
            continue;
        }

        i++;   // 其余字符（含 UTF-8 中文）原样跳过
    }
}

inline unsigned fnv1a(const std::string& s) {    unsigned h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}

// 高亮只在「文本变了」时重算；只给普通大小的文本做（512KB 只读/大文件不做）
constexpr int kMaxHlBytes = 200 * 1024;

// ============================================================
// 几何与配色（与设置页/文件树同口径）
// ============================================================
constexpr float kHeadH    = 26.0f;
constexpr float kPadX     = 10.0f;
constexpr float kPx       = 12.0f;
constexpr float kTitlePx  = 13.0f;
constexpr float kHintPx   = 10.0f;
constexpr float kToolPx   = 11.0f;      // 图片标签缩放工具条按钮字号（逻辑像素）
constexpr float kTextA    = 0.88f;   // 正文文字
constexpr float kLineA    = 0.10f;
constexpr float kTopLineA = 0.08f;
constexpr float kDirtyA   = 0.78f;   // 未保存提示（比普通计数亮一档）

constexpr int kMaxDocBytes = 512 * 1024;   // 单文件编辑上限（超过判只读，防卡主线程）
constexpr float kDocBarThick = 2.6f;       // 正文页轨道厚度（逻辑像素；比全局模板细轨更细）

// ---- 正文整体字号（Ctrl + 加号 / 减号调节；下限=默认 12，上限 28）----

inline float docPx() { return store().docPx; }

// ---- 行号槽（gutter）----
// 宽度 = 位数 × 数字宽 + 左右留白。位数随总行数增长（9→2位、99→3位、999→4位），
// 数字宽走 measureTextScaled（等宽假定由字体决定；无硬编码像素）。
constexpr float kGutterPad = 3.0f;    // 行号左侧留白
constexpr float kGutterGap = 9.0f;    // 行号与正文之间的空隙
constexpr float kGutterA   = 0.28f;   // 普通行号
constexpr float kGutterCurA = 0.66f;  // 光标所在行

inline int gutterDigits(int lines) {
    int dg = 1;
    while (lines >= 10) { lines /= 10; dg++; if (dg >= 6) break; }
    return dg;
}
inline float gutterWidth(int lines) {
    if (lines <= 0) return 0.0f;
    const float s = g_uiCtx.scale;
    const float digitW = wctl::measureTextScaled(g_uiCtx.font, "0", docPx());
    return (float)gutterDigits(lines) * digitW + (kGutterPad + kGutterGap) * s;
}

// 长行测宽缓存：行宽只跟「文本 + 字号」有关，两者都没变就用上一帧的
inline void refreshMaxLineW(Doc& d, const std::string& path) {
    const unsigned hsh = fnv1a(d.edit.buf);
    if (d.maxWValid && d.maxWHash == hsh && d.maxWPx == docPx()) return;
    float w = 0.0f;
    const int n = wctl::textAreaLineCount(d.edit.buf);
    for (int i = 0; i < n; i++) {
        const std::string lt = wctl::textAreaLineText(d.edit.buf, i);
        w = std::max(w, wctl::measureTextScaled(g_uiCtx.font, lt.c_str(), docPx()));
    }
    d.maxLineW = w;
    d.maxWHash = hsh;
    d.maxWPx = docPx();
    d.maxWValid = true;
    (void)path;
}

// 区域 id：与文件树的区域分开，同一窗口内唯一
inline const char* regionId(int slot) {
    static const char* ids[3] = { "mod_doc#0", "mod_doc#1", "mod_doc#2" };
    return (slot >= 0 && slot < 3) ? ids[slot] : ids[0];
}

// 取路径里的文件名（标签名、标题都用它）
inline std::string baseName(const std::string& path) {
    const size_t p = path.find_last_of('/');
    return (p == std::string::npos) ? path : path.substr(p + 1);
}

// 非文本判定：含 NUL、含 8 以下控制字符、或超过编辑上限
inline bool looksBinary(const std::string& s) {
    if ((int)s.size() > kMaxDocBytes) return true;
    if (s.find('\0') != std::string::npos) return true;
    for (char ch : s) if ((unsigned char)ch < 8) return true;
    return false;
}

// 取（必要时读盘）某文件的编辑缓冲
inline Doc& docFor(const std::string& path) {
    auto it = store().docs.find(path);
    if (it != store().docs.end()) return it->second;

    Doc& d = store().docs[path];
    d.image = isImagePath(path);
    std::string data;
    if (d.image) {
        // 图片不读成文本：正文区直接走 ImageSystem
        d.binary = false;
        d.loaded = true;
        return d;
    }
    if (!plat::createFileSystem()->readFile(assetPath(path.c_str()), data)) {
        data = u8"-- 读取失败（文件不存在或无权限）\n";
        d.binary = false;
    } else {
        d.binary = looksBinary(data);
    }
    if (d.binary) data = u8"[非文本或超大文件：本页只做提示，不提供编辑]\n";
    d.edit.buf   = data;
    d.edit.orig  = data;
    d.edit.caret = 0;
    d.edit.multiline = true;
    d.edit.filter = TEXT_ANY;
    d.edit.maxBytes = kMaxDocBytes;
    d.saved = data;
    d.loaded = true;
    return d;
}

inline bool isDirty(const Doc& d) { return d.edit.buf != d.saved; }

}   // namespace filedoc

// ============================================================
// 对外接口
// ============================================================
void renderFileDocPanel(RenderDevice* dev, WindowInstance& win, const Rect& area,
                        modpage::ModItem& item, float alpha, int slot) {
    using namespace filedoc;
    if (!dev || item.docPath.empty()) return;
    if (area.size.x < 2.0f || area.size.y < 2.0f) return;
    Doc& d = docFor(item.docPath);

    const float s = g_uiCtx.scale;
    const Color fg = modPageFgColor();

    // 顶部切线（与设置页/文件树同骨架）
    drawRect(dev, Rect(Vec2(area.pos.x, area.pos.y + 2.0f * s), Vec2(area.size.x, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, kTopLineA * alpha));

    // 标题 = 文件名；右侧 = 行数 / 未保存 / 只读
    const std::string name = baseName(item.docPath);
    const float titleY = area.pos.y + kHeadH * s * 0.5f - 13.0f * s + 3.0f * s;
    // 图片标签：先量出缩放工具条的实际宽（按钮按文字宽自适应，避免互相压住），
    // 文件名按它让位；窄列时工具条从右端截断，不会溢出到正文外面。
    static const float kToolMinLogW[5] = { 22.0f, 22.0f, 34.0f, 28.0f, 36.0f };
    float imgToolsW = 0.0f;
    if (d.image) {
        const char* lb[5] = { u8"-", u8"+", u8"适应", u8"1:1", d.smooth ? u8"平滑" : u8"锐利" };
        for (int i = 0; i < 5; i++) {
            const float tw = wctl::measureTextScaled(g_uiCtx.font, lb[i], kToolPx);
            imgToolsW += std::max(kToolMinLogW[i], tw + 12.0f) + 3.0f;
        }
        imgToolsW = imgToolsW * s + 6.0f * s;
    }
    const float nameReserve = (d.image ? imgToolsW + 8.0f * s : 120.0f * s);
    wctl::drawTextScaled(dev, g_uiCtx.font, name.c_str(),
                         Rect(Vec2(area.pos.x + 4.0f * s, titleY),
                              Vec2(std::max(0.0f, area.size.x - nameReserve), 26.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.95f * alpha), kTitlePx, 0);

    const int lines = wctl::textAreaLineCount(d.edit.buf);
    const bool dirty = isDirty(d);
    const float px = docPx();
    char hint[64];

    // ---- 图片文件：正文区直接显示图片（可缩放；超出视口走区域滚动，小于视口居中）----
    if (d.image) {
        const ImageTex& img = g_images.load(dev, item.docPath.c_str(), 0);
        const float statusH = 16.0f * s;      // 底部状态条（尺寸/倍率文字位，不压按钮也不压图）
        const float imgBodyTop = area.pos.y + kHeadH * s;
        const Rect iview(area.pos.x, imgBodyTop, area.size.x,
                         std::max(0.0f, area.size.y - kHeadH * s - statusH));
        d.viewW = iview.size.x;
        d.viewH = iview.size.y;

        // 标题行右侧：看图工具条（- / + / 适应 / 1:1 / 抗锯齿）。
        // 宽按文字实测自适应；放不下（窄列）从左边截断，绝不压到文件名上。
        const float bh = 20.0f * s;
        const float by = area.pos.y + (kHeadH * s - bh) * 0.5f;
        const float fpx = kToolPx * s;
        float rbX = area.pos.x + area.size.x - 3.0f * s;
        auto placeBtn = [&](int idx, const char* label) {
            const float tw = wctl::measureTextScaled(g_uiCtx.font, label, kToolPx);
            const float wpx = std::max(kToolMinLogW[idx], tw + 12.0f) * s;
            rbX -= wpx;
            const bool fits = (rbX >= area.pos.x + 2.0f * s);
            const Rect r(Vec2(rbX, by), Vec2(wpx, bh));
            if (fits) wctl::drawBtn(dev, r, label, false, alpha, fpx);
            rbX -= 3.0f * s;
            return fits ? r : Rect();
        };
        d.btnAA  = placeBtn(4, d.smooth ? u8"平滑" : u8"锐利");
        d.btn11  = placeBtn(3, u8"1:1");
        d.btnFit = placeBtn(2, u8"适应");
        d.btnIn  = placeBtn(1, u8"+");
        d.btnOut = placeBtn(0, u8"-");

        // 自动倍率 = 铺满视口（小图不放大）
        float autoZ = 1.0f;
        if (img.ok() && iview.size.x > 1.0f && iview.size.y > 1.0f) {
            const float fx = iview.size.x / (float)img.w;
            const float fy = iview.size.y / (float)img.h;
            autoZ = (fx < fy) ? fx : fy;
            if (autoZ > 1.0f) autoZ = 1.0f;
            if (autoZ < 0.02f) autoZ = 0.02f;
        }
        const float z = (d.zoom > 0.0f) ? d.zoom : autoZ;
        d.autoZoom = autoZ;

        if (img.ok())
            snprintf(hint, sizeof(hint), u8"%d × %d px · %d%%（滚轮缩放）", img.w, img.h,
                     (int)(z * 100.0f + 0.5f));
        else
            snprintf(hint, sizeof(hint), u8"图片读取失败");
        drawRect(dev, Rect(Vec2(area.pos.x, imgBodyTop - 1.0f * s), Vec2(area.size.x, 1.0f * s)),
                 Color(fg.r, fg.g, fg.b, kLineA * alpha));
        if (iview.size.x < 8.0f || iview.size.y < 8.0f) return;

        const float zw = (float)img.w * z, zh = (float)img.h * z;
        const float icw = img.ok() ? std::max(zw, iview.size.x) : 0.0f;
        const float ich = img.ok() ? std::max(zh, iview.size.y) : iview.size.y;
        RegionHandle ih = g_regions.begin(dev, win, {
            iview.pos.x - win.x, iview.pos.y - win.y, iview.size.x, iview.size.y,
            0, regionId(slot), 0, icw, false, kDocBarThick });
        if (!ih.valid) return;
        if (img.ok()) {
            // 小于视口 → 居中；大于视口 → 按倍率铺开，靠区域滚动看（逐帧按 scrollX/scrollY 平移）
            const float cx = (zw < ih.contentW) ? (ih.contentW - zw) * 0.5f : 0.0f;
            const float cy = (zh < ih.clipH)    ? (ih.clipH - zh) * 0.5f : 0.0f;
            const Rect dst(Vec2(ih.clipX + cx - ih.scrollX, ih.clipY + cy - ih.scrollY),
                           Vec2(zw, zh));
            dev->setTextureFilter(img.tex, d.smooth);      // 平滑 / 最近邻（像素画锐利）
            g_images.draw(dev, img, dst, alpha, Color(1.0f, 1.0f, 1.0f, 1.0f));
        } else {
            const float tw = std::max(0.0f,
                ((ih.contentW > 1.0f) ? ih.contentW : iview.size.x) - 12.0f * s);
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"图片读取失败或格式不支持",
                                 Rect(Vec2(ih.clipX + 6.0f * s, ih.clipY + 6.0f * s),
                                      Vec2(tw, 24.0f * s)),
                                 Color(fg.r, fg.g, fg.b, kTextA * alpha), px, 0);
        }
        g_regions.end(dev, ih, ich);

        // 底部状态条：尺寸 / 倍率 / 操作提示（图片区之外，不与标题按钮冲突）
        const Rect stat(area.pos.x, imgBodyTop + iview.size.y, area.size.x, statusH);
        if (stat.size.y > 1.0f) {
            drawRect(dev, stat, Color(fg.r, fg.g, fg.b, 0.05f * alpha));
            drawRect(dev, Rect(Vec2(stat.pos.x, stat.pos.y), Vec2(stat.size.x, 1.0f * s)),
                     Color(fg.r, fg.g, fg.b, kLineA * alpha));
            wctl::drawTextScaled(dev, g_uiCtx.font, hint,
                                 Rect(Vec2(stat.pos.x + 6.0f * s, stat.pos.y),
                                      Vec2(std::max(0.0f, stat.size.x - 12.0f * s), stat.size.y)),
                                 Color(fg.r, fg.g, fg.b, 0.72f * alpha), kHintPx, 0);
        }
        return;
    }

    if (d.binary)      snprintf(hint, sizeof(hint), u8"只读");
    else if (dirty)    snprintf(hint, sizeof(hint), u8"• 未保存 · %d 行 · %dpx", lines, (int)px);
    else               snprintf(hint, sizeof(hint), u8"%d 行 · %dpx", lines, (int)px);
    wctl::drawTextScaled(dev, g_uiCtx.font, hint,
                         Rect(Vec2(area.pos.x, titleY + 4.0f * s),
                              Vec2(std::max(0.0f, area.size.x - 10.0f * s), 20.0f * s)),
                         Color(fg.r, fg.g, fg.b, (dirty ? kDirtyA : 0.40f) * alpha), kHintPx, 2);

    // 标题下切线 → 正文区（系统区域滚动，内容高 = 行数 × 行高；宽 = 最长行宽）
    const float bodyTop = area.pos.y + kHeadH * s;
    drawRect(dev, Rect(Vec2(area.pos.x, bodyTop - 1.0f * s), Vec2(area.size.x, 1.0f * s)),
             Color(fg.r, fg.g, fg.b, kLineA * alpha));

    const Rect view(area.pos.x, bodyTop, area.size.x, std::max(0.0f, area.size.y - kHeadH * s));
    const float lineH = px * wctl::kTextAreaLineH * s;
    if (view.size.y < lineH) return;

    // 横向内容宽 = 最长行宽 + 左右内边距 + 行号槽（超宽才生成底部细轨；不折行，保持单行）
    if (!d.binary) refreshMaxLineW(d, item.docPath);
    else { d.maxLineW = 0.0f; d.maxWValid = true; }
    const float gutterW = d.binary ? 0.0f : gutterWidth(lines);
    const float contentW = d.maxLineW + 2.0f * kPadX * s + gutterW;

    // reserveTrack：文本页必然要竖滚（一屏装不下就是常态），首帧就把轨道位让出来，
    // 否则第一帧内容画到条下、被裁掉一截，看着像「滚动条遮挡文字」。
    // barThick：正文页单独用更细的轨（2.6 逻辑像素；0 = 跟随设置页模板）。
    const RegionHandle h = g_regions.begin(dev, win, {
        view.pos.x - win.x, view.pos.y - win.y, view.size.x, view.size.y,
        0, regionId(slot), 0, contentW, true, kDocBarThick });
    if (!h.valid) return;

    const bool focused = g_winMgr.textInput().focused(d.edit);
    const bool caret = focused && g_winMgr.textInput().caretOn();
    // 正文起点随横向滚动左移（行号槽固定不跟着滚）；裁剪与可见范围都由系统区域负责
    const Rect body(Vec2(h.clipX + kPadX * s + gutterW - h.scrollX, h.clipY),
                    Vec2(std::max(0.0f, h.contentW - 2.0f * kPadX * s - gutterW), h.contentH));

    // 语法高亮：按扩展名选语言，文本变了（哈希不同）才重算；超大文件不做
    const Lang lang = langOf(item.docPath);
    const std::vector<wctl::TextSpan>* spansPtr = nullptr;
    if (lang != L_NONE && !d.binary && (int)d.edit.buf.size() <= kMaxHlBytes) {
        const unsigned hsh = fnv1a(d.edit.buf);
        if (!d.hlValid || hsh != d.hlHash) {
            tokenize(d.edit.buf, lang, highColors(), d.spans);
            d.hlHash = hsh;
            d.hlValid = true;
        }
        if (!d.spans.empty()) spansPtr = &d.spans;
    }

    // 选区（状态在 EditText::selAnchor：失焦也保留底色，Ctrl+A 全选也走它）
    int selA = -1, selB = -1;
    {
        int a = 0, b = 0;
        g_winMgr.textInput().selRange(d.edit, a, b);
        if (b > a) { selA = a; selB = b; }
    }

    // 正文：横向滚动会把长行推到行号槽下面，这里把裁剪范围收到「行号槽右侧」，
    // 免得字盖住行号（绘制完恢复，不影响同一窗口其它绘制）。
    const int scX = (int)std::floor(h.clipX);
    const int scY = (int)std::floor(h.clipY);
    const int scW = (int)std::ceil(std::max(0.0f, h.clipX + h.clipW - (h.clipX + gutterW)));
    const int scH = (int)std::ceil(h.clipH);
    const bool clipScroll = (gutterW > 0.0f && scW > 0 && scH > 0);
    if (clipScroll) dev->setScissorRect(scX + (int)std::floor(gutterW), scY, scW, scH);

    wctl::drawTextArea(dev, body, d.edit.buf, h.scrollY, px, alpha,
                       Color(fg.r, fg.g, fg.b, kTextA * alpha), focused, caret, d.edit.caret,
                       selA, selB, spansPtr);

    if (clipScroll) dev->resetScissorRect();

    // 行号槽：固定左下角，随竖滚一起走；光标所在行亮一档
    if (!d.binary && gutterW > 0.0f) {
        int caretLine = 0, caretCol = 0;
        wctl::textAreaCaretLine(d.edit.buf, d.edit.caret, caretLine, caretCol);
        drawRect(dev, Rect(Vec2(h.clipX + gutterW - kGutterGap * s * 0.45f, h.clipY),
                           Vec2(1.0f * s, h.clipH)),
                 Color(fg.r, fg.g, fg.b, kLineA * alpha));
        const int first = std::max(0, (int)std::floor(h.scrollY / (lineH > 0.0f ? lineH : 1.0f)));
        const float numW = std::max(1.0f, gutterW - kGutterGap * s);
        for (int i = first; i < lines; i++) {
            const float y = h.clipY + (float)i * lineH - h.scrollY;
            if (y + lineH < h.clipY) continue;
            if (y > h.clipY + h.clipH) break;
            char num[16];
            snprintf(num, sizeof(num), "%d", i + 1);
            const float a = (i == caretLine && focused) ? kGutterCurA : kGutterA;
            wctl::drawTextScaled(dev, g_uiCtx.font, num,
                                 Rect(Vec2(h.clipX + kGutterPad * s, y), Vec2(numW, lineH)),
                                 Color(fg.r, fg.g, fg.b, a * alpha), px, 2);
        }
    }

    g_regions.end(dev, h, (float)lines * lineH);
}

bool clickFileDocPanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot) {
    using namespace filedoc;
    if (item.docPath.empty()) return false;
    Doc& d = docFor(item.docPath);

    const float s = g_uiCtx.scale;
    const float bodyTop = area.pos.y + kHeadH * s;

    // ---- 图片标签：标题行的缩放工具条（在正文区判定之前，按钮就画在标题带上）----
    if (d.image) {
        if (area.contains(m)) {
            auto clampZ = [](float z) { return z < 0.05f ? 0.05f : (z > 16.0f ? 16.0f : z); };
            const float cur = (d.zoom > 0.0f) ? d.zoom : 1.0f;
            if (d.btnAA.contains(m))  { d.smooth = !d.smooth; return true; }
            if (d.btnOut.contains(m)) { d.zoom = clampZ(cur * 0.80f); return true; }
            if (d.btnIn.contains(m))  { d.zoom = clampZ(cur * 1.25f); return true; }
            if (d.btn11.contains(m))  { d.zoom = 1.0f;  return true; }
            if (d.btnFit.contains(m)) { d.zoom = 0.0f;  return true; }
        }
        if (!area.contains(m) || m.y < bodyTop) return false;   // 标题带其它位置不抢事件
        // 正文按下 = 开始平移拖动（放大后直接用光标拖着看完整图）
        fileDocImageBeginDrag(m, slot);
        return true;
    }

    if (!area.contains(m) || m.y < bodyTop) return false;
    if (d.binary) return true;   // 只读：吃掉点击，不申请焦点

    g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, d.edit);

    // 鼠标 y → 行，x → 该行字节列（与绘制共用 textAreaLineStart / byteFromCaretX）
    // 横向已滚动时要加回 scrollX，否则点在右边看到的字会定位到左边
    const float scroll = g_regions.getScroll(win.id, regionId(slot));
    const float scrollX = g_regions.getScrollX(win.id, regionId(slot));
    const float lineH = docPx() * wctl::kTextAreaLineH * s;
    int line = (int)((m.y - bodyTop + scroll) / (lineH > 0.0f ? lineH : 1.0f));
    const int total = wctl::textAreaLineCount(d.edit.buf);
    if (line < 0) line = 0;
    if (line >= total) line = total - 1;

    const std::string text = wctl::textAreaLineText(d.edit.buf, line);
    // 行号槽不算正文：点在行号上 = 落到行首（x 换算要把槽宽与横向滚动都吃进去）
    const float gutterW = gutterWidth(total);
    const float textX = area.pos.x + kPadX * s + gutterW;
    int col = 0;
    if (m.x + scrollX >= textX)
        col = wctl::byteFromCaretX(g_uiCtx.font, text.c_str(),
                                   m.x + scrollX - textX, docPx());
    if (col < 0) col = 0;
    if (col > (int)text.size()) col = (int)text.size();
    d.edit.selAnchor = -1;                        // 单击落点 = 取消旧选区
    d.edit.caret = wctl::textAreaLineStart(d.edit.buf, line) + col;
    store().selDrag = true;                             // 之后拖动 = 从落点扩选
    store().selSlot = slot;
    store().selPath = item.docPath;
    return true;
}

// 拖选转发（由 mod_page 的 dragModPage 在标签拖拽之后调用）：
// 只动 caret，锚点保持按下位置 → 选区随拖动伸缩
bool fileDocDragSelect(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot) {
    using namespace filedoc;
    // 只按「路径」认同一次按下（不认 slot/下标：列号与 item 下标在两层里口径不同，
    // 用下标做键必然踩坑——按下时那枚标签被挤位/换列也会跟着失效）
    if (!store().selDrag || store().selPath != item.docPath) return false;
    if (item.docPath.empty()) return false;
    Doc& d = docFor(item.docPath);
    if (d.binary) return false;
    if (!g_winMgr.textInput().focused(d.edit)) return false;

    const float s = g_uiCtx.scale;
    const float bodyTop = area.pos.y + kHeadH * s;
    const float scroll = g_regions.getScroll(win.id, regionId(slot));
    const float scrollX = g_regions.getScrollX(win.id, regionId(slot));
    const float lineH = docPx() * wctl::kTextAreaLineH * s;
    int line = (int)((m.y - bodyTop + scroll) / (lineH > 0.0f ? lineH : 1.0f));
    const int total = wctl::textAreaLineCount(d.edit.buf);
    if (line < 0) line = 0;                       // 拖出上下边界：夹到首/末行
    if (line >= total) line = total - 1;
    const std::string text = wctl::textAreaLineText(d.edit.buf, line);
    const float gutterW = gutterWidth(total);      // 与绘制/落点同一把尺
    const float textX = area.pos.x + kPadX * s + gutterW;
    int col = 0;
    if (m.x + scrollX >= textX)
        col = wctl::byteFromCaretX(g_uiCtx.font, text.c_str(),
                                   m.x + scrollX - textX, docPx());
    if (col < 0) col = 0;
    if (col > (int)text.size()) col = (int)text.size();
    g_winMgr.textInput().selectTo(d.edit, wctl::textAreaLineStart(d.edit.buf, line) + col);
    return true;
}

void fileDocEndSelect() {
    filedoc::store().selDrag = false;
    filedoc::store().selSlot = -1;
    filedoc::store().selPath.clear();
}

// 正文整体字号：Ctrl + 加号 / 减号（dir>0 放大、<0 缩小；夹在 12~28px）
float fileDocZoom(int dir) {
    using namespace filedoc;
    store().docPx += (dir > 0) ? 1.0f : -1.0f;
    if (store().docPx < kDocPxMin) store().docPx = kDocPxMin;
    if (store().docPx > kDocPxMax) store().docPx = kDocPxMax;
    // 长行宽缓存按字号失效由 refreshMaxLineW 自己比对（maxWPx 不同即重算）
    return store().docPx;
}

float fileDocFontPx() { return filedoc::docPx(); }

// 恢复字号（状态存档用）：夹在同一条 12~28 区间，保证和 Ctrl +/- 同口径
void fileDocSetFontPx(float px) {
    using namespace filedoc;
    if (px < kDocPxMin) px = kDocPxMin;
    if (px > kDocPxMax) px = kDocPxMax;
    store().docPx = px;
}

// 当前文本焦点是不是落在某个文件正文上（宿主热键只在这种情况下生效）
bool fileDocOwnsFocus() {
    EditText* ft = g_winMgr.textInput().focusedText();
    if (!ft) return false;
    for (auto& kv : filedoc::store().docs) if (&kv.second.edit == ft) return true;
    return false;
}

// 图片标签滚轮缩放：以「当前显示倍率」（含自动适应）为基准，返回 true = 已处理
bool fileDocImageWheelZoom(const std::string& path, float delta) {
    auto it = filedoc::store().docs.find(path);
    if (it == filedoc::store().docs.end() || !it->second.image) return false;
    filedoc::Doc& d = it->second;
    const float cur = (d.zoom > 0.0f) ? d.zoom : (d.autoZoom > 0.0f ? d.autoZoom : 1.0f);
    float z = cur * ((delta > 0.0f) ? 1.25f : 0.80f);
    if (z < 0.05f) z = 0.05f;
    if (z > 16.0f) z = 16.0f;
    d.zoom = z;
    return true;
}

// 图片标签：正文按下进入拖动平移（光标直接拖着图走，放大后能拖看完整）
void fileDocImageBeginDrag(const Vec2& m, int slot) {
    filedoc::store().imgDrag = true;
    filedoc::store().imgDragSlot = slot;
    filedoc::store().imgDragLast = m;
}

// 拖动中：内容位移 = 光标位移，滚动偏移反向（交给系统 clamp）
bool fileDocImageDrag(WindowInstance& win, const Vec2& m) {
    using namespace filedoc;
    if (!store().imgDrag) return false;
    const float dx = m.x - store().imgDragLast.x;
    const float dy = m.y - store().imgDragLast.y;
    store().imgDragLast = m;
    if (dx != 0.0f || dy != 0.0f)
        g_regions.scrollBy(win.id, regionId(store().imgDragSlot), -dx, -dy);
    return true;
}

void fileDocEndImageDrag() {
    filedoc::store().imgDrag = false;
    filedoc::store().imgDragSlot = -1;
}

void hoverFileDocPanel(WindowInstance& win, const Rect& area, const Vec2& m,
                       modpage::ModItem& item, int slot) {
    (void)win; (void)area; (void)m; (void)item; (void)slot;   // 正文无悬停态
}

bool fileDocDirty(const std::string& path) {
    auto it = filedoc::store().docs.find(path);
    if (it == filedoc::store().docs.end()) return false;
    return filedoc::isDirty(it->second);
}

bool fileDocSave(const std::string& path) {
    auto it = filedoc::store().docs.find(path);
    if (it == filedoc::store().docs.end()) return false;
    filedoc::Doc& d = it->second;
    if (d.binary || d.image) return false;   // 图片标签不落盘（缓冲不是文件内容）
    if (!plat::createFileSystem()->writeFile(assetPath(path.c_str()), d.edit.buf)) return false;
    d.saved = d.edit.buf;      // 落盘成功才认「已保存」
    return true;
}

void fileDocDiscard(const std::string& path) {
    auto it = filedoc::store().docs.find(path);
    if (it == filedoc::store().docs.end()) return;
    if (g_winMgr.textInput().focused(it->second.edit))
        g_winMgr.textInput().releaseFocus(it->second.edit);   // 先摘焦点，再让 EditText 析构
    filedoc::store().docs.erase(it);
}

}   // namespace ui