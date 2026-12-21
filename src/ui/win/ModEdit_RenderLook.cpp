// 模组编辑页 · 方块外观标签（tab0 type0）：2×2 分割 = 3D预览 / 贴图属性 / 贴图编辑 / 快捷选择
// （由原 WinHandlers_ModEdit.cpp 的 devEditRender 外观块拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include "core/Text.h"
#include <cstdio>

namespace ui {

namespace moded {

void renderLookBlock(RenderDevice* dev, WindowInstance& win, State& st, ThemeColors& c,
                      float contX, float contY, float contW, float contH, float sc, float pz) {
    // 右侧内容区2×2分割线（仅外观标签需要）
    float topH = contH * st.devBaseEditSplitY_ - 4.0f * sc;
    float bottomH = contH * (1.0f - st.devBaseEditSplitY_) - 4.0f * sc;
    float vsx = contX + contW * st.devBaseEditSplitX_;
    float hsy = contY + topH;
    Color vCol = (st.devBaseEditHoverVSplit_ || st.devBaseEditDragVSplit_) ? c.accent : c.groupBorder;
    Color hCol = (st.devBaseEditHoverHSplit_ || st.devBaseEditDragHSplit_) ? c.accent : c.groupBorder;
    drawRect(dev, Rect(vsx - 1.0f * sc, contY, 2.0f * sc, topH), vCol);
    drawRect(dev, Rect(contX, hsy - 1.0f * sc, contW, 2.0f * sc), hCol);
    // 下排左右分栏线（贴图编辑 | 快捷选择）：可拖，比例为 devBaseEditBotSplitX_
    Color bCol = (st.devBaseEditHoverBotVSplit_ || st.devBaseEditDragBotVSplit_) ? c.accent : c.groupBorder;
    drawRect(dev, Rect(contX + contW * st.devBaseEditBotSplitX_ - 1.0f * sc, hsy + 6.0f * sc,
                       2.0f * sc, bottomH), bCol);
    float regionPad = 8.0f * sc;
    float titleFont = 15.0f;
    float titleH = 20.0f * sc;
    float bottomY = hsy + 6.0f * sc;
    float botLeftW = contW * st.devBaseEditBotSplitX_;
    float botRightW = contW - botLeftW;
    // ===== 3D预览区（左上）：控件栏 + 软件投影立方体 =====
    {
        float pvX = contX + regionPad;
        float pvY = contY + regionPad;
        float pvW = vsx - contX - regionPad * 2.0f;
        float ctrlH = 24.0f * sc;
        float checkSz = 18.0f * sc;
        // 控件栏：旋转复选框 + 标签复选框 + 缩放滑块
        {
            float cx0 = pvX;
            float cy0 = pvY + (ctrlH - checkSz) * 0.5f;
            st.devBaseEditRotCheckRect_ = Rect(cx0, cy0, checkSz, checkSz);
            wctl::drawCheck(dev, st.devBaseEditRotCheckRect_, st.devBaseEditAutoRotate_,
                            st.devBaseEditHoverRotCheck_, 1.0f);
            float tx = cx0 + checkSz + 4.0f * sc;
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"旋转",
                Rect(tx, pvY, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
            cx0 = tx + 32.0f * sc;
            cy0 = pvY + (ctrlH - checkSz) * 0.5f;
            st.devBaseEditLabelCheckRect_ = Rect(cx0, cy0, checkSz, checkSz);
            wctl::drawCheck(dev, st.devBaseEditLabelCheckRect_, st.devBaseEditShowLabels_,
                            st.devBaseEditHoverLabelCheck_, 1.0f);
            tx = cx0 + checkSz + 4.0f * sc;
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"标签",
                Rect(tx, pvY, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
            tx += 32.0f * sc;
            st.devBaseEditZoomSlider_ = Rect(tx, pvY, 100.0f * sc, ctrlH);
            char vb[16];
            snprintf(vb, sizeof(vb), "%d%%", (int)(st.devBaseEditZoom_ * 250.0f + 0.5f));
            wctl::drawSliderValue(dev, st.devBaseEditZoomSlider_,
                st.devBaseEditZoom_, vb,
                st.devBaseEditHoverZoomSlider_ != 0, 1.0f);
        }
        // 3D立方体预览区
        float cubeY = pvY + ctrlH + 6.0f * sc;
        float cubeW = pvW;
        float cubeH = (hsy - contY) - regionPad - ctrlH - 6.0f - regionPad;
        st.devBaseEditPreviewRect_ = Rect(pvX, cubeY, cubeW, cubeH);
        for (int i = 0; i < 6; i++) st.pvFaceOk_[i] = false;   // 本帧重填（不画的时候一律不可点）
        if (cubeW > 0 && cubeH > 0) {
            // 3D 绘制区自己的裁剪：立方体 / 面描边 / 面标签一律不许画出这个矩形。
            // 以前没有裁剪，滑块放大到 200% 或拖大立方体时，线条和贴图会糊到右边
            // 「贴图属性」标题、下边「贴图编辑」标题和分割线上（这就是绘制区域没管住）。
            dev->setScissorRect((int)pvX, (int)cubeY, (int)cubeW + 1, (int)cubeH + 1);
            drawRect(dev, st.devBaseEditPreviewRect_, Color(0.157f, 0.165f, 0.188f, 1.0f));
            // 软件投影立方体（参考 renderAppearanceTab3 L1274-1357）
            float hv = 0.5f;
            float V[8][3] = {{-hv,-hv,-hv},{hv,-hv,-hv},{hv,hv,-hv},{-hv,hv,-hv},
                             {-hv,-hv,hv},{hv,-hv,hv},{hv,hv,hv},{-hv,hv,hv}};
            struct Face { int v[4]; float bright; const char* label; int tex;
                          // 四个顶点各自的贴图坐标（0/1）。口径 = world.cpp kFaces 的
                          // (u,v) 轴：+X/-X → u=+Z v=+Y；+Y/-Y → u=+X v=+Z；+Z/-Z → u=+X v=+Y。
                          // 照这组坐标，同一张图在六面上朝向才一致，也和游戏里贴法一致。
                          float uv[4][2]; };
            Face faces[6] = {
                // 亮度一律 1.0（用户口径：预览不做明暗，看到的就是贴图本身）
                {{4,5,6,7}, 1.00f, u8"前", 2, {{0,0},{1,0},{1,1},{0,1}}},
                {{1,0,3,2}, 1.00f, u8"后", 3, {{1,0},{0,0},{0,1},{1,1}}},
                {{7,6,2,3}, 1.00f, u8"顶", 0, {{0,1},{1,1},{1,0},{0,0}}},
                {{0,1,5,4}, 1.00f, u8"底", 1, {{0,0},{1,0},{1,1},{0,1}}},
                {{0,4,7,3}, 1.00f, u8"左", 4, {{0,0},{1,0},{1,1},{0,1}}},
                {{5,1,2,6}, 1.00f, u8"右", 5, {{1,0},{0,0},{0,1},{1,1}}},
            };
            float yr = st.devBaseEditPreviewYaw_ * 0.01745329f;
            float pr = st.devBaseEditPreviewPitch_ * 0.01745329f;
            float cyR = cosf(yr), syR = sinf(yr), cp = cosf(pr), sp = sinf(pr);
            float cx0 = pvX + cubeW * 0.5f, cy0 = cubeY + cubeH * 0.5f;
            float psc = (cubeW < cubeH ? cubeW : cubeH) * 0.75f * (st.devBaseEditZoom_ * 2.5f);
            float cd = 2.5f;
            struct PV2 { float x, y, z; };
            PV2 pvr[8];
            for (int i = 0; i < 8; i++) {
                // 绕 Y（偏航）→ 绕 X（俯仰）→ 透视
                float x1 =  V[i][0]*cyR + V[i][2]*syR;
                float z1 = -V[i][0]*syR + V[i][2]*cyR;
                float y2 =  V[i][1]*cp + z1*sp;
                float z2 = -V[i][1]*sp + z1*cp;
                // 相机在 +Z 一侧看向原点：前面(+Z) 必须最近，所以用 cd - z2
                // （原来写 cd + z2，等于把相机放到 -Z，看到的是「后面」朝前）
                float zc = cd - z2;
                pvr[i].x = cx0 + x1 / zc * psc;
                // 屏幕 y 向下，这里取负号 = 世界 +Y 朝上。
                // 之前是 +，等于把世界 Y 当成屏幕向下，默认俯仰一进去就是「底朝天」，
                // 只能手动拖回来。
                pvr[i].y = cy0 - y2 / zc * psc;
                pvr[i].z = z2;      // zc = cd - z2 → z2 **越大越近**
            }
            int order[6] = {0,1,2,3,4,5};
            float fz[6];
            for (int f = 0; f < 6; f++)
                fz[f] = (pvr[faces[f].v[0]].z + pvr[faces[f].v[1]].z +
                         pvr[faces[f].v[2]].z + pvr[faces[f].v[3]].z) * 0.25f;
            // 画家算法：先画远的（fz 小），后画近的（fz 大）→ 升序排列。
            for (int i = 0; i < 5; i++)
                for (int j = i+1; j < 6; j++)
                    if (fz[order[i]] > fz[order[j]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
            // 无贴图面用基础色（--@color），不用 UI 主题色
            float baseC[3] = {st.devBaseEditBaseColor_.r, st.devBaseEditBaseColor_.g,
                              st.devBaseEditBaseColor_.b};
            for (int fi = 0; fi < 6; fi++) {
                Face& f = faces[order[fi]];
                Vec2 pts[4];
                for (int k = 0; k < 4; k++) pts[k] = Vec2(pvr[f.v[k]].x, pvr[f.v[k]].y);
                // 画家算法：六个面全部按深度从远到近画（近的后画盖住远的），
                // 不再靠绕向做背面剔除 —— 绕向随投影坐标轴的正负变，剔错一次就整块翻掉。
                st.pvFaceOk_[f.tex] = true;
                st.pvFaceDepth_[f.tex] = fz[order[fi]];   // 越大越近（点面选面取最大）
                for (int k = 0; k < 4; k++) st.pvFacePoly_[f.tex][k] = pts[k];
                float bright = f.bright;
                // 该面有贴图 → 分格贴图（顶点色 × bright 做明暗）；没有贴图 → 落回基本色填充
                bool drewTex = false;
                const content::FacePixels& px = st.faces_.f[f.tex];
                if (px.valid()) {
                    // 草稿态：直接吃内存里的面像素，不读 f<面>.png（没保存就不该有文件）
                    const uint32_t ftex = facePreviewTex(dev, st, f.tex);
                    if (ftex) {
                        int grid = px.res > 16 ? 16 : px.res;
                        if (grid < 1) grid = 1;
                        Vec2 uvc[4];
                        for (int k = 0; k < 4; k++) uvc[k] = Vec2(f.uv[k][0], f.uv[k][1]);
                        // 透视正确：在 3D 里细分再投影（对屏幕四边形做双线性会「内凹」）
                        float P3[4][3];
                        for (int k = 0; k < 4; k++)
                            for (int a = 0; a < 3; a++) P3[k][a] = V[f.v[k]][a];
                        drawFaceTexturedGridPersp(dev, P3, uvc, ftex, grid, bright,
                                                  st.faceRot_[f.tex],
                                                  cyR, syR, cp, sp, cd, cx0, cy0, psc);
                        drewTex = true;
                    }
                }
                if (!drewTex) {
                    Color fc((float)(baseC[0]*bright), (float)(baseC[1]*bright),
                             (float)(baseC[2]*bright), 1.0f);
                    fillPolygon(dev, pts, 4, fc);
                }
                // 当前编辑面 → 强调色描边（点立方体选面后能一眼看出选的是哪一面）
                if (f.tex == st.devBaseEditFaceIdx_)
                    drawPolygonOutline(dev, pts, 4, 2.0f * sc,
                                       Color(c.accent.r, c.accent.g, c.accent.b, 0.95f));
                else
                    drawPolygonOutline(dev, pts, 4, 1.0f, Color(0.700f, 0.740f, 0.800f, 0.35f));
                if (st.devBaseEditShowLabels_) {
                    Vec2 ctr((pts[0].x+pts[1].x+pts[2].x+pts[3].x)*0.25f,
                             (pts[0].y+pts[1].y+pts[2].y+pts[3].y)*0.25f);
                    Rect lr(ctr.x - 20.0f*sc, ctr.y - 10.0f*sc, 40.0f*sc, 20.0f*sc);
                    wctl::drawTextScaled(dev, g_uiCtx.font, f.label, lr,
                        Color(1.0f, 1.0f, 1.0f, 0.85f), 12.0f * pz, 1);
                }
            }
            dev->resetScissorRect();   // 3D 绘制区裁剪到此为止，后面的标题/面板照常画
        }
    }
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"贴图属性",
        Rect(vsx + regionPad, contY + regionPad, contX + contW - vsx - regionPad * 2.0f, titleH),
        c.title, titleFont, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"贴图编辑",
        Rect(contX + regionPad, bottomY + regionPad, botLeftW - regionPad * 2.0f, titleH),
        c.title, titleFont, 0);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"快捷选择",
        Rect(contX + botLeftW + regionPad, bottomY + regionPad, botRightW - regionPad * 2.0f, titleH),
        c.title, titleFont, 0);

    // 右上贴图属性区：RegionSystem 滚轮容器 + DropdownSystem 下拉 + wctl 按钮/滑块
    // UI 框架可交互但不产生本地数据（不写文件/不绑定引擎逻辑）
    static const char* const BLOCK_TYPE_ITEMS[] = {
        u8"自然组", u8"植物组", u8"液体组", u8"光源组", u8"建筑组", u8"固体组", u8"其他组"
    };
    static const int BLOCK_TYPE_COUNT = (int)(sizeof(BLOCK_TYPE_ITEMS) / sizeof(BLOCK_TYPE_ITEMS[0]));
    static const char* const GLOW_MODE_ITEMS[] = {u8"体素光照", u8"圆形光照"};
    static const int GLOW_MODE_COUNT = (int)(sizeof(GLOW_MODE_ITEMS) / sizeof(GLOW_MODE_ITEMS[0]));

    float propX = vsx + regionPad;
    float propY = contY + regionPad + titleH + regionPad;
    float propW = (contX + contW - vsx) - regionPad * 2.0f;
    float propH = topH - regionPad - titleH - regionPad - regionPad;
    RegionRequest propReq;
    propReq.x = propX;
    propReq.y = propY;
    propReq.w = propW;
    propReq.h = propH;
    propReq.id = "dev_base_edit_prop";
    RegionHandle propHandle = g_regions.begin(dev, win, propReq);
    float propContentH = 0.0f;
    if (propHandle.valid) {
        float cx = propHandle.clipX;
        float cy0 = propHandle.clipY - propHandle.scrollY;
        float cy = cy0;
        float cw = propHandle.contentW;
        // ===== 属性区统一网格 =====
        // 所有行共用：标签列 labelW、控件起点 fieldX、控件宽 fieldW；行高/行距全表一致。
        // 三段（基本 / 贴图 / 发光）之间用一条细线 + 小标题隔开，不再靠加宽标签凑对齐。
        const float rowH    = 26.0f * sc;
        const float rowGap  = 8.0f * sc;
        const float labelW  = 62.0f * sc;
        const float fieldX  = cx + labelW + 6.0f * sc;
        const float fieldW  = cw - labelW - 6.0f * sc;
        const float ddW     = 100.0f * sc;
        const float fs13    = 13.0f * pz;
        // 分节线（title 可空）：先画 1px 线，再画 11.5px 小标题
        auto hline = [&](const char* title) {
            drawRect(dev, Rect(cx, cy, cw, 1.0f * sc),
                     Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 80.0f / 255.0f));
            cy += 8.0f * sc;
            if (title) {
                wctl::drawTextScaled(dev, g_uiCtx.font, title,
                    Rect(cx, cy, cw, 16.0f * sc),
                    Color(c.text.r, c.text.g, c.text.b, 150.0f / 255.0f), 11.5f * pz, 0);
                cy += 16.0f * sc + 4.0f * sc;
            }
        };

        // 行1：84×84 等距预览 + 右侧三行（名称 / ID+自动分配 / 类型）
        // 右列三行 24+5=82 ≤ 84，正好和预览齐高，原来那行「名称+ID」不再单独占一整行。
        {
            const float pvSz = 84.0f * sc;
            const float rH   = 24.0f * sc;
            const float rGap = 5.0f * sc;
            const float tagW = 38.0f * sc;
            const float fs12 = 12.5f * pz;

            Rect pvR(cx, cy, pvSz, pvSz);
            drawRect(dev, pvR, Color(0.02f, 0.024f, 0.032f, 0.55f));
            const uint32_t ptx = previewTexture(dev, st);
            if (ptx) {
                const Color wc(1.0f, 1.0f, 1.0f, 1.0f);
                Vertex vv[4] = {
                    {Vec2(pvR.pos.x, pvR.pos.y), Vec2(0, 0), wc},
                    {Vec2(pvR.pos.x + pvR.size.x, pvR.pos.y), Vec2(1, 0), wc},
                    {Vec2(pvR.pos.x + pvR.size.x, pvR.pos.y + pvR.size.y), Vec2(1, 1), wc},
                    {Vec2(pvR.pos.x, pvR.pos.y + pvR.size.y), Vec2(0, 1), wc},
                };
                const uint32_t idx6[6] = {0, 1, 2, 0, 2, 3};
                dev->drawTriangles(vv, 4, idx6, 6, ptx, true);
            } else {
                // 还没有任何贴图 → 基本色块（61 同）
                drawRect(dev, pvR, st.devBaseEditBaseColor_);
            }
            drawRoundedBorder(dev, pvR, Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 1.0f),
                              g_uiCtx.borderWidth(), 4.0f * sc);

            // 2D/3D 两个钮已删除：索引 0/1 留空矩形（命中按 contains 判定，永不命中），
            // 后面的 自动分配=2 / 图标保存=3 / 3D贴图目录=4 编号保持不变。
            st.devBaseEditPropBtns_[0] = Rect(0.0f, 0.0f, 0.0f, 0.0f);
            st.devBaseEditPropBtns_[1] = Rect(0.0f, 0.0f, 0.0f, 0.0f);

            const float rx = cx + pvSz + 10.0f * sc;
            const float rw = cw - pvSz - 10.0f * sc;
            float ry = cy;

            // 名称
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"名称",
                Rect(rx, ry, tagW, rH), c.text, fs12, 0);
            st.devBaseEditNameRect_ = Rect(rx + tagW, ry, rw - tagW, rH);
            {
                TextInputSystem& tis = g_winMgr.textInput();
                bool fn = tis.focused(st.devBaseEditNameEdit_);
                wctl::drawInput(dev, st.devBaseEditNameRect_, st.devBaseEditNameEdit_.buf.c_str(),
                                st.devBaseEditNameEdit_.placeholder.c_str(), fn, fn && tis.caretOn(),
                                kCtlA, 13.0f, fn ? st.devBaseEditNameEdit_.caret : -1);
            }
            ry += rH + rGap;

            // ID + 自动分配（按钮贴右列右边缘）
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"ID",
                Rect(rx, ry, tagW, rH), c.text, fs12, 0);
            const float autoW = 62.0f * sc;
            st.devBaseEditIdRect_ = Rect(rx + tagW, ry, rw - tagW - autoW - 6.0f * sc, rH);
            {
                TextInputSystem& tis = g_winMgr.textInput();
                bool fn = tis.focused(st.devBaseEditIdEdit_);
                wctl::drawInput(dev, st.devBaseEditIdRect_, st.devBaseEditIdEdit_.buf.c_str(),
                                st.devBaseEditIdEdit_.placeholder.c_str(), fn, fn && tis.caretOn(),
                                kCtlA, 13.0f, fn ? st.devBaseEditIdEdit_.caret : -1);
            }
            st.devBaseEditPropBtns_[2] = Rect(rx + rw - autoW, ry, autoW, rH);
            wctl::drawBtn(dev, st.devBaseEditPropBtns_[2], u8"自动分配",
                          st.devBaseEditHoverPropBtn_ == 2, kCtlA, fs12);
            ry += rH + rGap;

            // 类型（下拉铺满右列剩余宽度）
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"类型",
                Rect(rx, ry, tagW, rH), c.text, fs12, 0);
            st.devBaseEditTypeDropdown_ = Rect(rx + tagW, ry, rw - tagW, rH);
            DropdownRequest typeDr;
            typeDr.btnRect = st.devBaseEditTypeDropdown_;
            typeDr.items = BLOCK_TYPE_ITEMS;
            typeDr.itemCount = BLOCK_TYPE_COUNT;
            typeDr.selected = st.devBaseEditBlockType_;
            typeDr.target = &st.devBaseEditBlockType_;
            typeDr.id = "dev_base_edit_type";
            typeDr.font = g_uiCtx.font;
            typeDr.upBound = propY;
            typeDr.downBound = propY + propH;
            g_dropdowns.draw(dev, win, typeDr, kCtlA);

            cy += pvSz + rowGap;
        }

        // 旋转：顶/前/右 三面各一钮，紧贴预览图下面（点一下就能立刻在上一行预览里看到效果）
        // 钮上直接写当前角度，每点一次 +45°（0~315 循环）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"旋转",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        {
            static const int kRotFace[3] = {0, 2, 5};                  // 内容面序：顶/前/右
            static const char* const kRotName[3] = {u8"顶面", u8"前面", u8"右面"};
            const float gap = 5.0f * sc;
            const float btnW3 = (fieldW - gap * 2.0f) / 3.0f;
            for (int i = 0; i < 3; i++) {
                const std::string lb = ui::fmt("%s %d°", kRotName[i],
                                               (st.faceRot_[kRotFace[i]] & 7) * 45);
                st.devBaseEditRotBtns_[i] = Rect(fieldX + i * (btnW3 + gap), cy, btnW3, rowH);
                wctl::drawBtn(dev, st.devBaseEditRotBtns_[i], lb.c_str(),
                              st.devBaseEditHoverRotBtn_ == i, kCtlA, fs13);
            }
        }
        cy += rowH + rowGap;
        hline(nullptr);

        // 行4：介绍输入框（3行高，文本从第一行开始，系统函数绘制背景+文本+光标）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"介绍",
            Rect(cx, cy, labelW, rowH), c.text, 13.0f * pz, 0);
        {
            float descH = rowH * 3.0f + rowGap * 2.0f;
            Rect descR(fieldX, cy, fieldW, descH);
            st.devBaseEditDescRect_ = descR;
            TextInputSystem& tis = g_winMgr.textInput();
            bool fn = tis.focused(st.devBaseEditDescEdit_);
            float rad = c.inputRadius * sc * g_uiCtx.radiusScale();
            drawRoundedRect(dev, descR,
                            Color(c.inputBg.r, c.inputBg.g, c.inputBg.b, kCtlA), rad);   // 介绍多行框：与输入框同一档透明度
            Color bc = fn ? Color(c.accent.r, c.accent.g, c.accent.b, 200.0f / 255.0f)
                          : Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 120.0f / 255.0f);
            drawRoundedBorder(dev, descR, bc, g_uiCtx.borderWidth(), rad);
            Rect textR = wctl::inputTextRect(Rect(descR.pos.x, descR.pos.y, descR.size.x, rowH));
            const char* val = st.devBaseEditDescEdit_.buf.c_str();
            const char* ph = st.devBaseEditDescEdit_.placeholder.c_str();
            if (!val[0] && ph[0]) {
                wctl::drawTextScaled(dev, g_uiCtx.font, ph, textR,
                                     Color(c.text.r, c.text.g, c.text.b, 120.0f / 255.0f), 13.0f * pz, 0);
            } else if (val[0]) {
                wctl::drawTextScaled(dev, g_uiCtx.font, val, textR,
                                     Color(c.inputText.r, c.inputText.g, c.inputText.b, 1.0f), 13.0f * pz, 0);
            }
            if (fn && tis.caretOn()) {
                float tw = wctl::caretXFromByte(g_uiCtx.font, val, st.devBaseEditDescEdit_.caret, 13.0f);
                float cx2 = textR.pos.x + tw + 1.0f * sc;
                float ch = rowH * 0.55f;
                drawRect(dev, Rect(Vec2(cx2, descR.pos.y + (rowH - ch) * 0.5f),
                                   Vec2(1.5f * sc, ch)),
                         Color(c.inputText.r, c.inputText.g, c.inputText.b, 1.0f));
            }
            cy += descH + rowGap;
        }

        // ── 贴图 ──
        hline(u8"贴图");

        // 图标保存 | 3D贴图目录：等分铺满整行
        {
            const float halfW = (fieldW - 6.0f * sc) * 0.5f;
            st.devBaseEditPropBtns_[3] = Rect(cx, cy, halfW, rowH);
            st.devBaseEditPropBtns_[4] = Rect(cx + halfW + 6.0f * sc, cy, halfW, rowH);
        }
        wctl::drawBtn(dev, st.devBaseEditPropBtns_[3], u8"图标保存",
                      st.devBaseEditHoverPropBtn_ == 3, kCtlA, fs13);
        wctl::drawBtn(dev, st.devBaseEditPropBtns_[4], u8"3D贴图目录",
                      st.devBaseEditHoverPropBtn_ == 4, kCtlA, fs13);
        cy += rowH + rowGap;

        // ── 发光 ──
        hline(u8"发光");

        // 透明度滑块（drawSliderValue 显示百分比）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"透明度",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        st.devBaseEditTransSlider_ = Rect(fieldX, cy, fieldW, rowH);
        {
            char vb[16];
            snprintf(vb, sizeof(vb), "%d%%", (int)(st.devBaseEditTransparency_ * 100.0f + 0.5f));
            wctl::drawSliderValue(dev, st.devBaseEditTransSlider_, st.devBaseEditTransparency_, vb,
                                  st.devBaseEditHoverTransSlider_ != 0, 1.0f);
        }
        cy += rowH + rowGap;

        // 发光颜色（正方形颜色块，系统函数绘制）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"发光颜色",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        {
            float cs = 24.0f * sc;
            st.devBaseEditGlowColorBtn_ = Rect(fieldX, cy + (rowH - cs) * 0.5f, cs, cs);
            float rad = 4.0f * sc;
            drawRoundedRect(dev, st.devBaseEditGlowColorBtn_,
                            Color(c.accent.r, c.accent.g, c.accent.b, 1.0f), rad);
            drawRoundedBorder(dev, st.devBaseEditGlowColorBtn_,
                              Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 1.0f),
                              g_uiCtx.borderWidth(), rad);
        }
        cy += rowH + rowGap;

        // 照射半径滑块（显示 0~20.0）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"照射半径",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        st.devBaseEditGlowSliders_[0] = Rect(fieldX, cy, fieldW, rowH);
        {
            char vb[16];
            snprintf(vb, sizeof(vb), "%.1f", st.devBaseEditGlowRange_ * 20.0f);
            wctl::drawSliderValue(dev, st.devBaseEditGlowSliders_[0], st.devBaseEditGlowRange_, vb,
                                  st.devBaseEditHoverGlowSlider_ == 0, 1.0f);
        }
        cy += rowH + rowGap;

        // 远端强度滑块（显示 0~1.0）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"远端强度",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        st.devBaseEditGlowSliders_[1] = Rect(fieldX, cy, fieldW, rowH);
        {
            char vb[16];
            snprintf(vb, sizeof(vb), "%.2f", st.devBaseEditGlowEnd_);
            wctl::drawSliderValue(dev, st.devBaseEditGlowSliders_[1], st.devBaseEditGlowEnd_, vb,
                                  st.devBaseEditHoverGlowSlider_ == 1, 1.0f);
        }
        cy += rowH + rowGap;

        // 曲线弯曲滑块（显示 0.5~3.0）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"曲线弯曲",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        st.devBaseEditGlowSliders_[2] = Rect(fieldX, cy, fieldW, rowH);
        {
            char vb[16];
            snprintf(vb, sizeof(vb), "%.2f", 0.5f + st.devBaseEditGlowCurve_ * 2.5f);
            wctl::drawSliderValue(dev, st.devBaseEditGlowSliders_[2], st.devBaseEditGlowCurve_, vb,
                                  st.devBaseEditHoverGlowSlider_ == 2, 1.0f);
        }
        cy += rowH + rowGap;

        // 淡出延伸滑块（显示 0~4.0）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"淡出延伸",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        st.devBaseEditGlowSliders_[3] = Rect(fieldX, cy, fieldW, rowH);
        {
            char vb[16];
            snprintf(vb, sizeof(vb), "%.2f", st.devBaseEditGlowFade_ * 4.0f);
            wctl::drawSliderValue(dev, st.devBaseEditGlowSliders_[3], st.devBaseEditGlowFade_, vb,
                                  st.devBaseEditHoverGlowSlider_ == 3, 1.0f);
        }
        cy += rowH + rowGap;

        // 是否透光复选框（正方形，垂直居中对齐）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"是否透光",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        {
            float cs = 20.0f * sc;
            st.devBaseEditGlowCheckRects_[0] = Rect(fieldX, cy + (rowH - cs) * 0.5f, cs, cs);
        }
        wctl::drawCheck(dev, st.devBaseEditGlowCheckRects_[0], st.devBaseEditGlowThrough_,
                        st.devBaseEditHoverGlowCheck_ == 0, 1.0f);
        cy += rowH + rowGap;

        // 发光模式下拉
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"发光模式",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        st.devBaseEditGlowDropdown_ = Rect(fieldX, cy, ddW, rowH);
        DropdownRequest glowDr;
        glowDr.btnRect = st.devBaseEditGlowDropdown_;
        glowDr.items = GLOW_MODE_ITEMS;
        glowDr.itemCount = GLOW_MODE_COUNT;
        glowDr.selected = st.devBaseEditGlowMode_;
        glowDr.target = &st.devBaseEditGlowMode_;
        glowDr.id = "dev_base_edit_glow";
        glowDr.font = g_uiCtx.font;

        glowDr.upBound = propY;
        glowDr.downBound = propY + propH;
        g_dropdowns.draw(dev, win, glowDr, kCtlA);
        cy += rowH + rowGap;

        // 手上发光：[√] + 同一行右侧「方式」下拉（原来拆两行，宽度也放不下 6 字标签）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"手上发光",
            Rect(cx, cy, labelW, rowH), c.text, fs13, 0);
        {
            float cs = 20.0f * sc;
            st.devBaseEditGlowCheckRects_[1] = Rect(fieldX, cy + (rowH - cs) * 0.5f, cs, cs);
        }
        wctl::drawCheck(dev, st.devBaseEditGlowCheckRects_[1], st.devBaseEditGlowHandEmit_,
                        st.devBaseEditHoverGlowCheck_ == 1, 1.0f);
        {
            const float wayX = fieldX + 26.0f * sc;
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"方式",
                Rect(wayX, cy, 34.0f * sc, rowH), c.text, fs13, 0);
            st.devBaseEditGlowHandDropdown_ = Rect(wayX + 36.0f * sc, cy,
                                                  fieldX + fieldW - (wayX + 36.0f * sc), rowH);
            DropdownRequest handDr;
            handDr.btnRect = st.devBaseEditGlowHandDropdown_;
            handDr.items = GLOW_MODE_ITEMS;
            handDr.itemCount = GLOW_MODE_COUNT;
            handDr.selected = st.devBaseEditGlowHandMode_;
            handDr.target = &st.devBaseEditGlowHandMode_;
            handDr.id = "dev_base_edit_glow_hand";
            handDr.font = g_uiCtx.font;
            handDr.upBound = propY;
            handDr.downBound = propY + propH;
            g_dropdowns.draw(dev, win, handDr, kCtlA);
        }
        cy += rowH + rowGap;

        // 说明文字（关闭手持发光时世界仍然发光，这句是必要提示）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"关闭后手持不发光，放置到世界仍发光",
            Rect(cx, cy, cw, rowH),
            Color(c.text.r, c.text.g, c.text.b, 150.0f / 255.0f), 11.0f * pz, 0);
        cy += rowH + rowGap;

        propContentH = cy - cy0;
    }
    g_regions.end(dev, propHandle, propContentH);

    // ===== 贴图编辑区（左下）=====
    static const char* const FACE_ITEMS[] = {u8"顶面", u8"底面", u8"前面", u8"后面", u8"左面", u8"右面"};
    static const int FACE_COUNT = 6;
    {
        float teX = contX + regionPad;
        float teY = bottomY + regionPad + titleH + regionPad;
        float teW = botLeftW - regionPad * 2.0f;
        float teH = bottomH - regionPad - titleH - regionPad - regionPad;
        RegionRequest teReq;
        teReq.x = teX; teReq.y = teY; teReq.w = teW; teReq.h = teH;
        teReq.id = "dev_base_edit_tex";
        RegionHandle teHandle = g_regions.begin(dev, win, teReq);
        float teContentH = 0.0f;
        if (teHandle.valid) {
            float cx = teHandle.clipX;
            float cy0 = teHandle.clipY - teHandle.scrollY;
            float cy = cy0;
            float cw = teHandle.contentW;
            float rowH = 28.0f * sc;
            float rowGap = 10.0f * sc;
            float ddW = 100.0f * sc;

            // 基本色 + 面 + 面下拉（同一行，紧凑布局）
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"基本色",
                Rect(cx, cy, 48.0f * sc, rowH), c.text, 13.0f * pz, 0);
            {
                float cs = 24.0f * sc;
                st.devBaseEditBaseColorBtn_ = Rect(cx + 52.0f * sc, cy + (rowH - cs) * 0.5f, cs, cs);
                float rad = 4.0f * sc;
                drawRoundedRect(dev, st.devBaseEditBaseColorBtn_,
                                st.devBaseEditBaseColor_, rad);
                drawRoundedBorder(dev, st.devBaseEditBaseColorBtn_,
                                  Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 1.0f),
                                  g_uiCtx.borderWidth(), rad);
            }
            {
                float fx = cx + 84.0f * sc;
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"面",
                    Rect(fx, cy, 20.0f * sc, rowH), c.text, 13.0f * pz, 0);
                st.devBaseEditFaceDropdown_ = Rect(fx + 24.0f * sc, cy, 90.0f * sc, rowH);
                DropdownRequest faceDr;
                faceDr.btnRect = st.devBaseEditFaceDropdown_;
                faceDr.items = FACE_ITEMS;
                faceDr.itemCount = FACE_COUNT;
                faceDr.selected = st.devBaseEditFaceIdx_;
                faceDr.target = &st.devBaseEditFaceIdx_;
                faceDr.id = "dev_base_edit_face";
                faceDr.font = g_uiCtx.font;

                faceDr.upBound = teY;
                faceDr.downBound = teY + teH;
                g_dropdowns.draw(dev, win, faceDr, kCtlA);
            }
            cy += rowH + rowGap;

            // 左右分栏：左128×128预览区 + 右控件区（紧凑：按钮尽量同行）
            float pvSz = 128.0f * sc;
            float row0Y = cy;
            float btnGap = 4.0f * sc;
            // 左侧预览图 + 下方"已导入 N/6 面"文本（不重叠贴图，居中）
            {
                Rect pvR(cx, cy, pvSz, pvSz);
                drawRoundedRect(dev, pvR, Color(c.inputBg.r, c.inputBg.g, c.inputBg.b, kCtlA), 4.0f * sc);
                drawRoundedBorder(dev, pvR, Color(c.inputBorder.r, c.inputBorder.g, c.inputBorder.b, 1.0f),
                                  g_uiCtx.borderWidth(), 4.0f * sc);
                // 当前面真图（与 61 一致：贴图编辑区显示所选面的实际像素）
                // 草稿态：吃内存里的面像素（还没按保存 → 磁盘上没有这张图）
                const content::FacePixels& pvPx = st.faces_.f[st.devBaseEditFaceIdx_];
                bool pvDrew = false;
                if (pvPx.valid()) {
                    const uint32_t ftex = facePreviewTex(dev, st, st.devBaseEditFaceIdx_);
                    if (ftex) {
                        const Color wc0(1.0f, 1.0f, 1.0f, 1.0f);
                        Vertex vv[4] = {
                            {Vec2(pvR.pos.x, pvR.pos.y), Vec2(0, 0), wc0},
                            {Vec2(pvR.pos.x + pvR.size.x, pvR.pos.y), Vec2(1, 0), wc0},
                            {Vec2(pvR.pos.x + pvR.size.x, pvR.pos.y + pvR.size.y), Vec2(1, 1), wc0},
                            {Vec2(pvR.pos.x, pvR.pos.y + pvR.size.y), Vec2(0, 1), wc0},
                        };
                        const uint32_t idx6[6] = {0, 1, 2, 0, 2, 3};
                        dev->drawTriangles(vv, 4, idx6, 6, ftex, true);
                        pvDrew = true;
                    }
                }
                if (!pvDrew)
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"无贴图", pvR, c.text, 13.0f * pz, 1);
                // 已导入面数在预览图正下方居中
                char cntBuf[48];
                snprintf(cntBuf, sizeof(cntBuf), "已导入 %d/6 面", st.faces_.countValid());
                wctl::drawTextScaled(dev, g_uiCtx.font, cntBuf,
                    Rect(cx, cy + pvSz + 4.0f * sc, pvSz, rowH), c.text, 13.0f * pz, 1);
            }
            // 右侧控件区
            float rcx = cx + pvSz + 8.0f * sc;
            float rcw = cw - pvSz - 8.0f * sc;
            float rcy = cy;

            // 图片存储名 + 导入 + 删除 + 程序重命名 + 打开图片位置（全同一行）
            {
                // 存储名：当前面的落盘文件名（同内容面共用一份，见 getRefFace 口径）
                char nameBuf[96];
                const content::FacePixels& nmPx = st.faces_.f[st.devBaseEditFaceIdx_];
                if (nmPx.valid()) {
                    int ref = content::refFaceOf(st.faces_, st.devBaseEditFaceIdx_);
                    // 存储口径：engine/textures/blocks/<id>/f<ref>.png（分辨率写 faces.txt）
                    snprintf(nameBuf, sizeof(nameBuf), "%s/f%d.png  %dpx",
                             st.facesId_.c_str(), ref < 0 ? 0 : ref, nmPx.res);
                } else {
                    snprintf(nameBuf, sizeof(nameBuf), "存储名:(空)");
                }
                wctl::drawTextScaled(dev, g_uiCtx.font, nameBuf,
                    Rect(rcx, rcy, rcw, rowH), c.text, 13.0f * pz, 0);
            }
            rcy += rowH + rowGap;
            {
                float bx = rcx;
                float btn56 = 56.0f * sc;
                float btn80 = 80.0f * sc;
                float btn96 = 96.0f * sc;
                st.devBaseEditTexBtns_[0] = Rect(bx, rcy, btn56, rowH);
                wctl::drawBtn(dev, st.devBaseEditTexBtns_[0], u8"导入", st.devBaseEditHoverTexBtn_ == 0, kCtlA, 13.0f * pz);
                bx += btn56 + btnGap;
                st.devBaseEditTexBtns_[1] = Rect(bx, rcy, btn56, rowH);
                wctl::drawBtn(dev, st.devBaseEditTexBtns_[1], u8"删除", st.devBaseEditHoverTexBtn_ == 1, kCtlA, 13.0f * pz);
                bx += btn56 + btnGap;
                st.devBaseEditTexBtns_[2] = Rect(bx, rcy, btn80, rowH);
                wctl::drawBtn(dev, st.devBaseEditTexBtns_[2], u8"程序重命名", st.devBaseEditHoverTexBtn_ == 2, kCtlA, 13.0f * pz);
                bx += btn80 + btnGap;
                st.devBaseEditTexBtns_[3] = Rect(bx, rcy, btn96, rowH);
                wctl::drawBtn(dev, st.devBaseEditTexBtns_[3], u8"打开图片位置", st.devBaseEditHoverTexBtn_ == 3, kCtlA, 13.0f * pz);
            }
            rcy += rowH + rowGap;

            // 应用到全部面 + 编辑图片（同一行）
            {
                float btn120 = 120.0f * sc;
                st.devBaseEditTexBtns_[4] = Rect(rcx, rcy, btn120, rowH);
                wctl::drawBtn(dev, st.devBaseEditTexBtns_[4], u8"应用到全部面", st.devBaseEditHoverTexBtn_ == 4, kCtlA, 13.0f * pz);
                st.devBaseEditTexBtns_[5] = Rect(rcx + btn120 + btnGap, rcy, btn120, rowH);
                wctl::drawBtn(dev, st.devBaseEditTexBtns_[5], u8"编辑图片", st.devBaseEditHoverTexBtn_ == 5, kCtlA, 13.0f * pz);
            }
            rcy += rowH + rowGap;

            // 取左右分栏较大高度（左侧=预览+文本行）
            {
                float leftH = pvSz + 4.0f * sc + rowH;
                float rightH = rcy - row0Y;
                cy = row0Y + (leftH > rightH ? leftH : rightH) + rowGap;
            }

            teContentH = cy - cy0;
        }
        g_regions.end(dev, teHandle, teContentH);
    }

    // ===== 快捷选择区（右下）=====

    {
        float qsX = contX + botLeftW + regionPad;
        float qsY = bottomY + regionPad + titleH + regionPad;
        float qsW = botRightW - regionPad * 2.0f;
        float qsH = bottomH - regionPad - titleH - regionPad - regionPad;
        RegionRequest qsReq;
        qsReq.x = qsX; qsReq.y = qsY; qsReq.w = qsW; qsReq.h = qsH;
        qsReq.id = "dev_base_edit_quick";
        RegionHandle qsHandle = g_regions.begin(dev, win, qsReq);
        float qsContentH = 0.0f;
        // 命中用可视区：每次重建前先清，region 不生效时不会留下上一帧的幽灵矩形
        st.quickThumbRects_.clear();
        st.quickImportBtns_.clear();
        st.quickViewRect_ = Rect();
        if (qsHandle.valid) {
            st.quickViewRect_ = Rect(qsHandle.clipX, qsHandle.clipY, qsHandle.clipW, qsHandle.clipH);
            float cx = qsHandle.clipX;
            float cy0 = qsHandle.clipY - qsHandle.scrollY;
            float cy = cy0;
            float cw = qsHandle.contentW;
            float rowH = 28.0f * sc;
            float rowGap = 8.0f * sc;

            // 首次进入 / 目录变更 → 扫一遍（61 scanQuickTexDir 同义）
            if (st.quickScanPending_) scanQuickTex(st);
            if (st.quickDirAbs_.empty()) st.quickDirAbs_ = quickDefaultDir();

            // 行1：项目目录 + 打开文件夹（打开后变「返回」），各占一半栏宽
            // （「显示多少张」下拉已按用户要求删除，列表一律显示全部）
            const float gapX = 6.0f * sc;
            float bW = (cw - gapX) * 0.5f;
            if (bW > 96.0f * sc) bW = 96.0f * sc;
            st.devBaseEditQuickBtns_[0] = Rect(cx, cy, bW, rowH);
            wctl::drawBtn(dev, st.devBaseEditQuickBtns_[0], u8"素材库", st.devBaseEditHoverQuickBtn_ == 0, kCtlA, 13.0f * pz);
            st.devBaseEditQuickBtns_[1] = Rect(cx + bW + gapX, cy, bW, rowH);
            wctl::drawBtn(dev, st.devBaseEditQuickBtns_[1], st.quickCustomDir_ ? u8"返回" : u8"打开文件夹",
                          st.devBaseEditHoverQuickBtn_ == 1, kCtlA, 13.0f * pz);
            cy += rowH + rowGap;

            // 分隔线 + 列表（内嵌浏览器：缩略图 / 导入到当前面 / 文件名）
            drawRect(dev, Rect(cx, cy, cw, 1.0f * sc), c.groupBorder);
            cy += 8.0f * sc;

            // 回填列表几何：格子网格，点哪格直接按 quickThumbRects_[i] 命中（不依赖 hover）
            st.quickListTopY_ = cy + 2.0f * sc;
            const int count = (int)st.quickNames_.size();
            if (count == 0) st.quickListPitch_ = 0.0f;

            // 只画图、不画文件名/按钮：按宽度自动排满列数，格子保持正方形 —— 排得密才好挑。
            // 列数随右栏宽度变（拖中间分栏条会重排），最小格 48。
            const float tileGap = 4.0f * sc;
            const float minTile = 48.0f * sc;
            int cols = 1;
            if (count > 0) {
                cols = (int)((cw + tileGap) / (minTile + tileGap));
                if (cols < 1) cols = 1;
                float tileSz = (cw - tileGap * (float)(cols - 1)) / (float)cols;
                st.quickListPitch_ = tileSz + tileGap;
                for (int i = 0; i < count && i < (int)st.quickPaths_.size(); i++) {
                    const int col = i % cols;
                    const int row = i / cols;
                    const float cellX = cx + (float)col * (tileSz + tileGap);
                    const float cellY = cy + (float)row * (tileSz + tileGap);
                    Rect th(cellX, cellY, tileSz, tileSz);
                    // 命中矩形用「整格」（含右侧/下方那 4px 间隙）：
                    // 只按图本身判的话，贴着边点或点在缝里就算不中 —— 「经常没选上」就是这个。
                    st.quickThumbRects_.push_back(Rect(cellX, cellY, tileSz + tileGap, tileSz + tileGap));
                    drawRect(dev, th, Color(0.05f, 0.052f, 0.06f, 0.70f));
                    const ImageTex& im = g_images.load(dev, st.quickPaths_[i].c_str(), 64);
                    if (im.ok()) g_images.draw(dev, im, th, 1.0f);   // 图铺满格子，不留内边距
                    const bool hovTh = (st.quickHoverImport_ == i);
                    drawRoundedBorder(dev, th,
                        hovTh ? Color(c.accent.r, c.accent.g, c.accent.b, 1.0f)
                              : Color(0.55f, 0.58f, 0.62f, 0.45f),
                        hovTh ? 2.0f * sc : 1.0f * sc, 2.0f * sc);
                }
                const int rows = (count + cols - 1) / cols;
                cy += (float)rows * st.quickListPitch_;
            }
            if (count == 0) {
                char emptyBuf[512];
                snprintf(emptyBuf, sizeof(emptyBuf), "无贴图文件 (%s)", st.quickDirAbs_.c_str());
                wctl::drawTextScaled(dev, g_uiCtx.font, emptyBuf,
                    Rect(cx, cy, cw, rowH), c.text, 12.0f * pz, 0);
                cy += rowH;
            }

            qsContentH = cy - cy0;
        }
        g_regions.end(dev, qsHandle, qsContentH);
    }
}

}  // namespace moded

}  // namespace ui