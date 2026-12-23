#include "WinHandlers.h"
#include "DebugPageShared.h"   // 共用页面本体声明（SpaceDebug.cpp 同用）
#include "UiContext.h"
#include "../diag/ViolationSystem.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "LayerStack.h"
#include "WindowButtons.h"
#include "WinControls.h"
#include "app/AppWindow.h"
#include "ImageSystem.h"
#include "config/FpsQualityApi.hpp"
#include "../Element.h"
#include "../Theme.h"
#include "core/Assets.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui {

// ============================================================
// 调试窗口（对照参考 L1718-1925；标题栏由系统画：32高@245 标题13px"调试 #N"）
// 内容：5 标签（性能/状态/输入/日志/违规）+ 圆角内容底板 + 键值行 + 滚动条
// ============================================================
namespace dbg {

static const char* TABS[] = {"性能", "状态", "输入", "日志", "违规"};
static constexpr int TAB_COUNT = 5;

// 全局调试日志缓冲（所有调试窗口共享展示，环形上限 256 条）
static std::vector<std::string>& logs() {
    static std::vector<std::string> buf;
    return buf;
}

// 内容区高（参考 L1805-1808：行数×22 + 12）
static float pageContentH(int page) {
    float s = g_uiCtx.scale;
    if (page == 0) return (9.0f + 7 * 22.0f + 6.0f + 60.0f + 6.0f + 18.0f + 6.0f) * s;   // P3.8：原 4 行键值 + 3 行（帧预算/超支项/层叠）
    if (page == 1) return 3 * 22.0f * s + 12.0f * s;
    if (page == 2) return 5 * 22.0f * s + 12.0f * s;
    if (page == 4) {   // 违规页：标题行 + 去重条目（最新在上）；空也有 1 行"暂无违规"
        const int n = 1 + (violation::uniqueCount() > 0 ? violation::uniqueCount() : 1);
        return (float)n * 22.0f * s + 12.0f * s;
    }
    return 24.0f * s;
}


struct Layout {
    Rect tabs[TAB_COUNT];       // 标签（屏幕绝对坐标）
    float contentY;             // 内容底板顶 Y（绝对）
    float contentH;             // 内容底板高
    Rect contentPanel;          // 内容底板
    Rect aaBtn;                 // 本窗 AA 开关按钮（底部右侧）
    Rect tileBtn;               // 一键平铺按钮（底部）
    Rect cascadeBtn;            // 一键层叠按钮（底部）
    Rect extendBtn;             // win 专属扩展应用窗口按钮（底部最左；非 win 平台空矩形）
};
static Layout layout(const WindowInstance& win) {
    Layout L;
    float s = g_uiCtx.scale;
    float tabY = win.y + wbtn::titleBarHeight(win);
    float tabH = 28.0f * s;
    float tabW = (win.w - 16.0f * s) / (float)TAB_COUNT;
    for (int i = 0; i < TAB_COUNT; i++)
        L.tabs[i] = Rect(Vec2(win.x + 8.0f * s + i * tabW, tabY), Vec2(tabW, tabH));
    L.contentY = tabY + tabH + 4.0f * s;
    float btnRowH = 26.0f * s;  // 底部按钮行（本窗 AA 开关）
    float bottom = win.y + win.h - 4.0f * s - btnRowH;
    L.contentH = bottom - L.contentY;
    if (L.contentH < 10.0f * s) L.contentH = 10.0f * s;
    L.contentPanel = Rect(Vec2(win.x + 12.0f * s, L.contentY),
                          Vec2(win.w - 24.0f * s, L.contentH));
    L.aaBtn = Rect(Vec2(win.x + win.w - 12.0f * s - 84.0f * s, bottom + 3.0f * s),
                   Vec2(84.0f * s, 20.0f * s));
    L.cascadeBtn = Rect(Vec2(L.aaBtn.pos.x - 6.0f * s - 52.0f * s, bottom + 3.0f * s),
                        Vec2(52.0f * s, 20.0f * s));
    L.tileBtn = Rect(Vec2(L.cascadeBtn.pos.x - 6.0f * s - 52.0f * s, bottom + 3.0f * s),
                     Vec2(52.0f * s, 20.0f * s));
#ifdef _WIN32
    // win 平台专属：扩展应用窗口按钮（打开新 AppWindow，多屏办公语义；
    // 窗宽不足时按钮越出窗体被系统裁剪——用户拉大窗口即可见全貌）
    L.extendBtn = Rect(Vec2(L.tileBtn.pos.x - 6.0f * s - 76.0f * s, bottom + 3.0f * s),
                       Vec2(76.0f * s, 20.0f * s));
#endif
    return L;
}
struct State {
    int hoverTab = -1;
    bool aaOff = false;    // 本窗禁用 AA（实例级，同步 win.aaDisabled；只影响本调试窗）
    bool hoverAA = false;  // AA 按钮 hover 态
    bool hoverTile = false;    // 平铺按钮 hover 态
    bool hoverCascade = false; // 层叠按钮 hover 态
    bool hoverExtend = false;  // win 扩展应用窗口按钮 hover 态
};

// 键值行绘制（对照参考 L1835-1837：label 11px text@180 左 + val 12px accent 左偏移）
static void drawRow(RenderDevice* dev, float x, float y, float labelW,
                    const char* label, const char* val, float alpha) {
    ThemeColors& c = currentColors();
    wctl::drawTextScaled(dev, g_uiCtx.font, label,
                         Rect(Vec2(x, y), Vec2(labelW, 18.0f * g_uiCtx.scale)),
                         Color(c.text.r, c.text.g, c.text.b,
                               180.0f / 255.0f * alpha), 11.0f, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font, val,
                         Rect(Vec2(x + labelW + 10.0f * g_uiCtx.scale, y),
                              Vec2(120.0f * g_uiCtx.scale, 18.0f * g_uiCtx.scale)),
                         Color(c.accent.r, c.accent.g, c.accent.b, alpha), 12.0f, 0);
}

// 统计同类窗口实例数（按配置指针判定同类，不按 handler 名字特判）
static int sameTypeWindowCount(const WindowInstance& self) {
    int n = 0;
    for (WindowInstance* w : g_layerStack.allWindows())
        if (w->config() == self.config()) n++;
    return n;
}


// ============================================================
// 页面本体（唯一实现）：「调试」悬浮窗（RegionSystem 区域）与 Screen 的“调试” Space
// （SpaceDebug.cpp）共用这一份绘制；只画内容，不碰裁剪 / 滚动。
// ============================================================
void drawPageBody(RenderDevice* dev, int page, float clipX, float clipY, float contentW, float scrollY,
                  float alpha, int winCount) {
    const ThemeColors& c = currentColors();
    const float sc = g_uiCtx.scale;
    const float lineH = 22.0f * sc;
    const float rowX = clipX + 8.0f * sc;
    float y = clipY + 6.0f * sc - scrollY;
    char buf[64];

    if (page == 0) {
        // 性能页：4 行键值 + 帧耗时曲线 + 统计行（参考 L1831-1852 扩展）
        snprintf(buf, sizeof(buf), "%d", g_uiCtx.fps);
        drawRow(dev, rowX, y, 60.0f * sc, "FPS", buf, alpha); y += lineH;
        // 帧时间直接显示实测值（ctx.frameMs = 本帧耗时）：与下方曲线同源，
        // 旧实现用 1000/fps 反推——fps 每秒才更新，卡顿秒内反推值与实测
        // 曲线自相矛盾（用户看到"帧数与描述不匹配"的口径根源之一）
        snprintf(buf, sizeof(buf), "%.1fms", g_uiCtx.frameMs);
        drawRow(dev, rowX, y, 60.0f * sc, "帧时间", buf, alpha); y += lineH;
        snprintf(buf, sizeof(buf), "%d×%d", g_uiCtx.winW, g_uiCtx.winH);
        drawRow(dev, rowX, y, 70.0f * sc, "窗口尺寸", buf, alpha); y += lineH;
        snprintf(buf, sizeof(buf), "%.2f", g_uiCtx.scale);
        drawRow(dev, rowX, y, 70.0f * sc, "缩放系数", buf, alpha); y += lineH;
        // ---- P3.8 性能门限：帧预算（按目标帧率派生）/ 超支项 / 层叠粗估（overdraw）----
        if (g_uiCtx.frameBudgetMs > 0.0f) snprintf(buf, sizeof(buf), "%.1fms", g_uiCtx.frameBudgetMs);
        else snprintf(buf, sizeof(buf), "%s", "无上限");
        drawRow(dev, rowX, y, 70.0f * sc, "帧预算", buf, alpha); y += lineH;
        {
            static const char* const kName[6] = { "无", "内容层", "悬浮窗层", "HUD", "字体烘焙", "present" };
            const int it = g_uiCtx.frameOverrunItem;
            drawRow(dev, rowX, y, 70.0f * sc, "超支项",
                    (it >= 1 && it <= 5) ? kName[it] : kName[0], alpha); y += lineH;
        }
        snprintf(buf, sizeof(buf), "%d 层", g_uiCtx.overdrawLayers);
        drawRow(dev, rowX, y, 70.0f * sc, "层叠(overdraw)", buf, alpha);
        y += lineH + 6.0f * sc;

        // ---- 帧耗时曲线（环形历史 64 样本；按 head 逆序展开，最旧在左最新在右） ----
        float gx = rowX;
        float gw = contentW - 16.0f * sc;
        float gh = 60.0f * sc;
        float gy = y;
        drawRoundedRect(dev, Rect(Vec2(gx, gy), Vec2(gw, gh)),
                        Color(c.tabBg.r, c.tabBg.g, c.tabBg.b,
                              60.0f / 255.0f * alpha), 4.0f * sc);
        int n = g_uiCtx.frameMsCount;
        if (n > 0) {
            float vals[64];
            float vmax = 0.0f, vmin = 1e9f, vsum = 0.0f;
            for (int i = 0; i < n; i++) {
                float v = g_uiCtx.frameMsHist[(g_uiCtx.frameMsHead - n + i + 64) % 64];
                vals[i] = v;
                if (v > vmax) vmax = v;
                if (v < vmin) vmin = v;
                vsum += v;
            }
            // Y 轴自适应：峰值×1.2，下限 20ms 保 60fps 参考线可见
            float yMax = vmax * 1.2f;
            if (yMax < 20.0f) yMax = 20.0f;
            float pad = 3.0f * sc;
            float gInX = gx + pad, gInW = gw - pad * 2.0f;
            float gInB = gy + gh - pad, gInH = gh - pad * 2.0f;
            // 参考线：60fps / 30fps（超出量程跳过）
            Color refC(c.text.r, c.text.g, c.text.b, 120.0f / 255.0f * alpha);
            const char* refNames[2] = {"60fps", "30fps"};
            float refMs[2] = {16.7f, 33.3f};
            for (int k = 0; k < 2; k++) {
                if (refMs[k] > yMax) continue;
                float ry = gInB - refMs[k] / yMax * gInH;
                drawLine(dev, gInX, ry, gInX + gInW, ry, 1.0f * sc, refC);
                wctl::drawTextScaled(dev, g_uiCtx.font, refNames[k],
                                     Rect(Vec2(gInX + 4.0f * sc, ry - 13.0f * sc),
                                          Vec2(40.0f * sc, 11.0f * sc)), refC, 8.0f, 0);
            }
            // 折线：相邻样本连线（accent 实线；单样本画圆点）
            Color lineC(c.accent.r, c.accent.g, c.accent.b, alpha);
            auto pxOf = [&](int i) {
                return n > 1 ? gInX + (float)i / (float)(n - 1) * gInW
                             : gInX + gInW * 0.5f;
            };
            auto pyOf = [&](float v) { return gInB - (v / yMax) * gInH; };
            if (n == 1) {
                fillCircle(dev, pxOf(0), pyOf(vals[0]), 1.5f * sc, lineC);
            } else {
                for (int i = 0; i + 1 < n; i++)
                    drawLine(dev, pxOf(i), pyOf(vals[i]),
                             pxOf(i + 1), pyOf(vals[i + 1]), 1.5f * sc, lineC);
            }
            // 统计行：均值 / 最大 / 抖动（最大-最小）
            y += gh + 6.0f * sc;
            char sbuf[96];
            snprintf(sbuf, sizeof(sbuf), "均值 %.1fms   最大 %.1fms   抖动 %.1fms",
                     vsum / n, vmax, vmax - vmin);
            wctl::drawTextScaled(dev, g_uiCtx.font, sbuf,
                                 Rect(Vec2(rowX, y),
                                      Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                                 Color(c.text.r, c.text.g, c.text.b,
                                       160.0f / 255.0f * alpha), 10.0f, 0);
        } else {
            y += gh + 6.0f * sc;
            wctl::drawTextScaled(dev, g_uiCtx.font, "采样中…",
                                 Rect(Vec2(rowX, y),
                                      Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                                 Color(c.text.r, c.text.g, c.text.b,
                                       140.0f / 255.0f * alpha), 10.0f, 0);
        }
    } else if (page == 1) {
        // 状态页（参考 L1853-1876；本项目参数映射：主题/厚度/抗锯齿/渐变背景）
        drawRow(dev, rowX, y, 60.0f * sc, "主题",
                currentTheme().name.c_str(), alpha); y += lineH;
        drawRow(dev, rowX, y, 60.0f * sc, "抗锯齿",
                c.antialias ? "开启" : "关闭", alpha); y += lineH;
        drawRow(dev, rowX, y, 70.0f * sc, "渐变背景",
                c.useGradient ? "开启" : "关闭", alpha);
    } else if (page == 2) {
        // 输入页（参考 L1877-1904；数据源 = UiContext 镜像单源）
        static const char* TAB_NAMES[] = {"概览", "目录", "其他"};
        snprintf(buf, sizeof(buf), "%d", (int)g_uiCtx.mouseX);
        drawRow(dev, rowX, y, 60.0f * sc, "鼠标X", buf, alpha); y += lineH;
        snprintf(buf, sizeof(buf), "%d", (int)g_uiCtx.mouseY);
        drawRow(dev, rowX, y, 60.0f * sc, "鼠标Y", buf, alpha); y += lineH;
        int t = g_uiCtx.mainTabSel;
        drawRow(dev, rowX, y, 60.0f * sc, "标签页",
                t >= 0 && t < 3 ? TAB_NAMES[t] : "-", alpha); y += lineH;
        snprintf(buf, sizeof(buf), "%d个", winCount);
        drawRow(dev, rowX, y, 70.0f * sc, "调试窗口", buf, alpha);
    } else if (page == 3) {
        // 日志页（参考 L1905-1907 静态"暂无日志"；本项目有日志则逐行展示）
        if (logs().empty()) {
            wctl::drawTextScaled(dev, g_uiCtx.font, "暂无日志",
                                 Rect(Vec2(rowX, y),
                                      Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                                 Color(c.text.r, c.text.g, c.text.b,
                                       140.0f / 255.0f * alpha), 10.0f, 0);
        } else {
            for (const std::string& entry : logs()) {
                wctl::drawTextScaled(dev, g_uiCtx.font, entry.c_str(),
                                     Rect(Vec2(rowX, y),
                                          Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                                     Color(c.text.r, c.text.g, c.text.b,
                                           200.0f / 255.0f * alpha), 10.0f, 0);
                y += lineH;
            }
        }
    } else {
        // 违规页：运行期自检记录（ViolationSystem：累计次数 / 去重条目 / 屏幕红条开关；最新在上）
        char head[160];
        snprintf(head, sizeof(head), "累计 %d 次 / 去重 %d 条 / 红条:%s",
                 violation::totalCount(), violation::uniqueCount(),
                 violation::toastEnabled() ? "开" : "关");
        wctl::drawTextScaled(dev, g_uiCtx.font, head,
                             Rect(Vec2(rowX, y), Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                             Color(c.text.r, c.text.g, c.text.b, 220.0f / 255.0f * alpha), 10.0f, 0);
        y += lineH;
        const std::vector<violation::Record>& recs = violation::records();
        if (recs.empty()) {
            wctl::drawTextScaled(dev, g_uiCtx.font, "暂无违规（干净）",
                                 Rect(Vec2(rowX, y), Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                                 Color(c.text.r, c.text.g, c.text.b, 140.0f / 255.0f * alpha), 10.0f, 0);
        } else {
            for (int i = (int)recs.size() - 1; i >= 0; --i) {
                const violation::Record& r = recs[(size_t)i];
                char line[512];
                snprintf(line, sizeof(line), "[%s] %s (%s x%d)",
                         r.code.c_str(), r.msg.c_str(), r.where.c_str(), r.hits);
                wctl::drawTextScaled(dev, g_uiCtx.font, line,
                                     Rect(Vec2(rowX, y), Vec2(contentW - 16.0f * sc, 18.0f * sc)),
                                     Color(1.0f, 0.72f, 0.72f, 210.0f / 255.0f * alpha), 10.0f, 0);
                y += lineH;
            }
        }
    }
}

} // namespace dbg

void AddDebugLog(const char* utf8) {
    auto& buf = dbg::logs();
    buf.push_back(utf8);
    if (buf.size() > 256) buf.erase(buf.begin());  // 环形上限
}

// 4 标签（三态唯一实现走 wctl::drawWindowTabItem）
static void dbgDrawTabs(RenderDevice* dev, WindowInstance& win, const dbg::Layout& L,
                         const dbg::State& s, float alpha) {
    for (int i = 0; i < dbg::TAB_COUNT; i++) {
        const Rect& r = L.tabs[i];
        int state = (win.tabSel == i) ? 2 : (s.hoverTab == i ? 1 : 0);
        wctl::drawWindowTabItem(dev, r, dbg::TABS[i], state, alpha);
    }
}

// 本窗 AA 开关（实例级覆盖：仅本调试窗硬边，其他调试窗/全局不受影响）
static void dbgDrawAaBtn(RenderDevice* dev, const dbg::Layout& L, const dbg::State& s,
                         const ThemeColors& c, float alpha, float sc) {
    Color btnBg;
    if (s.aaOff) {          // 关=危险色底（主题 danger 单源，不再写裸红）
        btnBg = Color(c.danger.r, c.danger.g, c.danger.b,
                      200.0f / 255.0f * alpha);
    } else if (s.hoverAA) { // 开=普通底板，hover 提示可点击
        btnBg = Color(c.tabBg.r, c.tabBg.g, c.tabBg.b, 220.0f / 255.0f * alpha);
    } else {
        btnBg = Color(c.bg3.r, c.bg3.g, c.bg3.b, 200.0f / 255.0f * alpha);
    }
    drawRoundedRect(dev, L.aaBtn, btnBg, 4.0f * sc);
    Color txt = s.aaOff ? Color(1.0f, 1.0f, 1.0f, alpha)
                        : Color(c.accent.r, c.accent.g, c.accent.b, alpha);
    wctl::drawTextScaled(dev, g_uiCtx.font, s.aaOff ? "AA:关" : "AA:开",
                         L.aaBtn, txt, 10.0f, 1);
}

// 一键整理：平铺（网格）/ 层叠（级联），作用于所有可见面板窗
static void dbgDrawTidyBtns(RenderDevice* dev, const dbg::Layout& L, const dbg::State& s,
                            const ThemeColors& c, float alpha, float sc) {
    auto drawMiniBtn = [&](const Rect& r, bool hov, const char* text) {
        Color btnBg = hov ? Color(c.tabBg.r, c.tabBg.g, c.tabBg.b,
                                  220.0f / 255.0f * alpha)
                          : Color(c.bg3.r, c.bg3.g, c.bg3.b,
                                  200.0f / 255.0f * alpha);
        drawRoundedRect(dev, r, btnBg, 4.0f * sc);
        wctl::drawTextScaled(dev, g_uiCtx.font, text, r,
                             Color(c.accent.r, c.accent.g, c.accent.b, alpha),
                             10.0f, 1);
    };
    drawMiniBtn(L.tileBtn, s.hoverTile, "平铺");
    drawMiniBtn(L.cascadeBtn, s.hoverCascade, "层叠");
}

#ifdef _WIN32
// win 平台专属：扩展应用窗口按钮（点击新建 AppWindow，同一 UI 引擎多应用窗口并行）
static void dbgDrawExtendBtn(RenderDevice* dev, const dbg::Layout& L, const dbg::State& s,
                             const ThemeColors& c, float alpha, float sc) {
    Color btnBg = s.hoverExtend
        ? Color(c.accent.r, c.accent.g, c.accent.b, 200.0f / 255.0f * alpha)
        : Color(c.bg3.r, c.bg3.g, c.bg3.b, 200.0f / 255.0f * alpha);
    drawRoundedRect(dev, L.extendBtn, btnBg, 4.0f * sc);
    wctl::drawTextScaled(dev, g_uiCtx.font, "扩展应用窗口", L.extendBtn,
                         Color(s.hoverExtend ? 1.0f : c.btnText.r,
                               s.hoverExtend ? 1.0f : c.btnText.g,
                               s.hoverExtend ? 1.0f : c.btnText.b, alpha),
                         10.0f, 1);
}
#endif

// ---- 窗口侧薄壳：RegionSystem 区域 → 共用本体 drawPageBody → 提交内容总高 ----
static void dbgPagePerf(RenderDevice* dev, RegionHandle h, float alpha) {
    dbg::drawPageBody(dev, 0, h.clipX, h.clipY, h.contentW, h.scrollY, alpha, 0);
    g_regions.end(dev, h, dbg::pageContentH(0));
}

static void dbgPageState(RenderDevice* dev, RegionHandle h, float alpha) {
    dbg::drawPageBody(dev, 1, h.clipX, h.clipY, h.contentW, h.scrollY, alpha, 0);
    g_regions.end(dev, h, dbg::pageContentH(1));
}

static void dbgPageInput(RenderDevice* dev, WindowInstance& win, RegionHandle h, float alpha) {
    dbg::drawPageBody(dev, 2, h.clipX, h.clipY, h.contentW, h.scrollY, alpha, dbg::sameTypeWindowCount(win));
    g_regions.end(dev, h, dbg::pageContentH(2));
}

static void dbgPageLogs(RenderDevice* dev, RegionHandle h, float alpha) {
    dbg::drawPageBody(dev, 3, h.clipX, h.clipY, h.contentW, h.scrollY, alpha, 0);
    const float sc = g_uiCtx.scale;
    const float lineH = 22.0f * sc;
    g_regions.end(dev, h, dbg::logs().empty() ? dbg::pageContentH(3)
                                              : (float)dbg::logs().size() * lineH + 12.0f * sc);
}

static void dbgPageViolations(RenderDevice* dev, RegionHandle h, float alpha) {
    dbg::drawPageBody(dev, 4, h.clipX, h.clipY, h.contentW, h.scrollY, alpha, 0);
    g_regions.end(dev, h, dbg::pageContentH(4));
}

void renderDebug(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    if (win.collapsed) return;  // 折叠：只留标题栏（系统已画）
    dbg::Layout L = dbg::layout(win);
    dbg::State& s = win.getState<dbg::State>();
    float sc = g_uiCtx.scale;

    dbgDrawTabs(dev, win, L, s, alpha);
    // 内容底板：bg3@200 圆角6（参考 L1801-1802，不乘 RadiusScale）
    drawRoundedRect(dev, L.contentPanel,
                    Color(c.bg3.r, c.bg3.g, c.bg3.b, 200.0f / 255.0f * alpha),
                    6.0f * sc);
    dbgDrawAaBtn(dev, L, s, c, alpha, sc);
    dbgDrawTidyBtns(dev, L, s, c, alpha, sc);
#ifdef _WIN32
    // 扩展应用窗口 = 多窗口，Android 只有一块屏幕，按钮本身也不画
    dbgDrawExtendBtn(dev, L, s, c, alpha, sc);
#endif

    // RegionSystem 区域申请（裁剪+滚动统一系统处理）
    RegionHandle h = g_regions.begin(dev, win, {
        12.0f * sc, L.contentY - win.y, win.w - 24.0f * sc, L.contentH,
        win.tabSel, "debug_content"
    });
    if (!h.valid) return;

    if (win.tabSel == 0)      dbgPagePerf(dev, h, alpha);
    else if (win.tabSel == 1) dbgPageState(dev, h, alpha);
    else if (win.tabSel == 2) dbgPageInput(dev, win, h, alpha);
    else if (win.tabSel == 3) dbgPageLogs(dev, h, alpha);
    else                      dbgPageViolations(dev, h, alpha);
}


bool clickDebug(WindowInstance& win, const Vec2& m) {
    dbg::Layout L = dbg::layout(win);
    for (int i = 0; i < dbg::TAB_COUNT; i++) {
        if (L.tabs[i].contains(m)) { win.tabSel = i; return true; }
    }
    // 本窗 AA 开关：翻转后同步实例覆盖字段（只影响本调试窗，其他调试窗不受影响）
    if (L.aaBtn.contains(m)) {
        dbg::State& s = win.getState<dbg::State>();
        s.aaOff = !s.aaOff;
        win.aaDisabled = s.aaOff;
        return true;
    }
    // 一键整理：平铺/层叠所有可见面板窗（LayerStack 统一排列）
    if (L.tileBtn.contains(m)) {
        g_layerStack.tileWindows((float)g_uiCtx.winW, (float)g_uiCtx.winH);
        return true;
    }
    if (L.cascadeBtn.contains(m)) {
        g_layerStack.cascadeWindows((float)g_uiCtx.winW, (float)g_uiCtx.winH);
        return true;
    }
#ifdef _WIN32
    // win 平台专属：扩展应用窗口（走请求标记帧末统一创建——当前正处于
    // 遍历 apps_ 的帧驱动栈帧内，直接 createApp 会 push_back 使迭代器失效）
    // 主子级语义：新建窗口绑定当前应用为父级（父关子关）、480x320、
    // "test" 内容（居中一行「测试win窗口」，不绘制主界面按钮）、
    // 禁止悬浮窗（本子窗口内所有悬浮窗/悬浮窗不显示不交互）。
    if (L.extendBtn.contains(m)) {
        NewAppRequest r;
        r.w = 480;
        r.h = 320;
        r.parentId = currentApp()->id();   // 绑定父级 = 当前驱动应用
        r.content = "test";
        r.allowSuspendWindows = false;     // 子窗口禁悬浮窗
        // x/y 留 -1：宿主默认 = 父窗口位置 + 级联偏移（渲染位置可扩展指定）
        currentApp()->requestNewApp(r);
        char buf[96];
        snprintf(buf, sizeof(buf),
                 "win扩展应用窗口: 新建子窗口（父=#%d, %dx%d, test, 禁悬浮窗, 帧末创建）",
                 r.parentId, r.w, r.h);
        AddDebugLog(buf);
        return true;
    }
#endif
    return false;  // 内容区点击交给系统（滚动条拖拽/滚轮等）
}

void hoverDebug(WindowInstance& win, const Vec2& m) {
    dbg::Layout L = dbg::layout(win);
    dbg::State& s = win.getState<dbg::State>();
    s.hoverTab = -1;
    s.hoverAA = L.aaBtn.contains(m);
    s.hoverTile = L.tileBtn.contains(m);
    s.hoverCascade = L.cascadeBtn.contains(m);
#ifdef _WIN32
    s.hoverExtend = L.extendBtn.contains(m);
#endif
    for (int i = 0; i < dbg::TAB_COUNT; i++)
        if (L.tabs[i].contains(m)) { s.hoverTab = i; break; }
}

} // namespace ui