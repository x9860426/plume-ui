// ModPage_Render.cpp：WinHandlers_ModPage.cpp 按功能区拆分（2026-11-27）。
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Diag.h"
#include "core/Text.h"
#include "ModPage_ItemRender.h"

namespace ui {

void drawBand(RenderDevice* dev, WindowInstance& win, modpage::State& st, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color bg = modpage::g_boxColor;       // 底：可调（默认黑）
    const Color fg = modpage::g_fgColor;        // 线 / 图标：可调（默认白）
// ---- ①.5 左侧控制条的圆角容器：整屏高（不再只包按钮），边距贴边 ----
    {
        const float bw = bandWidth();
        const Rect bb(Vec2(win.x + kBoxInsetX * s, win.y + kBoxInsetY * s),
                      Vec2(bw - kBoxInsetX * s, win.h - 2.0f * kBoxInsetY * s));
        if (bb.size.x > 2.0f * s) {
            drawRoundedRect(dev, bb,
                            Color(bg.r, bg.g, bg.b, g_boxFillA * alpha), kBoxRadius * s);
            drawRoundedBorder(dev, bb,
                              Color(fg.r, fg.g, fg.b, kBoxEdgeA * alpha),
                              1.0f * s, kBoxRadius * s);
            drawRect(dev, Rect(Vec2(bb.pos.x + kBoxRadius * s * 0.6f, bb.pos.y + 1.0f * s),
                               Vec2(std::max(0.0f, bb.size.x - kBoxRadius * s * 1.2f), 1.0f * s)),
                     Color(fg.r, fg.g, fg.b, kBoxTopHlA * alpha));
        }
    }

    // Plume-UI 引擎：左侧条只留【关闭】【−】【页面】（其余标签与模式已删除）
bandDraw:
    for (int i = 0; i < kBandCount; i++) {
        Rect r;
        bandBtnRect(win, i, r);
        const bool hov = (st.hoverBand == i);

        // 【页面】：一个圆角包裹，里面文字竖排两行（页/面）
        if (i == kBtnPage) {
            const float rad = 8.0f * s;
            drawRoundedRect(dev, r,
                            Color(fg.r, fg.g, fg.b,
                                  (hov ? kBandBtnFillHotA : kBandBtnFillA) * alpha), rad);
            drawRoundedBorder(dev, r,
                              Color(fg.r, fg.g, fg.b,
                                    (hov ? kAddEdgeHotA : kBandBtnEdgeA) * alpha),
                              1.0f * s, rad);
            const char* word = u8"页面";
            const int nCh = 2;
            const float lh = r.size.y / (float)nCh;
            const float px = 12.0f * s;
            for (int k = 0; k < nCh; k++) {
                char ch[8] = {0};
                memcpy(ch, word + k * 3, 3);      // 一个汉字 = UTF-8 三字节
                wctl::drawTextScaled(dev, g_uiCtx.font, ch,
                                     Rect(Vec2(r.pos.x, r.pos.y + lh * (float)k),
                                          Vec2(r.size.x, lh)),
                                     Color(fg.r, fg.g, fg.b, (hov ? 1.0f : 0.86f) * alpha),
                                     px, 1);
            }
            continue;
        }

        const float rad = r.size.x * 0.30f;
        drawRoundedRect(dev, r,
                        Color(fg.r, fg.g, fg.b,
                              (hov ? kBandBtnFillHotA : kBandBtnFillA) * alpha), rad);
        drawRoundedBorder(dev, r,
                          Color(fg.r, fg.g, fg.b,
                                (hov ? kAddEdgeHotA : kBandBtnEdgeA) * alpha),
                          1.0f * s, rad);

        const Color icon(fg.r, fg.g, fg.b, kBandIconAlpha * alpha);
        const float cx = r.pos.x + r.size.x * 0.5f;
        const float cy = r.pos.y + r.size.y * 0.5f;
        if (i == kBtnClose) {
            // 关闭：两条斜线交叉
            const float th = kAddThick * s;
            const float arm = r.size.x * 0.26f;
            drawLine(dev, cx - arm, cy - arm, cx + arm, cy + arm, th, icon);
            drawLine(dev, cx - arm, cy + arm, cx + arm, cy - arm, th, icon);
        } else if (i == kBtnFree) {
            // −：一根横线
            drawLine(dev, cx - r.size.x * 0.26f, cy, cx + r.size.x * 0.26f, cy,
                     kAddThick * s, icon);
        }
    }
}

// 模组页自画的悬浮球（ball.custom = true 时由 LayerStack::renderBall 调过来）：
// 引擎那颗 accent 圆球太亮、和本页「黑玻璃 + 细白线」不是一套语言，所以自己画。
// 只画视觉；层级/命中/贴边半隐藏仍由引擎负责。

void renderModPageBall(RenderDevice* dev, WindowInstance& win, float alpha) {
    if (!dev) return;
    // 球的半径由 LayerStack::rescale 按 kBaseR × scale 统一重算（单源），这里只读；
    // 投影/描边/字的系数一律用同一个 scale，保证球体放大时视觉同比例。
    const float s = g_uiCtx.scale;
    const float r = win.ball.r;
    const float cx = win.ball.x, cy = win.ball.y;

    // 圆角跟随系统圆润度：0=直角，2=近圆
    float rad = r * 0.42f * g_uiCtx.radiusScale();
    if (rad < 0.0f) rad = 0.0f;
    if (rad > r) rad = r;

    const Rect body(Vec2(cx - r, cy - r), Vec2(r * 2, r * 2));
    const Rect shadow(Vec2(cx - r + 2.0f * s, cy - r + 4.0f * s), Vec2(r * 2, r * 2));

    // 1) 投影：黑 40%，偏移 (+2,+4)
    drawRoundedRect(dev, shadow, Color(0.0f, 0.0f, 0.0f, 0.40f * alpha), rad);
    // 2) 球体：和页面同一块黑玻璃（40% 黑，不挡世界）
    drawRoundedRect(dev, body, Color(0.020f, 0.024f, 0.032f, 0.55f * alpha), rad);
    // 3) 顶部一道 1px 白高光：黑玻璃的「受光边」
    drawRect(dev, Rect(Vec2(cx - r + rad * 0.5f, cy - r + 1.0f * s),
                       Vec2(std::max(0.0f, 2.0f * r - rad), 1.0f * s)),
             Color(1.0f, 1.0f, 1.0f, 0.10f * alpha));
    // 4) 描边：白 22%，1.2f（比页面包裹稍亮，球要在画面里跳出来）
    drawRoundedBorder(dev, body, Color(1.0f, 1.0f, 1.0f, 0.22f * alpha), 1.2f * s, rad);

    // 5) 标签：白字居中（球上永远只显示这一枚交互标识）
    if (g_uiCtx.font && g_uiCtx.font->isReady()) {
        const char* label = win.ball.label.empty() ? u8"开发引擎" : win.ball.label.c_str();
        wctl::drawTextScaled(dev, g_uiCtx.font, label, body,
                             Color(1.0f, 1.0f, 1.0f, 0.95f * alpha),
                             9.0f, 1);   // 逻辑像素，内部 ×scale（与引擎球 label 同口径）
    }
}

// 供「详细编辑页」调用：在全屏压底之上补画左侧控制条（用 mod_page 自己的状态）
void drawModPageBand(RenderDevice* dev, float alpha) {
    if (!dev) return;
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed) return;
    drawBand(dev, *mp, mp->getState<modpage::State>(), alpha);
}

// 供「详细编辑页」调用：编辑页要离开（返回 / 条上切模式）时，把它从本窗收回去。
// 编辑页不是独立窗口，所以这里只清标志 + 复位它自己的页状态，不关任何窗口。
void modPageEditClosed(WindowInstance& win) {
    using namespace modpage;
    State& st = win.getState<State>();
    st.editOpen = false;
    // 编辑页可能刚往模组包里写过条目（或改了 id）：磁盘扫描缓存全部作废，
    // 回到本页立刻看到新条目 / 新条数，不显示上一帧的旧盘点。
    st.modCacheWs = -1;
    st.modCntWs = -1;
    modEditResetPage();
}

// 供其它模块查询收球状态：页面收成悬浮球后不算输入屏障，世界输入要放行
bool modPageWorldFree() {
    WindowInstance* mp = g_layerStack.findWindowByConfig("mod_page");
    if (!mp || mp->disposed || !mp->visible) return false;
    return mp->ball.active;
}

// 诊断自检入口：VX_CANVASTEST / VX_MODTEST，启动首帧各跑一次（不参与渲染）
static void runModPageDiagnostics(WindowInstance& win) {
    using namespace modpage;
    if (ui::diag().canvasTest) {
        static bool once = false;
        if (!once) {
            once = true;
            State& st = win.getState<State>();
            // 备份（诊断不留痕）
            const auto bakList = st.wiPageList;
            const auto bakPages = st.wiPages;
            const bool bakInited = st.wiPageInited;
            st.wiPageList.clear();
            st.wiPages.clear();

            // ① 单页 .mod 存/读往返
            const std::string tid = "_selftest_page";
            st.wiPageList.push_back({ tid, u8"自检页", std::string() });
            std::vector<State::WILayer> sample;
            State::WILayer a; a.name = u8"测试元件"; a.kind = 0; a.id = 9001; a.w = 123.0f; a.h = 45.0f;
            State::WILayer b; b.name = u8"测试文本"; b.kind = 2; b.id = 9002; b.text = u8"往返核对";
            State::WILayer c; c.name = u8"测试按钮"; c.kind = 3; c.id = 9003; c.text = u8"确定";
            c.tpl = wctl::CTL_BUTTON; c.onClick = "t.c.click";
            c.ctlParams.setNum(wctl::P_BTN_STYLE, 3.0f);
            c.ctlParams.setNum(wctl::P_TEXT_SCALE, 130.0f);
            c.ctlParams.setNum(wctl::P_DISABLED, 1.0f);
            c.ctlParams.setStr(wctl::P_TEXT_COLOR, wctl::colorParamWrite(Color(0.0f, 0.0f, 0.0f, 1.0f), 0));
            sample.push_back(a); sample.push_back(b); sample.push_back(c);
            st.wiPages[tid] = sample;
            const bool saved = wiPagesSaveOne(st, tid);
            wiPagesSaveIndex(st);
            std::vector<State::WILayer> loaded;
            int cw = 0, ch = 0;
            std::string err;
            const bool loadedOk = loadModPage("userdata/mods/pages/_selftest_page.mod",
                                              loaded, cw, ch, err);
            const bool same = saved && loadedOk && loaded.size() == 3 &&
                              loaded[0].id == 9001 && loaded[1].id == 9002 && loaded[2].id == 9003 &&
                              loaded[0].w == 123.0f && loaded[1].text == u8"往返核对";

            // ② 索引读回（清内存 → wiPagesLoadAll → 检查列表与每页图层）
            st.wiPageList.clear();
            st.wiPages.clear();
            wiPagesLoadAll(st);
            bool idxOk = false;
            for (const auto& p : st.wiPageList)
                if (p.id == tid && p.name == u8"自检页") { idxOk = true; break; }
            const bool layersOk = idxOk;  // 索引列表含该页；图层条数由 layersCountOk 核对
            const bool layersCountOk = st.wiPages.count(tid) && st.wiPages[tid].size() == 3;

            // ④ 导出 .lua 往返（阶段 3：WILayer 树 → 契约 Lua 表 → 加载器读回）。
            std::vector<State::WILayer> expLayers;
            int ew = 0, eh = 0;
            std::string eerr;
            const bool expOk = loadPageLua(pageLuaPath(tid), expLayers, ew, eh, eerr);
            const bool expMatch = expOk && expLayers.size() == 3 &&
                expLayers[0].id == 9001 && expLayers[1].id == 9002 && expLayers[2].id == 9003 &&
                expLayers[0].w == 123.0f && expLayers[1].text == u8"往返核对" &&
                expLayers[2].onClick == "t.c.click" && expLayers[2].text == u8"确定" &&
                expLayers[2].ctlParams.num(wctl::P_BTN_STYLE, -1.0f) == 3.0f &&
                expLayers[2].ctlParams.num(wctl::P_TEXT_SCALE, -1.0f) == 130.0f &&
                expLayers[2].ctlParams.num(wctl::P_DISABLED, -1.0f) == 1.0f &&
                expLayers[2].ctlParams.str(wctl::P_TEXT_COLOR) &&
                *expLayers[2].ctlParams.str(wctl::P_TEXT_COLOR) ==
                    wctl::colorParamWrite(Color(0.0f, 0.0f, 0.0f, 1.0f), 0);

            // 清理并恢复原数据
            wiPagesDeleteFile(tid);
            st.wiPageList = bakList;
            st.wiPages   = bakPages;
            st.wiPageInited = bakInited;
            wiPagesSaveIndex(st);

            // ③ Lua 页面表加载（阶段 2 加载器：示例表 → WILayer 树）
            std::vector<State::WILayer> luaLayers;
            int lw = 0, lh = 0;
            std::string lerr;
            const bool luaOk = loadPageLua("assets/ui/pages/float_1.lua", luaLayers, lw, lh, lerr);
            const bool luaMatch = luaOk && luaLayers.size() == 5 &&
                luaLayers[0].name == "bg" && luaLayers[1].name == "title" &&
                luaLayers[2].name == "icon" && luaLayers[3].name == "use" &&
                luaLayers[3].text == u8"使用" && lw == 1920 && lh == 1080 &&
                luaLayers[3].tpl == wctl::CTL_BUTTON &&
                luaLayers[4].tpl == wctl::CTL_WINBTNS &&
                luaLayers[3].onClick == "float_1.use.click" &&
                luaLayers[4].onClick == "float_1.close.click" &&
                luaLayers[3].ctlParams.num(wctl::P_BTN_STYLE, -1.0f) == 2.0f &&
                luaLayers[3].ctlParams.num(wctl::P_TEXT_SCALE, -1.0f) == 120.0f &&
                luaLayers[3].ctlParams.str(wctl::P_TEXT_COLOR) != nullptr;

            // ⑤ 控件种类表镜像（阶段 4a：controls.lua → 元数据 + 稳定键↔kind 桥接）
            const int metaCount = wctl::ctlCount();
            const int swKind = wctl::controlKindByKey("switch");
            const bool metaOk = metaCount == wctl::CTL_COUNT && swKind == wctl::CTL_SWITCH &&
                std::string(wctl::controlKeyByKind(wctl::CTL_SWITCH)) == "switch" &&
                wctl::controlKindByKey("__unknown__") == -1;
            const bool metaMatch = metaOk &&
                std::string(wctl::ctlDef(wctl::CTL_SWITCH).name) == u8"开关" &&
                wctl::ctlDef(wctl::CTL_SLIDER).hasVal &&
                wctl::ctlDef(wctl::CTL_SEGMENTED).segs == 3 &&
                !wctl::ctlDef(wctl::CTL_SLIDER).hasText;

            // ⑥ 参数行表（阶段 4b：22 种全部走数据，C++ 静态表已全删）
            // 分段四件套 = 20 行（12-05 加 seg_igap / icon_pos / text_alpha；12-06 加 seg_mode / seg_xoff
            //   + 颜色编辑模式 + 常态/停留/选中/字色 四条集体色 + 集体透明度）
            // 按钮 = 21 行（同上加五行，按钮没有通用透明度那组）
            const struct ParamWant { int kind; int rows; } kParamWant[] = {
                { wctl::CTL_SWITCH, 19 },    { wctl::CTL_SLIDER, 18 },    { wctl::CTL_COUNTER, 6 },
                { wctl::CTL_INPUT, 6 },      { wctl::CTL_CHECK, 12 },     { wctl::CTL_DROPDOWN, 8 },
                { wctl::CTL_SEGMENTED, 20 }, { wctl::CTL_SEG_V, 20 },     { wctl::CTL_BUTTON, 21 },
                { wctl::CTL_TEXTBTN, 7 },    { wctl::CTL_PROGRESS, 9 },   { wctl::CTL_TAB_H, 20 },
                { wctl::CTL_TAB_V, 20 },     { wctl::CTL_RING, 5 },       { wctl::CTL_PALETTE, 6 },
                { wctl::CTL_CELLS, 6 },      { wctl::CTL_FOLD, 12 },      { wctl::CTL_FOLD_FRAME, 1 },
                { wctl::CTL_DIVIDER, 4 },    { wctl::CTL_WINBTNS, 1 },    { wctl::CTL_SCROLLBOX, 2 },
                { wctl::CTL_SANDBOX, 2 },
                { wctl::CTL_SUPER_BTN, 46 },  // 超级按钮：主图 / 副图 / 文本 + 数量 / 外观 四段
            };
            bool paramSame = true;
            int  paramOk = 0;
            const int paramTotal = (int)(sizeof(kParamWant) / sizeof(kParamWant[0]));
            for (const ParamWant& want : kParamWant) {
                if (!wctl::paramRows(want.kind) || wctl::paramRowCount(want.kind) != want.rows) {
                    paramSame = false;
                    continue;
                }
                ++paramOk;
            }
            // 抽样核对语义：键→Pid 映射、样式选项桥接档数、分组与默认值
            const wctl::ParamRow* swRows = wctl::paramRows(wctl::CTL_SWITCH);
            const wctl::ParamRow* slRows = wctl::paramRows(wctl::CTL_SLIDER);
            const wctl::ParamRow* prRows = wctl::paramRows(wctl::CTL_PROGRESS);
            const bool paramFieldOk = paramSame && swRows && slRows && prRows &&
                swRows[0].id == wctl::P_LABEL && swRows[0].type == wctl::PR_TEXT &&
                std::string(swRows[0].label ? swRows[0].label : "") == u8"标签文字" &&
                swRows[1].id == wctl::P_SW_STYLE && swRows[1].optN == 5 &&
                slRows[0].id == wctl::P_SL_STYLE && slRows[0].optN == 9 &&
                slRows[2].id == wctl::P_SL_MIN && slRows[2].mn == -9999.0f &&
                slRows[3].id == wctl::P_SL_MAX && slRows[3].def == 100.0f &&
                prRows[3].id == wctl::P_TXT_POS && prRows[3].section == 2 &&
                prRows[3].def == 1.0f && prRows[3].optN == 3 &&
                std::string(prRows[3].opts ? prRows[3].opts[2] : "") == u8"居中";

            const bool pass = same && idxOk && layersOk && layersCountOk && luaMatch && expMatch &&
                              metaMatch && paramSame && paramFieldOk && paramOk == paramTotal;
            UI_LOG_INFO("[moddoc] canvastest %s (save=%d load=%d idx=%d layers=%d lua=%d/%d exp=%d/%d meta=%d/%d param=%d/%d field=%d)",
                        pass ? "PASS" : "FAIL", (int)saved, (int)loadedOk, (int)idxOk, (int)layersOk,
                        (int)luaOk, (int)luaMatch, (int)expOk, (int)expMatch,
                        (int)metaOk, (int)metaMatch, paramOk, paramTotal, (int)paramFieldOk);
            if (!paramSame) UI_LOG_WARN("[moddoc] param rows mismatch (see counts)");
            if (!luaOk) UI_LOG_WARN("[moddoc] lua load err: %s", lerr.c_str());
            if (!expOk) UI_LOG_WARN("[moddoc] lua export err: %s", eerr.c_str());
        }
    }

    // 诊断入口：VX_MODTEST=1 → 跑一次 .mod 存档往返自检（存→读回→再序列化逐字节比对）。
    // 不依赖界面操作，供 verify.ps1 自动验收存档格式。
    if (ui::diag().modTest) {
        static bool once = false;
        if (!once) {
            once = true;
            std::string e;
            if (modSelfTest(e)) UI_LOG_INFO("[moddoc] selftest PASS");
            else UI_LOG_WARN("[moddoc] selftest FAIL: %s", e.c_str());
        }
    }
}


// ============================================================
// 【道具】/【编写道具】：同一套版面（左栏 + 内容区），差异只在「点卡片 / 新建去哪儿」
// ============================================================
static void drawItemMode(RenderDevice* dev, WindowInstance& win, modpage::State& st, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color bg = modpage::g_boxColor;
    const Color fg = modpage::g_fgColor;
    const bool asWrite = (st.itemMode == 2);
    const Rect area = itemArea(win);

    // 悬浮窗条目的布局页：整页 = 一块沙盘（引擎色不透明底 + 正中十字红线），
    // 底与描边由它自己画（引擎主题色，不是模组页那层 40% 黑）
    if (asWrite && !st.wiEditId.empty()) {
        renderWIEditPage(dev, win, st, alpha);
        modpage::wiRenderTextQuick(dev, win, st, alpha);   // 【文本】快捷面板画在最上层
        return;
    }
    drawRoundedRect(dev, area,
                    Color(bg.r, bg.g, bg.b, g_boxFillA * alpha), kBoxRadius * s);
    drawRoundedBorder(dev, area,
                      Color(fg.r, fg.g, fg.b, kBoxEdgeA * alpha),
                      1.0f * s, kBoxRadius * s);

    drawItemSidePane(dev, win, st, asWrite, alpha);

    // 右侧内容区：标题 + 分隔线 + 卡片网格（新建 + 24 张测试卡）
    const Rect cont = itemContRect(area);
    if (cont.size.x > 40.0f * s && cont.size.y > 40.0f * s) {
        const float sepY = drawItemContentHead(dev, win, st, cont, asWrite, alpha);
        if (!drawModInfoPage(dev, win, st, cont, asWrite, alpha)) {
            drawItemGridChrome(dev, win, st, asWrite, alpha);
            drawItemCardGrid(dev, win, st, cont, asWrite, sepY, alpha);
        }
    }
    // 工作区下拉（右上角）：画在最后，盖住左栏标签与内容区（与模组设置页共用同一份）
    drawItemWsDrop(dev, win, st, asWrite, alpha);
    // 道具模式到此为止：不画分列、分割、+、条目
}

// ============================================================
// 【模组】页（itemMode==3）：与【道具】【页面】同构 —— 网格第一张卡是「新建」，其后才是模组
// 一张卡 = 一块圆角底板包住全部元素：封面 16:9 → 名称 → 简介 → 卡底两枚按钮，都在底板里。
// 右上「⋯」= 卡片菜单（走 page_menu）；单击选中；多选出勾选框 + 工具条
// ============================================================
static void drawModCard(RenderDevice* dev, const Rect& r, const modpage::ModRow& row,
                        bool sel, bool hov, int hovPart, bool multi, bool isWs, float alpha,
                        const Color& fg, const Color& accent) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const float pad = kModPad * s;
    const float rad = 8.0f * s;

    // ---- 底板：一块卡包住所有元素（选中 = 强调边，悬停 = 提亮）----
    drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b,
                                  (sel ? 0.16f : (hov ? 0.10f : 0.06f)) * alpha), rad);
    if (sel)
        drawRoundedBorder(dev, r, Color(accent.r, accent.g, accent.b, 0.65f * alpha), 1.5f * s, rad);
    else
        drawRoundedBorder(dev, r, Color(fg.r, fg.g, fg.b, (hov ? 0.24f : 0.13f) * alpha),
                          1.0f * s, rad);

    // ---- 封面 16:9（底板内，左右上让 pad）----
    const Rect cv = modCardCoverRect(r);
    drawRoundedRect(dev, cv, Color(0.0f, 0.0f, 0.0f, 0.18f * alpha), 4.0f * s);
    bool drew = false;
    if (!row.cover.empty()) {
        const std::string p = modCoverAbs(row.dir, row.cover);
        if (!p.empty()) {
            const ImageTex& tx = g_images.load(dev, p.c_str(), (int)(cv.size.x * 2.0f));
            if (tx.ok()) { g_images.draw(dev, tx, cv, 0.97f * alpha, Color(1, 1, 1, 1)); drew = true; }
        }
    }
    if (!drew)
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"无预览图", cv,
                             Color(fg.r, fg.g, fg.b, 0.32f * alpha), 10.5f * s, 1);
    drawRoundedBorder(dev, cv, Color(fg.r, fg.g, fg.b, 0.10f * alpha), 1.0f * s, 4.0f * s);

    // 多选勾选框：封面左上角（系统控件自带底，不另垫黑块）
    if (multi) wctl::drawCheck(dev, itemCardChkRect(cv), sel, hov && hovPart == 1, alpha);

    // 「⋯」：封面右上角，深色描边 + 前景色点（两层小圆，不是黑方块）
    const Rect mr = modCardMoreRect(r);
    const float dx = mr.pos.x + mr.size.x * 0.5f;
    const float dy = mr.pos.y + mr.size.y * 0.5f;
    const float dot = 2.8f * s;
    for (int di = -1; di <= 1; di++) {
        const Vec2 c0(dx + (float)di * 6.0f * s, dy);
        drawRoundedRect(dev, Rect(Vec2(c0.x - dot * 0.5f - 0.8f * s, c0.y - dot * 0.5f - 0.8f * s),
                                  Vec2(dot + 1.6f * s, dot + 1.6f * s)),
                        Color(0, 0, 0, 0.34f * alpha), dot);
        drawRoundedRect(dev, Rect(Vec2(c0.x - dot * 0.5f, c0.y - dot * 0.5f), Vec2(dot, dot)),
                        Color(fg.r, fg.g, fg.b, (hov && hovPart == 2 ? 1.0f : 0.82f) * alpha), dot * 0.5f);
    }

    // ---- 名称行（底板内，左名称右版本）----
    const float nx = r.pos.x + pad;
    const float nw = std::max(1.0f, r.size.x - pad * 2.0f);
    const float ny = cv.pos.y + cv.size.y + 6.0f * s;
    const std::string ver = ui::fmt("v%s", row.version.empty() ? "0.1" : row.version.c_str());
    const float verW = 38.0f * s;
    wctl::drawTextScaled(dev, g_uiCtx.font, ver.c_str(),
                         Rect(Vec2(nx + nw - verW, ny + 3.0f * s), Vec2(verW, 14.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.46f * alpha), 10.0f * s, 2);
    wctl::drawTextScaled(dev, g_uiCtx.font, row.name.c_str(),
                         Rect(Vec2(nx, ny), Vec2(std::max(0.0f, nw - verW - 4.0f * s), 18.0f * s)),
                         Color(fg.r, fg.g, fg.b, (sel ? 1.0f : 0.92f) * alpha), 13.0f * s, 0);

    // ---- 简介行（底板内，单行裁切）----
    const float descA = (row.desc.empty() ? 0.28f : 0.52f) * alpha;
    wctl::drawTextScaled(dev, g_uiCtx.font,
                         row.desc.empty() ? u8"（没有简介）" : row.desc.c_str(),
                         Rect(Vec2(nx, ny + 18.0f * s), Vec2(nw, 14.0f * s)),
                         Color(fg.r, fg.g, fg.b, descA), 10.5f * s, 0);

    if (multi) return;   // 多选态：只做勾选，不画两枚按钮

    // ---- 卡底两枚按钮（底板内，左右各半）----
    const float txPx = wctl::textPxForCtrl(24.0f * s);
    wctl::drawBtnSecondary(dev, modCardToggleRect(r), row.on ? u8"停用" : u8"启用",
                           hov && hovPart == 3, alpha, txPx);
    wctl::drawBtnSecondary(dev, modCardWsRect(r), isWs ? u8"当前工作区" : u8"设为工作区",
                           hov && hovPart == 4, alpha, txPx);
}

// 网格第一张卡：新建 —— 同一块底板、同一副内部分区，只是封面框里画「＋」、不画两枚按钮
static void drawModNewCard(RenderDevice* dev, const Rect& r, bool hov, float alpha,
                           const Color& fg, const Color& accent) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const float pad = kModPad * s;
    const float rad = 8.0f * s;

    drawRoundedRect(dev, r, Color(fg.r, fg.g, fg.b, (hov ? 0.10f : 0.05f) * alpha), rad);
    drawRoundedBorder(dev, r, Color(accent.r, accent.g, accent.b, (hov ? 0.60f : 0.30f) * alpha),
                      1.0f * s, rad);

    const Rect cv = modCardCoverRect(r);
    drawRoundedRect(dev, cv, Color(fg.r, fg.g, fg.b, (hov ? 0.08f : 0.04f) * alpha), 4.0f * s);
    drawRoundedBorder(dev, cv, Color(accent.r, accent.g, accent.b, (hov ? 0.50f : 0.24f) * alpha),
                      1.0f * s, 4.0f * s);
    const float cx = cv.pos.x + cv.size.x * 0.5f;
    const float cy = cv.pos.y + cv.size.y * 0.5f;
    const Color pc(accent.r, accent.g, accent.b, (hov ? 1.0f : 0.78f) * alpha);
    drawRoundedRect(dev, Rect(Vec2(cx - 12.0f * s, cy - 1.5f * s), Vec2(24.0f * s, 3.0f * s)), pc, 1.5f * s);
    drawRoundedRect(dev, Rect(Vec2(cx - 1.5f * s, cy - 12.0f * s), Vec2(3.0f * s, 24.0f * s)), pc, 1.5f * s);

    const float nx = r.pos.x + pad;
    const float nw = std::max(1.0f, r.size.x - pad * 2.0f);
    const float ny = cv.pos.y + cv.size.y + 6.0f * s;
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"新建模组",
                         Rect(Vec2(nx, ny), Vec2(nw, 18.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.90f * alpha), 13.0f * s, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"建一个空模组",
                         Rect(Vec2(nx, ny + 18.0f * s), Vec2(nw, 14.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.42f * alpha), 10.5f * s, 0);
}

static void drawModMode(RenderDevice* dev, WindowInstance& win, modpage::State& st, float alpha) {
    using namespace modpage;
    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color bg = modpage::g_boxColor;
    const Color fg = modpage::g_fgColor;
    const Rect area = itemArea(win);

    drawRoundedRect(dev, area, Color(bg.r, bg.g, bg.b, g_boxFillA * alpha), kBoxRadius * s);
    drawRoundedBorder(dev, area, Color(fg.r, fg.g, fg.b, kBoxEdgeA * alpha),
                      1.0f * s, kBoxRadius * s);

    char title[96];
    std::snprintf(title, sizeof title, u8"模组  %d", (int)st.modRows.size());
    wctl::drawTextScaled(dev, g_uiCtx.font, title,
                         Rect(Vec2(area.pos.x + 14.0f * s, area.pos.y + 12.0f * s),
                              Vec2(std::max(0.0f, area.size.x - 28.0f * s), 30.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.92f * alpha), 15.0f * s, 0);

    drawRect(dev, Rect(Vec2(area.pos.x + 14.0f * s, area.pos.y + 44.0f * s),
                       Vec2(std::max(0.0f, area.size.x - 28.0f * s), 1.0f * s)),
             Color(fg.r, fg.g, fg.b, 0.14f * alpha));

    // 工具条（右对齐）：非多选只有「多选」；多选 = 全选 / 启用 / 停用 / 删除(N) / 完成
    const int nb = modBarCount(st);
    const float txPx = wctl::textPxForCtrl(28.0f * s);
    for (int i = 0; i < nb; i++) {
        const Rect b = modBarBtnRect(area, st, i);
        const bool hv = (st.modBarHover == i);
        if (!st.modMulti) {
            wctl::drawBtnSecondary(dev, b, u8"多选", hv, alpha, txPx);   // 新建在网格第一张卡
            continue;
        }
        if (i == 0)      wctl::drawBtnSecondary(dev, b, u8"全选", hv, alpha, txPx);
        else if (i == 1) wctl::drawBtnSecondary(dev, b, u8"启用", hv, alpha, txPx);
        else if (i == 2) wctl::drawBtnSecondary(dev, b, u8"停用", hv, alpha, txPx);
        else if (i == 3) {
            char lbl[64];
            std::snprintf(lbl, sizeof lbl, u8"删除(%d)", modSelCount(st));
            const Color dangerTx(c.danger.r, c.danger.g, c.danger.b, 0.95f * alpha);
            wctl::drawBtn(dev, b, lbl, hv, alpha, txPx, 1.0f, 0, nullptr, false, &dangerTx);
        } else {
            wctl::drawBtnSecondary(dev, b, u8"完成", hv, alpha, txPx);
        }
    }

    // 卡片网格：滚轮 / 滚动条 / 裁剪全交 RegionSystem，代码只给内容总高
    const ModGrid g = modGrid(area);
    RegionRequest req;
    req.x = g.box.pos.x - win.x;      // 系统要的是窗口相对坐标
    req.y = g.box.pos.y - win.y;
    req.w = g.box.size.x;
    req.h = g.box.size.y;
    req.tabId = 200;                  // 模组页自己的区域号：滚动位置与别的页互不干扰
    req.id = "mod_list";
    win.tabSel = 200;
    RegionHandle h = g_regions.begin(dev, win, req);
    const float cy0 = h.valid ? (h.clipY - h.scrollY) : g.box.pos.y;

    st.modCardRects.clear();
    st.modCardDirs.clear();
    const int nMod  = (int)st.modRows.size();
    const int total = nMod + 1;       // 第 0 张 = 新建
    // 当前工作区的目录名（baseWS 是 1 起的名次，0 = 内核框架）
    const std::string wsDir = (st.baseWS > 0 && st.baseWS <= (int)st.wsMods.size())
                            ? st.wsMods[(size_t)(st.baseWS - 1)] : std::string();
    const float contentH = (float)((total + g.perRow - 1) / g.perRow) * g.stepY;
    for (int i = 0; i < total; i++) {
        Rect r = modCardRect(g, i);
        r.pos.y = cy0 + (float)(i / g.perRow) * g.stepY;
        const bool vis = !(r.pos.y > g.box.pos.y + g.box.size.y ||
                           r.pos.y + r.size.y < g.box.pos.y);
        if (i == 0) {
            st.modCardDirs.push_back("");           // 新建卡：空目录名 = 不是模组
            st.modCardRects.push_back(vis ? r : Rect{});
            if (vis) drawModNewCard(dev, r, st.modHover == 0, alpha, fg, c.accent);
            continue;
        }
        const int mi = i - 1;
        st.modCardDirs.push_back(st.modRows[mi].dir);
        if (!vis) { st.modCardRects.push_back(Rect{}); continue; }
        st.modCardRects.push_back(r);
        drawModCard(dev, r, st.modRows[mi], modSelHas(st, st.modRows[mi].dir),
                    st.modHover == i, st.modHoverPart, st.modMulti,
                    st.modRows[mi].dir == wsDir, alpha, fg, c.accent);
    }
    g_regions.end(dev, h, contentH);
}

// 前置声明（定义在文件末，clipAction 与诊断入口共用）

void renderModPage(RenderDevice* dev, WindowInstance& win, float alpha) {
    using namespace modpage;
    if (!dev) return;

    // 诊断入口：VX_SBVIEW="g,r" → 直接把「沙盘设置」两档塞进去并进布局页，
    // 供自动验收核对「红线 关闭/十字/井字 + 比例 六档」是否真的画到沙盘上（不点鼠标）。
    // 解析放这里，落地放到 loadStateFromDisk 之后（否则会被磁盘存档里的 sb 行盖回去）。
    static bool sbParsed = false;
    static bool sbPending = false;
    static int  sbG = 1, sbR = 1;
    if (!sbParsed) {
        if (const std::string& envSb = ui::diag().sbView; !envSb.empty()) {
            int g = 1, r = 1;
            if (std::sscanf(envSb.c_str(), "%d,%d", &g, &r) == 2) {
                sbG = g; sbR = r;
                sbPending = true;   // 只落地一次（否则每帧重设，会把用户后续改档顶回去）
            }
        }
        sbParsed = true;
    }

    runModPageDiagnostics(win);

    const float s = g_uiCtx.scale;
    const ThemeColors& c = currentColors();
    const Color bg = modpage::g_boxColor;      // 底 / 钮：可调（默认黑）
    const Color fg = modpage::g_fgColor;       // 线 / 图标：可调（默认白）
    State& st = win.getState<State>();

    resolveFileOp(st, win);    // 右键菜单选了哪一项
    resolveFileDelete(st);     // 删除确认的结果
    {   // 文件树（重命名/复制）留给本页的提示
        std::string notice;
        if (modFileTakeNotice(notice)) { st.tip = notice; }
    }

    // 详细编辑页（本窗内的一页）：editOpen 一开，整页归它画（它自己补画左侧控制条，
    // 见 ModEdit_Render.cpp 的 drawModPageBand）。这里绝不能再往下画列表——
    // 否则列表盖在编辑页上、点击又全部派给编辑页，整页就变成"点哪都没反应"。
    if (st.editOpen) {
        renderModEdit(dev, win, alpha);
        return;
    }

    // ---- ① 背景完全透明：整页不铺底，世界画面直接透出来 ----
    // 看得见的三块东西 = 左侧控制条的圆角容器 + 三列的圆角包裹（内部常驻 40% 黑）

        drawBand(dev, win, st, alpha);   // 左侧控制条（关闭/1/2/编写/模组/道具/页面）：整页与编辑页共用

    // ---- ②'' 【模组】占位页：本轮到这儿为止 ----
    // 只留左侧条，页面区整块留空（内容下一轮再填）。必须先于 ②' 早退，
    // 否则下面的三列 / 道具页会照常画出来，看着像没切页。
    if (st.itemMode == 3) {
        drawModMode(dev, win, st, alpha);
        return;
    }

// ---- ②' 【道具】/【编写道具】：右边一整块，同一套「左按钮 + 右卡片」布局；
//      编写道具页只是把右侧正方形卡片改成 16:9（其余逐像素相同）----
    if (st.itemMode >= 1) {
        drawItemMode(dev, win, st, alpha);
        return;
    }

    // ---- ② 每列的「圆润包裹」：圆角 12 的框 + 常驻 40% 黑底 ----
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        const float l = regionLeft(win, st, i) + kBoxInsetX * s;
        const float r = regionRight(win, st, i) - kBoxInsetX * s;
        if (r - l < 2.0f * s) continue;
        const Rect box(Vec2(l, win.y + kBoxInsetY * s),
                       Vec2(r - l, win.h - 2.0f * kBoxInsetY * s));
        drawRoundedRect(dev, box,
                        Color(bg.r, bg.g, bg.b, g_boxFillA * alpha), kBoxRadius * s);
        drawRoundedBorder(dev, box,
                          Color(fg.r, fg.g, fg.b, kBoxEdgeA * alpha),
                          1.0f * s, kBoxRadius * s);
        // 顶边内侧一道发丝高光：让框看着像「包」而不是「表格线」
        drawRect(dev, Rect(Vec2(box.pos.x + kBoxRadius * s * 0.6f, box.pos.y + 1.0f * s),
                           Vec2(std::max(0.0f, box.size.x - kBoxRadius * s * 1.2f), 1.0f * s)),
                 Color(fg.r, fg.g, fg.b, kBoxTopHlA * alpha));
    }

    // ---- ②.5 该列「正在显示的标签」带页面 → 把它的页面画在横栏下方整块 ----
    // 分割区只决定「显示哪枚标签」，页面状态（停在哪一页/导航悬停）全在标签自己身上；
    // 没有活动标签 = 该区域无 UI（用户口径 2026-11-21）。
    for (int i = 0; i < kRegionCount; i++) {
        syncActive(st, i);
        const int ai = shownItem(st, i);
        if (ai < 0) continue;
        Rect box;
        if (!regionBoxRect(win, st, i, box)) continue;
        const float in = 6.0f * s;
        const float headH = (kRegionHeadH - 6.0f) * s;   // 横栏留给【+】和【文本|X】
        const Rect inner(Vec2(box.pos.x + in, box.pos.y + headH),
                         Vec2(std::max(0.0f, box.size.x - 2.0f * in),
                              std::max(0.0f, box.size.y - headH - in)));
        ModItem& mi = st.items[i][ai];
        if (mi.id == 0) renderDevSettingPanel(dev, win, inner, mi.page, mi.hover, alpha, ai);
        else if (mi.id == 2) renderModFilePanel(dev, win, inner, mi, alpha, ai);
        else if (mi.id == 3) renderFileDocPanel(dev, win, inner, mi, alpha, ai);
    }

    // ---- ③ 分割：圆润胶囊（横栏下方起、离底一圈；悬停/拖动略加粗提亮）----
    // 左侧条现在自己就是一块圆角容器，条↔内容之间不再叠一条线
    {
        const float y0 = win.y + (kRegionHeadH + kSlotTopPad) * s;
        const float y1 = win.y + win.h - kSlotBotPad * s;
        for (int i = 0; i < kRegionCount - 1; i++) {
            if (!st.vis[i]) continue;
            int nxt = -1;
            for (int j = i + 1; j < kRegionCount; j++) if (st.vis[j]) { nxt = j; break; }
            if (nxt < 0) continue;
            const bool hot = (st.drag == i) || (st.hover == i);
            drawSlotPill(dev, regionRight(win, st, i), y0, y1, hot, fg, alpha);
        }
    }

    // ---- ④ 每列横栏最前面的【+】：玻璃方块 + 描边（编写/设置两种模式共用）----
    drawAddButtons(dev, win, st, alpha, fg);

    // ---- ④.5 每列标签条：横栏里、【+】后面横向排开 ----
    // 排不下时这一条就是系统横向滚轮容器：裁剪/滚轮/细轨滚动条全由 RegionSystem 派发，
    // 本模块只把内容总宽交出去（用户口径：标签多了变滚轮容器）
    for (int i = 0; i < kRegionCount; i++) {
        if (!st.vis[i]) continue;
        if (st.items[i].empty()) continue;
        const Rect vp = chipsViewport(win, st, i);
        if (vp.size.x <= 2.0f * s) continue;
        const RegionHandle h = g_regions.begin(dev, win, {
            vp.pos.x - win.x, vp.pos.y - win.y, vp.size.x, vp.size.y,
            0, chipsRegionId(i), 1 });
        if (!h.valid) continue;
        drawChips(dev, win, st, i, alpha, fg, h.scrollX);
        g_regions.end(dev, h, chipContentW(st, i));
    }

    // ---- ④.6 标签拖拽的可视：目标位置的插入竖线 + 跟着指针的半透明浮签 ----
    if (st.chipDragging && st.chipPressR >= 0 && st.chipPressI >= 0 &&
        st.chipPressI < (int)st.items[st.chipPressR].size()) {
        if (st.chipDropR >= 0) {   // 插入线画在「要插进的这一格」左缘 / 末尾右缘
            const int n = (int)st.items[st.chipDropR].size();
            const float off = chipsOffset(win, st.chipDropR);
            float ix = -1.0f;
            Rect cr, xr;
            if (n == 0) ix = chipsViewport(win, st, st.chipDropR).pos.x;
            else if (st.chipDropI < n &&
                     chipRect(win, st, st.chipDropR, st.chipDropI, cr, xr, off))
                ix = cr.pos.x - kChipGap * s * 0.5f;
            else if (chipRect(win, st, st.chipDropR, n - 1, cr, xr, off))
                ix = cr.pos.x + cr.size.x + kChipGap * s * 0.5f;
            if (ix >= 0.0f) {
                const float cy = win.y + (kRegionHeadH * s - kChipH * s) * 0.5f;
                drawRect(dev, Rect(Vec2(ix - 1.0f * s, cy - 2.0f * s),
                                   Vec2(2.0f * s, kChipH * s + 4.0f * s)),
                         Color(fg.r, fg.g, fg.b, 0.85f * alpha));
            }
        }
        const std::string lbl = chipLabel(st.items[st.chipPressR][st.chipPressI]);
        const float cw = chipWidth(st, st.chipPressR, st.chipPressI);
        const Rect g(Vec2(st.chipDragPos.x - cw * 0.5f, st.chipDragPos.y - kChipH * s * 0.5f),
                     Vec2(cw, kChipH * s));
        drawRoundedRect(dev, g, Color(bg.r, bg.g, bg.b, 0.72f * alpha), 6.0f * s);
        drawRoundedBorder(dev, g, Color(fg.r, fg.g, fg.b, 0.45f * alpha), 1.0f * s, 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, lbl.c_str(), g,
                             Color(fg.r, fg.g, fg.b, 0.92f * alpha), kChipPx, 1);
    }

    // 列内不放任何内容（用户口径：空态文本与图标全部删掉，三块区域保留空白）

    // ---- ⑥ 提示胶囊：自绘（全局 toast 会被本页 40% 底压暗）----

    // 三列内不放任何内容（用户口径：3 区域没有 UI）
}

} // namespace ui


