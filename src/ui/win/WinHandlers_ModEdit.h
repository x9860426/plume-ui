// 模组页「详细编辑页」内部头（moded 命名空间单源）
//
// 由原 WinHandlers_ModEdit.cpp 拆出：State / 共享辅助 / 跨文件函数声明。
// 拆分文件：ModEdit_Common（对话框+贴图浏览）/ ModEdit_ItemModel（道具模型）
//           ModEdit_Doc（读写卡）/ ModEdit_Render（渲染主体）
//           ModEdit_RenderLook（方块外观）/ ModEdit_RenderItem（道具外观）
//           ModEdit_Frame（输入帧）/ WinHandlers_ModEdit（窗口回调桥接）。
// 纯搬家：函数体与拆分前逐字一致，行为零变化。
#pragma once

#include "WinHandlers.h"
#include "WinControls.h"
#include "UiContext.h"
#include "UiTime.h"         // kHintStaySec：保存提示的停留时长单源
#include "LayerStack.h"
#include "RegionSystem.h"
#include "DropdownSystem.h"
#include "TextInputSystem.h"
#include "WindowManager.h"
#include "WindowConfig.h"
#include "ImageSystem.h"
#include "core/Assets.h"
#include "core/Log.h"
#include "platform/iface/IFileSystem.hpp"
#include "app/ContentRegistry.h"
#include "app/FaceTextures.h"
#include "app/IsoIcon.h"
#include "app/ItemModel.h"
#include "app/GlbPreview.h"
#include "../Element.h"
#include "../Theme.h"
#include <algorithm>
#include <string>
#include <vector>

namespace ui {

namespace moded {

// 控件不透明度：wctl 的按钮/输入框把 alpha 当乘法因子用（会覆盖主题里的 a 通道），
// 所以这里统一传 0.55，等价于 45% 透明——否则传 1.0f 就是 100% 不透明，画面被盖死。
extern const float kCtlA;

struct State {
    bool devBaseEditPage_ = false;
    int  devBaseEditType_ = 0;
    // 这一页编的是哪个工作区（0=内核 engine/ 1=我的模组 userdata/mods/ 2=下载模组 content/downloads/）
    // 内核内容被改会波及所有世界 → 页内必须显警示，这是「编辑对象 + 归属」的另一半信息。
    int  devBaseWs_ = 0;
    int  devBaseEditTab_ = 0;
    int  devBaseEditCardIdx_ = -1;
    Rect devBaseEditTopBtns_[4];
    int  devBaseEditHoverTop_ = -1;
    Rect devBaseEditTabs_[4];
    int  devBaseEditHoverTab_ = -1;
    int  devBaseEditDelCount_ = 0;
    float devBaseEditDelTimer_ = 0.0f;
    float devBaseEditSideW_ = 160.0f;
    bool devBaseEditDragSep_ = false;
    Rect devBaseEditSepRect_;
    int  devBaseEditHoverSep_ = 0;
    bool devBaseEditSideHidden_ = false;
    Rect devBaseEditShowBtn_;
    int  devBaseEditHoverShow_ = 0;
    float devBaseEditSplitX_ = 0.5f;
    float devBaseEditSplitY_ = 0.5f;
    bool devBaseEditDragVSplit_ = false;
    bool devBaseEditDragHSplit_ = false;
    Rect devBaseEditVSplitRect_;
    Rect devBaseEditHSplitRect_;
    int  devBaseEditHoverVSplit_ = 0;
    int  devBaseEditHoverHSplit_ = 0;
    // 下排左右分栏（左=贴图编辑 / 右=快捷选择）的比例与拖拽，默认 0.75（快捷区占 1/4）
    float devBaseEditBotSplitX_ = 0.75f;
    bool  devBaseEditDragBotVSplit_ = false;
    Rect  devBaseEditBotVSplitRect_;
    int   devBaseEditHoverBotVSplit_ = 0;
    bool devBaseEditAutoRotate_ = false;
    bool devBaseEditShowLabels_ = false;
    float devBaseEditZoom_ = 0.4f;
    float devBaseEditPreviewYaw_ = 30.0f;
    float devBaseEditPreviewPitch_ = 18.0f;   // 正值 = 从上前方看（默认就能看到顶面）
    bool devBaseEditPreviewDrag_ = false;
    Rect devBaseEditPreviewRect_;
    // 3D 预览立方体：渲染每帧把 6 个面的屏幕四边形 + 深度回填，输入侧据此「点哪个面就选哪个面」
    // （与渲染同一套投影，避免两边各写一遍算歪；只有正对镜头的面 pvFaceOk_=true）
    Vec2 pvFacePoly_[6][4];
    float pvFaceDepth_[6] = {0, 0, 0, 0, 0, 0};
    bool pvFaceOk_[6] = {false, false, false, false, false, false};
    Rect devBaseEditRotCheckRect_;
    Rect devBaseEditLabelCheckRect_;
    int  devBaseEditHoverRotCheck_ = 0;
    int  devBaseEditHoverLabelCheck_ = 0;
    Rect devBaseEditZoomSlider_;
    int  devBaseEditHoverZoomSlider_ = 0;
    int  devBaseEditDragZoomSlider_ = 0;
    Vec2 devBaseEditLastMouse_;
    // 预览模式固定等距 3D（2D 模式已删除，字段不再有分支意义）
    int  devBaseEditBlockType_ = 0;
    int  devBaseEditGlowMode_ = 0;
    int  devBaseEditGlowHandMode_ = 0;
    float devBaseEditTransparency_ = 1.0f;
    float devBaseEditGlowRange_ = 0.5f;
    float devBaseEditGlowEnd_ = 0.5f;
    float devBaseEditGlowCurve_ = 0.5f;
    float devBaseEditGlowFade_ = 0.5f;
    bool devBaseEditGlowThrough_ = false;
    bool devBaseEditGlowHandEmit_ = false;
    Rect devBaseEditPropBtns_[6];
    int  devBaseEditHoverPropBtn_ = -1;
    Rect devBaseEditRotBtns_[3];
    int  devBaseEditHoverRotBtn_ = -1;
    Rect devBaseEditTransSlider_;
    int  devBaseEditHoverTransSlider_ = 0;
    int  devBaseEditDragTransSlider_ = 0;
    Rect devBaseEditGlowSliders_[4];
    int  devBaseEditHoverGlowSlider_ = -1;
    int  devBaseEditDragGlowSlider_ = -1;
    Rect devBaseEditGlowCheckRects_[2];
    int  devBaseEditHoverGlowCheck_ = -1;
    Rect devBaseEditGlowColorBtn_;
    int  devBaseEditHoverGlowColorBtn_ = 0;
    Rect devBaseEditTypeDropdown_;
    Rect devBaseEditGlowDropdown_;
    Rect devBaseEditGlowHandDropdown_;
    EditText devBaseEditNameEdit_{u8"输入名称", 64, TEXT_ANY};
    EditText devBaseEditIdEdit_{u8"输入ID", 32, TEXT_ANY};
    EditText devBaseEditDescEdit_{u8"输入介绍", 256, TEXT_ANY};
    Rect devBaseEditNameRect_;
    Rect devBaseEditIdRect_;
    Rect devBaseEditDescRect_;
    int  devBaseEditFaceIdx_ = 0;
    Rect devBaseEditFaceDropdown_;
    Rect devBaseEditBaseColorBtn_;
    int  devBaseEditHoverBaseColorBtn_ = 0;
    Color devBaseEditBaseColor_{0.5f, 0.5f, 0.52f, 1.0f};
    Rect devBaseEditTexBtns_[6];
    int  devBaseEditHoverTexBtn_ = -1;
    Rect devBaseEditQuickBtns_[2];
    int  devBaseEditHoverQuickBtn_ = -1;
    int  devBaseEditCollisionMode_ = 1;
    int  devBaseEditSupportMode_ = 0;
    // 面剔除（--@cullMode）：0 默认（同种相邻剔面）/ 1 可选（树叶：重叠面照画）
    int  devBaseEditCullMode_ = 0;
    float devBaseEditSolidSpeed_ = 0.5f;
    float devBaseEditSolidInertia_ = 0.1f;
    bool devBaseEditReplaceable_ = false;
    bool devBaseEditLimitPlacementFace_ = false;
    float devBaseEditLiquidUpSpeed_ = 0.1f;
    float devBaseEditLiquidFlowSpeed_ = 0.1f;
    float devBaseEditLiquidSinkSpeed_ = 0.1f;
    float devBaseEditLiquidFlowDist_ = 0.12f;
    float devBaseEditLiquidFlowTime_ = 0.02f;
    float devBaseEditLiquidPush_ = 0.0f;          // 液体推力 0~3（滑条 0~1）
    Rect devBaseEditCollisionDropdown_;
    Rect devBaseEditSupportDropdown_;
    Rect devBaseEditCullDropdown_;
    Rect devBaseEditPhysSliders_[5];
    Rect devBaseEditLiquidSliders_[3];
    Rect devBaseEditPhysChecks_[2];
    int  devBaseEditHoverPhysSlider_ = -1;
    int  devBaseEditDragPhysSlider_ = -1;
    int  devBaseEditHoverPhysCheck_ = -1;
    Rect devBaseEditScriptPathRect_;
    Rect devBaseEditScriptContentRect_;
    EditText itemEditName_{u8"new_item", 64, TEXT_ANY};
    EditText itemEditId_{u8"tool_1", 32, TEXT_ANY};
    EditText itemEditDesc_{u8"", 256, TEXT_ANY};
    Color itemEditIconColor_{0.5f, 0.5f, 0.52f, 1.0f};
    int itemEditTypeIdx_ = 0;
    bool itemEditShowWireframe_ = false;
    int itemEditRenderMode_ = 1;
    float itemEditFov_ = 72.0f;
    float itemEditZoom_ = 0.4f;
    float itemEditRotX_ = 0.0f, itemEditRotY_ = 0.0f, itemEditRotZ_ = 0.0f;
    float itemEditOffX_ = 0.0f, itemEditOffY_ = 0.0f, itemEditOffZ_ = 0.0f;
    float itemEditScale_ = 1.0f;
    float itemEditThickness_ = 3.0f;
    int itemEditBumpMode_ = 1;
    int itemEditShadingMode_ = 0;
    float itemEditAutoSmoothAngle_ = 30.0f;
    EditText itemEditOffXEdit_{u8"0.00", 16, TEXT_ANY};
    EditText itemEditOffYEdit_{u8"0.00", 16, TEXT_ANY};
    EditText itemEditOffZEdit_{u8"0.00", 16, TEXT_ANY};
    EditText itemEditScaleEdit_{u8"1.00", 16, TEXT_ANY};
    EditText itemEditThicknessEdit_{u8"3.0", 16, TEXT_ANY};
    Rect itemEditTypeBtn_;
    int itemEditHoverTypeBtn_ = 0;
    Rect itemEditIconRect_;
    Rect itemEditIconImportBtn_;
    int itemEditHoverIconImport_ = 0;
    Rect itemEditNameRect_;
    Rect itemEditIdRect_;
    Rect itemEditAutoAssignBtn_;
    int itemEditHoverAutoAssign_ = 0;
    Rect itemEditDescRect_;
    Rect itemEditRenderDropdown_;
    Rect itemEditFovSlider_;
    int itemEditHoverFovSlider_ = 0;
    int itemEditDragFovSlider_ = 0;
    Rect itemEditWireCheckRect_;
    int itemEditHoverWireCheck_ = 0;
    Rect itemEditImportBtn_;
    Rect itemEditImportImgBtn_;
    Rect itemEditStoreDirBtn_;
    int itemEditHoverImport_ = 0;
    int itemEditHoverImportImg_ = 0;
    int itemEditHoverStoreDir_ = 0;
    Rect itemEditRotSliders_[3];
    int itemEditHoverRotSlider_ = -1;
    int itemEditDragRotSlider_ = -1;
    Rect itemEditOffInputs_[3];
    Rect itemEditScaleInput_;
    Rect itemEditThicknessInput_;
    Rect itemEditBumpDropdown_;
    Rect itemEditShadingDropdown_;
    Rect itemEditAutoAngleSlider_;
    Rect itemEditQuickBtns_[2];
    int itemEditHoverQuickBtn_ = -1;
    float itemEditUvSplit_ = 0.5f;
    bool itemEditDragUvSplit_ = false;
    int itemEditHoverUvSplit_ = 0;
    Rect itemEditUvSplitRect_;
    // ---- 道具/3D方块 模型（61 图片转体素 + glb 存储）----
    content::ItemModel itemModel_;            // 体素模型（kind==2 时有效）
    int itemModelKind_ = 0;                   // 0 无 / 1 glb / 2 图片转体素
    std::string itemModelSrcRel_;             // 源图相对路径（engine/models/items/<id>_src.png）
    std::string itemModelGlbRel_;             // glb 相对路径
    std::string itemModelName_;               // 存储名（显示用）
    float itemModelBuildKey_ = -1.0f;         // 已构建参数指纹（厚度/凹凸变化时重建）
    bool itemModelHover_ = false;
    // ---- glb 预览（临时扩展补丁：UI 侧 cgltf + 软件光栅化，不进内核）----
    content::GlbModel itemGlb_;
    uint32_t itemGlbTex_ = 0;
    uint32_t itemGlbHash_ = 0;
    int itemGlbTexW_ = 0, itemGlbTexH_ = 0;
    // 道具快捷选择（png 列表 → 点「导入」转体素）
    std::vector<std::string> itemQuickPaths_;
    std::vector<std::string> itemQuickNames_;
    std::vector<Rect> itemQuickThumbRects_;
    std::vector<Rect> itemQuickImportBtns_;
    int itemQuickHover_ = -1;
    std::string itemQuickDirAbs_;
    bool itemQuickDirCustom_ = false;
    bool itemQuickScanPending_ = true;
    // ---- 桥接字段（窗口系统 → 原页输入块） ----
    Vec2  m;
    bool  pressIn = false;
    bool  relIn   = false;
    bool  held    = false;
    float wheel   = 0.0f;
    bool  exit    = false;
    bool  initialized = false;

    // ---- 注册表绑定：这一页编的是哪一条（数据权威副本放这里，保存时整文件回写）----
    int      editKind_ = 0;        // 0=方块 1=道具
    std::string editId_;           // 空 = 新建
    int      seedVer_ = -1;        // 与 g_seedVer 比对：变了就重新 load
    bool     editLoaded_ = false;  // 首帧已把数据灌进上面那些控件状态
    content::BlockEntry blk_;      // 未在 UI 暴露的字段靠它原样保留
    content::ItemEntry  itm_;
    content::Block3DEntry b3_;
    std::string saveTip_;          // 「已保存 / 保存失败」提示
    float       saveTipT_ = 0.0f;

    // ---- 颜色按 ID 落盘（基本色 / 图标色改完就写回自己那份文件，各 ID 互不影响）----
    Color baseColorSaved_{0.5f, 0.5f, 0.52f, 1.0f};   // 已落盘的基本色（loadCard 灌入）
    Color iconColorSaved_{0.5f, 0.5f, 0.52f, 1.0f};   // 已落盘的图标色（道具 / 3D 方块）
    float cardAutosaveT_ = -1.0f;                     // >0 = 颜色变了，倒计时落盘（防抖）

    // ---- 六面贴图（像素权威；改完 saveFaces 一次写 png+texmeta）----
    content::FaceSet faces_;
    std::string      facesId_;     // faces_ 对应的方块 id（改 id 后判断是否要搬文件）
    std::string      texSrcName_;  // 最近一次导入的源文件名（存储名标签用）
    int              facesVer_ = 0;  // 每次载入/改动 +1

    // ---- 内嵌贴图浏览器（对应 61 renderQuickSelection3）----
    std::string quickDirAbs_;            // 正在浏览的目录（空 = 默认 engine/textures/blocks）
    bool  quickCustomDir_ = false;       // true → 「打开文件夹」按钮显示「返回」
    bool  quickScanPending_ = true;      // 需要重扫（目录变更/首次进入/导入后）
    std::vector<std::string> quickNames_;  // 文件名
    std::vector<std::string> quickPaths_;  // 绝对路径
    std::vector<Rect> quickThumbRects_;    // 每项缩略图矩形（绘制时建）
    std::vector<Rect> quickImportBtns_;    // 每项「导入到当前面」按钮
    int   quickHoverImport_ = -1;        // hover 的列表项
    Rect  quickViewRect_;                // 快捷列表可视区（渲染回填；命中必须先落在里面，
                                         // 否则滚出视野的行会变成「幽灵点击」——点别处却导入了一张看不见的图）
    // 列表几何（渲染回填）：点哪一行直接按 y 算行号，不再依赖「上一帧算出来的 hover」。
    // 之前用 hover 状态做点击，第一帧/刚滚完/刚换目录时 hover 还是空的 → 点了半天没反应，
    // 等挪到别的行才「突然」触发，看着像是点错行。
    float quickListTopY_ = 0.0f;         // 第 0 项按钮顶边的绝对 y（已含 scroll）
    float quickListPitch_ = 0.0f;        // 行距（缩略图 + 行间空隙）
    // 一次按下只吃一格：按住时第一个命中的格子就算这一下点了它，
    // 之后扫过别的格子不再连续导入（防拖动误触刷一片）。
    bool quickPickArmed_ = true;

    // ---- 伪 3D 图标（61 renderIsoIconToBuffer / 面旋转）----
    int      faceRot_[6] = {0, 0, 0, 0, 0, 0};  // 每面 UV 旋转档位 0~7（每档 45°）
    uint32_t previewTex_ = 0;                    // 贴图属性区 80×80 预览纹理
    int      previewTexKey_ = -1;                // 缓存键（mode + facesVer + 基本色）
};

// 打开前指定的编辑类型（0=标准方块 1=道具 2=特色方块 3=生物）
extern int g_pendingType;
// 打开前指定的工作区（0=内核 1=我的模组 2=下载模组）
extern int g_pendingWS;
// 打开方（模组页）指定的「编哪一条」：kind 0=方块 1=道具；id 空 = 新建
extern int         g_pendingKind;
extern std::string g_pendingId;
extern int         g_seedVer;   // 每次指定目标 +1：窗口 State 复用也能正确重载

// 编辑页状态：编辑页**不再是独立窗口**（用户口径「我要求一个悬浮窗」），
// 它并进了模组页那一扇窗里 → 状态也就一份静态实例（同屏只会有一个编辑页）。
// 原来的 win.getState<moded::State>() 全部改成 state()。
extern State g_state;
inline State& state() { return g_state; }

// 工作区名（与模组页顶部下拉同一口径：0=内核框架，>=1=「编辑模组」下的第 N 个模组目录）
inline const char* wsNameOf(int ws) { return (ws <= 0) ? u8"内核框架" : u8"开发引擎"; }

// 方块 7 个类型组（顺序与外观页下拉一致）
extern const char* kBlockTypeNames[7];
int blockTypeIdx(const std::string& t);

// 把 EditText 整段换成 s（同时把光标收到末尾，避免越界）
inline void setEditText(EditText& e, const std::string& s) {
    e.buf = s;
    e.caret = (int)s.size();
    e.selAnchor = -1;
}

// ---- ModEdit_Common.cpp：文件选择器 + 贴图浏览/预览 ----
// 这四个都走 plat:: 接口（IFileDialog / IFileSystem），两端都有实现：
//   Windows = 系统对话框 + ShellExecute；Android = 没有系统选择器（返回 false）+ 打开失败即忽略。
// 所以声明不加平台守卫，界面代码两边共用一套调用。
bool pickImageFileUtf8(std::string& outAbs);
bool pickGlbFileUtf8(std::string& outAbs);
void shellOpenPath(const std::string& absPath);
bool pickFolderUtf8(std::string& outAbs);
std::string quickDefaultDir();
bool isImageExt(const std::string& name);
void scanQuickTex(State& st);
uint32_t previewTexture(RenderDevice* dev, State& st);
// 透视四边形贴图：pts 是屏幕四边形，uvc 是四个角各自的贴图坐标（0/1 组合），
// 由调用方按「世界渲染同一套面 UV 基准」给出，保证预览与游戏里贴图朝向一致。
void drawFaceTexturedGrid(RenderDevice* dev, const Vec2 pts[4], const Vec2 uvc[4],
                          uint32_t tex, int n, float bright, int rot = 0);
// 透视正确版：P 是四个角的 3D 坐标，内部先细分再按同一套公式投影。
// 直接对投影后的屏幕四边形做双线性会在大倍率下「面中间往里塌」（看着像内凹）。
void drawFaceTexturedGridPersp(RenderDevice* dev, const float P[4][3], const Vec2 uvc[4],
                               uint32_t tex, int n, float bright, int rot,
                               float cyR, float syR, float cp, float sp,
                               float cd, float cx0, float cy0, float psc);
// 六面预览纹理：直接从内存里的 st.faces_ 上传，**不读磁盘**。
// 贴图导入/删除只改内存（草稿态），按「保存」才落盘，所以预览不能依赖 f<面>.png 文件。
uint32_t facePreviewTex(RenderDevice* dev, State& st, int face);
// 快捷选择：把 quickPaths_[qi] 当作当前面的贴图（草稿态，只改内存，按「保存」才落盘）。
// 输入侧（按下 / 按住首个命中格）都走这一个入口，避免两处各写一份。
bool applyQuickTexture(State& st, int qi);
std::string writeIsoIconPng(const std::string& id, const State& st);

// ---- ModEdit_ItemModel.cpp：道具/3D方块 模型（图片转体素 + glb 预览）----
int  itemLayersFromThickness(float thickness);
void itemModelRebuild(State& st, bool force);
bool itemSetModelFromPng(State& st, const std::string& absSrc);
bool itemSetModelFromGlb(State& st, const std::string& absSrc);
bool itemQuickIsImage(const std::string& name);
std::string itemQuickDefaultDir();
void itemQuickScan(State& st);
bool itemGlbLoad(State& st);
void flipRowsForGl(std::vector<unsigned char>& px, int w, int h);
void itemGlbEnsureTexture(RenderDevice* dev, State& st, float w, float h);
void itemGlbDraw(RenderDevice* dev, const State& st, const Rect& dst);
bool assetExistsRel(const std::string& rel);
void itemApplyModel(State& st, const std::string& modelPath, const std::string& srcPath,
                    int modelType, const std::string& id);

// ---- ModEdit_Doc.cpp：注册表数据 ↔ 控件状态 ----
void loadCard(State& st);
bool saveCardFromState(State& st);
// 当前编辑页所在工作区 → 模组包相对目录（空 = 内核框架）；
// 读条目的来源与保存的落点都由它决定，模组改动绝不写进 engine/*
std::string devBaseModRel(const State& st);

// ---- ModEdit_RenderLook.cpp / ModEdit_RenderItem.cpp：外观标签两大块 ----
void renderLookBlock(RenderDevice* dev, WindowInstance& win, State& st, ThemeColors& c,
                      float contX, float contY, float contW, float contH, float sc, float pz);
void renderItemLook(RenderDevice* dev, WindowInstance& win, State& st, ThemeColors& c,
                    float contX, float contY, float contW, float contH, float sc, float pz);

// ---- ModEdit_Render.cpp / ModEdit_Frame.cpp：整页渲染与输入 ----
void devEditRender(RenderDevice* dev, WindowInstance& win, State& st);
void devEditFrame(WindowInstance& win, State& st, const Vec2& m,
                  bool pressIn, bool relIn, bool held, float wheel, float dt);

// 左栏 4 个页签：**尺寸回到原来的紧凑 36×scale**（字不放大），
// 空位靠「间距均摊」吃掉，而不是把按钮拉大、把字撑大。渲染与命中同源。
inline void layoutSideTabs(State& st, float pad, float sc, float sideY, float sideH, float sideW) {
    const float infoH = 10.0f * sc + 88.0f * sc + 8.0f * sc;    // 文本块（名称/ID/类型/工作区）+ 起排位
    const float y0 = sideY + infoH;
    const int   n = (st.devBaseEditType_ == 1) ? 5 : 4;
    const float btnH = 30.0f * sc, btnGap = 6.0f * sc;
    const float btnBlockH = (float)n * btnH + (float)(n - 1) * btnGap;
    const float btnTop = sideY + sideH - btnBlockH - 12.0f * sc;
    const float region = btnTop - 12.0f * sc - y0;              // 页签可用的整段高度
    const float tabH = 36.0f * sc;                              // 固定紧凑高度（字号不随高度变）
    const float gapV = 8.0f * sc;                               // 间距固定紧凑，不随剩余空间拉开
    const float tabX = pad + 8.0f * sc;
    const float tabW = sideW - 16.0f * sc;
    for (int i = 0; i < 4; i++)
        st.devBaseEditTabs_[i] = Rect(tabX, y0 + (float)i * (tabH + gapV), tabW, tabH);
}

// 【顶栏已删】返回/刷新/保存/(类型)/删除 改到左栏 4 个页签的**下方**竖排。
// 布局与命中同源：渲染和输入块都只调这一个函数，避免「画的按钮和点的按钮不是一处」。
inline void layoutSideButtons(State& st, float pad, float sc, float sideY, float sideH) {
    const float btnH = 30.0f * sc, gap = 6.0f * sc;
    const int n = (st.devBaseEditType_ == 1) ? 5 : 4;          // 道具类多一枚【类型】
    const float totalH = (float)n * btnH + (float)(n - 1) * gap;
    float y = sideY + sideH - totalH - 12.0f * sc;             // 贴左栏最下面
    if (y < sideY + 10.0f * sc) y = sideY + 10.0f * sc;        // 栏太矮时不越过顶部
    float x, w;
    if (st.devBaseEditSideHidden_) {          // 左栏收起：按钮随之收起（不占位、不可点）
        x = -9999.0f;
        w = 0.0f;
    } else {
        x = pad + 8.0f * sc;
        w = std::max(48.0f * sc, st.devBaseEditSideW_ * sc - 16.0f * sc);
    }
    int slot = 0;
    st.devBaseEditTopBtns_[0] = Rect(x, y + (float)slot * (btnH + gap), w, btnH); slot++;
    st.devBaseEditTopBtns_[1] = Rect(x, y + (float)slot * (btnH + gap), w, btnH); slot++;
    st.devBaseEditTopBtns_[2] = Rect(x, y + (float)slot * (btnH + gap), w, btnH); slot++;
    if (st.devBaseEditType_ == 1) {
        st.itemEditTypeBtn_ = Rect(x, y + (float)slot * (btnH + gap), w, btnH);
        slot++;
    }
    st.devBaseEditTopBtns_[3] = Rect(x, y + (float)slot * (btnH + gap), w, btnH);
}

// 左栏收起时把按钮命中区移出屏幕：不画也不响应，避免「隐藏了还能点到下一层」。
inline void clearSideButtons(State& st) {
    for (int i = 0; i < 4; i++)
        st.devBaseEditTopBtns_[i] = Rect(-9999.0f, -9999.0f, 0.0f, 0.0f);
    st.itemEditTypeBtn_ = Rect(-9999.0f, -9999.0f, 0.0f, 0.0f);
}

inline void drawSideButtons(RenderDevice* dev, State& st, const ThemeColors& c, float sc) {
    const float pz = sc / std::max(1e-4f, g_uiCtx.scale);   // 与页面同一缩放比
    wctl::drawBtn(dev, st.devBaseEditTopBtns_[0], u8"< 返回",
                           st.devBaseEditHoverTop_ == 0, kCtlA, 14.0f * pz);
    wctl::drawBtn(dev, st.devBaseEditTopBtns_[1], u8"刷新",
                  st.devBaseEditHoverTop_ == 1, kCtlA, 14.0f * pz);
    wctl::drawBtn(dev, st.devBaseEditTopBtns_[2], u8"保存",
                  st.devBaseEditHoverTop_ == 2, kCtlA, 14.0f * pz);
    if (st.devBaseEditType_ == 1)
        wctl::drawBtn(dev, st.itemEditTypeBtn_, u8"类型", st.itemEditHoverTypeBtn_, kCtlA, 14.0f * pz);
    const char* delLabel = u8"删除";
    if (st.devBaseEditDelCount_ == 1) delLabel = u8"确认删除(2)";
    else if (st.devBaseEditDelCount_ == 2) delLabel = u8"再次确认(1)";
    Rect& r = st.devBaseEditTopBtns_[3];
    const bool hov = (st.devBaseEditHoverTop_ == 3);
    Color bg = c.danger;
    if (st.devBaseEditDelCount_ > 0) bg = Color(c.danger.r, c.danger.g, c.danger.b, 0.95f);
    if (hov) bg = Color(std::min(c.danger.r + 40.0f, 255.0f),
                        std::min(c.danger.g + 40.0f, 255.0f),
                        std::min(c.danger.b + 40.0f, 255.0f), 255.0f);
    drawRoundedRect(dev, r, bg, 6.0f * sc);
    wctl::drawTextScaled(dev, g_uiCtx.font, delLabel, r, c.btnText, 14.0f * pz, 1);
}

}  // namespace moded

}  // namespace ui

