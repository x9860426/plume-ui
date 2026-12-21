// 模组编辑页 · 输入帧（devEditFrame）：原页 update() 里的编辑页块原样搬运
// （由原 WinHandlers_ModEdit.cpp 拆出，函数体逐字一致）
#include "WinHandlers_ModEdit.h"
#include <cstdio>
#include <cstdlib>

namespace ui {

namespace moded {

// ============================================================
// 输入：原页 update() 里的编辑页块原样搬运
// ============================================================
void devEditFrame(WindowInstance& win, State& st, const Vec2& m,
                  bool pressIn, bool relIn, bool held, float wheel, float dt) {
    // m 由调用方传入

    // 与渲染同一套缩放比（命中必须和画面对齐）：只有 g_uiCtx.scale 一个因子，
    // 渲染那边已经把二次放大 pz 去掉了，这里也必须同步去掉，否则窗口一改大小
    // 命中区就和画出来的按钮错位。
    float cw0 = (float)g_uiCtx.winW;
    float ch0 = (float)g_uiCtx.winH;
    float pz = 1.0f;
    float sc = g_uiCtx.scale;
    float cw = (float)g_uiCtx.winW;
    float ch = (float)g_uiCtx.winH;
    float top = g_uiCtx.appTitleBarH;
    float bandW = 32.0f * g_uiCtx.scale;   // 让位给左侧控制条（22 钮 + 2×5 内边距）
float padR = 4.0f * sc;                // 右/下外边距
float pad = padR + bandW;              // 左外边距 = 控制条 + 外边距
    // 顶栏已删：左栏起于标题栏下；返回/刷新/保存/(类型)/删除 竖排在页签下方
    float sideY = top + 4.0f * sc;
    float sideH = ch - sideY - padR;
    // 拖拽中：实时更新左侧栏宽度（0~160，<70 自动隐藏，>=70 取消隐藏）
    if (st.devBaseEditDragSep_) {
        float newW = (m.x - pad) / sc;
        if (newW < 0.0f) newW = 0.0f;
        if (newW > 160.0f) newW = 160.0f;
        st.devBaseEditSideW_ = newW;
        if (st.devBaseEditSideW_ < 70.0f) st.devBaseEditSideHidden_ = true;
        else st.devBaseEditSideHidden_ = false;
    }
    // 顶部（现为左栏竖排）按钮的矩形与 hover：和渲染同一个布局函数；
    // 左栏收起时同样收起（不响应），避免点穿到后面的层
    if (st.devBaseEditSideHidden_) clearSideButtons(st);
    else layoutSideButtons(st, pad, sc, sideY, sideH);
    st.devBaseEditHoverTop_ = -1;
    for (int i = 0; i < 4; i++)
        if (st.devBaseEditTopBtns_[i].contains(m)) { st.devBaseEditHoverTop_ = i; break; }
    st.itemEditHoverTypeBtn_ = (st.devBaseEditType_ == 1 && st.itemEditTypeBtn_.contains(m)) ? 1 : 0;
    if (st.devBaseEditDelCount_ > 0) {
        st.devBaseEditDelTimer_ -= dt;
        if (st.devBaseEditDelTimer_ <= 0.0f) { st.devBaseEditDelCount_ = 0; st.devBaseEditDelTimer_ = 0.0f; }
    }
    bool pressed = pressIn;
    bool released = relIn;
    if (false) pressed = false;  // 悬浮窗命中时不处理页面点击
    if (released) { st.devBaseEditDragSep_ = false; st.devBaseEditDragVSplit_ = false; st.devBaseEditDragHSplit_ = false; st.devBaseEditDragBotVSplit_ = false; st.quickPickArmed_ = true; }
    if (pressed) st.quickPickArmed_ = true;   // 每次新的按下重新武装「一格」

    // 右侧内容区2×2分割条拖拽（参考 renderAppearanceTab3）
    // 内容区宽度必须和渲染侧一致：Render 里 contW = cw - contX - padR（只减右侧 4px 外边距）。
    // 以前这里减的是 pad（= padR + bandW，含左侧控制条 32px），宽度少了 32px，
    // 于是所有按 contW * 比例 定位的分割条命中带都比画出来的线偏左约 24px ——
    // 鼠标压在线上永远命中不到，就是「分割线无法触发」。
    float editContX, editContW;
    if (st.devBaseEditSideHidden_) { editContX = pad + 8.0f * sc; editContW = cw - editContX - padR; }
    else { editContX = pad + st.devBaseEditSideW_ * sc + 6.0f * sc; editContW = cw - editContX - padR; }
    float editContY = sideY, editContH = sideH;
    float topH = editContH * st.devBaseEditSplitY_ - 4.0f * sc;
    st.devBaseEditVSplitRect_ = Rect(editContX + editContW * st.devBaseEditSplitX_ - 3.0f * sc, editContY, 6.0f * sc, topH);
    st.devBaseEditHSplitRect_ = Rect(editContX, editContY + topH, editContW, 6.0f * sc);
    if (st.devBaseEditDragVSplit_) {
        float r = (m.x - editContX) / editContW;
        if (r < 0.3f) r = 0.3f; if (r > 0.75f) r = 0.75f;
        st.devBaseEditSplitX_ = r;
    }
    if (st.devBaseEditDragHSplit_) {
        float r = (m.y - editContY) / editContH;
        if (r < 0.3f) r = 0.3f; if (r > 0.75f) r = 0.75f;
        st.devBaseEditSplitY_ = r;
    }
    st.devBaseEditHoverVSplit_ = st.devBaseEditVSplitRect_.contains(m) ? 1 : 0;
    st.devBaseEditHoverHSplit_ = st.devBaseEditHSplitRect_.contains(m) ? 1 : 0;

    // 下排左右分栏条（左 贴图编辑 / 右 快捷选择）：只在方块「外观」标签下存在
    const bool lookTab = (st.devBaseEditType_ == 0 && st.devBaseEditTab_ == 0);
    st.devBaseEditBotVSplitRect_ = lookTab
        ? Rect(editContX + editContW * st.devBaseEditBotSplitX_ - 3.0f * sc,
               editContY + topH, 6.0f * sc, editContH - topH)
        : Rect();
    if (st.devBaseEditDragBotVSplit_) {
        float r = (m.x - editContX) / editContW;
        if (r < 0.40f) r = 0.40f;      // 左边至少留 40%：贴图编辑区放得下 128 预览
        if (r > 0.88f) r = 0.88f;      // 右边至少留 12%：快捷格子还能排一列
        st.devBaseEditBotSplitX_ = r;
    }
    st.devBaseEditHoverBotVSplit_ = st.devBaseEditBotVSplitRect_.contains(m) ? 1 : 0;

    if (st.devBaseEditSideHidden_) {
        // 左侧栏隐藏：分隔条在内容区左边缘（pad位置），拖拽向右可恢复
        st.devBaseEditSepRect_ = Rect(pad, sideY, 6.0f * sc, sideH);
        st.devBaseEditHoverSep_ = st.devBaseEditSepRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverTab_ = -1;
        if (pressed && st.devBaseEditHoverSep_) st.devBaseEditDragSep_ = true;
    } else {
        // 左侧栏可见：检测分隔条 + 标签（页签矩形与渲染同一个布局函数）
        float sideW = st.devBaseEditSideW_ * sc;
        st.devBaseEditSepRect_ = Rect(pad + sideW, sideY, 6.0f * sc, sideH);
        layoutSideTabs(st, pad, sc, sideY, sideH, sideW);
        st.devBaseEditHoverTab_ = -1;
        for (int i = 0; i < 4; i++)
            if (st.devBaseEditTabs_[i].contains(m)) { st.devBaseEditHoverTab_ = i; break; }
        st.devBaseEditHoverSep_ = st.devBaseEditSepRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverShow_ = 0;
        if (pressed && st.devBaseEditHoverSep_) st.devBaseEditDragSep_ = true;
    }

    if (pressed && !st.devBaseEditDragSep_ && !st.devBaseEditDragVSplit_ && !st.devBaseEditDragHSplit_) {
        if (st.devBaseEditHoverBotVSplit_) { st.devBaseEditDragBotVSplit_ = true; pressed = false; }
        else if (st.devBaseEditHoverVSplit_) { st.devBaseEditDragVSplit_ = true; pressed = false; }
        else if (st.devBaseEditHoverHSplit_) { st.devBaseEditDragHSplit_ = true; pressed = false; }
    }
    if (pressed && !st.devBaseEditDragSep_) {
        if (st.devBaseEditHoverTop_ == 0) { st.exit = true; }
        else if (st.devBaseEditHoverTop_ == 2) {
            // 保存 = 真正写回 engine/blocks|items/<id>.lua（改 id 时删旧文件）
            const bool ok = saveCardFromState(st);
            st.saveTip_ = ok ? u8"已保存" : u8"保存失败（检查文件权限）";
            st.saveTipT_ = ui::kHintStaySec;
        }
        else if (st.devBaseEditHoverTop_ == 3) {
            st.devBaseEditDelTimer_ = 2.0f;
            st.devBaseEditDelCount_++;
            if (st.devBaseEditDelCount_ >= 3) {
                st.devBaseEditDelCount_ = 0;
                st.devBaseEditDelTimer_ = 0.0f;
                st.exit = true;
            }
        }
        // 道具"类型"按钮：循环切换7种道具类型
        if (st.devBaseEditType_ == 1 && st.itemEditHoverTypeBtn_)
            st.itemEditTypeIdx_ = (st.itemEditTypeIdx_ + 1) % 7;
        if (st.devBaseEditHoverTab_ >= 0) st.devBaseEditTab_ = st.devBaseEditHoverTab_;
    }

    // 贴图属性区交互（仅 st.devBaseEditTab_==0 外观标签，复用 win）
    // 系统派发：滚轮/滚动条/下拉全走 RegionSystem/DropdownSystem，禁止自管
    if (st.devBaseEditTab_ == 0 && st.devBaseEditType_ == 0) {
        // hover 检测（所有控件，先于 press/drag 判定）
        st.devBaseEditHoverPropBtn_ = -1;
        for (int i = 0; i < 6; i++)
            if (st.devBaseEditPropBtns_[i].contains(m)) { st.devBaseEditHoverPropBtn_ = i; break; }
        st.devBaseEditHoverRotBtn_ = -1;
        for (int i = 0; i < 3; i++)
            if (st.devBaseEditRotBtns_[i].contains(m)) { st.devBaseEditHoverRotBtn_ = i; break; }
        st.devBaseEditHoverTransSlider_ = st.devBaseEditTransSlider_.contains(m) ? 1 : 0;
        st.devBaseEditHoverGlowSlider_ = -1;
        for (int i = 0; i < 4; i++)
            if (st.devBaseEditGlowSliders_[i].contains(m)) { st.devBaseEditHoverGlowSlider_ = i; break; }
        st.devBaseEditHoverGlowCheck_ = -1;
        for (int i = 0; i < 2; i++)
            if (st.devBaseEditGlowCheckRects_[i].contains(m)) { st.devBaseEditHoverGlowCheck_ = i; break; }
        st.devBaseEditHoverGlowColorBtn_ = st.devBaseEditGlowColorBtn_.contains(m) ? 1 : 0;
        // 贴图编辑区按钮 hover
        st.devBaseEditHoverTexBtn_ = -1;
        for (int i = 0; i < 6; i++)
            if (st.devBaseEditTexBtns_[i].contains(m)) { st.devBaseEditHoverTexBtn_ = i; break; }
        st.devBaseEditHoverBaseColorBtn_ = st.devBaseEditBaseColorBtn_.contains(m) ? 1 : 0;
        // 快捷选择区按钮 hover
        st.devBaseEditHoverQuickBtn_ = -1;
        for (int i = 0; i < 2; i++)
            if (st.devBaseEditQuickBtns_[i].contains(m)) { st.devBaseEditHoverQuickBtn_ = i; break; }
        // 快捷选择列表项 hover：格子网格，直接按缩略图矩形判（必须先落在列表可视区里，
        // 滚出视野的矩形仍然存在，不过滤会变「幽灵点击」）
        st.quickHoverImport_ = -1;
        if (st.quickViewRect_.contains(m)) {
            for (int i = 0; i < (int)st.quickThumbRects_.size(); i++)
                if (st.quickThumbRects_[i].contains(m)) {
                    st.quickHoverImport_ = i;
                    break;
                }
        }
        // 3D预览区 hover
        st.devBaseEditHoverRotCheck_ = st.devBaseEditRotCheckRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverLabelCheck_ = st.devBaseEditLabelCheckRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverZoomSlider_ = st.devBaseEditZoomSlider_.contains(m) ? 1 : 0;
        bool anySliderHover = (st.devBaseEditHoverTransSlider_ != 0) || (st.devBaseEditHoverGlowSlider_ >= 0) || (st.devBaseEditHoverZoomSlider_ != 0);
        bool anySliderDrag = (st.devBaseEditDragTransSlider_ != 0) || (st.devBaseEditDragGlowSlider_ >= 0) || (st.devBaseEditDragZoomSlider_ != 0);
        if (wheel != 0.0f) {
            if (!g_dropdowns.handleWheel(win, m, wheel))
                g_regions.handleWheel(win, m, wheel);
        }
        if (held) {
            // 拖拽滑块时不让区域系统拖拽（修复滑块与滚动条冲突）
            if (anySliderDrag) {
                if (st.devBaseEditDragTransSlider_)
                    st.devBaseEditTransparency_ = wctl::sliderValueAt(st.devBaseEditTransSlider_, m.x);
                if (st.devBaseEditDragGlowSlider_ >= 0) {
                    float t = wctl::sliderValueAt(st.devBaseEditGlowSliders_[st.devBaseEditDragGlowSlider_], m.x);
                    switch (st.devBaseEditDragGlowSlider_) {
                        case 0: st.devBaseEditGlowRange_ = t; break;
                        case 1: st.devBaseEditGlowEnd_ = t; break;
                        case 2: st.devBaseEditGlowCurve_ = t; break;
                        case 3: st.devBaseEditGlowFade_ = t; break;
                    }
                }
                if (st.devBaseEditDragZoomSlider_)
                    st.devBaseEditZoom_ = wctl::sliderValueAt(st.devBaseEditZoomSlider_, m.x);
            } else if (st.devBaseEditPreviewDrag_) {
                // 3D预览拖拽旋转
                Vec2 md = m - st.devBaseEditLastMouse_;
                st.devBaseEditPreviewYaw_ += md.x * 0.5f;
                // 俯仰取负：往下拖 = 看到底面、往上拖 = 看到顶面（与直觉一致）。
                // pitch 正值是「从上前方看」，而屏幕 y 向下为正，所以这里必须减。
                st.devBaseEditPreviewPitch_ -= md.y * 0.5f;
            } else {
                g_regions.handleDrag(win, m);
            }
            // 快捷选择：**不靠 pressIn 边沿**。手一抖窗口就判成拖动（drag 只给 held、不给 pressIn），
            // 边沿式点击就表现为「按半天才生效」。所以按住时只要第一次落进某个格子就直接导入，
            // 一次按下只吃一格（quickPickArmed_ 归零），扫过别的格不会连续刷图。
            if (st.quickPickArmed_ && !anySliderDrag && !st.devBaseEditPreviewDrag_ &&
                st.quickViewRect_.contains(m)) {
                const int nq = (int)st.quickThumbRects_.size();
                for (int i = 0; i < nq && i < (int)st.quickPaths_.size(); i++)
                    if (st.quickThumbRects_[i].contains(m)) {
                        applyQuickTexture(st, i);
                        st.quickPickArmed_ = false;
                        break;
                    }
            }
        }
        st.devBaseEditLastMouse_ = m;
        // 自动旋转
        if (st.devBaseEditAutoRotate_)
            st.devBaseEditPreviewYaw_ += 30.0f * dt;
        if (released) { g_regions.endDrag(); st.devBaseEditDragTransSlider_ = 0; st.devBaseEditDragGlowSlider_ = -1; st.devBaseEditDragZoomSlider_ = 0; st.devBaseEditPreviewDrag_ = false; }
        g_regions.updateHover(win, m);
        g_dropdowns.updateHover(win, m);
        if (pressed) {
            DropdownHit dh = g_dropdowns.handlePress(win, m);
            if (!dh.consumed) {
                // 滑块命中时不让区域系统接管（修复滑块与滚动条冲突）
                if (!anySliderHover && !g_regions.handlePress(win, m)) {
                    TextInputSystem& tis = g_winMgr.textInput();
                    if (st.devBaseEditNameRect_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.devBaseEditNameEdit_);
                        tis.placeCaret(st.devBaseEditNameEdit_, st.devBaseEditNameRect_, m.x);
                    } else if (st.devBaseEditIdRect_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.devBaseEditIdEdit_);
                        tis.placeCaret(st.devBaseEditIdEdit_, st.devBaseEditIdRect_, m.x);
                    } else if (st.devBaseEditDescRect_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.devBaseEditDescEdit_);
                        tis.placeCaret(st.devBaseEditDescEdit_, st.devBaseEditDescRect_, m.x);
                    } else {
                        // 图标保存：生成伪 3D 等距图标 png（61 saveIsoIconPng + 清缓存）
                        if (st.devBaseEditHoverPropBtn_ == 3) {
                            const std::string rel = writeIsoIconPng(st.editId_, st);
                            bool ok = !rel.empty();
                            if (ok) {
                                content::BlockEntry be = st.blk_;
                                be.icon = rel;
                                ok = content::saveBlock(be);
                                if (ok) st.blk_ = be;
                                g_images.releaseAll();   // 同名覆盖 → 列表卡片重读
                            }
                            st.saveTip_ = ok ? "伪3D图标已保存" : "图标保存失败";
                            st.saveTipT_ = ui::kHintStaySec;
                        }
                        // 3D贴图目录：打开 engine/textures/3dblocks
                        else if (st.devBaseEditHoverPropBtn_ == 4) {
                            shellOpenPath(assetPath("engine/textures/3dblocks"));
                        }
                        // 复选框切换
                        if (st.devBaseEditHoverGlowCheck_ == 0) st.devBaseEditGlowThrough_ = !st.devBaseEditGlowThrough_;
                        else if (st.devBaseEditHoverGlowCheck_ == 1) st.devBaseEditGlowHandEmit_ = !st.devBaseEditGlowHandEmit_;
                        // 3D预览复选框
                        if (st.devBaseEditHoverRotCheck_) st.devBaseEditAutoRotate_ = !st.devBaseEditAutoRotate_;
                        if (st.devBaseEditHoverLabelCheck_) st.devBaseEditShowLabels_ = !st.devBaseEditShowLabels_;
                        // 旋转按钮 = 面 UV 旋转（61：g_faceRotation[0/2/5] = (+1) % 8）
                        if (st.devBaseEditHoverRotBtn_ >= 0) {
                            const int fi = (st.devBaseEditHoverRotBtn_ == 0) ? 0
                                        : (st.devBaseEditHoverRotBtn_ == 1) ? 2 : 5;
                            st.faceRot_[fi] = (st.faceRot_[fi] + 1) % 8;
                            st.facesVer_++;
                            st.previewTexKey_ = -1;    // 预览（2D/3D）与图标都跟着变
                        }
                        // 基本色按钮：打开引擎内置调色板
                        // **只许裸色**：基本色要写进方块 .lua 的 --@color 落盘，
                        // 不能存成跟主题走的令牌（否则换主题它跟着变，文件里也没有真值）
                        if (st.devBaseEditHoverBaseColorBtn_) {
                            BindColorPickerCustomBare(&st.devBaseEditBaseColor_);
                            g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"));
                        }
                        // 编辑图片按钮：打开图片编辑器悬浮窗
                        if (st.devBaseEditHoverTexBtn_ == 5) {
                            g_layerStack.pendingOpen(FindWindowConfigIndex("image_editor"));
                        }
                        // 贴图编辑区按钮（0 导入 / 1 删除 / 2 程序重命名 / 3 打开图片位置 / 4 应用到全部面）
                        // 口径同 61：改完立刻写 <id>_<res>_<ref>.png + <id>.texmeta
                        if (st.devBaseEditHoverTexBtn_ >= 0 && st.devBaseEditHoverTexBtn_ <= 4) {
                            const int tb = st.devBaseEditHoverTexBtn_;
                            const int fi = st.devBaseEditFaceIdx_;
                            bool changed = false;
                            if (tb == 0) {
#ifdef _WIN32
                                std::string srcAbs;
                                if (pickImageFileUtf8(srcAbs)) {
                                    std::string err;
                                    if (content::importFacePng(st.editId_, fi, srcAbs, st.faces_, err)) {
                                        size_t sl = srcAbs.find_last_of("\\/");
                                        st.texSrcName_ = (sl == std::string::npos) ? srcAbs : srcAbs.substr(sl + 1);
                                        changed = true;
                                    } else {
                                        st.saveTip_ = "导入失败：" + err;
                                        st.saveTipT_ = ui::kHintStaySec;
                                    }
                                }
#endif
                            } else if (tb == 1) {
                                if (st.faces_.f[fi].valid()) {
                                    content::removeFace(st.editId_, fi, st.faces_);
                                    changed = true;
                                }
                            } else if (tb == 2) {
                                // 程序重命名：保存时本来就按「同分辨率 + 像素全等」重新算 ref 再写
                                // f<ref>.png（61 autoRenameFace3 同义），草稿态下没有独立动作可做
                                if (st.faces_.countValid() > 0) {
                                    st.saveTip_ = u8"保存时按内容自动去重命名（f0..f5）";
                                    st.saveTipT_ = ui::kHintStaySec;
                                }
                            } else if (tb == 3) {
                                shellOpenPath(assetPath(content::texDirRel().c_str()));
                            } else if (tb == 4) {
                                if (st.faces_.f[fi].valid()) {
                                    content::applyFaceToAll(st.faces_, fi);
                                    changed = true;
                                } else {
                                    st.saveTip_ = "当前面还没有贴图";
                                    st.saveTipT_ = ui::kHintStaySec;
                                }
                            }
                            if (changed) {
                                // 草稿态：只改内存（st.faces_），不在这里落盘。
                                // 以前这里 import 完就 saveFaces，等于没按保存也写了磁盘，
                                // 而且每改一次都在存储目录里留一版历史图。
                                g_images.releaseAll();   // 面的像素变了 → 预览纹理重传
                                st.facesVer_++;
                                st.previewTexKey_ = -1;  // 伪 3D 预览强制重算（应用到全部面也走这里）
                                static const char* const kFaceName2[6] = {
                                    u8"顶面", u8"底面", u8"前面", u8"后面", u8"左面", u8"右面"};
                                st.saveTip_ = std::string("已改 ") +
                                              kFaceName2[(fi >= 0 && fi < 6) ? fi : 0] +
                                              u8"（按「保存」才写入磁盘）";
                                st.saveTipT_ = ui::kHintStaySec;
                            }
                        }
                        // 快捷选择：项目目录（贴图目录）/ 打开文件夹（浏览任意目录，再点变「返回」）
                        if (st.devBaseEditHoverQuickBtn_ == 0) shellOpenPath(quickDefaultDir());
                        else if (st.devBaseEditHoverQuickBtn_ == 1) {
                            if (st.quickCustomDir_) {
                                st.quickCustomDir_ = false;
                                st.quickDirAbs_ = quickDefaultDir();
                                st.quickScanPending_ = true;
                            } else {
#ifdef _WIN32
                                std::string folder;
                                if (pickFolderUtf8(folder)) {
                                    st.quickCustomDir_ = true;
                                    st.quickDirAbs_ = folder;
                                    st.quickScanPending_ = true;
                                }
#endif
                            }
                        }
                        // 列表项「导入到当前面」（61 importImageToFace）
                        // 命中按几何直接算：行号 = (鼠标 y - 首行顶) / 行距。
                        // 以前用「上一帧渲染出来的 hover 项」做点击，刚打开、刚滚完、
                        // 刚换目录那一帧 hover 还是空的 → 点半天没反应，挪到别的行才突然触发。
                        // 快捷选择格子：按下即选（与「按住首个命中格」走同一个入口）
                        if (!st.quickPickArmed_) { /* 本次按下已吃过一格 */ }
                        else if (st.quickViewRect_.contains(m)) {
                            const int nq = (int)st.quickThumbRects_.size();
                            for (int i = 0; i < nq && i < (int)st.quickPaths_.size(); i++)
                                if (st.quickThumbRects_[i].contains(m)) {
                                    applyQuickTexture(st, i);
                                    st.quickPickArmed_ = false;
                                    break;
                                }
                        }
                        // 3D预览：点哪个面就选哪个面（多边形与深度都是渲染那边回填的，
                        // 取「最后绘制」的那个面 = 屏幕上看得到的那个面）
                        if (st.devBaseEditPreviewRect_.contains(m)) {
                            int hitFace = -1;
                            float hitDepth = -1.0e30f;      // zc = cd - z2 → z 越大越近，取最大
                            for (int f6 = 0; f6 < 6; f6++) {
                                if (!st.pvFaceOk_[f6]) continue;
                                const Vec2* p = st.pvFacePoly_[f6];
                                int pos = 0, neg = 0;
                                for (int k = 0; k < 4; k++) {
                                    const Vec2 a = p[k], b = p[(k + 1) % 4];
                                    const float cr = (b.x - a.x) * (m.y - a.y) - (b.y - a.y) * (m.x - a.x);
                                    if (cr > 0.01f) pos++;
                                    else if (cr < -0.01f) neg++;
                                }
                                if (pos && neg) continue;             // 点不在这个面里
                                if (st.pvFaceDepth_[f6] > hitDepth) {
                                    hitDepth = st.pvFaceDepth_[f6];
                                    hitFace = f6;
                                }
                            }
                            if (hitFace >= 0) st.devBaseEditFaceIdx_ = hitFace;
                        }
                        // 3D预览区拖拽开始
                        if (st.devBaseEditPreviewRect_.contains(m) &&
                            !st.devBaseEditRotCheckRect_.contains(m) &&
                            !st.devBaseEditLabelCheckRect_.contains(m) &&
                            !st.devBaseEditZoomSlider_.contains(m))
                            st.devBaseEditPreviewDrag_ = true;
                    }
                }
                // 滑块拖拽开始
                if (st.devBaseEditHoverTransSlider_) {
                    st.devBaseEditDragTransSlider_ = 1;
                    st.devBaseEditTransparency_ = wctl::sliderValueAt(st.devBaseEditTransSlider_, m.x);
                }
                if (st.devBaseEditHoverGlowSlider_ >= 0) {
                    st.devBaseEditDragGlowSlider_ = st.devBaseEditHoverGlowSlider_;
                    float t = wctl::sliderValueAt(st.devBaseEditGlowSliders_[st.devBaseEditDragGlowSlider_], m.x);
                    switch (st.devBaseEditDragGlowSlider_) {
                        case 0: st.devBaseEditGlowRange_ = t; break;
                        case 1: st.devBaseEditGlowEnd_ = t; break;
                        case 2: st.devBaseEditGlowCurve_ = t; break;
                        case 3: st.devBaseEditGlowFade_ = t; break;
                    }
                }
                if (st.devBaseEditHoverZoomSlider_) {
                    st.devBaseEditDragZoomSlider_ = 1;
                    st.devBaseEditZoom_ = wctl::sliderValueAt(st.devBaseEditZoomSlider_, m.x);
                }
            }
        }
    }

    // 道具 / 3D方块外观标签交互（type>=1，tab=0）
    if (st.devBaseEditTab_ == 0 && st.devBaseEditType_ >= 1) {
        // hover 检测
        st.itemEditHoverIconImport_ = st.itemEditIconImportBtn_.contains(m) ? 1 : 0;
        st.itemEditHoverAutoAssign_ = st.itemEditAutoAssignBtn_.contains(m) ? 1 : 0;
        st.itemEditHoverFovSlider_ = st.itemEditFovSlider_.contains(m) ? 1 : 0;
        st.itemEditHoverWireCheck_ = st.itemEditWireCheckRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverRotCheck_ = st.devBaseEditRotCheckRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverLabelCheck_ = st.devBaseEditLabelCheckRect_.contains(m) ? 1 : 0;
        st.devBaseEditHoverZoomSlider_ = st.devBaseEditZoomSlider_.contains(m) ? 1 : 0;
        st.itemEditHoverRotSlider_ = -1;
        for (int i = 0; i < 3; i++)
            if (st.itemEditRotSliders_[i].contains(m)) { st.itemEditHoverRotSlider_ = i; break; }
        st.itemEditHoverImport_ = st.itemEditImportBtn_.contains(m) ? 1 : 0;
        st.itemEditHoverImportImg_ = st.itemEditImportImgBtn_.contains(m) ? 1 : 0;
        st.itemEditHoverStoreDir_ = st.itemEditStoreDirBtn_.contains(m) ? 1 : 0;
        st.itemEditHoverQuickBtn_ = -1;
        for (int i = 0; i < 2; i++)
            if (st.itemEditQuickBtns_[i].contains(m)) { st.itemEditHoverQuickBtn_ = i; break; }
        st.itemEditHoverUvSplit_ = st.itemEditUvSplitRect_.contains(m) ? 1 : 0;
        // 快捷选择列表 hover（缩略图或「导入」按钮命中即选中该行）
        st.itemQuickHover_ = -1;
        for (int i = 0; i < (int)st.itemQuickImportBtns_.size(); i++) {
            if (st.itemQuickImportBtns_[i].contains(m) ||
                (i < (int)st.itemQuickThumbRects_.size() && st.itemQuickThumbRects_[i].contains(m))) {
                st.itemQuickHover_ = i;
                break;
            }
        }
        st.itemModelHover_ = st.devBaseEditPreviewRect_.contains(m);
        // 预览滚轮缩放（61：模拟模式改手持缩放，自由模式改 itemZoomSize）
        if (wheel != 0.0f && st.itemModelHover_) {
            if (st.itemEditRenderMode_ == 1) {
                st.itemEditScale_ = clampf(st.itemEditScale_ + wheel * 0.15f, 0.05f, 40.0f);
            } else {
                st.itemEditZoom_ = clampf(st.itemEditZoom_ + wheel * 0.02f, 0.0f, 1.0f);
            }
            wheel = 0.0f;   // 不把这次滚轮再传给区域滚动
        }
        // 系统派发：滚轮/下拉/区域
        if (wheel != 0.0f) {
            if (!g_dropdowns.handleWheel(win, m, wheel))
                g_regions.handleWheel(win, m, wheel);
        }
        g_dropdowns.updateHover(win, m);
        bool pressed = pressIn;
        bool down = held;
        bool released = relIn;
        // 拖拽中
        if (down) {
            if (st.itemEditDragFovSlider_)
                st.itemEditFov_ = wctl::sliderValueAt(st.itemEditFovSlider_, m.x);
            if (st.devBaseEditDragZoomSlider_)
                st.itemEditZoom_ = wctl::sliderValueAt(st.devBaseEditZoomSlider_, m.x);
            if (st.itemEditDragRotSlider_ >= 0) {
                float v = wctl::sliderValueAt(st.itemEditRotSliders_[st.itemEditDragRotSlider_], m.x) * 360.0f;
                if (st.itemEditDragRotSlider_ == 0) st.itemEditRotX_ = v;
                else if (st.itemEditDragRotSlider_ == 1) st.itemEditRotZ_ = v;
                else st.itemEditRotY_ = v;
            }
            if (st.devBaseEditPreviewDrag_) {
                Vec2 md = m - st.devBaseEditLastMouse_;
                if (st.itemEditRenderMode_ == 1) {
                    // 61 模拟模式：拖拽改手持三轴（x=俯仰 / y=偏航）
                    st.itemEditRotY_ += md.x * 0.5f;
                    st.itemEditRotX_ += md.y * 0.5f;
                } else {
                    st.devBaseEditPreviewYaw_ += md.x * 0.5f;
                    st.devBaseEditPreviewPitch_ -= md.y * 0.5f;   // 与主预览一致：下拖看底面
                }
            }
            if (st.itemEditDragUvSplit_) {
                float teW = (editContX + editContW * 0.75f) - editContX - 6.0f * sc;
                float r = (m.x - editContX) / teW;
                if (r < 0.2f) r = 0.2f; if (r > 0.8f) r = 0.8f;
                st.itemEditUvSplit_ = r;
            }
        }
        st.devBaseEditLastMouse_ = m;
        if (st.devBaseEditAutoRotate_)
            st.devBaseEditPreviewYaw_ += 30.0f * dt;
        if (released) {
            g_regions.endDrag();
            st.devBaseEditDragZoomSlider_ = 0;
            st.itemEditDragFovSlider_ = 0;
            st.itemEditDragRotSlider_ = -1;
            st.devBaseEditPreviewDrag_ = false;
            st.itemEditDragUvSplit_ = false;
            // 输入框提交（原页由 ImGui InputFloat 直接回写，这里在松手时统一解析）
            auto commitF = [](EditText& e, float& v) {
                if (e.buf.empty()) return;
                char* endp = nullptr;
                const float f = strtof(e.buf.c_str(), &endp);
                if (endp != e.buf.c_str()) v = f;
            };
            commitF(st.itemEditOffXEdit_, st.itemEditOffX_);
            commitF(st.itemEditOffZEdit_, st.itemEditOffZ_);
            commitF(st.itemEditOffYEdit_, st.itemEditOffY_);
            commitF(st.itemEditScaleEdit_, st.itemEditScale_);
            commitF(st.itemEditThicknessEdit_, st.itemEditThickness_);
            st.itemEditThickness_ = clampf(st.itemEditThickness_, 1.0f, 32.0f);
            st.itemEditScale_ = clampf(st.itemEditScale_, 0.01f, 40.0f);
            // 厚度/凹凸变化 → 重建体素（itemModelRebuild 内部比对指纹）
            if (st.itemModelKind_ == 2) itemModelRebuild(st, false);
        }
        g_regions.updateHover(win, m);
        if (pressed) {
            DropdownHit dh = g_dropdowns.handlePress(win, m);
            if (!dh.consumed) {
                bool anySliderHover = (st.itemEditHoverFovSlider_ != 0) || (st.devBaseEditHoverZoomSlider_ != 0) ||
                                      (st.itemEditHoverRotSlider_ >= 0);
                if (!anySliderHover && !g_regions.handlePress(win, m)) {
                    TextInputSystem& tis = g_winMgr.textInput();
                    if (st.itemEditNameRect_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditName_);
                        tis.placeCaret(st.itemEditName_, st.itemEditNameRect_, m.x);
                    } else if (st.itemEditIdRect_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditId_);
                        tis.placeCaret(st.itemEditId_, st.itemEditIdRect_, m.x);
                    } else if (st.itemEditDescRect_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditDesc_);
                        tis.placeCaret(st.itemEditDesc_, st.itemEditDescRect_, m.x);
                    } else if (st.itemEditOffInputs_[0].contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditOffXEdit_);
                        tis.placeCaret(st.itemEditOffXEdit_, st.itemEditOffInputs_[0], m.x);
                    } else if (st.itemEditOffInputs_[1].contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditOffZEdit_);
                        tis.placeCaret(st.itemEditOffZEdit_, st.itemEditOffInputs_[1], m.x);
                    } else if (st.itemEditOffInputs_[2].contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditOffYEdit_);
                        tis.placeCaret(st.itemEditOffYEdit_, st.itemEditOffInputs_[2], m.x);
                    } else if (st.itemEditScaleInput_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditScaleEdit_);
                        tis.placeCaret(st.itemEditScaleEdit_, st.itemEditScaleInput_, m.x);
                    } else if (st.itemEditThicknessInput_.contains(m)) {
                        tis.requestFocus(TEXT_OWNER_PAGE, 0, st.itemEditThicknessEdit_);
                        tis.placeCaret(st.itemEditThicknessEdit_, st.itemEditThicknessInput_, m.x);
                    } else {
                        if (st.devBaseEditHoverRotCheck_) st.devBaseEditAutoRotate_ = !st.devBaseEditAutoRotate_;
                        if (st.devBaseEditHoverLabelCheck_) st.devBaseEditShowLabels_ = !st.devBaseEditShowLabels_;
                        if (st.itemEditHoverWireCheck_) st.itemEditShowWireframe_ = !st.itemEditShowWireframe_;
                        if (st.devBaseEditPreviewRect_.contains(m) &&
                            !st.devBaseEditRotCheckRect_.contains(m) &&
                            !st.devBaseEditLabelCheckRect_.contains(m) &&
                            !st.devBaseEditZoomSlider_.contains(m) &&
                            !st.itemEditWireCheckRect_.contains(m) &&
                            !st.itemEditFovSlider_.contains(m) &&
                            !st.itemEditRenderDropdown_.contains(m))
                            st.devBaseEditPreviewDrag_ = true;
                    }
                }
                // ---- 按钮点击（61 整页都有处理，这里补齐）----
                // 图标导入：png → engine/icons/items/<id>.png（128×128 等比装入）
                if (st.itemEditHoverIconImport_) {
#ifdef _WIN32
                    std::string srcAbs;
                    if (pickImageFileUtf8(srcAbs)) {
                        if (st.editId_.empty()) {
                            st.saveTip_ = "请先填写ID再导入图标";
                        } else {
                            // 图标跟着作用域走：内核条目写 engine/icons，模组条目写模组包里，
                            // 否则在开发引擎里换图标会盖掉内核同名图标（波及全部世界）
                            const std::string modRel = devBaseModRel(st);
                            const char* sub = (st.editKind_ == 2) ? "icons/3dblocks/" : "icons/items/";
                            const std::string rel = modRel.empty()
                                ? std::string("engine/") + sub + st.editId_ + ".png"
                                : modRel + "/" + sub + st.editId_ + ".png";
                            if (!modRel.empty())
                                plat::createFileSystem()->ensureDir(
                                    assetPath((modRel + "/" + sub).c_str()));
                            if (content::writeSquareIconPng(srcAbs, rel, 128)) {
                                g_images.releaseAll();
                                st.saveTip_ = "图标已保存";
                            } else {
                                st.saveTip_ = "图标写入失败（检查文件权限）";
                            }
                        }
                        st.saveTipT_ = ui::kHintStaySec;
                    }
#endif
                }
                // 自动分配 ID（61：nextItemId / 内置号段之后）；
                // 开发引擎里自动分配要避开模组包内已占用的编号，不能只看内核。
                // 三种卡各走各的号段：0 方块 / 1 道具 / 2 3D 方块
                if (st.itemEditHoverAutoAssign_) {
                    const std::string modRel = devBaseModRel(st);
                    std::string nid;
                    if (st.editKind_ == 0)
                        nid = modRel.empty() ? content::nextBlockId()
                                             : content::nextBlockIdIn(modRel);
                    else if (st.editKind_ == 2)
                        nid = modRel.empty() ? content::nextBlock3DId()
                                             : content::nextBlock3DIdIn(modRel);
                    else
                        nid = modRel.empty() ? content::nextItemId(0)
                                             : content::nextItemIdIn(modRel, 0);
                    if (!nid.empty()) {
                        setEditText(st.itemEditId_, nid);
                        st.saveTip_ = "已分配 ID：" + nid;
                        st.saveTipT_ = ui::kHintStaySec;
                    }
                }
                // 导入/更改（glb）：存 engine/models/items/<id>.glb
                if (st.itemEditHoverImport_) {
#ifdef _WIN32
                    std::string srcAbs;
                    if (pickGlbFileUtf8(srcAbs)) itemSetModelFromGlb(st, srcAbs);
#endif
                }
                // 导入图片转换（png→体素）：存 <id>_src.png + 立即转体素预览
                if (st.itemEditHoverImportImg_) {
#ifdef _WIN32
                    std::string srcAbs;
                    if (pickImageFileUtf8(srcAbs)) itemSetModelFromPng(st, srcAbs);
#endif
                }
                // 3d存储目录
                if (st.itemEditHoverStoreDir_)
                    shellOpenPath(assetPath(content::itemModelDirRel().c_str()));
                // 快捷选择：项目目录 / 打开文件夹（再点变「返回」）
                if (st.itemEditHoverQuickBtn_ == 0) {
                    shellOpenPath(st.itemQuickDirAbs_.empty()
                                      ? assetPath(content::itemModelDirRel().c_str())
                                      : st.itemQuickDirAbs_);
                } else if (st.itemEditHoverQuickBtn_ == 1) {
                    if (st.itemQuickDirCustom_) {
                        st.itemQuickDirCustom_ = false;
                        st.itemQuickDirAbs_ = assetPath(content::itemModelDirRel().c_str());
                        st.itemQuickScanPending_ = true;
                    } else {
#ifdef _WIN32
                        std::string folder;
                        if (pickFolderUtf8(folder)) {
                            st.itemQuickDirCustom_ = true;
                            st.itemQuickDirAbs_ = folder;
                            st.itemQuickScanPending_ = true;
                        }
#endif
                    }
                }
                // 快捷选择列表项「导入」：该 png → 源图 + 体素
                if (st.itemQuickHover_ >= 0 && st.itemQuickHover_ < (int)st.itemQuickPaths_.size()) {
                    itemSetModelFromPng(st, st.itemQuickPaths_[st.itemQuickHover_]);
                }
                if (st.itemEditHoverFovSlider_) {
                    st.itemEditDragFovSlider_ = 1;
                    st.itemEditFov_ = wctl::sliderValueAt(st.itemEditFovSlider_, m.x);
                }
                if (st.devBaseEditHoverZoomSlider_) {
                    st.devBaseEditDragZoomSlider_ = 1;
                    st.itemEditZoom_ = wctl::sliderValueAt(st.devBaseEditZoomSlider_, m.x);
                }
                if (st.itemEditHoverRotSlider_ >= 0) {
                    st.itemEditDragRotSlider_ = st.itemEditHoverRotSlider_;
                    float v = wctl::sliderValueAt(st.itemEditRotSliders_[st.itemEditDragRotSlider_], m.x) * 360.0f;
                    if (st.itemEditDragRotSlider_ == 0) st.itemEditRotX_ = v;
                    else if (st.itemEditDragRotSlider_ == 1) st.itemEditRotZ_ = v;
                    else st.itemEditRotY_ = v;
                }
                if (st.itemEditHoverUvSplit_) st.itemEditDragUvSplit_ = true;
            }
        }
    }

    // 属性标签交互（物理效果滑块/复选框/下拉）
    if (st.devBaseEditTab_ == 1 && st.devBaseEditType_ == 0) {
        st.devBaseEditHoverPhysSlider_ = -1;
        for (int i = 0; i < 5; i++)
            if (st.devBaseEditPhysSliders_[i].contains(m)) { st.devBaseEditHoverPhysSlider_ = i; break; }
        if (st.devBaseEditHoverPhysSlider_ < 0)
            for (int i = 0; i < 3; i++)
                if (st.devBaseEditLiquidSliders_[i].contains(m)) { st.devBaseEditHoverPhysSlider_ = 5 + i; break; }
        st.devBaseEditHoverPhysCheck_ = -1;
        for (int i = 0; i < 2; i++)
            if (st.devBaseEditPhysChecks_[i].contains(m)) { st.devBaseEditHoverPhysCheck_ = i; break; }
        if (held && st.devBaseEditDragPhysSlider_ >= 0) {
            if (st.devBaseEditDragPhysSlider_ < 5) {
                float t = wctl::sliderValueAt(st.devBaseEditPhysSliders_[st.devBaseEditDragPhysSlider_], m.x);
                switch (st.devBaseEditDragPhysSlider_) {
                    case 0: st.devBaseEditSolidSpeed_ = t; break;
                    case 1: st.devBaseEditSolidInertia_ = t; break;
                    case 2: st.devBaseEditLiquidUpSpeed_ = t; break;
                    case 3: st.devBaseEditLiquidFlowSpeed_ = t; break;
                    case 4: st.devBaseEditLiquidSinkSpeed_ = t; break;
                }
            } else if (st.devBaseEditDragPhysSlider_ == 5) {
                st.devBaseEditLiquidFlowDist_ = wctl::sliderValueAt(st.devBaseEditLiquidSliders_[0], m.x);
            } else if (st.devBaseEditDragPhysSlider_ == 6) {
                st.devBaseEditLiquidFlowTime_ = wctl::sliderValueAt(st.devBaseEditLiquidSliders_[1], m.x);
            } else if (st.devBaseEditDragPhysSlider_ == 7) {
                st.devBaseEditLiquidPush_ = wctl::sliderValueAt(st.devBaseEditLiquidSliders_[2], m.x);
            }
        }
        if (wheel != 0.0f) g_dropdowns.handleWheel(win, m, wheel);
        g_dropdowns.updateHover(win, m);
        if (pressed) {
            DropdownHit dh = g_dropdowns.handlePress(win, m);
            if (!dh.consumed) {
                if (st.devBaseEditHoverPhysSlider_ >= 0) st.devBaseEditDragPhysSlider_ = st.devBaseEditHoverPhysSlider_;
                if (st.devBaseEditHoverPhysCheck_ == 0) st.devBaseEditReplaceable_ = !st.devBaseEditReplaceable_;
                if (st.devBaseEditHoverPhysCheck_ == 1) st.devBaseEditLimitPlacementFace_ = !st.devBaseEditLimitPlacementFace_;
            }
        }
        if (released) st.devBaseEditDragPhysSlider_ = -1;
    }
}

}  // namespace moded

}  // namespace ui
