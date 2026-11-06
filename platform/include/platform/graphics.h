// The line renderer shared by native engine objects and OpenGL adapters.
#pragma once
#include "rc/guest.h"
namespace platform::graphics {
uint32_t choose_pixel_format(rc::Cpu& c, uint32_t dc, uint32_t descriptor);
uint32_t set_pixel_format(rc::Cpu& c, uint32_t dc, uint32_t format, uint32_t descriptor);
uint32_t create(rc::Cpu& c, uint32_t dc);
uint32_t bind(rc::Cpu& c, uint32_t dc, uint32_t context);
uint32_t destroy(rc::Cpu& c, uint32_t context);
uint32_t enable(rc::Cpu& c, uint32_t capability);
uint32_t disable(rc::Cpu& c, uint32_t capability);
uint32_t hint(rc::Cpu& c, uint32_t target, uint32_t mode);
uint32_t blend(rc::Cpu& c, uint32_t source, uint32_t destination);
uint32_t line_width(rc::Cpu& c, float width);
uint32_t line_stipple(rc::Cpu& c, uint32_t factor, uint32_t pattern);
uint32_t color(rc::Cpu& c, float red, float green, float blue, float alpha);
uint32_t matrix_mode(rc::Cpu& c, uint32_t mode);
uint32_t identity(rc::Cpu& c);
uint32_t ortho(rc::Cpu& c, double left, double right, double bottom, double top, double near_plane, double far_plane);
uint32_t begin(rc::Cpu& c, uint32_t primitive);
uint32_t vertex(rc::Cpu& c, int32_t x, int32_t y);
uint32_t end(rc::Cpu& c);
uint32_t flush(rc::Cpu& c);
} // namespace platform::graphics
