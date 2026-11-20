#include "hle/hle.h"
#include "platform/graphics.h"
#include "platform/window.h"
#include "platform/display.h"

namespace hle {
namespace {
float farg(const Cpu& c, int i) { return std::bit_cast<float>(arg(c, i)); }
double darg(const Cpu& c, int i) {
	return std::bit_cast<double>(static_cast<uint64_t>(arg(c, 2 * i)) | static_cast<uint64_t>(arg(c, 2 * i + 1)) << 32);
}

}

HLE_API("gdi32", ChoosePixelFormat, 2) {
	return platform::graphics::choose_pixel_format(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("gdi32", SetPixelFormat, 3) {
	return platform::graphics::set_pixel_format(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)), static_cast<uint32_t>(A(2)));
}

HLE_API("opengl32", wglCreateContext, 1) {
	return platform::graphics::create(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", wglMakeCurrent, 2) {
	return platform::graphics::bind(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", wglDeleteContext, 1) {
	return platform::graphics::destroy(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glEnable, 1) {
	return platform::graphics::enable(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glDisable, 1) {
	return platform::graphics::disable(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glHint, 2) {
	return platform::graphics::hint(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", glBlendFunc, 2) {
	return platform::graphics::blend(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", glLineWidth, 1) {
	return platform::graphics::line_width(c, farg(c, 0));
}

HLE_API("opengl32", glLineStipple, 2) {
	return platform::graphics::line_stipple(c, static_cast<uint32_t>(A(0)), static_cast<uint32_t>(A(1)));
}

HLE_API("opengl32", glColor4f, 4) {
	return platform::graphics::color(c, farg(c, 0), farg(c, 1), farg(c, 2), farg(c, 3));
}

HLE_API("opengl32", glMatrixMode, 1) {
	return platform::graphics::matrix_mode(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glLoadIdentity, 0) {
	return platform::graphics::identity(c);
}

HLE_API("opengl32", glOrtho, 12) {
	return platform::graphics::ortho(c, darg(c, 0), darg(c, 1), darg(c, 2), darg(c, 3), darg(c, 4), darg(c, 5));
}

HLE_API("opengl32", glBegin, 1) {
	return platform::graphics::begin(c, static_cast<uint32_t>(A(0)));
}

HLE_API("opengl32", glVertex2i, 2) {
	return platform::graphics::vertex(c, static_cast<int32_t>(A(0)), static_cast<int32_t>(A(1)));
}

HLE_API("opengl32", glEnd, 0) {
	return platform::graphics::end(c);
}

HLE_API("opengl32", glFlush, 0) {
	return platform::graphics::flush(c);
}

} // namespace hle
