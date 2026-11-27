// Small window methods: the cursor a window shows, its caption buttons'
// release, its frame's surfaces, and the form's forwarders to its surface
// and to the window's frame.
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/window_drawing.h"
#include "civ3/engine/native/window_pointer.h"
#include "civ3/engine/native/window_tooltip.h"

namespace {

// The cursor's refresh at the pointer's place: cdecl (0, 1, -1, -1).
void update_cursor() {
	civ3::engine::window_cursor_update(civ3::Window(0), 1, -1, -1);
}

} // namespace

// A sprite as the window's cursor, with its hotspot. A null image keeps the
// old image and hotspot but still refreshes the cursor.
uint32_t civ3::engine::window_set_cursor_image(Window window, gaddr<Sprite> image, int32_t x, int32_t y) {
	if (window.cursor_image() == image) return 0;
	if (image) {
		window.cursor_image() = image;
		window.cursor_y() = y;
		window.cursor_x() = x;
	}
	update_cursor();
	return 0;
}

// One of the system's cursors (IDC_ARROW..), in place of a sprite. Every
// caller passes a constant of that range; others are refused with 3.
uint32_t civ3::engine::window_set_cursor(const civ3::Window window, const int32_t cursor) {
	if (cursor < 0x7f00 || cursor > 0x7f8a) return 3;
	window.cursor_image() = 0;
	window.system_cursor() = static_cast<uint32_t>(cursor);
	window.cursor_214() = 0;
	update_cursor();
	return 0;
}
// The caption's buttons deleted (their scalar deleting destructor, slot 0).
uint32_t civ3::engine::window_clear_caption_buttons(const civ3::Window window) {
	for (uint32_t i = 0; i < 3; ++i) {
		if (const Window button{window.caption_buttons()[i]}) {
			button.delete_instance(1);
			window.caption_buttons()[i] = 0;
		}
	}
	return 0;
}
// The frame's surfaces are drawn first (slot 0x138, with `which`), then the
// one of `which` is given: top, left, bottom, right in that order of the
// array's 0, 1, 3 and 2; none for another value, such as the -1 of the
// progress dialog, its only caller.
civ3::Surface civ3::engine::window_frame_surface(const civ3::Window window, const uint32_t which) {
	window.draw_frame_surfaces(static_cast<int32_t>(which));
	static constexpr uint32_t slots[] = {0, 1, 3, 2};
	return Surface(which < 4 ? window.frame_surfaces()[slots[which]].get() : 0);
}
// The tooltip's rectangle presented again while one is shown.
uint32_t civ3::engine::window_present_pending() {
	if (tooltip_text()) window_present_rectangle(tooltip_box());
	return 0;
}
// A form's fill of a rectangle of its surface.
uint32_t civ3::engine::window_fill_rect(Form form, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour) {
	return surface_fill(form.surface(), x, y, width, height, colour);
}
// A form's slot 0x134, which the window's frame drawing is.
void civ3::engine::form_draw_frame(Form form) {
	window_draw_frame(form.window());
}
// Which part of the window's frame the point (x, y) of its frame's
// coordinates is on, for the pointer's resize and move: a corner (13 top
// left, 14 top right, 16 bottom left, 17 bottom right) or an edge (10 left,
// 11 right, 12 top, 15 bottom) within its resize width; else 2 for its
// caption (all of a window of flag 1, the title's height of one of flag
// 0x10, the caption height of one of flag 0x4000000), or 0.
int32_t civ3::engine::window_hit_frame(civ3::Window window, int32_t x, int32_t y) {
	if (window.style() & civ3::Window::child) {
		const int32_t edge = window.resize_hit_width();
		const int32_t right = static_cast<int32_t>(static_cast<uint32_t>(window.right().get()) -
		                                           static_cast<uint32_t>(window.left().get()) - static_cast<uint32_t>(edge));
		const int32_t bottom = static_cast<int32_t>(static_cast<uint32_t>(window.bottom().get()) -
		                                            static_cast<uint32_t>(window.top().get()) - static_cast<uint32_t>(edge));
		if (x < edge && y < edge) return 13;
		if (x < edge && y > bottom) return 16;
		if (x > right && y < edge) return 14;
		if (x > right && y > bottom) return 17;
		if (x < edge) return 10;
		if (y < edge) return 12;
		if (x > right) return 11;
		if (y > bottom) return 15;
	}
	const uint32_t flags = window.flags();
	if (flags & 1) return 2;
	if (flags & 0x10) return y < window.frame_width() ? 2 : 0;
	if (flags & 0x4000000) return y < window.caption_hit_height() ? 2 : 0;
	return 0;
}

