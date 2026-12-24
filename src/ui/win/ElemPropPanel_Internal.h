// 元素属性面板内部头（elemp 命名空间单源）
//
// 由原 ElemPropPanel.cpp 拆出：版式常量 / 主题色取色 / 下拉与步进辅助 /
// 窗口按钮字段读写 / 命中登记与图标画法，以及跨文件函数声明。
// 拆分文件：ElemPropPanel（框架：面板矩形/覆盖判定/渲染入口/值域收敛）
//           ElemPropPanel_Body（三页签内容渲染）
//           ElemPropPanel_Click（点击交互）
//           ElemPropPanel_Drag（拖动/释放/滚轮）。
// 纯搬家：函数体与拆分前逐字一致，行为零变化。
#pragma once

#include "ElemPropPanel.h"
#include "UiContext.h"
#include "RegionSystem.h"     // 滚动/裁剪/滚动条的唯一实现（业务不再自建）
#include "DropdownSystem.h"   // 下拉弹层/滚动/命中的唯一实现（按钮外观可自绘）
#include "WinControls.h"
#include "WinHandlers.h"      // ColorItemValue（颜色参数串里的令牌到系统现查）
#include "ImageSystem.h"
#include "WindowManager.h"
#include "../Element.h"
#include "../Theme.h"
#include "core/CrashReporter.h"
#include "platform/iface/IFileSystem.hpp"
#include "platform/iface/IFileDialog.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "core/Assets.h"   // UI_ICON 图标目录单源

namespace ui {
namespace elemp {


constexpr float kPanelW   = 372.0f;   // 面板宽（逻辑）
constexpr float kPad      = 16.0f;    // 外边距
constexpr float kHeadH    = 46.0f;    // 标题栏
constexpr float kRailW    = 78.0f;    // 左侧竖排标签栏
constexpr float kRowH     = 44.0f;    // 一行控件（灰色圆角条）
constexpr float kRowGap   = 12.0f;
constexpr float kSecH     = 34.0f;    // 分组标题
constexpr float kRadius   = 10.0f;
constexpr float kRowR     = 8.0f;
constexpr float kPreviewH = 172.0f;   // 图片预览框
constexpr float kTextPx   = 14.0f;

// 颜色行的显示写法：0 = `#RRGGBBAA`（数字颜色-透明）、1 = `(R,G,B,A)`（0..255，A=透明）。
// 点颜色值文本切换，全局记一份（所有颜色行 + 沙盘色块文字同时切），不写进元素存档。
#define g_colFmt wctl::g_ctlColorFmt

// 调色板令牌：原来 6 个局部常量（pCard()/pRow()/pLine()/pInk()/pSub()/pBlue()，固定浅色、
// 不跟暗色主题）统一改走 ThemeColors —— 全项目「颜色不硬编码」零例外。
// 映射保持白卡观感：卡片底 = listBg（默认主题纯白）、行底 = bg2（浅灰）、
// 描边 = groupBorder、正文 = text、次要 = text×0.6、强调 = accent。
// 主题切换时自动跟随（切暗色主题时面板也跟着变深，属「跟主题走」的预期行为）。
inline Color pCard() { return currentColors().listBg; }       // 白卡底（默认主题=纯白）
inline Color pRow()  { return currentColors().btnBg1; }       // 行底：浅灰（用 bg2 会和白卡几乎无对比，行看不清）
inline Color pLine() { return currentColors().groupBorder; }
inline Color pInk()  { return currentColors().text; }
inline Color pSub()  {
    const Color t = currentColors().text;
    return Color(t.r, t.g, t.b, 0.60f);
}
inline Color pBlue() { return currentColors().accent; }

inline Color withA(const Color& c, float a) { return Color(c.r, c.g, c.b, c.a * a); }

// ---- 下拉选项表（单源在这里；字体选项来自磁盘扫描结果，不硬编码）----
inline const char* const* dropItems(const State& st, int ctl, int& n) {
    static const char* kPos[2]   = { u8"相对坐标（3×3）", u8"相对坐标（5×5）" };
    static const char* kWeight[2] = { u8"常规", u8"粗体" };
    static const char* kType[2]   = { u8"标准文本", u8"特效文本" };
    static const char* kAuto[2]   = { u8"自动大小", u8"自动宽度和高度" };
    static const char* kShape[8]  = { u8"方形", u8"圆形", u8"三角形", u8"多边形",
                                      u8"菱形", u8"五角星", u8"箭头", u8"胶囊" };
    switch (ctl) {
    case kCtlPosMode:  n = 2; return kPos;
    case kCtlWeight:   n = 2; return kWeight;
    case kCtlTextType: n = 2; return kType;
    case kCtlAutoSize: n = 2; return kAuto;
    case kCtlShape:    n = 8; return kShape;
    case kCtlVRoundMode: {
        static const char* kRM[3] = { u8"跟随系统（派发）", u8"自定义（四角 px）", u8"跟随放大" };
        n = 3; return kRM;
    }
    case kCtlFontDrop: {
        static thread_local std::vector<const char*> v;
        v.clear();
        for (const std::string& f : st.v.fontNames) v.push_back(f.c_str());
        n = (int)v.size();             // 不再钳 4 项：弹层已支持滚动（字体 9+ 档）
        return v.empty() ? nullptr : v.data();
    }
    default:           n = 0; return nullptr;
    }
}

// 模式下拉：两项压在 grid 上（posMode 一律 0 = 相对坐标），这里就是唯一的换算口
//   0 相对坐标（3×3）；1 相对坐标（5×5）
//   「绝对坐标」已从选项里去掉（用户口径 2026-12-05）：它不跟比例适配，与画布百分比模型冲突。
//   老工程里 posMode==1 的元素在读档时一次性折成相对坐标（位置不动），见 wiPagesLoadAll。
inline int posDropOf(const State& st) {
    return (st.v.grid == 5) ? 1 : 0;
}

inline int dropCur(const State& st, int ctl) {
    if (ctl == kCtlPosMode)  return posDropOf(st);
    if (ctl == kCtlWeight)   return st.v.weight;
    if (ctl == kCtlTextType) return st.v.textType;
    if (ctl == kCtlAutoSize) return st.v.autoSize;
    if (ctl == kCtlFontDrop) return st.v.fontCur;
    if (ctl == kCtlShape)    return std::min(6, std::max(0, st.v.shape - 1));   // 1..7 → 0..6
    if (ctl == kCtlVRoundMode) return std::min(2, std::max(0, st.v.vmode));
    return 0;
}

inline void dropSet(State& st, int ctl, int i) {
    if (ctl == kCtlPosMode) {
        st.v.posMode = 0;                       // 只有相对坐标（画布百分比 + 锚点）
        st.v.grid    = (i == 1) ? 5 : 3;
    }
    else if (ctl == kCtlWeight)   st.v.weight = i;
    else if (ctl == kCtlTextType) st.v.textType = i;
    else if (ctl == kCtlAutoSize) st.v.autoSize = i;
    else if (ctl == kCtlFontDrop) {
        st.v.fontCur = i;
        if (i >= 0 && i < (int)st.v.fontRels.size()) st.v.fontPath = st.v.fontRels[(size_t)i];
    }
    else if (ctl == kCtlShape) st.v.shape = i + 1;      // 0..7 → 1..8（方形/圆/三角/多边形/菱形/五角星/箭头/胶囊）
    else if (ctl == kCtlVRoundMode) {
        st.v.vmode = std::min(2, std::max(0, i));
        if (st.v.vmode == 2 && st.v.vround < 0.0f) st.v.vround = 0.25f;
        if (st.v.vmode == 1) for (int k = 0; k < 4; k++) if (st.v.vpx[k] < 0.0f) st.v.vpx[k] = 16.0f;
    }
    else return;
    st.dirty = true;
}

// 固定下拉 → 值槽下标（State::ddVal/ddSeen 用；-1 = 不认识）
inline int dropSlotOf(int ctl) {
    switch (ctl) {
    case kCtlPosMode:  return 0;
    case kCtlWeight:   return 3;
    case kCtlTextType: return 4;
    case kCtlAutoSize: return 5;
    case kCtlFontDrop: return 6;
    case kCtlShape:    return 7;
    case kCtlVRoundMode: return 8;
    default:           return -1;
    }
}

// 值槽 ↔ Values 双向同步（单源仍是 Values）：
//   槽被系统改过（≠ 上次同步值）→ 说明用户选了新项 → 写回 Values；
//   否则把 Values 的当前值灌回槽（换元素/外部改值时刷新显示）。
inline void syncDropSlot(State& st, int ctl, int& slotVal, int& slotSeen) {
    if (slotVal != slotSeen) {
        dropSet(st, ctl, slotVal);
        slotSeen = slotVal;
    } else {
        slotVal = dropCur(st, ctl);
        slotSeen = slotVal;
    }
}

// 数值字段当前值 → 进入编辑时的初始文本
// 像素偏移 ↔ 相对画板百分比（50% = 画板中心；父级尺寸是唯一换算依据）
inline float pctOfDx(float dx, float boardW) { return dx / std::max(1.0f, boardW) * 100.0f + 50.0f; }
inline float dxOfPct(float pct, float boardW) { return (pct - 50.0f) * 0.01f * boardW; }

// 方形逐角控件：四角各一 triplet（- / 值 / +），id 连号，角序 = 右上 右下 左下 左上。
// cornerOf 的实现在 ElemPropPanel.cpp（面板外也要认这四个角，声明在 ElemPropPanel.h）。
inline bool isCornerMinusCtl(int ctl) { return cornerOf(ctl) >= 0 && (ctl - kCtlC0Minus) % 3 == 0; }
inline bool isCornerPlusCtl(int ctl)  { return cornerOf(ctl) >= 0 && (ctl - kCtlC0Minus) % 3 == 1; }
inline bool isCornerValCtl(int ctl)   { return cornerOf(ctl) >= 0 && (ctl - kCtlC0Minus) % 3 == 2; }

// 一个角的圆润值走一步（-1 跟随 ↔ 0..1 自定义，一步 5%）：面板加减、拖动、整体行共用这一份规则
inline float stepCornerRound(float v, int steps) {
    if (steps > 0)
        return (v < 0.0f) ? wi::kRoundMin
                          : std::min(wi::kRoundMax, v + wi::kRoundStep * (float)steps);
    v += wi::kRoundStep * (float)steps;
    return (v < 0.0f) ? wi::kRoundFollow : v;      // 越过尖角(0)再往下 = 回跟随
}

inline std::string numTextFor(const State& st, int ctl) {
    switch (ctl) {    case kCtlOpVal:  return std::to_string(st.v.opacity);
    case kCtlWVal:   return std::to_string((int)std::round(st.v.w));
    case kCtlHVal:   return std::to_string((int)std::round(st.v.h));
    case kCtlXVal:   return std::to_string((int)std::round(st.v.dx - st.v.ox));
    case kCtlYVal:   return std::to_string((int)std::round(st.v.dy - st.v.oy));
    case kCtlRxVal:  { char b[32]; snprintf(b, sizeof(b), "%.2f", pctOfDx(st.v.dx - st.v.ox, st.v.boardW)); return b; }
    case kCtlRyVal:  { char b[32]; snprintf(b, sizeof(b), "%.2f", pctOfDx(st.v.dy - st.v.oy, st.v.boardH)); return b; }
    case kCtlAbsXVal: {                        // 绝对距离：px 或在「%」单位下显示（按画布该轴长度的百分比）
        if (st.absUnitPct) { char b[32]; snprintf(b, sizeof(b), "%.2f", st.v.absDx / std::max(1.0f, st.v.boardW) * 100.0f); return b; }
        return std::to_string((int)std::round(st.v.absDx));
    }
    case kCtlAbsYVal: {
        if (st.absUnitPct) { char b[32]; snprintf(b, sizeof(b), "%.2f", st.v.absDy / std::max(1.0f, st.v.boardH) * 100.0f); return b; }
        return std::to_string((int)std::round(st.v.absDy));
    }
    case kCtlAngVal: return std::to_string((int)std::round(st.v.ang));
    case kCtlFontSizeVal: return std::to_string((int)std::round(st.v.fontSize));
    case kCtlLineGapVal:  return std::to_string((int)std::round(st.v.lineGap));
    case kCtlCharGapVal:  return std::to_string((int)std::round(st.v.charGap));
    case kCtlStrokeVal:   if (st.v.kind == 1 && (st.v.vstrokeWidthSys || st.v.strokeW < 0.0f)) return u8"系统派发"; return std::to_string((int)std::round(st.v.strokeW));
    case kCtlShadowDistVal: return std::to_string((int)std::round(st.v.shadowDist));
    case kCtlShadowAngVal:  return std::to_string((int)std::round(st.v.shadowAng));
    case kCtlWeightVal:   return std::to_string(st.v.weight);
    case kCtlWvVal:        return std::to_string((int)std::round(st.v.wVal));
    case kCtlWvIdx:        return std::to_string(st.v.wIdx + 1);     // 从 1 起显示，跟人说话一致
    case kCtlVRoundVal: {
        if (st.v.vmode == 0) return u8"系统";
        if (st.v.vmode == 1) {
            const float p = (st.v.vpx[0] >= 0.0f) ? st.v.vpx[0] : 16.0f;
            return std::to_string((int)std::round(p)) + "px";
        }
        const float u = (st.v.vround < 0.0f) ? 0.25f : st.v.vround;
        return std::to_string((int)std::round(u * wi::kRoundPct)) + "%";
    }
    case kCtlC0Val: case kCtlC1Val: case kCtlC2Val: case kCtlC3Val: {
        const int ci = cornerOf(ctl);
        if (st.v.vmode == 1) {
            const float p = st.v.vpx[ci];
            return (p < 0.0f) ? u8"系统" : std::to_string((int)std::round(p)) + "px";
        }
        const float v = st.v.crn[ci];
        return (v < 0.0f) ? u8"跟随"
             : std::to_string((int)std::round(v * wi::kRoundPct)) + "%";
    }
    case kCtlVSidesVal:    return std::to_string(st.v.vsides);
    default:         return std::string();
    }
}

// ---- 加减钮：一个「步进」入口（点击 = 一步；按住左右拖 = 连续步进）----
inline bool isStepCtl(int ctl) {
    return ctl == kCtlOpMinus || ctl == kCtlOpPlus ||
           ctl == kCtlWMinus  || ctl == kCtlWPlus  ||
           ctl == kCtlHMinus  || ctl == kCtlHPlus  ||
           ctl == kCtlXMinus  || ctl == kCtlXPlus  ||
           ctl == kCtlYMinus  || ctl == kCtlYPlus  ||
           ctl == kCtlRxMinus || ctl == kCtlRxPlus ||
           ctl == kCtlRyMinus || ctl == kCtlRyPlus ||
           ctl == kCtlAbsXMinus || ctl == kCtlAbsXPlus ||
           ctl == kCtlAbsYMinus || ctl == kCtlAbsYPlus ||
           ctl == kCtlAngMinus || ctl == kCtlAngPlus ||
           ctl == kCtlFontSizeMinus || ctl == kCtlFontSizePlus ||
           ctl == kCtlLineGapMinus  || ctl == kCtlLineGapPlus  ||
           ctl == kCtlCharGapMinus  || ctl == kCtlCharGapPlus  ||
           ctl == kCtlStrokeMinus   || ctl == kCtlStrokePlus ||
           ctl == kCtlWeightMinus   || ctl == kCtlWeightPlus ||
           ctl == kCtlWvValMinus     || ctl == kCtlWvValPlus ||
           ctl == kCtlWvIdxMinus     || ctl == kCtlWvIdxPlus ||
           ctl == kCtlVRoundMinus    || ctl == kCtlVRoundPlus ||
           ctl == kCtlVSidesMinus    || ctl == kCtlVSidesPlus ||
           ctl == kCtlShadowDistMinus || ctl == kCtlShadowDistPlus ||
           ctl == kCtlShadowAngMinus  || ctl == kCtlShadowAngPlus ||
           isCornerMinusCtl(ctl)     || isCornerPlusCtl(ctl);
}

inline int stepFieldOf(int ctl) {
    switch (ctl) {
    case kCtlOpMinus:  case kCtlOpPlus:  return kCtlOpVal;
    case kCtlWMinus:   case kCtlWPlus:   return kCtlWVal;
    case kCtlHMinus:   case kCtlHPlus:   return kCtlHVal;
    case kCtlXMinus:   case kCtlXPlus:   return kCtlXVal;
    case kCtlYMinus:   case kCtlYPlus:   return kCtlYVal;
    case kCtlRxMinus:  case kCtlRxPlus:  return kCtlRxVal;
    case kCtlRyMinus:  case kCtlRyPlus:  return kCtlRyVal;
    case kCtlAbsXMinus: case kCtlAbsXPlus: return kCtlAbsXVal;
    case kCtlAbsYMinus: case kCtlAbsYPlus: return kCtlAbsYVal;
    case kCtlAngMinus: case kCtlAngPlus: return kCtlAngVal;
    case kCtlFontSizeMinus: case kCtlFontSizePlus: return kCtlFontSizeVal;
    case kCtlLineGapMinus:  case kCtlLineGapPlus:  return kCtlLineGapVal;
    case kCtlCharGapMinus:  case kCtlCharGapPlus:  return kCtlCharGapVal;
    case kCtlStrokeMinus:   case kCtlStrokePlus:   return kCtlStrokeVal;
    case kCtlWeightMinus:   case kCtlWeightPlus:   return kCtlWeightVal;
    case kCtlWvValMinus:     case kCtlWvValPlus:     return kCtlWvVal;
    case kCtlWvIdxMinus:     case kCtlWvIdxPlus:     return kCtlWvIdx;
    case kCtlVRoundMinus:    case kCtlVRoundPlus:    return kCtlVRoundVal;
    case kCtlVSidesMinus:    case kCtlVSidesPlus:    return kCtlVSidesVal;
    case kCtlC0Minus: case kCtlC0Plus: return kCtlC0Val;
    case kCtlC1Minus: case kCtlC1Plus: return kCtlC1Val;
    case kCtlC2Minus: case kCtlC2Plus: return kCtlC2Val;
    case kCtlC3Minus: case kCtlC3Plus: return kCtlC3Val;
    case kCtlShadowDistMinus: case kCtlShadowDistPlus: return kCtlShadowDistVal;
    case kCtlShadowAngMinus:  case kCtlShadowAngPlus:  return kCtlShadowAngVal;
    default: return 0;
    }
}

inline int stepDirOf(int ctl) {
    switch (ctl) {
    case kCtlOpPlus:  case kCtlWPlus:  case kCtlHPlus:
    case kCtlXPlus:   case kCtlYPlus:  case kCtlRxPlus:
    case kCtlRyPlus:  case kCtlAngPlus:
    case kCtlAbsXPlus: case kCtlAbsYPlus:
    case kCtlFontSizePlus: case kCtlLineGapPlus:
    case kCtlCharGapPlus:  case kCtlStrokePlus:  return +1;
    case kCtlWeightPlus: return +1;
    case kCtlWvValPlus: case kCtlWvIdxPlus: return +1;
    case kCtlVRoundPlus: case kCtlVSidesPlus: return +1;
    case kCtlC0Plus: case kCtlC1Plus: case kCtlC2Plus: case kCtlC3Plus: return +1;
    case kCtlShadowDistPlus: case kCtlShadowAngPlus: return +1;
    default: return -1;
    }
}

// steps 可正可负（拖动时按位移一次补多步）
inline void stepAdd(State& st, int field, int steps) {
    if (!steps) return;
    switch (field) {
    case kCtlOpVal:
        st.v.opacity = std::min(100, std::max(0, st.v.opacity + 5 * steps));
        break;
    case kCtlWVal:
        st.v.w = std::min(8192.0f, std::max(4.0f, st.v.w + 4.0f * (float)steps));
        break;
    case kCtlHVal:
        st.v.h = std::min(8192.0f, std::max(4.0f, st.v.h + 4.0f * (float)steps));
        break;
    case kCtlXVal:
        st.v.dx = std::min(8192.0f, std::max(-8192.0f, st.v.dx + 4.0f * (float)steps));
        break;
    case kCtlYVal:
        st.v.dy = std::min(8192.0f, std::max(-8192.0f, st.v.dy + 4.0f * (float)steps));
        break;
    case kCtlRxVal: {
        const float p = pctOfDx(st.v.dx - st.v.ox, st.v.boardW);
        st.v.dx = st.v.ox + dxOfPct(std::min(100.0f, std::max(0.0f, p + 0.5f * (float)steps)), st.v.boardW);
        break;
    }
    case kCtlRyVal: {
        const float p = pctOfDx(st.v.dy - st.v.oy, st.v.boardH);
        st.v.dy = st.v.oy + dxOfPct(std::min(100.0f, std::max(0.0f, p + 0.5f * (float)steps)), st.v.boardH);
        break;
    }
    case kCtlAngVal:
        st.v.ang = std::fmod(std::fmod(st.v.ang + (float)steps, 360.0f) + 360.0f, 360.0f);
        break;
    case kCtlAbsXVal:                          // 绝对距离：px 一步 1px / % 一步 千分之一（0.1%），±8000
        if (st.absUnitPct)
            st.v.absDx = std::min(8000.0f, std::max(-8000.0f,
                st.v.absDx + 0.001f * std::max(1.0f, st.v.boardW) * (float)steps));
        else
            st.v.absDx = std::min(8000.0f, std::max(-8000.0f, st.v.absDx + 1.0f * (float)steps));
        break;
    case kCtlAbsYVal:
        if (st.absUnitPct)
            st.v.absDy = std::min(8000.0f, std::max(-8000.0f,
                st.v.absDy + 0.001f * std::max(1.0f, st.v.boardH) * (float)steps));
        else
            st.v.absDy = std::min(8000.0f, std::max(-8000.0f, st.v.absDy + 1.0f * (float)steps));
        break;
    case kCtlFontSizeVal:
        st.v.fontSize = std::min(400.0f, std::max(6.0f, st.v.fontSize + 2.0f * (float)steps));
        break;
    case kCtlLineGapVal:
        st.v.lineGap = std::min(400.0f, std::max(-40.0f, st.v.lineGap + 1.0f * (float)steps));
        break;
    case kCtlCharGapVal:
        st.v.charGap = std::min(200.0f, std::max(-20.0f, st.v.charGap + 1.0f * (float)steps));
        break;
    case kCtlStrokeVal:
        if (st.v.kind == 1 && st.v.vstrokeWidthSys) {
            if (steps > 0) { st.v.vstrokeWidthSys = false; st.v.strokeW = 1.0f + 0.5f * (float)(steps - 1); }
            break;
        }
        {
            const float nw = st.v.strokeW + 1.0f * (float)steps;
            if (st.v.kind == 1 && nw < 0.0f) { st.v.vstrokeWidthSys = true; st.v.strokeW = 0.0f; break; }
            st.v.strokeW = std::min(40.0f, std::max(0.0f, nw));
        }
        break;
    case kCtlShadowDistVal:
        st.v.shadowDist = std::min(64.0f, std::max(0.0f, st.v.shadowDist + 1.0f * (float)steps));
        break;
    case kCtlShadowAngVal:
        st.v.shadowAng = std::fmod(std::fmod(st.v.shadowAng + 5.0f * (float)steps, 360.0f) + 360.0f, 360.0f);
        break;
    case kCtlWeightVal:
        st.v.weight = std::min(900, std::max(100, st.v.weight + 100 * steps));
        break;
    case kCtlWvVal:                            // 滑动条 0..100 / 计数器数值
        st.v.wVal = std::min(st.v.tpl == 1 ? 100.0f : 999.0f,
                             std::max(0.0f, st.v.wVal + (float)steps));
        break;
    case kCtlWvIdx: {                          // 选中项：0..(分段数-1)
        const int n = std::max(2, st.v.wSegs > 0 ? st.v.wSegs : 3);
        st.v.wIdx = std::min(n - 1, std::max(0, st.v.wIdx + steps));
        break;
    }
    case kCtlVRoundVal: {
        if (st.v.vmode == 0) break;
        if (st.v.vmode == 1) {
            float p = (st.v.vpx[0] >= 0.0f) ? st.v.vpx[0] : 16.0f;
            p = std::min(std::max(1.0f, std::max(st.v.w, st.v.h) * 0.5f), std::max(0.0f, p + 2.0f * (float)steps));
            st.v.vpx[0] = p;
            break;
        }
        if (st.v.shape == 1) {
            float u = wi::cornerUniform(st.v.crn, wi::kCornerRectCount);
            if (u == wi::kRoundMixed) u = wi::kRoundFollow;
            const float v = stepCornerRound(u, steps);
            for (int i = 0; i < wi::kCornerRectCount; i++) st.v.crn[i] = v;
            st.v.vround = v;
            break;
        }
        st.v.vround = stepCornerRound(st.v.vround, steps);
        break;
    }
    case kCtlC0Val: case kCtlC1Val: case kCtlC2Val: case kCtlC3Val: {
        const int ci = cornerOf(field);
        if (st.v.vmode == 1) {
            float p = (st.v.vpx[ci] >= 0.0f) ? st.v.vpx[ci] : 16.0f;
            p = std::min(std::max(1.0f, std::max(st.v.w, st.v.h) * 0.5f), std::max(0.0f, p + 2.0f * (float)steps));
            st.v.vpx[ci] = p;
            break;
        }
        st.v.crn[ci] = stepCornerRound(st.v.crn[ci], steps);
        st.v.vround = wi::cornerUniform(st.v.crn, wi::kCornerRectCount);
        if (st.v.vround == wi::kRoundMixed) st.v.vround = wi::kRoundFollow;
        break;
    }
    case kCtlVSidesVal:                        // 多边形边数：一步 1，下限 5
        st.v.vsides = std::min(wi::kSidesMax, std::max(wi::kSidesMin, st.v.vsides + steps));
        break;
    default: return;
    }
    st.dirty = true;
}

// ====== 窗口按钮（P_WB_BTNS）的字段读写：列表里每项仍是 `图标|底|停留|图标色|png`，
// 但面板按字段拆成可视化控件编辑（不让用户背格式）======
struct WbF {
    std::string icon, png;      // icon = **名称**（关闭 / 最小化 / 最大化，或用户自己写的名字）
    bool hb = false, hh = false, hi = false;
    bool on = true;             // 「启动」= 这颗按钮是否生效（面板最后一格，默认开）
    Color bg{1, 1, 1, 1}, hv{1, 1, 1, 1}, ik{1, 1, 1, 1};
};

// 名称 → 内置图标键（自己写的名字没有键 = 用 png 或者直接画字）
inline std::string wbKeyOfName(const std::string& nm) {
    if (nm == "close" || nm == u8"关闭" || nm == u8"叉") return "close";
    if (nm == "min"   || nm == u8"最小化" || nm == u8"最小") return "min";
    if (nm == "max"   || nm == u8"最大化" || nm == u8"最大") return "max";
    return std::string();
}
inline bool wbIsPresetName(const std::string& nm) { return !wbKeyOfName(nm).empty(); }
inline std::string wbNameOf(const std::string& nm) {
    const std::string k = wbKeyOfName(nm);
    if (k == "close") return u8"关闭";
    if (k == "min")   return u8"最小化";
    if (k == "max")   return u8"最大化";
    return nm;
}

inline std::string wbTrim(const std::string& x) {
    std::string t = x;
    while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.erase(t.begin());
    while (!t.empty() && (t.back()  == ' ' || t.back()  == '\t')) t.pop_back();
    return t;
}

inline bool wbReadColor(const std::string& sIn, Color& out) {
    const std::string& t = sIn;
    if (wbTrim(t).empty()) return false;
    int tok = 0;
    Color rgb(1, 1, 1, 1);
    if (!wctl::colorParamRead(&t, tok, rgb)) return false;
    out = (tok > 0) ? ColorItemValue(tok - 1) : rgb;
    return true;
}

inline std::string wbHexOf(const Color& c) {
    auto q8 = [](float v) { int i = (int)(v * 255.0f + 0.5f); return std::min(255, std::max(0, i)); };
    char b[24];
    std::snprintf(b, sizeof b, "#%02X%02X%02X-%d", q8(c.r), q8(c.g), q8(c.b), q8(c.a));
    return std::string(b);
}

inline void wbParse(const std::string& line0, WbF& f) {
    std::string line = line0;
    for (size_t q = 0; (q = line.find(u8"｜", q)) != std::string::npos; ) line.replace(q, 3, "|");
    std::string seg[6];
    int fi = 0;
    for (char ch : line) {
        if (ch == '|') { if (fi < 5) fi++; continue; }
        seg[fi] += ch;
    }
    f.icon = wbTrim(seg[0]);
    if (f.icon.empty()) f.icon = "close";
    f.png  = wbTrim(seg[4]);
    f.hb = wbReadColor(seg[1], f.bg);
    f.hh = wbReadColor(seg[2], f.hv);
    f.hi = wbReadColor(seg[3], f.ik);
    f.on = !(wbTrim(seg[5]) == "0");     // 第 6 段缺省 = 启动
}

inline std::string wbJoin(const WbF& f) {
    // 名字 / 路径里不许有逗号：这条参数是「逗号分隔的按钮列表」，
    // 一个逗号就会把一颗按钮劈成两颗（这一族最容易踩的坑，入口处就拦掉）
    auto noComma = [](std::string x) {
        for (size_t q = 0; (q = x.find(u8"，", q)) != std::string::npos; ) x.replace(q, 3, u8"_");
        for (char& ch : x) if (ch == ',') ch = '_';
        return x;
    };
    std::string s = noComma(f.icon);
    s += "|" + (f.hb ? wbHexOf(f.bg) : std::string());
    s += "|" + (f.hh ? wbHexOf(f.hv) : std::string());
    s += "|" + (f.hi ? wbHexOf(f.ik) : std::string());
    s += "|" + noComma(f.png);
    s += "|" + std::string(f.on ? "1" : "0");
    return s;
}

// 窗口按钮的图标：**按下就选本地 png**（系统打开对话框，与素材页同一口径）。
// 存绝对路径；ImageSystem 的 assetPath 对绝对路径直通，所以不在 assets 里也能读。
inline bool wbPickPng(std::string& outAbs) {
    plat::FileDialogFilter filter;
    filter.description = "图片文件";
    filter.pattern = "*.png;*.jpg;*.jpeg;*.bmp";
    return plat::createFileDialog()->pickOpen(outAbs, "选择按钮图标（png）", filter);
}

// 命中登记（只记落在可视区里的控件）
inline void pushHit(State& st, const Rect& body, const Rect& r, int id) {
    if (st.hitN >= (int)(sizeof(st.hit) / sizeof(st.hit[0]))) return;
    if (r.pos.y + r.size.y < body.pos.y || r.pos.y > body.pos.y + body.size.y) return;
    if (r.pos.x + r.size.x < body.pos.x || r.pos.x > body.pos.x + body.size.x) return;
    st.hit[st.hitN] = r;
    st.hitId[st.hitN] = id;
    st.hitN++;
}

// 面板里的图标一律 PNG（用户口径：禁止代码画十字/眼睛/箭头）。
// 与工具栏共用同一口径：按实测墨迹占比反折算，视觉占比恒定 target，不超盒。
inline void iconPng(RenderDevice* dev, const char* name, const Rect& box, float a,
                    const Color& tint, float target = 0.62f) {
    if (!dev || !name || !name[0]) return;
    const std::string rel = std::string(UI_ICON("")) + name + ".png";
    const ImageTex& tex = g_images.load(dev, rel.c_str(), (int)(std::min(box.size.x, box.size.y) * 3.0f));
    if (!tex.ok()) return;
    float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
    float frac = 0.90f;
    if (g_images.probeAlphaBox(rel.c_str(), x0, y0, x1, y1)) {
        const float f = std::max(x1 - x0, y1 - y0);
        if (f > 0.05f) frac = f;
    }
    const float lim  = std::min(box.size.x, box.size.y);
    const float side = std::min(lim * target / frac, lim);
    const Rect dst(Vec2(box.pos.x + (box.size.x - side) * 0.5f,
                        box.pos.y + (box.size.y - side) * 0.5f), Vec2(side, side));
    g_images.draw(dev, tex, dst, a, tint);
}

// 加减小圆钮：已并入系统计数器（wctl::drawStepper），这里不再自绘

// 开关（蓝底白点），关 = 灰底白点
inline void drawSwitch(RenderDevice* dev, const Rect& box, bool on, float a) {
    const float s = g_uiCtx.scale;
    drawRoundedRect(dev, box, on ? withA(pBlue(), a) : withA(Color(0.78f, 0.78f, 0.78f, 1.0f), a),
                    box.size.y * 0.5f);
    const float d = box.size.y - 4.0f * s;
    const float x = on ? (box.pos.x + box.size.x - d - 2.0f * s) : (box.pos.x + 2.0f * s);
    drawRoundedRect(dev, Rect(Vec2(x, box.pos.y + 2.0f * s), Vec2(d, d)),
                    Color(1.0f, 1.0f, 1.0f, a), d * 0.5f);
}

// 折叠箭头（上/下）：PNG（chevron_up / chevron_down）
inline void drawChevron(RenderDevice* dev, const Rect& box, bool up, float a) {
    iconPng(dev, up ? "chevron_up" : "chevron_down", box, a, pSub(), 0.56f);
}


// 属性面板内容区渲染（原为 static：拆分后 renderDrop 与定义分处两文件，
// 去 static 改为跨文件声明；定义在 ElemPropPanel_Body.cpp，函数体逐字一致）
void drawElemPropBody(RenderDevice* dev, WindowInstance& win, State& st,
                      const Rect& panel, const Rect& body, float cw,
                      float startY, float alpha);

} // namespace elemp
} // namespace ui
