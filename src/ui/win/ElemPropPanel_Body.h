#pragma once
// ElemPropPanel_Body 内部共享头：PropBody 排版器声明（ElemPropPanel_Body.cpp 与 ElemPropPanel_Body2.cpp 共用）。
// 从 ElemPropPanel_Body.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
#include "ElemPropPanel_Internal.h"
#include "core/Text.h"

namespace ui {
namespace elemp {

struct PropBody {
    // 入参（与 drawElemPropBody 同签名）
    RenderDevice* const dev;
    WindowInstance&     win;
    State&              st;
    const Rect&         panel;
    const Rect&         body;
    const float         cw;
    const float         startY;
    const float         alpha;

    // 版式密度（用户口径 2026-12-07）：「紧凑」= 行高/行距/分组高/字号整体缩一档
    const float s;
    const float RH;
    const float RG;
    const float SH;
    const float TX;
    const float labW;

    // 多列网格游标（cols=1 单列；2/3 并排摆，摆满一行才往下走）
    const int   nCol;
    const float colGap;
    float       colWid;
    int         pend;
    float       rowTop;
    float       y;

    PropBody(RenderDevice* d, WindowInstance& win_, State& s_, const Rect& pn, const Rect& bd,
             float c, float sy, float a);

    // ---- 行画法（全面板唯一实现）----
    Rect cellRect(float h);
    void cellDone();
    void fullRow();
    void section(const char* text, int ctl, int secIdx, float topPad);
    void row(const char* label, const char* value, int ctl);
    void numRow(const char* label, const std::string& val, int ctlMinus, int ctlPlus, int ctlVal);
    void dropRowG(const char* label, const char* value, const char* const* items, int n, int selected,
                  int* target, const char* ddId, float valW = 88.0f);
    void dropRow(const char* label, const char* value, int ctl);
    void switchRow(const char* label, bool on, int ctl);
    void colorRow(const char* label, const Color& col, int ctl, int role = 0, bool sysFollow = false);

    // ---- 三页签 ----
    void paintTabCommon();       // 通用：名称 / 图片 / 颜色 / 不透明度 / 宽高 / 位置 / 旋转
    void paintTabOwn();          // 专属：元件 / 矢量 / 文本 / 交互参数表 / 文本内容与字形
    void paintTabOther();        // 其他：选中 UI 的子 ID

    // ---- 通用页分区 ----
    void secBase();
    void secImage();
    void secColorRow();
    void secOpacity();
    void secSizeRows();
    void secPos();
    void secRot();

    // ---- 专属页分区 ----
    void secAsset();
    void secVector();
    void secTextBrief();
    void secKind3();             // 交互控件：模板名 + 参数表逐行（按行类型派发）
    void secTextContent();
    void secTextStyle();

    // ---- 其他页 ----
    void secUiId();

    // ---- 参数行：按类型派发（一种类型一个具名函数）----
    void paintParamChain(const wctl::ParamRow& R, int base, int i);
    void paramNum(const wctl::ParamRow& R, int base);
    void paramOpt2(const wctl::ParamRow& R, int base);
    void paramColor(const wctl::ParamRow& R, int base);
    void paramFont(const wctl::ParamRow& R, int base, int i);
    void paramImage(const wctl::ParamRow& R, int base);
    void paramDrop(const wctl::ParamRow& R, int i);
    void paramBind(const wctl::ParamRow& R, int i);
    void paramToggle(const wctl::ParamRow& R, int base);
    void paintWbButtons(const wctl::ParamRow& R, int i);
    void paintOptList(const wctl::ParamRow& R, int i);
    // ---- 窗口按钮：一行四格（名称 / 图标 / 停留色 / 末格），预设与自定义共用 ----
    struct WbBox {            // 一行的尺寸（全套只算这里一份）
        float gapC = 0.0f, rowH = 0.0f, innerW = 0.0f;
        float iconW = 0.0f, nameW = 0.0f, colorW = 0.0f, actW = 0.0f;
        Color dftHv;          // 默认停留色（跟随主题 accent）
    };
    struct WbCells {          // 一行的四格位置（从左到右唯一一套推导）
        Rect nc, ic, cc, ac;
    };
    struct WbRowRef {         // 这一行画的是哪颗按钮
        bool        preset = false;
        int         idx = -1;         // 在 items 里的下标（预设没存过 = -1）
        int         hitBase = 0;
        WbF         f;
        const char* presetName = "";
    };
    void wbMeasure(WbBox& g);
    WbCells wbCellsOf(const WbBox& g, const Rect& rr);
    void wbDrawRow(const WbBox& g, const WbRowRef& r, int i);
    void wbPaintName(const WbBox& g, const WbRowRef& r, const WbCells& cells, int i);
    void wbPaintIcon(const WbBox& g, const WbRowRef& r, const WbCells& cells);
    void wbPaintColor(const WbBox& g, const WbRowRef& r, const WbCells& cells);
    void wbPaintAct(const WbRowRef& r, const WbCells& cells);
    // ---- 列表型参数的尺寸（量一次，三段共用；段与段只读这里，不再各算一份）----
    struct OptBox {
        int   nItem = 1;
        bool  slotRow = false;         // 分段/页签（按段数摆满槽位）
        bool  perItemColors = false;   // 每段专属颜色（3 行卡片）
        bool  plusCapped = false;      // 「＋」变灰（已满段数）
        float labH = 0.0f, gapY = 0.0f;
        float itemH = 0.0f, itemGap = 0.0f;
        float btnW = 0.0f, btnGap = 0.0f;
        float colH = 0.0f, gapY2 = 0.0f;
        float cardH = 0.0f, plusH = 0.0f, totalH = 0.0f;
        Rect  rr;                      // 整块底板（标题 + 各项 + 加号）
    };
    void optMeasure(const wctl::ParamRow& R, std::vector<std::string>& items, OptBox& g);
    void paintOptItemText(const wctl::ParamRow& R, const OptBox& g, int i, int k, float iy,
                          bool hasItem, bool canEdit, bool editing, const std::string& vt);
    void paintOptItemIcon(const OptBox& g, int i, int k, float iy, bool iconEditing,
                          const std::string& vi);
    void paintOptItemColors(const OptBox& g, int i, int k, float iy,
                            const std::vector<std::string>& sf);
    void paintOptPlus(const OptBox& g, int i, float iy);
    void paramText(const wctl::ParamRow& R, int base, int i);
};

inline PropBody::PropBody(RenderDevice* d, WindowInstance& win_, State& s_, const Rect& pn, const Rect& bd,
                   float c, float sy, float a)
    : dev(d), win(win_), st(s_), panel(pn), body(bd), cw(c), startY(sy), alpha(a),
      s(g_uiCtx.scale),
      RH(kRowH * (s_.compact ? 0.74f : 1.0f)),
      RG(kRowGap * (s_.compact ? 0.50f : 1.0f)),
      SH(kSecH * (s_.compact ? 0.85f : 1.0f)),
      TX(s_.compact ? 12.0f : kTextPx),
      labW(s_.colW),
      nCol(std::min(3, std::max(1, s_.cols))),
      colGap(10.0f * g_uiCtx.scale),
      colWid(0.0f),
      pend(0),
      rowTop(sy),
      y(sy) {
    colWid = (cw - colGap * (float)(nCol - 1)) / (float)nCol;
}

} // namespace elemp
} // namespace ui
