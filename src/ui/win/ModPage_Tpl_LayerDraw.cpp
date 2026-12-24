// ModPage_Tpl_LayerDraw.cpp：单个元素的「画什么」wiDrawLayerContent（2026-12-25 自主引擎全量移植，保持 ≤1000 行拆分）
// 内容原样搬迁，逻辑与外观零变化；共享声明见 WinHandlers_ModPage.h。
#include "WinHandlers_ModPage.h"
#include "core/Math.h"
#include "core/Diag.h"
#include "core/Num.h"
#include "EditCanvases.h"
#include "StyleTpl.h"      // 开关图案档数单源（tpl::swExtra::COUNT）
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace modpage {

// ============================================================
// 单个元素的「画什么」（扩展层唯一实现）:
//   矢量 / 贴图 / 文本 / 交互控件 / 占位，全部按传入的沙盘视图换算屏幕坐标。
//   编辑器布局页与运行时页面窗共用这一份 —— 禁止各自再写一套按 kind 分支的绘制。
// ============================================================
void wiDrawLayerContent(RenderDevice* dev, const State::WILayer& L,
                        const SandboxHandle& h, float alpha, bool editorRoot,
                        float sbViewOx, float sbViewOy) {
            const ThemeColors& c = currentColors();   // 占位「选图」文字要主题色
            const Vec2 lc = wiLayerCtr(L);
            const Vec2 sz = wiLayerSizeNow(L);               // 当前画幅下的世界尺寸（跟着屏走）
            const float a = wiLayerAngW(L) * ui::kPi / 180.0f;
            const float ca = cosf(a), sa = sinf(a);
            // 不透明度：分段/页签四件套**不设通用透明度**（透明度归每一段/每一页自己），
            // 其余元素仍按元素不透明度整体乘（用户口径 2026-12-05）
            const bool segLike = (L.tpl == wctl::CTL_SEGMENTED || L.tpl == wctl::CTL_SEG_V ||
                                  L.tpl == wctl::CTL_TAB_H || L.tpl == wctl::CTL_TAB_V);
            const float ea = segLike ? alpha : alpha * ((float)L.opacity / 100.0f);
            const Vec2 cs = g_sandboxes.worldToScreen(h, lc);        // 元素中心（屏幕像素）
            // 世界→屏幕的像素倍率：取 1 个世界单位在屏幕上的长度。
            // 半宽/半高必须乘它再走，不能拿「沿世界 x 轴走半宽」的投影当自身轴半宽 ——
            // 元素旋转后那样会缩短（cos 因子），SDF 框就比元素框小，抗锯齿带整条错位。
            const Vec2 u1 = g_sandboxes.worldToScreen(h, Vec2(lc.x + 1.0f, lc.y));
            const float wk = std::max(0.01f, u1.x - cs.x);
            const float hx = std::max(1.0f, sz.x * 0.5f * wk);       // 元素半宽（屏幕像素，沿自身 x 轴）
            const float hy = std::max(1.0f, sz.y * 0.5f * wk);       // 元素半高（沿自身 y 轴）
            if (L.kind != 2 && L.kind != 3 && L.shape != 0) {   // 矢量图（方/圆/三角/多边形）：交给渲染系统画
                // 矢量填充色：直接调系统颜色 id（tintRole>0 = 系统色项，随主题现查；0 = 自定义裸色 tint），透明度 × 层不透明
                Color vc = (L.tintRole > 0) ? ColorItemValue(L.tintRole - 1) : L.tint;
                vc.a = std::max(0.0f, std::min(1.0f, vc.a)) * ea;
                int   n = 4; float start = kWIVecSqStart;           // 方形：四角落在框角上
                if (L.shape == 2)      { n = kWIVecCircleSides; start = kWIVecPolyStart; } // 圆 → 高边数（可拉成椭圆）
                else if (L.shape == 3) { n = 3;  start = kWIVecPolyStart; }                // 三角形：尖朝上、底边贴底
                else if (L.shape == 4) { n = std::min(kWIVecSidesMax, std::max(kWIVecSidesMin, L.vsides));
                                         start = kWIVecPolyStart; }
                // 圆润口径三分（用户口径 2026-12-24）：L.vmode 0 系统派发 / 1 自定义（四角各自 px）/ 2 跟随放大；-1 旧档推断
                const bool legacy = (L.vmode < 0);
                const int vmode = legacy
                    ? (L.vradFollow ? 2
                       : ((L.vround < 0.0f && L.crn[0] < 0.0f && L.crn[1] < 0.0f &&
                           L.crn[2] < 0.0f && L.crn[3] < 0.0f && L.vradPx[0] < 0.0f) ? 0 : 1))
                    : L.vmode;
                const float vr = (L.vround < 0.0f) ? wi::kRoundFollow : L.vround;
                const float dShort = std::min(L.w, L.h);
                const float kdx = (L.w > 1e-3f) ? (hx / L.w) : 0.5f * wk;   // 设计像素 → 屏幕像素
                const float kdy = (L.h > 1e-3f) ? (hy / L.h) : 0.5f * wk;
                const float kd  = std::min(kdx, kdy);
                const float sysScale = (g_uiCtx.scale > 1e-4f) ? g_uiCtx.scale : 1.0f;
                // 「跟随系统」= 系统派发：固定逻辑像素 10 × 屏幕缩放 × 全局圆润强度（屏幕像素换算回设计像素，不随元素放大）
                const float sysDesign = (10.0f * sysScale * g_uiCtx.radiusScale()) / std::max(1e-4f, kd);
                // 四角序 = 右上 / 右下 / 左下 / 左上（非方形只看 [0]）
                auto cornerRatio = [&](int ci) { return L.crn[ci]; };
                auto radDesign = [&](int ci) {
                    if (vmode == 0) return sysDesign;                                      // ① 系统派发
                    if (vmode == 2) {                                                      // ③ 跟随放大：比例 × 短边
                        const float ratio = (L.shape == 1) ? cornerRatio(ci) : vr;
                        return (ratio < 0.0f) ? sysDesign : ratio * dShort;
                    }
                    // ② 自定义：四角各自设计像素（未定该角 = 走系统派发）
                    if (L.vradPx[ci] >= 0.0f) return L.vradPx[ci];
                    return sysDesign;
                };
                const float roundPx = radDesign(0) * kd;
                // 描边：只有开了描边才描（0 = 不描边）；宽度默认跟随系统边框宽，关闭跟随后用 strokeW 设计像素 × wk
                const bool strokeOn = L.vstrokeOn || (L.strokeW > 0.0f);
                const float sysStrokePx = std::max(1.0f, g_uiCtx.borderWidth());
                const float strokePx = strokeOn
                    ? ((L.vstrokeWidthSys || L.strokeW <= 0.0f) ? sysStrokePx : (L.strokeW * wk))
                    : 0.0f;
                // 矢量描边颜色：直接调系统颜色 id（strokeRole>0 = 系统色调色板色项），否则自定义裸色 strokeColor
                Color strokeCol = (L.strokeRole > 0) ? ColorItemValue(L.strokeRole - 1) : L.strokeColor;
                strokeCol.a = std::max(0.0f, std::min(1.0f, strokeCol.a)) * ea;

                // 方形（shape 1）：四角各自一个圆润值（-1 跟随时 = 系统基准 × 全局圆润强度）。
                // 走系统现成的四角圆角矩形距离场（SDF 模式 1/3 + 图元旋转），四角互不牵连。
                if (L.shape == 1) {
                    float cr[wi::kCornerRectCount];
                    for (int ci = 0; ci < wi::kCornerRectCount; ci++) cr[ci] = radDesign(ci) * kd;
                    // 顶点序 = 右上 / 右下 / 左下 / 左上，与面板四行一一对应
                    const float tl = cr[3], tr = cr[0], br = cr[1], bl = cr[2];
                    ui::drawShadowCornerRect(dev, cs, Vec2(hx, hy), wiLayerAngW(L),
                                             tl, tr, br, bl, g_uiCtx.shadowBlur(), 2.0f * wk,
                                             Color(0.0f, 0.0f, 0.0f, g_uiCtx.shadowAlpha() * ea));
                    // 描边（strokeW > 0 才描）：外圈画描边色（各半径 + 笔宽），再盖回内部填色
                    if (strokePx > 0.0f) {
                        ui::fillCornerRect(dev, cs, Vec2(hx + strokePx, hy + strokePx), wiLayerAngW(L),
                                           tl + strokePx, tr + strokePx, br + strokePx, bl + strokePx,
                                           L.aa, strokeCol);
                    }
                    ui::fillCornerRect(dev, cs, Vec2(hx, hy), wiLayerAngW(L),
                                       tl, tr, br, bl, L.aa, vc);
                    return;
                }
                // 新增形状（2026-12-05）：菱形仍是正多边形（n=4、顶点朝上，起始角 0），
                // 星形/箭头走渲染系统的「预置外轮廓」原语（SDF 模式 11）；圆润、旋转沿用同一套参数。
                if (L.shape == 5) {
                    drawShadowPolygon(dev, cs, Vec2(hx, hy), wiLayerAngW(L), 4, 0.0f, roundPx,
                                      g_uiCtx.shadowBlur(), 2.0f * wk,
                                      Color(0.0f, 0.0f, 0.0f, g_uiCtx.shadowAlpha() * ea));
                    ui::fillRoundedPolygon(dev, cs, Vec2(hx, hy), wiLayerAngW(L), 4, 0.0f,
                                           roundPx, L.aa, vc);
                    return;
                }
                if (L.shape == 6 || L.shape == 7) {
                    const int code = (L.shape == 6) ? ui::kPresetStar : ui::kPresetArrow;
                    ui::drawShadowPresetShape(dev, cs, Vec2(hx, hy), wiLayerAngW(L), code, roundPx,
                                              g_uiCtx.shadowBlur(), 2.0f * wk,
                                              Color(0.0f, 0.0f, 0.0f, g_uiCtx.shadowAlpha() * ea));
                    ui::fillPresetShape(dev, cs, Vec2(hx, hy), wiLayerAngW(L), code, roundPx,
                                        L.aa, vc);
                    return;
                }
                // 胶囊（shape 8）=「左右半圆 + 中间方形」：四角半径一律取短边一半，
                // 宽大于高时左右自然成为半圆、中间那段仍是矩形，拉长也不会变小圆角。
                if (L.shape == 8) {
                    const float capR = std::min(hx, hy);
                    ui::drawShadowCornerRect(dev, cs, Vec2(hx, hy), wiLayerAngW(L),
                                             capR, capR, capR, capR, g_uiCtx.shadowBlur(),
                                             2.0f * wk,
                                             Color(0.0f, 0.0f, 0.0f, g_uiCtx.shadowAlpha() * ea));
                    ui::fillCornerRect(dev, cs, Vec2(hx, hy), wiLayerAngW(L),
                                       capR, capR, capR, capR, L.aa, vc);
                    return;
                }

                // 阴影先画，再画实体：矢量图阴影用同形状多边形 SDF（模式10），
                // 不再用 drawShadow（圆角矩形 SDF 模式3）——后者内部 alpha=1.0 黑底
                // 会在三角形/多边形角外露出，导致颜色变黑、形状错位、重叠渲染。
                drawShadowPolygon(dev, cs, Vec2(hx, hy), wiLayerAngW(L), n, start,
                                  roundPx, g_uiCtx.shadowBlur(), 2.0f * wk,
                                  Color(0.0f, 0.0f, 0.0f, g_uiCtx.shadowAlpha() * ea));
                // 距离场/圆润/抗锯齿全在系统（Element.cpp: fillRoundedPolygon / SDF 模式 9 + AA 开关）
                ui::fillRoundedPolygon(dev, cs, Vec2(hx, hy), wiLayerAngW(L), n, start,
                                       roundPx, L.aa, vc);
                return;
            }
            if (L.kind != 2 && !L.path.empty()) {           // 文本不铺底图（文本只有字）
                const ImageTex& tex = g_images.load(dev, L.path.c_str(), 512);
                if (tex.ok()) {
                    // 翻转 = 交换 UV（水平翻左右、垂直翻上下）
                    const Vec2 uv[4] = { Vec2(L.flipH ? 1.0f : 0.0f, L.flipV ? 1.0f : 0.0f),
                                         Vec2(L.flipH ? 0.0f : 1.0f, L.flipV ? 1.0f : 0.0f),
                                         Vec2(L.flipH ? 0.0f : 1.0f, L.flipV ? 0.0f : 1.0f),
                                         Vec2(L.flipH ? 1.0f : 0.0f, L.flipV ? 0.0f : 1.0f) };
                    const Color cc = wiLayerTint(L, ea);
                    // 元件专属「模糊化渲染」：开 = 双线性（缩放时模糊平滑），关 = 最近邻（保持原像素格）
                    dev->setTextureFilter(tex.tex, L.blur);
                    // 贴图边缘平滑不再由元素做（整帧 FSAA 后处理统一压边），这里就是普通贴图四边形
                    ui::drawSprite(dev, tex.tex, cs, Vec2(hx, hy), wiLayerAngW(L), uv, cc);
                    return;
                }
            }
            if (L.kind == 3) {                  // 交互模板：系统绘制（可旋转/翻折）
                const Vec2 o = g_sandboxes.worldToScreen(h, Vec2(0.0f, 0.0f));
                const Vec2 u2 = g_sandboxes.worldToScreen(h, Vec2(1.0f, 1.0f));
                const float z = std::max(0.01f, u2.x - o.x);
                wctl::CtlSpec wspec;
                wspec.center = g_sandboxes.worldToScreen(h, lc);
                wspec.size   = sz;                       // 当前画幅下的世界尺寸（控件随屏缩放）
                wspec.zoom   = z;                        // 视口倍率交给系统等比（圆角/线宽/字号一起）
                wspec.angle  = wiLayerAngW(L);           // 朝向跟着父级走（世界里画）
                wspec.flipH  = L.flipH;
                wspec.flipV  = L.flipV;
                wspec.kind   = L.tpl;
                // 滑动条：不画标签文字，只画「显示值」这一个文本（元素自带 text 也不参与）。
                // 超级按钮：没有文字（内容 = 图片 / 矢量图），文字一条都不进绘制。
                if (L.tpl == wctl::CTL_SLIDER || L.tpl == wctl::CTL_SUPER_BTN) {
                    wspec.label = "";
                } else {
                    wspec.label = L.text.c_str();
                }
                // 专属参数：全部从 ctlParams 现查（0/缺省回落到模板默认），
                // 旧档没有袋子的，用 wOn/wVal/wIdx 当默认值（迁移无感）
                const wctl::CtlDef& cd = wctl::ctlDef(L.tpl);
                // 圆润值 / 主题圆角是「设计像素」，按元素实际缩放换成世界单位（与矢量图同一口径）
                wspec.unitScale = wiLayerScaleNow(L);
                wspec.on     = L.ctlParams.num(wctl::P_ON, L.wOn ? 1.0f : 0.0f) > 0.5f;
                wspec.val    = L.ctlParams.num(wctl::P_VAL, L.wVal);
                wspec.idx    = (int)L.ctlParams.num(wctl::P_IDX, (float)L.wIdx);
                wspec.segs   = (int)L.ctlParams.num(wctl::P_SEGS, (float)cd.segs);
                wspec.cellRows = (int)L.ctlParams.num(wctl::P_CELL_ROWS, 0.0f);
                // 格子：宽/高（固定像素 × 元素缩放→世界）/间隔/圆润/数量/颜色
                if (L.tpl == wctl::CTL_CELLS) {
                    const float ck = wiLayerScaleNow(L);          // 设计像素 → 世界（与 box.size 同单位）
                    wspec.cellSize  = L.ctlParams.num(wctl::P_CELL_SIZE, 100.0f) * ck;
                    wspec.cellH     = L.ctlParams.num(wctl::P_CELL_H, 100.0f) * ck;
                    wspec.cellGap   = L.ctlParams.num(wctl::P_CELL_GAP, 4.0f) * ck;
                    wspec.cellRound = (L.ctlParams.num(wctl::P_CELL_ROUND, 0.0f) > 0.0f
                                       ? L.ctlParams.num(wctl::P_CELL_ROUND, 0.0f) : 7.0f) * ck;  // 0=跟随 hotbar 7px 半圆润基准
                    wspec.cellCount = (int)L.ctlParams.num(wctl::P_CELL_COUNT, 0.0f);
                    int cTok = 0; Color cRgb;
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_CELL_COLOR), cTok, cRgb)) {
                        wspec.cellColor = (cTok > 0) ? ColorItemValue(cTok - 1) : cRgb;
                        wspec.hasCellColor = true;
                    }
                }
                // 折叠卡片：默认展开状态（折叠时只留标题条）+ 标题条高/三角位置/配色。
                //   标题文字 = 元素 text（label）、标题文字颜色/大小走 P_TEXT_COLOR / P_TEXT_SCALE（下方通用装填）。
                if (L.tpl == wctl::CTL_FOLD) {
                    wspec.foldOpen = L.ctlParams.num(wctl::P_FOLD_OPEN, 1.0f) > 0.5f;
                    const float fk = wiLayerScaleNow(L);      // 设计像素 → 世界（与 box.size 同单位）
                    wspec.foldHead = L.ctlParams.num(wctl::P_FOLD_HEAD, 34.0f) * fk;
                    wspec.foldMark = (int)L.ctlParams.num(wctl::P_FOLD_MARK, 0.0f);
                    int ftok = 0; Color frgb(1, 1, 1, 1);
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_FOLD_CARD), ftok, frgb)) {
                        wspec.foldCard = (ftok > 0) ? ColorItemValue(ftok - 1) : frgb;
                        wspec.hasFoldCard = true;
                    }
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_FOLD_HEADBG), ftok, frgb)) {
                        wspec.foldHeadBg = (ftok > 0) ? ColorItemValue(ftok - 1) : frgb;
                        wspec.hasFoldHeadBg = true;
                    }
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_FOLD_BODY), ftok, frgb)) {
                        wspec.foldBody = (ftok > 0) ? ColorItemValue(ftok - 1) : frgb;
                        wspec.hasFoldBody = true;
                    }
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_FOLD_MARKC), ftok, frgb)) {
                        wspec.foldMarkC = (ftok > 0) ? ColorItemValue(ftok - 1) : frgb;
                        wspec.hasFoldMarkC = true;
                    }
                } else {
                    wspec.foldOpen = true;
                }
                wspec.divStyle = (int)L.ctlParams.num(wctl::P_DIV_STYLE, 0.0f);
                // 方向：0 左右（竖线分左右）/ 1 上下（横线分上下）；非 1 一律按 0（左右）。
                wspec.divDir = ((int)L.ctlParams.num(wctl::P_DIV_DIR, 0.0f) == 1) ? 1 : 0;
                wspec.splitRatio = L.splitRatio;
                // 缝宽（世界单位）：与布局解算 resolveSplitContainerChild 的 seam 同一份，保证缝和两片对得齐
                wspec.divSeam = wctl::kSplitSeamDesign * (sz.x / std::max(1.0f, L.w));
                wspec.showPct  = L.ctlParams.num(wctl::P_SHOW_PCT, 0.0f) > 0.5f;
                // 开关：文字 / 开关 各自的左右位置（0 左 / 1 右；文字 2 = 不显示）
                // 文字左右位置（0 左 / 1 右 / 2 不显示）；色块「调色板」历史是右，缺省按 1
                wspec.labelPos = (int)L.ctlParams.num(wctl::P_LABEL_POS,
                                      (L.tpl == wctl::CTL_PALETTE) ? 1.0f : 0.0f);
                {
                    // 选项位置用新参数 P_ON_SIDE（0 左 / 1 右）；旧档只有 P_ON_POS（0 右 / 1 左），
                    // 没设过 P_ON_SIDE 时按旧值反推一次（0→1、1→0），旧工程打开不会把开关甩到左边
                    float side = L.ctlParams.num(wctl::P_ON_SIDE, -1.0f);
                    if (side < 0.0f)
                        side = (L.ctlParams.num(wctl::P_ON_POS, 0.0f) < 0.5f) ? 1.0f : 0.0f;
                    wspec.ctlPos = (side < 0.5f) ? 0 : 1;
                }
                // 开关：文字颜色 / 开关颜色（颜色参数串 → 令牌现查或裸色；没设过 = 系统默认）
                {
                    int tok = 0;
                    Color rgb(1, 1, 1, 1);
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_TEXT_COLOR), tok, rgb)) {
                        wspec.textColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasTextColor = true;
                    }
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_CTL_COLOR), tok, rgb)) {
                        wspec.onColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasOnColor = true;
                    }
                    // 按钮：专属「按钮颜色」优先于通用乘色
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_BTN_COLOR), tok, rgb)) {
                        wspec.btnColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasBtnColor = true;
                    }
                }
                // 开关：文字大小（百分比，100 = 1.0 倍，默认跟随）
                wspec.textScale = std::max(0.5f, std::min(3.0f,
                                      L.ctlParams.num(wctl::P_TEXT_SCALE, 100.0f) * 0.01f));
                // 按钮：不可用状态（演示禁用态）
                wspec.disabled = L.ctlParams.num(wctl::P_DISABLED, 0.0f) > 0.5f;
                // 超级按钮：内容图（png / shape:xxx）+ 填充模式 + 内边距（短边百分比 → 世界单位）
                if (L.tpl == wctl::CTL_SUPER_BTN) {
                    if (const std::string* ip = L.ctlParams.str(wctl::P_SUP_IMG))
                        wspec.imgPath = ip->c_str();
                    // 默认 2 拉伸铺满：元件就是「图铺满自己的框」，超级按钮对准同一口径
                    wspec.imgFit = std::min(2, std::max(0,
                                   (int)L.ctlParams.num(wctl::P_SUP_FIT, 2.0f)));
                    const float padPct = std::max(0.0f, std::min(40.0f,
                                             L.ctlParams.num(wctl::P_SUP_PAD, 0.0f)));
                    wspec.imgPad = std::min(sz.x, sz.y) * padPct * 0.01f;
                    // 三层内容（主图 / 副图 / 文本）：面板给的百分比在这里统一折成世界单位
                    // （偏移与字号都按「内容区短边」算，换比例 / 缩放时整层等比跟随）
                    const float ss = std::max(1.0f, std::min(sz.x, sz.y));
                    auto pct = [&](int pid, float def) {
                        return std::max(-100.0f, std::min(100.0f,
                                   L.ctlParams.num(pid, def))) * ss * 0.01f;
                    };
                    // 主图
                    wspec.imgAnch = std::min(8, std::max(0,
                                        (int)L.ctlParams.num(wctl::P_SUP_ANCH, 4.0f)));
                    wspec.imgSize = std::max(0.02f, std::min(2.0f,
                                        L.ctlParams.num(wctl::P_SUP_SIZE, 100.0f) * 0.01f));
                    wspec.imgDx = pct(wctl::P_SUP_DX, 0.0f);
                    wspec.imgDy = pct(wctl::P_SUP_DY, 0.0f);
                    wspec.imgAlpha = std::max(0.0f, std::min(1.0f,
                                          L.ctlParams.num(wctl::P_SUP_ALPHA, 100.0f) * 0.01f));
                    // 副图（叠加在主图之上，默认 40% 居中）
                    if (const std::string* ip2 = L.ctlParams.str(wctl::P_SUP2_IMG))
                        wspec.img2Path = ip2->c_str();
                    wspec.img2Fit = std::min(2, std::max(0,
                                    (int)L.ctlParams.num(wctl::P_SUP2_FIT, 0.0f)));
                    wspec.img2Anch = std::min(8, std::max(0,
                                          (int)L.ctlParams.num(wctl::P_SUP2_ANCH, 4.0f)));
                    wspec.img2Size = std::max(0.02f, std::min(2.0f,
                                          L.ctlParams.num(wctl::P_SUP2_SIZE, 40.0f) * 0.01f));
                    wspec.img2Dx = pct(wctl::P_SUP2_DX, 0.0f);
                    wspec.img2Dy = pct(wctl::P_SUP2_DY, 0.0f);
                    wspec.img2Alpha = std::max(0.0f, std::min(1.0f,
                                           L.ctlParams.num(wctl::P_SUP2_ALPHA, 100.0f) * 0.01f));
                    // 文本（默认贴在下方居中）
                    if (const std::string* tp = L.ctlParams.str(wctl::P_SUP_TEXT))
                        wspec.supText = tp->c_str();
                    wspec.supTextAnch = std::min(8, std::max(0,
                                          (int)L.ctlParams.num(wctl::P_SUP_TANCH, 7.0f)));
                    wspec.supTextSize = std::max(0.04f, std::min(1.0f,
                                          L.ctlParams.num(wctl::P_SUP_TSIZE, 18.0f) * 0.01f));
                    wspec.supTextDx = pct(wctl::P_SUP_TDX, 0.0f);
                    wspec.supTextDy = pct(wctl::P_SUP_TDY, 0.0f);
                    wspec.supTextAlpha = std::max(0.0f, std::min(1.0f,
                                           L.ctlParams.num(wctl::P_SUP_TALPHA, 100.0f) * 0.01f));
                    // 第四层：数量 / 数值（固定右中、右对齐）
                    if (const std::string* np = L.ctlParams.str(wctl::P_SUP_NUM))
                        wspec.supNum = np->c_str();
                    wspec.supNumSize = std::max(0.04f, std::min(1.0f,
                                         L.ctlParams.num(wctl::P_SUP_NSIZE, 22.0f) * 0.01f));
                    wspec.supNumDx = pct(wctl::P_SUP_NDX, -10.0f);
                    wspec.supNumDy = pct(wctl::P_SUP_NDY, 0.0f);
                    wspec.supNumAlpha = std::max(0.0f, std::min(1.0f,
                                          L.ctlParams.num(wctl::P_SUP_NALPHA, 100.0f) * 0.01f));
                    // 文本层：对齐 / 阴影 / 描边（距离与粗细按内容短边折，换缩放等比跟随）
                    wspec.supTextAlign = std::min(2, std::max(0,
                                             (int)L.ctlParams.num(wctl::P_SUP_TALIGN, 1.0f)));
                    wspec.supTextShadow = L.ctlParams.num(wctl::P_SUP_TSHADOW, 0.0f) > 0.5f;
                    wspec.supShadowDist = ss * std::max(0.0f, std::min(20.0f,
                                              L.ctlParams.num(wctl::P_SUP_TSHDIST, 2.0f))) * 0.01f;
                    wspec.supShadowAng = L.ctlParams.num(wctl::P_SUP_TSHANG, 90.0f);
                    wspec.supTextStroke = ss * std::max(0.0f, std::min(10.0f,
                                              L.ctlParams.num(wctl::P_SUP_TSTROKE, 0.0f))) * 0.01f;
                    // 每层各自的颜色（常态 / 停留）
                    {
                        int tok = 0;
                        Color rgb(1, 1, 1, 1);
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_TINT), tok, rgb)) {
                            wspec.supTint = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupTint = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP2_TINT), tok, rgb)) {
                            wspec.img2Tint = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasImg2Tint = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP2_HOVER), tok, rgb)) {
                            wspec.img2Hover = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasImg2Hover = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_TCOLOR), tok, rgb)) {
                            wspec.supTextColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupTextColor = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_THOVER), tok, rgb)) {
                            wspec.supTextHover = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupTextHover = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_TSHCOLOR), tok, rgb)) {
                            wspec.supShadowColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupShadowColor = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_TSTROKEC), tok, rgb)) {
                            wspec.supStrokeColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupStrokeColor = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_NCOLOR), tok, rgb)) {
                            wspec.supNumColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupNumColor = true;
                        }
                        if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SUP_NHOVER), tok, rgb)) {
                            wspec.supNumHover = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            wspec.hasSupNumHover = true;
                        }
                    }
                }
                // 按钮：模板（0 跟随系统 / 1 系统默认 / 2 方形 / 3 圆润）
                wspec.btnStyle = (int)L.ctlParams.num(wctl::P_BTN_STYLE, 0.0f);
                // 开关：按钮大小（百分比，100 = 1.0 倍）
                wspec.toggleScale = std::max(0.5f, std::min(2.0f,
                                        L.ctlParams.num(wctl::P_TOGGLE_SIZE, 100.0f) * 0.01f));
                // 开关：模板（参数 0 跟随系统 / 1 方形 / 2 半圆润 / 3 机械 / 4 渐变）
                // 绘制侧约定 -1 = 跟随 g_uiCtx.switchStyle，1..4 原样透传（0 胶囊只是系统默认，不当参数用）
                {
                    const int swSt = (int)L.ctlParams.num(wctl::P_SW_STYLE, 0.0f);
                    wspec.swStyle = (swSt <= 0) ? -1 : std::min(4, swSt);
                    // 开关：图案（0 跟随系统 / 1..13 = StyleTpl swExtra 图案）→ 绘制侧 -1 表示跟随
                    const int swEx = (int)L.ctlParams.num(wctl::P_SW_EXTRA, 0.0f);
                    wspec.swExtra = (swEx <= 0) ? -1 : std::min((int)tpl::swExtra::COUNT - 1, swEx);
                }
                // 滑动条：模板（参数 0 跟随系统 / 1..11 = StyleTpl slider 游戏ID）
                // 绘制侧约定 -1 = 跟随 g_uiCtx.sliderStyle，其余按内部值（游戏ID - 1）透传给 drawSlider
                {
                    const int slSt = (int)L.ctlParams.num(wctl::P_SL_STYLE, 0.0f);
                    wspec.slStyle = (slSt <= 0) ? -1
                                  : std::min((int)tpl::slider::COUNT - 1, slSt) - 1;
                    // 滑动条：滑块大小（百分比 50..300，100 = 1.0 倍；只缩放中间手柄，槽不动）
                    wspec.knobScale = std::max(0.5f, std::min(3.0f,
                                          L.ctlParams.num(wctl::P_SL_KNOB, 100.0f) * 0.01f));
                    // 滑动条：显示值（0 不显示 / 1 百分比「当前/最大」/ 2 数值）+ 显示值上下限
                    {
                        const int mm = (int)L.ctlParams.num(wctl::P_SHOW_VAL, 0.0f);
                        wspec.showVal = (mm >= 1 && mm <= 3) ? mm : 0;
                        wspec.valMin = L.ctlParams.num(wctl::P_SL_MIN, 0.0f);
                        wspec.valMax = L.ctlParams.num(wctl::P_SL_MAX, 100.0f);
                    }
                    // 滑动条：显示值位置（0 文本｜滑动条 / 1 滑动条｜文本 / 2 居中·值画在滑块内）
                    wspec.valPos = std::min(2, std::max(0,
                                       (int)L.ctlParams.num(wctl::P_SL_VALPOS, 1.0f)));
                    wspec.valGap = std::max(0.0f, std::min(0.6f,
                                        L.ctlParams.num(wctl::P_SL_GAP, 0.0f) * 0.01f));
                }
                // 各段：`图标|文本|常态底|停留底|选中底|字色|透明度` 的逗号列表 → 每段一份 SegSlot
                // （老档 `文本|底|停留|字色|透明度` 由 wctl::segSlotParse 自动折算，观感不变）
                // 容器是本帧局部 thread_local，指针活到 drawCtl 结束
                static thread_local std::vector<std::string> tlSeg;
                static thread_local std::vector<std::string> tlField;
                static thread_local std::vector<std::string> tlName;   // 每段的文字（指针指向这里）
                static thread_local std::vector<std::string> tlIcon;   // 每段的图标（同上）
                static thread_local std::vector<wctl::SegSlot> tlSlot;
                tlSeg.clear(); tlName.clear(); tlIcon.clear(); tlSlot.clear();
                if (const std::string* sl = L.ctlParams.str(wctl::P_SEG_LABELS)) {
                    wctl::splitList(*sl, tlSeg, true);   // keepEmpty：空槽不许塌位
                    tlSlot.resize(tlSeg.size());
                    tlName.reserve(tlSeg.size());
                    tlIcon.reserve(tlSeg.size());
                    for (size_t i = 0; i < tlSeg.size(); i++) {
                        wctl::segSlotParse(tlSeg[i], tlField);
                        tlName.push_back(tlField[1]);   // 文本
                        tlIcon.push_back(tlField[0]);   // 图标
                        wctl::SegSlot& d = tlSlot[i];
                        int tok = 0;
                        Color rgb(1, 1, 1, 1);
                        if (wctl::colorParamRead(&tlField[2], tok, rgb)) {   // 常态底
                            d.bg = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            d.hasBg = true;
                        }
                        tok = 0; rgb = Color(1, 1, 1, 1);
                        if (wctl::colorParamRead(&tlField[3], tok, rgb)) {   // 停留底
                            d.hover = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            d.hasHover = true;
                        }
                        tok = 0; rgb = Color(1, 1, 1, 1);
                        if (wctl::colorParamRead(&tlField[4], tok, rgb)) {   // 选中底
                            d.sel = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            d.hasSel = true;
                        }
                        tok = 0; rgb = Color(1, 1, 1, 1);
                        if (wctl::colorParamRead(&tlField[5], tok, rgb)) {   // 文字色
                            d.ink = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                            d.hasInk = true;
                        }
                        if (!tlField[6].empty())
                            d.alpha = std::max(0.0f, std::min(1.0f,
                                 ui::parseFloatOr(tlField[6]) / 100.0f));
                    }
                    for (size_t i = 0; i < tlSlot.size(); i++) {
                        tlSlot[i].text = tlName[i].c_str();
                        tlSlot[i].icon = tlIcon[i].c_str();
                    }
                    wspec.segSlots = tlSlot.data();
                    wspec.segSlotN = (int)tlSlot.size();
                }
                // 列表型参数（下拉选项）：当前项直接显示在按钮上
                static thread_local std::vector<std::string> tlList;
                static thread_local std::vector<const char*> tlListPtr;
                tlList.clear(); tlListPtr.clear();
                if (const std::string* ol = L.ctlParams.str(wctl::P_OPTS)) {
                    wctl::splitList(*ol, tlList);
                    for (const std::string& os : tlList) tlListPtr.push_back(os.c_str());
                }
                if (!tlListPtr.empty()) {
                    wspec.listItems = tlListPtr.data();
                    wspec.listN = (int)tlListPtr.size();
                }
                // 下拉按钮：选中项直接填「具体选项值」（按选项表精确匹配，不再靠步进器一格一格点）
                if (L.tpl == wctl::CTL_DROPDOWN && wspec.listN > 0) {
                    if (const std::string* sel = L.ctlParams.str(wctl::P_SEL_TEXT)) {
                        if (!sel->empty()) {
                            for (int i = 0; i < wspec.listN; i++) {
                                if (wspec.listItems[i] && *sel == wspec.listItems[i]) {
                                    wspec.idx = i;
                                    break;
                                }
                            }
                        }
                    }
                }
                // 下拉按钮：风格（0 跟随系统 / 1..3 = StyleTpl 的 dropdown 游戏ID）
                wspec.ddStyle = (L.tpl == wctl::CTL_DROPDOWN)
                    ? (int)L.ctlParams.num(wctl::P_DD_STYLE, 0.0f) : 0;
                // 分段/页签：显示段数（滑动条模式；0 = 全部显示）
                wspec.segVis = (L.tpl == wctl::CTL_SEGMENTED || L.tpl == wctl::CTL_SEG_V ||
                                L.tpl == wctl::CTL_TAB_H   || L.tpl == wctl::CTL_TAB_V)
                    ? (int)L.ctlParams.num(wctl::P_SEG_VIS, 0.0f) : 0;
                // 分段/页签：格间隔（设计像素 0..320；分段默认 0 = 无缝，页签默认 2 = 旧观感）
                // 四个模板共用同一个字段 spec.tabGap，表里也都叫「间隔」。
                const bool segLikeTpl = (L.tpl == wctl::CTL_SEGMENTED || L.tpl == wctl::CTL_SEG_V ||
                                         L.tpl == wctl::CTL_TAB_H   || L.tpl == wctl::CTL_TAB_V);
                wspec.tabGap = segLikeTpl
                    ? (int)L.ctlParams.num(wctl::P_TAB_GAP,
                                           (L.tpl == wctl::CTL_SEGMENTED ||
                                            L.tpl == wctl::CTL_SEG_V) ? 0.0f : 2.0f)
                    : 2;
                // 分段/页签/按钮：内容里「图标 ↔ 文本」的间隔（设计像素 0..64，绘制时乘元素缩放）
                wspec.segIconGap = std::max(0.0f, std::min(64.0f, L.ctlParams.num(wctl::P_SEG_IGAP, 0.0f)));
                // 文字透明度（0..100，只作用在文字/图标；格底色透明走各段自己的「透明度」）
                wspec.textAlpha = std::max(0.0f, std::min(1.0f,
                                      L.ctlParams.num(wctl::P_TEXT_ALPHA, 100.0f) * 0.01f));
                // 图标位置：0 左 / 1 右 / 2 上 / 3 下
                wspec.iconPos = std::min(3, std::max(0, (int)L.ctlParams.num(wctl::P_ICON_POS, 0.0f)));
                // 内容模式：0 混合（图标在前、文本在后）/ 1 只文本 / 2 只图标
                // 显式开关，不再用「有图标就画图标」这种隐式行为（用户口径 2026-12-06）
                wspec.segMode = std::min(2, std::max(0, (int)L.ctlParams.num(wctl::P_SEG_MODE, 0.0f)));
                // 内容左右偏移（设计像素，正右负左）：不夹在格子里，挪多少就是多少
                wspec.segXOff = std::max(-1000.0f, std::min(1000.0f,
                                     L.ctlParams.num(wctl::P_SEG_XOFF, 0.0f)));
                // 文本按钮：显示下划线
                wspec.underline = (L.tpl == wctl::CTL_TEXTBTN) &&
                                  (L.ctlParams.num(wctl::P_UNDERLINE, 0.0f) > 0.5f);
                // 圆润（圆角）：值 0 = 不指定（跟随系统/主题），模式 0 跟随系统 / 1 等比例圆润 / 2 拉伸圆润
                // 只有按钮/文本按钮/下拉/分段/页签/计数器/输入框的绘制读它，其它控件忽略（字段无害）
                wspec.roundVal  = L.ctlParams.num(wctl::P_ROUND, 0.0f);
                wspec.roundMode = (int)L.ctlParams.num(wctl::P_ROUND_MODE, 0.0f);
                // 环形进度：环宽（0 = 跟随系统）
                wspec.ringW     = L.ctlParams.num(wctl::P_RING_W, 0.0f);
                // 进度条：文字位置 0 左 / 1 右 / 2 居中
                wspec.textPos   = (int)L.ctlParams.num(wctl::P_TXT_POS, 1.0f);
                // 滚轮容器：滚动方向（0 竖向 / 1 横向 / 2 不限制）。
                // 滚动条**不再由控件模板 b17 画**（那是固定 42%、无计算无交互的「演示条」）：
                //   编辑器 = 滚轮容器模块 wiScrollDrawBar（内容/视口/偏移实算 + 可拖）；
                //   运行时页窗 = RegionSystem 的真实滚动条。b17 只画容器底/描边（sbBar=4 = 不画条）。
                const bool sbKind = (L.tpl == wctl::CTL_SCROLLBOX);
                wspec.sbDir     = sbKind
                    ? (int)L.ctlParams.num(wctl::P_SB_DIR, 0.0f) : 0;
                wspec.sbBar     = sbKind ? 4 : 0;
                wspec.sbShow    = sbKind
                    ? (int)L.ctlParams.num(wctl::P_SB_SHOW, 0.0f) : 0;
                // 沙盘：世界宽/高（0 = 无限，>1 = 设定边长，设计像素）
                wspec.sbW       = (L.tpl == wctl::CTL_SANDBOX)
                    ? L.ctlParams.num(wctl::P_SB_W, 0.0f) : 0.0f;
                wspec.sbH       = (L.tpl == wctl::CTL_SANDBOX)
                    ? L.ctlParams.num(wctl::P_SB_H, 0.0f) : 0.0f;
                // 沙盘预览画面平移：世界偏移 → 屏幕像素（与 box 同一把尺子 z：像素/世界单位）
                if (L.tpl == wctl::CTL_SANDBOX) {
                    wspec.sbOx = sbViewOx * z;
                    wspec.sbOy = sbViewOy * z;
                }
                // 停留色（专属）：按钮/分段/页签可设，按钮位与文字各一路
                {
                    int tok = 0; Color rgb;
                    // 分段/页签：颜色编辑模式 + 集体透明度（0 = 集体编辑 / 1 = 每段专属）
                    {
                        const bool segTab = (L.tpl == wctl::CTL_SEGMENTED || L.tpl == wctl::CTL_SEG_V ||
                                             L.tpl == wctl::CTL_TAB_H   || L.tpl == wctl::CTL_TAB_V);
                        wspec.segColorMode = segTab ? (int)L.ctlParams.num(wctl::P_SEG_COLOR_MODE, 0.0f) : 0;
                        float aa = L.ctlParams.num(wctl::P_SEG_ALPHA_ALL, 100.0f) * 0.01f;
                        wspec.segAlphaAll = std::max(0.0f, std::min(1.0f, aa));
                    }
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_HOVER_COLOR), tok, rgb)) {
                        wspec.hoverColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasHoverColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_HOVER_TEXT), tok, rgb)) {
                        wspec.hoverText = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasHoverText = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SEL_BG), tok, rgb)) {
                        wspec.selColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasSelColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_SEL_TEXT_COLOR), tok, rgb)) {
                        wspec.selText = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasSelText = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_HOVER_SEL_BG), tok, rgb)) {
                        wspec.hoverSelColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasHoverSelColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_HOVER_SEL_TEXT), tok, rgb)) {
                        wspec.hoverSelText = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasHoverSelText = true;
                    }
                    // 交互控件通用配色：常态底色 / 轨道 / 填充 / 滑块 / 勾
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_OFF_BG), tok, rgb)) {
                        wspec.offColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasOffColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_TRACK_COLOR), tok, rgb)) {
                        wspec.trackColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasTrackColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_FILL_COLOR), tok, rgb)) {
                        wspec.fillColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasFillColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_KNOB_COLOR), tok, rgb)) {
                        wspec.knobColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasKnobColor = true;
                    }
                    tok = 0; rgb = Color();
                    if (wctl::colorParamRead(L.ctlParams.str(wctl::P_TICK_COLOR), tok, rgb)) {
                        wspec.tickColor = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
                        wspec.hasTickColor = true;
                    }
                }
                // 停留命中：真的用鼠标位置判 —— 点在这块元素的四边形里才算停，
                // 再按「指针在片内第几格」算格下标（分段/页签只有那一格变，按钮整块变）
                wspec.hoverIdx = -1;
                wspec.hover = false;
                {
                    const bool isBtn  = (L.tpl == wctl::CTL_BUTTON || L.tpl == wctl::CTL_TEXTBTN ||
                                         L.tpl == wctl::CTL_SUPER_BTN);
                    const bool isH    = (L.tpl == wctl::CTL_SEGMENTED || L.tpl == wctl::CTL_TAB_H);
                    const bool isV    = (L.tpl == wctl::CTL_SEG_V    || L.tpl == wctl::CTL_TAB_V);
                    // 所有交互控件都做整块命中（开关/滑条/复选框的停留变色要它）
                    {
                        Vec2 hw4[4];
                        wiLayerCornersW(L, hw4);
                        Vec2 sq[4];
                        for (int i2 = 0; i2 < 4; i2++) sq[i2] = g_sandboxes.worldToScreen(h, hw4[i2]);
                        const float mx = g_uiCtx.mouseX, my = g_uiCtx.mouseY;
                        // 凸四边形内测：四条边叉积同号即在内（顺/逆时针都能过）
                        const float s0 = (sq[1].x - sq[0].x) * (my - sq[0].y) -
                                         (sq[1].y - sq[0].y) * (mx - sq[0].x);
                        bool inside = true;
                        for (int i2 = 0; i2 < 4 && inside; i2++) {
                            const Vec2& A = sq[i2];
                            const Vec2& B = sq[(i2 + 1) % 4];
                            const float cr = (B.x - A.x) * (my - A.y) - (B.y - A.y) * (mx - A.x);
                            if ((cr > 0.0f) != (s0 > 0.0f)) inside = false;
                        }
                        wspec.hover = inside;
                        if (inside) {
                            // 沿两条边投影出归一化位置（旋转/翻折都不影响）：分段/页签/窗口按钮都靠它判格
                            const Vec2 e1(sq[1].x - sq[0].x, sq[1].y - sq[0].y);
                            const Vec2 e2(sq[3].x - sq[0].x, sq[3].y - sq[0].y);
                            const Vec2 d(mx - sq[0].x, my - sq[0].y);
                            const float l1 = std::max(1e-6f, e1.x * e1.x + e1.y * e1.y);
                            const float l2 = std::max(1e-6f, e2.x * e2.x + e2.y * e2.y);
                            const float tu = (d.x * e1.x + d.y * e1.y) / l1;
                            const float tv = (d.x * e2.x + d.y * e2.y) / l2;
                            wspec.hoverN = Vec2(tu, tv);      // 窗口按钮按这个位置判停在哪一颗
                            if (isBtn) {
                                wspec.hoverIdx = 0;
                            } else if (isH || isV) {
                                const int n0 = std::max(2, std::min(32, wspec.segs));
                                // 格数 = 段数（与绘制同一口径）：没写字的格子也算位置
                                const int cells0 = n0;
                                int vis0 = wspec.segVis;
                                if (vis0 < 2 || vis0 > cells0) vis0 = 0;
                                int first0 = 0, shown0 = cells0;
                                if (vis0 > 0 && cells0 > vis0) {
                                    const int foc = (wspec.idx >= 0 && wspec.idx < cells0) ? wspec.idx : 0;
                                    first0 = foc - vis0 / 2;
                                    if (first0 < 0) first0 = 0;
                                    if (first0 > cells0 - vis0) first0 = cells0 - vis0;
                                    shown0 = vis0;
                                }
                                const float tpos = isH ? tu : tv;
                                int k0 = (int)std::floor(tpos * (float)shown0);
                                if (k0 < 0) k0 = 0;
                                if (k0 > shown0 - 1) k0 = shown0 - 1;
                                const int g0 = first0 + k0;
                                if (g0 >= 0 && g0 < cells0) wspec.hoverIdx = g0;
                            }
                        }
                    }
                }
                // 字体：专属「文字字体」优先（空 = 跟随元素字体）
                const std::string* tfont = L.ctlParams.str(wctl::P_TEXT_FONT);
                wspec.font   = wiTextFont(dev, (tfont && !tfont->empty()) ? *tfont : L.fontPath);
                wspec.alpha  = ea;
                wspec.sbEditorRoot = editorRoot;   // 当前内部编辑根：模板不再叠灰底，保住白可视区（参数就是本帧传进来的「是不是根」，不再拿 id 去比）
                // 窗口按钮：按钮列表（每项 `图标|底|停留|图标色`）；没设过 = 只有一个 ✕
                std::vector<std::string> wbItems;
                std::vector<const char*> wbPtrs;
                if (L.tpl == wctl::CTL_WINBTNS) {
                    if (const std::string* bs = L.ctlParams.str(wctl::P_WB_BTNS))
                        wctl::splitList(*bs, wbItems, false);
                    for (auto& s2 : wbItems) wbPtrs.push_back(s2.c_str());
                    wspec.btnItems = wbPtrs.empty() ? nullptr : wbPtrs.data();
                    wspec.btnN     = (int)wbPtrs.size();
                }
                // 调色板色块 = 这块自己的颜色（令牌现查）；**保留颜色自己的透明度**——
                // wiLayerTint(L,1.0f) 会把 A 强行改成 1，透明色就看不出来了（棋盘格靠这个 A 才亮）
                {
                    const Color tsrc = (L.tintRole > 0) ? ColorItemValue(L.tintRole - 1) : L.tint;
                    wspec.tint = Color(tsrc.r, tsrc.g, tsrc.b, tsrc.a);
                }
                wctl::drawCtl(dev, wspec);
                return;
            }
            if (L.kind == 2) {                  // 文本没底图：直接画字（不画「选图」占位框）
                wiDrawTextLayer(dev, h, L, ea);
                return;
            }
            // 占位：随 ang 转的暗底 + 强调色边框 + 居中「选图」
            Vec2 qw[4];
            wiLayerCornersW(L, qw);
            Vec2 q[4];
            for (int i = 0; i < 4; i++) q[i] = g_sandboxes.worldToScreen(h, qw[i]);
            wiFillQuad(dev, q, Color(0.0f, 0.0f, 0.0f, 0.12f * alpha));
            const Color accent(c.accent.r, c.accent.g, c.accent.b, 0.55f * alpha);
            const float bw = g_uiCtx.borderWidth() * 1.5f;
            for (int i = 0; i < 4; i++) wiStrokeSeg(dev, q[i], q[(i + 1) & 3], bw, accent);
            float minx = q[0].x, maxx = q[0].x, miny = q[0].y, maxy = q[0].y;
            for (int i = 1; i < 4; i++) {
                minx = std::min(minx, q[i].x); maxx = std::max(maxx, q[i].x);
                miny = std::min(miny, q[i].y); maxy = std::max(maxy, q[i].y);
            }
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"选图",
                                 Rect(Vec2(minx, miny), Vec2(maxx - minx, maxy - miny)),
                                 Color(c.text.r, c.text.g, c.text.b, 0.60f * alpha), 15.0f, 1);
}

} // namespace modpage
} // namespace ui
