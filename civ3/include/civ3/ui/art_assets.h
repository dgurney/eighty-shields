// Sprite and surface globals shared by the interface's art loaders and
// its C runtime initializers.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"

namespace civ3::art_assets {

CIV3_GLOBAL(popup_border_centre_surface, popup_border_centre_surface, Surface);
CIV3_GLOBAL(progress_frame_background, progress_frame_background, Surface);
CIV3_GLOBAL(popup_background_surface, popup_background_surface, Surface);
CIV3_GLOBAL(control_style_backgrounds, control_style_backgrounds, embed<Surface>[3]);
CIV3_GLOBAL(foreign_deals_sprite, foreign_deals_sprite, Sprite);
CIV3_GLOBAL(exit_box_sprite, exit_box_sprite, Sprite);
CIV3_GLOBAL(harbour_icon, harbour_icon, Sprite);
CIV3_GLOBAL(airport_icon, airport_icon, Sprite);
CIV3_GLOBAL(barracks_icon, barracks_icon, Sprite);
CIV3_GLOBAL(unit_oval_sprite, unit_oval_sprite, Sprite);
CIV3_GLOBAL(unit_oval_zoomed_out_sprite, unit_oval_zoomed_out_sprite, Sprite);
CIV3_GLOBAL(domestic_gold_icon, domestic_gold_icon, Sprite);
CIV3_GLOBAL(popup_border_bottom, popup_border_bottom, Sprite);
CIV3_GLOBAL(popup_border_bottom_left, popup_border_bottom_left, Sprite);
CIV3_GLOBAL(popup_border_bottom_right, popup_border_bottom_right, Sprite);
CIV3_GLOBAL(popup_border_left, popup_border_left, Sprite);
CIV3_GLOBAL(popup_border_right, popup_border_right, Sprite);
CIV3_GLOBAL(popup_border_top, popup_border_top, Sprite);
CIV3_GLOBAL(popup_border_top_left, popup_border_top_left, Sprite);
CIV3_GLOBAL(popup_border_top_right, popup_border_top_right, Sprite);
CIV3_GLOBAL(progress_border_bottom, progress_border_bottom, Sprite);
CIV3_GLOBAL(progress_border_bottom_left, progress_border_bottom_left, Sprite);
CIV3_GLOBAL(progress_border_bottom_right, progress_border_bottom_right, Sprite);
CIV3_GLOBAL(progress_border_top, progress_border_top, Sprite);
CIV3_GLOBAL(progress_border_left, progress_border_left, Sprite);
CIV3_GLOBAL(progress_border_right, progress_border_right, Sprite);
CIV3_GLOBAL(progress_border_top_left, progress_border_top_left, Sprite);
CIV3_GLOBAL(progress_border_top_right, progress_border_top_right, Sprite);
CIV3_GLOBAL(slider_track_sprite, slider_track_sprite, Sprite);
CIV3_GLOBAL(list_bar_sprite, list_bar_sprite, Sprite);
CIV3_GLOBAL(worked_elsewhere_sprite, worked_elsewhere_sprite, Sprite);
CIV3_GLOBAL(foreign_trade_tab_sprite, foreign_trade_tab_sprite, Sprite);
CIV3_GLOBAL(foreign_tab_sprite, foreign_tab_sprite, Sprite);
CIV3_GLOBAL(the_city_cursor, city_cursor, Sprite);
CIV3_GLOBAL(city_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(city_cursor_y, city_cursor_y, int32_t);
CIV3_GLOBAL(advisor_button_sprites, advisor_button_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_bottoms, control_border_bottoms, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_bottom_lefts, control_border_bottom_lefts, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_bottom_rights, control_border_bottom_rights, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_lefts, control_border_lefts, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_rights, control_border_rights, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_tops, control_border_tops, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_top_lefts, control_border_top_lefts, embed<Sprite>[3]);
CIV3_GLOBAL(control_border_top_rights, control_border_top_rights, embed<Sprite>[3]);
CIV3_GLOBAL(destroyed_city_sprites, destroyed_city_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(exit_x_sprites, exit_x_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(city_icon_sprites, city_icon_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(plane_sprites, plane_sprites, embed<Sprite>[6]);
CIV3_GLOBAL(small_plane_sprites, small_plane_sprites, embed<Sprite>[6]);
CIV3_GLOBAL(movement_led_sprites, movement_led_sprites, embed<Sprite>[3]);
// The initializer at 0x005495a0 covers all three buttons and the adjacent alpha sprite.
CIV3_GLOBAL(title_sprites, title_button_sprites, embed<Sprite>[4]);
// The initializer at 0x00549730 covers cities followed by their walls.
CIV3_GLOBAL(city_sprites, city_sprites, embed<Sprite>[80]);
CIV3_GLOBAL_ELEMENT(title_alpha_sprite, title_button_sprites, title_sprites, 3);
CIV3_GLOBAL_ELEMENT(embassy_picture, city_icon_sprites, city_icon_sprites, 2);
CIV3_GLOBAL_ELEMENT(city_wall_sprites, city_sprites, city_sprites, 60);
CIV3_GLOBAL(leader_pictures, leader_pictures, embed<Sprite>[384]);

} // namespace civ3::art_assets
