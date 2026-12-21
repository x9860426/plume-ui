#pragma once
#include "WinControls.h"

namespace ui { namespace wctl {

float textScaleOf(Font* f, float px);
Color lerpColor(const Color& a, const Color& b, float t);

extern const float kToggleDesignH;

}} // namespace wctl / ui