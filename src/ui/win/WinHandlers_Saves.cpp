// AI生成
// ============================================================
// 存档悬浮窗处理器（创建世界表单）
//
// 布局 1:1 参考 UI内核-2 WinHandlers_Saves.cpp renderCreateWorld，
// 交互全走引擎系统派发：
//   - 下拉走 DropdownSystem（g_dropdowns.draw/renderPopups/handlePress/updateHover/handleWheel）
//   - 输入框走 TextInputSystem（焦点/字符流/光标全系统管）
//   - 颜色全走 ThemeColors（零硬编码）
//   - 按钮走 wctl::drawBtn/drawBtnSecondary
// 当前项目无 SaveSystem，"创建"按钮仅关闭窗口（占位）
// ============================================================
#include "WinCommon.h"
#include "WindowInstance.h"
#include "WinControls.h"
#include "WindowManager.h"
#include "LayerStack.h"
#include "DropdownSystem.h"
#include "TextInputSystem.h"
#include "RegionSystem.h"
#include "UiContext.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace ui {

namespace {
const char* const TERRAIN_ITEMS[] = {u8"随机", u8"种子", u8"自定义可视化", u8"自定义脚本"};
constexpr int TERRAIN_COUNT = 4;
const char* const ALGO_ITEMS[] = {u8"简单地形", u8"生物群系", u8"写实地形", u8"平坦世界", u8"自定义地形"};
constexpr int ALGO_COUNT = 5;
const char* const DIFF_ITEMS[] = {u8"经典", u8"极限"};
constexpr int DIFF_COUNT = 2;

inline Color withAlpha(const Color& c, float a) { return Color(c.r, c.g, c.b, a); }

void drawFieldLabel(RenderDevice* dev, float x, float y, const char* text, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    wctl::drawTextScaled(dev, g_uiCtx.font, text, Rect(Vec2(x, y), Vec2(80.0f * s, 20.0f * s)),
                         withAlpha(c.text, alpha), 14.0f, 0);
}
} // namespace

// ============================================================
// 创建世界（handler_create_world）
// ============================================================
namespace cw {
struct State {
    EditText nameEdit   {u8"", 128, TEXT_ANY};
    EditText seedEdit   {u8"输入种子...", 64, TEXT_ANY};
    EditText heightEdit {u8"", 16, TEXT_INT};
    EditText yMinEdit   {u8"", 16, TEXT_INT};
    EditText yMaxEdit   {u8"", 16, TEXT_INT};
    int  worldMode    = 0;     // 0=生存 1=创造
    int  terrainType  = 0;
    int  terrainAlgo  = 0;
    int  difficulty   = 0;
    bool inited       = false;
    Rect modeBtns[2], createBtn, cancelBtn;
    Rect nameInput, seedInput, heightInput, yMinInput, yMaxInput;
    Rect terrainCombo, algoCombo, diffCombo;
    bool hoverCreate = false, hoverCancel = false;
    bool hoverMode[2] = {false, false};
};
} // namespace cw

void renderCreateWorld(RenderDevice* dev, WindowInstance& win, float alpha) {
    ThemeColors& c = currentColors();
    float s = g_uiCtx.scale;
    cw::State& st = win.getState<cw::State>();
    if (!st.inited) {
        st.nameEdit.buf   = u8"新世界";
        st.heightEdit.buf = "2";
        st.yMinEdit.buf   = "-100";
        st.yMaxEdit.buf   = "256";
        st.inited = true;
    }

    float x = win.x + 24.0f * s;
    float w = win.w - 48.0f * s;
    float y = win.y + 16.0f * s;

    // 标题 + 分隔线
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"创建世界", Rect(Vec2(x, y), Vec2(w, 28.0f * s)),
                         withAlpha(c.title, alpha), 18.0f, 0);
    y += 36.0f * s;
    drawRect(dev, Rect(Vec2(x, y), Vec2(w, 1.0f * s)), withAlpha(c.inputBorder, alpha));
    y += 14.0f * s;

    // 模式（2 卡片按钮：生存/创造）
    drawFieldLabel(dev, x, y, u8"模式", alpha);
    float modeX = x + 80.0f * s;
    for (int m = 0; m < 2; m++) {
        st.modeBtns[m] = Rect(Vec2(modeX + m * (110.0f * s + 8.0f * s), y - 2.0f * s),
                              Vec2(110.0f * s, 36.0f * s));
        bool sel = (st.worldMode == m);
        Color bg = sel ? withAlpha(c.accent, alpha)
                       : withAlpha(st.hoverMode[m] ? surfaceCardHover(c) : surfaceCard(c), alpha);
        Color bd = sel ? withAlpha(c.accent, alpha) : withAlpha(c.listBorder, alpha);
        drawRoundedRect(dev, st.modeBtns[m], bg, 6.0f * s);
        drawRoundedBorder(dev, st.modeBtns[m], bd, 1.0f * s, 6.0f * s);
        wctl::drawTextScaled(dev, g_uiCtx.font, m == 0 ? u8"生存" : u8"创造", st.modeBtns[m],
                             sel ? withAlpha(c.btnText, alpha) : withAlpha(c.text, alpha), 15.0f, 1);
    }
    y += 48.0f * s;

    // 名称
    drawFieldLabel(dev, x, y, u8"名称", alpha);
    st.nameInput = Rect(Vec2(x + 80.0f * s, y - 2.0f * s), Vec2(w - 80.0f * s, 28.0f * s));
    bool nf = g_winMgr.textInput().focused(st.nameEdit);
    wctl::drawInput(dev, st.nameInput, st.nameEdit.buf.c_str(), st.nameEdit.placeholder.c_str(),
                    nf, nf && g_winMgr.textInput().caretOn(), alpha, 14.0f, nf ? st.nameEdit.caret : -1);
    y += 40.0f * s;

    // 地形（下拉；地形=种子时显示种子输入框）
    drawFieldLabel(dev, x, y, u8"地形", alpha);
    st.terrainCombo = Rect(Vec2(x + 80.0f * s, y - 2.0f * s), Vec2(200.0f * s, 28.0f * s));
    g_dropdowns.draw(dev, win, { st.terrainCombo, TERRAIN_ITEMS, TERRAIN_COUNT,
                                  st.terrainType, &st.terrainType, nullptr, "cw_terrain",
                                  28.0f * s, g_uiCtx.font, win.y, win.y + win.h }, alpha);
    if (st.terrainType == 1) {
        st.seedInput = Rect(Vec2(st.terrainCombo.pos.x + st.terrainCombo.size.x + 8.0f * s, y - 2.0f * s),
                            Vec2(140.0f * s, 28.0f * s));
        bool sf = g_winMgr.textInput().focused(st.seedEdit);
        wctl::drawInput(dev, st.seedInput, st.seedEdit.buf.c_str(), st.seedEdit.placeholder.c_str(),
                        sf, sf && g_winMgr.textInput().caretOn(), alpha, 14.0f, sf ? st.seedEdit.caret : -1);
    }
    y += 40.0f * s;

    // 算法（下拉）
    drawFieldLabel(dev, x, y, u8"算法", alpha);
    st.algoCombo = Rect(Vec2(x + 80.0f * s, y - 2.0f * s), Vec2(200.0f * s, 28.0f * s));
    g_dropdowns.draw(dev, win, { st.algoCombo, ALGO_ITEMS, ALGO_COUNT,
                                  st.terrainAlgo, &st.terrainAlgo, nullptr, "cw_algo",
                                  28.0f * s, g_uiCtx.font, win.y, win.y + win.h }, alpha);
    y += 40.0f * s;

    // 高度（输入框 + Y最大值显示 + 高性能警告）
    drawFieldLabel(dev, x, y, u8"高度", alpha);
    st.heightInput = Rect(Vec2(x + 80.0f * s, y - 2.0f * s), Vec2(80.0f * s, 28.0f * s));
    bool hf = g_winMgr.textInput().focused(st.heightEdit);
    wctl::drawInput(dev, st.heightInput, st.heightEdit.buf.c_str(), u8"",
                    hf, hf && g_winMgr.textInput().caretOn(), alpha, 14.0f, hf ? st.heightEdit.caret : -1);
    int heightMul = std::atoi(st.heightEdit.buf.c_str());
    if (heightMul < 1) heightMul = 1;
    if (heightMul > 100) heightMul = 100;
    char yMaxLbl[64];
    std::snprintf(yMaxLbl, sizeof(yMaxLbl), u8"Y最大值: %d", 128 * heightMul);
    wctl::drawTextScaled(dev, g_uiCtx.font, yMaxLbl,
                         Rect(Vec2(st.heightInput.pos.x + 92.0f * s, y - 2.0f * s), Vec2(160.0f * s, 28.0f * s)),
                         withAlpha(c.text, alpha), 13.0f, 0);
    if (heightMul >= 3) {
        char warn[128];
        std::snprintf(warn, sizeof(warn), u8"警告: 高度 %d 需要高性能硬件，开发者不维护相关问题！", heightMul);
        wctl::drawTextScaled(dev, g_uiCtx.font, warn,
                             Rect(Vec2(x, y + 30.0f * s), Vec2(w, 20.0f * s)),
                             withAlpha(c.danger, alpha), 13.0f, 0);
        y += 24.0f * s;
    }
    y += 40.0f * s;

    // 难度（仅生存模式）
    if (st.worldMode == 0) {
        drawFieldLabel(dev, x, y, u8"难度", alpha);
        st.diffCombo = Rect(Vec2(x + 80.0f * s, y - 2.0f * s), Vec2(120.0f * s, 28.0f * s));
        g_dropdowns.draw(dev, win, { st.diffCombo, DIFF_ITEMS, DIFF_COUNT,
                                      st.difficulty, &st.difficulty, nullptr, "cw_diff",
                                      28.0f * s, g_uiCtx.font, win.y, win.y + win.h }, alpha);
        y += 40.0f * s;
    }

    // Y 范围（2 输入框）
    drawFieldLabel(dev, x, y, u8"Y范围", alpha);
    st.yMinInput = Rect(Vec2(x + 80.0f * s, y - 2.0f * s), Vec2(80.0f * s, 28.0f * s));
    bool yf1 = g_winMgr.textInput().focused(st.yMinEdit);
    wctl::drawInput(dev, st.yMinInput, st.yMinEdit.buf.c_str(), u8"",
                    yf1, yf1 && g_winMgr.textInput().caretOn(), alpha, 14.0f, yf1 ? st.yMinEdit.caret : -1);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"~",
                         Rect(Vec2(st.yMinInput.pos.x + 88.0f * s, y - 2.0f * s), Vec2(16.0f * s, 28.0f * s)),
                         withAlpha(c.text, alpha), 14.0f, 1);
    st.yMaxInput = Rect(Vec2(st.yMinInput.pos.x + 104.0f * s, y - 2.0f * s), Vec2(80.0f * s, 28.0f * s));
    bool yf2 = g_winMgr.textInput().focused(st.yMaxEdit);
    wctl::drawInput(dev, st.yMaxInput, st.yMaxEdit.buf.c_str(), u8"",
                    yf2, yf2 && g_winMgr.textInput().caretOn(), alpha, 14.0f, yf2 ? st.yMaxEdit.caret : -1);
    wctl::drawTextScaled(dev, g_uiCtx.font, u8"(-1=无上限)",
                         Rect(Vec2(st.yMaxInput.pos.x + 88.0f * s, y - 2.0f * s), Vec2(120.0f * s, 28.0f * s)),
                         withAlpha(c.text, alpha), 13.0f, 0);

    // 底部按钮（取消 + 创建）
    float btnY = win.y + win.h - 48.0f * s;
    float btnW = 100.0f * s, btnH = 36.0f * s;
    st.createBtn = Rect(Vec2(win.x + win.w - btnW - 24.0f * s, btnY), Vec2(btnW, btnH));
    st.cancelBtn = Rect(Vec2(st.createBtn.pos.x - btnW - 8.0f * s, btnY), Vec2(btnW, btnH));
    wctl::drawBtnSecondary(dev, st.cancelBtn, u8"取消", st.hoverCancel, alpha, 15.0f);
    wctl::drawBtn(dev, st.createBtn, u8"创建", st.hoverCreate, alpha, 15.0f);

    // 下拉浮层（系统派发：DropdownSystem 统一画，覆盖下方内容；最后绘制）
    g_dropdowns.renderPopups(dev, win, alpha);
}

bool clickCreateWorld(WindowInstance& win, const Vec2& m) {
    cw::State& st = win.getState<cw::State>();

    // 下拉优先（系统管展开/收起/选中写值）
    if (g_dropdowns.handlePress(win, m).consumed) return true;

    // 创建/取消按钮（当前项目无 SaveSystem，"创建"仅关闭窗口）
    if (st.createBtn.contains(m)) {
        g_winMgr.textInput().blurAll();
        g_layerStack.closeWindow(win.id);
        return true;
    }
    if (st.cancelBtn.contains(m)) {
        g_winMgr.textInput().blurAll();
        g_layerStack.closeWindow(win.id);
        return true;
    }
    // 模式切换
    for (int m2 = 0; m2 < 2; m2++)
        if (st.modeBtns[m2].contains(m)) { st.worldMode = m2; return true; }
    // 输入框聚焦
    if (st.nameInput.contains(m))   { g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.nameEdit);   g_winMgr.textInput().placeCaret(st.nameEdit, st.nameInput, m.x);   return true; }
    if (st.terrainType == 1 && st.seedInput.contains(m)) { g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.seedEdit); g_winMgr.textInput().placeCaret(st.seedEdit, st.seedInput, m.x); return true; }
    if (st.heightInput.contains(m)) { g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.heightEdit); g_winMgr.textInput().placeCaret(st.heightEdit, st.heightInput, m.x); return true; }
    if (st.yMinInput.contains(m))   { g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.yMinEdit);   g_winMgr.textInput().placeCaret(st.yMinEdit, st.yMinInput, m.x);   return true; }
    if (st.yMaxInput.contains(m))   { g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, st.yMaxEdit);   g_winMgr.textInput().placeCaret(st.yMaxEdit, st.yMaxInput, m.x);   return true; }
    // 空白点击：失焦提交
    g_winMgr.textInput().blurAll();
    return false;
}

void hoverCreateWorld(WindowInstance& win, const Vec2& m) {
    cw::State& st = win.getState<cw::State>();
    st.hoverCreate = st.createBtn.contains(m);
    st.hoverCancel = st.cancelBtn.contains(m);
    for (int m2 = 0; m2 < 2; m2++) st.hoverMode[m2] = st.modeBtns[m2].contains(m);
    g_dropdowns.updateHover(win, m);
}

bool wheelCreateWorld(WindowInstance& win, const Vec2& m, float delta) {
    return g_dropdowns.handleWheel(win, m, delta);
}

} // namespace ui
