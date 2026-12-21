// AI生成
// ============================================================
// 引擎违规自检系统实现（系统层；状态全部收在显式 service violation::svc()）
// ============================================================
#include "ViolationSystem.h"
#include "../Units.h"
#include "../Element.h"
#include "../Theme.h"
#include "../win/UiContext.h"
#include "../win/UiEngineContext.h"
#include "../win/WinControls.h"
#include "../../core/Log.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace ui {
namespace violation {
namespace {

struct Service {
    std::mutex mu;
    std::vector<Record> recs;       // 去重记录（上限 kRecentMax，超出丢最旧）
    int total = 0;                  // 累计次数
    bool toast = true;
    bool toastInit = false;
    bool log = true;
    std::string lastCode;
    std::string lastMsg;
    std::string lastWhere;
    int lastHits = 0;
};

// 显式 service 单例：进程唯一（独立系统目录，不在 check_rules biz 扫描范围；见《扩展指南》§1.4）
Service& svc() {
    static Service s;
    return s;
}

const char* baseName(const char* path) {
    if (!path) return "?";
    const char* p = path;
    for (const char* q = path; *q; ++q) {
        if (*q == '/' || *q == '\\') p = q + 1;
    }
    return p;
}

} // namespace

void report(const char* code, const char* file, int line, const char* fmt, ...) {
    if (!code || !code[0]) code = "UNKNOWN";
    char buf[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt ? fmt : "", ap);
    va_end(ap);
    char where[160];
    snprintf(where, sizeof(where), "%s:%d", baseName(file), line);

    Service& s = svc();
    bool firstTime = false;
    int hitsNow = 0;
    int totalNow = 0;
    bool logOn = true;
    {
        std::lock_guard<std::mutex> lk(s.mu);
        if (!s.toastInit) {
            s.toastInit = true;
            const char* env = std::getenv("PLUME_NO_VIOLATION_TOAST");
            if (env && env[0] && std::strcmp(env, "0") != 0) s.toast = false;
        }
        s.total++;
        totalNow = s.total;
        logOn = s.log;
        bool found = false;
        for (Record& r : s.recs) {
            if (r.code == code && r.where == where && r.msg == buf) {
                r.hits++;
                hitsNow = r.hits;
                found = true;
                break;
            }
        }
        if (!found) {
            Record r;
            r.code = code;
            r.where = where;
            r.msg = buf;
            r.hits = 1;
            if ((int)s.recs.size() >= kRecentMax) s.recs.erase(s.recs.begin());
            s.recs.push_back(r);
            firstTime = true;
            hitsNow = 1;
        }
        s.lastCode = code;
        s.lastMsg = buf;
        s.lastWhere = where;
        s.lastHits = hitsNow;
    }
    // 日志：首次出现打一条 [VIOLATION]；重复只累计不刷屏
    if (logOn && firstTime) {
        UI_LOG_WARN("[VIOLATION][%s] %s %s (累计第%d次)", code, where, buf, totalNow);
    }
}

int totalCount() {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.total;
}

int uniqueCount() {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    return (int)s.recs.size();
}

const std::vector<Record>& records() { return svc().recs; }

void clear() {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    s.recs.clear();
    s.total = 0;
    s.lastCode.clear();
    s.lastMsg.clear();
    s.lastWhere.clear();
    s.lastHits = 0;
}

void setToastEnabled(bool on) {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    s.toastInit = true;
    s.toast = on;
}

bool toastEnabled() {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    if (!s.toastInit) {
        s.toastInit = true;
        const char* env = std::getenv("PLUME_NO_VIOLATION_TOAST");
        if (env && env[0] && std::strcmp(env, "0") != 0) s.toast = false;
    }
    return s.toast;
}

void setLogEnabled(bool on) {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    s.log = on;
}

bool logEnabled() {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.log;
}

// 屏幕顶部红色违规条（HUD 最高层）：显示最新一条 + 累计次数，不遮挡操作区（顶部居中/靠右）。
bool renderOverlay(RenderDevice* dev, float scale) {
    if (!dev) return false;
    Service& s = svc();
    std::string code, msg, where;
    int total = 0, uniq = 0, hits = 0;
    bool show = false;
    {
        std::lock_guard<std::mutex> lk(s.mu);
        if (!s.toastInit) {
            s.toastInit = true;
            const char* env = std::getenv("PLUME_NO_VIOLATION_TOAST");
            if (env && env[0] && std::strcmp(env, "0") != 0) s.toast = false;
        }
        show = s.toast && s.total > 0 && !s.lastCode.empty();
        code = s.lastCode;
        msg = s.lastMsg;
        where = s.lastWhere;
        total = s.total;
        uniq = (int)s.recs.size();
        hits = s.lastHits;
    }
    if (!show) return false;
    if (!g_uiCtx.font) return true;
    if (scale <= 0.0001f) scale = 1.0f;

    const float winW = (float)g_uiCtx.winW;
    const float lineH = 14.0f * 1.45f * scale;
    const float padX = 10.0f * scale;
    const float padY = 6.0f * scale;
    const float maxW = std::max(120.0f, winW - 32.0f * scale);
    char line1[512];
    snprintf(line1, sizeof(line1), u8"引擎违规 x%d  [%s] %s%s (x%d)",
             total, code.c_str(), msg.c_str(), "", hits);
    char line2[256];
    snprintf(line2, sizeof(line2), u8"%s → 正确写法见《扩展指南》/ 详情看 F2 调试窗「违规」页与日志 [VIOLATION]",
             where.c_str());
    Font* f = g_uiCtx.font;
    const float w1 = wctl::measureTextScaled(f, line1, 11.0f);
    const float w2 = wctl::measureTextScaled(f, line2, 9.5f);
    float bw = std::max(w1, w2) + padX * 2.0f;
    if (bw > maxW) bw = maxW;
    const float lh1 = 11.0f * 1.45f * scale;
    const float lh2 = 9.5f * 1.45f * scale;
    const float bh = lh1 + lh2 + padY * 2.0f + 2.0f * scale;
    // 顶部居中靠上（顶栏下方 6*scale；不挡顶栏按钮）
    const float titleH = 34.0f * scale;
    float bx = (winW - bw) * 0.5f;
    if (bx < 8.0f * scale) bx = 8.0f * scale;
    const float by = titleH + 6.0f * scale;
    const Rect tr(Vec2(bx, by), Vec2(bw, bh));
    const float rad = 5.0f * scale;
    drawRoundedRect(dev, tr, Color(196.0f / 255.0f, 40.0f / 255.0f, 40.0f / 255.0f, 240.0f / 255.0f), rad);
    drawRoundedBorder(dev, tr, Color(255.0f / 255.0f, 150.0f / 255.0f, 150.0f / 255.0f, 220.0f / 255.0f), 1.5f * scale, rad);
    wctl::drawTextScaled(dev, f, line1,
                         Rect(Vec2(bx + padX, by + padY), Vec2(std::max(1.0f, bw - padX * 2.0f), lh1)),
                         Color(1.0f, 1.0f, 1.0f, 1.0f), 11.0f, 0);
    wctl::drawTextScaled(dev, f, line2,
                         Rect(Vec2(bx + padX, by + padY + lh1 + 2.0f * scale),
                              Vec2(std::max(1.0f, bw - padX * 2.0f), lh2)),
                         Color(1.0f, 0.88f, 0.88f, 0.95f), 9.5f, 0);
    return true;
}

void logState(const char* tag) {
    Service& s = svc();
    std::lock_guard<std::mutex> lk(s.mu);
    UI_LOG_INFO("[violation] state %s: total=%d unique=%d toast=%d log=%d last=[%s] %s (%s x%d)",
                tag ? tag : "", s.total, (int)s.recs.size(), s.toast ? 1 : 0, s.log ? 1 : 0,
                s.lastCode.c_str(), s.lastMsg.c_str(), s.lastWhere.c_str(), s.lastHits);
    for (const Record& r : s.recs) {
        UI_LOG_INFO("[violation]   - [%s] %s %s (x%d)", r.code.c_str(), r.where.c_str(), r.msg.c_str(), r.hits);
    }
}

} // namespace violation
} // namespace ui