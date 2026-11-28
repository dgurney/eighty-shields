// Line pens (platform/lines.h): what Microsoft's generic (software) OpenGL 1.1
// did for Civ3, whose only use of it is its line object (exe
// 0x0062b1a0..0x0062b5f0). That object draws antialiased, alpha-blended
// GL_LINES, some of them stippled, into the 16-bpp DIB of a jgl surface. Here
// each line is rasterised as it is drawn (gl_raster.cpp), then blended and
// dithered into the DIB.
//
// A pen is one of the game's GL contexts with the state the game gives it:
// the colour, the line width and the stipple. It always draws with what the
// game sets on every context before drawing (exe 0x0062b400): smooth lines,
// blended with GL_SRC_ALPHA and GL_ONE_MINUS_SRC_ALPHA. The game's projection,
// glOrtho(0, w, 0, h, -1, 1) with w and h the DIB's size, is kept as
// arithmetic in line(), so that clipping and coverage round as they did.

#include "platform/log.h"
#include "gl_raster.h"
#include "platform/lines.h"

#include "platform/host/gdi.h"

#include <array>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace platform::host {

namespace {

using gl::Vec;

struct Pen {
	uint32_t hdc = 0;
	// The DIB's size when the pen was opened: GL's viewport, which it sets to
	// the drawable the first time a context is made current.
	int32_t width = 0, height = 0;
	std::array<float, 4> color{1, 1, 1, 1};
	gl::LineStyle line;
};

std::mutex g_lock;
std::unordered_map<uint32_t, std::shared_ptr<Pen>> g_pens;
// wglCreateContext's handles, which the game keeps in its line object.
uint32_t g_next_pen = 0x00010000;

// A pen the game has opened and not closed; 0 for none.
std::shared_ptr<Pen> find(uint32_t pen, const char* call) {
	if (!pen) return nullptr;
	std::lock_guard lk(g_lock);
	auto it = g_pens.find(pen);
	if (it == g_pens.end()) platform::fatal("lines::%s(%08x): no such pen", call, pen);
	return it->second;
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

} // namespace platform::host

namespace platform::lines {
using namespace platform::host;

// The only pixel format the game asks for (PFD_DRAW_TO_BITMAP |
// PFD_SUPPORT_OPENGL, 16 colour bits), on the DC of a 16-bpp jgl surface, a
// top-down RGB555 DIB.
void prepare(uint32_t dc_handle) {
	auto dc = gdi::get<gdi::DC>(dc_handle);
	if (!dc || !dc->bitmap || dc->bitmap->bpp != 16 || !dc->bitmap->top_down)
		platform::fatal("lines::prepare(%08x): not the DC of a top-down 16-bpp DIB", dc_handle);
	dc->pixel_format = 1;
}

uint32_t open(uint32_t dc_handle) {
	auto dc = gdi::get<gdi::DC>(dc_handle);
	if (!dc) platform::fatal("lines::open(%08x): no such DC", dc_handle);
	// jgl replaces a surface's DC when it resizes the surface, but the game
	// prepares a surface only once. Windows refuses a context on a DC without
	// a pixel format, and the game then draws no lines on it.
	if (!dc->pixel_format) {
		PLATFORM_WARN("lines::open(%08x): the DC was never prepared, so no lines on it", dc_handle);
		return 0;
	}
	if (!dc->bitmap) platform::fatal("lines::open(%08x): the DC has no DIB", dc_handle);
	auto pen = std::make_shared<Pen>();
	pen->hdc = dc_handle;
	pen->width = dc->bitmap->width;
	pen->height = dc->bitmap->height;
	std::lock_guard lk(g_lock);
	const uint32_t h = g_next_pen++;
	g_pens[h] = std::move(pen);
	PLATFORM_DEBUG("lines::open(%08x) = %08x, %dx%d", dc_handle, h, dc->bitmap->width, dc->bitmap->height);
	return h;
}

void close(uint32_t pen) {
	if (!pen) return;
	std::lock_guard lk(g_lock);
	if (!g_pens.erase(pen)) platform::fatal("lines::close(%08x): no such pen", pen);
}

void color(uint32_t pen, float red, float green, float blue, float alpha) {
	if (auto p = find(pen, "color")) p->color = {red, green, blue, alpha};
}

void width(uint32_t pen, float width) {
	if (auto p = find(pen, "width")) p->line.width = width;
}

void dashed(uint32_t pen, bool dashed) {
	if (auto p = find(pen, "dashed")) p->line.stipple = dashed;
}

void line(uint32_t pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const auto p = find(pen, "line");
	if (!p) return;
	auto dc = gdi::get<gdi::DC>(p->hdc);
	if (!dc || !dc->bitmap) platform::fatal("lines::line(%08x): the pen's DC or its DIB is gone", pen);
	const gdi::Bitmap& bm = *dc->bitmap;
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
	// Row y is the DIB's yth scanline, which the game's top-down projection
	// relies on: NT's generic OpenGL put window row y there, and the DIB is
	// top-down, so it is display row y.
	const gl::SpanFn blend = [&](int32_t y, int32_t x, int32_t len, float coverage) {
		gl::blend_span(bm.row(y), y, x, len, p->color, coverage);
	};
	if (const FT_Error err = gl::raster_line(freetype(), p->line, x0, y0, xe, ye, bm.width, bm.height, blend))
		platform::fatal("FreeType failed to rasterise a line (error %d)", err);
}

} // namespace platform::lines
