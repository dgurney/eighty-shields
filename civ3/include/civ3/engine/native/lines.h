#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::LineRenderer opengl_construct(rc::Cpu& c, civ3::LineRenderer line);
void opengl_close(rc::Cpu& c, civ3::LineRenderer line);
void opengl_set_color(rc::Cpu& c, civ3::LineRenderer line, uint32_t pixel);
void opengl_stipple_on(rc::Cpu& c, LineRenderer unused_self);
void opengl_stipple_off(rc::Cpu& c, LineRenderer unused_self);

void opengl_destruct(rc::Cpu&, LineRenderer line);
LineRenderer opengl_delete(rc::Cpu& c, LineRenderer line, uint32_t flags);
uint32_t opengl_init(rc::Cpu& c, LineRenderer line, Surface surface);
void opengl_configure(rc::Cpu& c, LineRenderer line);
void opengl_draw_line(rc::Cpu& c, LineRenderer, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
void opengl_set_opacity(rc::Cpu& c, LineRenderer line, uint8_t opacity);
void opengl_set_line_width(rc::Cpu& c, LineRenderer, int32_t width);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::opengl_construct, opengl_construct);
CIV3_NATIVE(thiscall, civ3::engine::opengl_close, opengl_close);
CIV3_NATIVE(thiscall, civ3::engine::opengl_set_color, opengl_set_color);
CIV3_NATIVE(thiscall, civ3::engine::opengl_stipple_on, opengl_stipple_on);
CIV3_NATIVE(thiscall, civ3::engine::opengl_stipple_off, opengl_stipple_off);
CIV3_NATIVE(thiscall, civ3::engine::opengl_destruct, opengl_destruct);
CIV3_NATIVE(thiscall, civ3::engine::opengl_delete, opengl_delete);
CIV3_NATIVE(thiscall, civ3::engine::opengl_init, opengl_init);
CIV3_NATIVE(thiscall, civ3::engine::opengl_configure, opengl_configure);
CIV3_NATIVE(thiscall, civ3::engine::opengl_draw_line, opengl_draw_line);
CIV3_NATIVE(thiscall, civ3::engine::opengl_set_opacity, opengl_set_opacity);
CIV3_NATIVE(thiscall, civ3::engine::opengl_set_line_width, opengl_set_line_width);
