// The game's line object (exe 0x0062b110..0x0062b5f0), which drew with OpenGL
// and draws with the platform's line pens.
#include "civ3/engine/drawing.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "platform/lines.h"

namespace {
using civ3::LineRenderer;
using civ3::Surface;
namespace lines = platform::lines;

// The pen the line object draws with: the thread's current OpenGL context in
// the original. Its drawing, colour, width and stipple calls ignore the
// object and act on that context. The game has one line object (the global
// opengl_renderer), so on the thread that ran its init this is the object's
// own context; on any other thread nothing is current and the calls do
// nothing. Close releases the current context (wglMakeCurrent(0, 0)), and
// draws then do nothing until the next init.
thread_local uint32_t t_pen = 0;

// glColor4f with the object's colour, on the current context.
void color(LineRenderer line) {
	lines::color(t_pen, line.rgba()[0], line.rgba()[1], line.rgba()[2], line.rgba()[3]);
}
} // namespace

// 0x0062b110
civ3::LineRenderer civ3::engine::opengl_construct(const civ3::LineRenderer line) {
	line.vtable() = CIV3_VTABLE(line_renderer_vtable);
	// The original sets this on Windows 2000 and later (GetVersionExA's
	// major version 5 or more), which the game is taken to run on.
	line.nt_dib_order() = 1;
	line.context() = 0;
	line.mode() = 3;
	for (uint32_t i = 0; i < 4; ++i) line.rgba()[i] = 1.0f;
	return line;
}
void civ3::engine::opengl_destruct(LineRenderer line) {
	line.vtable() = CIV3_VTABLE(line_renderer_vtable);
}
// 0x0062b170
LineRenderer civ3::engine::opengl_delete(LineRenderer line, uint32_t flags) {
	opengl_destruct(line);
	if (flags & 1) civ3::crt::operator_delete(line.ptr());
	return line;
}
// 0x0062b1a0
uint32_t civ3::engine::opengl_init(LineRenderer line, Surface surface) {
	const uint32_t dc = drawing_surface(surface).device_context();
	if (!dc) return 2;
	if (line.active()) opengl_close(line);
	// ChoosePixelFormat and SetPixelFormat, once for each surface.
	if (!surface.pixel_format_set()) {
		lines::prepare(dc);
		surface.pixel_format_set() = 1;
	}
	// wglCreateContext, then wglMakeCurrent, which cannot fail on a context
	// just made on the same DC.
	line.context() = lines::open(dc);
	if (!line.context()) return 2;
	t_pen = line.context();
	line.active() = 1;
	opengl_configure(line);
	// The original then sets the projection to the surface's size: with
	// nt_dib_order set, glOrtho(0, w, 0, h, -1, 1), which with NT's generic
	// OpenGL addressing a DIB's scanlines in memory order puts game row 0 at
	// the top of a top-down DIB; without it (Windows 9x), glOrtho(0, w, h, 0,
	// -1, 1). Pens draw top-down, the first, and nt_dib_order is always set.
	// The size it took from the surface (slots 0xd8 and 0xdc) is the DIB's,
	// which jgl makes at the surface's size, and the pen takes it from there.
	return 0;
}
// 0x0062b3d0
void civ3::engine::opengl_close(const civ3::LineRenderer line) {
	if (line.context()) {
		t_pen = 0;
		lines::close(line.context());
		line.context() = 0;
	}
	line.active() = 0;
}
// 0x0062b400: the original sets the fastest perspective correction, line
// smoothing at its nicest, and blending with (GL_SRC_ALPHA,
// GL_ONE_MINUS_SRC_ALPHA). Pens always draw so.
void civ3::engine::opengl_configure(LineRenderer) {}
// 0x0062b450: glBegin(GL_LINES), two glVertex2i, glEnd and glFlush.
void civ3::engine::opengl_draw_line(LineRenderer, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	lines::line(t_pen, x1, y1, x2, y2);
}
// 0x0062b490. The pixel's channels as RGB555's: the original asks jgl's
// IsRGB565 (slot 0xb4) for its red and its green, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void civ3::engine::opengl_set_color(const civ3::LineRenderer line, const uint32_t pixel) {
	constexpr float scale = 1.0f / 255.0f;
	line.rgba()[0] = static_cast<float>((pixel >> 7) & 0xf8) * scale;
	line.rgba()[1] = static_cast<float>((pixel >> 2) & 0xf8) * scale;
	line.rgba()[2] = static_cast<float>(static_cast<uint8_t>(pixel << 3)) * scale;
	color(line);
}
// 0x0062b570
void civ3::engine::opengl_set_opacity(LineRenderer line, uint8_t opacity) {
	line.rgba()[3] = static_cast<float>(opacity) * (1.0f / 255.0f);
	color(line);
}
// 0x0062b5b0: glLineWidth.
void civ3::engine::opengl_set_line_width(LineRenderer, int32_t width) {
	lines::width(t_pen, static_cast<float>(width));
}
// 0x0062b5d0: glEnable(GL_LINE_STIPPLE), then glLineStipple(5, 0xAAAA), each
// bit of the pattern 5 pixels from its low bit up: 5 off, 5 on, and so on.
void civ3::engine::opengl_stipple_on(LineRenderer) {
	lines::dashed(t_pen, true);
}
// 0x0062b5f0: glDisable(GL_LINE_STIPPLE).
void civ3::engine::opengl_stipple_off(LineRenderer) {
	lines::dashed(t_pen, false);
}
