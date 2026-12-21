#ifndef WINHANDLERS_BASIC_INTERNAL_H
#define WINHANDLERS_BASIC_INTERNAL_H

#include "WinHandlers.h"

namespace ui {
namespace form {
void drawLabel(RenderDevice* dev, float x, float y, float w,
               const char* text, float alpha);
} // namespace form
} // namespace ui

#endif // WINHANDLERS_BASIC_INTERNAL_H