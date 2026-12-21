// 模组编辑页 · 道具/3D方块外观标签（tab0 type>=1）：
// 2×2 分割 = 3D预览 / 图标属性 / UV查看+编辑修改 / 快捷选择
// （由原 WinHandlers_ModEdit.cpp 的 devEditRender 外观块拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include <cstdio>

namespace ui {

namespace moded {

void renderItemLook(RenderDevice* dev, WindowInstance& win, State& st, ThemeColors& c,
                    float contX, float contY, float contW, float contH, float sc, float pz) {
    float topH = contH * st.devBaseEditSplitY_ - 4.0f * sc;
    float bottomH = contH * (1.0f - st.devBaseEditSplitY_) - 4.0f * sc;
    float vsx = contX + contW * st.devBaseEditSplitX_;
    float hsy = contY + topH;
    Color vCol = (st.devBaseEditHoverVSplit_ || st.devBaseEditDragVSplit_) ? c.accent : c.groupBorder;
    Color hCol = (st.devBaseEditHoverHSplit_ || st.devBaseEditDragHSplit_) ? c.accent : c.groupBorder;
    drawRect(dev, Rect(vsx - 1.0f * sc, contY, 2.0f * sc, topH), vCol);
    drawRect(dev, Rect(contX, hsy - 1.0f * sc, contW, 2.0f * sc), hCol);
    drawRect(dev, Rect(contX + contW * 0.75f - 1.0f * sc, hsy + 6.0f * sc, 2.0f * sc, bottomH), c.groupBorder);
    float regionPad = 8.0f * sc;
    float titleFont = 15.0f;
    float titleH = 20.0f * sc;
    float bottomY = hsy + 6.0f * sc;
    float botLeftW = contW * 0.75f;
    float botRightW = contW - botLeftW;

    // ===== 3D预览区（左上）：旋转/标签/线框 + 缩放滑块 + 渲染下拉 + FOV滑块 + 立方体 =====
    {
        RegionRequest pvReq;
        pvReq.x = contX; pvReq.y = contY;
        pvReq.w = vsx - contX; pvReq.h = hsy - contY;
        pvReq.tabId = 0; pvReq.id = "item_preview_3d";
        RegionHandle pvRegion = g_regions.begin(dev, win, pvReq);
        float pvX = pvRegion.clipX + regionPad;
        float pvY = pvRegion.clipY - pvRegion.scrollY + regionPad;
        float pvW = vsx - contX - regionPad * 2.0f;
        float ctrlH = 24.0f * sc;
        float checkSz = 18.0f * sc;
        // 第1行：旋转/标签/线框复选框 + 缩放滑块
        float cx0 = pvX;
        float cy0 = pvY + (ctrlH - checkSz) * 0.5f;
        st.devBaseEditRotCheckRect_ = Rect(cx0, cy0, checkSz, checkSz);
        wctl::drawCheck(dev, st.devBaseEditRotCheckRect_, st.devBaseEditAutoRotate_, st.devBaseEditHoverRotCheck_, kCtlA);
        float tx = cx0 + checkSz + 4.0f * sc;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"旋转", Rect(tx, pvY, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
        cx0 = tx + 32.0f * sc;
        cy0 = pvY + (ctrlH - checkSz) * 0.5f;
        st.devBaseEditLabelCheckRect_ = Rect(cx0, cy0, checkSz, checkSz);
        wctl::drawCheck(dev, st.devBaseEditLabelCheckRect_, st.devBaseEditShowLabels_, st.devBaseEditHoverLabelCheck_, kCtlA);
        tx = cx0 + checkSz + 4.0f * sc;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"标签", Rect(tx, pvY, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
        tx += 32.0f * sc;
        cy0 = pvY + (ctrlH - checkSz) * 0.5f;
        st.itemEditWireCheckRect_ = Rect(tx, cy0, checkSz, checkSz);
        wctl::drawCheck(dev, st.itemEditWireCheckRect_, st.itemEditShowWireframe_, st.itemEditHoverWireCheck_, kCtlA);
        tx += checkSz + 4.0f * sc;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"线框", Rect(tx, pvY, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
        tx += 32.0f * sc;
        st.devBaseEditZoomSlider_ = Rect(tx, pvY, 80.0f * sc, ctrlH);
        char vb[16];
        snprintf(vb, sizeof(vb), "%.1f", 0.1f + st.itemEditZoom_ * 24.9f);
        wctl::drawSliderValue(dev, st.devBaseEditZoomSlider_, st.itemEditZoom_, vb, st.devBaseEditHoverZoomSlider_ != 0, kCtlA);
        // 第2行：渲染下拉 + FOV滑块
        float pvY2 = pvY + ctrlH + 4.0f * sc;
        tx = pvX;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"渲染", Rect(tx, pvY2, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
        tx += 32.0f * sc;
        st.itemEditRenderDropdown_ = Rect(tx, pvY2, 90.0f * sc, ctrlH);
        static const char* renderItems[] = {u8"默认渲染", u8"模拟"};
        DropdownRequest renderDr;
        renderDr.btnRect = st.itemEditRenderDropdown_;
        renderDr.items = renderItems; renderDr.itemCount = 2;
        renderDr.selected = st.itemEditRenderMode_;
        renderDr.target = &st.itemEditRenderMode_;
        renderDr.id = "item_render_mode"; renderDr.font = g_uiCtx.font;

        renderDr.upBound = contY; renderDr.downBound = contY + contH;
        g_dropdowns.draw(dev, win, renderDr, kCtlA);
        tx += 98.0f * sc;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"FOV", Rect(tx, pvY2, 28.0f * sc, ctrlH), c.text, 13.0f * pz, 0);
        tx += 32.0f * sc;
        st.itemEditFovSlider_ = Rect(tx, pvY2, 60.0f * sc, ctrlH);
        snprintf(vb, sizeof(vb), "%.0f", 10.0f + st.itemEditFov_ * 110.0f);
        wctl::drawSliderValue(dev, st.itemEditFovSlider_, st.itemEditFov_, vb, st.itemEditHoverFovSlider_ != 0, kCtlA);
        // 3D立方体预览区
        float cubeY = pvY2 + ctrlH + 6.0f * sc;
        float cubeW = pvW;
        float cubeH = (hsy - contY) - regionPad - (cubeY - pvY) - regionPad;
        st.devBaseEditPreviewRect_ = Rect(pvX, cubeY, cubeW, cubeH);
        if (cubeW > 0 && cubeH > 0) {
            // 预览底：61 道具页是深灰 (40,42,48) 不透明
            drawRect(dev, st.devBaseEditPreviewRect_, Color(40.f / 255.f, 42.f / 255.f, 48.f / 255.f, 1.0f));
            // 厚度/凹凸变了 → 重建体素（指纹比对，没变不重建）
            if (st.itemModelKind_ == 2) itemModelRebuild(st, false);
            if (st.itemModelKind_ == 1 && st.itemGlb_.valid()) {
                // ===== glb 预览（临时扩展补丁：UI 侧软件光栅化，不进内核）=====
                itemGlbEnsureTexture(dev, st, cubeW, cubeH);
                itemGlbDraw(dev, st, st.devBaseEditPreviewRect_);
                char mb[160];
                snprintf(mb, sizeof(mb), "glb %d 三角形  网格 %d", (int)st.itemGlb_.tris.size(), st.itemGlb_.meshCount);
                wctl::drawTextScaled(dev, g_uiCtx.font, mb,
                    Rect(pvX + 4.0f * sc, cubeY + cubeH - 18.0f * sc, cubeW - 8.0f * sc, 16.0f * sc),
                    Color(c.text.r, c.text.g, c.text.b, 0.75f), 11.0f * pz, 0);
            } else if (st.itemModelKind_ == 2 && st.itemModel_.valid()) {
                // ===== 61 体素模型预览（自由预览 / 模拟手持两种投影）=====
                content::ItemViewParams ivp;
                ivp.view = st.devBaseEditPreviewRect_;
                ivp.lighting = true;
                ivp.wireframe = st.itemEditShowWireframe_;
                if (st.itemEditRenderMode_ == 1) {
                    ivp.simulate = true;
                    ivp.yawDeg = st.itemEditRotY_;      // 61 模拟模式 yaw = handRotY
                    ivp.pitchDeg = st.itemEditRotX_;    // pitch = handRotX
                    ivp.rollDeg = st.itemEditRotZ_;
                    ivp.scale = st.itemEditScale_;
                    ivp.fovDeg = st.itemEditFov_;
                    ivp.offX = st.itemEditOffX_;
                    ivp.offY = st.itemEditOffY_;
                    ivp.offZ = st.itemEditOffZ_;
                } else {
                    ivp.yawDeg = st.devBaseEditPreviewYaw_;
                    ivp.pitchDeg = st.devBaseEditPreviewPitch_;
                    ivp.zoomSize = 0.1f + st.itemEditZoom_ * 24.9f;
                }
                content::drawItemModel(dev, st.itemModel_, ivp);
                // 模型信息（体素数 / 面数 / 源图尺寸）
                char mb[160];
                snprintf(mb, sizeof(mb), "体素 %d  面 %d  %dx%d",
                         st.itemModel_.voxelCount, (int)st.itemModel_.faces.size(),
                         st.itemModel_.srcW, st.itemModel_.srcH);
                wctl::drawTextScaled(dev, g_uiCtx.font, mb,
                    Rect(pvX + 4.0f * sc, cubeY + cubeH - 18.0f * sc, cubeW - 8.0f * sc, 16.0f * sc),
                    Color(c.text.r, c.text.g, c.text.b, 0.75f), 11.0f * pz, 0);
            } else {
            drawRect(dev, st.devBaseEditPreviewRect_, Color(0.000f, 0.000f, 0.000f, 0.10f));
            float hv = 0.5f;
            float V[8][3] = {{-hv,-hv,-hv},{hv,-hv,-hv},{hv,hv,-hv},{-hv,hv,-hv},
                             {-hv,-hv,hv},{hv,-hv,hv},{hv,hv,hv},{-hv,hv,hv}};
            struct Face { int v[4]; float bright; const char* label; };
            Face faces[6] = {
                {{4,5,6,7}, 0.85f, u8"前"}, {{1,0,3,2}, 0.55f, u8"后"},
                {{7,6,2,3}, 1.00f, u8"顶"}, {{0,1,5,4}, 0.40f, u8"底"},
                {{0,4,7,3}, 0.65f, u8"左"}, {{5,1,2,6}, 0.75f, u8"右"},
            };
            float yr = st.devBaseEditPreviewYaw_ * 0.01745329f;
            float pr = st.devBaseEditPreviewPitch_ * 0.01745329f;
            float cyR = cosf(yr), syR = sinf(yr), cp = cosf(pr), sp = sinf(pr);
            float ccx0 = pvX + cubeW * 0.5f, ccy0 = cubeY + cubeH * 0.5f;
            float psc = (cubeW < cubeH ? cubeW : cubeH) * 0.75f * (0.1f + st.itemEditZoom_ * 24.9f) / 4.0f;
            float cd = 2.5f;
            struct PV2 { float x, y, z; };
            PV2 pvr[8];
            for (int i = 0; i < 8; i++) {
                float x1 = V[i][0]*cyR + V[i][2]*syR;
                float z1 = -V[i][0]*syR + V[i][2]*cyR;
                float y2 = V[i][1]*cp - z1*sp;
                float z2 = V[i][1]*sp + z1*cp;
                float zc = z2 + cd;
                pvr[i].x = ccx0 + x1 / zc * psc;
                pvr[i].y = ccy0 + y2 / zc * psc;
                pvr[i].z = z2;
            }
            int order[6] = {0,1,2,3,4,5};
            float fz[6];
            for (int f = 0; f < 6; f++)
                fz[f] = (pvr[faces[f].v[0]].z + pvr[faces[f].v[1]].z +
                         pvr[faces[f].v[2]].z + pvr[faces[f].v[3]].z) * 0.25f;
            for (int i = 0; i < 5; i++)
                for (int j = i+1; j < 6; j++)
                    if (fz[order[i]] > fz[order[j]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
            float baseC[3] = {st.itemEditIconColor_.r, st.itemEditIconColor_.g, st.itemEditIconColor_.b};
            for (int fi = 0; fi < 6; fi++) {
                Face& f = faces[order[fi]];
                Vec2 pts[4];
                for (int k = 0; k < 4; k++) pts[k] = Vec2(pvr[f.v[k]].x, pvr[f.v[k]].y);
                float cr = (pts[1].x-pts[0].x)*(pts[2].y-pts[0].y) -
                           (pts[1].y-pts[0].y)*(pts[2].x-pts[0].x);
                if (cr > 0) continue;
                float bright = f.bright;
                Color fc((float)(baseC[0]*bright), (float)(baseC[1]*bright),
                         (float)(baseC[2]*bright), 1.0f);
                fillPolygon(dev, pts, 4, fc);
                if (st.itemEditShowWireframe_)
                    drawPolygonOutline(dev, pts, 4, 1.0f, Color(0.700f, 0.740f, 0.800f, 0.35f));
                if (st.devBaseEditShowLabels_) {
                    Vec2 ctr((pts[0].x+pts[1].x+pts[2].x+pts[3].x)*0.25f,
                             (pts[0].y+pts[1].y+pts[2].y+pts[3].y)*0.25f);
                    Rect lr(ctr.x - 20.0f*sc, ctr.y - 10.0f*sc, 40.0f*sc, 20.0f*sc);
                    wctl::drawTextScaled(dev, g_uiCtx.font, f.label, lr,
                        Color(1.0f, 1.0f, 1.0f, 0.85f), 12.0f * pz, 1);
                }
            }
            }   // end else（无体素 → 纯色立方体）
        }
        g_regions.end(dev, pvRegion, pvRegion.clipH);
    }
    // ===== 图标/属性区（右上）=====
    {
        RegionRequest rpReq;
        rpReq.x = vsx; rpReq.y = contY;
        rpReq.w = contX + contW - vsx; rpReq.h = hsy - contY;
        rpReq.tabId = 0; rpReq.id = "item_props";
        RegionHandle rpRegion = g_regions.begin(dev, win, rpReq);
        float rpX = rpRegion.clipX + regionPad;
        float rpY = rpRegion.clipY - rpRegion.scrollY + regionPad;
        float rpW = contX + contW - vsx - regionPad * 2.0f;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"图标/属性",
            Rect(rpX, rpY, rpW, titleH), c.title, titleFont, 0);
        rpY += titleH + 4.0f * sc;
        drawRect(dev, Rect(rpX, rpY, rpW, 1.0f * sc), c.groupBorder);
        rpY += 8.0f * sc;
        // 80×80图标 + 导入按钮
        float iconSz = 80.0f * sc;
        st.itemEditIconRect_ = Rect(rpX, rpY, iconSz, iconSz);
        drawRoundedRect(dev, st.itemEditIconRect_, st.itemEditIconColor_, 4.0f * sc);
        // 已保存的图标 png（61 saveItemIcon → 128×128）优先显示
        if (!st.editId_.empty()) {
            const std::string iconRel = (st.editKind_ == 2 ? "engine/icons/3dblocks/" : "engine/icons/items/")
                                      + st.editId_ + ".png";
            const ImageTex& im = g_images.load(dev, iconRel.c_str(), 96);
            if (im.ok())
                g_images.draw(dev, im, Rect(st.itemEditIconRect_.pos.x + 4.0f * sc,
                                            st.itemEditIconRect_.pos.y + 4.0f * sc,
                                            st.itemEditIconRect_.size.x - 8.0f * sc,
                                            st.itemEditIconRect_.size.y - 8.0f * sc), 1.0f);
        }
        drawRoundedBorder(dev, st.itemEditIconRect_, c.listBorder, 1.0f * sc, 4.0f * sc);
        st.itemEditIconImportBtn_ = Rect(rpX + iconSz + 8.0f * sc, rpY + (iconSz - 28.0f * sc) * 0.5f, 80.0f * sc, 28.0f * sc);
        wctl::drawBtn(dev, st.itemEditIconImportBtn_, u8"导入", st.itemEditHoverIconImport_, kCtlA, 13.0f * pz);
        rpY += iconSz + 8.0f * sc;
        // 名称 + ID + 自动分配
        float rowH = 28.0f * sc;
        float labelW = 36.0f * sc;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"名称", Rect(rpX, rpY, labelW, rowH), c.text, 13.0f * pz, 0);
        st.itemEditNameRect_ = Rect(rpX + labelW, rpY, 120.0f * sc, rowH);
        {
            TextInputSystem& tis = g_winMgr.textInput();
            bool fn = tis.focused(st.itemEditName_);
            wctl::drawInput(dev, st.itemEditNameRect_, st.itemEditName_.buf.c_str(),
                            st.itemEditName_.placeholder.c_str(), fn, fn && tis.caretOn(),
                            kCtlA, 13.0f, fn ? st.itemEditName_.caret : -1);
        }
        float idX = st.itemEditNameRect_.pos.x + st.itemEditNameRect_.size.x + 8.0f * sc;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"ID", Rect(idX, rpY, 20.0f * sc, rowH), c.text, 13.0f * pz, 0);
        st.itemEditIdRect_ = Rect(idX + 24.0f * sc, rpY, 80.0f * sc, rowH);
        {
            TextInputSystem& tis = g_winMgr.textInput();
            bool fn = tis.focused(st.itemEditId_);
            wctl::drawInput(dev, st.itemEditIdRect_, st.itemEditId_.buf.c_str(),
                            st.itemEditId_.placeholder.c_str(), fn, fn && tis.caretOn(),
                            kCtlA, 13.0f, fn ? st.itemEditId_.caret : -1);
        }
        float autoX = st.itemEditIdRect_.pos.x + st.itemEditIdRect_.size.x + 8.0f * sc;
        st.itemEditAutoAssignBtn_ = Rect(autoX, rpY, 72.0f * sc, rowH);
        wctl::drawBtn(dev, st.itemEditAutoAssignBtn_, u8"自动分配", st.itemEditHoverAutoAssign_, kCtlA, 13.0f * pz);
        rpY += rowH + 8.0f * sc;
        // 介绍（多行输入框）
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"介绍", Rect(rpX, rpY, labelW, rowH), c.text, 13.0f * pz, 0);
        st.itemEditDescRect_ = Rect(rpX + labelW, rpY, rpW - labelW, 60.0f * sc);
        {
            TextInputSystem& tis = g_winMgr.textInput();
            bool fn = tis.focused(st.itemEditDesc_);
            wctl::drawInput(dev, st.itemEditDescRect_, st.itemEditDesc_.buf.c_str(),
                            st.itemEditDesc_.placeholder.c_str(), fn, fn && tis.caretOn(),
                            kCtlA, 13.0f, fn ? st.itemEditDesc_.caret : -1);
        }
        g_regions.end(dev, rpRegion, rpRegion.clipH);
    }
    // ===== UV查看 + 编辑/修改（左下，左右拆分）=====
    {
        float teW = botLeftW - 6.0f * sc;
        float uvW = teW * st.itemEditUvSplit_ - 3.0f * sc;
        float editW = teW * (1.0f - st.itemEditUvSplit_) - 3.0f * sc;
        // UV查看（左）
        {
            RegionRequest req;
            req.x = contX + regionPad; req.y = bottomY + regionPad;
            req.w = uvW - regionPad * 2.0f; req.h = bottomH - regionPad * 2.0f;
            req.tabId = 0; req.id = "item_uv_view";
            RegionHandle h = g_regions.begin(dev, win, req);
            float cy = h.clipY - h.scrollY;
            float cw2 = h.contentW;
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"UV查看",
                Rect(h.clipX, cy, cw2, titleH), c.title, titleFont, 0);
            cy += titleH + 4.0f * sc;
            drawRect(dev, Rect(h.clipX, cy, cw2, 1.0f * sc), c.groupBorder);
            cy += 8.0f * sc;
            {
                // 61：glb 才画 UV；体素模型没有 UV。这里如实显示当前模型状态
                char lb[256];
                if (st.itemModelKind_ == 2 && st.itemModel_.valid()) {
                    snprintf(lb, sizeof(lb), "图片转体素：%dx%d 网格", st.itemModel_.srcW, st.itemModel_.srcH);
                    wctl::drawTextScaled(dev, g_uiCtx.font, lb,
                        Rect(h.clipX, cy, cw2, 20.0f * sc), c.text, 13.0f * pz, 0);
                    cy += 22.0f * sc;
                    snprintf(lb, sizeof(lb), "体素 %d / 面 %d（无 UV 布局）",
                             st.itemModel_.voxelCount, (int)st.itemModel_.faces.size());
                    wctl::drawTextScaled(dev, g_uiCtx.font, lb,
                        Rect(h.clipX, cy, cw2, 20.0f * sc), c.text, 12.0f * pz, 0);
                    cy += 22.0f * sc;
                } else if (st.itemModelKind_ == 1) {
                    snprintf(lb, sizeof(lb), "glb：%s", st.itemModelName_.c_str());
                    wctl::drawTextScaled(dev, g_uiCtx.font, lb,
                        Rect(h.clipX, cy, cw2, 20.0f * sc), c.text, 12.0f * pz, 0);
                    cy += 22.0f * sc;
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"临时预览已接入（UV 布局待内核）",
                        Rect(h.clipX, cy, cw2, 20.0f * sc), c.text, 12.0f * pz, 0);
                    cy += 22.0f * sc;
                } else {
                    wctl::drawTextScaled(dev, g_uiCtx.font, u8"请先导入glb模型",
                        Rect(h.clipX, cy, cw2, 20.0f * sc), c.text, 13.0f * pz, 0);
                    cy += 22.0f * sc;
                }
                if (!st.itemModelSrcRel_.empty()) {
                    snprintf(lb, sizeof(lb), "源图：%s", st.itemModelSrcRel_.c_str());
                    wctl::drawTextScaled(dev, g_uiCtx.font, lb,
                        Rect(h.clipX, cy, cw2, 20.0f * sc), c.text, 11.0f * pz, 0);
                    cy += 20.0f * sc;
                }
            }
            g_regions.end(dev, h, cy - (h.clipY - h.scrollY));
        }
        // UV/编辑 分割条
        st.itemEditUvSplitRect_ = Rect(contX + uvW + regionPad, bottomY, 6.0f * sc, bottomH);
        Color uvCol = (st.itemEditHoverUvSplit_ || st.itemEditDragUvSplit_) ? c.accent : c.groupBorder;
        drawRect(dev, Rect(st.itemEditUvSplitRect_.pos.x + 2.0f * sc, bottomY, 2.0f * sc, bottomH), uvCol);
        // 编辑/修改（右）
        {
            float edX = contX + uvW + 6.0f * sc + regionPad;
            float edY = bottomY + regionPad;
            float edW = editW - regionPad * 2.0f;
            wctl::drawTextScaled(dev, g_uiCtx.font, u8"编辑/修改",
                Rect(edX, edY, edW, titleH), c.title, titleFont, 0);
            edY += titleH + 4.0f * sc;
            drawRect(dev, Rect(edX, edY, edW, 1.0f * sc), c.groupBorder);
            edY += 8.0f * sc;
            float rowH = 26.0f * sc;
            float rowGap = 6.0f * sc;
            float labelW = 40.0f * sc;
            float gap = 6.0f * sc;
            float ctrlW = (edW - labelW * 3 - gap * 5) / 3.0f;
            if (ctrlW < 40.0f * sc) ctrlW = 40.0f * sc;
            TextInputSystem& tis = g_winMgr.textInput();
            // 第1行：存储名 + 导入/更改 + 导入图片转换
            {
                char nm[256];
                const std::string shown = st.itemModelName_.empty() ? std::string(u8"(空)") : st.itemModelName_;
                snprintf(nm, sizeof(nm), "存储名:%s", shown.c_str());
                wctl::drawTextScaled(dev, g_uiCtx.font, nm,
                    Rect(edX, edY, edW * 0.25f, rowH), c.text, 11.0f * pz, 2);
            }
            float btnX = edX + edW * 0.25f + gap;
            st.itemEditImportBtn_ = Rect(btnX, edY, 70.0f * sc, rowH);
            wctl::drawBtn(dev, st.itemEditImportBtn_, u8"导入/更改", st.itemEditHoverImport_, kCtlA, 12.0f * pz);
            btnX += 74.0f * sc;
            st.itemEditImportImgBtn_ = Rect(btnX, edY, 90.0f * sc, rowH);
            wctl::drawBtn(dev, st.itemEditImportImgBtn_, u8"导入图片转换", st.itemEditHoverImportImg_, kCtlA, 12.0f * pz);
            btnX += 94.0f * sc;
            st.itemEditStoreDirBtn_ = Rect(btnX, edY, 80.0f * sc, rowH);
            wctl::drawBtn(dev, st.itemEditStoreDirBtn_, u8"3d存储目录", st.itemEditHoverStoreDir_, kCtlA, 12.0f * pz);
            edY += rowH + rowGap;
            // 第2行：x旋转 | z旋转 | y旋转（滑块）
            static const char* rotLabels[] = {u8"x旋转", u8"z旋转", u8"y旋转"};
            float* rotVals[] = {&st.itemEditRotX_, &st.itemEditRotZ_, &st.itemEditRotY_};
            for (int i = 0; i < 3; i++) {
                float cx = edX + i * (labelW + ctrlW + gap * 2);
                wctl::drawTextScaled(dev, g_uiCtx.font, rotLabels[i],
                    Rect(cx, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditRotSliders_[i] = Rect(cx + labelW + gap, edY, ctrlW, rowH);
                char vb[16]; snprintf(vb, sizeof(vb), "%.0f", *rotVals[i]);
                wctl::drawSliderValue(dev, st.itemEditRotSliders_[i], *rotVals[i] / 360.0f, vb,
                                      st.itemEditHoverRotSlider_ == i, 1.0f);
            }
            edY += rowH + rowGap;
            // 第3行：x偏移 | z偏移 | y偏移（输入框）
            static const char* offLabels[] = {u8"x偏移", u8"z偏移", u8"y偏移"};
            EditText* offEdits[] = {&st.itemEditOffXEdit_, &st.itemEditOffZEdit_, &st.itemEditOffYEdit_};
            float* offVals[] = {&st.itemEditOffX_, &st.itemEditOffZ_, &st.itemEditOffY_};
            for (int i = 0; i < 3; i++) {
                float cx = edX + i * (labelW + ctrlW + gap * 2);
                wctl::drawTextScaled(dev, g_uiCtx.font, offLabels[i],
                    Rect(cx, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditOffInputs_[i] = Rect(cx + labelW + gap, edY, ctrlW, rowH);
                bool fn = tis.focused(*offEdits[i]);
                if (!fn) { char b[16]; snprintf(b, sizeof(b), "%.2f", *offVals[i]); offEdits[i]->buf = b; }
                wctl::drawInput(dev, st.itemEditOffInputs_[i], offEdits[i]->buf.c_str(),
                                offEdits[i]->placeholder.c_str(), fn, fn && tis.caretOn(),
                                kCtlA, 13.0f, fn ? offEdits[i]->caret : -1);
            }
            edY += rowH + rowGap;
            // 2列布局控件宽度（下拉按钮更宽，文字不溢出）
            float ctrlW2 = (edW - labelW * 2 - gap * 3) / 2.0f;
            if (ctrlW2 < 50.0f * sc) ctrlW2 = 50.0f * sc;
            // 第4行：缩放 | 厚度（2列输入框）
            {
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"缩放", Rect(edX, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditScaleInput_ = Rect(edX + labelW + gap, edY, ctrlW2, rowH);
                bool fn = tis.focused(st.itemEditScaleEdit_);
                if (!fn) { char b[16]; snprintf(b, sizeof(b), "%.2f", st.itemEditScale_); st.itemEditScaleEdit_.buf = b; }
                wctl::drawInput(dev, st.itemEditScaleInput_, st.itemEditScaleEdit_.buf.c_str(),
                                st.itemEditScaleEdit_.placeholder.c_str(), fn, fn && tis.caretOn(),
                                kCtlA, 13.0f, fn ? st.itemEditScaleEdit_.caret : -1);
            }
            {
                float cx = edX + (labelW + ctrlW2 + gap * 2);
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"厚度", Rect(cx, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditThicknessInput_ = Rect(cx + labelW + gap, edY, ctrlW2, rowH);
                bool fn = tis.focused(st.itemEditThicknessEdit_);
                if (!fn) { char b[16]; snprintf(b, sizeof(b), "%.1f", st.itemEditThickness_); st.itemEditThicknessEdit_.buf = b; }
                wctl::drawInput(dev, st.itemEditThicknessInput_, st.itemEditThicknessEdit_.buf.c_str(),
                                st.itemEditThicknessEdit_.placeholder.c_str(), fn, fn && tis.caretOn(),
                                kCtlA, 13.0f, fn ? st.itemEditThicknessEdit_.caret : -1);
            }
            edY += rowH + rowGap;
            // 第5行：凹凸 | 着色（2列下拉，宽度更大）
            {
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"凹凸", Rect(edX, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditBumpDropdown_ = Rect(edX + labelW + gap, edY, ctrlW2, rowH);
                static const char* bumpItems[] = {u8"完全平面", u8"暗则凹", u8"暗则凸"};
                DropdownRequest bumpDr;
                bumpDr.btnRect = st.itemEditBumpDropdown_;
                bumpDr.items = bumpItems; bumpDr.itemCount = 3;
                bumpDr.selected = st.itemEditBumpMode_;
                bumpDr.target = &st.itemEditBumpMode_;
                bumpDr.id = "item_bump_mode"; bumpDr.font = g_uiCtx.font;

                bumpDr.upBound = contY; bumpDr.downBound = contY + contH;
                g_dropdowns.draw(dev, win, bumpDr, kCtlA);
            }
            {
                float cx = edX + (labelW + ctrlW2 + gap * 2);
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"着色", Rect(cx, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditShadingDropdown_ = Rect(cx + labelW + gap, edY, ctrlW2, rowH);
                static const char* shadingItems[] = {u8"平直着色", u8"平滑着色", u8"自动平滑"};
                DropdownRequest shadeDr;
                shadeDr.btnRect = st.itemEditShadingDropdown_;
                shadeDr.items = shadingItems; shadeDr.itemCount = 3;
                shadeDr.selected = st.itemEditShadingMode_;
                shadeDr.target = &st.itemEditShadingMode_;
                shadeDr.id = "item_shading_mode"; shadeDr.font = g_uiCtx.font;

                shadeDr.upBound = contY; shadeDr.downBound = contY + contH;
                g_dropdowns.draw(dev, win, shadeDr, kCtlA);
            }
            edY += rowH + rowGap;
            // 第6行：角度（滑块，仅着色==2）
            if (st.itemEditShadingMode_ == 2) {
                wctl::drawTextScaled(dev, g_uiCtx.font, u8"角度", Rect(edX, edY, labelW, rowH), c.text, 13.0f * pz, 0);
                st.itemEditAutoAngleSlider_ = Rect(edX + labelW + gap, edY, ctrlW2, rowH);
                char vb[16]; snprintf(vb, sizeof(vb), "%.0f", st.itemEditAutoSmoothAngle_);
                wctl::drawSliderValue(dev, st.itemEditAutoAngleSlider_, st.itemEditAutoSmoothAngle_ / 180.0f, vb, false, kCtlA);
            }
        }
    }
    // ===== 快捷选择区（右下）=====
    {
        float qsX = contX + botLeftW + regionPad;
        float qsY = bottomY + regionPad;
        float qsW = botRightW - regionPad * 2.0f;
        float qsH = bottomH - regionPad * 2.0f;
        RegionRequest req;
        req.x = qsX; req.y = qsY; req.w = qsW; req.h = qsH;
        req.tabId = 0; req.id = "item_quick_sel";
        RegionHandle h = g_regions.begin(dev, win, req);
        float cy = h.clipY - h.scrollY;
        float cw2 = h.contentW;
        wctl::drawTextScaled(dev, g_uiCtx.font, u8"快捷选择",
            Rect(h.clipX, cy, cw2, titleH), c.title, titleFont, 0);
        cy += titleH + 4.0f * sc;
        drawRect(dev, Rect(h.clipX, cy, cw2, 1.0f * sc), c.groupBorder);
        cy += 8.0f * sc;
        float btnW = 70.0f * sc;
        float btnH2 = 26.0f * sc;
        st.itemEditQuickBtns_[0] = Rect(h.clipX, cy, btnW, btnH2);
        wctl::drawBtn(dev, st.itemEditQuickBtns_[0], u8"项目目录", st.itemEditHoverQuickBtn_ == 0, kCtlA, 13.0f * pz);
        st.itemEditQuickBtns_[1] = Rect(h.clipX + btnW + 6.0f * sc, cy, btnW, btnH2);
        wctl::drawBtn(dev, st.itemEditQuickBtns_[1],
                      st.itemQuickDirCustom_ ? u8"返回" : u8"打开文件夹",
                      st.itemEditHoverQuickBtn_ == 1, kCtlA, 13.0f * pz);
        cy += btnH2 + 8.0f * sc;
        // 列表：目录里的图片（61 快捷选择：缩略图 + 导入；点导入 = 该 png 转体素）
        if (st.itemQuickScanPending_ || st.itemQuickPaths_.size() != st.itemQuickNames_.size())
            itemQuickScan(st);
        {
            const float thumbSz = 56.0f * sc;
            const float rowGap2 = 6.0f * sc;
            const float cw3 = h.contentW;
            int perRow = (int)((cw3 + rowGap2) / (thumbSz + rowGap2 + 6.0f * sc));
            if (perRow < 1) perRow = 1;
            if (perRow > 6) perRow = 6;
            const int count = (int)st.itemQuickPaths_.size();
            st.itemQuickThumbRects_.assign(count, Rect());
            st.itemQuickImportBtns_.assign(count, Rect());
            for (int i = 0; i < count; i++) {
                const int col = i % perRow;
                const int row = i / perRow;
                const float tx = h.clipX + col * (thumbSz + rowGap2 + 6.0f * sc);
                const float ty = cy + row * (thumbSz + 30.0f * sc + rowGap2);
                Rect th(tx, ty, thumbSz, thumbSz);
                st.itemQuickThumbRects_[i] = th;
                drawRect(dev, th, Color(0.0f, 0.0f, 0.0f, 0.18f));
                const ImageTex& im = g_images.load(dev, st.itemQuickPaths_[i].c_str(), 96);
                if (im.ok())
                    g_images.draw(dev, im, Rect(th.pos.x + 2.0f * sc, th.pos.y + 2.0f * sc,
                                                th.size.x - 4.0f * sc, th.size.y - 4.0f * sc), 1.0f);
                drawRoundedBorder(dev, th, Color(0.55f, 0.58f, 0.62f, 0.45f), 1.0f * sc, 2.0f * sc);
                Rect imp(th.pos.x, th.pos.y + thumbSz + 2.0f * sc, thumbSz, 24.0f * sc);
                st.itemQuickImportBtns_[i] = imp;
                wctl::drawBtn(dev, imp, u8"导入", st.itemQuickHover_ == i, kCtlA, 12.0f * pz);
                wctl::drawTextScaled(dev, g_uiCtx.font, st.itemQuickNames_[i].c_str(),
                    Rect(th.pos.x, imp.pos.y + imp.size.y + 1.0f * sc, thumbSz + 40.0f * sc, 14.0f * sc),
                    c.text, 10.0f * pz, 0);
            }
            if (count == 0) {
                char emptyBuf[600];
                snprintf(emptyBuf, sizeof(emptyBuf), "无贴图文件 (%s)", st.itemQuickDirAbs_.c_str());
                wctl::drawTextScaled(dev, g_uiCtx.font, emptyBuf,
                    Rect(h.clipX, cy, cw3, 20.0f * sc), c.text, 12.0f * pz, 0);
                cy += 24.0f * sc;
            } else {
                const int rows = (count + perRow - 1) / perRow;
                cy += rows * (thumbSz + 30.0f * sc + rowGap2);
            }
        }
        g_regions.end(dev, h, cy - (h.clipY - h.scrollY));
    }
}

}  // namespace moded

}  // namespace ui