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
struct PixelFormatDescriptorLayout {
	uint16_t size, version;
	uint32_t flags;
	uint8_t pixel_type, color_bits;
	uint8_t unused[30];
};
static_assert(offsetof(PixelFormatDescriptorLayout, color_bits) == 9);
static_assert(sizeof(PixelFormatDescriptorLayout) == 40);
struct PixelFormatDescriptor : civ3::View<PixelFormatDescriptor, PixelFormatDescriptorLayout> {
	using View::View;
	CIV3_FIELDS(size, version, flags, pixel_type, color_bits)
};

void color(rc::Cpu& c, LineRenderer line) {
	graphics::color(c, line.rgba()[0], line.rgba()[1], line.rgba()[2], line.rgba()[3]);
}
} // namespace

civ3::LineRenderer civ3::engine::opengl_construct(rc::Cpu&, const civ3::LineRenderer line) {
	line.vtable() = CIV3_VTABLE(line_renderer_vtable);
	// The shared renderer uses NT's top-down DIB convention on every host.
	line.nt_dib_order() = 1;
	line.context() = 0;
	line.mode() = 3;
	for (uint32_t i = 0; i < 4; ++i) line.rgba()[i] = 1.0f;
	return line;
}
CIV3_ADAPTER(opengl_construct, civ3::engine::opengl_construct);

void civ3::engine::opengl_destruct(rc::Cpu&, LineRenderer line) {
	line.vtable() = CIV3_VTABLE(line_renderer_vtable);
}
CIV3_ADAPTER(opengl_destruct, civ3::engine::opengl_destruct);

LineRenderer civ3::engine::opengl_delete(rc::Cpu& c, LineRenderer line, uint32_t flags) {
	civ3::direct<opengl_destruct>(c, line);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, line.ptr());
	return line;
}
CIV3_ADAPTER(opengl_delete, civ3::engine::opengl_delete);

uint32_t civ3::engine::opengl_init(rc::Cpu& c, LineRenderer line, Surface surface) {
	const uint32_t dc = drawing_surface(c, surface).device_context(c);
	if (!dc) return 2;
	if (line.active()) civ3::direct<opengl_close>(c, line);
	if (!surface.pixel_format_set()) {
		const PixelFormatDescriptor descriptor = Frame(c).aligned_local<PixelFormatDescriptor>(0x2c, 8);
		constexpr uint32_t size = sizeof(PixelFormatDescriptorLayout);
		civ3::bytes_of(descriptor).fill(0, size);
		descriptor.size() = size;
		descriptor.version() = 1;
		descriptor.flags() = 0x28;
		descriptor.color_bits() = 16;
		const uint32_t format = graphics::choose_pixel_format(c, dc, civ3::to_platform(descriptor));
		if (!format || !graphics::set_pixel_format(c, dc, format, civ3::to_platform(descriptor))) return 2;
		surface.pixel_format_set() = 1;
	}
	line.context() = graphics::create(c, dc);
	if (!line.context() || !graphics::bind(c, dc, line.context())) return 2;
	line.active() = 1;
	civ3::direct<opengl_configure>(c, line);
	graphics::matrix_mode(c, 0x1701);
	const int32_t height = surface.jgl_surface() ? drawing_surface(c, surface).height(c) : 0;
	const int32_t width = surface.jgl_surface() ? drawing_surface(c, surface).width(c) : 0;
	graphics::ortho(c, 0, width, line.nt_dib_order() ? 0 : height, line.nt_dib_order() ? height : 0, -1, 1);
	graphics::matrix_mode(c, 0x1700);
	graphics::identity(c);
	return 0;
}
CIV3_ADAPTER(opengl_init, civ3::engine::opengl_init);

void civ3::engine::opengl_close(rc::Cpu& c, const civ3::LineRenderer line) {
	if (line.context()) {
		graphics::bind(c, 0, 0);
		graphics::destroy(c, line.context());
		line.context() = 0;
	}
	line.active() = 0;
}
CIV3_ADAPTER(opengl_close, civ3::engine::opengl_close);

void civ3::engine::opengl_configure(rc::Cpu& c, LineRenderer line) {
	if (line.context()) {
		graphics::hint(c, 0xc50, 0x1101);
		graphics::enable(c, 0xb20);
		graphics::hint(c, 0xc52, 0x1102);
		graphics::enable(c, 0xbe2);
		graphics::blend(c, 0x302, 0x303);
	}
}
CIV3_ADAPTER(opengl_configure, civ3::engine::opengl_configure);

void civ3::engine::opengl_draw_line(rc::Cpu& c, LineRenderer, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	graphics::begin(c, 1);
	graphics::vertex(c, x1, y1);
	graphics::vertex(c, x2, y2);
	graphics::end(c);
	graphics::flush(c);
}
CIV3_ADAPTER(opengl_draw_line, civ3::engine::opengl_draw_line);

// The pixel's channels as RGB555's: the original asks jgl's IsRGB565 (slot
// 0xb4) for its red and its green, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
void civ3::engine::opengl_set_color(rc::Cpu& c, const civ3::LineRenderer line, const uint32_t pixel) {

	constexpr float scale=1.0f/255.0f;
	line.rgba()[0]=static_cast<float>((pixel>>7)&0xf8)*scale;
	line.rgba()[1]=static_cast<float>((pixel>>2)&0xf8)*scale;
	line.rgba()[2]=static_cast<float>(static_cast<uint8_t>(pixel<<3))*scale;
	color(c,line);
}
CIV3_ADAPTER(opengl_set_color, civ3::engine::opengl_set_color);

void civ3::engine::opengl_set_opacity(rc::Cpu& c, LineRenderer line, uint8_t opacity) {
	line.rgba()[3] = static_cast<float>(opacity) * (1.0f / 255.0f);
	color(c, line);
}
CIV3_ADAPTER(opengl_set_opacity, civ3::engine::opengl_set_opacity);

void civ3::engine::opengl_set_line_width(rc::Cpu& c, LineRenderer, int32_t width) {
	graphics::line_width(c, static_cast<float>(width));
}
CIV3_ADAPTER(opengl_set_line_width, civ3::engine::opengl_set_line_width);

void civ3::engine::opengl_stipple_on(rc::Cpu& c, LineRenderer) {
	graphics::enable(c, 0xb24);
	graphics::line_stipple(c, 5, 0xaaaa);
}
CIV3_ADAPTER(opengl_stipple_on, civ3::engine::opengl_stipple_on);

void civ3::engine::opengl_stipple_off(rc::Cpu& c, LineRenderer) {
	graphics::disable(c, 0xb24);
}
CIV3_ADAPTER(opengl_stipple_off, civ3::engine::opengl_stipple_off);
