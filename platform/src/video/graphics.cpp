// Line pens (platform/lines.h): what Microsoft's generic (software) OpenGL 1.1
// did for Civ3, whose only use of it is its line object (exe
// 0x0062b1a0..0x0062b5f0). That object draws antialiased, alpha-blended
// GL_LINES, some of them stippled, into the 16-bpp DIB of a jgl surface. Here
// each line is rasterised as it is drawn (gl_raster.cpp), then blended and
// dithered into the pixels of that surface (platform/surface.h).
//
// A pen is one of the game's GL contexts with the state the game gives it:
// the colour, the line width and the stipple. It always draws with what the
// game sets on every context before drawing (exe 0x0062b400): smooth lines,
// blended with GL_SRC_ALPHA and GL_ONE_MINUS_SRC_ALPHA. The game's projection,
// glOrtho(0, w, 0, h, -1, 1) with w and h the surface's size, is kept as
// arithmetic in line(), so that clipping and coverage round as they did.

#include "platform/log.h"
#include "gl_raster.h"
#include "platform/lines.h"

#include "handles.h"
#include "surface_internal.h"

#include <array>
#include <memory>

namespace platform::lines {

namespace {

namespace gl = platform::host::gl;
using gl::Vec;

struct PenState {
	surface::Handle surface = 0;
	// The surface's size when the pen was opened: GL's viewport, which it
	// sets to the drawable the first time a context is made current.
	int32_t width = 0, height = 0;
	std::array<float, 4> color{1, 1, 1, 1};
	gl::LineStyle line;
};

// Numbered as wglCreateContext's handles were, which the game keeps in its
// line object.
video::Handles<PenState> g_pens{0x00010000};

// A pen the game has opened and not closed; null for pen 0.
PenState* find(Pen pen, const char* call) {
	if (!pen) return nullptr;
	PenState* p = g_pens.find(pen);
	if (!p) platform::fatal("lines::%s(%08x): no such pen", call, pen);
	return p;
}

FT_Library freetype() {
	static const FT_Library ft = [] {
		FT_Library lib;
		if (FT_Init_FreeType(&lib)) platform::fatal("FreeType initialisation failed");
		return lib;
	}();
	return ft;
}

} // namespace

// The only pixel format the game asks for (PFD_DRAW_TO_BITMAP |
// PFD_SUPPORT_OPENGL, 16 colour bits), on a 16-bit jgl surface.
void prepare(surface::Handle handle) {
	surface::Surface* s = surface::find(handle);
	if (!s || s->bpp != 16) platform::fatal("lines::prepare(%08x): not a 16-bit surface", handle);
	s->lines_ready = true;
}

Pen open(surface::Handle handle) {
	const surface::Surface* s = surface::find(handle);
	if (!s) platform::fatal("lines::open(%08x): no such surface", handle);
	// jgl makes a new surface when it resizes one, but the game prepares a
	// surface only once. Windows refused a GL context on a DC without a pixel
	// format, and the game then draws no lines on it.
	if (!s->lines_ready) {
		PLATFORM_WARN("lines::open(%08x): the surface was never prepared, so no lines on it", handle);
		return 0;
	}
	auto pen = std::make_unique<PenState>();
	pen->surface = handle;
	pen->width = s->width;
	pen->height = s->height;
	const Pen h = g_pens.add(std::move(pen));
	PLATFORM_DEBUG("lines::open(%08x) = %08x, %dx%d", handle, h, s->width, s->height);
	return h;
}

void close(Pen pen) {
	if (!pen) return;
	if (!g_pens.remove(pen)) platform::fatal("lines::close(%08x): no such pen", pen);
}

void color(Pen pen, float red, float green, float blue, float alpha) {
	if (auto p = find(pen, "color")) p->color = {red, green, blue, alpha};
}

void width(Pen pen, float width) {
	if (auto p = find(pen, "width")) p->line.width = width;
}

void dashed(Pen pen, bool dashed) {
	if (auto p = find(pen, "dashed")) p->line.stipple = dashed;
}

void line(Pen pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const PenState* p = find(pen, "line");
	if (!p) return;
	const surface::Surface* bm = surface::find(p->surface);
	if (!bm) platform::fatal("lines::line(%08x): the pen's surface is gone", pen);
	// The game's glOrtho(left 0, right w, bottom 0, top h) takes a vertex to
	// normalised device coordinates, where it is clipped; the viewport takes
	// it back. Each step is computed as GL's matrices computed it, so the
	// clipped end points round the same.
	const double l = 0, r = p->width, b = 0, t = p->height;
	const double sx = 2 / (r - l), tx = -(r + l) / (r - l);
	const double sy = 2 / (t - b), ty = -(t + b) / (t - b);
	const double vx1 = x1, vy1 = y1, vx2 = x2, vy2 = y2;
	Vec a{sx * vx1 + tx, sy * vy1 + ty}, e{sx * vx2 + tx, sy * vy2 + ty};
	if (!gl::clip_segment(a, e)) return;
	const double x0 = (a.x + 1) * p->width / 2, y0 = (a.y + 1) * p->height / 2;
	const double xe = (e.x + 1) * p->width / 2, ye = (e.y + 1) * p->height / 2;
	PLATFORM_TRACE("gl line (%g, %g)-(%g, %g) rgba %.3f %.3f %.3f %.3f width %g%s", x0, y0, xe, ye, p->color[0], p->color[1],
	               p->color[2], p->color[3], p->line.width, p->line.stipple ? " stipple" : "");
	// Row y is the surface's yth row, which the game's top-down projection
	// relies on: NT's generic OpenGL put window row y at the DIB's yth
	// scanline, and the DIB was top-down, so it is display row y.
	const gl::SpanFn blend = [&](int32_t y, int32_t x, int32_t len, float coverage) {
		gl::blend_span(bm->row(y), y, x, len, p->color, coverage);
	};
	if (const FT_Error err = gl::raster_line(freetype(), p->line, x0, y0, xe, ye, bm->width, bm->height, blend))
		platform::fatal("FreeType failed to rasterise a line (error %d)", err);
}

} // namespace platform::lines
