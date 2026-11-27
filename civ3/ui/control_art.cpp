// The controls', popups' and cursors' art (civ3/include/civ3/ui/control_art.h).

#include "civ3/engine/unit_art.h"
#include "civ3/ui/animator.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_air_and_harbour, "art\\cities\\airAndHarb.pcx");
CIV3_STRING(str_barracks_icon, "art\\cities\\barracks.pcx");
CIV3_STRING(str_buttons_final, "art\\buttonsFINAL.pcx");
CIV3_STRING(str_cursor_ini, "Art\\Animations\\Cursor\\Cursor.ini");
CIV3_STRING(str_cursor_pcx, "Art\\CURSOR.PCX");
CIV3_STRING(str_exit_box_background, "art\\exitBox-background.pcx");
CIV3_STRING(str_exit_box_states, "art\\exitBox-backgroundStates.pcx");
CIV3_STRING(str_exit_x, "art\\city view\\city interface\\ExitX.pcx");
CIV3_STRING(str_old_interface, "Art\\oldinterface.pcx");
CIV3_STRING(str_popup_borders, "Art\\popupborders.pcx");
CIV3_STRING(str_progress_bar, "art\\ProgressBar.pcx");
CIV3_STRING(str_pulldown_arrows, "Art\\pulldownArrows.pcx");
CIV3_STRING(str_scroll, "Art\\Scroll.PCX");

} // namespace source_literals
} // namespace

#include "civ3/ui/control_art.h"

#include "civ3/engine/frame.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(loaded_air_and_harbour, loaded_air_and_harbour, char[0x104]);
CIV3_GLOBAL(loaded_barracks_icon, loaded_barracks_icon, char[0x104]);
CIV3_GLOBAL(loaded_buttons_final, loaded_buttons_final, char[0x104]);
CIV3_GLOBAL(loaded_cursor_pcx, loaded_cursor_pcx, char[0x104]);
CIV3_GLOBAL(loaded_exit_box_background, loaded_exit_box_background, char[0x104]);
CIV3_GLOBAL(loaded_exit_box_states, loaded_exit_box_states, char[0x104]);
CIV3_GLOBAL(loaded_exit_x, loaded_exit_x, char[0x104]);
CIV3_GLOBAL(loaded_old_interface, loaded_old_interface, char[0x104]);
CIV3_GLOBAL(loaded_popup_borders, loaded_popup_borders, char[0x104]);
CIV3_GLOBAL(loaded_progress_bar, loaded_progress_bar, char[0x104]);
CIV3_GLOBAL(loaded_pulldown_arrows, loaded_pulldown_arrows, char[0x104]);
CIV3_GLOBAL(loaded_scroll, loaded_scroll, char[0x104]);
CIV3_GLOBAL(control_styles, control_styles, embed<SurfaceFrame>[3]);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// Read a changed picture, take its cuts and let go of the surface.
template <typename Cuts> void load(const Art& art, gaddr<const char> name, Text<0x104> loaded, Cuts cuts) {
	const gaddr<char> path = art.resolve(name);
	if (!art.changed(path, loaded)) return;
	art.read(path);
	cuts();
	art.release();
}

void cut(const Art& art, Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
	art.cut(sprite, x, y, w, h, 1);
}

// Copy the center of the frame into a surface of its own.
void centre(rc::Cpu& c, uint32_t depth, const Art& art, Surface into, int32_t x, int32_t y, int32_t w, int32_t h) {
	direct_at<engine::surface_init>(c, depth, into, u32(w), u32(h), 0, 1, 0, 0);
	direct_at<engine::surface_copy_area>(c, depth, art.surface_view(), into, u32(x), u32(y), 0, 0, u32(w), u32(h));
}

// The eight pieces of a frame, by where they go, as the frames' tables of
// control_styles have them.
enum Piece : uint32_t { top_left, top_right, bottom_left, bottom_right, top, bottom, left, right, pieces };

} // namespace

void popup_load_art(rc::Cpu& c) {
	// The pictures' surface and the style's background picture, where the
	// original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x308;
	const Art art(c, depth);
	civ3::storage_t<Sprite> picture_storage{};
	const Sprite picture = civ3::local_view<Sprite>(picture_storage);
	// The three styles of the controls' frames, side by side: each one's
	// eight pieces, its centre made its background surface (none where its
	// first pixel is 0xff, the transparent colour) with the pieces'
	// palette, and their table.
	if (const gaddr<char> path = art.resolve(::source_literals::str_old_interface.ptr()); art.changed(path, loaded_old_interface(c))) {
		art.read(path);
		const Array<Sprite, 3> sprites[pieces] = {art_assets::control_border_top_lefts(c),    art_assets::control_border_top_rights(c),
		                                  art_assets::control_border_bottom_lefts(c), art_assets::control_border_bottom_rights(c),
		                                  art_assets::control_border_tops(c),         art_assets::control_border_bottoms(c),
		                                  art_assets::control_border_lefts(c),        art_assets::control_border_rights(c)};
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t x = 8 + 0x2f * static_cast<int32_t>(k);
			const auto piece = [&](Piece p) { return sprites[p][k]; };
			cut(art, piece(top_left), x - 7, 1, 6, 6);
			cut(art, piece(top_right), x + 0x21, 1, 6, 6);
			cut(art, piece(bottom_left), x - 7, 0x29, 6, 6);
			cut(art, piece(bottom_right), x + 0x21, 0x29, 6, 6);
			cut(art, piece(top), x, 1, 0x20, 6);
			cut(art, piece(bottom), x, 0x29, 0x20, 6);
			cut(art, piece(left), x - 7, 8, 6, 0x20);
			cut(art, piece(right), x + 0x21, 8, 6, 0x20);
			const Surface background = art_assets::control_style_backgrounds(c)[k];
			direct_at<engine::surface_init>(c, depth, background, 0x20, 0x20, 8, 1, 0, 0);
			direct_at<engine::sprite_construct>(c, depth, picture);
			cut(art, picture, x, 8, 0x20, 0x20);
			direct_at<engine::sprite_draw>(c, depth, picture, background, 0, 0, Palette(c, 0));
			const JglSprite frame_corner(c, piece(top_left).jgl_sprite());
			const gaddr<JglPalette> palette = frame_corner.palette_at(c, depth);
			JglSurface(c, background.jgl_surface()).set_palette_at(c, depth, palette);
			const SurfaceFrame table = control_styles(c)[k];
			for (uint32_t p = 0; p < 4; ++p) table.corners()[p] = piece(static_cast<Piece>(p));
			for (uint32_t p = 0; p < 2; ++p) table.horizontal()[p] = piece(static_cast<Piece>(top + p));
			for (uint32_t p = 0; p < 2; ++p) table.vertical()[p] = piece(static_cast<Piece>(left + p));
			if (direct_at<engine::surface_get_pixel>(c, depth, background, 0, 0) == 0xff) {
				table.background() = nullptr;
				direct_at<engine::surface_release>(c, depth, background);
			} else {
				table.background() = background;
			}
			table.key() = 0xfd;
			picture.vtable() = CIV3_VTABLE(sprite_vtable);
			direct_at<engine::sprite_release>(c, depth, picture);
		}
		art.release();
	}
	// The popups' frame, its centre a surface of its own that nothing
	// reads.
	load(art, ::source_literals::str_popup_borders.ptr(), loaded_popup_borders(c), [&] {
		cut(art, art_assets::popup_border_top_left(c), 0xfb, 1, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_top(c), 0x139, 1, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_top_right(c), 0x177, 1, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_left(c), 0xfb, 0x2e, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_right(c), 0x177, 0x2e, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_bottom_left(c), 0xfb, 0x5b, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_bottom(c), 0x139, 0x5b, 0x3d, 0x2c);
		cut(art, art_assets::popup_border_bottom_right(c), 0x177, 0x5b, 0x3d, 0x2c);
		centre(c, depth, art, art_assets::popup_border_centre_surface(c), 0x139, 0x2e, 0x3d, 0x2c);
	});
	// The progress bars' frame and its centre.
	load(art, ::source_literals::str_progress_bar.ptr(), loaded_progress_bar(c), [&] {
		cut(art, art_assets::progress_border_top_left(c), 1, 1, 6, 6);
		cut(art, art_assets::progress_border_top(c), 8, 1, 6, 6);
		cut(art, art_assets::progress_border_top_right(c), 0xf, 1, 6, 6);
		cut(art, art_assets::progress_border_left(c), 1, 8, 6, 6);
		cut(art, art_assets::progress_border_right(c), 0xf, 8, 6, 6);
		cut(art, art_assets::progress_border_bottom_left(c), 1, 0xf, 6, 6);
		cut(art, art_assets::progress_border_bottom(c), 8, 0xf, 6, 6);
		cut(art, art_assets::progress_border_bottom_right(c), 0xf, 0xf, 6, 6);
		centre(c, depth, art, art_assets::progress_frame_background(c), 8, 8, 6, 6);
	});
}

void controls_load_art(rc::Cpu& c) {
	constexpr uint32_t depth = 0x2e4;
	const Art art(c, depth);
	// The city screen's icons of an airport and a harbour, and of barracks.
	load(art, ::source_literals::str_air_and_harbour.ptr(), loaded_air_and_harbour(c), [&] {
		cut(art, art_assets::airport_icon(c), 1, 1, 0x19, 0x11);
		cut(art, art_assets::harbour_icon(c), 0x1b, 1, 0x19, 0x11);
	});
	load(art, ::source_literals::str_barracks_icon.ptr(), loaded_barracks_icon(c),
	         [&] { cut(art, art_assets::barracks_icon(c), 1, 1, 0x19, 0x11); });
	// The exit button's three states.
	load(art, ::source_literals::str_exit_x.ptr(), loaded_exit_x(c), [&] {
		for (uint32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25) cut(art, art_assets::exit_x_sprites(c)[k], static_cast<int32_t>(x), 1, 0x24, 0x26);
	});
	// The drop lists' arrows, plain and pressed.
	load(art, ::source_literals::str_pulldown_arrows.ptr(), loaded_pulldown_arrows(c), [&] {
		cut(art, menu_scroll_icons(c)[0], 1, 1, 0x14, 0x14);
		cut(art, menu_scroll_icons(c)[1], 1, 0x15, 0x14, 0x14);
	});
	// The scroll bars' arrows, three states of each of four, of the large
	// and of the small bars, their thumbs and tracks, the sliders' track and
	// the lists' bar.
	load(art, ::source_literals::str_scroll.ptr(), loaded_scroll(c), [&] {
		const auto arrows = [&](Array<Sprite, 12> sprites, int32_t size, int32_t first, int32_t row_a, int32_t row_b, int32_t column_a,
		                        int32_t column_b) {
			const int32_t step = size + 3;
			for (uint32_t k = 0; k < 6; ++k)
				cut(art, sprites[k], first + step * static_cast<int32_t>(k % 3), k < 3 ? row_a : row_b, size, size);
			for (uint32_t k = 0; k < 6; ++k)
				cut(art, sprites[6 + k], k < 3 ? column_a : column_b, 2 + step * static_cast<int32_t>(k % 3), size, size);
		};
		arrows(scroll_arrow_sprites(c), 0x14, 2, 0x19, 2, 0x5e, 0x47);
		cut(art, scroll_thumb_sprite(c), 0x2e, 0x8b, 0x14, 0x14);
		cut(art, scroll_track_sprite(c), 9, 0x8b, 0x14, 0x14);
		cut(art, art_assets::slider_track_sprite(c), 9, 0x17c, 0x14, 0x14);
		arrows(small_scroll_arrow_sprites(c), 10, 0x75, 0xf, 2, 0xa9, 0x9c);
		cut(art, small_scroll_thumb_sprite(c), 0x33, 0xfe, 10, 10);
		cut(art, small_scroll_track_sprite(c), 0xe, 0xf9, 10, 0x14);
		cut(art, art_assets::list_bar_sprite(c), 0x77, 0x181, 0x14, 10);
	});
	// The round buttons: three sizes (20, 12 and 20 square) of three states.
	load(art, ::source_literals::str_buttons_final.ptr(), loaded_buttons_final(c), [&] {
		for (uint32_t row = 0; row < 3; ++row) {
			const int32_t size = row == 1 ? 0xc : 0x14;
			const int32_t y = row == 0 ? 1 : row == 1 ? 0x16 : 0x24;
			for (uint32_t k = 0, x = 1; k < 3; ++k, x += u32(size) + 1)
				cut(art, round_button_sprites(c)[3 * row + k], static_cast<int32_t>(x), y, size, size);
		}
	});
	// The exit box's background, whole, and its three states.
	load(art, ::source_literals::str_exit_box_background.ptr(), loaded_exit_box_background(c), [&] {
		const int32_t h = art.height();
		const int32_t w = art.width();
		cut(art, art_assets::exit_box_sprite(c), 0, 0, w, h);
	});
	load(art, ::source_literals::str_exit_box_states.ptr(), loaded_exit_box_states(c), [&] {
		for (uint32_t k = 0; k < 3; ++k) cut(art, advisor_close_sprites(c)[k], 0x48 * static_cast<int32_t>(k), 0, 0x47, 0x30);
	});
}

void cursors_load_art(rc::Cpu& c) {
	constexpr uint32_t depth = 0x2e4;
	const Art art(c, depth);
	// The cursors, side by side, each with its hot spot marked (colour
	// 0xfb) on the row above it and on the column left of it (the last
	// mark of each, else 0); then the units' ovals and the mark of a tile
	// worked by another city.
	load(art, ::source_literals::str_cursor_pcx.ptr(), loaded_cursor_pcx(c), [&] {
		const auto marked = [&](int32_t x, int32_t y) {
			return direct_at<engine::surface_get_pixel>(c, depth, art.surface_view(), u32(x), u32(y)) == 0xfb;
		};
		for (uint32_t k = 0; k < cursors; ++k) {
			const int32_t x = 1 + 0x21 * static_cast<int32_t>(k);
			int32_t hot_x = 0, hot_y = 0;
			for (int32_t j = 0; j < 0x20; ++j)
				if (marked(x + j, 0)) hot_x = j;
			for (int32_t j = 0; j < 0x20; ++j)
				if (marked(x - 1, j + 1)) hot_y = j;
			cut(art, screen_cursor_sprites(c)[k], x, 1, 0x20, 0x20);
			cursor_hot_x(c)[k] = hot_x;
			cursor_hot_y(c)[k] = hot_y;
		}
		cut(art, art_assets::unit_oval_zoomed_out_sprite(c), 0x103, 0x5a, 0x80, 0x40);
		cut(art, art_assets::unit_oval_sprite(c), 0x103, 0x9b, 0x80, 0x40);
		cut(art, art_assets::worked_elsewhere_sprite(c), 1, 0xdc, 0x80, 0x40);
	});
	direct_at<animator_load_cursor>(c, depth, the_animator(c));
}

void animator_load_cursor(rc::Cpu& c, Animator self) {
	direct<engine::unit_art_load_animation>(c, the_unit_art(c), ::source_literals::str_cursor_ini.ptr(), self.marker(),
		0, ~0u, 1, true);
}

void popup_paint_background(rc::Cpu& c, Window window, gaddr<const char> text, Surface surface) {
	if (!text) return;
	// The original passes the bounds along from its frame.
	constexpr uint32_t depth = 0x20;
	civ3::storage_t<UiRect> bounds_storage{};
	const UiRect bounds = civ3::local_view<UiRect>(bounds_storage);
	const auto jgl = [&] { return JglSurface(c, surface.jgl_surface()); };
	if (jgl()) jgl().as<engine::WindowSurface>().get_bounds_at(c, depth, bounds);
	direct_at<engine::surface_set_style0>(c, depth, surface, u32(window.title_colors()[0]), u32(window.title_colors()[1]),
		u32(window.title_colors()[2]), u32(window.title_colors()[3]));
	const DrawingFont none(c, 0);
	direct_at<engine::surface_set_font>(c, depth, surface, DrawingFont(c, window.title_font()), none, none, none);
	const Clip clip = bounds.as<Clip>();
	direct_at<engine::surface_set_clip>(c, depth, surface, clip);
	clip.left() = clip.left() + window.title_indent();
	const int32_t length = static_cast<int32_t>(Bytes(c, text).str().size());
	if (window.flags() & 0x10000) direct_at<engine::surface_draw_text_left_in_rect>(c, depth, surface, text, clip, length);
	else if (window.flags() & 0x40000) direct_at<engine::surface_draw_text_right_in_rect>(c, depth, surface, text, clip, length);
	else direct_at<engine::surface_draw_text_in_rect>(c, depth, surface, text, clip, length);
	if (jgl()) jgl().reset_clip_at(c, depth);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_load_art, civ3::ui::popup_load_art);
CIV3_ADAPTER(controls_load_art, civ3::ui::controls_load_art);
CIV3_ADAPTER(cursors_load_art, civ3::ui::cursors_load_art);
CIV3_ADAPTER(animator_load_cursor, civ3::ui::animator_load_cursor);
CIV3_ADAPTER(popup_paint_background, civ3::ui::popup_paint_background);
