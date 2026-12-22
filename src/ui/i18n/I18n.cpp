// AI生成
// ============================================================
// 多语言文案表实现（P3.5）
// 表为编译期常量（只读，无运行期可变全局散变量）；当前语言存显式 service i18n::svc() 单例。
// ============================================================
#include "I18n.h"
#include "../diag/ViolationSystem.h"
#include "../../core/Log.h"
#include <cstring>
#include <string>

namespace ui {
namespace i18n {
namespace {

struct Entry {
    const char* key;
    const char* zh;
    const char* en;     // 空串 = 未翻译（回退 zh）
};

// 文案表（新增文案在此追加一行；键用「页.控件」命名）
const Entry kEntries[] = {
    // IME 测试页
    { "ime_test.title",    u8"IME 中文输入测试页（P3.2）",              "IME Chinese Input Test (P3.2)" },
    { "ime_test.back",     u8"← 返回主页",                             "← Back" },
    { "ime_test.lang_btn", u8"语言：中文",                              "Language: EN" },
    { "ime_test.input0",   u8"① 通用输入（TEXT_ANY，64 字节）",          "① General input (TEXT_ANY, 64 bytes)" },
    { "ime_test.input1",   u8"② 数字输入（TEXT_INT，仅数字）",           "② Numeric input (TEXT_INT, digits only)" },
    { "ime_test.input2",   u8"③ 长文本（TEXT_ANY，128 字节）",           "③ Long text (TEXT_ANY, 128 bytes)" },
    // 仅中文存在的键：验证「目标语言缺项 → 回退 zh_CN」
    { "test.only_zh",      u8"仅中文存在（缺省回退验证）",              "" },
};

struct Service {
    std::string lang = "zh_CN";
};

Service& svc() {
    static Service s;
    return s;
}

bool isEn(const std::string& l) {
    return l.size() >= 2 && l[0] == 'e' && l[1] == 'n';
}

} // namespace

void setLang(const char* lang) {
    Service& s = svc();
    const std::string next = (lang && std::strncmp(lang, "en", 2) == 0) ? "en_US" : "zh_CN";
    if (next == s.lang) return;
    s.lang = next;
    UI_LOG_INFO("[i18n] setLang -> %s (sample ime_test.title=\"%s\")", s.lang.c_str(), tr("ime_test.title"));
}

const char* lang() { return svc().lang.c_str(); }

const char* tr(const char* key) {
    if (!key) return "";
    const bool en = isEn(svc().lang);
    for (const Entry& e : kEntries) {
        if (std::strcmp(e.key, key) != 0) continue;
        if (en && e.en && e.en[0]) return e.en;
        return e.zh ? e.zh : key;      // 目标语言缺项 → 回退 zh_CN
    }
    // 运行期违规自检：表里没有的 key → 原样返回 key 并报错（去重：同一 key 只记一条，不刷屏）
    UI_VIOLATION("I18N_MISSING_KEY", u8"tr(\"%s\") 缺 key：在 I18n.cpp kEntries 补一行（zh/en），或修正拼写", key);
    return key;                        // 表里没有 → 原样返回 key
}

void logState(const char* tag) {
    UI_LOG_INFO("[i18n] state %s: lang=%s title=\"%s\" sample=\"%s\" only_zh=\"%s\" missing_key=\"%s\"",
                tag ? tag : "", lang(), tr("ime_test.title"), tr("ime_test.input0"),
                tr("test.only_zh"), tr("no.such.key"));
}

} // namespace i18n
} // namespace ui