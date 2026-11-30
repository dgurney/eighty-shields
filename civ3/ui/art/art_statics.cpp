// Static constructors and destructors for global interface art (0x0068018c-0x00680288).
#include "civ3/ui/state.h"
#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/art_statics.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/scroll_bar.h"

namespace {

using namespace civ3;

uint32_t surface(Surface* object, uint32_t (*destroy)()) {
	engine::surface_construct(object);
	return platform::lifetime::on_exit(destroy);
}
uint32_t surface_destroy(Surface* object) {
	engine::surface_destruct(object);
	return 0u;
}

template <size_t N>
uint32_t surfaces(Surface (&array)[N], uint32_t (*destroy)()) {
	crt::eh_vector_constructor_iterator(&array, Surface::size, N, code_of<&engine::surface_construct>(), code_of<&engine::surface_destruct>());
	return platform::lifetime::on_exit(destroy);
}
template <size_t N>
uint32_t surfaces_destroy(Surface (&array)[N]) {
	crt::eh_vector_destructor_iterator(&array, Surface::size, N, code_of<&engine::surface_destruct>());
	return 0;
}

uint32_t sprite(Sprite* object, uint32_t (*destroy)()) {
	engine::sprite_construct(object);
	return platform::lifetime::on_exit(destroy);
}
// These initializers' matching destructors inline the sprite destructor.
uint32_t sprite_destroy(Sprite* object) {
	object->vtable = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(object);
	return 0u;
}

template <size_t N>
uint32_t sprites(Sprite (&array)[N], uint32_t (*destroy)()) {
	crt::eh_vector_constructor_iterator(&array, Sprite::size, N, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	return platform::lifetime::on_exit(destroy);
}
template <size_t N>
uint32_t sprites_destroy(Sprite (&array)[N]) {
	crt::eh_vector_destructor_iterator(&array, Sprite::size, N, code_of<&engine::sprite_destruct>());
	return 0;
}

} // namespace

uint32_t civ3::ui::popup_border_centre_surface_initialize() {
	return surface(&civ3::art_assets::popup_border_centre_surface(), &popup_border_centre_surface_destroy);
}
uint32_t civ3::ui::popup_border_centre_surface_destroy() {
	return surface_destroy(&civ3::art_assets::popup_border_centre_surface());
}
uint32_t civ3::ui::progress_frame_background_initialize() {
	return surface(&civ3::art_assets::progress_frame_background(), &progress_frame_background_destroy);
}
uint32_t civ3::ui::progress_frame_background_destroy() {
	return surface_destroy(&civ3::art_assets::progress_frame_background());
}
uint32_t civ3::ui::popup_background_surface_initialize() {
	return surface(&civ3::art_assets::popup_background_surface(), &popup_background_surface_destroy);
}
uint32_t civ3::ui::popup_background_surface_destroy() {
	return surface_destroy(&civ3::art_assets::popup_background_surface());
}
uint32_t civ3::ui::control_style_backgrounds_initialize() {
	return surfaces(civ3::art_assets::control_style_backgrounds(), &control_style_backgrounds_destroy);
}
uint32_t civ3::ui::control_style_backgrounds_destroy() {
	return surfaces_destroy(civ3::art_assets::control_style_backgrounds());
}
uint32_t civ3::ui::foreign_deals_sprite_initialize() {
	return sprite(&civ3::art_assets::foreign_deals_sprite(), &foreign_deals_sprite_destroy);
}
uint32_t civ3::ui::foreign_deals_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::foreign_deals_sprite());
}
uint32_t civ3::ui::exit_box_sprite_initialize() {
	return sprite(&civ3::art_assets::exit_box_sprite(), &exit_box_sprite_destroy);
}
uint32_t civ3::ui::exit_box_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::exit_box_sprite());
}
uint32_t civ3::ui::harbour_icon_initialize() {
	return sprite(&civ3::art_assets::harbour_icon(), &harbour_icon_destroy);
}
uint32_t civ3::ui::harbour_icon_destroy() {
	return sprite_destroy(&civ3::art_assets::harbour_icon());
}
uint32_t civ3::ui::airport_icon_initialize() {
	return sprite(&civ3::art_assets::airport_icon(), &airport_icon_destroy);
}
uint32_t civ3::ui::airport_icon_destroy() {
	return sprite_destroy(&civ3::art_assets::airport_icon());
}
uint32_t civ3::ui::barracks_icon_initialize() {
	return sprite(&civ3::art_assets::barracks_icon(), &barracks_icon_destroy);
}
uint32_t civ3::ui::barracks_icon_destroy() {
	return sprite_destroy(&civ3::art_assets::barracks_icon());
}
uint32_t civ3::ui::unit_oval_sprite_initialize() {
	return sprite(&civ3::art_assets::unit_oval_sprite(), &unit_oval_sprite_destroy);
}
uint32_t civ3::ui::unit_oval_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::unit_oval_sprite());
}
uint32_t civ3::ui::unit_oval_zoomed_out_sprite_initialize() {
	return sprite(&civ3::art_assets::unit_oval_zoomed_out_sprite(), &unit_oval_zoomed_out_sprite_destroy);
}
uint32_t civ3::ui::unit_oval_zoomed_out_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::unit_oval_zoomed_out_sprite());
}
uint32_t civ3::ui::domestic_gold_icon_initialize() {
	return sprite(&civ3::art_assets::domestic_gold_icon(), &domestic_gold_icon_destroy);
}
uint32_t civ3::ui::domestic_gold_icon_destroy() {
	return sprite_destroy(&civ3::art_assets::domestic_gold_icon());
}
uint32_t civ3::ui::popup_border_bottom_initialize() {
	return sprite(&civ3::art_assets::popup_border_bottom(), &popup_border_bottom_destroy);
}
uint32_t civ3::ui::popup_border_bottom_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_bottom());
}
uint32_t civ3::ui::popup_border_bottom_left_initialize() {
	return sprite(&civ3::art_assets::popup_border_bottom_left(), &popup_border_bottom_left_destroy);
}
uint32_t civ3::ui::popup_border_bottom_left_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_bottom_left());
}
uint32_t civ3::ui::popup_border_bottom_right_initialize() {
	return sprite(&civ3::art_assets::popup_border_bottom_right(), &popup_border_bottom_right_destroy);
}
uint32_t civ3::ui::popup_border_bottom_right_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_bottom_right());
}
uint32_t civ3::ui::popup_border_left_initialize() {
	return sprite(&civ3::art_assets::popup_border_left(), &popup_border_left_destroy);
}
uint32_t civ3::ui::popup_border_left_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_left());
}
uint32_t civ3::ui::popup_border_right_initialize() {
	return sprite(&civ3::art_assets::popup_border_right(), &popup_border_right_destroy);
}
uint32_t civ3::ui::popup_border_right_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_right());
}
uint32_t civ3::ui::popup_border_top_initialize() {
	return sprite(&civ3::art_assets::popup_border_top(), &popup_border_top_destroy);
}
uint32_t civ3::ui::popup_border_top_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_top());
}
uint32_t civ3::ui::popup_border_top_left_initialize() {
	return sprite(&civ3::art_assets::popup_border_top_left(), &popup_border_top_left_destroy);
}
uint32_t civ3::ui::popup_border_top_left_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_top_left());
}
uint32_t civ3::ui::popup_border_top_right_initialize() {
	return sprite(&civ3::art_assets::popup_border_top_right(), &popup_border_top_right_destroy);
}
uint32_t civ3::ui::popup_border_top_right_destroy() {
	return sprite_destroy(&civ3::art_assets::popup_border_top_right());
}
uint32_t civ3::ui::progress_border_bottom_initialize() {
	return sprite(&civ3::art_assets::progress_border_bottom(), &progress_border_bottom_destroy);
}
uint32_t civ3::ui::progress_border_bottom_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_bottom());
}
uint32_t civ3::ui::progress_border_bottom_left_initialize() {
	return sprite(&civ3::art_assets::progress_border_bottom_left(), &progress_border_bottom_left_destroy);
}
uint32_t civ3::ui::progress_border_bottom_left_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_bottom_left());
}
uint32_t civ3::ui::progress_border_bottom_right_initialize() {
	return sprite(&civ3::art_assets::progress_border_bottom_right(), &progress_border_bottom_right_destroy);
}
uint32_t civ3::ui::progress_border_bottom_right_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_bottom_right());
}
uint32_t civ3::ui::progress_border_top_initialize() {
	return sprite(&civ3::art_assets::progress_border_top(), &progress_border_top_destroy);
}
uint32_t civ3::ui::progress_border_top_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_top());
}
uint32_t civ3::ui::progress_border_left_initialize() {
	return sprite(&civ3::art_assets::progress_border_left(), &progress_border_left_destroy);
}
uint32_t civ3::ui::progress_border_left_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_left());
}
uint32_t civ3::ui::progress_border_right_initialize() {
	return sprite(&civ3::art_assets::progress_border_right(), &progress_border_right_destroy);
}
uint32_t civ3::ui::progress_border_right_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_right());
}
uint32_t civ3::ui::progress_border_top_left_initialize() {
	return sprite(&civ3::art_assets::progress_border_top_left(), &progress_border_top_left_destroy);
}
uint32_t civ3::ui::progress_border_top_left_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_top_left());
}
uint32_t civ3::ui::progress_border_top_right_initialize() {
	return sprite(&civ3::art_assets::progress_border_top_right(), &progress_border_top_right_destroy);
}
uint32_t civ3::ui::progress_border_top_right_destroy() {
	return sprite_destroy(&civ3::art_assets::progress_border_top_right());
}
uint32_t civ3::ui::scroll_track_sprite_initialize() {
	return sprite(&scroll_track_sprite(), &scroll_track_sprite_destroy);
}
uint32_t civ3::ui::scroll_track_sprite_destroy() {
	return sprite_destroy(&scroll_track_sprite());
}
uint32_t civ3::ui::slider_track_sprite_initialize() {
	return sprite(&civ3::art_assets::slider_track_sprite(), &slider_track_sprite_destroy);
}
uint32_t civ3::ui::slider_track_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::slider_track_sprite());
}
uint32_t civ3::ui::small_scroll_track_sprite_initialize() {
	return sprite(&small_scroll_track_sprite(), &small_scroll_track_sprite_destroy);
}
uint32_t civ3::ui::small_scroll_track_sprite_destroy() {
	return sprite_destroy(&small_scroll_track_sprite());
}
uint32_t civ3::ui::list_bar_sprite_initialize() {
	return sprite(&civ3::art_assets::list_bar_sprite(), &list_bar_sprite_destroy);
}
uint32_t civ3::ui::list_bar_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::list_bar_sprite());
}
uint32_t civ3::ui::scroll_thumb_sprite_initialize() {
	return sprite(&scroll_thumb_sprite(), &scroll_thumb_sprite_destroy);
}
uint32_t civ3::ui::scroll_thumb_sprite_destroy() {
	return sprite_destroy(&scroll_thumb_sprite());
}
uint32_t civ3::ui::small_scroll_thumb_sprite_initialize() {
	return sprite(&small_scroll_thumb_sprite(), &small_scroll_thumb_sprite_destroy);
}
uint32_t civ3::ui::small_scroll_thumb_sprite_destroy() {
	return sprite_destroy(&small_scroll_thumb_sprite());
}
uint32_t civ3::ui::worked_elsewhere_sprite_initialize() {
	return sprite(&civ3::art_assets::worked_elsewhere_sprite(), &worked_elsewhere_sprite_destroy);
}
uint32_t civ3::ui::worked_elsewhere_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::worked_elsewhere_sprite());
}
uint32_t civ3::ui::title_background_sprite_initialize() {
	return sprite(&title_background_sprite(), &title_background_sprite_destroy);
}
uint32_t civ3::ui::title_background_sprite_destroy() {
	return sprite_destroy(&title_background_sprite());
}
uint32_t civ3::ui::foreign_trade_tab_sprite_initialize() {
	return sprite(&civ3::art_assets::foreign_trade_tab_sprite(), &foreign_trade_tab_sprite_destroy);
}
uint32_t civ3::ui::foreign_trade_tab_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::foreign_trade_tab_sprite());
}
uint32_t civ3::ui::foreign_tab_sprite_initialize() {
	return sprite(&civ3::art_assets::foreign_tab_sprite(), &foreign_tab_sprite_destroy);
}
uint32_t civ3::ui::foreign_tab_sprite_destroy() {
	return sprite_destroy(&civ3::art_assets::foreign_tab_sprite());
}
uint32_t civ3::ui::advisor_button_sprites_initialize() {
	return sprites(civ3::art_assets::advisor_button_sprites(), &advisor_button_sprites_destroy);
}
uint32_t civ3::ui::advisor_button_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::advisor_button_sprites());
}
uint32_t civ3::ui::control_border_bottoms_initialize() {
	return sprites(civ3::art_assets::control_border_bottoms(), &control_border_bottoms_destroy);
}
uint32_t civ3::ui::control_border_bottoms_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_bottoms());
}
uint32_t civ3::ui::control_border_bottom_lefts_initialize() {
	return sprites(civ3::art_assets::control_border_bottom_lefts(), &control_border_bottom_lefts_destroy);
}
uint32_t civ3::ui::control_border_bottom_lefts_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_bottom_lefts());
}
uint32_t civ3::ui::control_border_bottom_rights_initialize() {
	return sprites(civ3::art_assets::control_border_bottom_rights(), &control_border_bottom_rights_destroy);
}
uint32_t civ3::ui::control_border_bottom_rights_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_bottom_rights());
}
uint32_t civ3::ui::control_border_lefts_initialize() {
	return sprites(civ3::art_assets::control_border_lefts(), &control_border_lefts_destroy);
}
uint32_t civ3::ui::control_border_lefts_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_lefts());
}
uint32_t civ3::ui::control_border_rights_initialize() {
	return sprites(civ3::art_assets::control_border_rights(), &control_border_rights_destroy);
}
uint32_t civ3::ui::control_border_rights_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_rights());
}
uint32_t civ3::ui::control_border_tops_initialize() {
	return sprites(civ3::art_assets::control_border_tops(), &control_border_tops_destroy);
}
uint32_t civ3::ui::control_border_tops_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_tops());
}
uint32_t civ3::ui::control_border_top_lefts_initialize() {
	return sprites(civ3::art_assets::control_border_top_lefts(), &control_border_top_lefts_destroy);
}
uint32_t civ3::ui::control_border_top_lefts_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_top_lefts());
}
uint32_t civ3::ui::control_border_top_rights_initialize() {
	return sprites(civ3::art_assets::control_border_top_rights(), &control_border_top_rights_destroy);
}
uint32_t civ3::ui::control_border_top_rights_destroy() {
	return sprites_destroy(civ3::art_assets::control_border_top_rights());
}
uint32_t civ3::ui::close_button_sprites_initialize() {
	return sprites(civ3::close_button_sprites(), &close_button_sprites_destroy);
}
uint32_t civ3::ui::close_button_sprites_destroy() {
	return sprites_destroy(civ3::close_button_sprites());
}
uint32_t civ3::ui::check_box_sprites_initialize() {
	return sprites(civ3::check_box_sprites(), &check_box_sprites_destroy);
}
uint32_t civ3::ui::check_box_sprites_destroy() {
	return sprites_destroy(civ3::check_box_sprites());
}
uint32_t civ3::ui::destroyed_city_sprites_initialize() {
	return sprites(civ3::art_assets::destroyed_city_sprites(), &destroyed_city_sprites_destroy);
}
uint32_t civ3::ui::destroyed_city_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::destroyed_city_sprites());
}
uint32_t civ3::ui::exit_x_sprites_initialize() {
	return sprites(civ3::art_assets::exit_x_sprites(), &exit_x_sprites_destroy);
}
uint32_t civ3::ui::exit_x_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::exit_x_sprites());
}
uint32_t civ3::ui::city_icon_sprites_initialize() {
	return sprites(civ3::art_assets::city_icon_sprites(), &city_icon_sprites_destroy);
}
uint32_t civ3::ui::city_icon_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::city_icon_sprites());
}
uint32_t civ3::ui::advisor_close_sprites_initialize() {
	return sprites(advisor_close_sprites(), &advisor_close_sprites_destroy);
}
uint32_t civ3::ui::advisor_close_sprites_destroy() {
	return sprites_destroy(advisor_close_sprites());
}
uint32_t civ3::ui::plane_sprites_initialize() {
	return sprites(civ3::art_assets::plane_sprites(), &plane_sprites_destroy);
}
uint32_t civ3::ui::plane_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::plane_sprites());
}
uint32_t civ3::ui::small_plane_sprites_initialize() {
	return sprites(civ3::art_assets::small_plane_sprites(), &small_plane_sprites_destroy);
}
uint32_t civ3::ui::small_plane_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::small_plane_sprites());
}
uint32_t civ3::ui::movement_led_sprites_initialize() {
	return sprites(civ3::art_assets::movement_led_sprites(), &movement_led_sprites_destroy);
}
uint32_t civ3::ui::movement_led_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::movement_led_sprites());
}
uint32_t civ3::ui::menu_scroll_arrows_initialize() {
	return sprites(menu_scroll_arrows(), &menu_scroll_arrows_destroy);
}
uint32_t civ3::ui::menu_scroll_arrows_destroy() {
	return sprites_destroy(menu_scroll_arrows());
}
uint32_t civ3::ui::title_button_sprites_initialize() {
	return sprites(civ3::art_assets::title_button_sprites(), &title_button_sprites_destroy);
}
uint32_t civ3::ui::title_button_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::title_button_sprites());
}
uint32_t civ3::ui::ok_button_sprites_initialize() {
	return sprites(civ3::ok_button_sprites(), &ok_button_sprites_destroy);
}
uint32_t civ3::ui::ok_button_sprites_destroy() {
	return sprites_destroy(civ3::ok_button_sprites());
}
uint32_t civ3::ui::scroll_arrow_sprites_initialize() {
	return sprites(scroll_arrow_sprites(), &scroll_arrow_sprites_destroy);
}
uint32_t civ3::ui::scroll_arrow_sprites_destroy() {
	return sprites_destroy(scroll_arrow_sprites());
}
uint32_t civ3::ui::small_scroll_arrow_sprites_initialize() {
	return sprites(small_scroll_arrow_sprites(), &small_scroll_arrow_sprites_destroy);
}
uint32_t civ3::ui::small_scroll_arrow_sprites_destroy() {
	return sprites_destroy(small_scroll_arrow_sprites());
}
uint32_t civ3::ui::round_button_sprites_initialize() {
	return sprites(round_button_sprites(), &round_button_sprites_destroy);
}
uint32_t civ3::ui::round_button_sprites_destroy() {
	return sprites_destroy(round_button_sprites());
}
uint32_t civ3::ui::city_sprites_initialize() {
	return sprites(civ3::art_assets::city_sprites(), &city_sprites_destroy);
}
uint32_t civ3::ui::city_sprites_destroy() {
	return sprites_destroy(civ3::art_assets::city_sprites());
}
uint32_t civ3::ui::leader_pictures_initialize() {
	return sprites(civ3::art_assets::leader_pictures(), &leader_pictures_destroy);
}
uint32_t civ3::ui::leader_pictures_destroy() {
	return sprites_destroy(civ3::art_assets::leader_pictures());
}
