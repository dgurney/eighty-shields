#include "civ3/ui/scenario_list.h"
#include "civ3/net/screens.h"
#include "civ3/ui/state.h"
#include "civ3/ui/wonder_splash.h"
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/unit.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/tutorial.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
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
#include "civ3/ui/era_splash.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/screen_clears.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/tutorial_popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/victory_status.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"
#include "civ3/vtable_traps.h"
#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_tutr, "TUTR");

} // namespace source_literals
} // namespace

namespace {
using civ3::Sprite;

CIV3_GLOBAL(unused_popup_sprites, unused_popup_sprites, civ3::Sprite[22]);
CIV3_GLOBAL(static_unused_form, unused_form, civ3::ui::UnusedForm);
CIV3_GLOBAL(static_science_advisor, science_advisor, civ3::ScienceAdvisor);
CIV3_GLOBAL(scenario_statics_destroyed, scenario_statics_destroyed, uint8_t);
CIV3_GLOBAL(scenario_statics_destroyed_2, scenario_statics_destroyed_2, uint8_t);
CIV3_GLOBAL(scenario_lists_destroyed, scenario_lists_destroyed, uint8_t);

template <auto Destroy>
uint32_t at_exit() {
	return platform::lifetime::on_exit(Destroy);
}

// A static object constructed where the original's initialiser does, with
// its destructor's callback registered for the exit.
template <auto Destroy, class Object>
uint32_t construct_static(Object& self) {
	new (&self) Object;
	return at_exit<Destroy>();
}

// Guarded against re-entry when a later atexit callback triggers exit again.
bool first_time(uint8_t& guard, uint8_t bit) {
	const uint8_t done = guard;
	if (done & bit) return false;
	guard = static_cast<uint8_t>(done | bit);
	return true;
}
uint32_t destroy_guarded_sprite(uint8_t& guard, uint8_t bit, Sprite* sprite) {
	if (!first_time(guard, bit)) return 0u;
	std::destroy_at(sprite);
	return 0u;
}
// The list's destructor, its virtual base's included, which makes the arena
// it held the one being deleted.
civ3::Word destroy_guarded_list(uint8_t& guard, uint8_t bit, civ3::NameList* list) {
	if (!first_time(guard, bit)) return 0u;
	std::destroy_at(list);
	return civ3::object_arena();
}

} // namespace

uint32_t civ3::ui::civilopedia_initialize() {
	new (&civ3::the_civilopedia()) Civilopedia;
	return at_exit<&civ3::ui::civilopedia_destroy>();
}
void civ3::ui::civilopedia_destroy() { std::destroy_at(&civ3::the_civilopedia()); }
uint32_t civ3::ui::civilopedia_covers_initialize() {
	civ3::crt::construct_array(civ3::civilopedia_covers());
	return at_exit<&civ3::ui::civilopedia_covers_destroy>();
}
uint32_t civ3::ui::civilopedia_covers_destroy() {
	civ3::crt::destroy_array(civ3::civilopedia_covers());
	return 0;
}
uint32_t civ3::ui::advisors_initialize() {
	return construct_static<&civ3::ui::advisors_destroy>(civ3::the_advisors());
}
void civ3::ui::advisors_destroy() { std::destroy_at(&civ3::the_advisors()); }
uint32_t civ3::ui::campaign_screen_initialize() {
	return construct_static<&civ3::ui::campaign_screen_destroy>(civ3::the_campaign_screen());
}
uint32_t civ3::ui::main_screen_initialize() {
	return construct_static<&civ3::ui::main_screen_destroy>(civ3::the_main_screen());
}
uint32_t civ3::ui::menu_unit_items_initialize() {
	return construct_static<&civ3::ui::menu_unit_items_destroy>(civ3::the_menu_unit_items());
}
uint32_t civ3::ui::credits_initialize() {
	return construct_static<&civ3::ui::credits_destroy>(civ3::the_credits());
}
uint32_t civ3::ui::culture_advisor_initialize() {
	return construct_static<&civ3::ui::culture_advisor_destroy>(civ3::ui::the_culture_advisor());
}
uint32_t civ3::ui::demographics_initialize() {
	return construct_static<&civ3::ui::demographics_destroy>(civ3::the_demographics());
}
uint32_t civ3::ui::domestic_advisor_initialize() {
	return construct_static<&civ3::ui::domestic_advisor_destroy>(civ3::the_domestic_advisor());
}
uint32_t civ3::ui::era_splash_initialize() {
	return construct_static<&civ3::ui::era_splash_destroy>(civ3::the_era_splash());
}
uint32_t civ3::ui::espionage_screen_initialize() {
	return construct_static<&civ3::ui::espionage_screen_destroy>(civ3::the_espionage_screen());
}
uint32_t civ3::ui::unused_form_initialize() {
	return construct_static<&civ3::ui::unused_form_destroy>(static_unused_form());
}
uint32_t civ3::ui::foreign_advisor_initialize() {
	return construct_static<&civ3::ui::foreign_advisor_destroy>(civ3::ui::the_foreign_advisor());
}
uint32_t civ3::ui::game_menu_initialize() {
	return construct_static<&civ3::ui::game_menu_destroy>(civ3::ui::the_game_menu());
}
uint32_t civ3::ui::military_advisor_initialize() {
	return construct_static<&civ3::ui::military_advisor_destroy>(civ3::ui::the_military_advisor());
}
uint32_t civ3::ui::palace_view_initialize() {
	return construct_static<&civ3::ui::palace_view_destroy>(civ3::the_palace_view());
}
uint32_t civ3::ui::replay_screen_initialize() {
	return construct_static<&civ3::ui::replay_screen_destroy>(civ3::the_replay_screen());
}
uint32_t civ3::ui::science_advisor_initialize() {
	return construct_static<&civ3::ui::science_advisor_destroy>(static_science_advisor());
}
uint32_t civ3::ui::spaceship_screen_initialize() {
	return construct_static<&civ3::ui::spaceship_screen_destroy>(the_spaceship_screen());
}
uint32_t civ3::ui::tile_info_initialize() {
	return construct_static<&civ3::ui::tile_info_destroy>(civ3::the_tile_info());
}
uint32_t civ3::ui::trade_advisor_initialize() {
	return construct_static<&civ3::ui::trade_advisor_destroy>(civ3::the_trade_advisor());
}
uint32_t civ3::ui::tutorial_initialize() {
	return construct_static<&civ3::ui::tutorial_destroy>(the_tutorial());
}
uint32_t civ3::ui::wonder_movie_initialize() {
	return construct_static<&civ3::ui::wonder_movie_destroy>(civ3::the_wonder_splash());
}
uint32_t civ3::ui::wonders_screen_initialize() {
	return construct_static<&civ3::ui::wonders_screen_destroy>(the_wonders_screen());
}
civ3::Credits::Credits() {
	for (uint32_t i = 0; i < std::size(stack); ++i) stack[i] = 0;
	for (uint32_t i = 0; i < std::size(sprites); ++i) sprites[i] = 0;
	count = 0;
	scrolled = 0x54;
}
// The replay screen: its form, its background, its five buttons' three
// sprites each, its progress bar, its picker, its events, its exit button,
// its locate box and its map view, then the popup form it shows over.
civ3::ReplayScreen::ReplayScreen() {
	popup_form = static_cast<civ3::Window*>(civ3::ui::get_popup_form());
	popup_open = 0;
}
uint32_t civ3::ui::campaign_screen_destroy() { std::destroy_at(&civ3::the_campaign_screen()); return 0u; }
uint32_t civ3::ui::credits_destroy() { std::destroy_at(&civ3::the_credits()); return 0u; }
uint32_t civ3::ui::espionage_screen_destroy() { std::destroy_at(&civ3::the_espionage_screen()); return 0u; }
uint32_t civ3::ui::game_menu_destroy() { std::destroy_at(&civ3::ui::the_game_menu()); return 0u; }
uint32_t civ3::ui::replay_screen_destroy() { std::destroy_at(&civ3::the_replay_screen()); return 0u; }
uint32_t civ3::ui::popup_form_destroy() { std::destroy_at(&civ3::the_popup_form()); return 0u; }
uint32_t civ3::ui::notice_popup_destroy() { std::destroy_at(&civ3::the_notice_popup()); return 0u; }
uint32_t civ3::ui::culture_advisor_destroy() { std::destroy_at(&civ3::ui::the_culture_advisor()); return 0u; }
uint32_t civ3::ui::demographics_destroy() { std::destroy_at(&civ3::the_demographics()); return 0u; }
uint32_t civ3::ui::domestic_advisor_destroy() { std::destroy_at(&civ3::the_domestic_advisor()); return 0u; }
uint32_t civ3::ui::era_splash_destroy() { std::destroy_at(&civ3::the_era_splash()); return 0u; }
uint32_t civ3::ui::unused_form_destroy() { std::destroy_at(&static_unused_form()); return 0u; }
uint32_t civ3::ui::foreign_advisor_destroy() { std::destroy_at(&civ3::ui::the_foreign_advisor()); return 0u; }
uint32_t civ3::ui::military_advisor_destroy() { std::destroy_at(&civ3::ui::the_military_advisor()); return 0u; }
uint32_t civ3::ui::science_advisor_destroy() { std::destroy_at(&static_science_advisor()); return 0u; }
uint32_t civ3::ui::spaceship_screen_destroy() { std::destroy_at(&the_spaceship_screen()); return 0u; }
uint32_t civ3::ui::tech_tree_static_destruct() {
	std::destroy_at(&civ3::the_tech_tree());
	return 0u;
}
uint32_t civ3::ui::tile_info_destroy() { std::destroy_at(&civ3::the_tile_info()); return 0u; }
uint32_t civ3::ui::trade_advisor_destroy() { std::destroy_at(&civ3::the_trade_advisor()); return 0u; }
uint32_t civ3::ui::tutorial_destroy() {
	std::destroy_at(&the_tutorial());
	return 0u;
}
uint32_t civ3::ui::wonder_movie_destroy() { std::destroy_at(&civ3::the_wonder_splash()); return 0u; }
uint32_t civ3::ui::wonders_screen_destroy() { std::destroy_at(&the_wonders_screen()); return 0u; }
uint32_t civ3::ui::popup_form_initialize() {
	return construct_static<&civ3::ui::popup_form_destroy>(civ3::the_popup_form());
}
uint32_t civ3::ui::unused_game_popup_a_initialize() {
	return construct_static<&civ3::ui::unused_game_popup_a_destroy>(civ3::unused_game_popup_a());
}
uint32_t civ3::ui::unused_game_popup_b_initialize() {
	return construct_static<&civ3::ui::unused_game_popup_b_destroy>(civ3::unused_game_popup_b());
}
uint32_t civ3::ui::stealth_target_popup_initialize() {
	return construct_static<&civ3::ui::stealth_target_popup_destroy>(civ3::stealth_target_popup());
}
uint32_t civ3::ui::telepad_popup_initialize() {
	return construct_static<&civ3::ui::telepad_popup_destroy>(civ3::telepad_popup());
}
uint32_t civ3::ui::unit_selection_popup_initialize() {
	return construct_static<&civ3::ui::unit_selection_popup_destroy>(civ3::unit_selection_popup());
}
void civ3::ui::stealth_target_popup_destroy() { std::destroy_at(&civ3::stealth_target_popup()); }
void civ3::ui::telepad_popup_destroy() { std::destroy_at(&civ3::telepad_popup()); }
void civ3::ui::unit_selection_popup_destroy() { std::destroy_at(&civ3::unit_selection_popup()); }
uint32_t civ3::ui::unused_popup_sprite_21_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_21_destroy>(unused_popup_sprites()[21]);
}
uint32_t civ3::ui::unused_popup_sprite_20_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_20_destroy>(unused_popup_sprites()[20]);
}
uint32_t civ3::ui::unused_popup_sprite_19_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_19_destroy>(unused_popup_sprites()[19]);
}
uint32_t civ3::ui::unused_popup_sprite_18_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_18_destroy>(unused_popup_sprites()[18]);
}
uint32_t civ3::ui::unused_popup_sprite_17_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_17_destroy>(unused_popup_sprites()[17]);
}
uint32_t civ3::ui::unused_popup_sprite_16_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_16_destroy>(unused_popup_sprites()[16]);
}
uint32_t civ3::ui::unused_popup_sprite_15_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_15_destroy>(unused_popup_sprites()[15]);
}
uint32_t civ3::ui::unused_popup_sprite_14_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_14_destroy>(unused_popup_sprites()[14]);
}
uint32_t civ3::ui::unused_popup_sprite_13_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_13_destroy>(unused_popup_sprites()[13]);
}
uint32_t civ3::ui::unused_popup_sprite_12_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_12_destroy>(unused_popup_sprites()[12]);
}
uint32_t civ3::ui::unused_popup_sprite_11_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_11_destroy>(unused_popup_sprites()[11]);
}
uint32_t civ3::ui::unused_popup_sprite_10_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_10_destroy>(unused_popup_sprites()[10]);
}
uint32_t civ3::ui::unused_popup_sprite_9_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_9_destroy>(unused_popup_sprites()[9]);
}
uint32_t civ3::ui::unused_popup_sprite_8_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_8_destroy>(unused_popup_sprites()[8]);
}
uint32_t civ3::ui::unused_popup_sprite_7_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_7_destroy>(unused_popup_sprites()[7]);
}
uint32_t civ3::ui::unused_popup_sprite_6_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_6_destroy>(unused_popup_sprites()[6]);
}
uint32_t civ3::ui::unused_popup_sprite_5_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_5_destroy>(unused_popup_sprites()[5]);
}
uint32_t civ3::ui::unused_popup_sprite_4_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_4_destroy>(unused_popup_sprites()[4]);
}
uint32_t civ3::ui::unused_popup_sprite_3_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_3_destroy>(unused_popup_sprites()[3]);
}
uint32_t civ3::ui::unused_popup_sprite_2_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_2_destroy>(unused_popup_sprites()[2]);
}
uint32_t civ3::ui::unused_popup_sprite_1_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_1_destroy>(unused_popup_sprites()[1]);
}
uint32_t civ3::ui::unused_popup_sprite_0_initialize() {
	return construct_static<&civ3::ui::unused_popup_sprite_0_destroy>(unused_popup_sprites()[0]);
}
uint32_t civ3::ui::unused_popup_sprite_0_destroy() {
	std::destroy_at(&unused_popup_sprites()[0]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_1_destroy() {
	std::destroy_at(&unused_popup_sprites()[1]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_2_destroy() {
	std::destroy_at(&unused_popup_sprites()[2]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_3_destroy() {
	std::destroy_at(&unused_popup_sprites()[3]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_4_destroy() {
	std::destroy_at(&unused_popup_sprites()[4]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_5_destroy() {
	std::destroy_at(&unused_popup_sprites()[5]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_6_destroy() {
	std::destroy_at(&unused_popup_sprites()[6]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_7_destroy() {
	std::destroy_at(&unused_popup_sprites()[7]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_8_destroy() {
	std::destroy_at(&unused_popup_sprites()[8]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_9_destroy() {
	std::destroy_at(&unused_popup_sprites()[9]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_10_destroy() {
	std::destroy_at(&unused_popup_sprites()[10]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_11_destroy() {
	std::destroy_at(&unused_popup_sprites()[11]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_12_destroy() {
	std::destroy_at(&unused_popup_sprites()[12]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_13_destroy() {
	std::destroy_at(&unused_popup_sprites()[13]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_14_destroy() {
	std::destroy_at(&unused_popup_sprites()[14]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_15_destroy() {
	std::destroy_at(&unused_popup_sprites()[15]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_16_destroy() {
	std::destroy_at(&unused_popup_sprites()[16]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_17_destroy() {
	std::destroy_at(&unused_popup_sprites()[17]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_18_destroy() {
	std::destroy_at(&unused_popup_sprites()[18]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_19_destroy() {
	std::destroy_at(&unused_popup_sprites()[19]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_20_destroy() {
	std::destroy_at(&unused_popup_sprites()[20]);
	return 0u;
}
uint32_t civ3::ui::unused_popup_sprite_21_destroy() {
	std::destroy_at(&unused_popup_sprites()[21]);
	return 0u;
}
uint32_t civ3::ui::scenario_pane_middle_initialize() {
	return construct_static<&civ3::ui::scenario_pane_middle_destroy>(civ3::scenario_pane_middle());
}
uint32_t civ3::ui::scenario_pane_middle_destroy() {
	if (!first_time(scenario_statics_destroyed(), 0x01)) return 0u;
	std::destroy_at(&civ3::scenario_pane_middle());
	return 0u;
}
uint32_t civ3::ui::scenario_background_initialize() {
	return construct_static<&civ3::ui::scenario_background_destroy>(civ3::scenario_background());
}
uint32_t civ3::ui::scenario_background_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x02, &civ3::scenario_background()); }
uint32_t civ3::ui::scenario_pane_bottom_initialize() {
	return construct_static<&civ3::ui::scenario_pane_bottom_destroy>(civ3::scenario_pane_bottom());
}
uint32_t civ3::ui::scenario_pane_bottom_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x04, &civ3::scenario_pane_bottom()); }
uint32_t civ3::ui::scenario_pane_bottom_left_initialize() {
	return construct_static<&civ3::ui::scenario_pane_bottom_left_destroy>(civ3::scenario_pane_bottom_left());
}
uint32_t civ3::ui::scenario_pane_bottom_left_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x08, &civ3::scenario_pane_bottom_left()); }
uint32_t civ3::ui::scenario_pane_bottom_right_initialize() {
	return construct_static<&civ3::ui::scenario_pane_bottom_right_destroy>(civ3::scenario_pane_bottom_right());
}
uint32_t civ3::ui::scenario_pane_bottom_right_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x10, &civ3::scenario_pane_bottom_right()); }
uint32_t civ3::ui::scenario_pane_left_initialize() {
	return construct_static<&civ3::ui::scenario_pane_left_destroy>(civ3::scenario_pane_left());
}
uint32_t civ3::ui::scenario_pane_left_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x20, &civ3::scenario_pane_left()); }
uint32_t civ3::ui::scenario_pane_right_initialize() {
	return construct_static<&civ3::ui::scenario_pane_right_destroy>(civ3::scenario_pane_right());
}
uint32_t civ3::ui::scenario_pane_right_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x40, &civ3::scenario_pane_right()); }
uint32_t civ3::ui::scenario_pane_top_initialize() {
	return construct_static<&civ3::ui::scenario_pane_top_destroy>(civ3::scenario_pane_top());
}
uint32_t civ3::ui::scenario_pane_top_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed(), 0x80, &civ3::scenario_pane_top()); }
uint32_t civ3::ui::scenario_pane_top_left_initialize() {
	return construct_static<&civ3::ui::scenario_pane_top_left_destroy>(civ3::scenario_pane_top_left());
}
uint32_t civ3::ui::scenario_pane_top_left_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x01, &civ3::scenario_pane_top_left()); }
uint32_t civ3::ui::scenario_pane_top_right_initialize() {
	return construct_static<&civ3::ui::scenario_pane_top_right_destroy>(civ3::scenario_pane_top_right());
}
uint32_t civ3::ui::scenario_pane_top_right_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x02, &civ3::scenario_pane_top_right()); }
uint32_t civ3::ui::scenario_icon_bic_initialize() {
	return construct_static<&civ3::ui::scenario_icon_bic_destroy>(civ3::scenario_icon_bic());
}
uint32_t civ3::ui::scenario_icon_bic_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x04, &civ3::scenario_icon_bic()); }
uint32_t civ3::ui::scenario_icon_bix_initialize() {
	return construct_static<&civ3::ui::scenario_icon_bix_destroy>(civ3::scenario_icon_bix());
}
uint32_t civ3::ui::scenario_icon_bix_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x08, &civ3::scenario_icon_bix()); }
uint32_t civ3::ui::scenario_icon_file_initialize() {
	return construct_static<&civ3::ui::scenario_icon_file_destroy>(civ3::scenario_icon_file());
}
uint32_t civ3::ui::scenario_icon_file_destroy() { return destroy_guarded_sprite(scenario_statics_destroyed_2(), 0x10, &civ3::scenario_icon_file()); }
uint32_t civ3::ui::scenario_list_bic_initialize() {
	new (&civ3::scenario_bic_files()) civ3::NameList;
	return at_exit<&civ3::ui::scenario_list_bic_destroy>();
}
civ3::Word civ3::ui::scenario_list_bic_destroy() { return destroy_guarded_list(scenario_statics_destroyed_2(), 0x20, &civ3::scenario_bic_files()); }
uint32_t civ3::ui::scenario_list_bix_initialize() {
	new (&civ3::scenario_bix_files()) civ3::NameList;
	return at_exit<&civ3::ui::scenario_list_bix_destroy>();
}
civ3::Word civ3::ui::scenario_list_bix_destroy() { return destroy_guarded_list(scenario_lists_destroyed(), 0x01, &civ3::scenario_bix_files()); }
uint32_t civ3::ui::scenario_list_biq_initialize() {
	new (&civ3::scenario_biq_files()) civ3::NameList;
	return at_exit<&civ3::ui::scenario_list_biq_destroy>();
}
civ3::Word civ3::ui::scenario_list_biq_destroy() { return destroy_guarded_list(scenario_lists_destroyed(), 0x02, &civ3::scenario_biq_files()); }
civ3::ui::RightClickMenu::RightClickMenu() {
	RightClickMenu* self = this;
	self->scroll.top = 0;
	self->scroll.last = 0;
	self->scroll.first = 0;
	self->scroll.page = 0;
	self->scroll.split = 0;
	self->scroll.direction = 1;
}
uint32_t civ3::ui::right_click_menu_initialize() {
	return construct_static<&civ3::ui::right_click_menu_destroy>(civ3::the_right_click_menu());
}
uint32_t civ3::ui::right_click_menu_destroy() {
	std::destroy_at(&civ3::the_right_click_menu());
	return 0u;
}
civ3::NoticePopup::NoticePopup() { flags = 0; }
uint32_t civ3::ui::notice_popup_initialize() {
	return construct_static<&civ3::ui::notice_popup_destroy>(civ3::the_notice_popup());
}
civ3::HistoryBookEntry::HistoryBookEntry() {
	text = nullptr;
	used = 0;
}
// The book: the game's popup, its historians and titles, and its picture,
// then no ranks, no year and no files read.
civ3::HistoryBook::HistoryBook() {
	std::memset(civ3::raw_bytes(&ranks), 0, civ3::HistoryBook::rank_count * sizeof(uint32_t));
	started = 0;
	year = 0;
	picture_path[0] = 0;
	text_path[0] = 0;
}
// 0x0053f3e0
civ3::HistoryBookEntry::~HistoryBookEntry() {
	if (char* const block = text) {
		civ3::crt::operator_delete(static_cast<void*>(block));
		text = nullptr;
		used = 0;
	}
}
// 0x0053e200: the texts freed and the files forgotten, then its picture's,
// its titles' and its historians' destructors and the game popup's.
civ3::HistoryBook::~HistoryBook() {
	HistoryBook* book = this;
	const auto free_text = [&](auto& text) {
		if (char* const block = text) {
			civ3::crt::operator_delete(static_cast<void*>(block));
			text = 0;
		}
	};
	for (uint32_t i = 0; i < HistoryBook::historian_count; ++i) free_text(book->historians[i].text);
	for (uint32_t i = 0; i < HistoryBook::title_count; ++i) free_text(book->titles[i].text);
	for (uint32_t i = 0; i < HistoryBook::rank_count; ++i) free_text(book->ranks[i]);
	book->picture_path[0] = 0;
	book->text_path[0] = 0;
}
// 0x0053e1e0
void civ3::HistoryBook::delete_instance(uint32_t a0) {
	HistoryBook* self = this;
	uint32_t flags = a0;
	self->~HistoryBook();
	if (flags & 1) civ3::crt::operator_delete(self);
}
// 0x0053f400
void civ3::HistoryBook::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<HistoryBook*>(civ3::Form::from_surface(surface))->HistoryBook::delete_instance(a0);
}
uint32_t civ3::ui::history_book_initialize() {
	return construct_static<&civ3::ui::history_book_destroy>(civ3::the_history_book());
}
uint32_t civ3::ui::history_book_destroy() { std::destroy_at(&civ3::the_history_book()); return 0u; }
// The Hall of Fame's constructor and destructor are its members': its form,
// its background and its two unused sprites, its button, its lists of
// scores and its scroll bar.
void civ3::HallOfFame::delete_instance(uint32_t a0) {
	HallOfFame* self = this;
	uint32_t flags = a0;
	self->~HallOfFame();
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::HallOfFame::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<HallOfFame*>(civ3::Form::from_surface(surface))->HallOfFame::delete_instance(a0);
}
uint32_t civ3::ui::hall_of_fame_initialize() {
	return construct_static<&civ3::ui::hall_of_fame_destroy>(civ3::the_hall_of_fame());
}
uint32_t civ3::ui::hall_of_fame_destroy() { std::destroy_at(&civ3::the_hall_of_fame()); return 0u; }
uint32_t civ3::ui::diplomacy_form_initialize() {
	return construct_static<&civ3::ui::diplomacy_form_destroy>(civ3::the_diplomacy_form());
}
uint32_t civ3::ui::diplomacy_form_destroy() { std::destroy_at(&civ3::the_diplomacy_form()); return 0u; }


// The advisors' paint, which the port leaves out with the form's other
// advisor slots (civ3/engine/window_classes.cpp).
void civ3::ui::UnusedForm::paint() { civ3::detail::vtable_dropped_trap("unused_form_vtable", 0x58, "Advisor::paint"); }
void civ3::ui::UnusedForm::delete_instance(uint32_t a0) {
	UnusedForm* self = this;
	uint32_t flags = a0;
	self->~UnusedForm();
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::ui::UnusedForm::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<UnusedForm*>(civ3::Form::from_surface(surface))->UnusedForm::delete_instance(a0);
}
void civ3::ui::TileInfo::delete_instance(uint32_t a0) {
	TileInfo* self = this;
	uint32_t flags = a0;
	self->~TileInfo();
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::ui::TileInfo::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<TileInfo*>(civ3::Form::from_surface(surface))->TileInfo::delete_instance(a0);
}
void civ3::ui::TileInfo::click(int32_t, int32_t) {
	TileInfo* self = this;
	self->invoke_button(0xa);
}
uint32_t civ3::ui::TileInfo::command(int32_t command) {
	TileInfo* self = this;
	if (command == 0xa) self->Form::reset_form();
	return 0u;
}
uint32_t civ3::ui::TileInfo::on_key(uint32_t, uint32_t key) {
	TileInfo* self = this;
	if (key == 0xd || key == 0x1b) self->invoke_button(0xa);
	return 1;
}
// The splash: its form, its eye's sprites, its choices and its two buttons,
// then the movie's place.
civ3::WonderSplash::WonderSplash() {
	civ3::UiRect* rect = &movie;
	rect->left = 0x15f;
	rect->top = 0x6d;
	rect->right = 0x29f;
	rect->bottom = 0x1ad;
}
void civ3::WonderSplash::delete_instance(uint32_t a0) {
	WonderSplash* self = this;
	uint32_t flags = a0;
	self->~WonderSplash();
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::WonderSplash::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	reinterpret_cast<WonderSplash*>(civ3::Form::from_surface(surface))->WonderSplash::delete_instance(a0);
}
// The tutorial: its DataIO; the tutorial screen's lesson popup; off, with
// no lessons given and no texts, the screen's lesson state cleared; "TUTR"
// and its block.
civ3::Tutorial::Tutorial() {
	using namespace civ3::ui;
	Tutorial* self = this;
	DataIO* io = self;
	TutorialScreen* screen = &the_tutorial_screen();
	new (&screen->lesson_popup) TutorialPopup;
	self->on = 0;
	self->city_lessons_given = 0;
	std::memset(civ3::raw_bytes(&self->given), 0, sizeof(Tutorial::given));
	// One clear spans both lesson_state and showing.
	std::memset(civ3::raw_bytes(&screen->lesson_state), 0, sizeof(TutorialScreen::lesson_state) + sizeof(TutorialScreen::showing));
	std::memset(civ3::raw_bytes(&self->texts), 0, sizeof(Tutorial::texts));
	io->fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_tutr.get()), true);
	io->set_block(self, civ3::tutorial_block);
}
// 0x005b08d0: its texts freed where it is on, then the lesson popup's
// destructor and its DataIO's.
civ3::Tutorial::~Tutorial() {
	if (on) {
		for (uint32_t k = 0; k < std::size(texts); ++k) {
			civ3::crt::operator_delete(static_cast<void*>(texts[k]));
			texts[k] = 0;
		}
		on = 0;
	}
	std::destroy_at(&the_tutorial_screen().lesson_popup);
}
civ3::Tutorial* civ3::ui::tutorial_delete(Tutorial* self, uint32_t flags) {
	self->~Tutorial();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}
// The lesson popup's deleting destructor: its destructor is the game
// popup's.
civ3::GamePopup* civ3::ui::tutorial_popup_delete(TutorialPopup* self, uint32_t flags) {
	self->~TutorialPopup();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}

namespace civ3::ui {

void DomesticAdvisor::reset_for_game() {
	DomesticAdvisor* self = this;
	self->first_city = 0;
	self->city_count = 0;
	for (uint32_t i = 0; i < std::size(self->city_ids); ++i) self->city_ids[i] = -1;
}

} // namespace civ3::ui

void civ3::TradeAdvisor::reset_for_game() {
	TradeAdvisor* self = this;
	self->offset_unconnected = 0;
	self->offset_connected = 0;
	self->offset_civs = 0;
	self->unknown_22e0 = 0;
	for (uint32_t i = 0; i < std::size(self->civ_ids); ++i) self->civ_ids[i] = -1;
}

namespace civ3::ui {

void MilitaryAdvisor::reset_for_game() {
	MilitaryAdvisor* self = this;
	self->hovered_unit = 0;
	self->sounded_unit = 0;
	self->hovered_city = 0;
	self->sounded_city = 0;
	self->shown_player = -1;
	for (uint32_t side = 0; side < 2; ++side) {
		self->first_type_row[side] = 0;
		self->type_row_count[side] = 0;
		self->first_city_row[side] = 0;
		self->city_row_count[side] = 0;
		for (uint32_t column = 0; column < 6; ++column) {
			self->row_columns[side][column] = 0;
			self->row_columns[static_cast<int32_t>(side + 2)][column] = 0;
			self->row_ranges[side][column] = 0;
		}
		for (uint32_t list = 0; list < 2; ++list) {
			self->panel_columns[static_cast<int32_t>(2 * side + list)] = 0;
			self->capture_ranges[static_cast<int32_t>(2 * side + list)] = 0;
		}
	}
	for (uint32_t i = 0; i < std::size(self->panel_row_limits); ++i) self->panel_row_limits[i] = 0;
}

void ForeignAdvisor::reset_for_game() {
	ForeignAdvisor* self = this;
	ForeignRecord* record = self;
	record->mode = 0;
	for (uint32_t i = 0; i < std::size(self->best_unit); ++i) self->best_unit[i] = -1;
	if (loading_game()) return;
	for (uint32_t i = 0; i < std::size(record->mode_0_boxes); ++i) record->mode_0_boxes[i] = i < 2;
	for (uint32_t i = 0; i < std::size(record->mode_1_boxes); ++i) record->mode_1_boxes[i] = i < 2;
}

void CultureAdvisor::reset_for_game() {
	CultureAdvisor* self = this;
	self->first_city = 0;
	self->city_count = 0;
	self->selected_row = 0;
	self->building_count = 0;
	self->first_building = 0;
	self->previous_first_city = 0;
	self->previous_first_building = 0;
	for (uint32_t i = 0; i < std::size(self->city_ids); ++i) self->city_ids[i] = -1;
	for (uint32_t i = 0; i < std::size(self->shown_buildings); ++i) self->shown_buildings[i] = -1;
}

} // namespace civ3::ui
