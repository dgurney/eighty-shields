// The static constructors of the interface's global screens, forms, popups
// and their art, which the C runtime's table of initialisers (0x00680004)
// runs once before WinMain, and the destructors that they give atexit,
// which its exit calls on each walk of its callbacks, last registered first.
// Each constructs its global with its class's constructor; the classes'
// own constructors and destructors are written with their classes, or here
// for the classes that only these globals are of.
#include "platform/lifetime.h"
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
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_foreign.h"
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
CIV3_GLOBAL_ALIAS(right_click_menu_scroll, right_click_menu, static_right_click_menu().native().first_visible);
CIV3_GLOBAL(static_credits, credits, civ3::Credits);
CIV3_GLOBAL(static_culture_advisor, culture_advisor, civ3::Form);
CIV3_GLOBAL(static_demographics, demographics, civ3::Demographics);
CIV3_GLOBAL(static_domestic_advisor, domestic_advisor, civ3::Form);
CIV3_GLOBAL(static_era_splash, era_splash, civ3::EraSplash);
CIV3_GLOBAL(static_espionage_screen, espionage_screen, civ3::ui::EspionageState);
CIV3_GLOBAL_ALIAS(mp_espionage_pending, espionage_screen, static_espionage_screen().native().open);
CIV3_GLOBAL(static_foreign_advisor, foreign_advisor, civ3::ui::ForeignAdvisor);
CIV3_GLOBAL_ALIAS(faxx, foreign_advisor, static_foreign_advisor().native().record);
CIV3_GLOBAL(static_game_menu, game_menu, civ3::GamePopup);
CIV3_GLOBAL(static_military_advisor, military_advisor, civ3::ui::MilitaryAdvisor);
CIV3_GLOBAL(static_palace_view, palace_view, civ3::PalaceView);
CIV3_GLOBAL(static_replay_screen, replay_screen, civ3::ReplayScreen);
CIV3_GLOBAL(static_science_advisor, science_advisor, civ3::ScienceAdvisor);
CIV3_GLOBAL(static_trade_advisor, trade_advisor, civ3::TradeAdvisor);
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
uint32_t at_exit() {
	return platform::lifetime::on_exit(Destroy);
}

template <auto Construct, auto Destroy, class Object>
uint32_t construct_static(Object self) {
	Construct(self);
	return at_exit<Destroy>();
}

// A sprite's destructor, inlined: the sprite's own vtable put back over a
// derived one's, then its release.
void destruct_sprite(Sprite s) {
	s.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(s);
}
uint32_t destroy_sprite(Sprite sprite) {
	destruct_sprite(sprite);
	return 0u;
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
uint32_t destroy_guarded_sprite(civ3::Field<uint8_t> guard, uint8_t bit, Sprite sprite) {
	if (!first_time(guard, bit)) return 0u;
	destruct_sprite(sprite);
	return 0u;
}
// A name list's destructor, inlined: the destructor of its virtual base's
// arena part, which gives the object arena back.
civ3::Word destroy_guarded_list(civ3::Field<uint8_t> guard, uint8_t bit, civ3::NameList list) {
	if (!first_time(guard, bit)) return 0u;
	civ3::ui::arena_list_destruct(list.base_vtable().ptr());
	const civ3::gaddr<civ3::Arena> arena = list.base_arena();
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	civ3::object_arena().set(arena);
	return arena;
}

// One of the 22 sprites that nothing but their constructors and
// destructors use.

} // namespace

// The Civilopedia's form and the eight sprites of its books' covers.
uint32_t civ3::ui::civilopedia_initialize() {
	civ3::ui::civilopedia_construct(civ3::the_civilopedia());
	return at_exit<&civ3::ui::civilopedia_destroy>();
}
void civ3::ui::civilopedia_destroy() {
	civ3::ui::civilopedia_destruct(civ3::the_civilopedia());
	return;
}
uint32_t civ3::ui::civilopedia_covers_initialize() {
	civ3::crt::eh_vector_constructor_iterator(civilopedia_covers().ptr(), Sprite::size, 8, code_of<&civ3::engine::sprite_construct>(), code_of<&civ3::engine::sprite_destruct>());
	return at_exit<&civ3::ui::civilopedia_covers_destroy>();
}
uint32_t civ3::ui::civilopedia_covers_destroy() {
	civ3::crt::eh_vector_destructor_iterator(civilopedia_covers().ptr(), Sprite::size, 8, code_of<&civ3::engine::sprite_destruct>());
	return 0;
}
// The screens and forms, constructed by their classes' constructors.
uint32_t civ3::ui::advisors_initialize() {
	return construct_static<&civ3::ui::advisors_construct, &civ3::ui::advisors_destroy>(civ3::the_advisors());
}
void civ3::ui::advisors_destroy() { civ3::ui::advisors_destruct(civ3::the_advisors()); return; }
uint32_t civ3::ui::campaign_screen_initialize() {
	return construct_static<&civ3::hall_of_fame::screen_construct, &civ3::ui::campaign_screen_destroy>(static_campaign_screen());
}
uint32_t civ3::ui::main_screen_initialize() {
	return construct_static<&civ3::ui::main_screen_construct, &civ3::ui::main_screen_destroy>(civ3::the_main_screen());
}
uint32_t civ3::ui::menu_unit_items_initialize() {
	return construct_static<&civ3::ui::menu_unit_items_construct, &civ3::ui::menu_unit_items_destroy>(static_menu_unit_items());
}
uint32_t civ3::ui::credits_initialize() {
	return construct_static<&civ3::ui::credits_construct, &civ3::ui::credits_destroy>(static_credits());
}
uint32_t civ3::ui::culture_advisor_initialize() {
	return construct_static<&civ3::ui::culture_advisor_construct, &civ3::ui::culture_advisor_destroy>(static_culture_advisor());
}
uint32_t civ3::ui::demographics_initialize() {
	return construct_static<&civ3::ui::demographics_construct, &civ3::ui::demographics_destroy>(static_demographics());
}
uint32_t civ3::ui::domestic_advisor_initialize() {
	return construct_static<&civ3::ui::domestic_advisor_construct, &civ3::ui::domestic_advisor_destroy>(static_domestic_advisor());
}
uint32_t civ3::ui::era_splash_initialize() {
	return construct_static<&civ3::ui::era_splash_construct, &civ3::ui::era_splash_destroy>(static_era_splash());
}
uint32_t civ3::ui::espionage_screen_initialize() {
	return construct_static<&civ3::ui::espionage_screen_construct, &civ3::ui::espionage_screen_destroy>(static_espionage_screen());
}
uint32_t civ3::ui::unused_form_initialize() {
	return construct_static<&civ3::ui::unused_form_construct, &civ3::ui::unused_form_destroy>(static_unused_form());
}
uint32_t civ3::ui::foreign_advisor_initialize() {
	return construct_static<&civ3::ui::foreign_advisor_construct, &civ3::ui::foreign_advisor_destroy>(static_foreign_advisor());
}
uint32_t civ3::ui::game_menu_initialize() {
	return construct_static<&civ3::ui::game_menu_construct, &civ3::ui::game_menu_destroy>(static_game_menu());
}
uint32_t civ3::ui::military_advisor_initialize() {
	return construct_static<&civ3::ui::military_advisor_construct, &civ3::ui::military_advisor_destroy>(static_military_advisor());
}
uint32_t civ3::ui::palace_view_initialize() {
	return construct_static<&civ3::ui::palace_view_construct, &civ3::ui::palace_view_destroy>(static_palace_view());
}
uint32_t civ3::ui::replay_screen_initialize() {
	return construct_static<&civ3::ui::replay_screen_construct, &civ3::ui::replay_screen_destroy>(static_replay_screen());
}
uint32_t civ3::ui::science_advisor_initialize() {
	return construct_static<&civ3::ui::science_advisor_construct, &civ3::ui::science_advisor_destroy>(static_science_advisor());
}
uint32_t civ3::ui::spaceship_screen_initialize() {
	return construct_static<&civ3::ui::spaceship_screen_construct, &civ3::ui::spaceship_screen_destroy>(the_spaceship_screen());
}
uint32_t civ3::ui::tile_info_initialize() {
	return construct_static<&civ3::ui::tile_info_construct, &civ3::ui::tile_info_destroy>(static_tile_info());
}
uint32_t civ3::ui::trade_advisor_initialize() {
	return construct_static<&civ3::ui::trade_construct, &civ3::ui::trade_advisor_destroy>(static_trade_advisor());
}
uint32_t civ3::ui::tutorial_initialize() {
	return construct_static<&civ3::ui::tutorial_construct, &civ3::ui::tutorial_destroy>(the_tutorial());
}
uint32_t civ3::ui::wonder_movie_initialize() {
	return construct_static<&civ3::ui::wonder_movie_construct, &civ3::ui::wonder_movie_destroy>(static_wonder_movie());
}
uint32_t civ3::ui::wonders_screen_initialize() {
	return construct_static<&civ3::ui::wonders_screen_construct, &civ3::ui::wonders_screen_destroy>(the_wonders_screen());
}
// The credits' screen: its forms, buttons, sprite, surface and timer, the
// vtables of its window and surface, the stack and the dwords at 0x574
// clear, and its top at 0x54.
civ3::Credits civ3::ui::credits_construct(const civ3::Credits credits) {
	civ3::engine::form_construct(credits.form());
	civ3::ui::button_construct(credits.button_59c());
	civ3::engine::sprite_construct(credits.sprite_1498());
	civ3::engine::form_construct(credits.form_14c4());
	civ3::engine::surface_construct(credits.surface_1a3c());
	civ3::ui::button_construct(credits.button_1cf4());
	civ3::engine::timer_construct(civ3::cast<civ3::EngineTimer>(credits.timer()));
	credits.form().window().vtable() = CIV3_VTABLE(credits_vtable);
	credits.form().surface().vtable() = CIV3_VTABLE(credits_part_vtable);
	for (uint32_t i = 0; i < decltype(credits.stack())::count; ++i) credits.stack()[i] = 0;
	for (uint32_t i = 0; i < decltype(credits.sprites())::count; ++i) credits.sprites()[i] = 0;
	credits.count() = 0;
	credits.scrolled() = 0x54;
	return credits;
}
// The replay screen (static_replay_screen(c)): its form, its background
// sprite, its buttons' five arrays of three sprites, its progress bar's,
// its picker with the screen's picker vtable, its event list, Exit button,
// location check box and map view; its own vtables, the popup form and
// its popup not shown.
civ3::ReplayScreen civ3::ui::replay_screen_construct(const civ3::ReplayScreen screen) {
	civ3::engine::form_construct(screen.form());
	civ3::engine::sprite_construct(screen.background());
	for (uint32_t k = 0; k < 5; ++k)
		civ3::crt::eh_vector_constructor_iterator(screen.buttons()[3 * k].ptr(), Sprite::size, 3, code_of<&civ3::engine::sprite_construct>(), code_of<&civ3::engine::sprite_destruct>());
	civ3::engine::sprite_construct(screen.progress());
	civ3::ui::picker_construct(civ3::cast<civ3::Picker>(screen.picker()));
	screen.the_picker().vtable() = CIV3_VTABLE(replay_picker_vtable);
	civ3::ui::list_box_construct(screen.events(), 1);
	civ3::ui::button_construct(screen.exit());
	civ3::ui::check_box_construct(screen.locate(), 1u);
	civ3::ui::map_view_construct(screen.view());
	screen.form().window().vtable() = CIV3_VTABLE(replay_screen_vtable);
	screen.form().surface().vtable() = CIV3_VTABLE(replay_screen_part_vtable);
	screen.popup_form() = civ3::ui::get_popup_form().as<civ3::Window>();
	screen.popup_open() = 0;
	return screen;
}
// The victory status screen (globals::victory_status): its form, two sprites,
// its scroll bar and button, and its two pickers, each the picker's object
// with the screen's picker vtable; then its own vtables.
civ3::VictoryStatusPicker civ3::ui::victory_status_picker_construct(const VictoryStatusPicker self) {
	civ3::ui::picker_construct(self.picker());
	self.picker().vtable() = CIV3_VTABLE(victory_status_picker_vtable);
	return self;
}
civ3::VictoryStatus civ3::ui::victory_status_construct(const VictoryStatus self) {
	civ3::engine::form_construct(self.form());
	civ3::engine::sprite_construct(self.status_art());
	civ3::engine::sprite_construct(self.histograph_art());
	civ3::ui::scroll_bar_construct(self.scroll_bar());
	civ3::ui::button_construct(self.close_button());
	civ3::crt::eh_vector_constructor_iterator(self.pickers().ptr(), sizeof(VictoryStatusPicker::Layout), 2, code_of<&victory_status_picker_construct>(), code_of<&civ3::ui::picker_destruct_thunk>());
	self.form().window().vtable() = CIV3_VTABLE(victory_status_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(victory_status_part_vtable);
	return self;
}
// Their destroyers, each its class's destructor on its global.
uint32_t civ3::ui::campaign_screen_destroy() { return (civ3::hall_of_fame::screen_destruct(static_campaign_screen()), 0u); }
uint32_t civ3::ui::credits_destroy() { return civ3::ui::credits_destruct(static_credits()); }
uint32_t civ3::ui::espionage_screen_destroy() { return civ3::ui::espionage_screen_destruct(static_espionage_screen()); }
uint32_t civ3::ui::game_menu_destroy() { civ3::ui::game_menu_destruct(static_game_menu()); return 0u; }
uint32_t civ3::ui::replay_screen_destroy() { return (civ3::ui::replay_screen_destruct(static_replay_screen()), 0u); }
uint32_t civ3::ui::popup_form_destroy() { civ3::ui::game_popup_destruct(static_popup_form()); return 0u; }
uint32_t civ3::ui::notice_popup_destroy() { return (civ3::ui::notice_popup_destruct(static_notice_popup()), 0u); }
uint32_t civ3::ui::culture_advisor_destroy() { return (civ3::ui::culture_advisor_destruct(static_culture_advisor()), 0u); }
uint32_t civ3::ui::demographics_destroy() { return (civ3::ui::demographics_destruct(static_demographics()), 0u); }
uint32_t civ3::ui::domestic_advisor_destroy() { return (civ3::ui::domestic_advisor_destruct(static_domestic_advisor()), 0u); }
uint32_t civ3::ui::era_splash_destroy() { return civ3::ui::era_splash_destruct(static_era_splash()); }
uint32_t civ3::ui::unused_form_destroy() { return civ3::ui::unused_form_destruct(static_unused_form()); }
uint32_t civ3::ui::foreign_advisor_destroy() { civ3::ui::foreign_advisor_destruct(static_foreign_advisor()); return 0u; }
uint32_t civ3::ui::military_advisor_destroy() { return (civ3::ui::military_advisor_destruct(static_military_advisor()), 0u); }
uint32_t civ3::ui::science_advisor_destroy() { return (civ3::ui::science_advisor_destruct(static_science_advisor()), 0u); }
uint32_t civ3::ui::spaceship_screen_destroy() { return (civ3::ui::spaceship_screen_destruct(the_spaceship_screen()), 0u); }
uint32_t civ3::ui::tech_tree_static_destruct() { return (civ3::ui::tech_tree_destruct(static_tech_tree().as<TechTree>()), 0u); }
uint32_t civ3::ui::tile_info_destroy() { return civ3::ui::tile_info_destruct(static_tile_info()); }
uint32_t civ3::ui::trade_advisor_destroy() { return (civ3::ui::trade_destruct(static_trade_advisor().as<civ3::Form>()), 0u); }
uint32_t civ3::ui::tutorial_destroy() { return civ3::ui::tutorial_destruct(the_tutorial()); }
uint32_t civ3::ui::wonder_movie_destroy() { return civ3::ui::wonder_movie_destruct(static_wonder_movie()); }
uint32_t civ3::ui::wonders_screen_destroy() { return (civ3::ui::wonders_screen_destruct(the_wonders_screen()), 0u); }
// The game's popups.
uint32_t civ3::ui::popup_form_initialize() {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::ui::popup_form_destroy>(static_popup_form());
}
uint32_t civ3::ui::unused_game_popup_a_initialize() {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::ui::unused_game_popup_a_destroy>(static_unused_game_popup_a());
}
uint32_t civ3::ui::unused_game_popup_b_initialize() {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::ui::unused_game_popup_b_destroy>(static_unused_game_popup_b());
}
uint32_t civ3::ui::stealth_target_popup_initialize() {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::game::stealth_target_popup_destroy>(static_stealth_target_popup());
}
uint32_t civ3::ui::telepad_popup_initialize() {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::game::telepad_popup_destroy>(static_telepad_popup());
}
uint32_t civ3::ui::popup_initialize() {
	return construct_static<&civ3::ui::game_popup_construct, &civ3::game::popup_destroy>(static_popup());
}
// The 22 unused sprites, in the table's order, the last first.
uint32_t civ3::ui::unused_popup_sprite_21_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_21_destroy>(unused_popup_sprites()[21]);
}
uint32_t civ3::ui::unused_popup_sprite_20_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_20_destroy>(unused_popup_sprites()[20]);
}
uint32_t civ3::ui::unused_popup_sprite_19_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_19_destroy>(unused_popup_sprites()[19]);
}
uint32_t civ3::ui::unused_popup_sprite_18_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_18_destroy>(unused_popup_sprites()[18]);
}
uint32_t civ3::ui::unused_popup_sprite_17_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_17_destroy>(unused_popup_sprites()[17]);
}
uint32_t civ3::ui::unused_popup_sprite_16_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_16_destroy>(unused_popup_sprites()[16]);
}
uint32_t civ3::ui::unused_popup_sprite_15_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_15_destroy>(unused_popup_sprites()[15]);
}
uint32_t civ3::ui::unused_popup_sprite_14_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_14_destroy>(unused_popup_sprites()[14]);
}
uint32_t civ3::ui::unused_popup_sprite_13_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_13_destroy>(unused_popup_sprites()[13]);
}
uint32_t civ3::ui::unused_popup_sprite_12_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_12_destroy>(unused_popup_sprites()[12]);
}
uint32_t civ3::ui::unused_popup_sprite_11_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_11_destroy>(unused_popup_sprites()[11]);
}
uint32_t civ3::ui::unused_popup_sprite_10_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_10_destroy>(unused_popup_sprites()[10]);
}
uint32_t civ3::ui::unused_popup_sprite_9_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_9_destroy>(unused_popup_sprites()[9]);
}
uint32_t civ3::ui::unused_popup_sprite_8_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_8_destroy>(unused_popup_sprites()[8]);
}
uint32_t civ3::ui::unused_popup_sprite_7_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_7_destroy>(unused_popup_sprites()[7]);
}
uint32_t civ3::ui::unused_popup_sprite_6_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_6_destroy>(unused_popup_sprites()[6]);
}
uint32_t civ3::ui::unused_popup_sprite_5_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_5_destroy>(unused_popup_sprites()[5]);
}
uint32_t civ3::ui::unused_popup_sprite_4_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_4_destroy>(unused_popup_sprites()[4]);
}
uint32_t civ3::ui::unused_popup_sprite_3_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_3_destroy>(unused_popup_sprites()[3]);
}
uint32_t civ3::ui::unused_popup_sprite_2_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_2_destroy>(unused_popup_sprites()[2]);
}
uint32_t civ3::ui::unused_popup_sprite_1_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_1_destroy>(unused_popup_sprites()[1]);
}
uint32_t civ3::ui::unused_popup_sprite_0_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::unused_popup_sprite_0_destroy>(unused_popup_sprites()[0]);
}
uint32_t civ3::ui::unused_popup_sprite_0_destroy() { return destroy_sprite(unused_popup_sprites()[0]); }
uint32_t civ3::ui::unused_popup_sprite_1_destroy() { return destroy_sprite(unused_popup_sprites()[1]); }
uint32_t civ3::ui::unused_popup_sprite_2_destroy() { return destroy_sprite(unused_popup_sprites()[2]); }
uint32_t civ3::ui::unused_popup_sprite_3_destroy() { return destroy_sprite(unused_popup_sprites()[3]); }
uint32_t civ3::ui::unused_popup_sprite_4_destroy() { return destroy_sprite(unused_popup_sprites()[4]); }
uint32_t civ3::ui::unused_popup_sprite_5_destroy() { return destroy_sprite(unused_popup_sprites()[5]); }
uint32_t civ3::ui::unused_popup_sprite_6_destroy() { return destroy_sprite(unused_popup_sprites()[6]); }
uint32_t civ3::ui::unused_popup_sprite_7_destroy() { return destroy_sprite(unused_popup_sprites()[7]); }
uint32_t civ3::ui::unused_popup_sprite_8_destroy() { return destroy_sprite(unused_popup_sprites()[8]); }
uint32_t civ3::ui::unused_popup_sprite_9_destroy() { return destroy_sprite(unused_popup_sprites()[9]); }
uint32_t civ3::ui::unused_popup_sprite_10_destroy() { return destroy_sprite(unused_popup_sprites()[10]); }
uint32_t civ3::ui::unused_popup_sprite_11_destroy() { return destroy_sprite(unused_popup_sprites()[11]); }
uint32_t civ3::ui::unused_popup_sprite_12_destroy() { return destroy_sprite(unused_popup_sprites()[12]); }
uint32_t civ3::ui::unused_popup_sprite_13_destroy() { return destroy_sprite(unused_popup_sprites()[13]); }
uint32_t civ3::ui::unused_popup_sprite_14_destroy() { return destroy_sprite(unused_popup_sprites()[14]); }
uint32_t civ3::ui::unused_popup_sprite_15_destroy() { return destroy_sprite(unused_popup_sprites()[15]); }
uint32_t civ3::ui::unused_popup_sprite_16_destroy() { return destroy_sprite(unused_popup_sprites()[16]); }
uint32_t civ3::ui::unused_popup_sprite_17_destroy() { return destroy_sprite(unused_popup_sprites()[17]); }
uint32_t civ3::ui::unused_popup_sprite_18_destroy() { return destroy_sprite(unused_popup_sprites()[18]); }
uint32_t civ3::ui::unused_popup_sprite_19_destroy() { return destroy_sprite(unused_popup_sprites()[19]); }
uint32_t civ3::ui::unused_popup_sprite_20_destroy() { return destroy_sprite(unused_popup_sprites()[20]); }
uint32_t civ3::ui::unused_popup_sprite_21_destroy() { return destroy_sprite(unused_popup_sprites()[21]); }
// The scenario screen's art: the frame of its list (Art\Scenario Mgmt's
// SCENARIO POP UP.PCX), its background and art\file.pcx's icons, and its
// three lists of files.
uint32_t civ3::ui::scenario_pane_middle_initialize() {
	return construct_static<&civ3::engine::surface_construct, &civ3::ui::scenario_pane_middle_destroy>(static_scenario_pane_middle());
}
uint32_t civ3::ui::scenario_pane_middle_destroy() {
	if (!first_time(scenario_statics_destroyed(), 0x01)) return 0u;
	civ3::engine::surface_destruct(static_scenario_pane_middle());
	return 0u;
}
uint32_t civ3::ui::scenario_background_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_background_destroy>(static_scenario_background());
}
uint32_t civ3::ui::scenario_background_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x02, static_scenario_background()); }
uint32_t civ3::ui::scenario_pane_bottom_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_bottom_destroy>(static_scenario_pane_bottom());
}
uint32_t civ3::ui::scenario_pane_bottom_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x04, static_scenario_pane_bottom()); }
uint32_t civ3::ui::scenario_pane_bottom_left_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_bottom_left_destroy>(static_scenario_pane_bottom_left());
}
uint32_t civ3::ui::scenario_pane_bottom_left_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x08, static_scenario_pane_bottom_left()); }
uint32_t civ3::ui::scenario_pane_bottom_right_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_bottom_right_destroy>(static_scenario_pane_bottom_right());
}
uint32_t civ3::ui::scenario_pane_bottom_right_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x10, static_scenario_pane_bottom_right()); }
uint32_t civ3::ui::scenario_pane_left_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_left_destroy>(static_scenario_pane_left());
}
uint32_t civ3::ui::scenario_pane_left_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x20, static_scenario_pane_left()); }
uint32_t civ3::ui::scenario_pane_right_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_right_destroy>(static_scenario_pane_right());
}
uint32_t civ3::ui::scenario_pane_right_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x40, static_scenario_pane_right()); }
uint32_t civ3::ui::scenario_pane_top_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_top_destroy>(static_scenario_pane_top());
}
uint32_t civ3::ui::scenario_pane_top_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x80, static_scenario_pane_top()); }
uint32_t civ3::ui::scenario_pane_top_left_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_top_left_destroy>(static_scenario_pane_top_left());
}
uint32_t civ3::ui::scenario_pane_top_left_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x01, static_scenario_pane_top_left()); }
uint32_t civ3::ui::scenario_pane_top_right_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_pane_top_right_destroy>(static_scenario_pane_top_right());
}
uint32_t civ3::ui::scenario_pane_top_right_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x02, static_scenario_pane_top_right()); }
uint32_t civ3::ui::scenario_icon_bic_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_icon_bic_destroy>(static_scenario_icon_bic());
}
uint32_t civ3::ui::scenario_icon_bic_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x04, static_scenario_icon_bic()); }
uint32_t civ3::ui::scenario_icon_bix_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_icon_bix_destroy>(static_scenario_icon_bix());
}
uint32_t civ3::ui::scenario_icon_bix_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x08, static_scenario_icon_bix()); }
uint32_t civ3::ui::scenario_icon_file_initialize() {
	return construct_static<&civ3::engine::sprite_construct, &civ3::ui::scenario_icon_file_destroy>(static_scenario_icon_file());
}
uint32_t civ3::ui::scenario_icon_file_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x10, static_scenario_icon_file()); }
// The lists, complete objects.
uint32_t civ3::ui::scenario_list_bic_initialize() {
	civ3::ui::name_list_construct(static_scenario_list_bic(), 1);
	return at_exit<&civ3::ui::scenario_list_bic_destroy>();
}
civ3::Word civ3::ui::scenario_list_bic_destroy() { return destroy_guarded_list(scenario_statics_destroyed_2(), 0x20, static_scenario_list_bic()); }
uint32_t civ3::ui::scenario_list_bix_initialize() {
	civ3::ui::name_list_construct(static_scenario_list_bix(), 1);
	return at_exit<&civ3::ui::scenario_list_bix_destroy>();
}
civ3::Word civ3::ui::scenario_list_bix_destroy() { return destroy_guarded_list(scenario_lists_destroyed(), 0x01, static_scenario_list_bix()); }
uint32_t civ3::ui::scenario_list_biq_initialize() {
	civ3::ui::name_list_construct(static_scenario_list_biq(), 1);
	return at_exit<&civ3::ui::scenario_list_biq_destroy>();
}
civ3::Word civ3::ui::scenario_list_biq_destroy() { return destroy_guarded_list(scenario_lists_destroyed(), 0x02, static_scenario_list_biq()); }
// The main screen's right-click menu, a context menu of a class of its own
// whose fields after the context menu's are its scroll by pages
// (right_click_menu_scroll, context_menu_split's): cleared, with its
// direction 1, as a click resets it but for its flag at 0x18
// (main_screen.cpp's reset_menu_scroll).
// Its destructor (0x004d7a70), the context menu's (a tail jump).
void civ3::ui::right_click_menu_destruct(civ3::ContextMenu menu) {
	civ3::ui::context_menu_destruct(menu);
}
civ3::ui::RightClickMenu civ3::ui::right_click_menu_construct(const RightClickMenu self) {
	const ContextMenu menu = self.menu();
	civ3::ui::context_menu_construct(menu);
	menu.form().window().vtable() = CIV3_VTABLE(right_click_menu_vtable);
	self.first_visible() = 0;
	self.last() = 0;
	self.first() = 0;
	self.page_size() = 0;
	self.split() = 0;
	menu.form().surface().vtable() = CIV3_VTABLE(right_click_menu_part_vtable);
	self.direction() = 1;
	return self;
}
uint32_t civ3::ui::right_click_menu_initialize() {
	return construct_static<&civ3::ui::right_click_menu_construct, &civ3::ui::right_click_menu_destroy>(static_right_click_menu());
}
uint32_t civ3::ui::right_click_menu_destroy() {
	civ3::ui::right_click_menu_destruct(civ3::the_right_click_menu());
	return 0u;
}
// The notice popup (notice_popup): a game popup with a timer that closes it
// and a byte of flags.
civ3::NoticePopup civ3::ui::notice_popup_construct(const NoticePopup self) {
	const GamePopup popup = self.popup();
	civ3::ui::construct_game_popup(popup);
	civ3::engine::timer_construct(self.timer());
	const Form form = popup.popup().form();
	form.window().vtable() = CIV3_VTABLE(notice_popup_vtable);
	form.surface().vtable() = CIV3_VTABLE(notice_popup_part_vtable);
	self.flags() = 0;
	return self;
}
uint32_t civ3::ui::notice_popup_initialize() {
	return construct_static<&civ3::ui::notice_popup_construct, &civ3::ui::notice_popup_destroy>(static_notice_popup());
}
// The history book (civ3/include/civ3/ui/history_book.h), a game popup
// with its historians and titles (each a text and whether a book used it),
// its ranks' texts, its picture, its year and its two files as last read,
// all clear.
civ3::HistoryBookEntry civ3::ui::history_book_entry_construct(HistoryBookEntry entry) {
	entry.text() = nullptr;
	entry.used() = 0;
	return entry;
}
civ3::HistoryBook civ3::ui::history_book_construct(const civ3::HistoryBook book) {
	const civ3::GamePopup popup = book.popup();
	civ3::ui::construct_game_popup(popup);
	constexpr uint32_t entry_size = sizeof(civ3::HistoryBookEntryLayout);
	civ3::crt::eh_vector_constructor_iterator(book.historians().ptr(), entry_size, civ3::HistoryBook::historian_count, code_of<&history_book_entry_construct>(), code_of<&civ3::ui::history_book_entry_destruct>());
	civ3::crt::eh_vector_constructor_iterator(book.titles().ptr(), entry_size, civ3::HistoryBook::title_count, code_of<&history_book_entry_construct>(), code_of<&civ3::ui::history_book_entry_destruct>());
	civ3::engine::sprite_construct(book.picture());
	const civ3::Form form = popup.popup().form();
	form.window().vtable() = CIV3_VTABLE(history_book_vtable);
	form.surface().vtable() = CIV3_VTABLE(history_book_part_vtable);
	civ3::bytes_of(book.ranks()).fill(0, civ3::HistoryBook::rank_count * sizeof(uint32_t));
	book.started() = 0;
	book.year() = 0;
	book.picture_path().bytes()[0] = 0;
	book.text_path().bytes()[0] = 0;
	return book;
}
// An entry's destructor (0x0053f3e0): its block freed, and its byte
// cleared, where it has one.
void civ3::ui::history_book_entry_destruct(const civ3::HistoryBookEntry entry) {
	if (const gaddr<char> block = entry.text().get()) {
		civ3::crt::operator_delete(gaddr<void>(block));
		entry.text() = nullptr;
		entry.used() = 0;
	}
	return;
}
// Its destructor (0x0053e200): its vtables; the historians', titles' and
// ranks' texts freed, its two files' names cleared; its sprite, its two
// lists of entries (their destructor, from the last), then the game
// popup's, inlined as popup_destruct inlines its members.
void civ3::ui::history_book_destruct(const civ3::HistoryBook book) {
	const civ3::Form form = book.popup().popup().form();
	form.window().vtable() = CIV3_VTABLE(history_book_vtable);
	form.surface().vtable() = CIV3_VTABLE(history_book_part_vtable);
	const auto free_text = [&](const auto& text) {
		if (const gaddr<char> block = text.get()) {
			civ3::crt::operator_delete(gaddr<void>(block));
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
	civ3::engine::sprite_release(book.picture());
	civ3::crt::eh_vector_destructor_iterator(book.titles().ptr(), entry_size, civ3::HistoryBook::title_count, code_of<&civ3::ui::history_book_entry_destruct>());
	civ3::crt::eh_vector_destructor_iterator(book.historians().ptr(), entry_size, civ3::HistoryBook::historian_count, code_of<&civ3::ui::history_book_entry_destruct>());
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(book.popup());
	return;
}
// Its deleting destructor (0x0053e1e0), and its surface part's thunk
// (0x0053f400, 0x274 into it).
civ3::HistoryBook civ3::ui::history_book_delete(HistoryBook self, uint32_t flags) {
	civ3::ui::history_book_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::HistoryBook civ3::ui::history_book_surface_delete(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::history_book_delete(civ3::Form::from_surface(surface).as<HistoryBook>(), flags);
}
uint32_t civ3::ui::history_book_initialize() {
	return construct_static<&civ3::ui::history_book_construct, &civ3::ui::history_book_destroy>(static_history_book());
}
uint32_t civ3::ui::history_book_destroy() { return (civ3::ui::history_book_destruct(static_history_book()), 0u); }
// The Hall of Fame's form: its sprites, its button, its two lists of high
// scores, empty, and its scroll bar.
civ3::HallOfFame civ3::ui::hall_of_fame_construct(const civ3::HallOfFame hof) {
	civ3::engine::form_construct(hof.form());
	for (const Sprite s : {hof.background(), hof.unused_1e00(), hof.unused_1e2c()})
		civ3::engine::sprite_construct(s);
	civ3::ui::button_construct(hof.button());
	for (const civ3::HighScoreList list : {hof.scores(), hof.shown()}) {
		list.vtable() = CIV3_VTABLE(high_score_list_vtable);
		list.first().set(0);
		list.cursor().set(0);
	}
	civ3::ui::scroll_bar_construct(hof.scroll_bar());
	hof.form().window().vtable() = CIV3_VTABLE(hall_of_fame_vtable);
	hof.form().surface().vtable() = CIV3_VTABLE(hall_of_fame_part_vtable);
	return hof;
}
uint32_t civ3::ui::hall_of_fame_destruct(const civ3::HallOfFame hof) {
	hof.form().window().vtable() = CIV3_VTABLE(hall_of_fame_vtable);
	hof.form().surface().vtable() = CIV3_VTABLE(hall_of_fame_part_vtable);
	// The scroll bar's destructor, inlined with its buttons'.
	const civ3::ScrollBar bar = hof.scroll_bar();
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(bar);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(bar.last());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(bar.first());
	civ3::engine::form_destruct(bar.form());
	// The lists' scores deleted, the later list's first.
	for (const civ3::HighScoreList list : {hof.shown(), hof.scores()}) {
		list.vtable() = CIV3_VTABLE(high_score_list_vtable);
		list.cursor().set(list.first().get());
		while (list.cursor().get()) {
			list.cursor().set(list.cursor()->next());
			if (list.first()) list.first()->delete_instance(1);
			list.first().set(list.cursor().get());
		}
	}
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(hof.button());
	for (const Sprite s : {hof.unused_1e2c(), hof.unused_1e00(), hof.background()}) destruct_sprite(s);
	return civ3::engine::form_destruct(hof.form());
}
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's, which `this` 0x274 into the form is.
civ3::HallOfFame civ3::ui::hall_of_fame_delete(HallOfFame self, uint32_t flags) {
	civ3::ui::hall_of_fame_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::HallOfFame civ3::ui::hall_of_fame_delete_from_surface(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::hall_of_fame_delete(civ3::Form::from_surface(surface).as<HallOfFame>(), flags);
}
uint32_t civ3::ui::hall_of_fame_initialize() {
	return construct_static<&civ3::ui::hall_of_fame_construct, &civ3::ui::hall_of_fame_destroy>(static_hall_of_fame());
}
uint32_t civ3::ui::hall_of_fame_destroy() { return civ3::ui::hall_of_fame_destruct(static_hall_of_fame()); }
// The diplomacy screen's form (civ3/ui/diplomacy_form.cpp has its
// constructor).
uint32_t civ3::ui::diplomacy_form_initialize() {
	return construct_static<&civ3::ui::diplomacy_form_construct, &civ3::ui::diplomacy_form_destroy>(civ3::the_diplomacy_form());
}
uint32_t civ3::ui::diplomacy_form_destroy() { return civ3::ui::diplomacy_form_destruct(civ3::the_diplomacy_form()); }
// The forms that only these globals are of: their constructors, their
// scalar deleting destructors (slot 0 of the window's vtable) and the same
// from their surface part's (slot 0xc), which `this` 0x274 into the form
// is.
namespace {
template <auto Destruct, class Object>
Object delete_with(Object self, uint32_t flags) {
	Destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
void set_vtables(civ3::Form form, civ3::Vtable window, civ3::Vtable part) {
	form.window().vtable() = window;
	form.surface().vtable() = part;
}
} // namespace

// A form with a sprite (0x580) that nothing else uses.
civ3::ui::UnusedForm civ3::ui::unused_form_construct(const UnusedForm self) {
	civ3::engine::form_construct(self.form());
	civ3::engine::sprite_construct(self.sprite());
	set_vtables(self.form(), CIV3_VTABLE(unused_form_vtable), CIV3_VTABLE(unused_form_part_vtable));
	return self;
}
// Its draw (slot 0x58): the form cleared to its surface's colour key, or
// 0xff without a surface, then the advisors' draw.
uint32_t civ3::ui::unused_form_draw(const UnusedForm self) {
	const civ3::JglSurface surface = civ3::drawing_surface(self.form().surface());
	civ3::engine::form_clear(self.form(), surface ? surface.colour_key() : 0xffu);
	civ3::ui::advisor_draw(self.as<civ3::Advisor>());
	return 0u;
}
// Its destructor (0x0052bcf0): its vtables, its sprite's, then its form's.
uint32_t civ3::ui::unused_form_destruct(const UnusedForm self) {
	set_vtables(self.form(), CIV3_VTABLE(unused_form_vtable), CIV3_VTABLE(unused_form_part_vtable));
	destruct_sprite(self.sprite());
	return civ3::engine::form_destruct(self.form());
}
civ3::ui::UnusedForm civ3::ui::unused_form_delete(UnusedForm self, uint32_t flags) { return delete_with<&civ3::ui::unused_form_destruct>(self, flags); }
civ3::ui::UnusedForm civ3::ui::unused_form_delete_from_surface(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::unused_form_delete(civ3::Form::from_surface(surface).as<UnusedForm>(), flags);
}
// The tile's info box: a form with its sprite (0x574) and its button
// (0x5a0).
civ3::ui::TileInfo civ3::ui::tile_info_construct(const TileInfo self) {
	civ3::engine::form_construct(self.form());
	civ3::engine::sprite_construct(self.sprite());
	civ3::ui::button_construct(self.button());
	set_vtables(self.form(), CIV3_VTABLE(tile_info_vtable), CIV3_VTABLE(tile_info_part_vtable));
	return self;
}
// Its destructor (0x005aa780): its vtables, its button (its destructor
// inlined), its sprite, then its form.
uint32_t civ3::ui::tile_info_destruct(const TileInfo self) {
	set_vtables(self.form(), CIV3_VTABLE(tile_info_vtable), CIV3_VTABLE(tile_info_part_vtable));
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(self.button());
	destruct_sprite(self.sprite());
	return civ3::engine::form_destruct(self.form());
}
civ3::ui::TileInfo civ3::ui::tile_info_delete(TileInfo self, uint32_t flags) { return delete_with<&civ3::ui::tile_info_destruct>(self, flags); }
civ3::ui::TileInfo civ3::ui::tile_info_delete_from_surface(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::tile_info_delete(civ3::Form::from_surface(surface).as<TileInfo>(), flags);
}
// Its click (slots 0x78 and 0x84), command (slot 0xd4) and key-down (slot 0x8c)
// handlers: a click or Return/Escape sends command 0xa, which resets the form.
void civ3::ui::tile_info_click(TileInfo self, int32_t, int32_t) {
	self.form().window().invoke_button(0xa);
}
uint32_t civ3::ui::tile_info_command(TileInfo self, int32_t command) {
	if (command == 0xa) civ3::engine::form_reset(self.form());
	return 0u;
}
uint32_t civ3::ui::tile_info_key_down(TileInfo self, uint32_t, uint32_t key) {
	if (key == 0xd || key == 0x1b) self.form().window().invoke_button(0xa);
	return 1;
}
// The wonder's movie: a form with three sprites (0x57c), choices (a radio
// list, 0x714), two buttons (0xdb0 and 0x1484) and the movie's rectangle
// (0x1b5c: left, top, right, bottom).
civ3::ui::WonderMovie civ3::ui::wonder_movie_construct(const WonderMovie self) {
	civ3::engine::form_construct(self.form());
	civ3::crt::eh_vector_constructor_iterator(self.eye().ptr(), Sprite::size, decltype(self.eye())::count, code_of<&civ3::engine::sprite_construct>(), code_of<&civ3::engine::sprite_destruct>());
	civ3::ui::radio_list_construct(self.choices(), 1);
	civ3::ui::button_construct(self.eye_button());
	civ3::ui::button_construct(self.close_button());
	set_vtables(self.form(), CIV3_VTABLE(wonder_movie_vtable), CIV3_VTABLE(wonder_movie_part_vtable));
	const civ3::UiRect rect = self.movie();
	rect.left() = 0x15f;
	rect.top() = 0x6d;
	rect.right() = 0x29f;
	rect.bottom() = 0x1ad;
	return self;
}
// Its destructor (0x005cfec0): its vtables, its buttons (their destructors
// inlined, the last first), its choices' (the radio list's own, its list
// part's and its form's), its sprites, then its form.
uint32_t civ3::ui::wonder_movie_destruct(const WonderMovie self) {
	set_vtables(self.form(), CIV3_VTABLE(wonder_movie_vtable), CIV3_VTABLE(wonder_movie_part_vtable));
	for (const civ3::Button button : {self.close_button(), self.eye_button()})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(button);
	const civ3::RadioList choices = self.choices();
	civ3::ui::radio_list_destruct(choices.complete_form());
	civ3::ui::list_part_destruct(choices.complete_list());
	civ3::engine::form_destruct(choices.complete_form());
	civ3::crt::eh_vector_destructor_iterator(self.eye().ptr(), Sprite::size, decltype(self.eye())::count, code_of<&civ3::engine::sprite_destruct>());
	return civ3::engine::form_destruct(self.form());
}
civ3::ui::WonderMovie civ3::ui::wonder_movie_delete(WonderMovie self, uint32_t flags) { return delete_with<&civ3::ui::wonder_movie_destruct>(self, flags); }
civ3::ui::WonderMovie civ3::ui::wonder_movie_delete_from_surface(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::wonder_movie_delete(civ3::Form::from_surface(surface).as<WonderMovie>(), flags);
}
// The tutorial: a DataIO whose block is its byte `on`, a byte after it and
// 0x58 bytes of flags (0x1c to 0x77), 0x58 bytes more (0x78), its popup
// (0xd0) with a form (0x2208) and a byte (0x2204), and four dwords at
// 0x2784; all clear, its FOURCC "TUTR".
civ3::Tutorial civ3::ui::tutorial_construct(const Tutorial self) {
	const DataIO io = self.io();
	civ3::engine::dataio_construct(io);
	const GamePopup popup = self.lesson_popup();
	civ3::ui::popup_construct(popup.popup());
	civ3::engine::form_construct(popup.head());
	popup.with_advisor() = 0;
	set_vtables(popup.popup().form(), CIV3_VTABLE(tutorial_popup_vtable), CIV3_VTABLE(tutorial_popup_part_vtable));
	io.vtable() = CIV3_VTABLE(tutorial_vtable);
	self.on() = 0;
	self.city_lessons_given() = 0;
	civ3::bytes_of(self.given()).fill(0, sizeof(Tutorial::Layout::given));
	// The original has one clear spanning the lesson state and the three highlight flags.
	civ3::Bytes(self.lesson_state().ptr()).fill(0, sizeof(Tutorial::Layout::lesson_state) + sizeof(Tutorial::Layout::showing));
	civ3::bytes_of(self.texts()).fill(0, sizeof(Tutorial::Layout::texts));
	io.fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_tutr.get()), true);
	io.set_block(self, civ3::tutorial_block);
	return self;
}
// Its destructor (0x005b08d0): its vtable; its four dwords' blocks freed
// where its byte `on` is set, which it clears; its popup's destructor (the
// game popup's, inlined as popup_destruct inlines its members), then its
// DataIO's.
uint32_t civ3::ui::tutorial_destruct(const Tutorial self) {
	self.io().vtable() = CIV3_VTABLE(tutorial_vtable);
	if (self.on()) {
		for (uint32_t k = 0; k < decltype(self.texts())::count; ++k) {
			civ3::crt::operator_delete(gaddr<void>(self.texts()[k].get()));
			self.texts()[k] = 0;
		}
		self.on() = 0;
	}
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(self.lesson_popup());
	civ3::engine::dataio_destruct(self.io());
	return 0u;
}
civ3::Tutorial civ3::ui::tutorial_delete(Tutorial self, uint32_t flags) { return delete_with<&tutorial_destruct>(self, flags); }
// The tutorial's popup's destructor and deleting destructor (its vtable's
// slot 0): its form at 0x2138, then the popup's own destructor, which the
// original inlines.
uint32_t civ3::ui::tutorial_popup_destruct(const GamePopup self) {
	const Popup popup = self.popup();
	civ3::engine::form_destruct(self.head());
	set_vtables(popup.form(), CIV3_VTABLE(popup_base_vtable), CIV3_VTABLE(popup_part_base_vtable));
	civ3::ui::popup_reset(popup);
	civ3::ui::table_destruct(popup.table());
	const PopupChoicesStorage choices = popup.choices_storage();
	const Form choices_form = choices.form();
	civ3::ui::popup_choices_destruct_members(choices_form);
	civ3::ui::list_part_destruct(choices.part());
	civ3::engine::form_destruct(choices_form);
	for (const NameList list : {popup.texts(), popup.script_button_labels()}) {
		list.vtable() = CIV3_VTABLE(name_list_vtable);
		civ3::bytes_of(list.vbtable()).at<vptr>(0).virtual_base<VptrField>(1) = CIV3_VTABLE(name_list_vbase_vtable);
		civ3::ui::name_list_clear(list);
		list.index() = 0;
		civ3::ui::name_list_virtual_base_destruct(list.base_entry());
		list.base_vtable() = CIV3_VTABLE(arena_object_vtable);
		civ3::object_arena().set(list.base_arena());
	}
	const Sprite sprite = popup.picture_sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
	for (const Button button : {popup.cancel_button(), popup.ok_button()}) {
		set_vtables(button.control().form(), CIV3_VTABLE(button_vtable), CIV3_VTABLE(button_part_vtable));
		civ3::engine::button_destruct_members(button);
		civ3::ui::button_base_destruct(button.control());
	}
	civ3::engine::arena_destruct(popup.choices_arena());
	return civ3::engine::form_destruct(popup.form());
}
civ3::GamePopup civ3::ui::tutorial_popup_delete(GamePopup self, uint32_t flags) { return delete_with<&tutorial_popup_destruct>(self, flags); }
