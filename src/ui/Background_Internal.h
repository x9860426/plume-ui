#pragma once
// Background 内部共享头：Background.cpp 与 Background_Themes.cpp 共用（PI + 角装饰）.
#include "Background.h"
#include "core/Math.h"
#include "Element.h"

namespace ui {

inline const float PI = kPi;

inline void drawCornerDecor(RenderDevice* dev, int w, int h, int len, float penWidth, const Color& c) {
    drawLine(dev, 0, len, 0, 0, penWidth, c);
    drawLine(dev, 0, 0, len, 0, penWidth, c);
    drawLine(dev, w, len, w, 0, penWidth, c);
    drawLine(dev, w, 0, w-len, 0, penWidth, c);
    drawLine(dev, 0, h-len, 0, h, penWidth, c);
    drawLine(dev, 0, h, len, h, penWidth, c);
    drawLine(dev, w, h-len, w, h, penWidth, c);
    drawLine(dev, w, h, w-len, h, penWidth, c);
}

// 背景主题 20~34（Background_Themes.cpp 定义，drawBackground 派发）
bool drawBgThemeExtra(int bgType, RenderDevice* dev, int w, int h, ThemeColors& c);
void drawBgGeneric(RenderDevice* dev, int w, int h, ThemeColors& c);

} // namespace ui
