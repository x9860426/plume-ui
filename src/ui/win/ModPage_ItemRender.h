#pragma once
// ModPage_ItemRender.h：道具/页面页内容区绘制 helper 声明（ModPage_Render.cpp 与 ModPage_ItemRender.cpp 共用）
// 从 ModPage_Render.cpp 原样移出（P1 行数上限 ≤1000，纯搬家不改逻辑）。
#include "WinHandlers_ModPage.h"

namespace ui {

void drawWIPageCard(RenderDevice* dev, modpage::State& st, const Rect& card, const modpage::CardItem& ci, float alpha, int hoverPart);
void drawItemWsDrop(RenderDevice* dev, WindowInstance& win, modpage::State& st, bool asWrite, float alpha);
void drawItemSidePane(RenderDevice* dev, WindowInstance& win, modpage::State& st, bool asWrite, float alpha);
float drawItemContentHead(RenderDevice* dev, WindowInstance& win, modpage::State& st, const Rect& cont, bool asWrite, float alpha);
bool drawModInfoPage(RenderDevice* dev, WindowInstance& win, modpage::State& st, const Rect& cont, bool asWrite, float alpha);
void drawItemGridChrome(RenderDevice* dev, WindowInstance& win, modpage::State& st, bool asWrite, float alpha);
void drawItemCardGrid(RenderDevice* dev, WindowInstance& win, modpage::State& st, const Rect& cont, bool asWrite, float sepY, float alpha);

} // namespace ui
