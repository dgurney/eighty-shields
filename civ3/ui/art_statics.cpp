// The static constructors of the interface's global art: entries 0x0068018c
// to 0x00680288 of the C runtime's table of initialisers. Each constructs one
// global surface or sprite, or an array of them through the C runtime's
// array iterator, and gives atexit its destructor, which the C runtime's exit
// calls once, last constructed first. Nothing guards them: the table and
// atexit run each once. The art loaders fill them (popup_load_art,
// title_load_art and the start-up's others); `[globals]` in overrides.toml
// says which file each holds.
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);

namespace {

using civ3::gaddr;

uint32_t at_exit(rc::Cpu& c, uint32_t destroy) { return civ3::call(c, civ3_atexit, {destroy}); }

// A sprite's destructor, inlined: the sprite's own vtable put back over a
// derived one's, then its release.
uint32_t sprite_destroy(rc::Cpu& c, uint32_t sprite) {
	rc::wr32(c.mem, sprite, civ3::globals::sprite_vtable);
	return civ3::call_method(c, civ3_sprite_release, sprite);
}

uint32_t construct_array(rc::Cpu& c, uint32_t array, uint32_t size, int32_t count, uint32_t ctor, uint32_t dtor) {
	return civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(array), size, count, ctor, dtor);
}
uint32_t destroy_array(rc::Cpu& c, uint32_t array, uint32_t size, int32_t count, uint32_t dtor) {
	return civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(array), size, count, dtor);
}

} // namespace

// `<stem>_initialize` constructs the global and registers `<stem>_destroy`.
#define CIV3_STATIC_SURFACE(stem, object)                                                                               \
	CIV3_CDECL(stem##_initialize) {                                                                                     \
		civ3::call_method(c, civ3_surface_construct, civ3::globals::object);                                            \
		return at_exit(c, civ3::entries::stem##_destroy);                                                               \
	}                                                                                                                   \
	CIV3_CDECL(stem##_destroy) { return civ3::call_method(c, civ3_surface_destruct, civ3::globals::object); }

#define CIV3_STATIC_SURFACES(stem, object, count)                                                                       \
	CIV3_CDECL(stem##_initialize) {                                                                                     \
		construct_array(c, civ3::globals::object, civ3::Surface::size, count, civ3::entries::surface_construct,         \
		                civ3::entries::surface_destruct);                                                              \
		return at_exit(c, civ3::entries::stem##_destroy);                                                               \
	}                                                                                                                   \
	CIV3_CDECL(stem##_destroy) {                                                                                        \
		return destroy_array(c, civ3::globals::object, civ3::Surface::size, count, civ3::entries::surface_destruct);   \
	}

#define CIV3_STATIC_SPRITE(stem, object)                                                                                \
	CIV3_CDECL(stem##_initialize) {                                                                                     \
		civ3::call_method(c, civ3_sprite_construct, civ3::globals::object);                                             \
		return at_exit(c, civ3::entries::stem##_destroy);                                                               \
	}                                                                                                                   \
	CIV3_CDECL(stem##_destroy) { return sprite_destroy(c, civ3::globals::object); }

#define CIV3_STATIC_SPRITES(stem, object, count)                                                                        \
	CIV3_CDECL(stem##_initialize) {                                                                                     \
		construct_array(c, civ3::globals::object, civ3::Sprite::size, count, civ3::entries::sprite_construct,           \
		                civ3::entries::sprite_destruct);                                                               \
		return at_exit(c, civ3::entries::stem##_destroy);                                                               \
	}                                                                                                                   \
	CIV3_CDECL(stem##_destroy) {                                                                                        \
		return destroy_array(c, civ3::globals::object, civ3::Sprite::size, count, civ3::entries::sprite_destruct);     \
	}

// In the table's order, which is the order they are constructed in.
CIV3_STATIC_SURFACE(popup_border_centre_surface, popup_border_centre_surface)
CIV3_STATIC_SURFACE(progress_frame_background, progress_frame_background)
CIV3_STATIC_SURFACE(popup_background_surface, popup_background_surface)
CIV3_STATIC_SURFACES(control_style_backgrounds, control_style_backgrounds, 3)
CIV3_STATIC_SPRITE(foreign_deals_sprite, foreign_deals_sprite)
CIV3_STATIC_SPRITE(spaceship_panel_sprite, spaceship_panel_sprite)
CIV3_STATIC_SPRITE(harbour_icon, harbour_icon)
CIV3_STATIC_SPRITE(airport_icon, airport_icon)
CIV3_STATIC_SPRITE(barracks_icon, barracks_icon)
CIV3_STATIC_SPRITE(unit_oval_sprite, unit_oval_sprite)
CIV3_STATIC_SPRITE(unit_oval_zoomed_out_sprite, unit_oval_zoomed_out_sprite)
CIV3_STATIC_SPRITE(domestic_gold_icon, domestic_gold_icon)
CIV3_STATIC_SPRITE(popup_border_bottom, popup_border_bottom)
CIV3_STATIC_SPRITE(popup_border_bottom_left, popup_border_bottom_left)
CIV3_STATIC_SPRITE(popup_border_bottom_right, popup_border_bottom_right)
CIV3_STATIC_SPRITE(popup_border_left, popup_border_left)
CIV3_STATIC_SPRITE(popup_border_right, popup_border_right)
CIV3_STATIC_SPRITE(popup_border_top, popup_border_top)
CIV3_STATIC_SPRITE(popup_border_top_left, popup_border_top_left)
CIV3_STATIC_SPRITE(popup_border_top_right, popup_border_top_right)
CIV3_STATIC_SPRITE(progress_border_bottom, progress_border_bottom)
CIV3_STATIC_SPRITE(progress_border_bottom_left, progress_border_bottom_left)
CIV3_STATIC_SPRITE(progress_border_bottom_right, progress_border_bottom_right)
CIV3_STATIC_SPRITE(progress_border_top, progress_border_top)
CIV3_STATIC_SPRITE(progress_border_left, progress_border_left)
CIV3_STATIC_SPRITE(progress_border_right, progress_border_right)
CIV3_STATIC_SPRITE(progress_border_top_left, progress_border_top_left)
CIV3_STATIC_SPRITE(progress_border_top_right, progress_border_top_right)
CIV3_STATIC_SPRITE(scroll_track_sprite, scroll_track_sprite)
CIV3_STATIC_SPRITE(slider_track_sprite, unknown_00b617b0)
CIV3_STATIC_SPRITE(small_scroll_track_sprite, small_scroll_track_sprite)
CIV3_STATIC_SPRITE(list_bar_sprite, list_bar_sprite)
CIV3_STATIC_SPRITE(scroll_thumb_sprite, scroll_thumb_sprite)
CIV3_STATIC_SPRITE(small_scroll_thumb_sprite, small_scroll_thumb_sprite)
CIV3_STATIC_SPRITE(worked_elsewhere_sprite, worked_elsewhere_sprite)
CIV3_STATIC_SPRITE(title_background_sprite, title_background_sprite)
CIV3_STATIC_SPRITE(foreign_trade_tab_sprite, foreign_trade_tab_sprite)
CIV3_STATIC_SPRITE(foreign_tab_sprite, foreign_tab_sprite)
CIV3_STATIC_SPRITES(advisor_button_sprites, advisor_button_sprites, 3)
CIV3_STATIC_SPRITES(control_border_bottoms, control_border_bottoms, 3)
CIV3_STATIC_SPRITES(control_border_bottom_lefts, control_border_bottom_lefts, 3)
CIV3_STATIC_SPRITES(control_border_bottom_rights, control_border_bottom_rights, 3)
CIV3_STATIC_SPRITES(control_border_lefts, control_border_lefts, 3)
CIV3_STATIC_SPRITES(control_border_rights, control_border_rights, 3)
CIV3_STATIC_SPRITES(control_border_tops, control_border_tops, 3)
CIV3_STATIC_SPRITES(control_border_top_lefts, control_border_top_lefts, 3)
CIV3_STATIC_SPRITES(control_border_top_rights, control_border_top_rights, 3)
CIV3_STATIC_SPRITES(close_button_sprites, close_button_sprites, 3)
CIV3_STATIC_SPRITES(check_box_sprites, check_box_sprites, 3)
CIV3_STATIC_SPRITES(destroyed_city_sprites, destroyed_city_sprites, 3)
CIV3_STATIC_SPRITES(exit_x_sprites, exit_x_sprites, 3)
CIV3_STATIC_SPRITES(city_icon_sprites, city_icon_sprites, 3)
CIV3_STATIC_SPRITES(advisor_close_sprites, advisor_close_sprites, 3)
CIV3_STATIC_SPRITES(plane_sprites, plane_sprites, 6)
CIV3_STATIC_SPRITES(small_plane_sprites, small_plane_sprites, 6)
CIV3_STATIC_SPRITES(movement_led_sprites, movement_led_sprites, 3)
CIV3_STATIC_SPRITES(drag_states, drag_states, 2)
CIV3_STATIC_SPRITES(title_button_sprites, title_button_sprites, 4)
CIV3_STATIC_SPRITES(ok_button_sprites, ok_button_sprites, 3)
CIV3_STATIC_SPRITES(scroll_arrow_sprites, scroll_arrow_sprites, 12)
CIV3_STATIC_SPRITES(small_scroll_arrow_sprites, small_scroll_arrow_sprites, 12)
CIV3_STATIC_SPRITES(round_button_sprites, round_button_sprites, 9)
CIV3_STATIC_SPRITES(city_sprites, city_sprites, 0x50)
CIV3_STATIC_SPRITES(leader_pictures, leader_pictures, 0x180)
