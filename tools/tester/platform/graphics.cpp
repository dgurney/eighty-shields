// Native renderer operations use the originals' import contracts in differential tests.
#include "platform/graphics.h"
#include "civ3/guest/override.h"
#include <bit>
namespace platform::graphics {
uint32_t choose_pixel_format(rc::Cpu& c, uint32_t dc, uint32_t descriptor) {
	return civ3::platform_import(c,civ3::imports::ChoosePixelFormat,{static_cast<uint32_t>(dc), static_cast<uint32_t>(descriptor)});
}
uint32_t set_pixel_format(rc::Cpu& c, uint32_t dc, uint32_t format, uint32_t descriptor) {
	return civ3::platform_import(c,civ3::imports::SetPixelFormat,{static_cast<uint32_t>(dc), static_cast<uint32_t>(format), static_cast<uint32_t>(descriptor)});
}
uint32_t create(rc::Cpu& c, uint32_t dc) {
	return civ3::platform_import(c,civ3::imports::wglCreateContext,{static_cast<uint32_t>(dc)});
}
uint32_t bind(rc::Cpu& c, uint32_t dc, uint32_t context) {
	return civ3::platform_import(c,civ3::imports::wglMakeCurrent,{static_cast<uint32_t>(dc), static_cast<uint32_t>(context)});
}
uint32_t destroy(rc::Cpu& c, uint32_t context) {
	return civ3::platform_import(c,civ3::imports::wglDeleteContext,{static_cast<uint32_t>(context)});
}
uint32_t enable(rc::Cpu& c, uint32_t capability) {
	return civ3::platform_import(c,civ3::imports::glEnable,{static_cast<uint32_t>(capability)});
}
uint32_t disable(rc::Cpu& c, uint32_t capability) {
	return civ3::platform_import(c,civ3::imports::glDisable,{static_cast<uint32_t>(capability)});
}
uint32_t hint(rc::Cpu& c, uint32_t target, uint32_t mode) {
	return civ3::platform_import(c,civ3::imports::glHint,{static_cast<uint32_t>(target), static_cast<uint32_t>(mode)});
}
uint32_t blend(rc::Cpu& c, uint32_t source, uint32_t destination) {
	return civ3::platform_import(c,civ3::imports::glBlendFunc,{static_cast<uint32_t>(source), static_cast<uint32_t>(destination)});
}
uint32_t line_width(rc::Cpu& c, float width) {
	return civ3::platform_import(c,civ3::imports::glLineWidth,{std::bit_cast<uint32_t>(width)});
}
uint32_t line_stipple(rc::Cpu& c, uint32_t factor, uint32_t pattern) {
	return civ3::platform_import(c,civ3::imports::glLineStipple,{static_cast<uint32_t>(factor), static_cast<uint32_t>(pattern)});
}
uint32_t color(rc::Cpu& c, float red, float green, float blue, float alpha) {
	return civ3::platform_import(c,civ3::imports::glColor4f,{std::bit_cast<uint32_t>(red), std::bit_cast<uint32_t>(green), std::bit_cast<uint32_t>(blue), std::bit_cast<uint32_t>(alpha)});
}
uint32_t matrix_mode(rc::Cpu& c, uint32_t mode) {
	return civ3::platform_import(c,civ3::imports::glMatrixMode,{static_cast<uint32_t>(mode)});
}
uint32_t identity(rc::Cpu& c) {
	return civ3::platform_import(c,civ3::imports::glLoadIdentity,{});
}
uint32_t ortho(rc::Cpu& c, double left, double right, double bottom, double top, double near_plane, double far_plane) {
	return civ3::platform_import(c,civ3::imports::glOrtho,{static_cast<uint32_t>(std::bit_cast<uint64_t>(left)), static_cast<uint32_t>(std::bit_cast<uint64_t>(left)>>32), static_cast<uint32_t>(std::bit_cast<uint64_t>(right)), static_cast<uint32_t>(std::bit_cast<uint64_t>(right)>>32), static_cast<uint32_t>(std::bit_cast<uint64_t>(bottom)), static_cast<uint32_t>(std::bit_cast<uint64_t>(bottom)>>32), static_cast<uint32_t>(std::bit_cast<uint64_t>(top)), static_cast<uint32_t>(std::bit_cast<uint64_t>(top)>>32), static_cast<uint32_t>(std::bit_cast<uint64_t>(near_plane)), static_cast<uint32_t>(std::bit_cast<uint64_t>(near_plane)>>32), static_cast<uint32_t>(std::bit_cast<uint64_t>(far_plane)), static_cast<uint32_t>(std::bit_cast<uint64_t>(far_plane)>>32)});
}
uint32_t begin(rc::Cpu& c, uint32_t primitive) {
	return civ3::platform_import(c,civ3::imports::glBegin,{static_cast<uint32_t>(primitive)});
}
uint32_t vertex(rc::Cpu& c, int32_t x, int32_t y) {
	return civ3::platform_import(c,civ3::imports::glVertex2i,{static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
}
uint32_t end(rc::Cpu& c) {
	return civ3::platform_import(c,civ3::imports::glEnd,{});
}
uint32_t flush(rc::Cpu& c) {
	return civ3::platform_import(c,civ3::imports::glFlush,{});
}
} // namespace platform::graphics
