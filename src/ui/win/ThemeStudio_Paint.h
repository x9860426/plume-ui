#pragma once
// ThemeStudio_Paint.h：主题工作室各页签绘制入口声明（renderThemeStudio 调用）
#include "ThemeStudio_Internal.h"

namespace ui {

void paintSideBar(RenderDevice* dev, WindowInstance& win, studio::State& st,
                        const studio::Layout& L, ThemeColors& c, float a, float s);
void paintTabColors(RenderDevice* dev, WindowInstance& win, studio::State& st,
                          const studio::Layout& L, ThemeColors& c, float a, float s);
void paintThemeTemplateList(RenderDevice* dev, WindowInstance& win, studio::State& st,
                                  const studio::Layout& L, ThemeColors& c, float a, float s);
void paintColorGrid(RenderDevice* dev, WindowInstance& win, studio::State& st,
                          const studio::Layout& L, ThemeColors& c, float a, float s);
void paintCustomBg(RenderDevice* dev, studio::State& st, const studio::Layout& L,
                         ThemeColors& c, float a, float s);
void paintTabDynBg(RenderDevice* dev, studio::State& st, const studio::Layout& L,
                         ThemeColors& c, float a, float s);
void paintTabButtons(RenderDevice* dev, studio::State& st, const studio::Layout& L,
                           float a, float s);
void paintTabOther(RenderDevice* dev, WindowInstance& win, studio::State& st,
                         const studio::Layout& L, ThemeColors& c, float a, float s);

} // namespace ui
