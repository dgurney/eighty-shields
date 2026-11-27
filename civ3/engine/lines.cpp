// The game's line object, using the shared software renderer.
#include "civ3/engine/native/lines.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "platform/graphics.h"

namespace {
using civ3::LineRenderer;
using civ3::Surface;
namespace graphics = platform::graphics;

// PIXELFORMATDESCRIPTOR as filled by opengl_init (0x0062b1a0).
void color(LineRenderer line) {
	graphics::color(line.rgba()[0], line.rgba()[1], line.rgba()[2], line.rgba()[3]);
}
} // namespace

civ3::LineRenderer civ3::engine::opengl_construct(const civ3::LineRenderer line) {
	line.vtable() = CIV3_VTABLE(line_renderer_vtable);
	// The shared renderer uses NT's top-down DIB convention on every host.
	line.nt_dib_order() = 1;
	line.context() = 0;
	line.mode() = 3;
	for (uint32_t i = 0; i < 4; ++i) line.rgba()[i] = 1.0f;
	return line;
}
void civ3::engine::opengl_destruct(LineRenderer line) {
	line.vtable() = CIV3_VTABLE(line_renderer_vtable);
}
LineRenderer civ3::engine::opengl_delete(LineRenderer line, uint32_t flags) {
	opengl_destruct(line);
	if (flags & 1) civ3::crt::operator_delete(line.ptr());
	return line;
}
uint32_t civ3::engine::opengl_init(LineRenderer line, Surface surface) {
	const uint32_t dc = drawing_surface(surface).device_context();
	if (!dc) return 2;
	if (line.active()) opengl_close(line);
	if (!surface.pixel_format_set()) {
		const uint32_t format = graphics::choose_pixel_format(dc);
		if (!format || !graphics::set_pixel_format(dc, format)) return 2;
		surface.pixel_format_set() = 1;
	}
	line.context() = graphics::create(dc);
	if (!line.context() || !graphics::bind(dc, line.context())) return 2;
	line.active() = 1;
	opengl_configure(line);
	graphics::matrix_mode(0x1701);
	const int32_t height = surface.jgl_surface() ? drawing_surface(surface).height() : 0;
	const int32_t width = surface.jgl_surface() ? drawing_surface(surface).width() : 0;
	graphics::ortho(0, width, line.nt_dib_order() ? 0 : height, line.nt_dib_order() ? height : 0, -1, 1);
	graphics::matrix_mode(0x1700);
	graphics::identity();
	return 0;
}
void civ3::engine::opengl_close(const civ3::LineRenderer line) {
	if (line.context()) {
		graphics::bind(0, 0);
		graphics::destroy(line.context());
		line.context() = 0;
	}
	line.active() = 0;
}
void civ3::engine::opengl_configure(LineRenderer line) {
	if (line.context()) {
		graphics::hint(0xc50, 0x1101);
		graphics::enable(0xb20);
		graphics::hint(0xc52, 0x1102);
		graphics::enable(0xbe2);
		graphics::blend(0x302, 0x303);
	}
}
void civ3::engine::opengl_draw_line(LineRenderer, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	graphics::begin(1);
	graphics::vertex(x1, y1);
	graphics::vertex(x2, y2);
	graphics::end();
	graphics::flush();
}
// The pixel's channels as RGB555's: the original asks jgl's IsRGB565 (slot
// 0xb4) for its red and its green, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
void civ3::engine::opengl_set_color(const civ3::LineRenderer line, const uint32_t pixel) {

	constexpr float scale=1.0f/255.0f;
	line.rgba()[0]=static_cast<float>((pixel>>7)&0xf8)*scale;
	line.rgba()[1]=static_cast<float>((pixel>>2)&0xf8)*scale;
	line.rgba()[2]=static_cast<float>(static_cast<uint8_t>(pixel<<3))*scale;
	color(line);
}
void civ3::engine::opengl_set_opacity(LineRenderer line, uint8_t opacity) {
	line.rgba()[3] = static_cast<float>(opacity) * (1.0f / 255.0f);
	color(line);
}
void civ3::engine::opengl_set_line_width(LineRenderer, int32_t width) {
	graphics::line_width(static_cast<float>(width));
}
void civ3::engine::opengl_stipple_on(LineRenderer) {
	graphics::enable(0xb24);
	graphics::line_stipple(5, 0xaaaa);
}
void civ3::engine::opengl_stipple_off(LineRenderer) {
	graphics::disable(0xb24);
}
