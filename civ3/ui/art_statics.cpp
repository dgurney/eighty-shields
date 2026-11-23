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
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);

namespace {

namespace globals = civ3::globals;
namespace entries = civ3::entries;
using civ3::gaddr;

uint32_t at_exit(rc::Cpu& c, uint32_t destroy) { return civ3::call(c, civ3_atexit, {destroy}); }

uint32_t surface(rc::Cpu& c, uint32_t object, uint32_t destroy) {
	civ3::call_method(c, civ3_surface_construct, object);
	return at_exit(c, destroy);
}
uint32_t surface_destroy(rc::Cpu& c, uint32_t object) { return civ3::call_method(c, civ3_surface_destruct, object); }

uint32_t surfaces(rc::Cpu& c, uint32_t array, int32_t count, uint32_t destroy) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(array), civ3::Surface::size, count,
	                                                        entries::surface_construct, entries::surface_destruct);
	return at_exit(c, destroy);
}
uint32_t surfaces_destroy(rc::Cpu& c, uint32_t array, int32_t count) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(array), civ3::Surface::size, count,
	                                                       entries::surface_destruct);
	return 0;
}

uint32_t sprite(rc::Cpu& c, uint32_t object, uint32_t destroy) {
	civ3::call_method(c, civ3_sprite_construct, object);
	return at_exit(c, destroy);
}
// A sprite's destructor, inlined: the sprite's own vtable put back over a
// derived one's, then its release.
uint32_t sprite_destroy(rc::Cpu& c, uint32_t object) {
	rc::wr32(c.mem, object, globals::sprite_vtable);
	return civ3::call_method(c, civ3_sprite_release, object);
}

uint32_t sprites(rc::Cpu& c, uint32_t array, int32_t count, uint32_t destroy) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(array), civ3::Sprite::size, count,
	                                                        entries::sprite_construct, entries::sprite_destruct);
	return at_exit(c, destroy);
}
uint32_t sprites_destroy(rc::Cpu& c, uint32_t array, int32_t count) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(array), civ3::Sprite::size, count,
	                                                       entries::sprite_destruct);
	return 0;
}

} // namespace

// In the table's order, which is the order they are constructed in:
// `<name>_initialize` constructs the global and registers `<name>_destroy`.
CIV3_CDECL(popup_border_centre_surface_initialize) { return surface(c, globals::popup_border_centre_surface, entries::popup_border_centre_surface_destroy); }
CIV3_CDECL(popup_border_centre_surface_destroy) { return surface_destroy(c, globals::popup_border_centre_surface); }
CIV3_CDECL(progress_frame_background_initialize) { return surface(c, globals::progress_frame_background, entries::progress_frame_background_destroy); }
CIV3_CDECL(progress_frame_background_destroy) { return surface_destroy(c, globals::progress_frame_background); }
CIV3_CDECL(popup_background_surface_initialize) { return surface(c, globals::popup_background_surface, entries::popup_background_surface_destroy); }
CIV3_CDECL(popup_background_surface_destroy) { return surface_destroy(c, globals::popup_background_surface); }
CIV3_CDECL(control_style_backgrounds_initialize) { return surfaces(c, globals::control_style_backgrounds, 3, entries::control_style_backgrounds_destroy); }
CIV3_CDECL(control_style_backgrounds_destroy) { return surfaces_destroy(c, globals::control_style_backgrounds, 3); }
CIV3_CDECL(foreign_deals_sprite_initialize) { return sprite(c, globals::foreign_deals_sprite, entries::foreign_deals_sprite_destroy); }
CIV3_CDECL(foreign_deals_sprite_destroy) { return sprite_destroy(c, globals::foreign_deals_sprite); }
CIV3_CDECL(exit_box_sprite_initialize) { return sprite(c, globals::exit_box_sprite, entries::exit_box_sprite_destroy); }
CIV3_CDECL(exit_box_sprite_destroy) { return sprite_destroy(c, globals::exit_box_sprite); }
CIV3_CDECL(harbour_icon_initialize) { return sprite(c, globals::harbour_icon, entries::harbour_icon_destroy); }
CIV3_CDECL(harbour_icon_destroy) { return sprite_destroy(c, globals::harbour_icon); }
CIV3_CDECL(airport_icon_initialize) { return sprite(c, globals::airport_icon, entries::airport_icon_destroy); }
CIV3_CDECL(airport_icon_destroy) { return sprite_destroy(c, globals::airport_icon); }
CIV3_CDECL(barracks_icon_initialize) { return sprite(c, globals::barracks_icon, entries::barracks_icon_destroy); }
CIV3_CDECL(barracks_icon_destroy) { return sprite_destroy(c, globals::barracks_icon); }
CIV3_CDECL(unit_oval_sprite_initialize) { return sprite(c, globals::unit_oval_sprite, entries::unit_oval_sprite_destroy); }
CIV3_CDECL(unit_oval_sprite_destroy) { return sprite_destroy(c, globals::unit_oval_sprite); }
CIV3_CDECL(unit_oval_zoomed_out_sprite_initialize) { return sprite(c, globals::unit_oval_zoomed_out_sprite, entries::unit_oval_zoomed_out_sprite_destroy); }
CIV3_CDECL(unit_oval_zoomed_out_sprite_destroy) { return sprite_destroy(c, globals::unit_oval_zoomed_out_sprite); }
CIV3_CDECL(domestic_gold_icon_initialize) { return sprite(c, globals::domestic_gold_icon, entries::domestic_gold_icon_destroy); }
CIV3_CDECL(domestic_gold_icon_destroy) { return sprite_destroy(c, globals::domestic_gold_icon); }
CIV3_CDECL(popup_border_bottom_initialize) { return sprite(c, globals::popup_border_bottom, entries::popup_border_bottom_destroy); }
CIV3_CDECL(popup_border_bottom_destroy) { return sprite_destroy(c, globals::popup_border_bottom); }
CIV3_CDECL(popup_border_bottom_left_initialize) { return sprite(c, globals::popup_border_bottom_left, entries::popup_border_bottom_left_destroy); }
CIV3_CDECL(popup_border_bottom_left_destroy) { return sprite_destroy(c, globals::popup_border_bottom_left); }
CIV3_CDECL(popup_border_bottom_right_initialize) { return sprite(c, globals::popup_border_bottom_right, entries::popup_border_bottom_right_destroy); }
CIV3_CDECL(popup_border_bottom_right_destroy) { return sprite_destroy(c, globals::popup_border_bottom_right); }
CIV3_CDECL(popup_border_left_initialize) { return sprite(c, globals::popup_border_left, entries::popup_border_left_destroy); }
CIV3_CDECL(popup_border_left_destroy) { return sprite_destroy(c, globals::popup_border_left); }
CIV3_CDECL(popup_border_right_initialize) { return sprite(c, globals::popup_border_right, entries::popup_border_right_destroy); }
CIV3_CDECL(popup_border_right_destroy) { return sprite_destroy(c, globals::popup_border_right); }
CIV3_CDECL(popup_border_top_initialize) { return sprite(c, globals::popup_border_top, entries::popup_border_top_destroy); }
CIV3_CDECL(popup_border_top_destroy) { return sprite_destroy(c, globals::popup_border_top); }
CIV3_CDECL(popup_border_top_left_initialize) { return sprite(c, globals::popup_border_top_left, entries::popup_border_top_left_destroy); }
CIV3_CDECL(popup_border_top_left_destroy) { return sprite_destroy(c, globals::popup_border_top_left); }
CIV3_CDECL(popup_border_top_right_initialize) { return sprite(c, globals::popup_border_top_right, entries::popup_border_top_right_destroy); }
CIV3_CDECL(popup_border_top_right_destroy) { return sprite_destroy(c, globals::popup_border_top_right); }
CIV3_CDECL(progress_border_bottom_initialize) { return sprite(c, globals::progress_border_bottom, entries::progress_border_bottom_destroy); }
CIV3_CDECL(progress_border_bottom_destroy) { return sprite_destroy(c, globals::progress_border_bottom); }
CIV3_CDECL(progress_border_bottom_left_initialize) { return sprite(c, globals::progress_border_bottom_left, entries::progress_border_bottom_left_destroy); }
CIV3_CDECL(progress_border_bottom_left_destroy) { return sprite_destroy(c, globals::progress_border_bottom_left); }
CIV3_CDECL(progress_border_bottom_right_initialize) { return sprite(c, globals::progress_border_bottom_right, entries::progress_border_bottom_right_destroy); }
CIV3_CDECL(progress_border_bottom_right_destroy) { return sprite_destroy(c, globals::progress_border_bottom_right); }
CIV3_CDECL(progress_border_top_initialize) { return sprite(c, globals::progress_border_top, entries::progress_border_top_destroy); }
CIV3_CDECL(progress_border_top_destroy) { return sprite_destroy(c, globals::progress_border_top); }
CIV3_CDECL(progress_border_left_initialize) { return sprite(c, globals::progress_border_left, entries::progress_border_left_destroy); }
CIV3_CDECL(progress_border_left_destroy) { return sprite_destroy(c, globals::progress_border_left); }
CIV3_CDECL(progress_border_right_initialize) { return sprite(c, globals::progress_border_right, entries::progress_border_right_destroy); }
CIV3_CDECL(progress_border_right_destroy) { return sprite_destroy(c, globals::progress_border_right); }
CIV3_CDECL(progress_border_top_left_initialize) { return sprite(c, globals::progress_border_top_left, entries::progress_border_top_left_destroy); }
CIV3_CDECL(progress_border_top_left_destroy) { return sprite_destroy(c, globals::progress_border_top_left); }
CIV3_CDECL(progress_border_top_right_initialize) { return sprite(c, globals::progress_border_top_right, entries::progress_border_top_right_destroy); }
CIV3_CDECL(progress_border_top_right_destroy) { return sprite_destroy(c, globals::progress_border_top_right); }
CIV3_CDECL(scroll_track_sprite_initialize) { return sprite(c, globals::scroll_track_sprite, entries::scroll_track_sprite_destroy); }
CIV3_CDECL(scroll_track_sprite_destroy) { return sprite_destroy(c, globals::scroll_track_sprite); }
CIV3_CDECL(slider_track_sprite_initialize) { return sprite(c, globals::slider_track_sprite, entries::slider_track_sprite_destroy); }
CIV3_CDECL(slider_track_sprite_destroy) { return sprite_destroy(c, globals::slider_track_sprite); }
CIV3_CDECL(small_scroll_track_sprite_initialize) { return sprite(c, globals::small_scroll_track_sprite, entries::small_scroll_track_sprite_destroy); }
CIV3_CDECL(small_scroll_track_sprite_destroy) { return sprite_destroy(c, globals::small_scroll_track_sprite); }
CIV3_CDECL(list_bar_sprite_initialize) { return sprite(c, globals::list_bar_sprite, entries::list_bar_sprite_destroy); }
CIV3_CDECL(list_bar_sprite_destroy) { return sprite_destroy(c, globals::list_bar_sprite); }
CIV3_CDECL(scroll_thumb_sprite_initialize) { return sprite(c, globals::scroll_thumb_sprite, entries::scroll_thumb_sprite_destroy); }
CIV3_CDECL(scroll_thumb_sprite_destroy) { return sprite_destroy(c, globals::scroll_thumb_sprite); }
CIV3_CDECL(small_scroll_thumb_sprite_initialize) { return sprite(c, globals::small_scroll_thumb_sprite, entries::small_scroll_thumb_sprite_destroy); }
CIV3_CDECL(small_scroll_thumb_sprite_destroy) { return sprite_destroy(c, globals::small_scroll_thumb_sprite); }
CIV3_CDECL(worked_elsewhere_sprite_initialize) { return sprite(c, globals::worked_elsewhere_sprite, entries::worked_elsewhere_sprite_destroy); }
CIV3_CDECL(worked_elsewhere_sprite_destroy) { return sprite_destroy(c, globals::worked_elsewhere_sprite); }
CIV3_CDECL(title_background_sprite_initialize) { return sprite(c, globals::title_background_sprite, entries::title_background_sprite_destroy); }
CIV3_CDECL(title_background_sprite_destroy) { return sprite_destroy(c, globals::title_background_sprite); }
CIV3_CDECL(foreign_trade_tab_sprite_initialize) { return sprite(c, globals::foreign_trade_tab_sprite, entries::foreign_trade_tab_sprite_destroy); }
CIV3_CDECL(foreign_trade_tab_sprite_destroy) { return sprite_destroy(c, globals::foreign_trade_tab_sprite); }
CIV3_CDECL(foreign_tab_sprite_initialize) { return sprite(c, globals::foreign_tab_sprite, entries::foreign_tab_sprite_destroy); }
CIV3_CDECL(foreign_tab_sprite_destroy) { return sprite_destroy(c, globals::foreign_tab_sprite); }
CIV3_CDECL(advisor_button_sprites_initialize) { return sprites(c, globals::advisor_button_sprites, 3, entries::advisor_button_sprites_destroy); }
CIV3_CDECL(advisor_button_sprites_destroy) { return sprites_destroy(c, globals::advisor_button_sprites, 3); }
CIV3_CDECL(control_border_bottoms_initialize) { return sprites(c, globals::control_border_bottoms, 3, entries::control_border_bottoms_destroy); }
CIV3_CDECL(control_border_bottoms_destroy) { return sprites_destroy(c, globals::control_border_bottoms, 3); }
CIV3_CDECL(control_border_bottom_lefts_initialize) { return sprites(c, globals::control_border_bottom_lefts, 3, entries::control_border_bottom_lefts_destroy); }
CIV3_CDECL(control_border_bottom_lefts_destroy) { return sprites_destroy(c, globals::control_border_bottom_lefts, 3); }
CIV3_CDECL(control_border_bottom_rights_initialize) { return sprites(c, globals::control_border_bottom_rights, 3, entries::control_border_bottom_rights_destroy); }
CIV3_CDECL(control_border_bottom_rights_destroy) { return sprites_destroy(c, globals::control_border_bottom_rights, 3); }
CIV3_CDECL(control_border_lefts_initialize) { return sprites(c, globals::control_border_lefts, 3, entries::control_border_lefts_destroy); }
CIV3_CDECL(control_border_lefts_destroy) { return sprites_destroy(c, globals::control_border_lefts, 3); }
CIV3_CDECL(control_border_rights_initialize) { return sprites(c, globals::control_border_rights, 3, entries::control_border_rights_destroy); }
CIV3_CDECL(control_border_rights_destroy) { return sprites_destroy(c, globals::control_border_rights, 3); }
CIV3_CDECL(control_border_tops_initialize) { return sprites(c, globals::control_border_tops, 3, entries::control_border_tops_destroy); }
CIV3_CDECL(control_border_tops_destroy) { return sprites_destroy(c, globals::control_border_tops, 3); }
CIV3_CDECL(control_border_top_lefts_initialize) { return sprites(c, globals::control_border_top_lefts, 3, entries::control_border_top_lefts_destroy); }
CIV3_CDECL(control_border_top_lefts_destroy) { return sprites_destroy(c, globals::control_border_top_lefts, 3); }
CIV3_CDECL(control_border_top_rights_initialize) { return sprites(c, globals::control_border_top_rights, 3, entries::control_border_top_rights_destroy); }
CIV3_CDECL(control_border_top_rights_destroy) { return sprites_destroy(c, globals::control_border_top_rights, 3); }
CIV3_CDECL(close_button_sprites_initialize) { return sprites(c, globals::close_button_sprites, 3, entries::close_button_sprites_destroy); }
CIV3_CDECL(close_button_sprites_destroy) { return sprites_destroy(c, globals::close_button_sprites, 3); }
CIV3_CDECL(check_box_sprites_initialize) { return sprites(c, globals::check_box_sprites, 3, entries::check_box_sprites_destroy); }
CIV3_CDECL(check_box_sprites_destroy) { return sprites_destroy(c, globals::check_box_sprites, 3); }
CIV3_CDECL(destroyed_city_sprites_initialize) { return sprites(c, globals::destroyed_city_sprites, 3, entries::destroyed_city_sprites_destroy); }
CIV3_CDECL(destroyed_city_sprites_destroy) { return sprites_destroy(c, globals::destroyed_city_sprites, 3); }
CIV3_CDECL(exit_x_sprites_initialize) { return sprites(c, globals::exit_x_sprites, 3, entries::exit_x_sprites_destroy); }
CIV3_CDECL(exit_x_sprites_destroy) { return sprites_destroy(c, globals::exit_x_sprites, 3); }
CIV3_CDECL(city_icon_sprites_initialize) { return sprites(c, globals::city_icon_sprites, 3, entries::city_icon_sprites_destroy); }
CIV3_CDECL(city_icon_sprites_destroy) { return sprites_destroy(c, globals::city_icon_sprites, 3); }
CIV3_CDECL(advisor_close_sprites_initialize) { return sprites(c, globals::advisor_close_sprites, 3, entries::advisor_close_sprites_destroy); }
CIV3_CDECL(advisor_close_sprites_destroy) { return sprites_destroy(c, globals::advisor_close_sprites, 3); }
CIV3_CDECL(plane_sprites_initialize) { return sprites(c, globals::plane_sprites, 6, entries::plane_sprites_destroy); }
CIV3_CDECL(plane_sprites_destroy) { return sprites_destroy(c, globals::plane_sprites, 6); }
CIV3_CDECL(small_plane_sprites_initialize) { return sprites(c, globals::small_plane_sprites, 6, entries::small_plane_sprites_destroy); }
CIV3_CDECL(small_plane_sprites_destroy) { return sprites_destroy(c, globals::small_plane_sprites, 6); }
CIV3_CDECL(movement_led_sprites_initialize) { return sprites(c, globals::movement_led_sprites, 3, entries::movement_led_sprites_destroy); }
CIV3_CDECL(movement_led_sprites_destroy) { return sprites_destroy(c, globals::movement_led_sprites, 3); }
CIV3_CDECL(menu_scroll_arrows_initialize) { return sprites(c, globals::menu_scroll_arrows, 2, entries::menu_scroll_arrows_destroy); }
CIV3_CDECL(menu_scroll_arrows_destroy) { return sprites_destroy(c, globals::menu_scroll_arrows, 2); }
CIV3_CDECL(title_button_sprites_initialize) { return sprites(c, globals::title_button_sprites, 4, entries::title_button_sprites_destroy); }
CIV3_CDECL(title_button_sprites_destroy) { return sprites_destroy(c, globals::title_button_sprites, 4); }
CIV3_CDECL(ok_button_sprites_initialize) { return sprites(c, globals::ok_button_sprites, 3, entries::ok_button_sprites_destroy); }
CIV3_CDECL(ok_button_sprites_destroy) { return sprites_destroy(c, globals::ok_button_sprites, 3); }
CIV3_CDECL(scroll_arrow_sprites_initialize) { return sprites(c, globals::scroll_arrow_sprites, 0xc, entries::scroll_arrow_sprites_destroy); }
CIV3_CDECL(scroll_arrow_sprites_destroy) { return sprites_destroy(c, globals::scroll_arrow_sprites, 0xc); }
CIV3_CDECL(small_scroll_arrow_sprites_initialize) { return sprites(c, globals::small_scroll_arrow_sprites, 0xc, entries::small_scroll_arrow_sprites_destroy); }
CIV3_CDECL(small_scroll_arrow_sprites_destroy) { return sprites_destroy(c, globals::small_scroll_arrow_sprites, 0xc); }
CIV3_CDECL(round_button_sprites_initialize) { return sprites(c, globals::round_button_sprites, 9, entries::round_button_sprites_destroy); }
CIV3_CDECL(round_button_sprites_destroy) { return sprites_destroy(c, globals::round_button_sprites, 9); }
CIV3_CDECL(city_sprites_initialize) { return sprites(c, globals::city_sprites, 0x50, entries::city_sprites_destroy); }
CIV3_CDECL(city_sprites_destroy) { return sprites_destroy(c, globals::city_sprites, 0x50); }
CIV3_CDECL(leader_pictures_initialize) { return sprites(c, globals::leader_pictures, 0x180, entries::leader_pictures_destroy); }
CIV3_CDECL(leader_pictures_destroy) { return sprites_destroy(c, globals::leader_pictures, 0x180); }
