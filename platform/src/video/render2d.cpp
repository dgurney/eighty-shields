#include "render2d.h"

#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/host/game_window.h"
#include "platform/lines.h"
#include "platform/surface.h"
#include "platform/terrain_art.h"
#include "platform/text.h"

#include "civ3-render2d/src/bridge.rs.h"

namespace platform {

namespace {

namespace bridge = render2d_bridge;
namespace host_display = host::display;

bridge::Rect rect(Rect r) { return {r.left, r.top, r.right, r.bottom}; }

rust::Slice<const uint8_t> bytes(std::string_view text) {
	return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

rust::Slice<uint32_t> screen_pixels(std::span<uint32_t> screen) {
	return {screen.data(), screen.size()};
}

} // namespace

namespace surface {

Created create(int32_t width, int32_t height, uint32_t bpp, std::span<const uint32_t> colors) {
	const auto made = bridge::create_surface(width, height, bpp, {colors.data(), colors.size()});
	return {made.surface, made.pixels};
}

void destroy(Handle surface) { bridge::destroy_surface(surface); }
void set_clip(Handle surface, const Rect& clip) { bridge::set_clip(surface, rect(clip)); }
void reset_clip(Handle surface) { bridge::reset_clip(surface); }

void set_palette(Handle surface, std::span<const uint32_t> colors) {
	bridge::set_palette(surface, {colors.data(), colors.size()});
}

void blit(Handle destination, Rect to, Handle source, Rect from) {
	bridge::blit(destination, rect(to), source, rect(from));
}

void present(Handle source, const Rect& area, int32_t source_x, int32_t source_y) {
	const auto placed = host::game_window::placement();
	if (!placed) return;
	const auto mode = host_display::current_mode();
	const bridge::Placement placement{rect(area), rect(placed->frame), rect(placed->painting.value_or(Rect{})),
	                                  placed->painting.has_value(), source_x, source_y, host_display::shows_screen()};
	const auto result = bridge::present(source, placement, screen_pixels(host_display::screen_without_waiting()), mode.width, mode.height);
	if (!result.found) return;
	if (result.charged_area) {
		const auto& damage = result.damage;
		host_display::damage(damage.left, damage.top, damage.right - damage.left, damage.bottom - damage.top);
	}
	host_display::present();
	if (result.charged_area) {
		const auto charge = bridge::charge_window_blit(result.charged_area, uint64_t{mode.width} * mode.height,
		                                               static_cast<uint32_t>(host::config().update_rate));
		host::autotest::charged(charge);
	}
}

void convert_waiting_rows(std::span<uint32_t> screen, uint32_t width, uint32_t height) {
	bridge::convert_waiting(screen_pixels(screen), width, height);
}

void forget_waiting_rows() { bridge::forget_waiting(); }

void set_font(Handle surface, text::Font font) { bridge::set_font(surface, font); }

void set_text_color(Handle surface, Color color) {
	bridge::set_text_color(surface, {color.red, color.green, color.blue, color.indexed, color.index});
}

void draw_text(Handle surface, int32_t x, int32_t y, std::string_view text) {
	bridge::draw_text(surface, x, y, bytes(text));
}

} // namespace surface

namespace text {

bool load_file(const char* file) { return bridge::load_font(bytes(file)); }

Font create(std::string_view face, int32_t height, bool bold, bool italic, bool underline) {
	return bridge::create_font(bytes(face), height, bold, italic, underline);
}

void destroy(Font font) { bridge::destroy_font(font); }
Font system_font() { return bridge::system_font(); }

Metrics metrics(Font font) {
	const auto m = bridge::metrics(font);
	return {m.height, m.ascent, m.descent, m.internal_leading, m.external_leading};
}

int32_t measure(Font font, std::string_view text) { return bridge::measure(font, bytes(text)); }

} // namespace text

namespace lines {

void prepare(surface::Handle surface) { bridge::prepare_lines(surface); }
Pen open(surface::Handle surface) { return bridge::open_pen(surface); }
void close(Pen pen) { bridge::close_pen(pen); }
void color(Pen pen, float red, float green, float blue, float alpha) { bridge::pen_color(pen, red, green, blue, alpha); }
void width(Pen pen, float width) { bridge::pen_width(pen, width); }
void dashed(Pen pen, bool dashed) { bridge::pen_dashed(pen, dashed); }
void line(Pen pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2) { bridge::line(pen, x1, y1, x2, y2); }

} // namespace lines

namespace terrain_art {

std::span<const uint8_t> fog_indices() {
	const auto indices = bridge::fog_indices();
	return {indices.data(), indices.size()};
}

} // namespace terrain_art

} // namespace platform
