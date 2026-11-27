#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::LineRenderer opengl_construct(civ3::LineRenderer line);
void opengl_close(civ3::LineRenderer line);
void opengl_set_color(civ3::LineRenderer line, uint32_t pixel);
void opengl_stipple_on(LineRenderer unused_self);
void opengl_stipple_off(LineRenderer unused_self);

void opengl_destruct(LineRenderer line);
LineRenderer opengl_delete(LineRenderer line, uint32_t flags);
uint32_t opengl_init(LineRenderer line, Surface surface);
void opengl_configure(LineRenderer line);
void opengl_draw_line(LineRenderer, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
void opengl_set_opacity(LineRenderer line, uint8_t opacity);
void opengl_set_line_width(LineRenderer, int32_t width);

} // namespace civ3::engine

