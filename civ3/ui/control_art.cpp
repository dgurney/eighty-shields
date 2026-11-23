// The controls', popups' and cursors' art (civ3/include/civ3/ui/control_art.h).

#include "civ3/ui/control_art.h"

#include <cstring>

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(unit_art_load_animation);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A picture, read where its path changed and cut by `cuts`, then let go
// of.
template <typename Cuts> void load(const Art& art, uint32_t name, uint32_t loaded, Cuts cuts) {
	const uint32_t path = art.resolve(name);
	if (!art.changed(path, loaded)) return;
	art.read(path);
	cuts();
	art.release();
}

// A piece of the picture, `w` by `h` at (x, y), made sprite `sprite`.
void cut(const Art& art, uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) { art.cut(sprite, x, y, w, h, 1); }

// The surface `into` made `w` by `h` and the picture's piece at (x, y)
// copied into it: a frame's centre.
void centre(rc::Cpu& c, uint32_t depth, const Art& art, uint32_t into, int32_t x, int32_t y, int32_t w, int32_t h) {
	method_at(c, depth, civ3_surface_init, into, {u32(w), u32(h), 0, 1, 0, 0});
	method_at(c, depth, civ3_surface_copy_area, art.surface(), {into, u32(x), u32(y), 0, 0, u32(w), u32(h)});
}

uint32_t sprite_at(uint32_t first, uint32_t k) { return first + Sprite::size * k; }

// The eight pieces of a frame, by where they go, as the frames' tables of
// control_styles have them.
enum Piece : uint32_t { top_left, top_right, bottom_left, bottom_right, top, bottom, left, right, pieces };

} // namespace

void popup_load_art(rc::Cpu& c) {
	// The pictures' surface and the style's background picture, where the
	// original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x308;
	const Art art(c, depth, 0x2c4);
	const uint32_t picture = c.esp - 0x2f0;
	// The three styles of the controls' frames, side by side: each one's
	// eight pieces, its centre made its background surface (none where its
	// first pixel is 0xff, the transparent colour) with the pieces'
	// palette, and their table.
	if (const uint32_t path = art.resolve(globals::str_old_interface); art.changed(path, globals::loaded_old_interface)) {
		art.read(path);
		const uint32_t sprites[pieces] = {globals::control_border_top_lefts,    globals::control_border_top_rights,
		                                  globals::control_border_bottom_lefts, globals::control_border_bottom_rights,
		                                  globals::control_border_tops,         globals::control_border_bottoms,
		                                  globals::control_border_lefts,        globals::control_border_rights};
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t x = 8 + 0x2f * static_cast<int32_t>(k);
			const auto piece = [&](Piece p) { return sprite_at(sprites[p], k); };
			cut(art, piece(top_left), x - 7, 1, 6, 6);
			cut(art, piece(top_right), x + 0x21, 1, 6, 6);
			cut(art, piece(bottom_left), x - 7, 0x29, 6, 6);
			cut(art, piece(bottom_right), x + 0x21, 0x29, 6, 6);
			cut(art, piece(top), x, 1, 0x20, 6);
			cut(art, piece(bottom), x, 0x29, 0x20, 6);
			cut(art, piece(left), x - 7, 8, 6, 0x20);
			cut(art, piece(right), x + 0x21, 8, 6, 0x20);
			const uint32_t background = globals::control_style_backgrounds + sizeof(SurfaceLayout) * k;
			method_at(c, depth, civ3_surface_init, background, {0x20, 0x20, 8, 1, 0, 0});
			method_at(c, depth, civ3_sprite_construct, picture);
			cut(art, picture, x, 8, 0x20, 0x20);
			method_at(c, depth, civ3_sprite_draw, picture, {background, 0, 0, 0});
			const uint32_t palette = virtual_at(c, depth, Sprite(c, piece(top_left)).jgl_sprite(), jgl_sprite::palette);
			virtual_at(c, depth, Surface(c, background).jgl_surface(), jgl_surface::set_palette, {palette});
			const uint32_t table = globals::control_styles + 0x28 * k;
			for (uint32_t p = 0; p < pieces; ++p) rc::wr32(c.mem, table + 4 * p, piece(static_cast<Piece>(p)));
			if (method_at(c, depth, civ3_surface_get_pixel, background, {0, 0}) == 0xff) {
				rc::wr32(c.mem, table + 0x20, 0);
				method_at(c, depth, civ3_surface_release, background);
			} else {
				rc::wr32(c.mem, table + 0x20, background);
			}
			rc::wr32(c.mem, table + 0x24, 0xfd);
			Sprite(c, picture).vtable() = globals::sprite_vtable;
			method_at(c, depth, civ3_sprite_release, picture);
		}
		art.release();
	}
	// The popups' frame, its centre a surface of its own that nothing
	// reads.
	load(art, globals::str_popup_borders, globals::loaded_popup_borders, [&] {
		cut(art, globals::popup_border_top_left, 0xfb, 1, 0x3d, 0x2c);
		cut(art, globals::popup_border_top, 0x139, 1, 0x3d, 0x2c);
		cut(art, globals::popup_border_top_right, 0x177, 1, 0x3d, 0x2c);
		cut(art, globals::popup_border_left, 0xfb, 0x2e, 0x3d, 0x2c);
		cut(art, globals::popup_border_right, 0x177, 0x2e, 0x3d, 0x2c);
		cut(art, globals::popup_border_bottom_left, 0xfb, 0x5b, 0x3d, 0x2c);
		cut(art, globals::popup_border_bottom, 0x139, 0x5b, 0x3d, 0x2c);
		cut(art, globals::popup_border_bottom_right, 0x177, 0x5b, 0x3d, 0x2c);
		centre(c, depth, art, globals::popup_border_centre_surface, 0x139, 0x2e, 0x3d, 0x2c);
	});
	// The progress bars' frame and its centre.
	load(art, globals::str_progress_bar, globals::loaded_progress_bar, [&] {
		cut(art, globals::progress_border_top_left, 1, 1, 6, 6);
		cut(art, globals::progress_border_top, 8, 1, 6, 6);
		cut(art, globals::progress_border_top_right, 0xf, 1, 6, 6);
		cut(art, globals::progress_border_left, 1, 8, 6, 6);
		cut(art, globals::progress_border_right, 0xf, 8, 6, 6);
		cut(art, globals::progress_border_bottom_left, 1, 0xf, 6, 6);
		cut(art, globals::progress_border_bottom, 8, 0xf, 6, 6);
		cut(art, globals::progress_border_bottom_right, 0xf, 0xf, 6, 6);
		centre(c, depth, art, globals::progress_frame_background, 8, 8, 6, 6);
	});
}

void controls_load_art(rc::Cpu& c) {
	constexpr uint32_t depth = 0x2e4;
	const Art art(c, depth, 0x2c4);
	// The city screen's icons of an airport and a harbour, and of barracks.
	load(art, globals::str_air_and_harbour, globals::loaded_air_and_harbour, [&] {
		cut(art, globals::airport_icon, 1, 1, 0x19, 0x11);
		cut(art, globals::harbour_icon, 0x1b, 1, 0x19, 0x11);
	});
	load(art, globals::str_barracks_icon, globals::loaded_barracks_icon,
	         [&] { cut(art, globals::barracks_icon, 1, 1, 0x19, 0x11); });
	// The exit button's three states.
	load(art, globals::str_exit_x, globals::loaded_exit_x, [&] {
		for (uint32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25) cut(art, sprite_at(globals::exit_x_sprites, k), static_cast<int32_t>(x), 1, 0x24, 0x26);
	});
	// The drop lists' arrows, plain and pressed.
	load(art, globals::str_pulldown_arrows, globals::loaded_pulldown_arrows, [&] {
		cut(art, globals::menu_scroll_arrows, 1, 1, 0x14, 0x14);
		cut(art, sprite_at(globals::menu_scroll_arrows, 1), 1, 0x15, 0x14, 0x14);
	});
	// The scroll bars' arrows, three states of each of four, of the large
	// and of the small bars, their thumbs and tracks, the sliders' track and
	// the lists' bar.
	load(art, globals::str_scroll, globals::loaded_scroll, [&] {
		const auto arrows = [&](uint32_t sprites, int32_t size, int32_t first, int32_t row_a, int32_t row_b, int32_t column_a,
		                        int32_t column_b) {
			const int32_t step = size + 3;
			for (uint32_t k = 0; k < 6; ++k)
				cut(art, sprite_at(sprites, k), first + step * static_cast<int32_t>(k % 3), k < 3 ? row_a : row_b, size, size);
			for (uint32_t k = 0; k < 6; ++k)
				cut(art, sprite_at(sprites, 6 + k), k < 3 ? column_a : column_b, 2 + step * static_cast<int32_t>(k % 3), size, size);
		};
		arrows(globals::scroll_arrow_sprites, 0x14, 2, 0x19, 2, 0x5e, 0x47);
		cut(art, globals::scroll_thumb_sprite, 0x2e, 0x8b, 0x14, 0x14);
		cut(art, globals::scroll_track_sprite, 9, 0x8b, 0x14, 0x14);
		cut(art, globals::slider_track_sprite, 9, 0x17c, 0x14, 0x14);
		arrows(globals::small_scroll_arrow_sprites, 10, 0x75, 0xf, 2, 0xa9, 0x9c);
		cut(art, globals::small_scroll_thumb_sprite, 0x33, 0xfe, 10, 10);
		cut(art, globals::small_scroll_track_sprite, 0xe, 0xf9, 10, 0x14);
		cut(art, globals::list_bar_sprite, 0x77, 0x181, 0x14, 10);
	});
	// The round buttons: three sizes (20, 12 and 20 square) of three states.
	load(art, globals::str_buttons_final, globals::loaded_buttons_final, [&] {
		for (uint32_t row = 0; row < 3; ++row) {
			const int32_t size = row == 1 ? 0xc : 0x14;
			const int32_t y = row == 0 ? 1 : row == 1 ? 0x16 : 0x24;
			for (uint32_t k = 0, x = 1; k < 3; ++k, x += u32(size) + 1)
				cut(art, sprite_at(globals::round_button_sprites, 3 * row + k), static_cast<int32_t>(x), y, size, size);
		}
	});
	// The exit box's background, whole, and its three states.
	load(art, globals::str_exit_box_background, globals::loaded_exit_box_background, [&] {
		const auto jgl = [&] { return Surface(c, art.surface()).jgl_surface().get(); };
		const int32_t h = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::height)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::width)) : 0;
		cut(art, globals::exit_box_sprite, 0, 0, w, h);
	});
	load(art, globals::str_exit_box_states, globals::loaded_exit_box_states, [&] {
		for (uint32_t k = 0; k < 3; ++k) cut(art, sprite_at(globals::advisor_close_sprites, k), 0x48 * static_cast<int32_t>(k), 0, 0x47, 0x30);
	});
}

void cursors_load_art(rc::Cpu& c) {
	constexpr uint32_t depth = 0x2e4;
	const Art art(c, depth, 0x2c4);
	// The cursors, side by side, each with its hot spot marked (colour
	// 0xfb) on the row above it and on the column left of it (the last
	// mark of each, else 0); then the units' ovals and the mark of a tile
	// worked by another city.
	load(art, globals::str_cursor_pcx, globals::loaded_cursor_pcx, [&] {
		const auto marked = [&](int32_t x, int32_t y) {
			return method_at(c, depth, civ3_surface_get_pixel, art.surface(), {u32(x), u32(y)}) == 0xfb;
		};
		for (uint32_t k = 0; k < cursors; ++k) {
			const int32_t x = 1 + 0x21 * static_cast<int32_t>(k);
			int32_t hot_x = 0, hot_y = 0;
			for (int32_t j = 0; j < 0x20; ++j)
				if (marked(x + j, 0)) hot_x = j;
			for (int32_t j = 0; j < 0x20; ++j)
				if (marked(x - 1, j + 1)) hot_y = j;
			cut(art, sprite_at(globals::cursor_sprites, k), x, 1, 0x20, 0x20);
			rc::wr32(c.mem, globals::cursor_hot_x + 4 * k, u32(hot_x));
			rc::wr32(c.mem, globals::cursor_hot_y + 4 * k, u32(hot_y));
		}
		cut(art, globals::unit_oval_zoomed_out_sprite, 0x103, 0x5a, 0x80, 0x40);
		cut(art, globals::unit_oval_sprite, 0x103, 0x9b, 0x80, 0x40);
		cut(art, globals::worked_elsewhere_sprite, 1, 0xdc, 0x80, 0x40);
	});
	direct_at<animator_load_cursor>(c, depth, globals::animator);
}

void animator_load_cursor(rc::Cpu& c, uint32_t self) {
	method_at(c, 0, civ3_unit_art_load_animation, globals::unit_art, {globals::str_cursor_ini, self + 0x193c, 0, ~0u, 1, 1});
}

void popup_paint_background(rc::Cpu& c, uint32_t window, gaddr<const char> text, uint32_t surface) {
	if (!text.addr) return;
	// The text's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x20;
	const uint32_t rect = c.esp - 0x10;
	const Window w(c, window);
	const auto jgl = [&] { return Surface(c, surface).jgl_surface().get(); };
	if (jgl()) virtual_at(c, depth, jgl(), jgl_surface::get_bounds, {rect});
	method_at(c, depth, civ3_surface_set_style0, surface,
	          {u32(w.title_colors()[0]), u32(w.title_colors()[1]), u32(w.title_colors()[2]), u32(w.title_colors()[3])});
	method_at(c, depth, civ3_surface_set_font, surface, {w.title_font(), 0, 0, 0});
	method_at(c, depth, civ3_surface_set_clip, surface, {rect});
	const Clip r(c, rect);
	r.left() = r.left() + w.title_indent();
	const uint32_t length = u32(static_cast<int32_t>(std::strlen(ptr(c, text.addr))));
	// Left, right or centred, by the window's flags.
	if (w.flags() & 0x10000) method_at(c, depth, civ3_surface_draw_text_left_in_rect, surface, {text.addr, rect, length});
	else if (w.flags() & 0x40000) method_at(c, depth, civ3_surface_draw_text_right_in_rect, surface, {text.addr, rect, length});
	else method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {text.addr, rect, length});
	if (jgl()) virtual_at(c, depth, jgl(), jgl_surface::reset_clip);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_load_art, civ3::ui::popup_load_art);
CIV3_ADAPTER(controls_load_art, civ3::ui::controls_load_art);
CIV3_ADAPTER(cursors_load_art, civ3::ui::cursors_load_art);
CIV3_ADAPTER(animator_load_cursor, civ3::ui::animator_load_cursor);
CIV3_ADAPTER(popup_paint_background, civ3::ui::popup_paint_background);
