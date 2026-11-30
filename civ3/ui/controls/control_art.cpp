// The controls', popups' and cursors' art (civ3/include/civ3/ui/control_art.h).

#include "civ3/engine/unit_art.h"
#include "civ3/engine/state.h"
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
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/art_loader.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/state.h"
#include "civ3/text.h"
#include <cstring>

namespace civ3::ui {

namespace {

CIV3_GLOBAL(loaded_air_and_harbour, loaded_air_and_harbour, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_barracks_icon, loaded_barracks_icon, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_buttons_final, loaded_buttons_final, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_cursor_pcx, loaded_cursor_pcx, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_exit_box_background, loaded_exit_box_background, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_exit_box_states, loaded_exit_box_states, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_exit_x, loaded_exit_x, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_old_interface, loaded_old_interface, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_popup_borders, loaded_popup_borders, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_progress_bar, loaded_progress_bar, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_pulldown_arrows, loaded_pulldown_arrows, ::civ3::FixedString<0x104>);
CIV3_GLOBAL(loaded_scroll, loaded_scroll, ::civ3::FixedString<0x104>);

// Read a changed picture, take its cuts and let go of the surface.
template <typename Cuts> void load(Art& art, gaddr<const char> name, civ3::FixedString<0x104>& loaded, Cuts cuts) {
	const gaddr<char> path = art.resolve(name);
	if (!art.changed(path, loaded)) return;
	art.read(path);
	cuts();
	art.release();
}

void cut(Art& art, Sprite* sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
	art.cut(sprite, x, y, w, h, 1);
}

// Copy the center of the frame into a surface of its own.
void centre(Art& art, Surface* into, int32_t x, int32_t y, int32_t w, int32_t h) {
	engine::surface_init(into, static_cast<uint32_t>(w), static_cast<uint32_t>(h), 0, 1, 0, 0);
	engine::surface_copy_area(art.surface_view(), into, static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
}

// The eight pieces of a frame, by where they go, as the frames' tables of
// control_styles have them.
enum Piece : uint32_t { top_left, top_right, bottom_left, bottom_right, top, bottom, left, right, pieces };

} // namespace

void popup_load_art() {
	// The pictures' surface and the style's background picture, where the
	// original's frame has them; the calls go below them.
	Art art;
	Sprite picture_storage{};
	Sprite* picture = civ3::local_view<Sprite>(picture_storage);
	// The three styles of the controls' frames, side by side: each one's
	// eight pieces, its centre made its background surface (none where its
	// first pixel is 0xff, the transparent colour) with the pieces'
	// palette, and their table.
	if (const gaddr<char> path = art.resolve(::source_literals::str_old_interface.ptr()); art.changed(path, loaded_old_interface())) {
		art.read(path);
		Sprite* const sprites[pieces] = {art_assets::control_border_top_lefts(),    art_assets::control_border_top_rights(),
		                                  art_assets::control_border_bottom_lefts(), art_assets::control_border_bottom_rights(),
		                                  art_assets::control_border_tops(),         art_assets::control_border_bottoms(),
		                                  art_assets::control_border_lefts(),        art_assets::control_border_rights()};
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t x = 8 + 0x2f * static_cast<int32_t>(k);
			const auto piece = [&](Piece p) { return &sprites[p][k]; };
			cut(art, piece(top_left), x - 7, 1, 6, 6);
			cut(art, piece(top_right), x + 0x21, 1, 6, 6);
			cut(art, piece(bottom_left), x - 7, 0x29, 6, 6);
			cut(art, piece(bottom_right), x + 0x21, 0x29, 6, 6);
			cut(art, piece(top), x, 1, 0x20, 6);
			cut(art, piece(bottom), x, 0x29, 0x20, 6);
			cut(art, piece(left), x - 7, 8, 6, 0x20);
			cut(art, piece(right), x + 0x21, 8, 6, 0x20);
			Surface* background = &art_assets::control_style_backgrounds()[k];
			engine::surface_init(background, 0x20, 0x20, 8, 1, 0, 0);
			engine::sprite_construct(picture);
			cut(art, picture, x, 8, 0x20, 0x20);
			engine::sprite_draw(picture, background, 0, 0, nullptr);
			JglSprite* frame_corner(piece(top_left)->jgl_sprite);
			JglPalette* palette = frame_corner->palette();
			civ3::cast<JglSurface*>(background->jgl_surface)->set_palette(palette);
			SurfaceFrame* table = &control_styles()[k];
			for (uint32_t p = 0; p < 4; ++p) table->corners[p] = piece(static_cast<Piece>(p));
			for (uint32_t p = 0; p < 2; ++p) table->horizontal[p] = piece(static_cast<Piece>(top + p));
			for (uint32_t p = 0; p < 2; ++p) table->vertical[p] = piece(static_cast<Piece>(left + p));
			if (engine::surface_get_pixel(background, 0, 0) == 0xff) {
				table->background = nullptr;
				engine::surface_release(background);
			} else {
				table->background = background;
			}
			table->key = 0xfd;
			picture->vtable = CIV3_VTABLE(sprite_vtable);
			engine::sprite_release(picture);
		}
		art.release();
	}
	// The popups' frame, its centre a surface of its own that nothing
	// reads.
	load(art, ::source_literals::str_popup_borders.ptr(), loaded_popup_borders(), [&] {
		cut(art, &art_assets::popup_border_top_left(), 0xfb, 1, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_top(), 0x139, 1, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_top_right(), 0x177, 1, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_left(), 0xfb, 0x2e, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_right(), 0x177, 0x2e, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_bottom_left(), 0xfb, 0x5b, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_bottom(), 0x139, 0x5b, 0x3d, 0x2c);
		cut(art, &art_assets::popup_border_bottom_right(), 0x177, 0x5b, 0x3d, 0x2c);
		centre(art, &art_assets::popup_border_centre_surface(), 0x139, 0x2e, 0x3d, 0x2c);
	});
	// The progress bars' frame and its centre.
	load(art, ::source_literals::str_progress_bar.ptr(), loaded_progress_bar(), [&] {
		cut(art, &art_assets::progress_border_top_left(), 1, 1, 6, 6);
		cut(art, &art_assets::progress_border_top(), 8, 1, 6, 6);
		cut(art, &art_assets::progress_border_top_right(), 0xf, 1, 6, 6);
		cut(art, &art_assets::progress_border_left(), 1, 8, 6, 6);
		cut(art, &art_assets::progress_border_right(), 0xf, 8, 6, 6);
		cut(art, &art_assets::progress_border_bottom_left(), 1, 0xf, 6, 6);
		cut(art, &art_assets::progress_border_bottom(), 8, 0xf, 6, 6);
		cut(art, &art_assets::progress_border_bottom_right(), 0xf, 0xf, 6, 6);
		centre(art, &art_assets::progress_frame_background(), 8, 8, 6, 6);
	});
}

void controls_load_art() {
	Art art;
	// The city screen's icons of an airport and a harbour, and of barracks.
	load(art, ::source_literals::str_air_and_harbour.ptr(), loaded_air_and_harbour(), [&] {
		cut(art, &art_assets::airport_icon(), 1, 1, 0x19, 0x11);
		cut(art, &art_assets::harbour_icon(), 0x1b, 1, 0x19, 0x11);
	});
	load(art, ::source_literals::str_barracks_icon.ptr(), loaded_barracks_icon(),
	         [&] { cut(art, &art_assets::barracks_icon(), 1, 1, 0x19, 0x11); });
	// The exit button's three states.
	load(art, ::source_literals::str_exit_x.ptr(), loaded_exit_x(), [&] {
		for (uint32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25) cut(art, &art_assets::exit_x_sprites()[static_cast<int32_t>(k)], static_cast<int32_t>(x), 1, 0x24, 0x26);
	});
	// The drop lists' arrows, plain and pressed.
	load(art, ::source_literals::str_pulldown_arrows.ptr(), loaded_pulldown_arrows(), [&] {
		cut(art, &menu_scroll_arrows()[0], 1, 1, 0x14, 0x14);
		cut(art, &menu_scroll_arrows()[1], 1, 0x15, 0x14, 0x14);
	});
	// The scroll bars' arrows, three states of each of four, of the large
	// and of the small bars, their thumbs and tracks, the sliders' track and
	// the lists' bar.
	load(art, ::source_literals::str_scroll.ptr(), loaded_scroll(), [&] {
		const auto arrows = [&](Sprite (&sprites)[12], int32_t size, int32_t first, int32_t row_a, int32_t row_b, int32_t column_a,
		                        int32_t column_b) {
			const int32_t step = size + 3;
			for (uint32_t k = 0; k < 6; ++k)
				cut(art, &sprites[k], first + step * static_cast<int32_t>(k % 3), k < 3 ? row_a : row_b, size, size);
			for (uint32_t k = 0; k < 6; ++k)
				cut(art, &sprites[static_cast<int32_t>(6 + k)], k < 3 ? column_a : column_b, 2 + step * static_cast<int32_t>(k % 3), size, size);
		};
		arrows(scroll_arrow_sprites(), 0x14, 2, 0x19, 2, 0x5e, 0x47);
		cut(art, &scroll_thumb_sprite(), 0x2e, 0x8b, 0x14, 0x14);
		cut(art, &scroll_track_sprite(), 9, 0x8b, 0x14, 0x14);
		cut(art, &art_assets::slider_track_sprite(), 9, 0x17c, 0x14, 0x14);
		arrows(small_scroll_arrow_sprites(), 10, 0x75, 0xf, 2, 0xa9, 0x9c);
		cut(art, &small_scroll_thumb_sprite(), 0x33, 0xfe, 10, 10);
		cut(art, &small_scroll_track_sprite(), 0xe, 0xf9, 10, 0x14);
		cut(art, &art_assets::list_bar_sprite(), 0x77, 0x181, 0x14, 10);
	});
	// The round buttons: three sizes (20, 12 and 20 square) of three states.
	load(art, ::source_literals::str_buttons_final.ptr(), loaded_buttons_final(), [&] {
		for (uint32_t row = 0; row < 3; ++row) {
			const int32_t size = row == 1 ? 0xc : 0x14;
			const int32_t y = row == 0 ? 1 : row == 1 ? 0x16 : 0x24;
			for (uint32_t k = 0, x = 1; k < 3; ++k, x += static_cast<uint32_t>(size) + 1)
				cut(art, &round_button_sprites()[static_cast<int32_t>(3 * row + k)], static_cast<int32_t>(x), y, size, size);
		}
	});
	// The exit box's background, whole, and its three states.
	load(art, ::source_literals::str_exit_box_background.ptr(), loaded_exit_box_background(), [&] {
		const int32_t h = art.height();
		const int32_t w = art.width();
		cut(art, &art_assets::exit_box_sprite(), 0, 0, w, h);
	});
	load(art, ::source_literals::str_exit_box_states.ptr(), loaded_exit_box_states(), [&] {
		for (uint32_t k = 0; k < 3; ++k) cut(art, &advisor_close_sprites()[k], 0x48 * static_cast<int32_t>(k), 0, 0x47, 0x30);
	});
}

void cursors_load_art() {
	Art art;
	// The cursors, side by side, each with its hot spot marked (colour
	// 0xfb) on the row above it and on the column left of it (the last
	// mark of each, else 0); then the units' ovals and the mark of a tile
	// worked by another city.
	load(art, ::source_literals::str_cursor_pcx.ptr(), loaded_cursor_pcx(), [&] {
		const auto marked = [&](int32_t x, int32_t y) {
			return engine::surface_get_pixel(art.surface_view(), static_cast<uint32_t>(x), static_cast<uint32_t>(y)) == 0xfb;
		};
		for (uint32_t k = 0; k < cursors; ++k) {
			const int32_t x = 1 + 0x21 * static_cast<int32_t>(k);
			int32_t hot_x = 0, hot_y = 0;
			for (int32_t j = 0; j < 0x20; ++j)
				if (marked(x + j, 0)) hot_x = j;
			for (int32_t j = 0; j < 0x20; ++j)
				if (marked(x - 1, j + 1)) hot_y = j;
			cut(art, &screen_cursor_sprites()[k], x, 1, 0x20, 0x20);
			cursor_hot_x()[k] = hot_x;
			cursor_hot_y()[k] = hot_y;
		}
		cut(art, &art_assets::unit_oval_zoomed_out_sprite(), 0x103, 0x5a, 0x80, 0x40);
		cut(art, &art_assets::unit_oval_sprite(), 0x103, 0x9b, 0x80, 0x40);
		cut(art, &art_assets::worked_elsewhere_sprite(), 1, 0xdc, 0x80, 0x40);
	});
	animator_load_cursor(&the_animator());
}

void animator_load_cursor(Animator* self) {
	engine::unit_art_load_animation(&the_unit_art(), ::source_literals::str_cursor_ini.ptr(), &self->marker, 0, ~0u, 1, true);
}

void popup_paint_background(Window* window, gaddr<const char> text, Surface* surface) {
	if (!text) return;
	// The original passes the bounds along from its frame.
	UiRect bounds_storage{};
	UiRect* bounds = civ3::local_view<UiRect>(bounds_storage);
	const auto jgl = [&] { return civ3::cast<JglSurface*>(surface->jgl_surface); };
	if (jgl()) civ3::cast<engine::WindowSurface*>(jgl())->get_bounds(bounds);
	engine::surface_set_style0(surface, static_cast<uint32_t>(window->title_colors[0]), static_cast<uint32_t>(window->title_colors[1]), static_cast<uint32_t>(window->title_colors[2]), static_cast<uint32_t>(window->title_colors[3]));
	DrawingFont* none(0);
	engine::surface_set_font(surface, civ3::cast<DrawingFont*>(window->title_font), none, none, none);
	Clip* clip = civ3::cast<Clip*>(bounds);
	engine::surface_set_clip(surface, clip);
	clip->left = clip->left + window->title_indent;
	const int32_t length = static_cast<int32_t>(std::strlen(chars(text)));
	if (window->flags & 0x10000) engine::surface_draw_text_left_in_rect(surface, text, clip, length);
	else if (window->flags & 0x40000) engine::surface_draw_text_right_in_rect(surface, text, clip, length);
	else engine::surface_draw_text_in_rect(surface, text, clip, length);
	if (jgl()) jgl()->reset_clip();
}

} // namespace civ3::ui

