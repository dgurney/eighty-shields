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

// The original's drawing, colour, width and stipple calls ignore the object
// and act on the thread's current OpenGL context, which init makes the
// object's own and close releases (wglMakeCurrent(0, 0)). The game has one
// line object (the global opengl_renderer), drawn with on the thread that
// inits it, so the current context is always the object's context: init
// makes it current only where it stores it, close clears both, and an init
// that fails at the DC returns before either changes, while one that fails
// at wglCreateContext has closed the old context first and stores 0. Where
// the context is 0, the calls do nothing, as with none current.

// glColor4f with the object's colour, on the current context.
void color(LineRenderer line) {
	lines::color(line.context(), line.rgba()[0], line.rgba()[1], line.rgba()[2], line.rgba()[3]);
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
void civ3::engine::opengl_draw_line(LineRenderer line, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	lines::line(line.context(), x1, y1, x2, y2);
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
void civ3::engine::opengl_set_line_width(LineRenderer line, int32_t width) {
	lines::width(line.context(), static_cast<float>(width));
}
// 0x0062b5d0: glEnable(GL_LINE_STIPPLE), then glLineStipple(5, 0xAAAA), each
// bit of the pattern 5 pixels from its low bit up: 5 off, 5 on, and so on.
void civ3::engine::opengl_stipple_on(LineRenderer line) {
	lines::dashed(line.context(), true);
}
// 0x0062b5f0: glDisable(GL_LINE_STIPPLE).
void civ3::engine::opengl_stipple_off(LineRenderer line) {
	lines::dashed(line.context(), false);
}
