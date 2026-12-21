#include "WinHandlers_Graphics_Internal.h"
#include "UiTime.h"

namespace ui {

void renderGameSettings(RenderDevice* dev, WindowInstance& win, float alpha) {
    gset::render(dev, win, alpha, gset::kPlayerVariant);
}
bool clickGameSettings(WindowInstance& win, const Vec2& m) {
    return gset::click(win, m, gset::kPlayerVariant);
}
void hoverGameSettings(WindowInstance& win, const Vec2& m) {
    gset::hover(win, m, gset::kPlayerVariant);
}
void dragGameSettings(WindowInstance& win, const Vec2& m) {
    gset::drag(win, m, gset::kPlayerVariant);
}
void releaseGameSettings(WindowInstance& win, const Vec2& m) {
    gset::release(win, m, gset::kPlayerVariant);
}
bool wheelGameSettings(WindowInstance& win, const Vec2& m, float delta) {
    return gset::wheel(win, m, delta);
}
void updateGameSettings(WindowInstance& win, float dt) {
    gset::update(win, dt);
}

// 模组参数（handler_mod_params，F3）随体素世界的天空/光影模组参数一并剥离（Plume-UI 移植）。

} // namespace ui
