// The static constructors of the interface's global art: entries 0x0068018c
// to 0x00680288 of the C runtime's table of initialisers. Each constructs one
// global surface or sprite, or an array of them through the C runtime's
// array iterator, and gives atexit its destructor, which the C runtime's exit
// calls once, last constructed first. Nothing guards them: the table and
// atexit run each once. The art loaders fill them (popup_load_art,
// title_load_art and the start-up's others); `[globals]` in overrides.toml
// says which file each holds.
#include "civ3/crt/host.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/native/art_statics.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/scroll_bar.h"

namespace {

using namespace civ3;

uint32_t at_exit(rc::Cpu& c, Code<uint32_t()> destroy) {
	return direct<crt::atexit>(c, Code<void()>(destroy.addr));
}

uint32_t surface(rc::Cpu& c, Surface object, Code<uint32_t()> destroy) {
	direct<engine::surface_construct>(c, object);
	return at_exit(c, destroy);
}
uint32_t surface_destroy(rc::Cpu& c, Surface object) {
	direct<engine::surface_destruct>(c, object);
	return previous_result(c);
}

template <size_t N>
uint32_t surfaces(rc::Cpu& c, Array<Surface, N> array, Code<uint32_t()> destroy) {
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(array.addr), Surface::size, N,
		code_of<&engine::surface_construct>().addr, code_of<&engine::surface_destruct>().addr);
	return at_exit(c, destroy);
}
template <size_t N>
uint32_t surfaces_destroy(rc::Cpu& c, Array<Surface, N> array) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(array.addr), Surface::size, N,
		code_of<&engine::surface_destruct>().addr);
	return 0;
}

uint32_t sprite(rc::Cpu& c, Sprite object, Code<uint32_t()> destroy) {
	direct<engine::sprite_construct>(c, object);
	return at_exit(c, destroy);
}
// These initializers' matching destructors inline the sprite destructor.
uint32_t sprite_destroy(rc::Cpu& c, Sprite object) {
	object.vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, object);
	return previous_result(c);
}

template <size_t N>
uint32_t sprites(rc::Cpu& c, Array<Sprite, N> array, Code<uint32_t()> destroy) {
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(array.addr), Sprite::size, N,
		code_of<&engine::sprite_construct>().addr, code_of<&engine::sprite_destruct>().addr);
	return at_exit(c, destroy);
}
template <size_t N>
uint32_t sprites_destroy(rc::Cpu& c, Array<Sprite, N> array) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(array.addr), Sprite::size, N,
		code_of<&engine::sprite_destruct>().addr);
	return 0;
}

} // namespace

// In the table's order, which is the order they are constructed in:
// `<name>_initialize` constructs the global and registers `<name>_destroy`.
uint32_t civ3::ui::popup_border_centre_surface_initialize(rc::Cpu& c) {
	return surface(c, art_assets::popup_border_centre_surface(c), code_of<&popup_border_centre_surface_destroy>());
}
CIV3_ADAPTER(popup_border_centre_surface_initialize, civ3::ui::popup_border_centre_surface_initialize);
uint32_t civ3::ui::popup_border_centre_surface_destroy(rc::Cpu& c) {
	return surface_destroy(c, art_assets::popup_border_centre_surface(c));
}
CIV3_ADAPTER(popup_border_centre_surface_destroy, civ3::ui::popup_border_centre_surface_destroy);
uint32_t civ3::ui::progress_frame_background_initialize(rc::Cpu& c) {
	return surface(c, art_assets::progress_frame_background(c), code_of<&progress_frame_background_destroy>());
}
CIV3_ADAPTER(progress_frame_background_initialize, civ3::ui::progress_frame_background_initialize);
uint32_t civ3::ui::progress_frame_background_destroy(rc::Cpu& c) {
	return surface_destroy(c, art_assets::progress_frame_background(c));
}
CIV3_ADAPTER(progress_frame_background_destroy, civ3::ui::progress_frame_background_destroy);
uint32_t civ3::ui::popup_background_surface_initialize(rc::Cpu& c) {
	return surface(c, art_assets::popup_background_surface(c), code_of<&popup_background_surface_destroy>());
}
CIV3_ADAPTER(popup_background_surface_initialize, civ3::ui::popup_background_surface_initialize);
uint32_t civ3::ui::popup_background_surface_destroy(rc::Cpu& c) {
	return surface_destroy(c, art_assets::popup_background_surface(c));
}
CIV3_ADAPTER(popup_background_surface_destroy, civ3::ui::popup_background_surface_destroy);
uint32_t civ3::ui::control_style_backgrounds_initialize(rc::Cpu& c) {
	return surfaces(c, art_assets::control_style_backgrounds(c), code_of<&control_style_backgrounds_destroy>());
}
CIV3_ADAPTER(control_style_backgrounds_initialize, civ3::ui::control_style_backgrounds_initialize);
uint32_t civ3::ui::control_style_backgrounds_destroy(rc::Cpu& c) {
	return surfaces_destroy(c, art_assets::control_style_backgrounds(c));
}
CIV3_ADAPTER(control_style_backgrounds_destroy, civ3::ui::control_style_backgrounds_destroy);
uint32_t civ3::ui::foreign_deals_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::foreign_deals_sprite(c), code_of<&foreign_deals_sprite_destroy>());
}
CIV3_ADAPTER(foreign_deals_sprite_initialize, civ3::ui::foreign_deals_sprite_initialize);
uint32_t civ3::ui::foreign_deals_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::foreign_deals_sprite(c));
}
CIV3_ADAPTER(foreign_deals_sprite_destroy, civ3::ui::foreign_deals_sprite_destroy);
uint32_t civ3::ui::exit_box_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::exit_box_sprite(c), code_of<&exit_box_sprite_destroy>());
}
CIV3_ADAPTER(exit_box_sprite_initialize, civ3::ui::exit_box_sprite_initialize);
uint32_t civ3::ui::exit_box_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::exit_box_sprite(c));
}
CIV3_ADAPTER(exit_box_sprite_destroy, civ3::ui::exit_box_sprite_destroy);
uint32_t civ3::ui::harbour_icon_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::harbour_icon(c), code_of<&harbour_icon_destroy>());
}
CIV3_ADAPTER(harbour_icon_initialize, civ3::ui::harbour_icon_initialize);
uint32_t civ3::ui::harbour_icon_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::harbour_icon(c));
}
CIV3_ADAPTER(harbour_icon_destroy, civ3::ui::harbour_icon_destroy);
uint32_t civ3::ui::airport_icon_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::airport_icon(c), code_of<&airport_icon_destroy>());
}
CIV3_ADAPTER(airport_icon_initialize, civ3::ui::airport_icon_initialize);
uint32_t civ3::ui::airport_icon_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::airport_icon(c));
}
CIV3_ADAPTER(airport_icon_destroy, civ3::ui::airport_icon_destroy);
uint32_t civ3::ui::barracks_icon_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::barracks_icon(c), code_of<&barracks_icon_destroy>());
}
CIV3_ADAPTER(barracks_icon_initialize, civ3::ui::barracks_icon_initialize);
uint32_t civ3::ui::barracks_icon_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::barracks_icon(c));
}
CIV3_ADAPTER(barracks_icon_destroy, civ3::ui::barracks_icon_destroy);
uint32_t civ3::ui::unit_oval_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::unit_oval_sprite(c), code_of<&unit_oval_sprite_destroy>());
}
CIV3_ADAPTER(unit_oval_sprite_initialize, civ3::ui::unit_oval_sprite_initialize);
uint32_t civ3::ui::unit_oval_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::unit_oval_sprite(c));
}
CIV3_ADAPTER(unit_oval_sprite_destroy, civ3::ui::unit_oval_sprite_destroy);
uint32_t civ3::ui::unit_oval_zoomed_out_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::unit_oval_zoomed_out_sprite(c), code_of<&unit_oval_zoomed_out_sprite_destroy>());
}
CIV3_ADAPTER(unit_oval_zoomed_out_sprite_initialize, civ3::ui::unit_oval_zoomed_out_sprite_initialize);
uint32_t civ3::ui::unit_oval_zoomed_out_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::unit_oval_zoomed_out_sprite(c));
}
CIV3_ADAPTER(unit_oval_zoomed_out_sprite_destroy, civ3::ui::unit_oval_zoomed_out_sprite_destroy);
uint32_t civ3::ui::domestic_gold_icon_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::domestic_gold_icon(c), code_of<&domestic_gold_icon_destroy>());
}
CIV3_ADAPTER(domestic_gold_icon_initialize, civ3::ui::domestic_gold_icon_initialize);
uint32_t civ3::ui::domestic_gold_icon_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::domestic_gold_icon(c));
}
CIV3_ADAPTER(domestic_gold_icon_destroy, civ3::ui::domestic_gold_icon_destroy);
uint32_t civ3::ui::popup_border_bottom_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_bottom(c), code_of<&popup_border_bottom_destroy>());
}
CIV3_ADAPTER(popup_border_bottom_initialize, civ3::ui::popup_border_bottom_initialize);
uint32_t civ3::ui::popup_border_bottom_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_bottom(c));
}
CIV3_ADAPTER(popup_border_bottom_destroy, civ3::ui::popup_border_bottom_destroy);
uint32_t civ3::ui::popup_border_bottom_left_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_bottom_left(c), code_of<&popup_border_bottom_left_destroy>());
}
CIV3_ADAPTER(popup_border_bottom_left_initialize, civ3::ui::popup_border_bottom_left_initialize);
uint32_t civ3::ui::popup_border_bottom_left_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_bottom_left(c));
}
CIV3_ADAPTER(popup_border_bottom_left_destroy, civ3::ui::popup_border_bottom_left_destroy);
uint32_t civ3::ui::popup_border_bottom_right_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_bottom_right(c), code_of<&popup_border_bottom_right_destroy>());
}
CIV3_ADAPTER(popup_border_bottom_right_initialize, civ3::ui::popup_border_bottom_right_initialize);
uint32_t civ3::ui::popup_border_bottom_right_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_bottom_right(c));
}
CIV3_ADAPTER(popup_border_bottom_right_destroy, civ3::ui::popup_border_bottom_right_destroy);
uint32_t civ3::ui::popup_border_left_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_left(c), code_of<&popup_border_left_destroy>());
}
CIV3_ADAPTER(popup_border_left_initialize, civ3::ui::popup_border_left_initialize);
uint32_t civ3::ui::popup_border_left_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_left(c));
}
CIV3_ADAPTER(popup_border_left_destroy, civ3::ui::popup_border_left_destroy);
uint32_t civ3::ui::popup_border_right_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_right(c), code_of<&popup_border_right_destroy>());
}
CIV3_ADAPTER(popup_border_right_initialize, civ3::ui::popup_border_right_initialize);
uint32_t civ3::ui::popup_border_right_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_right(c));
}
CIV3_ADAPTER(popup_border_right_destroy, civ3::ui::popup_border_right_destroy);
uint32_t civ3::ui::popup_border_top_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_top(c), code_of<&popup_border_top_destroy>());
}
CIV3_ADAPTER(popup_border_top_initialize, civ3::ui::popup_border_top_initialize);
uint32_t civ3::ui::popup_border_top_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_top(c));
}
CIV3_ADAPTER(popup_border_top_destroy, civ3::ui::popup_border_top_destroy);
uint32_t civ3::ui::popup_border_top_left_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_top_left(c), code_of<&popup_border_top_left_destroy>());
}
CIV3_ADAPTER(popup_border_top_left_initialize, civ3::ui::popup_border_top_left_initialize);
uint32_t civ3::ui::popup_border_top_left_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_top_left(c));
}
CIV3_ADAPTER(popup_border_top_left_destroy, civ3::ui::popup_border_top_left_destroy);
uint32_t civ3::ui::popup_border_top_right_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::popup_border_top_right(c), code_of<&popup_border_top_right_destroy>());
}
CIV3_ADAPTER(popup_border_top_right_initialize, civ3::ui::popup_border_top_right_initialize);
uint32_t civ3::ui::popup_border_top_right_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::popup_border_top_right(c));
}
CIV3_ADAPTER(popup_border_top_right_destroy, civ3::ui::popup_border_top_right_destroy);
uint32_t civ3::ui::progress_border_bottom_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_bottom(c), code_of<&progress_border_bottom_destroy>());
}
CIV3_ADAPTER(progress_border_bottom_initialize, civ3::ui::progress_border_bottom_initialize);
uint32_t civ3::ui::progress_border_bottom_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_bottom(c));
}
CIV3_ADAPTER(progress_border_bottom_destroy, civ3::ui::progress_border_bottom_destroy);
uint32_t civ3::ui::progress_border_bottom_left_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_bottom_left(c), code_of<&progress_border_bottom_left_destroy>());
}
CIV3_ADAPTER(progress_border_bottom_left_initialize, civ3::ui::progress_border_bottom_left_initialize);
uint32_t civ3::ui::progress_border_bottom_left_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_bottom_left(c));
}
CIV3_ADAPTER(progress_border_bottom_left_destroy, civ3::ui::progress_border_bottom_left_destroy);
uint32_t civ3::ui::progress_border_bottom_right_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_bottom_right(c), code_of<&progress_border_bottom_right_destroy>());
}
CIV3_ADAPTER(progress_border_bottom_right_initialize, civ3::ui::progress_border_bottom_right_initialize);
uint32_t civ3::ui::progress_border_bottom_right_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_bottom_right(c));
}
CIV3_ADAPTER(progress_border_bottom_right_destroy, civ3::ui::progress_border_bottom_right_destroy);
uint32_t civ3::ui::progress_border_top_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_top(c), code_of<&progress_border_top_destroy>());
}
CIV3_ADAPTER(progress_border_top_initialize, civ3::ui::progress_border_top_initialize);
uint32_t civ3::ui::progress_border_top_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_top(c));
}
CIV3_ADAPTER(progress_border_top_destroy, civ3::ui::progress_border_top_destroy);
uint32_t civ3::ui::progress_border_left_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_left(c), code_of<&progress_border_left_destroy>());
}
CIV3_ADAPTER(progress_border_left_initialize, civ3::ui::progress_border_left_initialize);
uint32_t civ3::ui::progress_border_left_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_left(c));
}
CIV3_ADAPTER(progress_border_left_destroy, civ3::ui::progress_border_left_destroy);
uint32_t civ3::ui::progress_border_right_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_right(c), code_of<&progress_border_right_destroy>());
}
CIV3_ADAPTER(progress_border_right_initialize, civ3::ui::progress_border_right_initialize);
uint32_t civ3::ui::progress_border_right_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_right(c));
}
CIV3_ADAPTER(progress_border_right_destroy, civ3::ui::progress_border_right_destroy);
uint32_t civ3::ui::progress_border_top_left_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_top_left(c), code_of<&progress_border_top_left_destroy>());
}
CIV3_ADAPTER(progress_border_top_left_initialize, civ3::ui::progress_border_top_left_initialize);
uint32_t civ3::ui::progress_border_top_left_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_top_left(c));
}
CIV3_ADAPTER(progress_border_top_left_destroy, civ3::ui::progress_border_top_left_destroy);
uint32_t civ3::ui::progress_border_top_right_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::progress_border_top_right(c), code_of<&progress_border_top_right_destroy>());
}
CIV3_ADAPTER(progress_border_top_right_initialize, civ3::ui::progress_border_top_right_initialize);
uint32_t civ3::ui::progress_border_top_right_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::progress_border_top_right(c));
}
CIV3_ADAPTER(progress_border_top_right_destroy, civ3::ui::progress_border_top_right_destroy);
uint32_t civ3::ui::scroll_track_sprite_initialize(rc::Cpu& c) {
	return sprite(c, scroll_track_sprite(c), code_of<&scroll_track_sprite_destroy>());
}
CIV3_ADAPTER(scroll_track_sprite_initialize, civ3::ui::scroll_track_sprite_initialize);
uint32_t civ3::ui::scroll_track_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, scroll_track_sprite(c));
}
CIV3_ADAPTER(scroll_track_sprite_destroy, civ3::ui::scroll_track_sprite_destroy);
uint32_t civ3::ui::slider_track_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::slider_track_sprite(c), code_of<&slider_track_sprite_destroy>());
}
CIV3_ADAPTER(slider_track_sprite_initialize, civ3::ui::slider_track_sprite_initialize);
uint32_t civ3::ui::slider_track_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::slider_track_sprite(c));
}
CIV3_ADAPTER(slider_track_sprite_destroy, civ3::ui::slider_track_sprite_destroy);
uint32_t civ3::ui::small_scroll_track_sprite_initialize(rc::Cpu& c) {
	return sprite(c, small_scroll_track_sprite(c), code_of<&small_scroll_track_sprite_destroy>());
}
CIV3_ADAPTER(small_scroll_track_sprite_initialize, civ3::ui::small_scroll_track_sprite_initialize);
uint32_t civ3::ui::small_scroll_track_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, small_scroll_track_sprite(c));
}
CIV3_ADAPTER(small_scroll_track_sprite_destroy, civ3::ui::small_scroll_track_sprite_destroy);
uint32_t civ3::ui::list_bar_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::list_bar_sprite(c), code_of<&list_bar_sprite_destroy>());
}
CIV3_ADAPTER(list_bar_sprite_initialize, civ3::ui::list_bar_sprite_initialize);
uint32_t civ3::ui::list_bar_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::list_bar_sprite(c));
}
CIV3_ADAPTER(list_bar_sprite_destroy, civ3::ui::list_bar_sprite_destroy);
uint32_t civ3::ui::scroll_thumb_sprite_initialize(rc::Cpu& c) {
	return sprite(c, scroll_thumb_sprite(c), code_of<&scroll_thumb_sprite_destroy>());
}
CIV3_ADAPTER(scroll_thumb_sprite_initialize, civ3::ui::scroll_thumb_sprite_initialize);
uint32_t civ3::ui::scroll_thumb_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, scroll_thumb_sprite(c));
}
CIV3_ADAPTER(scroll_thumb_sprite_destroy, civ3::ui::scroll_thumb_sprite_destroy);
uint32_t civ3::ui::small_scroll_thumb_sprite_initialize(rc::Cpu& c) {
	return sprite(c, small_scroll_thumb_sprite(c), code_of<&small_scroll_thumb_sprite_destroy>());
}
CIV3_ADAPTER(small_scroll_thumb_sprite_initialize, civ3::ui::small_scroll_thumb_sprite_initialize);
uint32_t civ3::ui::small_scroll_thumb_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, small_scroll_thumb_sprite(c));
}
CIV3_ADAPTER(small_scroll_thumb_sprite_destroy, civ3::ui::small_scroll_thumb_sprite_destroy);
uint32_t civ3::ui::worked_elsewhere_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::worked_elsewhere_sprite(c), code_of<&worked_elsewhere_sprite_destroy>());
}
CIV3_ADAPTER(worked_elsewhere_sprite_initialize, civ3::ui::worked_elsewhere_sprite_initialize);
uint32_t civ3::ui::worked_elsewhere_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::worked_elsewhere_sprite(c));
}
CIV3_ADAPTER(worked_elsewhere_sprite_destroy, civ3::ui::worked_elsewhere_sprite_destroy);
uint32_t civ3::ui::title_background_sprite_initialize(rc::Cpu& c) {
	return sprite(c, title_background_sprite(c), code_of<&title_background_sprite_destroy>());
}
CIV3_ADAPTER(title_background_sprite_initialize, civ3::ui::title_background_sprite_initialize);
uint32_t civ3::ui::title_background_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, title_background_sprite(c));
}
CIV3_ADAPTER(title_background_sprite_destroy, civ3::ui::title_background_sprite_destroy);
uint32_t civ3::ui::foreign_trade_tab_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::foreign_trade_tab_sprite(c), code_of<&foreign_trade_tab_sprite_destroy>());
}
CIV3_ADAPTER(foreign_trade_tab_sprite_initialize, civ3::ui::foreign_trade_tab_sprite_initialize);
uint32_t civ3::ui::foreign_trade_tab_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::foreign_trade_tab_sprite(c));
}
CIV3_ADAPTER(foreign_trade_tab_sprite_destroy, civ3::ui::foreign_trade_tab_sprite_destroy);
uint32_t civ3::ui::foreign_tab_sprite_initialize(rc::Cpu& c) {
	return sprite(c, art_assets::foreign_tab_sprite(c), code_of<&foreign_tab_sprite_destroy>());
}
CIV3_ADAPTER(foreign_tab_sprite_initialize, civ3::ui::foreign_tab_sprite_initialize);
uint32_t civ3::ui::foreign_tab_sprite_destroy(rc::Cpu& c) {
	return sprite_destroy(c, art_assets::foreign_tab_sprite(c));
}
CIV3_ADAPTER(foreign_tab_sprite_destroy, civ3::ui::foreign_tab_sprite_destroy);
uint32_t civ3::ui::advisor_button_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::advisor_button_sprites(c), code_of<&advisor_button_sprites_destroy>());
}
CIV3_ADAPTER(advisor_button_sprites_initialize, civ3::ui::advisor_button_sprites_initialize);
uint32_t civ3::ui::advisor_button_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::advisor_button_sprites(c));
}
CIV3_ADAPTER(advisor_button_sprites_destroy, civ3::ui::advisor_button_sprites_destroy);
uint32_t civ3::ui::control_border_bottoms_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_bottoms(c), code_of<&control_border_bottoms_destroy>());
}
CIV3_ADAPTER(control_border_bottoms_initialize, civ3::ui::control_border_bottoms_initialize);
uint32_t civ3::ui::control_border_bottoms_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_bottoms(c));
}
CIV3_ADAPTER(control_border_bottoms_destroy, civ3::ui::control_border_bottoms_destroy);
uint32_t civ3::ui::control_border_bottom_lefts_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_bottom_lefts(c), code_of<&control_border_bottom_lefts_destroy>());
}
CIV3_ADAPTER(control_border_bottom_lefts_initialize, civ3::ui::control_border_bottom_lefts_initialize);
uint32_t civ3::ui::control_border_bottom_lefts_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_bottom_lefts(c));
}
CIV3_ADAPTER(control_border_bottom_lefts_destroy, civ3::ui::control_border_bottom_lefts_destroy);
uint32_t civ3::ui::control_border_bottom_rights_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_bottom_rights(c), code_of<&control_border_bottom_rights_destroy>());
}
CIV3_ADAPTER(control_border_bottom_rights_initialize, civ3::ui::control_border_bottom_rights_initialize);
uint32_t civ3::ui::control_border_bottom_rights_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_bottom_rights(c));
}
CIV3_ADAPTER(control_border_bottom_rights_destroy, civ3::ui::control_border_bottom_rights_destroy);
uint32_t civ3::ui::control_border_lefts_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_lefts(c), code_of<&control_border_lefts_destroy>());
}
CIV3_ADAPTER(control_border_lefts_initialize, civ3::ui::control_border_lefts_initialize);
uint32_t civ3::ui::control_border_lefts_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_lefts(c));
}
CIV3_ADAPTER(control_border_lefts_destroy, civ3::ui::control_border_lefts_destroy);
uint32_t civ3::ui::control_border_rights_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_rights(c), code_of<&control_border_rights_destroy>());
}
CIV3_ADAPTER(control_border_rights_initialize, civ3::ui::control_border_rights_initialize);
uint32_t civ3::ui::control_border_rights_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_rights(c));
}
CIV3_ADAPTER(control_border_rights_destroy, civ3::ui::control_border_rights_destroy);
uint32_t civ3::ui::control_border_tops_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_tops(c), code_of<&control_border_tops_destroy>());
}
CIV3_ADAPTER(control_border_tops_initialize, civ3::ui::control_border_tops_initialize);
uint32_t civ3::ui::control_border_tops_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_tops(c));
}
CIV3_ADAPTER(control_border_tops_destroy, civ3::ui::control_border_tops_destroy);
uint32_t civ3::ui::control_border_top_lefts_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_top_lefts(c), code_of<&control_border_top_lefts_destroy>());
}
CIV3_ADAPTER(control_border_top_lefts_initialize, civ3::ui::control_border_top_lefts_initialize);
uint32_t civ3::ui::control_border_top_lefts_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_top_lefts(c));
}
CIV3_ADAPTER(control_border_top_lefts_destroy, civ3::ui::control_border_top_lefts_destroy);
uint32_t civ3::ui::control_border_top_rights_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::control_border_top_rights(c), code_of<&control_border_top_rights_destroy>());
}
CIV3_ADAPTER(control_border_top_rights_initialize, civ3::ui::control_border_top_rights_initialize);
uint32_t civ3::ui::control_border_top_rights_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::control_border_top_rights(c));
}
CIV3_ADAPTER(control_border_top_rights_destroy, civ3::ui::control_border_top_rights_destroy);
uint32_t civ3::ui::close_button_sprites_initialize(rc::Cpu& c) {
	return sprites(c, close_button_sprites(c), code_of<&close_button_sprites_destroy>());
}
CIV3_ADAPTER(close_button_sprites_initialize, civ3::ui::close_button_sprites_initialize);
uint32_t civ3::ui::close_button_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, close_button_sprites(c));
}
CIV3_ADAPTER(close_button_sprites_destroy, civ3::ui::close_button_sprites_destroy);
uint32_t civ3::ui::check_box_sprites_initialize(rc::Cpu& c) {
	return sprites(c, check_box_sprites(c), code_of<&check_box_sprites_destroy>());
}
CIV3_ADAPTER(check_box_sprites_initialize, civ3::ui::check_box_sprites_initialize);
uint32_t civ3::ui::check_box_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, check_box_sprites(c));
}
CIV3_ADAPTER(check_box_sprites_destroy, civ3::ui::check_box_sprites_destroy);
uint32_t civ3::ui::destroyed_city_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::destroyed_city_sprites(c), code_of<&destroyed_city_sprites_destroy>());
}
CIV3_ADAPTER(destroyed_city_sprites_initialize, civ3::ui::destroyed_city_sprites_initialize);
uint32_t civ3::ui::destroyed_city_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::destroyed_city_sprites(c));
}
CIV3_ADAPTER(destroyed_city_sprites_destroy, civ3::ui::destroyed_city_sprites_destroy);
uint32_t civ3::ui::exit_x_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::exit_x_sprites(c), code_of<&exit_x_sprites_destroy>());
}
CIV3_ADAPTER(exit_x_sprites_initialize, civ3::ui::exit_x_sprites_initialize);
uint32_t civ3::ui::exit_x_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::exit_x_sprites(c));
}
CIV3_ADAPTER(exit_x_sprites_destroy, civ3::ui::exit_x_sprites_destroy);
uint32_t civ3::ui::city_icon_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::city_icon_sprites(c), code_of<&city_icon_sprites_destroy>());
}
CIV3_ADAPTER(city_icon_sprites_initialize, civ3::ui::city_icon_sprites_initialize);
uint32_t civ3::ui::city_icon_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::city_icon_sprites(c));
}
CIV3_ADAPTER(city_icon_sprites_destroy, civ3::ui::city_icon_sprites_destroy);
uint32_t civ3::ui::advisor_close_sprites_initialize(rc::Cpu& c) {
	return sprites(c, advisor_close_sprites(c), code_of<&advisor_close_sprites_destroy>());
}
CIV3_ADAPTER(advisor_close_sprites_initialize, civ3::ui::advisor_close_sprites_initialize);
uint32_t civ3::ui::advisor_close_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, advisor_close_sprites(c));
}
CIV3_ADAPTER(advisor_close_sprites_destroy, civ3::ui::advisor_close_sprites_destroy);
uint32_t civ3::ui::plane_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::plane_sprites(c), code_of<&plane_sprites_destroy>());
}
CIV3_ADAPTER(plane_sprites_initialize, civ3::ui::plane_sprites_initialize);
uint32_t civ3::ui::plane_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::plane_sprites(c));
}
CIV3_ADAPTER(plane_sprites_destroy, civ3::ui::plane_sprites_destroy);
uint32_t civ3::ui::small_plane_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::small_plane_sprites(c), code_of<&small_plane_sprites_destroy>());
}
CIV3_ADAPTER(small_plane_sprites_initialize, civ3::ui::small_plane_sprites_initialize);
uint32_t civ3::ui::small_plane_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::small_plane_sprites(c));
}
CIV3_ADAPTER(small_plane_sprites_destroy, civ3::ui::small_plane_sprites_destroy);
uint32_t civ3::ui::movement_led_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::movement_led_sprites(c), code_of<&movement_led_sprites_destroy>());
}
CIV3_ADAPTER(movement_led_sprites_initialize, civ3::ui::movement_led_sprites_initialize);
uint32_t civ3::ui::movement_led_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::movement_led_sprites(c));
}
CIV3_ADAPTER(movement_led_sprites_destroy, civ3::ui::movement_led_sprites_destroy);
uint32_t civ3::ui::menu_scroll_arrows_initialize(rc::Cpu& c) {
	return sprites(c, menu_scroll_icons(c), code_of<&menu_scroll_arrows_destroy>());
}
CIV3_ADAPTER(menu_scroll_arrows_initialize, civ3::ui::menu_scroll_arrows_initialize);
uint32_t civ3::ui::menu_scroll_arrows_destroy(rc::Cpu& c) {
	return sprites_destroy(c, menu_scroll_icons(c));
}
CIV3_ADAPTER(menu_scroll_arrows_destroy, civ3::ui::menu_scroll_arrows_destroy);
uint32_t civ3::ui::title_button_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::title_sprites(c), code_of<&title_button_sprites_destroy>());
}
CIV3_ADAPTER(title_button_sprites_initialize, civ3::ui::title_button_sprites_initialize);
uint32_t civ3::ui::title_button_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::title_sprites(c));
}
CIV3_ADAPTER(title_button_sprites_destroy, civ3::ui::title_button_sprites_destroy);
uint32_t civ3::ui::ok_button_sprites_initialize(rc::Cpu& c) {
	return sprites(c, ok_button_sprites(c), code_of<&ok_button_sprites_destroy>());
}
CIV3_ADAPTER(ok_button_sprites_initialize, civ3::ui::ok_button_sprites_initialize);
uint32_t civ3::ui::ok_button_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, ok_button_sprites(c));
}
CIV3_ADAPTER(ok_button_sprites_destroy, civ3::ui::ok_button_sprites_destroy);
uint32_t civ3::ui::scroll_arrow_sprites_initialize(rc::Cpu& c) {
	return sprites(c, scroll_arrow_sprites(c), code_of<&scroll_arrow_sprites_destroy>());
}
CIV3_ADAPTER(scroll_arrow_sprites_initialize, civ3::ui::scroll_arrow_sprites_initialize);
uint32_t civ3::ui::scroll_arrow_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, scroll_arrow_sprites(c));
}
CIV3_ADAPTER(scroll_arrow_sprites_destroy, civ3::ui::scroll_arrow_sprites_destroy);
uint32_t civ3::ui::small_scroll_arrow_sprites_initialize(rc::Cpu& c) {
	return sprites(c, small_scroll_arrow_sprites(c), code_of<&small_scroll_arrow_sprites_destroy>());
}
CIV3_ADAPTER(small_scroll_arrow_sprites_initialize, civ3::ui::small_scroll_arrow_sprites_initialize);
uint32_t civ3::ui::small_scroll_arrow_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, small_scroll_arrow_sprites(c));
}
CIV3_ADAPTER(small_scroll_arrow_sprites_destroy, civ3::ui::small_scroll_arrow_sprites_destroy);
uint32_t civ3::ui::round_button_sprites_initialize(rc::Cpu& c) {
	return sprites(c, round_button_sprites(c), code_of<&round_button_sprites_destroy>());
}
CIV3_ADAPTER(round_button_sprites_initialize, civ3::ui::round_button_sprites_initialize);
uint32_t civ3::ui::round_button_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, round_button_sprites(c));
}
CIV3_ADAPTER(round_button_sprites_destroy, civ3::ui::round_button_sprites_destroy);
uint32_t civ3::ui::city_sprites_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::city_sprites(c), code_of<&city_sprites_destroy>());
}
CIV3_ADAPTER(city_sprites_initialize, civ3::ui::city_sprites_initialize);
uint32_t civ3::ui::city_sprites_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::city_sprites(c));
}
CIV3_ADAPTER(city_sprites_destroy, civ3::ui::city_sprites_destroy);
uint32_t civ3::ui::leader_pictures_initialize(rc::Cpu& c) {
	return sprites(c, art_assets::leader_pictures(c), code_of<&leader_pictures_destroy>());
}
CIV3_ADAPTER(leader_pictures_initialize, civ3::ui::leader_pictures_initialize);
uint32_t civ3::ui::leader_pictures_destroy(rc::Cpu& c) {
	return sprites_destroy(c, art_assets::leader_pictures(c));
}
CIV3_ADAPTER(leader_pictures_destroy, civ3::ui::leader_pictures_destroy);
