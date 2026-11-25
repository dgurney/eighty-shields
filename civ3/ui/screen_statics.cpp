// The static constructors of the interface's global screens, forms, popups
// and their art, which the C runtime's table of initialisers (0x00680004)
// runs once before WinMain, and the destructors that they give atexit,
// which its exit calls on each walk of its callbacks, last registered first.
// Each constructs its global with its class's constructor; the classes'
// own constructors and destructors are written with their classes, or here
// for the classes that only these globals are of.
#include "civ3/crt/host.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/native/unit_statics.h"
#include "civ3/game/tutorial.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/native/advisor_espionage.h"
#include "civ3/ui/native/advisor_foreign.h"
#include "civ3/ui/native/advisors_form.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/credits.h"
#include "civ3/ui/native/era_splash.h"
#include "civ3/ui/native/game_menu.h"
#include "civ3/ui/native/game_popup.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/ui/native/palace_view.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/popup_choices_life.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/screen_statics.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"
#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_tutr, "TUTR");

} // namespace source_literals
} // namespace

namespace {

using civ3::gaddr;
using civ3::Sprite;

using civ3::code_of;

CIV3_GLOBAL(unused_popup_sprites, unused_popup_sprites, civ3::embed<Sprite>[22]);
CIV3_GLOBAL(static_wonder_movie, wonder_movie, civ3::ui::WonderMovie);
CIV3_GLOBAL(static_tile_info, tile_info, civ3::ui::TileInfo);
CIV3_GLOBAL(static_unused_form, unused_form, civ3::ui::UnusedForm);
CIV3_GLOBAL(static_campaign_screen, campaign_screen, civ3::CampaignScreen);
CIV3_GLOBAL(static_menu_unit_items, menu_unit_items, civ3::MenuUnitItems);
CIV3_GLOBAL(static_right_click_menu, right_click_menu, civ3::ui::RightClickMenu);
CIV3_GLOBAL(static_credits, credits, civ3::Credits);
CIV3_GLOBAL(static_culture_advisor, culture_advisor, civ3::Form);
CIV3_GLOBAL(static_demographics, demographics, civ3::Demographics);
CIV3_GLOBAL(static_domestic_advisor, domestic_advisor, civ3::Form);
CIV3_GLOBAL(static_era_splash, era_splash, civ3::EraSplash);
CIV3_GLOBAL(static_espionage_screen, espionage_screen, civ3::Form);
CIV3_GLOBAL(static_foreign_advisor, foreign_advisor, civ3::Form);
CIV3_GLOBAL(static_game_menu, game_menu, civ3::GamePopup);
CIV3_GLOBAL(static_military_advisor, military_advisor, civ3::ui::MilitaryAdvisor);
CIV3_GLOBAL(static_palace_view, palace_view, civ3::PalaceView);
CIV3_GLOBAL(static_replay_screen, replay_screen, civ3::ReplayScreen);
CIV3_GLOBAL(static_science_advisor, science_advisor, civ3::ScienceAdvisor);
CIV3_GLOBAL(static_spaceship_screen, spaceship_screen, civ3::Form);
CIV3_GLOBAL(static_trade_advisor, trade_advisor, civ3::TradeAdvisor);
CIV3_GLOBAL(static_wonders_screen, wonders_screen, civ3::Form);
CIV3_GLOBAL(static_popup_form, popup_form, civ3::GamePopup);
CIV3_GLOBAL(static_unused_game_popup_a, unused_game_popup_a, civ3::GamePopup);
CIV3_GLOBAL(static_unused_game_popup_b, unused_game_popup_b, civ3::GamePopup);
CIV3_GLOBAL(static_stealth_target_popup, stealth_target_popup, civ3::GamePopup);
CIV3_GLOBAL(static_telepad_popup, telepad_popup, civ3::GamePopup);
CIV3_GLOBAL(static_popup, popup, civ3::GamePopup);
CIV3_GLOBAL(static_scenario_pane_middle, scenario_pane_middle, civ3::Surface);
CIV3_GLOBAL(static_scenario_list_bic, scenario_list_bic, civ3::NameList);
CIV3_GLOBAL(static_scenario_list_bix, scenario_list_bix, civ3::NameList);
CIV3_GLOBAL(static_scenario_list_biq, scenario_list_biq, civ3::NameList);
CIV3_GLOBAL(static_history_book, history_book, civ3::HistoryBook);
CIV3_GLOBAL(static_hall_of_fame, hall_of_fame, civ3::HallOfFame);
CIV3_GLOBAL(static_notice_popup, notice_popup, civ3::NoticePopup);
CIV3_GLOBAL(static_tech_tree, tech_tree, civ3::Form);
CIV3_GLOBAL(static_scenario_background, scenario_background, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_bottom, scenario_pane_bottom, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_bottom_left, scenario_pane_bottom_left, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_bottom_right, scenario_pane_bottom_right, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_left, scenario_pane_left, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_right, scenario_pane_right, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_top, scenario_pane_top, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_top_left, scenario_pane_top_left, civ3::Sprite);
CIV3_GLOBAL(static_scenario_pane_top_right, scenario_pane_top_right, civ3::Sprite);
CIV3_GLOBAL(static_scenario_icon_bic, scenario_icon_bic, civ3::Sprite);
CIV3_GLOBAL(static_scenario_icon_bix, scenario_icon_bix, civ3::Sprite);
CIV3_GLOBAL(static_scenario_icon_file, scenario_icon_file, civ3::Sprite);
CIV3_GLOBAL(scenario_statics_destroyed, scenario_statics_destroyed, uint8_t);
CIV3_GLOBAL(scenario_statics_destroyed_2, scenario_statics_destroyed_2, uint8_t);
CIV3_GLOBAL(scenario_lists_destroyed, scenario_lists_destroyed, uint8_t);

template <auto Destroy>
uint32_t at_exit(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(code_of<Destroy>().addr));
}

template <auto Construct, auto Destroy, class Object>
uint32_t construct_static(rc::Cpu& c, Object self) {
	civ3::direct<Construct>(c, self);
	return at_exit<Destroy>(c);
}

// A sprite's destructor, inlined: the sprite's own vtable put back over a
// derived one's, then its release.
void destruct_sprite(rc::Cpu& c, Sprite s) {
	s.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, s);
}
uint32_t destroy_sprite(rc::Cpu& c, Sprite sprite) {
	destruct_sprite(c, sprite);
	return civ3::previous_result(c);
}

// The destructors of the scenario screen's statics, each guarded by a bit of
// its own, which it sets as it runs: the exit runs it again where a later
// destructor calls exit and starts the walk of the callbacks again
// (engine_cursor_sprite_destroy's comment in overrides.toml says how).
bool first_time(civ3::Field<uint8_t> guard, uint8_t bit) {
	const uint8_t done = guard;
	if (done & bit) return false;
	guard = static_cast<uint8_t>(done | bit);
	return true;
}
uint32_t destroy_guarded_sprite(rc::Cpu& c, civ3::Field<uint8_t> guard, uint8_t bit, Sprite sprite) {
	if (!first_time(guard, bit)) return civ3::previous_result(c);
	destruct_sprite(c, sprite);
	return civ3::previous_result(c);
}
// A name list's destructor, inlined: the destructor of its virtual base's
// arena part, which gives the object arena back.
uint32_t destroy_guarded_list(rc::Cpu& c, civ3::Field<uint8_t> guard, uint8_t bit, civ3::NameList list) {
	if (!first_time(guard, bit)) return civ3::previous_result(c);
	civ3::direct<civ3::ui::arena_list_destruct>(c, gaddr<void>(list.base_vtable().addr));
	const uint32_t arena = list.base_arena();
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
	civ3::object_arena(c).set(arena);
	return arena;
}

// One of the 22 sprites that nothing but their constructors and
// destructors use.

} // namespace

// The Civilopedia's form and the eight sprites of its books' covers.
uint32_t civ3::ui::civilopedia_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::civilopedia_construct>(c, civ3::the_civilopedia(c));
	return at_exit<&civ3::ui::civilopedia_destroy>(c);
}
CIV3_ADAPTER(civilopedia_initialize, civ3::ui::civilopedia_initialize);
void civ3::ui::civilopedia_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::civilopedia_destruct>(c, civ3::the_civilopedia(c));
	return;
}
CIV3_ADAPTER(civilopedia_destroy, civ3::ui::civilopedia_destroy);
uint32_t civ3::ui::civilopedia_covers_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(civilopedia_covers(c).addr),
	                                                        Sprite::size, 8, code_of<&civ3::engine::sprite_construct>().addr,
	                                                        code_of<&civ3::engine::sprite_destruct>().addr);
	return at_exit<&civ3::ui::civilopedia_covers_destroy>(c);
}
CIV3_ADAPTER(civilopedia_covers_initialize, civ3::ui::civilopedia_covers_initialize);
uint32_t civ3::ui::civilopedia_covers_destroy(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(civilopedia_covers(c).addr),
	                                                       Sprite::size, 8, code_of<&civ3::engine::sprite_destruct>().addr);
	return 0;
}
CIV3_ADAPTER(civilopedia_covers_destroy, civ3::ui::civilopedia_covers_destroy);

// The screens and forms, constructed by their classes' constructors.
uint32_t civ3::ui::advisors_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::advisors_construct, &civ3::ui::advisors_destroy>(c, civ3::the_advisors(c));
}
CIV3_ADAPTER(advisors_initialize, civ3::ui::advisors_initialize);
void civ3::ui::advisors_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::advisors_destruct>(c, civ3::the_advisors(c)); return; }
CIV3_ADAPTER(advisors_destroy, civ3::ui::advisors_destroy);
uint32_t civ3::ui::campaign_screen_initialize(rc::Cpu& c) {
	return construct_static<&civ3::hall_of_fame::screen_construct, &civ3::ui::campaign_screen_destroy>(c, static_campaign_screen(c));
}
CIV3_ADAPTER(campaign_screen_initialize, civ3::ui::campaign_screen_initialize);
uint32_t civ3::ui::main_screen_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::main_screen_construct, &civ3::ui::main_screen_destroy>(c, civ3::the_main_screen(c).addr);
}
CIV3_ADAPTER(main_screen_initialize, civ3::ui::main_screen_initialize);
uint32_t civ3::ui::menu_unit_items_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::menu_unit_items_construct, &civ3::ui::menu_unit_items_destroy>(c, static_menu_unit_items(c));
}
CIV3_ADAPTER(menu_unit_items_initialize, civ3::ui::menu_unit_items_initialize);
uint32_t civ3::ui::credits_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::credits_construct, &civ3::ui::credits_destroy>(c, static_credits(c));
}
CIV3_ADAPTER(credits_initialize, civ3::ui::credits_initialize);
uint32_t civ3::ui::culture_advisor_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::culture_advisor_construct, &civ3::ui::culture_advisor_destroy>(c, static_culture_advisor(c));
}
CIV3_ADAPTER(culture_advisor_initialize, civ3::ui::culture_advisor_initialize);
uint32_t civ3::ui::demographics_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::demographics_construct, &civ3::ui::demographics_destroy>(c, static_demographics(c));
}
CIV3_ADAPTER(demographics_initialize, civ3::ui::demographics_initialize);
uint32_t civ3::ui::domestic_advisor_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::domestic_advisor_construct, &civ3::ui::domestic_advisor_destroy>(c, static_domestic_advisor(c));
}
CIV3_ADAPTER(domestic_advisor_initialize, civ3::ui::domestic_advisor_initialize);
uint32_t civ3::ui::era_splash_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::era_splash_construct, &civ3::ui::era_splash_destroy>(c, static_era_splash(c));
}
CIV3_ADAPTER(era_splash_initialize, civ3::ui::era_splash_initialize);
uint32_t civ3::ui::espionage_screen_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::espionage_screen_construct, &civ3::ui::espionage_screen_destroy>(c, static_espionage_screen(c).addr);
}
CIV3_ADAPTER(espionage_screen_initialize, civ3::ui::espionage_screen_initialize);
uint32_t civ3::ui::unused_form_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::unused_form_construct, &civ3::ui::unused_form_destroy>(c, static_unused_form(c));
}
CIV3_ADAPTER(unused_form_initialize, civ3::ui::unused_form_initialize);
uint32_t civ3::ui::foreign_advisor_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::foreign_advisor_construct, &civ3::ui::foreign_advisor_destroy>(c, static_foreign_advisor(c).addr);
}
CIV3_ADAPTER(foreign_advisor_initialize, civ3::ui::foreign_advisor_initialize);
uint32_t civ3::ui::game_menu_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_menu_construct, &civ3::ui::game_menu_destroy>(c, static_game_menu(c));
}
CIV3_ADAPTER(game_menu_initialize, civ3::ui::game_menu_initialize);
uint32_t civ3::ui::military_advisor_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::military_advisor_construct, &civ3::ui::military_advisor_destroy>(c, static_military_advisor(c).addr);
}
CIV3_ADAPTER(military_advisor_initialize, civ3::ui::military_advisor_initialize);
uint32_t civ3::ui::palace_view_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::palace_view_construct, &civ3::ui::palace_view_destroy>(c, static_palace_view(c));
}
CIV3_ADAPTER(palace_view_initialize, civ3::ui::palace_view_initialize);
uint32_t civ3::ui::replay_screen_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::replay_screen_construct, &civ3::ui::replay_screen_destroy>(c, static_replay_screen(c));
}
CIV3_ADAPTER(replay_screen_initialize, civ3::ui::replay_screen_initialize);
uint32_t civ3::ui::science_advisor_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::science_advisor_construct, &civ3::ui::science_advisor_destroy>(c, static_science_advisor(c));
}
CIV3_ADAPTER(science_advisor_initialize, civ3::ui::science_advisor_initialize);
uint32_t civ3::ui::spaceship_screen_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::spaceship_screen_construct, &civ3::ui::spaceship_screen_destroy>(c, static_spaceship_screen(c));
}
CIV3_ADAPTER(spaceship_screen_initialize, civ3::ui::spaceship_screen_initialize);
uint32_t civ3::ui::tile_info_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::tile_info_construct, &civ3::ui::tile_info_destroy>(c, static_tile_info(c));
}
CIV3_ADAPTER(tile_info_initialize, civ3::ui::tile_info_initialize);
uint32_t civ3::ui::trade_advisor_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::trade_construct, &civ3::ui::trade_advisor_destroy>(c, static_trade_advisor(c).addr);
}
CIV3_ADAPTER(trade_advisor_initialize, civ3::ui::trade_advisor_initialize);
uint32_t civ3::ui::tutorial_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::tutorial_construct, &civ3::ui::tutorial_destroy>(c, the_tutorial(c));
}
CIV3_ADAPTER(tutorial_initialize, civ3::ui::tutorial_initialize);
uint32_t civ3::ui::wonder_movie_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::wonder_movie_construct, &civ3::ui::wonder_movie_destroy>(c, static_wonder_movie(c));
}
CIV3_ADAPTER(wonder_movie_initialize, civ3::ui::wonder_movie_initialize);
uint32_t civ3::ui::wonders_screen_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::wonders_screen_construct, &civ3::ui::wonders_screen_destroy>(c, static_wonders_screen(c));
}
CIV3_ADAPTER(wonders_screen_initialize, civ3::ui::wonders_screen_initialize);

// The credits' screen: its forms, buttons, sprite, surface and timer, the
// vtables of its window and surface, the stack and the dwords at 0x574
// clear, and its top at 0x54.
civ3::Credits civ3::ui::credits_construct(rc::Cpu& c, const civ3::Credits credits) {
	civ3::direct<civ3::engine::form_construct>(c, credits.form());
	civ3::direct<civ3::ui::button_construct>(c, credits.button_59c());
	civ3::direct<civ3::engine::sprite_construct>(c, credits.sprite_1498());
	civ3::direct<civ3::engine::form_construct>(c, credits.form_14c4());
	civ3::direct<civ3::engine::surface_construct>(c, credits.surface_1a3c());
	civ3::direct<civ3::ui::button_construct>(c, credits.button_1cf4());
	civ3::direct<civ3::engine::timer_construct>(c, civ3::EngineTimer(c, credits.timer().addr));
	credits.form().window().vtable() = CIV3_VTABLE(credits_vtable).addr;
	credits.form().surface().vtable() = CIV3_VTABLE(credits_part_vtable).addr;
	for (uint32_t i = 0; i < decltype(credits.stack())::count; ++i) credits.stack()[i] = 0;
	for (uint32_t i = 0; i < decltype(credits.sprites())::count; ++i) credits.sprites()[i] = 0;
	credits.count() = 0;
	credits.scrolled() = 0x54;
	return credits;
}
CIV3_ADAPTER(credits_construct, civ3::ui::credits_construct);

// The replay screen (static_replay_screen(c)): its form, its background
// sprite, its buttons' five arrays of three sprites, its progress bar's,
// its picker with the screen's picker vtable, its event list, Exit button,
// location check box and map view; its own vtables, the popup form and
// its popup not shown.
civ3::ReplayScreen civ3::ui::replay_screen_construct(rc::Cpu& c, const civ3::ReplayScreen screen) {
	civ3::direct<civ3::engine::form_construct>(c, screen.form());
	civ3::direct<civ3::engine::sprite_construct>(c, screen.background());
	for (uint32_t k = 0; k < 5; ++k)
		civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(screen.buttons()[3 * k].addr), Sprite::size, 3,
		                                                        code_of<&civ3::engine::sprite_construct>().addr, code_of<&civ3::engine::sprite_destruct>().addr);
	civ3::direct<civ3::engine::sprite_construct>(c, screen.progress());
	civ3::direct<civ3::ui::picker_construct>(c, civ3::Picker(c, screen.picker().addr));
	screen.the_picker().vtable() = CIV3_VTABLE(replay_picker_vtable);
	civ3::direct<civ3::ui::list_box_construct>(c, screen.events(), 1);
	civ3::direct<civ3::ui::button_construct>(c, screen.exit());
	civ3::direct<civ3::ui::check_box_construct>(c, screen.locate(), 1u);
	civ3::direct<civ3::ui::map_view_construct>(c, screen.view().addr);
	screen.form().window().vtable() = CIV3_VTABLE(replay_screen_vtable).addr;
	screen.form().surface().vtable() = CIV3_VTABLE(replay_screen_part_vtable).addr;
	screen.popup_form() = civ3::direct<civ3::ui::get_popup_form>(c).addr;
	screen.popup_open() = 0;
	return screen;
}
CIV3_ADAPTER(replay_screen_construct, civ3::ui::replay_screen_construct);

// The victory status screen (globals::victory_status): its form, two sprites,
// its scroll bar and button, and its two pickers, each the picker's object
// with the screen's picker vtable; then its own vtables.
civ3::VictoryStatusPicker civ3::ui::victory_status_picker_construct(rc::Cpu& c, const VictoryStatusPicker self) {
	civ3::direct<civ3::ui::picker_construct>(c, self.picker());
	self.picker().vtable() = CIV3_VTABLE(victory_status_picker_vtable);
	return self;
}
CIV3_ADAPTER(victory_status_picker_construct, civ3::ui::victory_status_picker_construct);
civ3::VictoryStatus civ3::ui::victory_status_construct(rc::Cpu& c, const VictoryStatus self) {
	civ3::direct<civ3::engine::form_construct>(c, self.form());
	civ3::direct<civ3::engine::sprite_construct>(c, self.status_art());
	civ3::direct<civ3::engine::sprite_construct>(c, self.histograph_art());
	civ3::direct<civ3::ui::scroll_bar_construct>(c, self.scroll_bar());
	civ3::direct<civ3::ui::button_construct>(c, self.close_button());
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.pickers().addr),
	                                                        sizeof(VictoryStatusPicker::Layout), 2,
	                                                        code_of<&victory_status_picker_construct>().addr,
	                                                        code_of<&civ3::ui::picker_destruct_thunk>().addr);
	self.form().window().vtable() = CIV3_VTABLE(victory_status_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(victory_status_part_vtable).addr;
	return self;
}
CIV3_ADAPTER(victory_status_construct, civ3::ui::victory_status_construct);

// Their destroyers, each its class's destructor on its global.
uint32_t civ3::ui::campaign_screen_destroy(rc::Cpu& c) { return (civ3::direct<civ3::hall_of_fame::screen_destruct>(c,
	static_campaign_screen(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(campaign_screen_destroy, civ3::ui::campaign_screen_destroy);
uint32_t civ3::ui::credits_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::credits_destruct>(c,
	static_credits(c)); }
CIV3_ADAPTER(credits_destroy, civ3::ui::credits_destroy);
uint32_t civ3::ui::espionage_screen_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::espionage_screen_destruct>(c, static_espionage_screen(c).addr); }
CIV3_ADAPTER(espionage_screen_destroy, civ3::ui::espionage_screen_destroy);
uint32_t civ3::ui::game_menu_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::game_menu_destruct>(c, static_game_menu(c)); return civ3::previous_result(c); }
CIV3_ADAPTER(game_menu_destroy, civ3::ui::game_menu_destroy);
uint32_t civ3::ui::replay_screen_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::replay_screen_destruct>(c,
	static_replay_screen(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(replay_screen_destroy, civ3::ui::replay_screen_destroy);
uint32_t civ3::ui::popup_form_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::game_popup_destruct>(c, static_popup_form(c)); return civ3::previous_result(c); }
CIV3_ADAPTER(popup_form_destroy, civ3::ui::popup_form_destroy);
uint32_t civ3::ui::notice_popup_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::notice_popup_destruct>(c,
	static_notice_popup(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(notice_popup_destroy, civ3::ui::notice_popup_destroy);
uint32_t civ3::ui::culture_advisor_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::culture_advisor_destruct>(c,
	static_culture_advisor(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(culture_advisor_destroy, civ3::ui::culture_advisor_destroy);
uint32_t civ3::ui::demographics_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::demographics_destruct>(c,
	static_demographics(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(demographics_destroy, civ3::ui::demographics_destroy);
uint32_t civ3::ui::domestic_advisor_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::domestic_advisor_destruct>(c,
	static_domestic_advisor(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(domestic_advisor_destroy, civ3::ui::domestic_advisor_destroy);
uint32_t civ3::ui::era_splash_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::era_splash_destruct>(c,
	static_era_splash(c)); }
CIV3_ADAPTER(era_splash_destroy, civ3::ui::era_splash_destroy);
uint32_t civ3::ui::unused_form_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::unused_form_destruct>(c,
	static_unused_form(c)); }
CIV3_ADAPTER(unused_form_destroy, civ3::ui::unused_form_destroy);
uint32_t civ3::ui::foreign_advisor_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::foreign_advisor_destruct>(c, static_foreign_advisor(c).addr); return civ3::previous_result(c); }
CIV3_ADAPTER(foreign_advisor_destroy, civ3::ui::foreign_advisor_destroy);
uint32_t civ3::ui::military_advisor_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::military_advisor_destruct>(c,
	static_military_advisor(c).addr), civ3::previous_result(c)); }
CIV3_ADAPTER(military_advisor_destroy, civ3::ui::military_advisor_destroy);
uint32_t civ3::ui::science_advisor_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::science_advisor_destruct>(c,
	static_science_advisor(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(science_advisor_destroy, civ3::ui::science_advisor_destroy);
uint32_t civ3::ui::spaceship_screen_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::spaceship_screen_destruct>(c,
	static_spaceship_screen(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(spaceship_screen_destroy, civ3::ui::spaceship_screen_destroy);
uint32_t civ3::ui::tech_tree_static_destruct(rc::Cpu& c) { return (civ3::direct<civ3::ui::tech_tree_destruct>(c,
	TechTree(c, static_tech_tree(c).addr)), civ3::previous_result(c)); }
CIV3_ADAPTER(tech_tree_static_destruct, civ3::ui::tech_tree_static_destruct);
uint32_t civ3::ui::tile_info_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::tile_info_destruct>(c,
	static_tile_info(c)); }
CIV3_ADAPTER(tile_info_destroy, civ3::ui::tile_info_destroy);
uint32_t civ3::ui::trade_advisor_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::trade_destruct>(c,
	static_trade_advisor(c).addr), civ3::previous_result(c)); }
CIV3_ADAPTER(trade_advisor_destroy, civ3::ui::trade_advisor_destroy);
uint32_t civ3::ui::tutorial_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::tutorial_destruct>(c,
	the_tutorial(c)); }
CIV3_ADAPTER(tutorial_destroy, civ3::ui::tutorial_destroy);
uint32_t civ3::ui::wonder_movie_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::wonder_movie_destruct>(c,
	static_wonder_movie(c)); }
CIV3_ADAPTER(wonder_movie_destroy, civ3::ui::wonder_movie_destroy);
uint32_t civ3::ui::wonders_screen_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::wonders_screen_destruct>(c,
	static_wonders_screen(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(wonders_screen_destroy, civ3::ui::wonders_screen_destroy);

// The game's popups.
uint32_t civ3::ui::popup_form_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::ui::popup_form_destroy>(c, static_popup_form(c).addr);
}
CIV3_ADAPTER(popup_form_initialize, civ3::ui::popup_form_initialize);
uint32_t civ3::ui::unused_game_popup_a_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::ui::unused_game_popup_a_destroy>(c, static_unused_game_popup_a(c).addr);
}
CIV3_ADAPTER(unused_game_popup_a_initialize, civ3::ui::unused_game_popup_a_initialize);
uint32_t civ3::ui::unused_game_popup_b_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::ui::unused_game_popup_b_destroy>(c, static_unused_game_popup_b(c).addr);
}
CIV3_ADAPTER(unused_game_popup_b_initialize, civ3::ui::unused_game_popup_b_initialize);
uint32_t civ3::ui::stealth_target_popup_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::game::stealth_target_popup_destroy>(c, static_stealth_target_popup(c).addr);
}
CIV3_ADAPTER(stealth_target_popup_initialize, civ3::ui::stealth_target_popup_initialize);
uint32_t civ3::ui::telepad_popup_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::game::telepad_popup_destroy>(c, static_telepad_popup(c).addr);
}
CIV3_ADAPTER(telepad_popup_initialize, civ3::ui::telepad_popup_initialize);
uint32_t civ3::ui::popup_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::game::popup_destroy>(c, static_popup(c).addr);
}
CIV3_ADAPTER(popup_initialize, civ3::ui::popup_initialize);

// The 22 unused sprites, in the table's order, the last first.
uint32_t civ3::ui::unused_popup_sprite_21_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_21_destroy>(c, unused_popup_sprites(c)[21]);
}
CIV3_ADAPTER(unused_popup_sprite_21_initialize, civ3::ui::unused_popup_sprite_21_initialize);
uint32_t civ3::ui::unused_popup_sprite_20_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_20_destroy>(c, unused_popup_sprites(c)[20]);
}
CIV3_ADAPTER(unused_popup_sprite_20_initialize, civ3::ui::unused_popup_sprite_20_initialize);
uint32_t civ3::ui::unused_popup_sprite_19_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_19_destroy>(c, unused_popup_sprites(c)[19]);
}
CIV3_ADAPTER(unused_popup_sprite_19_initialize, civ3::ui::unused_popup_sprite_19_initialize);
uint32_t civ3::ui::unused_popup_sprite_18_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_18_destroy>(c, unused_popup_sprites(c)[18]);
}
CIV3_ADAPTER(unused_popup_sprite_18_initialize, civ3::ui::unused_popup_sprite_18_initialize);
uint32_t civ3::ui::unused_popup_sprite_17_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_17_destroy>(c, unused_popup_sprites(c)[17]);
}
CIV3_ADAPTER(unused_popup_sprite_17_initialize, civ3::ui::unused_popup_sprite_17_initialize);
uint32_t civ3::ui::unused_popup_sprite_16_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_16_destroy>(c, unused_popup_sprites(c)[16]);
}
CIV3_ADAPTER(unused_popup_sprite_16_initialize, civ3::ui::unused_popup_sprite_16_initialize);
uint32_t civ3::ui::unused_popup_sprite_15_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_15_destroy>(c, unused_popup_sprites(c)[15]);
}
CIV3_ADAPTER(unused_popup_sprite_15_initialize, civ3::ui::unused_popup_sprite_15_initialize);
uint32_t civ3::ui::unused_popup_sprite_14_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_14_destroy>(c, unused_popup_sprites(c)[14]);
}
CIV3_ADAPTER(unused_popup_sprite_14_initialize, civ3::ui::unused_popup_sprite_14_initialize);
uint32_t civ3::ui::unused_popup_sprite_13_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_13_destroy>(c, unused_popup_sprites(c)[13]);
}
CIV3_ADAPTER(unused_popup_sprite_13_initialize, civ3::ui::unused_popup_sprite_13_initialize);
uint32_t civ3::ui::unused_popup_sprite_12_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_12_destroy>(c, unused_popup_sprites(c)[12]);
}
CIV3_ADAPTER(unused_popup_sprite_12_initialize, civ3::ui::unused_popup_sprite_12_initialize);
uint32_t civ3::ui::unused_popup_sprite_11_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_11_destroy>(c, unused_popup_sprites(c)[11]);
}
CIV3_ADAPTER(unused_popup_sprite_11_initialize, civ3::ui::unused_popup_sprite_11_initialize);
uint32_t civ3::ui::unused_popup_sprite_10_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_10_destroy>(c, unused_popup_sprites(c)[10]);
}
CIV3_ADAPTER(unused_popup_sprite_10_initialize, civ3::ui::unused_popup_sprite_10_initialize);
uint32_t civ3::ui::unused_popup_sprite_9_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_9_destroy>(c, unused_popup_sprites(c)[9]);
}
CIV3_ADAPTER(unused_popup_sprite_9_initialize, civ3::ui::unused_popup_sprite_9_initialize);
uint32_t civ3::ui::unused_popup_sprite_8_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_8_destroy>(c, unused_popup_sprites(c)[8]);
}
CIV3_ADAPTER(unused_popup_sprite_8_initialize, civ3::ui::unused_popup_sprite_8_initialize);
uint32_t civ3::ui::unused_popup_sprite_7_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_7_destroy>(c, unused_popup_sprites(c)[7]);
}
CIV3_ADAPTER(unused_popup_sprite_7_initialize, civ3::ui::unused_popup_sprite_7_initialize);
uint32_t civ3::ui::unused_popup_sprite_6_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_6_destroy>(c, unused_popup_sprites(c)[6]);
}
CIV3_ADAPTER(unused_popup_sprite_6_initialize, civ3::ui::unused_popup_sprite_6_initialize);
uint32_t civ3::ui::unused_popup_sprite_5_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_5_destroy>(c, unused_popup_sprites(c)[5]);
}
CIV3_ADAPTER(unused_popup_sprite_5_initialize, civ3::ui::unused_popup_sprite_5_initialize);
uint32_t civ3::ui::unused_popup_sprite_4_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_4_destroy>(c, unused_popup_sprites(c)[4]);
}
CIV3_ADAPTER(unused_popup_sprite_4_initialize, civ3::ui::unused_popup_sprite_4_initialize);
uint32_t civ3::ui::unused_popup_sprite_3_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_3_destroy>(c, unused_popup_sprites(c)[3]);
}
CIV3_ADAPTER(unused_popup_sprite_3_initialize, civ3::ui::unused_popup_sprite_3_initialize);
uint32_t civ3::ui::unused_popup_sprite_2_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_2_destroy>(c, unused_popup_sprites(c)[2]);
}
CIV3_ADAPTER(unused_popup_sprite_2_initialize, civ3::ui::unused_popup_sprite_2_initialize);
uint32_t civ3::ui::unused_popup_sprite_1_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_1_destroy>(c, unused_popup_sprites(c)[1]);
}
CIV3_ADAPTER(unused_popup_sprite_1_initialize, civ3::ui::unused_popup_sprite_1_initialize);
uint32_t civ3::ui::unused_popup_sprite_0_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_0_destroy>(c, unused_popup_sprites(c)[0]);
}
CIV3_ADAPTER(unused_popup_sprite_0_initialize, civ3::ui::unused_popup_sprite_0_initialize);
uint32_t civ3::ui::unused_popup_sprite_0_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[0]); }
CIV3_ADAPTER(unused_popup_sprite_0_destroy, civ3::ui::unused_popup_sprite_0_destroy);
uint32_t civ3::ui::unused_popup_sprite_1_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[1]); }
CIV3_ADAPTER(unused_popup_sprite_1_destroy, civ3::ui::unused_popup_sprite_1_destroy);
uint32_t civ3::ui::unused_popup_sprite_2_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[2]); }
CIV3_ADAPTER(unused_popup_sprite_2_destroy, civ3::ui::unused_popup_sprite_2_destroy);
uint32_t civ3::ui::unused_popup_sprite_3_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[3]); }
CIV3_ADAPTER(unused_popup_sprite_3_destroy, civ3::ui::unused_popup_sprite_3_destroy);
uint32_t civ3::ui::unused_popup_sprite_4_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[4]); }
CIV3_ADAPTER(unused_popup_sprite_4_destroy, civ3::ui::unused_popup_sprite_4_destroy);
uint32_t civ3::ui::unused_popup_sprite_5_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[5]); }
CIV3_ADAPTER(unused_popup_sprite_5_destroy, civ3::ui::unused_popup_sprite_5_destroy);
uint32_t civ3::ui::unused_popup_sprite_6_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[6]); }
CIV3_ADAPTER(unused_popup_sprite_6_destroy, civ3::ui::unused_popup_sprite_6_destroy);
uint32_t civ3::ui::unused_popup_sprite_7_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[7]); }
CIV3_ADAPTER(unused_popup_sprite_7_destroy, civ3::ui::unused_popup_sprite_7_destroy);
uint32_t civ3::ui::unused_popup_sprite_8_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[8]); }
CIV3_ADAPTER(unused_popup_sprite_8_destroy, civ3::ui::unused_popup_sprite_8_destroy);
uint32_t civ3::ui::unused_popup_sprite_9_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[9]); }
CIV3_ADAPTER(unused_popup_sprite_9_destroy, civ3::ui::unused_popup_sprite_9_destroy);
uint32_t civ3::ui::unused_popup_sprite_10_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[10]); }
CIV3_ADAPTER(unused_popup_sprite_10_destroy, civ3::ui::unused_popup_sprite_10_destroy);
uint32_t civ3::ui::unused_popup_sprite_11_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[11]); }
CIV3_ADAPTER(unused_popup_sprite_11_destroy, civ3::ui::unused_popup_sprite_11_destroy);
uint32_t civ3::ui::unused_popup_sprite_12_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[12]); }
CIV3_ADAPTER(unused_popup_sprite_12_destroy, civ3::ui::unused_popup_sprite_12_destroy);
uint32_t civ3::ui::unused_popup_sprite_13_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[13]); }
CIV3_ADAPTER(unused_popup_sprite_13_destroy, civ3::ui::unused_popup_sprite_13_destroy);
uint32_t civ3::ui::unused_popup_sprite_14_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[14]); }
CIV3_ADAPTER(unused_popup_sprite_14_destroy, civ3::ui::unused_popup_sprite_14_destroy);
uint32_t civ3::ui::unused_popup_sprite_15_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[15]); }
CIV3_ADAPTER(unused_popup_sprite_15_destroy, civ3::ui::unused_popup_sprite_15_destroy);
uint32_t civ3::ui::unused_popup_sprite_16_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[16]); }
CIV3_ADAPTER(unused_popup_sprite_16_destroy, civ3::ui::unused_popup_sprite_16_destroy);
uint32_t civ3::ui::unused_popup_sprite_17_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[17]); }
CIV3_ADAPTER(unused_popup_sprite_17_destroy, civ3::ui::unused_popup_sprite_17_destroy);
uint32_t civ3::ui::unused_popup_sprite_18_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[18]); }
CIV3_ADAPTER(unused_popup_sprite_18_destroy, civ3::ui::unused_popup_sprite_18_destroy);
uint32_t civ3::ui::unused_popup_sprite_19_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[19]); }
CIV3_ADAPTER(unused_popup_sprite_19_destroy, civ3::ui::unused_popup_sprite_19_destroy);
uint32_t civ3::ui::unused_popup_sprite_20_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[20]); }
CIV3_ADAPTER(unused_popup_sprite_20_destroy, civ3::ui::unused_popup_sprite_20_destroy);
uint32_t civ3::ui::unused_popup_sprite_21_destroy(rc::Cpu& c) { return destroy_sprite(c, unused_popup_sprites(c)[21]); }
CIV3_ADAPTER(unused_popup_sprite_21_destroy, civ3::ui::unused_popup_sprite_21_destroy);

// The scenario screen's art: the frame of its list (Art\Scenario Mgmt's
// SCENARIO POP UP.PCX), its background and art\file.pcx's icons, and its
// three lists of files.
uint32_t civ3::ui::scenario_pane_middle_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::surface_construct, &civ3::ui::scenario_pane_middle_destroy>(c, static_scenario_pane_middle(c));
}
CIV3_ADAPTER(scenario_pane_middle_initialize, civ3::ui::scenario_pane_middle_initialize);
uint32_t civ3::ui::scenario_pane_middle_destroy(rc::Cpu& c) {
	if (!first_time(scenario_statics_destroyed(c), 0x01)) return civ3::previous_result(c);
	civ3::direct<civ3::engine::surface_destruct>(c, static_scenario_pane_middle(c));
	return civ3::previous_result(c);
}
CIV3_ADAPTER(scenario_pane_middle_destroy, civ3::ui::scenario_pane_middle_destroy);
uint32_t civ3::ui::scenario_background_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_background_destroy>(c, static_scenario_background(c));
}
CIV3_ADAPTER(scenario_background_initialize, civ3::ui::scenario_background_initialize);
uint32_t civ3::ui::scenario_background_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x02, static_scenario_background(c)); }
CIV3_ADAPTER(scenario_background_destroy, civ3::ui::scenario_background_destroy);
uint32_t civ3::ui::scenario_pane_bottom_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_bottom_destroy>(c, static_scenario_pane_bottom(c));
}
CIV3_ADAPTER(scenario_pane_bottom_initialize, civ3::ui::scenario_pane_bottom_initialize);
uint32_t civ3::ui::scenario_pane_bottom_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x04, static_scenario_pane_bottom(c)); }
CIV3_ADAPTER(scenario_pane_bottom_destroy, civ3::ui::scenario_pane_bottom_destroy);
uint32_t civ3::ui::scenario_pane_bottom_left_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_bottom_left_destroy>(c, static_scenario_pane_bottom_left(c));
}
CIV3_ADAPTER(scenario_pane_bottom_left_initialize, civ3::ui::scenario_pane_bottom_left_initialize);
uint32_t civ3::ui::scenario_pane_bottom_left_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x08, static_scenario_pane_bottom_left(c)); }
CIV3_ADAPTER(scenario_pane_bottom_left_destroy, civ3::ui::scenario_pane_bottom_left_destroy);
uint32_t civ3::ui::scenario_pane_bottom_right_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_bottom_right_destroy>(c, static_scenario_pane_bottom_right(c));
}
CIV3_ADAPTER(scenario_pane_bottom_right_initialize, civ3::ui::scenario_pane_bottom_right_initialize);
uint32_t civ3::ui::scenario_pane_bottom_right_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x10, static_scenario_pane_bottom_right(c)); }
CIV3_ADAPTER(scenario_pane_bottom_right_destroy, civ3::ui::scenario_pane_bottom_right_destroy);
uint32_t civ3::ui::scenario_pane_left_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_left_destroy>(c, static_scenario_pane_left(c));
}
CIV3_ADAPTER(scenario_pane_left_initialize, civ3::ui::scenario_pane_left_initialize);
uint32_t civ3::ui::scenario_pane_left_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x20, static_scenario_pane_left(c)); }
CIV3_ADAPTER(scenario_pane_left_destroy, civ3::ui::scenario_pane_left_destroy);
uint32_t civ3::ui::scenario_pane_right_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_right_destroy>(c, static_scenario_pane_right(c));
}
CIV3_ADAPTER(scenario_pane_right_initialize, civ3::ui::scenario_pane_right_initialize);
uint32_t civ3::ui::scenario_pane_right_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x40, static_scenario_pane_right(c)); }
CIV3_ADAPTER(scenario_pane_right_destroy, civ3::ui::scenario_pane_right_destroy);
uint32_t civ3::ui::scenario_pane_top_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_top_destroy>(c, static_scenario_pane_top(c));
}
CIV3_ADAPTER(scenario_pane_top_initialize, civ3::ui::scenario_pane_top_initialize);
uint32_t civ3::ui::scenario_pane_top_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed(c), 0x80, static_scenario_pane_top(c)); }
CIV3_ADAPTER(scenario_pane_top_destroy, civ3::ui::scenario_pane_top_destroy);
uint32_t civ3::ui::scenario_pane_top_left_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_top_left_destroy>(c, static_scenario_pane_top_left(c));
}
CIV3_ADAPTER(scenario_pane_top_left_initialize, civ3::ui::scenario_pane_top_left_initialize);
uint32_t civ3::ui::scenario_pane_top_left_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed_2(c), 0x01, static_scenario_pane_top_left(c)); }
CIV3_ADAPTER(scenario_pane_top_left_destroy, civ3::ui::scenario_pane_top_left_destroy);
uint32_t civ3::ui::scenario_pane_top_right_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_top_right_destroy>(c, static_scenario_pane_top_right(c));
}
CIV3_ADAPTER(scenario_pane_top_right_initialize, civ3::ui::scenario_pane_top_right_initialize);
uint32_t civ3::ui::scenario_pane_top_right_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed_2(c), 0x02, static_scenario_pane_top_right(c)); }
CIV3_ADAPTER(scenario_pane_top_right_destroy, civ3::ui::scenario_pane_top_right_destroy);
uint32_t civ3::ui::scenario_icon_bic_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_icon_bic_destroy>(c, static_scenario_icon_bic(c));
}
CIV3_ADAPTER(scenario_icon_bic_initialize, civ3::ui::scenario_icon_bic_initialize);
uint32_t civ3::ui::scenario_icon_bic_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed_2(c), 0x04, static_scenario_icon_bic(c)); }
CIV3_ADAPTER(scenario_icon_bic_destroy, civ3::ui::scenario_icon_bic_destroy);
uint32_t civ3::ui::scenario_icon_bix_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_icon_bix_destroy>(c, static_scenario_icon_bix(c));
}
CIV3_ADAPTER(scenario_icon_bix_initialize, civ3::ui::scenario_icon_bix_initialize);
uint32_t civ3::ui::scenario_icon_bix_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed_2(c), 0x08, static_scenario_icon_bix(c)); }
CIV3_ADAPTER(scenario_icon_bix_destroy, civ3::ui::scenario_icon_bix_destroy);
uint32_t civ3::ui::scenario_icon_file_initialize(rc::Cpu& c) {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_icon_file_destroy>(c, static_scenario_icon_file(c));
}
CIV3_ADAPTER(scenario_icon_file_initialize, civ3::ui::scenario_icon_file_initialize);
uint32_t civ3::ui::scenario_icon_file_destroy(rc::Cpu& c) { return destroy_guarded_sprite(c, scenario_statics_destroyed_2(c), 0x10, static_scenario_icon_file(c)); }
CIV3_ADAPTER(scenario_icon_file_destroy, civ3::ui::scenario_icon_file_destroy);
// The lists, complete objects.
uint32_t civ3::ui::scenario_list_bic_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::name_list_construct>(c, static_scenario_list_bic(c), 1);
	return at_exit<&civ3::ui::scenario_list_bic_destroy>(c);
}
CIV3_ADAPTER(scenario_list_bic_initialize, civ3::ui::scenario_list_bic_initialize);
uint32_t civ3::ui::scenario_list_bic_destroy(rc::Cpu& c) { return destroy_guarded_list(c, scenario_statics_destroyed_2(c), 0x20, static_scenario_list_bic(c)); }
CIV3_ADAPTER(scenario_list_bic_destroy, civ3::ui::scenario_list_bic_destroy);
uint32_t civ3::ui::scenario_list_bix_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::name_list_construct>(c, static_scenario_list_bix(c), 1);
	return at_exit<&civ3::ui::scenario_list_bix_destroy>(c);
}
CIV3_ADAPTER(scenario_list_bix_initialize, civ3::ui::scenario_list_bix_initialize);
uint32_t civ3::ui::scenario_list_bix_destroy(rc::Cpu& c) { return destroy_guarded_list(c, scenario_lists_destroyed(c), 0x01, static_scenario_list_bix(c)); }
CIV3_ADAPTER(scenario_list_bix_destroy, civ3::ui::scenario_list_bix_destroy);
uint32_t civ3::ui::scenario_list_biq_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::name_list_construct>(c, static_scenario_list_biq(c), 1);
	return at_exit<&civ3::ui::scenario_list_biq_destroy>(c);
}
CIV3_ADAPTER(scenario_list_biq_initialize, civ3::ui::scenario_list_biq_initialize);
uint32_t civ3::ui::scenario_list_biq_destroy(rc::Cpu& c) { return destroy_guarded_list(c, scenario_lists_destroyed(c), 0x02, static_scenario_list_biq(c)); }
CIV3_ADAPTER(scenario_list_biq_destroy, civ3::ui::scenario_list_biq_destroy);

// The main screen's right-click menu, a context menu of a class of its own
// whose fields after the context menu's are its scroll by pages
// (right_click_menu_scroll, context_menu_split's): cleared, with its
// direction 1, as a click resets it but for its flag at 0x18
// (main_screen.cpp's reset_menu_scroll).
// Its destructor (0x004d7a70), the context menu's (a tail jump).
void civ3::ui::right_click_menu_destruct(rc::Cpu& c, civ3::ContextMenu menu) {
	civ3::direct<civ3::ui::context_menu_destruct>(c, menu);
}
CIV3_ADAPTER(right_click_menu_destruct, civ3::ui::right_click_menu_destruct);

civ3::ui::RightClickMenu civ3::ui::right_click_menu_construct(rc::Cpu& c, const RightClickMenu self) {
	const ContextMenu menu = self.menu();
	civ3::direct<civ3::ui::context_menu_construct>(c, menu);
	menu.form().window().vtable() = CIV3_VTABLE(right_click_menu_vtable).addr;
	self.first_visible() = 0;
	self.last() = 0;
	self.first() = 0;
	self.page_size() = 0;
	self.split() = 0;
	menu.form().surface().vtable() = CIV3_VTABLE(right_click_menu_part_vtable).addr;
	self.direction() = 1;
	return self;
}
CIV3_ADAPTER(right_click_menu_construct, civ3::ui::right_click_menu_construct);
uint32_t civ3::ui::right_click_menu_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::right_click_menu_construct, &civ3::ui::right_click_menu_destroy>(c, static_right_click_menu(c));
}
CIV3_ADAPTER(right_click_menu_initialize, civ3::ui::right_click_menu_initialize);
uint32_t civ3::ui::right_click_menu_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::right_click_menu_destruct>(c, civ3::the_right_click_menu(c));
	return civ3::previous_result(c);
}
CIV3_ADAPTER(right_click_menu_destroy, civ3::ui::right_click_menu_destroy);

// The notice popup (notice_popup): a game popup with a timer that closes it
// and a byte of flags.
civ3::NoticePopup civ3::ui::notice_popup_construct(rc::Cpu& c, const NoticePopup self) {
	const GamePopup popup = self.popup();
	civ3::ui::construct_game_popup(c, 0, popup);
	civ3::direct<civ3::engine::timer_construct>(c, self.timer());
	const Form form = popup.popup().form();
	form.window().vtable() = CIV3_VTABLE(notice_popup_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(notice_popup_part_vtable).addr;
	self.flags() = 0;
	return self;
}
CIV3_ADAPTER(notice_popup_construct, civ3::ui::notice_popup_construct);
uint32_t civ3::ui::notice_popup_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::notice_popup_construct, &civ3::ui::notice_popup_destroy>(c, static_notice_popup(c));
}
CIV3_ADAPTER(notice_popup_initialize, civ3::ui::notice_popup_initialize);

// The history book (civ3/include/civ3/ui/history_book.h), a game popup
// with its historians and titles (each a text and whether a book used it),
// its ranks' texts, its picture, its year and its two files as last read,
// all clear.
civ3::HistoryBookEntry civ3::ui::history_book_entry_construct(rc::Cpu&, HistoryBookEntry entry) {
	entry.text() = nullptr;
	entry.used() = 0;
	return entry;
}
CIV3_ADAPTER(history_book_entry_construct, civ3::ui::history_book_entry_construct);
civ3::HistoryBook civ3::ui::history_book_construct(rc::Cpu& c, const civ3::HistoryBook book) {
	const civ3::GamePopup popup = book.popup();
	civ3::ui::construct_game_popup(c, 0, popup);
	constexpr uint32_t entry_size = sizeof(civ3::HistoryBookEntryLayout);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(book.historians().addr), entry_size,
	                                                        civ3::HistoryBook::historian_count,
	                                                        code_of<&history_book_entry_construct>().addr,
	                                                        code_of<&civ3::ui::history_book_entry_destruct>().addr);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(book.titles().addr), entry_size,
	                                                        civ3::HistoryBook::title_count,
	                                                        code_of<&history_book_entry_construct>().addr,
	                                                        code_of<&civ3::ui::history_book_entry_destruct>().addr);
	civ3::direct<civ3::engine::sprite_construct>(c, book.picture());
	const civ3::Form form = popup.popup().form();
	form.window().vtable() = CIV3_VTABLE(history_book_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(history_book_part_vtable).addr;
	civ3::Bytes(c, book.ranks().addr).fill(0, civ3::HistoryBook::rank_count * sizeof(uint32_t));
	book.started() = 0;
	book.year() = 0;
	book.picture_path().bytes()[0] = 0;
	book.text_path().bytes()[0] = 0;
	return book;
}
CIV3_ADAPTER(history_book_construct, civ3::ui::history_book_construct);
// An entry's destructor (0x0053f3e0): its block freed, and its byte
// cleared, where it has one.
void civ3::ui::history_book_entry_destruct(rc::Cpu& c, const civ3::HistoryBookEntry entry) {
	if (const uint32_t block = entry.text().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(block));
		entry.text() = nullptr;
		entry.used() = 0;
	}
	return;
}
CIV3_ADAPTER(history_book_entry_destruct, civ3::ui::history_book_entry_destruct);
// Its destructor (0x0053e200): its vtables; the historians', titles' and
// ranks' texts freed, its two files' names cleared; its sprite, its two
// lists of entries (their destructor, from the last), then the game
// popup's, inlined as popup_destruct inlines its members.
void civ3::ui::history_book_destruct(rc::Cpu& c, const civ3::HistoryBook book) {
	const civ3::Form form = book.popup().popup().form();
	form.window().vtable() = CIV3_VTABLE(history_book_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(history_book_part_vtable).addr;
	const auto free_text = [&](const auto& text) {
		if (const uint32_t block = text.get()) {
			civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(block));
			text.set(0);
		}
	};
	constexpr uint32_t entry_size = sizeof(civ3::HistoryBookEntryLayout);
	for (uint32_t i = 0; i < HistoryBook::historian_count; ++i) free_text(book.historians()[i].text());
	for (uint32_t i = 0; i < HistoryBook::title_count; ++i) free_text(book.titles()[i].text());
	for (uint32_t i = 0; i < HistoryBook::rank_count; ++i) free_text(book.ranks()[i]);
	book.picture_path().bytes()[0] = 0;
	book.text_path().bytes()[0] = 0;
	book.picture().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, book.picture());
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(book.titles().addr), entry_size,
	                                                       civ3::HistoryBook::title_count,
	                                                       code_of<&civ3::ui::history_book_entry_destruct>().addr);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(book.historians().addr), entry_size,
	                                                       civ3::HistoryBook::historian_count,
	                                                       code_of<&civ3::ui::history_book_entry_destruct>().addr);
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(c, 0, book.popup());
	return;
}
CIV3_ADAPTER(history_book_destruct, civ3::ui::history_book_destruct);
// Its deleting destructor (0x0053e1e0), and its surface part's thunk
// (0x0053f400, 0x274 into it).
civ3::HistoryBook civ3::ui::history_book_delete(rc::Cpu& c, HistoryBook self, uint32_t flags) {
	civ3::direct<civ3::ui::history_book_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.addr);
	return self;
}
CIV3_ADAPTER(history_book_delete, civ3::ui::history_book_delete);
civ3::HistoryBook civ3::ui::history_book_surface_delete(rc::Cpu& c, civ3::Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::history_book_delete>(c, HistoryBook(c, civ3::Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(history_book_surface_delete, civ3::ui::history_book_surface_delete);
uint32_t civ3::ui::history_book_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::history_book_construct, &civ3::ui::history_book_destroy>(c, static_history_book(c));
}
CIV3_ADAPTER(history_book_initialize, civ3::ui::history_book_initialize);
uint32_t civ3::ui::history_book_destroy(rc::Cpu& c) { return (civ3::direct<civ3::ui::history_book_destruct>(c,
	static_history_book(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(history_book_destroy, civ3::ui::history_book_destroy);

// The Hall of Fame's form: its sprites, its button, its two lists of high
// scores, empty, and its scroll bar.
civ3::HallOfFame civ3::ui::hall_of_fame_construct(rc::Cpu& c, const civ3::HallOfFame hof) {
	civ3::direct<civ3::engine::form_construct>(c, hof.form());
	for (const Sprite s : {hof.background(), hof.unused_1e00(), hof.unused_1e2c()})
		civ3::direct<civ3::engine::sprite_construct>(c, s);
	civ3::direct<civ3::ui::button_construct>(c, hof.button());
	for (const civ3::HighScoreList list : {hof.scores(), hof.shown()}) {
		list.vtable() = CIV3_VTABLE(high_score_list_vtable);
		list.first().set(0);
		list.cursor().set(0);
	}
	civ3::direct<civ3::ui::scroll_bar_construct>(c, civ3::ScrollBar(c, hof.scroll_bar().addr));
	hof.form().window().vtable() = CIV3_VTABLE(hall_of_fame_vtable).addr;
	hof.form().surface().vtable() = CIV3_VTABLE(hall_of_fame_part_vtable).addr;
	return hof;
}
CIV3_ADAPTER(hall_of_fame_construct, civ3::ui::hall_of_fame_construct);
uint32_t civ3::ui::hall_of_fame_destruct(rc::Cpu& c, const civ3::HallOfFame hof) {
	hof.form().window().vtable() = CIV3_VTABLE(hall_of_fame_vtable).addr;
	hof.form().surface().vtable() = CIV3_VTABLE(hall_of_fame_part_vtable).addr;
	// The scroll bar's destructor, inlined with its buttons'.
	const civ3::ScrollBar bar = hof.scroll_bar();
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable).addr;
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable).addr;
	civ3::direct<civ3::ui::scroll_bar_reset>(c, civ3::ScrollBar(c, bar.addr));
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, bar.last());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, bar.first());
	civ3::direct<civ3::engine::form_destruct>(c, bar.form());
	// The lists' scores deleted, the later list's first.
	for (const civ3::HighScoreList list : {hof.shown(), hof.scores()}) {
		list.vtable() = CIV3_VTABLE(high_score_list_vtable);
		list.cursor().set(list.first().get());
		while (list.cursor().get()) {
			list.cursor().set(list.cursor()->next());
			if (list.first()) list.first()->delete_instance(c, 1);
			list.first().set(list.cursor().get());
		}
	}
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, hof.button());
	for (const Sprite s : {hof.unused_1e2c(), hof.unused_1e00(), hof.background()}) destruct_sprite(c, s);
	return civ3::direct<civ3::engine::form_destruct>(c, hof.form());
}
CIV3_ADAPTER(hall_of_fame_destruct, civ3::ui::hall_of_fame_destruct);
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's, which `this` 0x274 into the form is.
civ3::HallOfFame civ3::ui::hall_of_fame_delete(rc::Cpu& c, HallOfFame self, uint32_t flags) {
	civ3::direct<civ3::ui::hall_of_fame_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.addr);
	return self;
}
CIV3_ADAPTER(hall_of_fame_delete, civ3::ui::hall_of_fame_delete);
civ3::HallOfFame civ3::ui::hall_of_fame_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::hall_of_fame_delete>(c, HallOfFame(c, civ3::Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(hall_of_fame_delete_from_surface, civ3::ui::hall_of_fame_delete_from_surface);
uint32_t civ3::ui::hall_of_fame_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::hall_of_fame_construct, &civ3::ui::hall_of_fame_destroy>(c, static_hall_of_fame(c));
}
CIV3_ADAPTER(hall_of_fame_initialize, civ3::ui::hall_of_fame_initialize);
uint32_t civ3::ui::hall_of_fame_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::hall_of_fame_destruct>(c,
	static_hall_of_fame(c)); }
CIV3_ADAPTER(hall_of_fame_destroy, civ3::ui::hall_of_fame_destroy);

// The diplomacy screen's form (civ3/ui/diplomacy_form.cpp has its
// constructor).
uint32_t civ3::ui::diplomacy_form_initialize(rc::Cpu& c) {
	return construct_static<&civ3::ui::diplomacy_form_construct, &civ3::ui::diplomacy_form_destroy>(c, civ3::the_diplomacy_form(c));
}
CIV3_ADAPTER(diplomacy_form_initialize, civ3::ui::diplomacy_form_initialize);
uint32_t civ3::ui::diplomacy_form_destroy(rc::Cpu& c) { return civ3::direct<civ3::ui::diplomacy_form_destruct>(c, civ3::the_diplomacy_form(c)); }
CIV3_ADAPTER(diplomacy_form_destroy, civ3::ui::diplomacy_form_destroy);

// The forms that only these globals are of: their constructors, their
// scalar deleting destructors (slot 0 of the window's vtable) and the same
// from their surface part's (slot 0xc), which `this` 0x274 into the form
// is.
namespace {
template <auto Destruct, class Object>
Object delete_with(rc::Cpu& c, Object self, uint32_t flags) {
	civ3::direct<Destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.addr);
	return self;
}
void set_vtables(civ3::Form form, civ3::Vtable window, civ3::Vtable part) {
	form.window().vtable() = window.addr;
	form.surface().vtable() = part.addr;
}
} // namespace

// A form with a sprite (0x580) that nothing else uses.
civ3::ui::UnusedForm civ3::ui::unused_form_construct(rc::Cpu& c, const UnusedForm self) {
	civ3::direct<civ3::engine::form_construct>(c, self.form());
	civ3::direct<civ3::engine::sprite_construct>(c, self.sprite());
	set_vtables(self.form(), CIV3_VTABLE(unused_form_vtable), CIV3_VTABLE(unused_form_part_vtable));
	return self;
}
CIV3_ADAPTER(unused_form_construct, civ3::ui::unused_form_construct);
// Its draw (slot 0x58): the form cleared to its surface's colour key, or
// 0xff without a surface, then the advisors' draw.
uint32_t civ3::ui::unused_form_draw(rc::Cpu& c, const UnusedForm self) {
	const civ3::JglSurface surface = civ3::drawing_surface(c, self.form().surface());
	civ3::direct<civ3::engine::form_clear>(c, self.form(), surface ? surface.colour_key(c) : 0xffu);
	civ3::direct<civ3::ui::advisor_draw>(c, civ3::Advisor(c, self.addr));
	return civ3::previous_result(c);
}
CIV3_ADAPTER(unused_form_draw, civ3::ui::unused_form_draw);
// Its destructor (0x0052bcf0): its vtables, its sprite's, then its form's.
uint32_t civ3::ui::unused_form_destruct(rc::Cpu& c, const UnusedForm self) {
	set_vtables(self.form(), CIV3_VTABLE(unused_form_vtable), CIV3_VTABLE(unused_form_part_vtable));
	destruct_sprite(c, self.sprite());
	return civ3::direct<civ3::engine::form_destruct>(c, self.form());
}
CIV3_ADAPTER(unused_form_destruct, civ3::ui::unused_form_destruct);
civ3::ui::UnusedForm civ3::ui::unused_form_delete(rc::Cpu& c, UnusedForm self, uint32_t flags) { return delete_with<&civ3::ui::unused_form_destruct>(c, self, flags); }
CIV3_ADAPTER(unused_form_delete, civ3::ui::unused_form_delete);
civ3::ui::UnusedForm civ3::ui::unused_form_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::unused_form_delete>(c, UnusedForm(c, civ3::Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(unused_form_delete_from_surface, civ3::ui::unused_form_delete_from_surface);

// The tile's info box: a form with its sprite (0x574) and its button
// (0x5a0).
civ3::ui::TileInfo civ3::ui::tile_info_construct(rc::Cpu& c, const TileInfo self) {
	civ3::direct<civ3::engine::form_construct>(c, self.form());
	civ3::direct<civ3::engine::sprite_construct>(c, self.sprite());
	civ3::direct<civ3::ui::button_construct>(c, self.button());
	set_vtables(self.form(), CIV3_VTABLE(tile_info_vtable), CIV3_VTABLE(tile_info_part_vtable));
	return self;
}
CIV3_ADAPTER(tile_info_construct, civ3::ui::tile_info_construct);
// Its destructor (0x005aa780): its vtables, its button (its destructor
// inlined), its sprite, then its form.
uint32_t civ3::ui::tile_info_destruct(rc::Cpu& c, const TileInfo self) {
	set_vtables(self.form(), CIV3_VTABLE(tile_info_vtable), CIV3_VTABLE(tile_info_part_vtable));
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, self.button());
	destruct_sprite(c, self.sprite());
	return civ3::direct<civ3::engine::form_destruct>(c, self.form());
}
CIV3_ADAPTER(tile_info_destruct, civ3::ui::tile_info_destruct);

civ3::ui::TileInfo civ3::ui::tile_info_delete(rc::Cpu& c, TileInfo self, uint32_t flags) { return delete_with<&civ3::ui::tile_info_destruct>(c, self, flags); }
CIV3_ADAPTER(tile_info_delete, civ3::ui::tile_info_delete);
civ3::ui::TileInfo civ3::ui::tile_info_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::tile_info_delete>(c, TileInfo(c, civ3::Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(tile_info_delete_from_surface, civ3::ui::tile_info_delete_from_surface);
// Its click (slots 0x78 and 0x84), command (slot 0xd4) and key-down (slot 0x8c)
// handlers: a click or Return/Escape sends command 0xa, which resets the form.
void civ3::ui::tile_info_click(rc::Cpu& c, TileInfo self, int32_t, int32_t) {
	self.form().window().invoke_button(c, 0xa);
}
CIV3_ADAPTER(tile_info_click, civ3::ui::tile_info_click);
uint32_t civ3::ui::tile_info_command(rc::Cpu& c, TileInfo self, int32_t command) {
	if (command == 0xa) civ3::direct<civ3::engine::form_reset>(c, self.form());
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tile_info_command, civ3::ui::tile_info_command);
uint32_t civ3::ui::tile_info_key_down(rc::Cpu& c, TileInfo self, uint32_t, uint32_t key) {
	if (key == 0xd || key == 0x1b) self.form().window().invoke_button(c, 0xa);
	return 1;
}
CIV3_ADAPTER(tile_info_key_down, civ3::ui::tile_info_key_down);

// The wonder's movie: a form with three sprites (0x57c), choices (a radio
// list, 0x714), two buttons (0xdb0 and 0x1484) and the movie's rectangle
// (0x1b5c: left, top, right, bottom).
civ3::ui::WonderMovie civ3::ui::wonder_movie_construct(rc::Cpu& c, const WonderMovie self) {
	civ3::direct<civ3::engine::form_construct>(c, self.form());
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.sprites().addr), Sprite::size,
	                                                        decltype(self.sprites())::count,
	                                                        code_of<&civ3::engine::sprite_construct>().addr,
	                                                        code_of<&civ3::engine::sprite_destruct>().addr);
	civ3::direct<civ3::ui::radio_list_construct>(c, self.choices(), 1);
	civ3::direct<civ3::ui::button_construct>(c, self.first());
	civ3::direct<civ3::ui::button_construct>(c, self.second());
	set_vtables(self.form(), CIV3_VTABLE(wonder_movie_vtable), CIV3_VTABLE(wonder_movie_part_vtable));
	const civ3::UiRect rect = self.rectangle();
	rect.left() = 0x15f;
	rect.top() = 0x6d;
	rect.right() = 0x29f;
	rect.bottom() = 0x1ad;
	return self;
}
CIV3_ADAPTER(wonder_movie_construct, civ3::ui::wonder_movie_construct);
// Its destructor (0x005cfec0): its vtables, its buttons (their destructors
// inlined, the last first), its choices' (the radio list's own, its list
// part's and its form's), its sprites, then its form.
uint32_t civ3::ui::wonder_movie_destruct(rc::Cpu& c, const WonderMovie self) {
	set_vtables(self.form(), CIV3_VTABLE(wonder_movie_vtable), CIV3_VTABLE(wonder_movie_part_vtable));
	for (const civ3::Button button : {self.second(), self.first()})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, button);
	const civ3::RadioList choices = self.choices();
	civ3::ui::radio_list_destruct(c, choices.complete_form());
	civ3::direct<civ3::ui::list_part_destruct>(c, choices.complete_list());
	civ3::direct<civ3::engine::form_destruct>(c, choices.complete_form());
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.sprites().addr), Sprite::size,
	                                                       decltype(self.sprites())::count,
	                                                       code_of<&civ3::engine::sprite_destruct>().addr);
	return civ3::direct<civ3::engine::form_destruct>(c, self.form());
}
CIV3_ADAPTER(wonder_movie_destruct, civ3::ui::wonder_movie_destruct);
civ3::ui::WonderMovie civ3::ui::wonder_movie_delete(rc::Cpu& c, WonderMovie self, uint32_t flags) { return delete_with<&civ3::ui::wonder_movie_destruct>(c, self, flags); }
CIV3_ADAPTER(wonder_movie_delete, civ3::ui::wonder_movie_delete);
civ3::ui::WonderMovie civ3::ui::wonder_movie_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::wonder_movie_delete>(c, WonderMovie(c, civ3::Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(wonder_movie_delete_from_surface, civ3::ui::wonder_movie_delete_from_surface);

// The tutorial: a DataIO whose block is its byte `on`, a byte after it and
// 0x58 bytes of flags (0x1c to 0x77), 0x58 bytes more (0x78), its popup
// (0xd0) with a form (0x2208) and a byte (0x2204), and four dwords at
// 0x2784; all clear, its FOURCC "TUTR".
civ3::Tutorial civ3::ui::tutorial_construct(rc::Cpu& c, const Tutorial self) {
	const DataIO io = self.io();
	civ3::direct<civ3::engine::dataio_construct>(c, io);
	const GamePopup popup = self.lesson_popup();
	civ3::direct<civ3::ui::popup_construct>(c, popup.popup());
	civ3::direct<civ3::engine::form_construct>(c, popup.head());
	popup.with_advisor() = 0;
	set_vtables(popup.popup().form(), CIV3_VTABLE(tutorial_popup_vtable), CIV3_VTABLE(tutorial_popup_part_vtable));
	io.vtable() = CIV3_VTABLE(tutorial_vtable).addr;
	self.on() = 0;
	self.city_lessons_given() = 0;
	civ3::Bytes(c, self.given().addr).fill(0, sizeof(Tutorial::Layout::given));
	// The original has one clear spanning the lesson state and the three highlight flags.
	civ3::Bytes(c, self.lesson_state().addr).fill(0, sizeof(Tutorial::Layout::lesson_state) + sizeof(Tutorial::Layout::showing));
	civ3::Bytes(c, self.texts().addr).fill(0, sizeof(Tutorial::Layout::texts));
	io.fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_tutr.get()), true);
	io.set_block(c, self, CIV3_SAVED(civ3::Tutorial, on, given));
	return self;
}
CIV3_ADAPTER(tutorial_construct, civ3::ui::tutorial_construct);
// Its destructor (0x005b08d0): its vtable; its four dwords' blocks freed
// where its byte `on` is set, which it clears; its popup's destructor (the
// game popup's, inlined as popup_destruct inlines its members), then its
// DataIO's.
uint32_t civ3::ui::tutorial_destruct(rc::Cpu& c, const Tutorial self) {
	self.io().vtable() = CIV3_VTABLE(tutorial_vtable).addr;
	if (self.on()) {
		for (uint32_t k = 0; k < decltype(self.texts())::count; ++k) {
			civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.texts()[k].get()));
			self.texts()[k] = 0;
		}
		self.on() = 0;
	}
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(c, 0, self.lesson_popup());
	civ3::direct<civ3::engine::dataio_destruct>(c, self.io());
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tutorial_destruct, civ3::ui::tutorial_destruct);
civ3::Tutorial civ3::ui::tutorial_delete(rc::Cpu& c, Tutorial self, uint32_t flags) { return delete_with<&tutorial_destruct>(c, self, flags); }
CIV3_ADAPTER(tutorial_delete, civ3::ui::tutorial_delete);
// The tutorial's popup's destructor and deleting destructor (its vtable's
// slot 0): its form at 0x2138, then the popup's own destructor, which the
// original inlines.
uint32_t civ3::ui::tutorial_popup_destruct(rc::Cpu& c, const GamePopup self) {
	constexpr uint32_t depth = 0x14;
	const Popup popup = self.popup();
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, self.head());
	set_vtables(popup.form(), CIV3_VTABLE(popup_base_vtable), CIV3_VTABLE(popup_part_base_vtable));
	civ3::direct_at<civ3::ui::popup_reset>(c, depth, popup);
	civ3::direct_at<civ3::ui::table_destruct>(c, depth, popup.table());
	const PopupChoicesStorage choices = popup.choices_storage();
	const Form choices_form = choices.form();
	civ3::direct_at<civ3::ui::popup_choices_destruct_members>(c, depth, choices_form);
	civ3::direct_at<civ3::ui::list_part_destruct>(c, depth, choices.part());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, choices_form);
	for (const NameList list : {popup.texts(), popup.script_button_labels()}) {
		list.vtable() = CIV3_VTABLE(name_list_vtable).addr;
		Bytes(c, list.vbtable().addr).at<vptr>(0).virtual_base<VptrField>(1) = CIV3_VTABLE(name_list_vbase_vtable);
		civ3::direct_at<civ3::ui::name_list_clear>(c, depth, list);
		list.index() = 0;
		civ3::direct_at<civ3::ui::name_list_virtual_base_destruct>(c, depth, list.base_entry());
		list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
		civ3::object_arena(c).set(list.base_arena());
	}
	const Sprite sprite = popup.picture_sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, sprite);
	for (const Button button : {popup.cancel_button(), popup.ok_button()}) {
		set_vtables(button.control().form(), CIV3_VTABLE(button_vtable), CIV3_VTABLE(button_part_vtable));
		civ3::direct_at<civ3::engine::button_destruct_members>(c, depth, button);
		civ3::direct_at<civ3::ui::button_base_destruct>(c, depth, button.control());
	}
	civ3::direct_at<civ3::engine::arena_destruct>(c, depth, popup.choices_arena());
	return civ3::direct_at<civ3::engine::form_destruct>(c, depth, popup.form());
}
CIV3_ADAPTER(tutorial_popup_destruct, civ3::ui::tutorial_popup_destruct);
civ3::GamePopup civ3::ui::tutorial_popup_delete(rc::Cpu& c, GamePopup self, uint32_t flags) { return delete_with<&tutorial_popup_destruct>(c, self, flags); }
CIV3_ADAPTER(tutorial_popup_delete, civ3::ui::tutorial_popup_delete);
