// ModPage_Tpl_Draw.cpp：ModPage_Tpl.cpp 按功能区拆分（2026-12-03）。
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

void renderWIEditPage(RenderDevice* dev, WindowInstance& win, State& st, float alpha) {
    const float s = g_uiCtx.scale;
    ui::crashBreadcrumb("draw-layout");
    const Rect page = wiEditPageRect(win);
    if (page.size.x < 40.0f * s || page.size.y < 24.0f * s) return;
    wiEditSyncLayers(st);     // 层级删了行 → 画板那块一起消失（每帧对齐一次，开销可忽略）
    // 画幅（= 这一帧的模拟窗口尺寸）必须在解算之前定下来：
    // 原来解算在上面、画幅在下面，换比例的那一帧布局与白板会各用一套尺寸（位置就会偏出画布）。
    wiEditArtSizeNow(win);
    wiLayoutResolve(st);      // 本帧几何唯一真值：白色模拟窗口 → 父级 → N 级子级
    wiEditDiagnostics(st);

    const ThemeColors& c = currentColors();

    // 整页底：灰 + 不透明（用户口径），圆角与页面底同值（底的圆润不改）
    drawRoundedRect(dev, page,
                    Color(kWIEditBgGray, kWIEditBgGray, kWIEditBgGray, alpha), kBoxRadius * s);
    drawRoundedBorder(dev, page, Color(c.text.r, c.text.g, c.text.b, 0.14f * alpha),
                      g_uiCtx.borderWidth(), kBoxRadius * s);

    // 单独编辑画布由两个独立模块生成；主页面不在这里混写容器扩展或沙盘网格规则。
    const int  rootId  = wiEditRootId(st);
    const State::WILayer* rootL = nullptr;
    if (rootId >= 0)
        for (const State::WILayer& X : st.wiLayers) if (X.id == rootId) { rootL = &X; break; }
    const CanvasKind canvasKind = wiEditCanvasKind(st);   // 输入/命中/渲染同读这一份（EditCanvases.h）
    CanvasFrame canvasFrame;
    if (canvasKind == CanvasKind::ScrollContainer)
        canvasFrame = makeScrollContainerFrame(st, *rootL);
    else if (canvasKind == CanvasKind::SoloSandbox)
        canvasFrame = makeSoloSandboxFrame(st, *rootL);
    else if (canvasKind == CanvasKind::Divider)
        canvasFrame = makeDividerFrame(st, *rootL);
    else if (canvasKind == CanvasKind::Fold)
        canvasFrame = makeFoldFrame(st, *rootL);

    // 沙盘世界（系统派发）：
    //   主页面 = 整页一块有限沙盘（世界 3200×1800，拖到界就停；网格/边界可视化关掉，
    //            白板与红线由模块自己画 —— 那是「画板」不是「世界」）；
    //   沙盘式单独编辑 = 这块元素自己的世界（专属参数 宽/高，0 = 无限）：
    //            世界底（白）/ 网格 / 边界描边 / 越界压暗 全部由系统画，模块不再手绘一套。
    const bool solo = (canvasKind == CanvasKind::SoloSandbox && canvasFrame.valid);
    // 滚轮容器内部编辑：不设世界边界（worldW/H = 0），平移不按「灰框」钳制，
    // 视图想去哪就去哪；缩放下限改成「整块（可视区+扩展区）刚好装进视口」，
    // 于是缩到最小时扩展区的边界一定看得见，而 fit 仍只按可视区取景。
    const bool scWorld = (canvasKind == CanvasKind::ScrollContainer && canvasFrame.valid &&
                          canvasFrame.size.x > 2.0f && canvasFrame.size.y > 2.0f);
    // 分割线内部编辑：取景框 = 分割线自身矩形（无网格/轴线/沙盘世界，世界坐标与子级解算同源，
    // 不像沙盘那样把原点重新定到 (0,0)——那样会和子级「按分割线世界位置解算」对不上 → 乱套/叠画）。
    const bool divWorld = (canvasKind == CanvasKind::Divider && canvasFrame.valid);
    // 折叠卡片内部编辑：取景框 = 内容区（无网格/轴线/沙盘世界，世界坐标与子级解算同源，
    // 与分割线同一套 —— 不把原点重定到 (0,0)，否则子级「按折叠卡世界位置解算」会对不上）。
    const bool foldWorld = (canvasKind == CanvasKind::Fold && canvasFrame.valid);
    const float sbW = solo ? (canvasFrame.finiteW ? canvasFrame.size.x : 0.0f)
                           : ((scWorld || divWorld || foldWorld) ? 0.0f : kWIEditWorldW);
    const float sbH = solo ? (canvasFrame.finiteH ? canvasFrame.size.y : 0.0f)
                           : ((scWorld || divWorld || foldWorld) ? 0.0f : kWIEditWorldH);
    // 最小缩放：滚轮容器内嵌编辑**固定**用系统最小值。
    //   以前这里是「整块（可视区+扩展区）装进视口」的倍率，而扩展区会随子元素移动而变 →
    //   minZoom 每帧变 → 当前倍率被夹来夹去 → 视图与元素位置被强行重算
    //   （用户 2026-12-24：移动按钮时位置被计算改掉、永远受限）。
    const float scMinZoom = kWIEditZoomMin;
    // 相对灰边与最小缩放全部由 SandboxSystem 统一计算；页面只声明世界尺寸。
    SandboxRequest sreq;
    sreq.viewRect = page;
    sreq.id = kWIEditRegionId;
    sreq.minZoom = scWorld ? scMinZoom : kWIEditZoomMin;
    sreq.maxZoom = kWIEditZoomMax;
    sreq.initZoom = kWIEditInitZoom;
    sreq.panEnabled = true;
    sreq.zoomEnabled = true;
    sreq.showGrid = solo;             // 主页面不画（红线自有一套）；单独编辑吃系统网格
    sreq.showZoomHud = false;
    sreq.worldW = sbW;
    sreq.worldH = sbH;
    sreq.showWorldBounds = solo;      // 世界底、压暗、描边都由系统画
    // 画布滚轮 = 缩放（主标记沙盘也按这个走）；列表 / 属性面板这类内容容器的滚轮
    // 由区域系统单独吃（见 wheelModPage：g_regions.handleWheel 优先），两套互不抢。
    sreq.wheelZooms = true;
    sreq.worldFill = solo ? Color(1.0f, 1.0f, 1.0f, 1.0f)
                          : Color(0.0f, 0.0f, 0.0f, 0.0f);
    // 沙盘口径（用户 2026-11-30）：显示区中心恒为世界坐标 (0,0)，x 右正、y 下正。
    // 世界矩形由系统以 0 为中心对称铺开，业务只声明边长，不再传任何 origin。
    // 坐标系（0,0 十字 + x/y 轴 + 世界红线）只属于沙盘内部编辑：
    // 主画板是「页面设计台」不显示世界边界，滚轮容器是内容容器也不显示（用户 2026-11-30）。
    sreq.showOrigin = solo;
    sreq.showAxes = solo;
    // 沙盘内部：滚轮缩放围绕显示区中心缩，(0,0) 不会因为缩放到处跑（用户口径 2026-11-30）。
    sreq.zoomAtCenter = solo;
    // 沙盘内部编辑：平移自由（不按世界边钳、缩到全貌也不强制居中）——
    //   世界装进视口后原来一比就钳回中心、拖不动（用户 2026-12-25：「沙盘怎么不能滑动」）。
    sreq.panFree = solo;
    // 对比色三层：白 = 沙盘大小（世界矩形）｜ 浅灰 = 中间的手机显示区域（这块元素自己的画幅，以 0,0 居中）
    sreq.board = (solo && rootL)
                 ? Rect(Vec2(-std::max(1.0f, rootL->w) * 0.5f, -std::max(1.0f, rootL->h) * 0.5f),
                        Vec2(std::max(1.0f, rootL->w), std::max(1.0f, rootL->h)))
                 : Rect();
    SandboxHandle h = g_sandboxes.begin(dev, win, sreq);
    if (h.valid) {
        // 诊断（VX_GIZTEST=1）：脚本化走一遍「按下右下角手柄 → 拖 40,30」，
        // 只核对拉伸通路里的算数（命中/尺寸/偏移）/，不经过鼠标。
        if (ui::diag().gizTest && !st.wiLayers.empty()) {
            static bool once = false;
            if (!once) {
                once = true;
                st.wiGizSel = 0;
                st.wiLayers[0].anch = 8;               // 贴右下角：验证绑定在换画幅后还贴着
                st.wiLayers[0].anch = 8;               // 右下角锚点（最容易暴露「拉伸时整体漂」）
                // 同一个手柄连续拖三档：对面角必须钉死（漂了 = 拉伸时整体移动）
                Vec2 hw[8];
                wiGizHandlesW(st.wiLayers[0], hw);
                const Vec2 p = g_sandboxes.worldToScreen(h, hw[2]);
                const bool hit = wiEditSelectedPress(st, win, p);
                for (int step = 1; step <= 3; step++) {
                    wiEditGizmoDrag(st, win, Vec2(p.x + 20.0f * (float)step,
                                                  p.y + 20.0f * (float)step));
                    const Vec2 cc = wiLayerCtr(st.wiLayers[0]);
                    const Vec2 sz = wiLayerSizeNow(st.wiLayers[0]);
                    UI_LOG_INFO("[giztest] step=%d hit=%d w=%.1f h=%.1f TL=%.1f,%.1f",
                                step, (int)hit, st.wiLayers[0].w, st.wiLayers[0].h,
                                cc.x - sz.x * 0.5f, cc.y - sz.y * 0.5f);
                }
                st.wiGiz = 0;
            }
        }
        // 白底画板：尺寸按「沙盘设置」的比例档（默认 16:9 = 1920×1080，行为不变），
        // 放在沙盘世界里跟着平移/缩放走，屏幕矩形只经系统换算。
        // **进了容器内部**：白板就换成这一块容器的世界矩形 —— 画幅 = 容器，摆 UI 才有精确参照。
        Vec2 artSz = wiEditArtSizeNow(win);
        Vec2 artCtr = kWIEditArtCenter;
        if (canvasFrame.valid) {           // 单独编辑：画幅 = 模块算出来的取景框
            artCtr = canvasFrame.center;
            artSz  = canvasFrame.size;
            // 滚轮容器 / 滚轮容器·中心：视图只按「容器真实可视区」取景。扩展区不参与 fit / 缩放，
            // 它只是按同一真实缩放（世界→屏幕同一倍率）往外延伸出来的提示，多出的部分由视口自然裁掉。
            // 这样扩展再大也不会把可视区压小，也不会限制视图的取景与平移。
            if (canvasKind == CanvasKind::ScrollContainer &&
                canvasFrame.visibleWorld.size.x > 0.0f && canvasFrame.visibleWorld.size.y > 0.0f) {
                artCtr = Vec2(canvasFrame.visibleWorld.pos.x + canvasFrame.visibleWorld.size.x * 0.5f,
                              canvasFrame.visibleWorld.pos.y + canvasFrame.visibleWorld.size.y * 0.5f);
                artSz  = canvasFrame.visibleWorld.size;
            }
        }
        // 改档 / 首次进页 / 画幅尺寸真的变了（进出容器） / 进出容器 = 做一次 fit：
        // 白板居中 + 整块落进视口。不做的话缩放窗口只是把白板放大到被视口裁掉，肉眼看着「没变」。
        //   artSz 本身已经按档位取值：16:9 = 编辑画布；非 16:9 = 模拟窗口画布（wiDemoArtSize），
        //   装进视口的就是当前这块白底本身。
        Vec2 fitSz = artSz;
        const bool sizeChanged = (fabsf(st.sbFitW - fitSz.x) > 0.5f || fabsf(st.sbFitH - fitSz.y) > 0.5f);
        if (st.sbFitGuide != st.sbGuide || sizeChanged || st.wiEditRootFit) {
            st.sbFitGuide = st.sbGuide;
            st.sbFitW = fitSz.x;
            st.sbFitH = fitSz.y;
            st.wiEditRootFit = false;
            const float padPct = 0.92f;      // 四周各留 4%
            // 沙盘内部：系统把「世界 + 两端相对灰边」一次装进视口；
            // 主画板 / 滚轮容器仍只 fit 各自的画幅。
            if (solo) {
                // 显示区（画幅）= 进入的那块沙盘本身：fit 到它，0,0 就在它正中。
                if (canvasFrame.visibleWorld.size.x > 2.0f && canvasFrame.visibleWorld.size.y > 2.0f)
                    g_sandboxes.fitWorldRect(win, kWIEditRegionId,
                                             canvasFrame.visibleWorld.pos,
                                             canvasFrame.visibleWorld.size, padPct);
                else
                    g_sandboxes.fitWorld(win, kWIEditRegionId, padPct);
            } else {
                g_sandboxes.fitWorldRect(win, kWIEditRegionId,
                                         Vec2(artCtr.x - fitSz.x * 0.5f,
                                              artCtr.y - fitSz.y * 0.5f),
                                         fitSz, padPct);
            }
            // 元素不夹边：位置和尺寸共用同一套画幅比例，换画幅 = 整块 UI 等比缩放，
            // 画的时候自然落在白底里（见 wiLayerSizeNow / wiLayerOffPx）
            if (const SandboxState* sbz = g_sandboxes.find(win.id, kWIEditRegionId)) {
                UI_LOG_INFO("[sbview] fit art=%.0fx%.0f page=%.0fx%.0f zoom=%.3f minZoom=%.3f pan=%.1f,%.1f",
                            artSz.x, artSz.y, page.size.x, page.size.y,
                            sbz->zoom, sbz->minZoom, sbz->pan.x, sbz->pan.y);
                st.sbFitZoom = sbz->zoom;
            }
        }
        // 全貌态（倍率没被手动改过）逐帧钉中心 —— **只在主画板**（CanvasKind::None）做：
        //   左工具栏/右面板宽度变化会让视口矩形变，一次性 fit 留下的 pan 就偏了（「显示区域不居中」来源）。
        //   进入任何内嵌画布（滚轮容器 / 分割线 / 折叠卡 / 沙盘）都**不钉、也不逐帧 fit**：
        //     ① 那些画布不在世界原点（容器有自己的世界位置），centerWorldView 把世界 (0,0) 钉回视口中心
        //        = 每帧把整块画布拽走；② 用户刚拖好的平移/缩放下一帧就被撤销（连沙盘里平移也会被弹回）。
        //   容器里的视图完全交还给用户（平移 / 滚轮缩放）。
        if (canvasKind == CanvasKind::None) {
            if (const SandboxState* sbz = g_sandboxes.find(win.id, kWIEditRegionId)) {
                if (st.sbFitZoom > 0.0f && std::fabs(sbz->zoom - st.sbFitZoom) < 1e-3f)
                    g_sandboxes.centerWorldView(win, kWIEditRegionId);
            }
        }
        const Rect art = g_sandboxes.worldToScreenRect(h, artCtr, artSz);        // 主沙盘与滚轮容器各画各的；沙盘式内部的世界底/灰边/网格/边界/原点
        // 已全部由 SandboxSystem 在 begin 中绘制，这里不再叠第二套画布。
        // 当前编辑根（滚轮容器）自己的圆角：白纸按它画圆角，子元素在圆角处也按它切
        //   （单源 wctl::scrollboxCornerRadius，绘制与裁剪同一份半径）。
        float rootRoundPx = 0.0f;
        if (canvasKind == CanvasKind::ScrollContainer && rootL && rootL->res.ok) {
            const Rect rb = g_sandboxes.worldToScreenRect(h, wiLayerCtr(*rootL), wiLayerSizeNow(*rootL));
            rootRoundPx = wctl::scrollboxCornerRadius(rb,
                (int)rootL->ctlParams.num(wctl::P_ROUND_MODE, 0.0f),
                rootL->ctlParams.num(wctl::P_ROUND, 0.0f),
                wiLayerScaleNow(*rootL));
        }
        if (canvasKind == CanvasKind::ScrollContainer)
            drawScrollContainerCanvas(dev, h, canvasFrame, alpha, s, rootRoundPx);
        else if (canvasKind == CanvasKind::None || canvasKind == CanvasKind::Divider ||
                 canvasKind == CanvasKind::Fold)
            drawRect(dev, art, Color(1.0f, 1.0f, 1.0f, alpha));   // 分割线/折叠容器内部：只铺白底（固定大小布局区），不叠沙盘世界

        // 非 16:9 = 模拟演示：白底本身就是那块「模拟窗口」，
        // 元素按绑定（3×3 / 5×5）+ 绝对距离已经解算到模拟窗口的边上 —— 直接看就是预测。
        // 16:9 档这块白底才是编辑画布。（不画任何提示横幅：用户口径，画面干净）

        // 沙盘辅助线（设置窗「关闭/十字/3×3/5×5」+「最后面/最前面」）：
        //   最后面 = 元素之下（默认）；最前面 = 元素全部画完之后再补一遍，盖住 UI 按钮。
        //   两处调用互斥（st.sbGuideTop 只走其中一处），同一帧不会画两条。
        // 16:9 安全区绿框：画布不是 16:9 时，告诉用户「这片里摆才 100% 安全」。
        //   画在元素之下（元素盖住也不要紧，边线在画布内圈还能看见），
        //   「最前面」档时和辅助线一起补画一遍。
        //   只在主画板（CanvasKind::None）画：主画板 16:9 编辑档 art 本身是 16:9，函数自己早退不画；
        //   切到其它比例档（模拟演示/预览）才画。进入滚轮容器 / 沙盘式 / 分割线 / 折叠内部一律不画。
        if (canvasKind == CanvasKind::None && !st.sbGuideTop && st.sbSafe) wiDrawSafeRatio(dev, art, alpha, s);
        // 十字/井字辅助线同样是主画板的东西：内嵌画布（滚轮容器/分割线/折叠/沙盘）里不画
        //（沙盘内部的红线/原点是 SandboxSystem 自己那套，不叠第二份）。
        if (canvasKind == CanvasKind::None && !st.sbGuideTop)
            wiDrawComposeGuides(dev, art, st.sbGuide, 0.55f * alpha, s);


        // 文本字形先一次性补齐：字集扩容会重建字体图集纹理，
        // 这一步必须发生在**任何一层开始画之前**——画到一半换纹理正是
        // 访问违例的来源（渲染录制里还引用着被销毁的旧 texture id）。
        // 「沙盘设置」= 左上【设置】打开的那扇子窗的系统标题栏文字（chrome 不预热，这里先烘）
        if (g_uiCtx.font && g_uiCtx.font->isReady() &&
            !g_uiCtx.font->hasAllGlyphs(u8"沙盘设置"))
            g_uiCtx.font->ensureGlyphs(dev, u8"沙盘设置");
        for (const State::WILayer& L : st.wiLayers) {
            if (!L.visible) continue;
            if (L.kind != 2 && L.kind != 3) continue;          // 文本层 + 交互模板的标签
            ui::Font* f = wiTextFont(dev, L.fontPath);
            // 交互模板里「自己画文字」的种类（超级按钮 / 胶囊按钮）：文字内容在参数袋 sup_text 上，
            // 元素 label 是空的（hasText=false）——只按下方的 L.text 预热会整段漏掉，
            // 绘制期问不到字形 → 文字层一个字都画不出来（看着就像少画了一层）。
            std::string bakeTxt = L.text;
            if (L.kind == 3 && L.tpl == wctl::CTL_SUPER_BTN) {
                if (const std::string* sp = L.ctlParams.str(wctl::P_SUP_TEXT)) bakeTxt += *sp;
                if (const std::string* tf = L.ctlParams.str(wctl::P_TEXT_FONT))
                    if (!tf->empty()) f = wiTextFont(dev, *tf);   // 专属「文字字体」优先（与绘制同一口径）
            }
            if (bakeTxt.empty()) continue;
            if (f && f->isReady()) {
                if (!f->hasAllGlyphs(bakeTxt.c_str()))
                    f->ensureGlyphs(dev, bakeTxt.c_str());
                // 模板固定字形（「▼」「+」「-」+ 分段下拉的「选项1..4」）一起先烘好，
                // 绘制期再补字会重建图集纹理，正在录制的批次会引用已销毁的 texture
                if (L.kind == 3 && !f->hasAllGlyphs(u8"▼+-选项1234%0123456789"))
                    f->ensureGlyphs(dev, u8"▼+-选项1234%0123456789");
                // 环形进度环内百分比走大字号字体：同一帧内也要先烘，否则画到一半换图集
                if (L.kind == 3 && g_uiCtx.bigFont && g_uiCtx.bigFont->isReady() &&
                    !g_uiCtx.bigFont->hasAllGlyphs(u8"%0123456789"))
                    g_uiCtx.bigFont->ensureGlyphs(dev, u8"%0123456789");
            }
        }

        // 交互模板面板开着时：19 个模板名/标签 + 固定字形先在画之前烘好，
        // 面板里再补字会重建图集纹理（正在绘制的批次会失效）。
        if (st.wiIntOpen && g_uiCtx.font && g_uiCtx.font->isReady()) {
            for (int i = 0; i < kTplCount; i++) {
                const char* t = wiTplDef(i).text;
                const char* n = wiTplDef(i).name;
                if (t && !g_uiCtx.font->hasAllGlyphs(t)) g_uiCtx.font->ensureGlyphs(dev, t);
                if (n && !g_uiCtx.font->hasAllGlyphs(n)) g_uiCtx.font->ensureGlyphs(dev, n);
            }
            if (!g_uiCtx.font->hasAllGlyphs(u8"▼+-选项1234%0123456789"))
                g_uiCtx.font->ensureGlyphs(dev, u8"▼+-选项1234%0123456789");
            // 卡片预览画的是「新建默认」那一套（超级按钮 测试 / 胶囊按钮 按钮），
            // 这些字不在模板表 d.text 里，得单独烘，否则卡片上的文字同样一个字都不出。
            if (!g_uiCtx.font->hasAllGlyphs(u8"测试"))
                g_uiCtx.font->ensureGlyphs(dev, u8"测试");
        }
        // 窗口模板面板：9 个名字 + 标题先烘好，避免绘制中重建图集
        if (st.wiWinTplOpen && g_uiCtx.font && g_uiCtx.font->isReady()) {
            for (int i = 0; i < wiWindowPresetCount(); i++) {
                const char* n = wiWindowPresetName(i);
                if (n && !g_uiCtx.font->hasAllGlyphs(n)) g_uiCtx.font->ensureGlyphs(dev, n);
            }
            if (!g_uiCtx.font->hasAllGlyphs(u8"窗口模板"))
                g_uiCtx.font->ensureGlyphs(dev, u8"窗口模板");
        }
        // 模板预览面板：预览里的控件文字 / 标题 / 尺寸数字先烘好，避免绘制中重建图集
        if (st.wiWTPreviewOpen && st.wiWTPreviewIdx >= 0 && st.wiWTPreviewIdx < wiWindowPresetCount()
            && g_uiCtx.font && g_uiCtx.font->isReady()) {
            const WPreset& PP = kWindowPresets[(size_t)st.wiWTPreviewIdx];
            for (int c = 0; c < PP.n; c++) if (PP.cs[c].text && PP.cs[c].text[0] &&
                !g_uiCtx.font->hasAllGlyphs(PP.cs[c].text)) g_uiCtx.font->ensureGlyphs(dev, PP.cs[c].text);
            if (!g_uiCtx.font->hasAllGlyphs(u8"模板预览 · ×()0123456789%−+按此大小创建整套"))
                g_uiCtx.font->ensureGlyphs(dev, u8"模板预览 · ×()0123456789%−+按此大小创建整套");
            if (!g_uiCtx.font->hasAllGlyphs(PP.name)) g_uiCtx.font->ensureGlyphs(dev, PP.name);
        }

        // 画板上的元素：按世界坐标换算（跟画板同进同退）；有图 = 等比铺进去（可旋转），
        // 没图 = 半透明占位框（提示「等你选图」）
        // 容器后代：裁剪在祖先容器内（超出容器的部分不画、也点不到），这一层就是「内嵌 UI」的边界。
        struct RegionClip {
            RenderDevice* dev; RegionHandle rh; bool on;
            RegionClip(RenderDevice* d, WindowInstance& win, bool o, const Rect& r)
                : dev(d), on(o) {
                if (on) {
                    // 这个区域只用来设裁剪矩形：noInput = 不接触摸的区域滚动拦截
                    //（否则触摸屏上按在容器里会被 WindowManager 当成「滚该区域内容」→ 元素/滚动条收不到按下）
                    RegionRequest req{ r.pos.x - win.x, r.pos.y - win.y, r.size.x, r.size.y, 0, "wi_clip" };
                    req.noInput = true;
                    rh = g_regions.begin(d, win, req);
                }
            }
            ~RegionClip() { if (on && rh.valid) g_regions.end(dev, rh, 0.0f); }
        };
        // ---- 裁剪形状：祖先容器矩形交集（scissor）+ 圆角滚轮容器的圆角裁剪 ----
        // 圆角裁剪 = 片元着色器按圆角矩形 SDF 覆盖率乘 alpha（RenderDevice::setRoundClip）→ 真弧线 AA，
        // 不是矩形条近似；半径单源 wctl::scrollboxCornerRadius（与 b17 描边同一份）。
        // 进容器内嵌编辑时：根容器的「圆角可视区」用圆角裁剪，单向扩展区（在可视区之外、不重叠）
        //   用矩形 scissor 再画一遍放行 —— 两段拼起来 = 可视区 ∪ 扩展区。
        struct LayerClip {
            Rect  rect;                  // 祖先容器矩形交集（size 0 = 不裁）
            bool  rectOn = false;
            bool  roundOn = false;
            Rect  roundRect;             // 圆角裁剪矩形（屏幕像素）
            float radius = 0.0f;
            Rect  extra[2];              // 当前编辑根的扩展区（向右 / 向下）
            int   extraN = 0;
        };
        auto clipShapeOf = [&](const State::WILayer& L) {
            LayerClip lc;
            // 当前编辑根自己不被任何祖先裁（根以上的外层容器不在视野里，见下 break 的说明）
            if (L.id == rootId) return lc;
            // 这个元素归谁裁：0 = 只归「当前编辑根（可视区 ∪ 扩展区）」；1 = 链上已经有更近一层容器
            // （嵌套的滚轮容器等）接管 → 按那一层的框裁，不再叠加根的「可视区/扩展区」（2026-12-25：
            // 以前按 !lc.roundOn 判断，方形嵌套容器（半径 0）会「矩形 scissor 是嵌套框 + 圆角/扩展却是根」
            // 两套混用 → 嵌套里的内容漏进根的扩展区再被切在一条直线上，用户截图「切割」即此）。
            bool ownedByContainer = false;
            int pid = L.parentId;
            for (int guard = 0; pid >= 0 && guard < 32; guard++) {
                const State::WILayer* P = nullptr;
                for (const State::WILayer& X : st.wiLayers) if (X.id == pid) { P = &X; break; }
                if (!P) break;
                // 走到「当前编辑根」就停：根以上的祖先容器不属于这块画布（比如进入的是嵌套在
                // 外层滚轮容器里的那一层，外层不在视野里、也没画）——再往上走会拿外层的框去裁
                // 当前根里的元素 → 嵌套容器进入后调尺寸/位置时内容被一条直线切掉（用户 2026-12-25 截图）。
                if (P->id == rootId) break;
                // 当前编辑的这层容器不当作矩形裁剪框（扩展区要能看见）；它的圆角在下面单独处理。
                // 分割线（二分容器）与折叠框架（纯逻辑分组、不画 UI）**不做裁剪**：子级可以超出它们的框
                //（口径：分割线不做裁剪，子级超出容器边不会被切）；滚轮容器 / 折叠卡 / 沙盘才按自己的框裁。
                if (wiLayerIsContainer(*P) && !wiIsSplitContainer(*P) && !wiIsFoldFrameContainer(*P) &&
                    P->res.ok && std::fabs(wiLayerAngW(*P)) < 0.6f) {
                    const Vec2 pc = wiLayerCtr(*P);
                    const Vec2 psz = wiLayerSizeNow(*P);
                    const Rect r = g_sandboxes.worldToScreenRect(h, pc, psz);
                    if (!lc.rectOn) { lc.rect = r; lc.rectOn = true; }
                    else {
                        const float x0 = std::max(lc.rect.pos.x, r.pos.x),
                                    y0 = std::max(lc.rect.pos.y, r.pos.y),
                                    x1 = std::min(lc.rect.pos.x + lc.rect.size.x, r.pos.x + r.size.x),
                                    y1 = std::min(lc.rect.pos.y + lc.rect.size.y, r.pos.y + r.size.y);
                        lc.rect = Rect(Vec2(x0, y0), Vec2(std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)));
                    }
                    // 最近一层滚轮容器决定圆角（与绘制同一份单源）
                    if (!lc.roundOn && P->tpl == wctl::CTL_SCROLLBOX) {
                        const float rad = wctl::scrollboxCornerRadius(r,
                            (int)P->ctlParams.num(wctl::P_ROUND_MODE, 0.0f),
                            P->ctlParams.num(wctl::P_ROUND, 0.0f), wiLayerScaleNow(*P));
                        if (rad > 0.5f) { lc.roundOn = true; lc.roundRect = r; lc.radius = rad; }
                    }
                    ownedByContainer = true;
                }
                pid = P->parentId;
            }
            // 当前编辑根是滚轮容器：作用域内的元素只落在「圆角可视区 ∪ 扩展区」里；
            // 已经被更近一层容器接管的元素不再套这一块（否则 = 两套裁剪混用，嵌套内容被切在直线）。
            if (!ownedByContainer && canvasKind == CanvasKind::ScrollContainer && rootL && L.id != rootId &&
                canvasFrame.visibleWorld.size.x > 0.0f && canvasFrame.visibleWorld.size.y > 0.0f) {
                const Rect vis = g_sandboxes.worldToScreenRect(h,
                    Vec2(canvasFrame.visibleWorld.pos.x + canvasFrame.visibleWorld.size.x * 0.5f,
                         canvasFrame.visibleWorld.pos.y + canvasFrame.visibleWorld.size.y * 0.5f),
                    canvasFrame.visibleWorld.size);
                const Rect whole = g_sandboxes.worldToScreenRect(h, canvasFrame.center, canvasFrame.size);
                if (rootRoundPx > 0.5f) {
                    lc.roundOn = true; lc.roundRect = vis; lc.radius = rootRoundPx;
                } else {                                   // 直角容器：整块矩形裁（可视区 + 扩展区）
                    lc.rect = whole; lc.rectOn = true;
                }
                const float vx1 = vis.pos.x + vis.size.x, vy1 = vis.pos.y + vis.size.y;
                const float ex1 = whole.pos.x + whole.size.x, ey1 = whole.pos.y + whole.size.y;
                if (ex1 > vx1 + 0.5f && lc.extraN < 2)     // 向右扩展区（与可视区同高，不重叠）
                    lc.extra[lc.extraN++] = Rect(Vec2(vx1, vis.pos.y), Vec2(ex1 - vx1, vy1 - vis.pos.y));
                if (ey1 > vy1 + 0.5f && lc.extraN < 2)     // 向下扩展区（含右侧那一块，接在可视区下沿之下）
                    lc.extra[lc.extraN++] = Rect(Vec2(vis.pos.x, vy1), Vec2(ex1 - vis.pos.x, ey1 - vy1));
            }
            return lc;
        };
        for (size_t li = 0; li < st.wiLayers.size(); ++li) {
            const State::WILayer& L = st.wiLayers[li];
            if (L.visible && !wiLayerFoldedAway(st, L) && wiEditRenderable(st, L) &&
                !(solo && L.id == rootId)) {
                const LayerClip lc = clipShapeOf(L);
                // 祖先容器框的交集为空 = 这颗元素整块落在容器之外（例：内层滚轮容器被外层滚出可视区，
                // 内层子元素的「内层框 ∩ 外层框」就是空集）→ 直接不画。
                // 不能落到下面「clipOn=false = 不裁」那条路：那会整块画到容器外面
                // （用户 2026-12-25：嵌套滚轮容器的 UI 跑到外面了，滚出/完全隐藏时才出现）。
                if (!(lc.rectOn && (lc.rect.size.x <= 0.0f || lc.rect.size.y <= 0.0f))) {
                    const bool clipOn = (lc.rect.size.x > 0.0f && lc.rect.size.y > 0.0f);
                    RegionClip scg(dev, win, clipOn, lc.rect);       // 祖先容器矩形裁剪（出作用域自动 pop）
                    const bool isRoot = (L.id == rootId);
                    // 沙盘元素：把「画面平移」偏移交给 b18（网格相位 + 有限世界跟着走；子元素由 wiSandboxViewSync 平移 res）
                    float vox = 0.0f, voy = 0.0f;
                    if (L.kind == 3 && L.tpl == wctl::CTL_SANDBOX) {
                        if (const WiSandboxView* sv = wiSandboxViewOf(st, L.id)) { vox = sv->ox; voy = sv->oy; }
                    }
                    auto drawLayer = [&]() { wiDrawLayerContent(dev, L, h, alpha, isRoot, vox, voy); };
                    if (lc.roundOn)
                        dev->setRoundClip(lc.roundRect.pos.x, lc.roundRect.pos.y,
                                          lc.roundRect.size.x, lc.roundRect.size.y, lc.radius);
                    drawLayer();                                // 圆角裁剪下画：弧线 AA，子元素不出圆角
                    if (lc.roundOn) dev->clearRoundClip();
                    for (int i = 0; i < lc.extraN; i++) {       // 扩展区：矩形 scissor 放行（与圆角区不重叠）
                        const Rect r = lc.extra[i];
                        if (r.size.x <= 0.5f || r.size.y <= 0.5f) continue;
                        RegionClip ex(dev, win, true, r);
                        drawLayer();
                    }
                }
            }
            // ---- 滚轮容器滚动条（真实计算：视口/内容比例 + 模拟偏移；拖它 = 滚内容）----
            //   · 层级：画完这个容器的「最后后代」就画它自己的条 —— 条压在容器自己的内容上，
            //     但排在它后面的上层元素照常盖住条（不再统一画在全部元素之上；用户 2026-12-25：
            //     「滚动条层级大于最高层级、显示到其他上层级 UI」）。
            //   · 裁剪：和容器本体用同一份祖先裁剪（clipShapeOf(容器)）→ 嵌套容器自己的条也落在
            //     外层容器框里（圆角/SDF 同一份），不会再溢出到外层容器外面（「滑动条在嵌套内没有切割」）。
            //   · 模板 b17 不画笔滚动条（sbBar=4）；运行时页窗由 RegionSystem 画。
            for (size_t gi = 0; gi < st.wiScrollGeos.size(); ++gi) {
                const WiScrollGeo& g = st.wiScrollGeos[gi];
                const State::WILayer* C = nullptr;
                int lastIdx = -1;
                for (size_t k = 0; k < st.wiLayers.size(); ++k) {
                    const State::WILayer& X = st.wiLayers[k];
                    if (X.id == g.id) { C = &X; lastIdx = (int)k; break; }
                }
                if (!C) continue;
                // 「最后后代」= 数组序里排在最后的、容器自己或它的后代（父级必排在子级前）
                for (size_t k = (size_t)(lastIdx + 1); k < st.wiLayers.size(); ++k) {
                    int pid = st.wiLayers[k].parentId;
                    for (int d = 0; pid >= 0 && d < 32; d++) {
                        if (pid == g.id) { lastIdx = (int)k; break; }
                        int up = -1;
                        for (const State::WILayer& Y : st.wiLayers) if (Y.id == pid) { up = Y.parentId; break; }
                        if (up == pid || up < 0) break;
                        pid = up;
                    }
                }
                if (lastIdx != (int)li) continue;
                if (!C->visible || !C->res.ok || !wiEditRenderable(st, *C)) continue;
                if (scWorld && C->id != rootId) continue;       // 内嵌编辑只画当前容器自己的条
                const LayerClip bc = clipShapeOf(*C);
                if (bc.rectOn && (bc.rect.size.x <= 0.0f || bc.rect.size.y <= 0.0f)) continue;
                const bool bon = (bc.rect.size.x > 0.0f && bc.rect.size.y > 0.0f);
                RegionClip bscg(dev, win, bon, bc.rect);
                if (bc.roundOn)
                    dev->setRoundClip(bc.roundRect.pos.x, bc.roundRect.pos.y,
                                      bc.roundRect.size.x, bc.roundRect.size.y, bc.radius);
                wiScrollDrawBar(dev, *C, g, h, alpha, st.wiSbDrag != 0 && st.wiSbOwnerId == g.id);
                if (bc.roundOn) dev->clearRoundClip();
            }
        }

        ui::crashBreadcrumb("layout-elems");

        // 红线选「最前面」：元素画完之后补画，压在 UI 按钮上；选中框/手柄仍在其上（编辑不受挡）
        if (canvasKind == CanvasKind::None && st.sbGuideTop && st.sbSafe) wiDrawSafeRatio(dev, art, alpha, s);   // 安全区只在主画板画（非 16:9 比例档预览），进入任何内嵌画布都不画
        if (canvasKind == CanvasKind::None && st.sbGuideTop)
            wiDrawComposeGuides(dev, art, st.sbGuide, 0.55f * alpha, s);

        // 调节模式（按下画板元素进入）：蓝框围住元素真实大小 + 八个 + 手柄 +
        // 下方「移动」「旋转」两枚小钮。模拟演示档（非 16:9）不画 —— 那档不能编辑。
        // 多选开着时按钮条按「组外框 / 多选第一块」定位：点空白清了主选中也不收条
        // （用户口径 2026-12-07「多项情况下那 6 选项长期显示」）。
        Vec2 amn, amx;
        const int anchorIdx = wiBarAnchorIdx(st);
        const bool hasAnchorBox = wiBarAnchorBox(st, amn, amx);
        if (st.sbRatio == 1 && anchorIdx >= 0 && hasAnchorBox) {
            const State::WILayer& S = st.wiLayers[(size_t)anchorIdx];
            const bool selIsAnchor = (st.wiGizSel == anchorIdx);
            const bool groupMode = st.wiMulti && st.wiMultiIds.size() >= 2;   // 集体编辑：单块手柄不画
            Color blue = currentColors().accent;                   // 选中框 = 主题强调色（跟随系统配色）
            blue.a = alpha;
            Vec2 qw[4];
            wiLayerCornersW(S, qw);
            Vec2 q[4];
            for (int i = 0; i < 4; i++) q[i] = g_sandboxes.worldToScreen(h, qw[i]);
            if (!groupMode && selIsAnchor) {
            for (int i = 0; i < 4; i++) wiStrokeSeg(dev, q[i], q[(i + 1) & 3], 1.6f * s, blue);

            {
                Vec2 hw[8];
                wiGizHandlesW(S, hw);
                const float hs = 5.0f * s;                            // + 手柄半径
                for (int i = 0; i < 8; i++) {
                    const Vec2 p = g_sandboxes.worldToScreen(h, hw[i]);
                    const Rect box(Vec2(p.x - hs, p.y - hs), Vec2(hs * 2.0f, hs * 2.0f));
                    drawRoundedRect(dev, box, Color(1.0f, 1.0f, 1.0f, 0.95f * alpha), 2.0f * s);
                    // 「+」也走 PNG（用户口径：图标一律图片，禁止代码画的十字）
                    wiDrawIconPng(dev, UI_ICON("add.png"), box, 0.95f * alpha, blue, 0.68f);
                    drawRoundedBorder(dev, box, blue, g_uiCtx.borderWidth(), 2.0f * s);
                }
            }
            }

            // 待定放置：按钮条换成「确定 / 取消」两根（绿确定 / 红取消）
            if (st.wiPlacePending) {
                Rect pb[2];
                wiPlaceBarRects(h, S, s, pb);
                static const char* const kP[2] = { u8"确定", u8"取消" };
                const ThemeColors& tc = currentColors();          // 确定 / 取消 = 主题成功色 / 危险色
                const Color pc[2] = { Color(tc.success.r, tc.success.g, tc.success.b, alpha),
                                      Color(tc.danger.r,  tc.danger.g,  tc.danger.b,  alpha) };
                for (int i = 0; i < 2; i++) {
                    const Color ob = tc.devOverlayBg;
                    drawRoundedRect(dev, pb[i], Color(ob.r, ob.g, ob.b, 0.62f * alpha), 5.0f * s);
                    drawRoundedBorder(dev, pb[i], pc[i], g_uiCtx.borderWidth(), 5.0f * s);
                    wctl::drawTextCenterAt(dev, g_uiCtx.font, kP[i], pb[i], Color(1, 1, 1, 0.95f * alpha));
                }
                if (false) { }  // 让下面结构不动，待定态跳过原按钮条
            } else {
            Rect bar[8];
            const bool isSandbox = (S.kind == 3 && S.tpl == wctl::CTL_SANDBOX);
            wiGizBarRectsBox(h, amn, amx, s, bar, isSandbox);
            // 上排 4：复制 / 删除 / 编辑 / 多选；下排：移动 / 旋转 / 进入（沙盘多一枚「锁」挨着移动）（PNG 图标 + 右侧文字）
            const WIGizBtnDef* bd = wiGizBtnDefs();
            // 「进入」只对容器型（滚轮容器/沙盘）或有子元素的元素显示；进不去的（叶子/分割线）整枚不画。
            bool canEnter = wiLayerCanEnter(st, S) && S.id != wiEditRootId(st);
            for (int i = 0; i < 8; i++) {
                if (i == 6 && !canEnter) continue;   // 进不去 → 不显示「进入」钮
                if (i == 7 && !isSandbox) continue;  // 只有沙盘显示「锁」钮
                const Rect& r = bar[i];
                const bool on = ((i == 3) && st.wiMulti) || (i == 6) || (i == 7 && st.wiSandboxLock);
                const Color tb = currentColors().devOverlayBg;     // 底色 = 主题叠加层底（半透压住画面）
                drawRoundedRect(dev, r,
                                Color(tb.r, tb.g, tb.b, (on ? 0.72f : 0.62f) * alpha), 5.0f * s);
                drawRoundedBorder(dev, r,
                                  on ? blue : Color(1.0f, 1.0f, 1.0f, 0.30f * alpha),
                                  g_uiCtx.borderWidth(), 5.0f * s);
                const float pad = 6.0f * s;
                const Rect ic(Vec2(r.pos.x + pad, r.pos.y + (r.size.y - 18.0f * s) * 0.5f),
                              Vec2(18.0f * s, 18.0f * s));
                wiDrawIconPng(dev, bd[i].ico, ic, 0.96f * alpha, Color(1, 1, 1, 1), 0.92f);
                const Rect tr(Vec2(ic.pos.x + ic.size.x + 4.0f * s, r.pos.y),
                              Vec2(std::max(1.0f, r.pos.x + r.size.x - (ic.pos.x + ic.size.x + 4.0f * s) - pad * 0.5f),
                                   r.size.y));
                wctl::drawTextScaled(dev, g_uiCtx.font, bd[i].label, tr,
                                     Color(1.0f, 1.0f, 1.0f, 0.92f * alpha), 12.0f, 1);
            }
            }
        }

        // 多选 ≥2 = 集体编辑：整组外框 + 八缩放手柄 + 上方旋转柄（单块手柄已让位）
        if (st.wiMulti && st.wiMultiIds.size() >= 2) {
            Vec2 mn, mx;
            if (wiGroupFrameGet(st, mn, mx)) {
                Color gb = currentColors().accent;                      // 组框同样跟主题走
                gb.a = 0.95f * alpha;
                const Vec2 q0 = g_sandboxes.worldToScreen(h, Vec2(mn.x, mn.y));
                const Vec2 q1 = g_sandboxes.worldToScreen(h, Vec2(mx.x, mn.y));
                const Vec2 q2 = g_sandboxes.worldToScreen(h, Vec2(mx.x, mx.y));
                const Vec2 q3 = g_sandboxes.worldToScreen(h, Vec2(mn.x, mx.y));
                wiStrokeSeg(dev, q0, q1, 2.0f * s, gb);
                wiStrokeSeg(dev, q1, q2, 2.0f * s, gb);
                wiStrokeSeg(dev, q2, q3, 2.0f * s, gb);
                wiStrokeSeg(dev, q3, q0, 2.0f * s, gb);
                Vec2 hw[8];
                wiGroupHandlesW(mn, mx, hw);
                const float hs = 5.5f * s;
                for (int i = 0; i < 8; i++) {
                    const Vec2 p = g_sandboxes.worldToScreen(h, hw[i]);
                    const Rect box(Vec2(p.x - hs, p.y - hs), Vec2(hs * 2.0f, hs * 2.0f));
                    drawRoundedRect(dev, box, Color(1.0f, 1.0f, 1.0f, 0.95f * alpha), 2.0f * s);
                    wiDrawIconPng(dev, UI_ICON("add.png"), box, 0.95f * alpha, gb, 0.68f);
                    drawRoundedBorder(dev, box, gb, g_uiCtx.borderWidth(), 2.0f * s);
                }
                // 旋转柄：框上边中点引一根短线到圆点（与 wiGroupRotScreen 同一份坐标）
                const Vec2 top = g_sandboxes.worldToScreen(h, Vec2((mn.x + mx.x) * 0.5f, mn.y));
                const Vec2 rp = wiGroupRotScreen(h, mn, mx, s);
                wiStrokeSeg(dev, top, rp, 1.4f * s, gb);
                const float rr = 7.0f * s;
                const Rect rbox(Vec2(rp.x - rr, rp.y - rr), Vec2(rr * 2.0f, rr * 2.0f));
                drawRoundedRect(dev, rbox, Color(1.0f, 1.0f, 1.0f, 0.95f * alpha), rr);
                drawRoundedBorder(dev, rbox, gb, g_uiCtx.borderWidth(), rr);
                wiDrawIconPng(dev, UI_ICON("rotate.png"), rbox, 0.95f * alpha, gb, 0.66f);
            }
        }

        // 多选中的其它块：只画细蓝框（不做手柄，避免和正在调节的那块抢视觉）
        if (st.wiMulti) {
            for (const State::WILayer& L : st.wiLayers) {
                if (!L.visible) continue;                              // 隐藏块不画框
                if (!wiEditIsMulti(st, L.id)) continue;
                if (st.wiGizSel >= 0 && st.wiGizSel < (int)st.wiLayers.size() &&
                    st.wiLayers[(size_t)st.wiGizSel].id == L.id &&
                    !(st.wiMulti && st.wiMultiIds.size() >= 2)) continue;   // 主选中那块另有全手柄（集体编辑时同样画细框）
                Vec2 qw[4];
                wiLayerCornersW(L, qw);
                Vec2 q[4];
                for (int i = 0; i < 4; i++) q[i] = g_sandboxes.worldToScreen(h, qw[i]);
                Color b = currentColors().accent;
                b.a = 0.75f * alpha;
                for (int i = 0; i < 4; i++) wiStrokeSeg(dev, q[i], q[(i + 1) & 3], 1.4f * s, b);
            }
        }

        // 红线（十字/井字）只存在于沙盘内部：主画板与滚轮容器都不画（用户口径 2026-11-30）。
        // 沙盘内部的轴线已由 SandboxSystem 在白底之下统一画（维一实现），这里不再叠第二套。

        g_sandboxes.end(dev, h, alpha);
    }


    wiEditRootChips(dev, page, st, alpha);


    // 工具栏：六锚点（左上返回/设置、左中撤销/取消撤销、左下演示、右上层级、右中图片/文本/交互/模板）
    wiEditToolbar(dev, page, st, alpha);

    wiEditOverlays(dev, win, page, st, alpha);

}

} // namespace modpage
} // namespace ui


