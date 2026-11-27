// The line renderer shared by native engine objects and OpenGL adapters.
#pragma once
namespace platform::graphics {
uint32_t choose_pixel_format(uint32_t dc);
uint32_t set_pixel_format(uint32_t dc, uint32_t format);
uint32_t create(uint32_t dc);
uint32_t bind(uint32_t dc, uint32_t context);
uint32_t destroy(uint32_t context);
uint32_t enable(uint32_t capability);
uint32_t disable(uint32_t capability);
uint32_t hint(uint32_t target, uint32_t mode);
uint32_t blend(uint32_t source, uint32_t destination);
uint32_t line_width(float width);
uint32_t line_stipple(uint32_t factor, uint32_t pattern);
uint32_t color(float red, float green, float blue, float alpha);
uint32_t matrix_mode(uint32_t mode);
uint32_t identity();
uint32_t ortho(double left, double right, double bottom, double top, double near_plane, double far_plane);
uint32_t begin(uint32_t primitive);
uint32_t vertex(int32_t x, int32_t y);
uint32_t end();
uint32_t flush();
} // namespace platform::graphics
