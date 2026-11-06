// OPENGL32 and the pixel-format calls of GDI32: the part of Microsoft's
// generic (software) OpenGL 1.1 that Civ3 uses. All of the game's GL calls are
// in its line object, exe 0x0062b1a0..0x0062b5f0 (docs/opengl.md). It draws
// antialiased, alpha-blended GL_LINES, some of them stippled, into the 16-bpp
// DIB of a jgl surface. Lines are rasterised at glEnd (gl_raster.cpp), then
// blended and dithered into the DIB. A call the game never makes traps,
// because it would mean the reverse engineering is wrong. Without a current
// context "all OpenGL calls are ignored" (wglMakeCurrent documentation), which
// is what the game gets when wglCreateContext fails.

#include "gl_raster.h"
#include "platform/graphics.h"

#include "hle/gdi.h"

#include <array>
#include <bit>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace hle {

namespace {

enum : uint32_t {
	GL_LINES = 0x0001,
	GL_SRC_ALPHA = 0x0302,
	GL_ONE_MINUS_SRC_ALPHA = 0x0303,
	GL_LINE_SMOOTH = 0x0B20,
	GL_LINE_STIPPLE = 0x0B24,
	GL_BLEND = 0x0BE2,
	GL_MODELVIEW = 0x1700,
	GL_PROJECTION = 0x1701,
};

constexpr uint32_t ERROR_INVALID_PIXEL_FORMAT = 2000;

[[noreturn]] void unexpected(Cpu& c, const char* api) {
	rc::trap(c, rd32(c.esp), (std::string(api) + ": a call Civ3 does not make (docs/opengl.md)").c_str());
}

// The x and y rows of a GL matrix, column-major: (x, y) maps to
// (m[0] x + m[2] y + m[4], m[1] x + m[3] y + m[5]). The game only loads
// identities and glOrtho, so z and w never feed into x and y.
using Mat = std::array<double, 6>;
constexpr Mat kIdentity{1, 0, 0, 1, 0, 0};

Mat mul(const Mat& a, const Mat& b) {
	return {a[0] * b[0] + a[2] * b[1],        a[1] * b[0] + a[3] * b[1],        a[0] * b[2] + a[2] * b[3],
	        a[1] * b[2] + a[3] * b[3],        a[0] * b[4] + a[2] * b[5] + a[4], a[1] * b[4] + a[3] * b[5] + a[5]};
}

using gl::Vec;

struct Context {
	uint32_t hdc = 0;
	int32_t width = 0, height = 0; // the viewport: the DIB, set by wglMakeCurrent
	bool projection_mode = false;  // glMatrixMode
	Mat projection = kIdentity, modelview = kIdentity;
	std::array<float, 4> color{1, 1, 1, 1};
	gl::LineStyle line;
	std::vector<Vec> verts; // since glBegin, in normalised device coordinates

	Mat& matrix() { return projection_mode ? projection : modelview; }
};

std::mutex g_lock;
std::unordered_map<uint32_t, std::shared_ptr<Context>> g_contexts;
uint32_t g_next_context = 0x00010000;
thread_local std::shared_ptr<Context> t_current;

// The current context, for calls the game makes only right after a
// successful wglMakeCurrent (exe 0x0064e390..0x0064e43c).
Context& bound(Cpu& c, const char* api) {
	if (!t_current) rc::trap(c, rd32(c.esp), (std::string(api) + " without a current context (docs/opengl.md)").c_str());
	return *t_current;
}

std::shared_ptr<Context> find_context(Cpu& c, uint32_t h, const char* api) {
	std::lock_guard lk(g_lock);
	auto it = g_contexts.find(h);
	if (it == g_contexts.end()) unexpected(c, api);
	return it->second;
}

FT_Library freetype() {
	static const FT_Library ft = [] {
		FT_Library lib;
		if (FT_Init_FreeType(&lib)) rc::fatal("FreeType initialisation failed");
		return lib;
	}();
	return ft;
}

float farg(const Cpu& c, int i) { return std::bit_cast<float>(arg(c, i)); }
double darg(const Cpu& c, int i) {
	return std::bit_cast<double>(static_cast<uint64_t>(arg(c, 2 * i)) | static_cast<uint64_t>(arg(c, 2 * i + 1)) << 32);
}

// Draws the segments collected since glBegin into the context's DIB.
void draw(Cpu& c, const Context& ctx) {
	auto dc = gdi::get<gdi::DC>(ctx.hdc);
	if (!dc || !dc->bitmap) rc::trap(c, rd32(c.esp), "glEnd: the current context's DC or its DIB is gone");
	const gdi::Bitmap& bm = *dc->bitmap;
	// Window row y is the DIB's yth scanline in memory, as with NT's generic
	// implementation; in a top-down DIB that is display row y (docs/opengl.md).
	const gl::SpanFn blend = [&](int32_t y, int32_t x, int32_t len, float coverage) {
		gl::blend_span(bm.row(y), y, x, len, ctx.color, coverage);
	};
	for (size_t i = 0; i + 1 < ctx.verts.size(); i += 2) {
		Vec a = ctx.verts[i], b = ctx.verts[i + 1];
		if (!gl::clip_segment(a, b)) continue;
		const double x0 = (a.x + 1) * ctx.width / 2, y0 = (a.y + 1) * ctx.height / 2;
		const double x1 = (b.x + 1) * ctx.width / 2, y1 = (b.y + 1) * ctx.height / 2;
		RC_TRACE("gl line (%g, %g)-(%g, %g) rgba %.3f %.3f %.3f %.3f width %g%s", x0, y0, x1, y1, ctx.color[0], ctx.color[1],
		         ctx.color[2], ctx.color[3], ctx.line.width, ctx.line.stipple ? " stipple" : "");
		if (const FT_Error err = gl::raster_line(freetype(), ctx.line, x0, y0, x1, y1, bm.width, bm.height, blend))
			rc::fatal("FreeType failed to rasterise a GL line (error %d)", err);
	}
}

} // namespace

// ---------------------------------------------------------- pixel formats

// The only pixel format: generic RGBA into a 16-bpp DIB. The game asks for it
// (PFD_DRAW_TO_BITMAP | PFD_SUPPORT_OPENGL, 16 bits) on the DC of a 16-bpp
// jgl surface, a top-down RGB555 DIB.
HLE_API("gdi32", ChoosePixelFormat, 2) {
	return platform::graphics::choose_pixel_format(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("gdi32", SetPixelFormat, 3) {
	return platform::graphics::set_pixel_format(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)), static_cast<uint32_t>(A(2)));
}

// -------------------------------------------------------------------- WGL

HLE_API("opengl32", wglCreateContext, 1) {
	return platform::graphics::create(c, static_cast<uint32_t>(A(0)));
}

// The game makes the context it has just created current on the same DC, and
// releases it with (0, 0) before deleting it (exe 0x0062b1a0, 0x0062b3d0).
HLE_API("opengl32", wglMakeCurrent, 2) {
	return platform::graphics::bind(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", wglDeleteContext, 1) {
	return platform::graphics::destroy(c, static_cast<uint32_t>(A(0)));
}

// ---------------------------------------------------------------- state

HLE_API("opengl32", glEnable, 1) {
	return platform::graphics::enable(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glDisable, 1) {
	return platform::graphics::disable(c, static_cast<uint32_t>(A(0)));
}

// Hints never have to change the output. The game's two (fastest perspective
// correction, nicest line smoothing) change nothing here.
HLE_API("opengl32", glHint, 2) {
	return platform::graphics::hint(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

// The blending gl::blend_span does.
HLE_API("opengl32", glBlendFunc, 2) {
	return platform::graphics::blend(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", glLineWidth, 1) {
	return platform::graphics::line_width(c, farg(c, 0));
}

// The pattern is built into gl::raster_line.
HLE_API("opengl32", glLineStipple, 2) {
	return platform::graphics::line_stipple(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", glColor4f, 4) {
	return platform::graphics::color(c, farg(c, 0), farg(c, 1), farg(c, 2), farg(c, 3));
}

// ------------------------------------------------------------- matrices

HLE_API("opengl32", glMatrixMode, 1) {
	return platform::graphics::matrix_mode(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glLoadIdentity, 0) {
	return platform::graphics::identity(c);
}

// Six doubles: 48 bytes of arguments.
HLE_API("opengl32", glOrtho, 12) {
	return platform::graphics::ortho(c, darg(c, 0), darg(c, 1), darg(c, 2), darg(c, 3), darg(c, 4), darg(c, 5));
}

// ----------------------------------------------------------- primitives

HLE_API("opengl32", glBegin, 1) {
	return platform::graphics::begin(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glVertex2i, 2) {
	return platform::graphics::vertex(c, static_cast<int32_t>(A(0)), static_cast<int32_t>(A(1)));
}

HLE_API("opengl32", glEnd, 0) {
	return platform::graphics::end(c);
}

// Lines are drawn at glEnd.
HLE_API("opengl32", glFlush, 0) {
	return platform::graphics::flush(c);
}

} // namespace hle

namespace platform::graphics {
using namespace hle;

uint32_t choose_pixel_format([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t dc_handle, [[maybe_unused]] uint32_t descriptor) {
	auto dc = gdi::get<gdi::DC>(dc_handle);
	if (!dc || !dc->bitmap || dc->bitmap->bpp != 16 || !dc->bitmap->top_down) unexpected(c, "ChoosePixelFormat");
	return 1;
}

uint32_t set_pixel_format([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t dc, [[maybe_unused]] uint32_t format, [[maybe_unused]] uint32_t descriptor) {
	gdi::get<gdi::DC>(dc)->pixel_format = static_cast<int32_t>(format);
	return 1;
}

uint32_t create([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t dc) {
	// The game sets a surface's pixel format once (a flag at +0x28 of its own
	// surface object, exe 0x0064e26a), but jgl replaces a surface's DC when it
	// resizes it. Windows refuses a DC without a pixel format, and the game
	// then draws no lines on it.
	if (!gdi::get<gdi::DC>(dc)->pixel_format) {
		RC_WARN("wglCreateContext(%08x): the DC has no pixel format, so no GL lines on it", dc);
		set_last_error(ERROR_INVALID_PIXEL_FORMAT);
		return 0;
	}
	std::lock_guard lk(g_lock);
	const uint32_t h = g_next_context++;
	g_contexts[h] = std::make_shared<Context>();
	RC_DEBUG("wglCreateContext(%08x) = %08x", dc, h);
	return h;
}

uint32_t bind([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t dc, [[maybe_unused]] uint32_t context) {
	if (!context) {
		t_current.reset();
		return 1;
	}
	auto ctx = find_context(c, context, "wglMakeCurrent");
	ctx->hdc = dc;
	// GL sets the viewport to the drawable when a context is first made
	// current, which is the only time for each of the game's contexts.
	const gdi::Bitmap& bm = *gdi::get<gdi::DC>(dc)->bitmap;
	ctx->width = bm.width;
	ctx->height = bm.height;
	t_current = std::move(ctx);
	return 1;
}

uint32_t destroy([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t context) {
	std::lock_guard lk(g_lock);
	auto it = g_contexts.find(context);
	if (it == g_contexts.end() || it->second == t_current) unexpected(c, "wglDeleteContext");
	g_contexts.erase(it);
	return 1;
}

uint32_t enable([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t capability) {
	switch (capability) {
	// Lines are always drawn smooth and blended: the game enables both on
	// every context before drawing (exe 0x0062b400).
	case GL_LINE_SMOOTH:
	case GL_BLEND: break;
	case GL_LINE_STIPPLE:
		if (Context* ctx = t_current.get()) ctx->line.stipple = true;
		break;
	default: unexpected(c, "glEnable");
	}
	return 0;
}

uint32_t disable([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t capability) {
	if (capability != GL_LINE_STIPPLE) unexpected(c, "glDisable");
	if (Context* ctx = t_current.get()) ctx->line.stipple = false;
	return 0;
}

uint32_t hint([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t target, [[maybe_unused]] uint32_t mode) { return 0; }

uint32_t blend([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t source, [[maybe_unused]] uint32_t destination) {
	if (source != GL_SRC_ALPHA || destination != GL_ONE_MINUS_SRC_ALPHA) unexpected(c, "glBlendFunc");
	return 0;
}

uint32_t line_width([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] float width) {
	if (Context* ctx = t_current.get()) ctx->line.width = width;
	return 0;
}

uint32_t line_stipple([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t factor, [[maybe_unused]] uint32_t pattern) {
	if (factor != 5 || pattern != 0xAAAA) unexpected(c, "glLineStipple");
	return 0;
}

uint32_t color([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] float red, [[maybe_unused]] float green, [[maybe_unused]] float blue, [[maybe_unused]] float alpha) {
	if (Context* ctx = t_current.get()) ctx->color = {red, green, blue, alpha};
	return 0;
}

uint32_t matrix_mode([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t mode) {
	if (mode != GL_PROJECTION && mode != GL_MODELVIEW) unexpected(c, "glMatrixMode");
	bound(c, "glMatrixMode").projection_mode = mode == GL_PROJECTION;
	return 0;
}

uint32_t identity([[maybe_unused]] rc::Cpu& c) {
	bound(c, "glLoadIdentity").matrix() = kIdentity;
	return 0;
}

uint32_t ortho([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] double left, [[maybe_unused]] double right, [[maybe_unused]] double bottom, [[maybe_unused]] double top, [[maybe_unused]] double near_plane, [[maybe_unused]] double far_plane) {
	Context& ctx = bound(c, "glOrtho");
	const double l = left, r = right, b = bottom, t = top;
	RC_DEBUG("glOrtho(%g, %g, %g, %g, %g, %g)", l, r, b, t, near_plane, far_plane);
	ctx.matrix() = mul(ctx.matrix(), {2 / (r - l), 0, 0, 2 / (t - b), -(r + l) / (r - l), -(t + b) / (t - b)});
	return 0;
}

uint32_t begin([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t primitive) {
	if (primitive != GL_LINES) unexpected(c, "glBegin");
	if (Context* ctx = t_current.get()) ctx->verts.clear();
	return 0;
}

uint32_t vertex([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] int32_t x, [[maybe_unused]] int32_t y) {
	Context* ctx = t_current.get();
	if (!ctx) return 0;
	const double vx = x, vy = y;
	const Mat m = mul(ctx->projection, ctx->modelview);
	ctx->verts.push_back({m[0] * vx + m[2] * vy + m[4], m[1] * vx + m[3] * vy + m[5]});
	return 0;
}

uint32_t end([[maybe_unused]] rc::Cpu& c) {
	if (Context* ctx = t_current.get()) draw(c, *ctx);
	return 0;
}

uint32_t flush([[maybe_unused]] rc::Cpu& c) { return 0; }

} // namespace platform::graphics
