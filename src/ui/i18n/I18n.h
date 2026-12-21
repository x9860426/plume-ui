// AI生成
#pragma once
// ============================================================
// 多语言文案表（P3.5 · 系统层，进程唯一 service）
//
// 用法：i18n::tr("ime_test.title") 取当前语言文案；键不存在原样返回 key（便于发现漏配）。
// 回退链：当前语言串（en_US）→ 缺省 zh_CN → key 原样（目标语言空串 = 未翻译走回退）。
// 运行中切语言：i18n::setLang("en_US"/"zh_CN") 立即生效，所有 tr 调用点下帧换文案，不重启。
// 入口：IME 测试页右上「语言」按钮（SpaceImeTest）；CLI 自测 --i18ntest S；单测 ui_core_test。
// ============================================================
namespace ui {
namespace i18n {

void setLang(const char* lang);     // "zh_CN"（默认）/ "en_US"；其他值按前缀 en→en_US，否则 zh_CN
const char* lang();
const char* tr(const char* key);    // 当前语言 → 缺省 zh_CN → key 原样
void logState(const char* tag);     // 打印当前语言 + 抽样译文（日志实证）

} // namespace i18n
} // namespace ui