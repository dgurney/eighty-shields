// The static constructors of the interface's global screens, forms, popups
// and their art, which the C runtime's table of initialisers (0x00680004)
// runs once before WinMain, and the destructors that they give atexit,
// which its exit calls on each walk of its callbacks, last registered first.
// Each constructs its global with its class's constructor; the classes'
// own constructors and destructors are written with their classes, or here
// for the classes that only these globals are of.
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/tutorial.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/scroll_bar.h"

#include <cstring>

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(button_construct);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(game_popup_construct);
CIV3_HAND_WRITTEN(right_click_menu_destruct);
CIV3_HAND_WRITTEN(context_menu_destruct);
CIV3_HAND_WRITTEN(history_book_destruct);
CIV3_HAND_WRITTEN(history_book_delete);
CIV3_HAND_WRITTEN(arena_list_destruct);
CIV3_HAND_WRITTEN(diplomacy_form_destruct);
CIV3_HAND_WRITTEN(diplomacy_form_construct);
CIV3_HAND_WRITTEN(right_click_menu_construct);
CIV3_HAND_WRITTEN(notice_popup_construct);
CIV3_HAND_WRITTEN(history_book_construct);
CIV3_HAND_WRITTEN(hall_of_fame_construct);
CIV3_HAND_WRITTEN(hall_of_fame_destruct);
CIV3_HAND_WRITTEN(hall_of_fame_delete);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(advisors_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(campaign_screen_construct);
CIV3_HAND_WRITTEN(credits_construct);
CIV3_HAND_WRITTEN(campaign_screen_destruct);
CIV3_HAND_WRITTEN(credits_destruct);
CIV3_HAND_WRITTEN(game_menu_destruct);
CIV3_HAND_WRITTEN(replay_screen_destruct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(espionage_screen_destruct);
CIV3_HAND_WRITTEN(culture_advisor_construct);
CIV3_HAND_WRITTEN(demographics_construct);
CIV3_HAND_WRITTEN(era_splash_construct);
CIV3_HAND_WRITTEN(espionage_screen_construct);
CIV3_HAND_WRITTEN(foreign_advisor_construct);
CIV3_HAND_WRITTEN(game_menu_construct);
CIV3_HAND_WRITTEN(wonders_screen_construct);
CIV3_HAND_WRITTEN(main_screen_construct);
CIV3_HAND_WRITTEN(menu_unit_items_construct);
CIV3_HAND_WRITTEN(domestic_advisor_construct);
CIV3_HAND_WRITTEN(military_advisor_construct);
CIV3_HAND_WRITTEN(palace_view_construct);
CIV3_HAND_WRITTEN(replay_screen_construct);
CIV3_HAND_WRITTEN(map_view_construct);
CIV3_HAND_WRITTEN(list_box_construct);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(trade_construct);
CIV3_HAND_WRITTEN(spaceship_screen_construct);
CIV3_HAND_WRITTEN(tile_info_construct);
CIV3_HAND_WRITTEN(tutorial_construct);
CIV3_HAND_WRITTEN(science_advisor_construct);
CIV3_HAND_WRITTEN(unused_form_construct);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(wonder_movie_construct);

CIV3_HAND_WRITTEN(game_popup_destruct);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(popup_choices_destruct_members);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(name_list_base_destruct);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(button_base_destruct);
CIV3_HAND_WRITTEN(arena_destruct);
CIV3_HAND_WRITTEN(tutorial_popup_destruct);
CIV3_HAND_WRITTEN(notice_popup_destruct);
CIV3_HAND_WRITTEN(culture_advisor_destruct);
CIV3_HAND_WRITTEN(demographics_destruct);
CIV3_HAND_WRITTEN(domestic_advisor_destruct);
CIV3_HAND_WRITTEN(era_splash_destruct);
CIV3_HAND_WRITTEN(unused_form_destruct);
CIV3_HAND_WRITTEN(foreign_advisor_destruct);
CIV3_HAND_WRITTEN(military_advisor_destruct);
CIV3_HAND_WRITTEN(science_advisor_destruct);
CIV3_HAND_WRITTEN(spaceship_screen_destruct);
CIV3_HAND_WRITTEN(tech_tree_destruct);
CIV3_HAND_WRITTEN(tile_info_destruct);
CIV3_HAND_WRITTEN(trade_destruct);
CIV3_HAND_WRITTEN(tutorial_destruct);
CIV3_HAND_WRITTEN(wonder_movie_destruct);
CIV3_HAND_WRITTEN(wonders_screen_destruct);

namespace {

namespace globals = civ3::globals;
namespace entries = civ3::entries;
using civ3::gaddr;
using civ3::Sprite;

uint32_t at_exit(rc::Cpu& c, uint32_t destroy) { return civ3::call(c, civ3_atexit, {destroy}); }

// A global constructed by its class's constructor (thiscall, no arguments).
uint32_t object(rc::Cpu& c, rc::HostFn construct, uint32_t global, uint32_t destroy) {
	civ3::call_method(c, construct, global);
	return at_exit(c, destroy);
}
uint32_t game_popup(rc::Cpu& c, uint32_t global, uint32_t destroy) {
	return object(c, civ3_game_popup_construct, global, destroy);
}
uint32_t sprite(rc::Cpu& c, uint32_t global, uint32_t destroy) { return object(c, civ3_sprite_construct, global, destroy); }

// A sprite's destructor, inlined: the sprite's own vtable put back over a
// derived one's, then its release.
void destruct_sprite(rc::Cpu& c, Sprite s) {
	s.vtable() = globals::sprite_vtable;
	civ3::call_method(c, civ3_sprite_release, s.addr);
}
uint32_t destroy_sprite(rc::Cpu& c, uint32_t global) {
	destruct_sprite(c, Sprite(c, global));
	return c.eax;
}

// The destructors of the scenario screen's statics, each guarded by a bit of
// its own, which it sets as it runs: the exit runs it again where a later
// destructor calls exit and starts the walk of the callbacks again
// (engine_cursor_sprite_destroy's comment in overrides.toml says how).
bool first_time(rc::Cpu& c, uint32_t guard, uint8_t bit) {
	const uint8_t done = rc::rd8(c.mem, guard);
	if (done & bit) return false;
	rc::wr8(c.mem, guard, static_cast<uint8_t>(done | bit));
	return true;
}
uint32_t destroy_guarded_sprite(rc::Cpu& c, uint32_t guard, uint8_t bit, uint32_t global) {
	if (!first_time(c, guard, bit)) return c.eax;
	Sprite(c, global).vtable() = globals::sprite_vtable;
	return civ3::call_method(c, civ3_sprite_release, global);
}
// A name list's destructor, inlined: the destructor of its virtual base's
// arena part, which gives the object arena back.
uint32_t destroy_guarded_list(rc::Cpu& c, uint32_t guard, uint8_t bit, uint32_t global) {
	if (!first_time(c, guard, bit)) return c.eax;
	const civ3::NameList list(c, global);
	civ3::call_method(c, civ3_arena_list_destruct, list.base_vtable().addr);
	const uint32_t arena = list.base_arena();
	list.base_vtable() = globals::arena_object_vtable;
	rc::wr32(c.mem, globals::object_arena, arena);
	return arena;
}

// One of the 22 sprites that nothing but their constructors and
// destructors use.
uint32_t unused_popup_sprite(uint32_t i) { return globals::unused_popup_sprites + i * Sprite::size; }

} // namespace

// The Civilopedia's form and the eight sprites of its books' covers.
CIV3_CDECL(civilopedia_initialize) {
	civ3::direct<civ3::ui::civilopedia_construct>(c, civ3::Civilopedia(c, globals::civilopedia));
	return at_exit(c, entries::civilopedia_destroy);
}
CIV3_CDECL(civilopedia_destroy) {
	civ3::direct<civ3::ui::civilopedia_destruct>(c, civ3::Civilopedia(c, globals::civilopedia));
	return c.eax;
}
CIV3_CDECL(civilopedia_covers_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(globals::civilopedia_covers),
	                                                        Sprite::size, 8, entries::sprite_construct,
	                                                        entries::sprite_destruct);
	return at_exit(c, entries::civilopedia_covers_destroy);
}
CIV3_CDECL(civilopedia_covers_destroy) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(globals::civilopedia_covers),
	                                                       Sprite::size, 8, entries::sprite_destruct);
	return 0;
}

// The screens and forms, constructed by their classes' constructors.
CIV3_CDECL(advisors_initialize) { return object(c, civ3_advisors_construct, globals::advisors, entries::advisors_destroy); }
CIV3_CDECL(advisors_destroy) { civ3::direct<civ3::ui::advisors_destruct>(c, civ3::AdvisorsForm(c, globals::advisors)); return c.eax; }
CIV3_CDECL(campaign_screen_initialize) { return object(c, civ3_campaign_screen_construct, globals::campaign_screen, entries::campaign_screen_destroy); }
CIV3_CDECL(main_screen_initialize) { return object(c, civ3_main_screen_construct, globals::main_screen, entries::main_screen_destroy); }
CIV3_CDECL(menu_unit_items_initialize) { return object(c, civ3_menu_unit_items_construct, globals::menu_unit_items, entries::menu_unit_items_destroy); }
CIV3_CDECL(credits_initialize) { return object(c, civ3_credits_construct, globals::credits, entries::credits_destroy); }
CIV3_CDECL(culture_advisor_initialize) { return object(c, civ3_culture_advisor_construct, globals::culture_advisor, entries::culture_advisor_destroy); }
CIV3_CDECL(demographics_initialize) { return object(c, civ3_demographics_construct, globals::demographics, entries::demographics_destroy); }
CIV3_CDECL(domestic_advisor_initialize) { return object(c, civ3_domestic_advisor_construct, globals::domestic_advisor, entries::domestic_advisor_destroy); }
CIV3_CDECL(era_splash_initialize) { return object(c, civ3_era_splash_construct, globals::era_splash, entries::era_splash_destroy); }
CIV3_CDECL(espionage_screen_initialize) { return object(c, civ3_espionage_screen_construct, globals::espionage_screen, entries::espionage_screen_destroy); }
CIV3_CDECL(unused_form_initialize) { return object(c, civ3_unused_form_construct, globals::unused_form, entries::unused_form_destroy); }
CIV3_CDECL(foreign_advisor_initialize) { return object(c, civ3_foreign_advisor_construct, globals::foreign_advisor, entries::foreign_advisor_destroy); }
CIV3_CDECL(game_menu_initialize) { return object(c, civ3_game_menu_construct, globals::game_menu, entries::game_menu_destroy); }
CIV3_CDECL(military_advisor_initialize) { return object(c, civ3_military_advisor_construct, globals::military_advisor, entries::military_advisor_destroy); }
CIV3_CDECL(palace_view_initialize) { return object(c, civ3_palace_view_construct, globals::palace_view, entries::palace_view_destroy); }
CIV3_CDECL(replay_screen_initialize) { return object(c, civ3_replay_screen_construct, globals::replay_screen, entries::replay_screen_destroy); }
CIV3_CDECL(science_advisor_initialize) { return object(c, civ3_science_advisor_construct, globals::science_advisor, entries::science_advisor_destroy); }
CIV3_CDECL(spaceship_screen_initialize) { return object(c, civ3_spaceship_screen_construct, globals::spaceship_screen, entries::spaceship_screen_destroy); }
CIV3_CDECL(tile_info_initialize) { return object(c, civ3_tile_info_construct, globals::tile_info, entries::tile_info_destroy); }
CIV3_CDECL(trade_advisor_initialize) { return object(c, civ3_trade_construct, globals::trade_advisor, entries::trade_advisor_destroy); }
CIV3_CDECL(tutorial_initialize) { return object(c, civ3_tutorial_construct, globals::tutorial, entries::tutorial_destroy); }
CIV3_CDECL(wonder_movie_initialize) { return object(c, civ3_wonder_movie_construct, globals::wonder_movie, entries::wonder_movie_destroy); }
CIV3_CDECL(wonders_screen_initialize) { return object(c, civ3_wonders_screen_construct, globals::wonders_screen, entries::wonders_screen_destroy); }

// The credits' screen: its forms, buttons, sprite, surface and timer, the
// vtables of its window and surface, the stack and the dwords at 0x574
// clear, and its top at 0x54.
CIV3_THISCALL(credits_construct, 0) {
	const civ3::Credits credits(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, credits.addr);
	civ3::direct<civ3::ui::button_construct>(c, credits.button_59c());
	civ3::call_method(c, civ3_sprite_construct, credits.sprite_1498().addr);
	civ3::call_method(c, civ3_form_construct, credits.form_14c4().addr);
	civ3::call_method(c, civ3_surface_construct, credits.surface_1a3c().addr);
	civ3::direct<civ3::ui::button_construct>(c, credits.button_1cf4());
	civ3::call_method(c, civ3_timer_construct, credits.addr + offsetof(civ3::CreditsLayout, timer));
	credits.form().window().vtable() = globals::credits_vtable;
	credits.form().surface().vtable() = globals::credits_part_vtable;
	for (uint32_t i = 0; i < decltype(credits.stack())::count; ++i) credits.stack()[i] = 0;
	for (uint32_t i = 0; i < decltype(credits.sprites())::count; ++i) credits.sprites()[i] = 0;
	credits.count() = 0;
	credits.scrolled() = 0x54;
	return credits.addr;
}

// The replay screen (globals::replay_screen): its form, its background
// sprite, its buttons' five arrays of three sprites, its progress bar's,
// its picker with the screen's picker vtable, its event list, Exit button,
// location check box and map view; its own vtables, the popup form and
// its popup not shown.
CIV3_THISCALL(replay_screen_construct, 0) {
	const civ3::ReplayScreen screen(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, screen.addr);
	civ3::call_method(c, civ3_sprite_construct, screen.background().addr);
	for (uint32_t k = 0; k < 5; ++k)
		civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(screen.buttons()[3 * k].addr), Sprite::size, 3,
		                                                        civ3::entries::sprite_construct, civ3::entries::sprite_destruct);
	civ3::call_method(c, civ3_sprite_construct, screen.progress().addr);
	civ3::call_method(c, civ3_picker_construct, screen.picker().addr);
	screen.the_picker().vtable() = globals::replay_picker_vtable;
	civ3::call_method(c, civ3_list_box_construct, screen.events().addr, {1});
	civ3::direct<civ3::ui::button_construct>(c, screen.exit());
	civ3::direct<civ3::ui::check_box_construct>(c, screen.locate(), 1u);
	civ3::call_method(c, civ3_map_view_construct, screen.view().addr);
	screen.form().window().vtable() = globals::replay_screen_vtable;
	screen.form().surface().vtable() = globals::replay_screen_part_vtable;
	screen.popup_form() = civ3::call(c, civ3_get_popup_form);
	screen.popup_open() = 0;
	return screen.addr;
}

// The victory status screen (globals::victory_status): its form, two sprites,
// its scroll bar and button, and its two pickers, each the picker's object
// with the screen's picker vtable; then its own vtables.
CIV3_THISCALL(victory_status_picker_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_picker_construct, self);
	rc::wr32(c.mem, self, globals::victory_status_picker_vtable);
	return self;
}
CIV3_THISCALL(victory_status_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_form_construct, self);
	civ3::call_method(c, civ3_sprite_construct, self + 0x588);
	civ3::call_method(c, civ3_sprite_construct, self + 0x5b4);
	civ3::call_method(c, civ3_scroll_bar_construct, self + 0x5f8);
	civ3::call_method(c, civ3_button_construct, self + 0x19b8);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(self + 0x2090), 0x34c4, 2,
	                                                        entries::victory_status_picker_construct,
	                                                        entries::picker_destruct_thunk);
	rc::wr32(c.mem, self, globals::victory_status_vtable);
	rc::wr32(c.mem, self + 0x274, globals::victory_status_part_vtable);
	return self;
}

// Their destroyers, each its class's destructor on its global.
CIV3_CDECL(campaign_screen_destroy) { return civ3::call_method(c, civ3_campaign_screen_destruct, globals::campaign_screen); }
CIV3_CDECL(credits_destroy) { return civ3::call_method(c, civ3_credits_destruct, globals::credits); }
CIV3_CDECL(espionage_screen_destroy) { return civ3::call_method(c, civ3_espionage_screen_destruct, globals::espionage_screen); }
CIV3_CDECL(game_menu_destroy) { return civ3::call_method(c, civ3_game_menu_destruct, globals::game_menu); }
CIV3_CDECL(replay_screen_destroy) { return civ3::call_method(c, civ3_replay_screen_destruct, globals::replay_screen); }
CIV3_CDECL(popup_form_destroy) { return civ3::call_method(c, civ3_game_popup_destruct, globals::popup_form); }
CIV3_CDECL(notice_popup_destroy) { return civ3::call_method(c, civ3_notice_popup_destruct, globals::notice_popup); }
CIV3_CDECL(culture_advisor_destroy) { return civ3::call_method(c, civ3_culture_advisor_destruct, globals::culture_advisor); }
CIV3_CDECL(demographics_destroy) { return civ3::call_method(c, civ3_demographics_destruct, globals::demographics); }
CIV3_CDECL(domestic_advisor_destroy) { return civ3::call_method(c, civ3_domestic_advisor_destruct, globals::domestic_advisor); }
CIV3_CDECL(era_splash_destroy) { return civ3::call_method(c, civ3_era_splash_destruct, globals::era_splash); }
CIV3_CDECL(unused_form_destroy) { return civ3::call_method(c, civ3_unused_form_destruct, globals::unused_form); }
CIV3_CDECL(foreign_advisor_destroy) { return civ3::call_method(c, civ3_foreign_advisor_destruct, globals::foreign_advisor); }
CIV3_CDECL(military_advisor_destroy) { return civ3::call_method(c, civ3_military_advisor_destruct, globals::military_advisor); }
CIV3_CDECL(science_advisor_destroy) { return civ3::call_method(c, civ3_science_advisor_destruct, globals::science_advisor); }
CIV3_CDECL(spaceship_screen_destroy) { return civ3::call_method(c, civ3_spaceship_screen_destruct, globals::spaceship_screen); }
CIV3_CDECL(tech_tree_static_destruct) { return civ3::call_method(c, civ3_tech_tree_destruct, globals::tech_tree); }
CIV3_CDECL(tile_info_destroy) { return civ3::call_method(c, civ3_tile_info_destruct, globals::tile_info); }
CIV3_CDECL(trade_advisor_destroy) { return civ3::call_method(c, civ3_trade_destruct, globals::trade_advisor); }
CIV3_CDECL(tutorial_destroy) { return civ3::call_method(c, civ3_tutorial_destruct, globals::tutorial); }
CIV3_CDECL(wonder_movie_destroy) { return civ3::call_method(c, civ3_wonder_movie_destruct, globals::wonder_movie); }
CIV3_CDECL(wonders_screen_destroy) { return civ3::call_method(c, civ3_wonders_screen_destruct, globals::wonders_screen); }

// The game's popups.
CIV3_CDECL(popup_form_initialize) { return game_popup(c, globals::popup_form, entries::popup_form_destroy); }
CIV3_CDECL(unused_game_popup_a_initialize) { return game_popup(c, globals::unused_game_popup_a, entries::unused_game_popup_a_destroy); }
CIV3_CDECL(unused_game_popup_b_initialize) { return game_popup(c, globals::unused_game_popup_b, entries::unused_game_popup_b_destroy); }
CIV3_CDECL(stealth_target_popup_initialize) { return game_popup(c, globals::stealth_target_popup, entries::stealth_target_popup_destroy); }
CIV3_CDECL(telepad_popup_initialize) { return game_popup(c, globals::telepad_popup, entries::telepad_popup_destroy); }
CIV3_CDECL(popup_initialize) { return game_popup(c, globals::popup, entries::popup_destroy); }

// The 22 unused sprites, in the table's order, the last first.
CIV3_CDECL(unused_popup_sprite_21_initialize) { return sprite(c, unused_popup_sprite(21), entries::unused_popup_sprite_21_destroy); }
CIV3_CDECL(unused_popup_sprite_20_initialize) { return sprite(c, unused_popup_sprite(20), entries::unused_popup_sprite_20_destroy); }
CIV3_CDECL(unused_popup_sprite_19_initialize) { return sprite(c, unused_popup_sprite(19), entries::unused_popup_sprite_19_destroy); }
CIV3_CDECL(unused_popup_sprite_18_initialize) { return sprite(c, unused_popup_sprite(18), entries::unused_popup_sprite_18_destroy); }
CIV3_CDECL(unused_popup_sprite_17_initialize) { return sprite(c, unused_popup_sprite(17), entries::unused_popup_sprite_17_destroy); }
CIV3_CDECL(unused_popup_sprite_16_initialize) { return sprite(c, unused_popup_sprite(16), entries::unused_popup_sprite_16_destroy); }
CIV3_CDECL(unused_popup_sprite_15_initialize) { return sprite(c, unused_popup_sprite(15), entries::unused_popup_sprite_15_destroy); }
CIV3_CDECL(unused_popup_sprite_14_initialize) { return sprite(c, unused_popup_sprite(14), entries::unused_popup_sprite_14_destroy); }
CIV3_CDECL(unused_popup_sprite_13_initialize) { return sprite(c, unused_popup_sprite(13), entries::unused_popup_sprite_13_destroy); }
CIV3_CDECL(unused_popup_sprite_12_initialize) { return sprite(c, unused_popup_sprite(12), entries::unused_popup_sprite_12_destroy); }
CIV3_CDECL(unused_popup_sprite_11_initialize) { return sprite(c, unused_popup_sprite(11), entries::unused_popup_sprite_11_destroy); }
CIV3_CDECL(unused_popup_sprite_10_initialize) { return sprite(c, unused_popup_sprite(10), entries::unused_popup_sprite_10_destroy); }
CIV3_CDECL(unused_popup_sprite_9_initialize) { return sprite(c, unused_popup_sprite(9), entries::unused_popup_sprite_9_destroy); }
CIV3_CDECL(unused_popup_sprite_8_initialize) { return sprite(c, unused_popup_sprite(8), entries::unused_popup_sprite_8_destroy); }
CIV3_CDECL(unused_popup_sprite_7_initialize) { return sprite(c, unused_popup_sprite(7), entries::unused_popup_sprite_7_destroy); }
CIV3_CDECL(unused_popup_sprite_6_initialize) { return sprite(c, unused_popup_sprite(6), entries::unused_popup_sprite_6_destroy); }
CIV3_CDECL(unused_popup_sprite_5_initialize) { return sprite(c, unused_popup_sprite(5), entries::unused_popup_sprite_5_destroy); }
CIV3_CDECL(unused_popup_sprite_4_initialize) { return sprite(c, unused_popup_sprite(4), entries::unused_popup_sprite_4_destroy); }
CIV3_CDECL(unused_popup_sprite_3_initialize) { return sprite(c, unused_popup_sprite(3), entries::unused_popup_sprite_3_destroy); }
CIV3_CDECL(unused_popup_sprite_2_initialize) { return sprite(c, unused_popup_sprite(2), entries::unused_popup_sprite_2_destroy); }
CIV3_CDECL(unused_popup_sprite_1_initialize) { return sprite(c, unused_popup_sprite(1), entries::unused_popup_sprite_1_destroy); }
CIV3_CDECL(unused_popup_sprite_0_initialize) { return sprite(c, unused_popup_sprite(0), entries::unused_popup_sprite_0_destroy); }
CIV3_CDECL(unused_popup_sprite_0_destroy) { return destroy_sprite(c, unused_popup_sprite(0)); }
CIV3_CDECL(unused_popup_sprite_1_destroy) { return destroy_sprite(c, unused_popup_sprite(1)); }
CIV3_CDECL(unused_popup_sprite_2_destroy) { return destroy_sprite(c, unused_popup_sprite(2)); }
CIV3_CDECL(unused_popup_sprite_3_destroy) { return destroy_sprite(c, unused_popup_sprite(3)); }
CIV3_CDECL(unused_popup_sprite_4_destroy) { return destroy_sprite(c, unused_popup_sprite(4)); }
CIV3_CDECL(unused_popup_sprite_5_destroy) { return destroy_sprite(c, unused_popup_sprite(5)); }
CIV3_CDECL(unused_popup_sprite_6_destroy) { return destroy_sprite(c, unused_popup_sprite(6)); }
CIV3_CDECL(unused_popup_sprite_7_destroy) { return destroy_sprite(c, unused_popup_sprite(7)); }
CIV3_CDECL(unused_popup_sprite_8_destroy) { return destroy_sprite(c, unused_popup_sprite(8)); }
CIV3_CDECL(unused_popup_sprite_9_destroy) { return destroy_sprite(c, unused_popup_sprite(9)); }
CIV3_CDECL(unused_popup_sprite_10_destroy) { return destroy_sprite(c, unused_popup_sprite(10)); }
CIV3_CDECL(unused_popup_sprite_11_destroy) { return destroy_sprite(c, unused_popup_sprite(11)); }
CIV3_CDECL(unused_popup_sprite_12_destroy) { return destroy_sprite(c, unused_popup_sprite(12)); }
CIV3_CDECL(unused_popup_sprite_13_destroy) { return destroy_sprite(c, unused_popup_sprite(13)); }
CIV3_CDECL(unused_popup_sprite_14_destroy) { return destroy_sprite(c, unused_popup_sprite(14)); }
CIV3_CDECL(unused_popup_sprite_15_destroy) { return destroy_sprite(c, unused_popup_sprite(15)); }
CIV3_CDECL(unused_popup_sprite_16_destroy) { return destroy_sprite(c, unused_popup_sprite(16)); }
CIV3_CDECL(unused_popup_sprite_17_destroy) { return destroy_sprite(c, unused_popup_sprite(17)); }
CIV3_CDECL(unused_popup_sprite_18_destroy) { return destroy_sprite(c, unused_popup_sprite(18)); }
CIV3_CDECL(unused_popup_sprite_19_destroy) { return destroy_sprite(c, unused_popup_sprite(19)); }
CIV3_CDECL(unused_popup_sprite_20_destroy) { return destroy_sprite(c, unused_popup_sprite(20)); }
CIV3_CDECL(unused_popup_sprite_21_destroy) { return destroy_sprite(c, unused_popup_sprite(21)); }

// The scenario screen's art: the frame of its list (Art\Scenario Mgmt's
// SCENARIO POP UP.PCX), its background and art\file.pcx's icons, and its
// three lists of files.
CIV3_CDECL(scenario_pane_middle_initialize) {
	return object(c, civ3_surface_construct, globals::scenario_pane_middle, entries::scenario_pane_middle_destroy);
}
CIV3_CDECL(scenario_pane_middle_destroy) {
	if (!first_time(c, globals::scenario_statics_destroyed, 0x01)) return c.eax;
	return civ3::call_method(c, civ3_surface_destruct, globals::scenario_pane_middle);
}
CIV3_CDECL(scenario_background_initialize) { return sprite(c, globals::scenario_background, entries::scenario_background_destroy); }
CIV3_CDECL(scenario_background_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x02, globals::scenario_background); }
CIV3_CDECL(scenario_pane_bottom_initialize) { return sprite(c, globals::scenario_pane_bottom, entries::scenario_pane_bottom_destroy); }
CIV3_CDECL(scenario_pane_bottom_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x04, globals::scenario_pane_bottom); }
CIV3_CDECL(scenario_pane_bottom_left_initialize) { return sprite(c, globals::scenario_pane_bottom_left, entries::scenario_pane_bottom_left_destroy); }
CIV3_CDECL(scenario_pane_bottom_left_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x08, globals::scenario_pane_bottom_left); }
CIV3_CDECL(scenario_pane_bottom_right_initialize) { return sprite(c, globals::scenario_pane_bottom_right, entries::scenario_pane_bottom_right_destroy); }
CIV3_CDECL(scenario_pane_bottom_right_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x10, globals::scenario_pane_bottom_right); }
CIV3_CDECL(scenario_pane_left_initialize) { return sprite(c, globals::scenario_pane_left, entries::scenario_pane_left_destroy); }
CIV3_CDECL(scenario_pane_left_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x20, globals::scenario_pane_left); }
CIV3_CDECL(scenario_pane_right_initialize) { return sprite(c, globals::scenario_pane_right, entries::scenario_pane_right_destroy); }
CIV3_CDECL(scenario_pane_right_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x40, globals::scenario_pane_right); }
CIV3_CDECL(scenario_pane_top_initialize) { return sprite(c, globals::scenario_pane_top, entries::scenario_pane_top_destroy); }
CIV3_CDECL(scenario_pane_top_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed, 0x80, globals::scenario_pane_top); }
CIV3_CDECL(scenario_pane_top_left_initialize) { return sprite(c, globals::scenario_pane_top_left, entries::scenario_pane_top_left_destroy); }
CIV3_CDECL(scenario_pane_top_left_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed_2, 0x01, globals::scenario_pane_top_left); }
CIV3_CDECL(scenario_pane_top_right_initialize) { return sprite(c, globals::scenario_pane_top_right, entries::scenario_pane_top_right_destroy); }
CIV3_CDECL(scenario_pane_top_right_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed_2, 0x02, globals::scenario_pane_top_right); }
CIV3_CDECL(scenario_icon_bic_initialize) { return sprite(c, globals::scenario_icon_bic, entries::scenario_icon_bic_destroy); }
CIV3_CDECL(scenario_icon_bic_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed_2, 0x04, globals::scenario_icon_bic); }
CIV3_CDECL(scenario_icon_bix_initialize) { return sprite(c, globals::scenario_icon_bix, entries::scenario_icon_bix_destroy); }
CIV3_CDECL(scenario_icon_bix_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed_2, 0x08, globals::scenario_icon_bix); }
CIV3_CDECL(scenario_icon_file_initialize) { return sprite(c, globals::scenario_icon_file, entries::scenario_icon_file_destroy); }
CIV3_CDECL(scenario_icon_file_destroy) { return destroy_guarded_sprite(c, globals::scenario_statics_destroyed_2, 0x10, globals::scenario_icon_file); }
// The lists, complete objects.
CIV3_CDECL(scenario_list_bic_initialize) {
	civ3::direct<civ3::ui::name_list_construct>(c, civ3::NameList(c, globals::scenario_list_bic), 1);
	return at_exit(c, entries::scenario_list_bic_destroy);
}
CIV3_CDECL(scenario_list_bic_destroy) { return destroy_guarded_list(c, globals::scenario_statics_destroyed_2, 0x20, globals::scenario_list_bic); }
CIV3_CDECL(scenario_list_bix_initialize) {
	civ3::direct<civ3::ui::name_list_construct>(c, civ3::NameList(c, globals::scenario_list_bix), 1);
	return at_exit(c, entries::scenario_list_bix_destroy);
}
CIV3_CDECL(scenario_list_bix_destroy) { return destroy_guarded_list(c, globals::scenario_lists_destroyed, 0x01, globals::scenario_list_bix); }
CIV3_CDECL(scenario_list_biq_initialize) {
	civ3::direct<civ3::ui::name_list_construct>(c, civ3::NameList(c, globals::scenario_list_biq), 1);
	return at_exit(c, entries::scenario_list_biq_destroy);
}
CIV3_CDECL(scenario_list_biq_destroy) { return destroy_guarded_list(c, globals::scenario_lists_destroyed, 0x02, globals::scenario_list_biq); }

// The main screen's right-click menu, a context menu of a class of its own
// whose fields after the context menu's are its scroll by pages
// (right_click_menu_scroll, context_menu_split's): cleared, with its
// direction 1, as a click resets it but for its flag at 0x18
// (main_screen.cpp's reset_menu_scroll).
// Its destructor (0x004d7a70), the context menu's (a tail jump).
CIV3_THISCALL(right_click_menu_destruct, 0) { return civ3::call_method(c, civ3_context_menu_destruct, c.ecx); }

CIV3_THISCALL(right_click_menu_construct, 0) {
	constexpr uint32_t scroll_at = 0x21b4;
	const civ3::ContextMenu menu(c, c.ecx);
	civ3::direct<civ3::ui::context_menu_construct>(c, menu);
	const uint32_t scroll = menu.addr + scroll_at;
	menu.form().window().vtable() = globals::right_click_menu_vtable;
	for (const uint32_t at : {0x00u, 0x0cu, 0x10u, 0x14u}) rc::wr32(c.mem, scroll + at, 0);
	rc::wr8(c.mem, scroll + 0x08, 0);
	menu.form().surface().vtable() = globals::right_click_menu_part_vtable;
	rc::wr32(c.mem, scroll + 0x04, 1);
	return menu.addr;
}
CIV3_CDECL(right_click_menu_initialize) {
	return object(c, civ3_right_click_menu_construct, globals::right_click_menu, entries::right_click_menu_destroy);
}
CIV3_CDECL(right_click_menu_destroy) {
	return civ3::call_method(c, civ3_right_click_menu_destruct, globals::right_click_menu);
}

// The notice popup (notice_popup): a game popup with a timer that closes it
// and a byte of flags.
namespace {
constexpr uint32_t notice_timer_at = civ3::NoticePopup::timer_at, notice_flags_at = civ3::NoticePopup::flags_at;
}
CIV3_THISCALL(notice_popup_construct, 0) {
	const civ3::GamePopup popup(c, c.ecx);
	civ3::ui::construct_game_popup(c, 0, popup);
	civ3::call_method(c, civ3_timer_construct, popup.addr + notice_timer_at);
	const civ3::Form form = civ3::Popup(c, popup.addr).form();
	form.window().vtable() = globals::notice_popup_vtable;
	form.surface().vtable() = globals::notice_popup_part_vtable;
	rc::wr8(c.mem, popup.addr + notice_flags_at, 0);
	return popup.addr;
}
CIV3_CDECL(notice_popup_initialize) {
	return object(c, civ3_notice_popup_construct, globals::notice_popup, entries::notice_popup_destroy);
}

// The history book (civ3/include/civ3/ui/history_book.h), a game popup
// with its historians and titles (each a text and whether a book used it),
// its ranks' texts, its picture, its year and its two files as last read,
// all clear.
CIV3_THISCALL(history_book_entry_construct, 0) {
	const civ3::HistoryBookEntry entry(c, c.ecx);
	entry.text() = nullptr;
	entry.used() = 0;
	return c.ecx;
}
CIV3_THISCALL(history_book_construct, 0) {
	const civ3::HistoryBook book(c, c.ecx);
	const civ3::GamePopup popup = book.popup();
	civ3::ui::construct_game_popup(c, 0, popup);
	constexpr uint32_t entry_size = sizeof(civ3::HistoryBookEntryLayout);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(book.historians().addr), entry_size,
	                                                        civ3::HistoryBook::historian_count,
	                                                        entries::history_book_entry_construct,
	                                                        entries::history_book_entry_destruct);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(book.titles().addr), entry_size,
	                                                        civ3::HistoryBook::title_count,
	                                                        entries::history_book_entry_construct,
	                                                        entries::history_book_entry_destruct);
	civ3::call_method(c, civ3_sprite_construct, book.picture().addr);
	const civ3::Form form = popup.popup().form();
	form.window().vtable() = globals::history_book_vtable;
	form.surface().vtable() = globals::history_book_part_vtable;
	civ3::guest_fill(c, book.ranks().addr, 0, civ3::HistoryBook::rank_count * 4);
	book.started() = 0;
	book.year() = 0;
	rc::wr8(c.mem, book.picture_path().addr, 0);
	rc::wr8(c.mem, book.text_path().addr, 0);
	return book.addr;
}
// An entry's destructor (0x0053f3e0): its block freed, and its byte
// cleared, where it has one.
CIV3_THISCALL(history_book_entry_destruct, 0) {
	const civ3::HistoryBookEntry entry(c, c.ecx);
	if (const uint32_t block = entry.text().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(block));
		entry.text() = nullptr;
		entry.used() = 0;
	}
	return c.eax;
}
// Its destructor (0x0053e200): its vtables; the historians', titles' and
// ranks' texts freed, its two files' names cleared; its sprite, its two
// lists of entries (their destructor, from the last), then the game
// popup's, inlined as popup_destruct inlines its members.
CIV3_THISCALL(history_book_destruct, 0) {
	const civ3::HistoryBook book(c, c.ecx);
	const civ3::Form form = book.popup().popup().form();
	form.window().vtable() = globals::history_book_vtable;
	form.surface().vtable() = globals::history_book_part_vtable;
	const auto free_cells = [&](uint32_t at, uint32_t n, uint32_t stride) {
		for (uint32_t k = 0; k < n; ++k)
			if (const uint32_t block = rc::rd32(c.mem, at + stride * k)) {
				civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(block));
				rc::wr32(c.mem, at + stride * k, 0);
			}
	};
	constexpr uint32_t entry_size = sizeof(civ3::HistoryBookEntryLayout);
	free_cells(book.historians().addr, civ3::HistoryBook::historian_count, entry_size);
	free_cells(book.titles().addr, civ3::HistoryBook::title_count, entry_size);
	free_cells(book.ranks().addr, civ3::HistoryBook::rank_count, 4);
	rc::wr8(c.mem, book.picture_path().addr, 0);
	rc::wr8(c.mem, book.text_path().addr, 0);
	book.picture().vtable() = globals::sprite_vtable;
	civ3::call_method(c, civ3_sprite_release, book.picture().addr);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(book.titles().addr), entry_size,
	                                                       civ3::HistoryBook::title_count,
	                                                       entries::history_book_entry_destruct);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(book.historians().addr), entry_size,
	                                                       civ3::HistoryBook::historian_count,
	                                                       entries::history_book_entry_destruct);
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(c, 0, book.popup());
	return c.eax;
}
// Its deleting destructor (0x0053e1e0), and its surface part's thunk
// (0x0053f400, 0x274 into it).
CIV3_THISCALL(history_book_delete, 1) {
	const uint32_t book = c.ecx;
	civ3::call_method(c, civ3_history_book_destruct, book);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(book));
	return book;
}
CIV3_THISCALL(history_book_surface_delete, 1) {
	return civ3::call_method(c, civ3_history_book_delete, c.ecx - 0x274, {A(0)});
}
CIV3_CDECL(history_book_initialize) {
	return object(c, civ3_history_book_construct, globals::history_book, entries::history_book_destroy);
}
CIV3_CDECL(history_book_destroy) { return civ3::call_method(c, civ3_history_book_destruct, globals::history_book); }

// The Hall of Fame's form: its sprites, its button, its two lists of high
// scores, empty, and its scroll bar.
CIV3_THISCALL(hall_of_fame_construct, 0) {
	const civ3::HallOfFame hof(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, hof.addr);
	for (const Sprite s : {hof.background(), hof.unused_1e00(), hof.unused_1e2c()})
		civ3::call_method(c, civ3_sprite_construct, s.addr);
	civ3::direct<civ3::ui::button_construct>(c, hof.button());
	for (const civ3::HighScoreList list : {hof.scores(), hof.shown()}) {
		list.vtable() = globals::high_score_list_vtable;
		list.first().set(0);
		list.cursor().set(0);
	}
	civ3::call_method(c, civ3_scroll_bar_construct, hof.scroll_bar().addr);
	hof.form().window().vtable() = globals::hall_of_fame_vtable;
	hof.form().surface().vtable() = globals::hall_of_fame_part_vtable;
	return hof.addr;
}
CIV3_THISCALL(hall_of_fame_destruct, 0) {
	const civ3::HallOfFame hof(c, c.ecx);
	hof.form().window().vtable() = globals::hall_of_fame_vtable;
	hof.form().surface().vtable() = globals::hall_of_fame_part_vtable;
	// The scroll bar's destructor, inlined with its buttons'.
	const civ3::ScrollBar bar = hof.scroll_bar();
	bar.form().window().vtable() = globals::scroll_bar_vtable;
	bar.form().surface().vtable() = globals::scroll_bar_part_vtable;
	civ3::call_method(c, civ3_scroll_bar_reset, bar.addr);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, bar.last());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, bar.first());
	civ3::call_method(c, civ3_form_destruct, bar.addr);
	// The lists' scores deleted, the later list's first.
	for (const civ3::HighScoreList list : {hof.shown(), hof.scores()}) {
		list.vtable() = globals::high_score_list_vtable;
		list.cursor().set(list.first().get());
		while (list.cursor().get()) {
			list.cursor().set(list.cursor()->next());
			if (const uint32_t score = list.first().get()) civ3::call_virtual(c, score, 0, {1});
			list.first().set(list.cursor().get());
		}
	}
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, hof.button());
	for (const Sprite s : {hof.unused_1e2c(), hof.unused_1e00(), hof.background()}) destruct_sprite(c, s);
	return civ3::call_method(c, civ3_form_destruct, hof.addr);
}
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's, which `this` 0x274 into the form is.
CIV3_THISCALL(hall_of_fame_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_hall_of_fame_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self));
	return self;
}
CIV3_THISCALL(hall_of_fame_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_hall_of_fame_delete, c.ecx - civ3::Form::surface_at, {A(0)});
}
CIV3_CDECL(hall_of_fame_initialize) {
	return object(c, civ3_hall_of_fame_construct, globals::hall_of_fame, entries::hall_of_fame_destroy);
}
CIV3_CDECL(hall_of_fame_destroy) { return civ3::call_method(c, civ3_hall_of_fame_destruct, globals::hall_of_fame); }

// The diplomacy screen's form (civ3/ui/diplomacy_form.cpp has its
// constructor).
CIV3_CDECL(diplomacy_form_initialize) {
	return object(c, civ3_diplomacy_form_construct, globals::diplomacy_form, entries::diplomacy_form_destroy);
}
CIV3_CDECL(diplomacy_form_destroy) { return civ3::call_method(c, civ3_diplomacy_form_destruct, globals::diplomacy_form); }

// The forms that only these globals are of: their constructors, their
// scalar deleting destructors (slot 0 of the window's vtable) and the same
// from their surface part's (slot 0xc), which `this` 0x274 into the form
// is.
CIV3_HAND_WRITTEN(radio_list_construct);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(tile_info_delete);
namespace {
uint32_t delete_with(rc::Cpu& c, rc::HostFn destruct, uint32_t self, uint32_t flags) {
	civ3::call_method(c, destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}
void set_vtables(rc::Cpu& c, uint32_t form, uint32_t window, uint32_t part) {
	const civ3::Form f(c, form);
	f.window().vtable() = window;
	f.surface().vtable() = part;
}
} // namespace

// A form with a sprite (0x580) that nothing else uses.
CIV3_THISCALL(unused_form_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_form_construct, self);
	civ3::call_method(c, civ3_sprite_construct, self + 0x580);
	set_vtables(c, self, globals::unused_form_vtable, globals::unused_form_part_vtable);
	return self;
}
// Its draw (slot 0x58): the form cleared to its surface's colour key, or
// 0xff without a surface, then the advisors' draw.
CIV3_THISCALL(unused_form_draw, 0) {
	const uint32_t self = c.ecx;
	const uint32_t jgl = rc::rd32(c.mem, self + civ3::Form::surface_at + 4);
	civ3::call_method(c, civ3_form_clear, self, {jgl ? civ3::call_virtual(c, jgl, 0xc0) : 0xffu});
	return civ3::call_method(c, civ3_advisor_draw, self);
}
// Its destructor (0x0052bcf0): its vtables, its sprite's, then its form's.
CIV3_THISCALL(unused_form_destruct, 0) {
	const uint32_t self = c.ecx;
	set_vtables(c, self, globals::unused_form_vtable, globals::unused_form_part_vtable);
	rc::wr32(c.mem, self + 0x580, globals::sprite_vtable);
	civ3::call_method(c, civ3_sprite_release, self + 0x580);
	return civ3::call_method(c, civ3_form_destruct, self);
}
CIV3_THISCALL(unused_form_delete, 1) { return delete_with(c, civ3_unused_form_destruct, c.ecx, A(0)); }
CIV3_THISCALL(unused_form_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_unused_form_delete, c.ecx - civ3::Form::surface_at, {A(0)});
}

// The tile's info box: a form with its sprite (0x574) and its button
// (0x5a0).
CIV3_THISCALL(tile_info_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_form_construct, self);
	civ3::call_method(c, civ3_sprite_construct, self + 0x574);
	civ3::direct<civ3::ui::button_construct>(c, civ3::Button(c, self + 0x5a0));
	set_vtables(c, self, globals::tile_info_vtable, globals::tile_info_part_vtable);
	return self;
}
// Its destructor (0x005aa780): its vtables, its button (its destructor
// inlined), its sprite, then its form.
CIV3_THISCALL(tile_info_destruct, 0) {
	const uint32_t self = c.ecx;
	set_vtables(c, self, globals::tile_info_vtable, globals::tile_info_part_vtable);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, civ3::Button(c, self + 0x5a0));
	rc::wr32(c.mem, self + 0x574, globals::sprite_vtable);
	civ3::call_method(c, civ3_sprite_release, self + 0x574);
	return civ3::call_method(c, civ3_form_destruct, self);
}

CIV3_THISCALL(tile_info_delete, 1) { return delete_with(c, civ3_tile_info_destruct, c.ecx, A(0)); }
CIV3_THISCALL(tile_info_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_tile_info_delete, c.ecx - civ3::Form::surface_at, {A(0)});
}
// Its click (slots 0x78 and 0x84), command (slot 0xd4) and key-down (slot 0x8c)
// handlers: a click or Return/Escape sends command 0xa, which resets the form.
CIV3_THISCALL(tile_info_click, 2) { return civ3::call_virtual(c, c.ecx, 0xd4, {0xa}); }
CIV3_THISCALL(tile_info_command, 1) {
	if (A(0) == 0xa) civ3::call_method(c, civ3_form_reset, c.ecx);
	return c.eax;
}
CIV3_THISCALL(tile_info_key_down, 2) {
	if (A(1) == 0xd || A(1) == 0x1b) civ3::call_virtual(c, c.ecx, 0xd4, {0xa});
	return 1;
}

// The wonder's movie: a form with three sprites (0x57c), choices (a radio
// list, 0x714), two buttons (0xdb0 and 0x1484) and the movie's rectangle
// (0x1b5c: left, top, right, bottom).
CIV3_THISCALL(wonder_movie_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_form_construct, self);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(self + 0x57c), Sprite::size, 3,
	                                                        entries::sprite_construct, entries::sprite_destruct);
	civ3::call_method(c, civ3_radio_list_construct, self + 0x714, {1});
	civ3::direct<civ3::ui::button_construct>(c, civ3::Button(c, self + 0xdb0));
	civ3::direct<civ3::ui::button_construct>(c, civ3::Button(c, self + 0x1484));
	set_vtables(c, self, globals::wonder_movie_vtable, globals::wonder_movie_part_vtable);
	const uint32_t rect = self + 0x1b5c;
	rc::wr32(c.mem, rect, 0x15f);
	rc::wr32(c.mem, rect + 4, 0x6d);
	rc::wr32(c.mem, rect + 8, 0x29f);
	rc::wr32(c.mem, rect + 12, 0x1ad);
	return self;
}
// Its destructor (0x005cfec0): its vtables, its buttons (their destructors
// inlined, the last first), its choices' (the radio list's own, its list
// part's and its form's), its sprites, then its form.
CIV3_THISCALL(wonder_movie_destruct, 0) {
	const uint32_t self = c.ecx;
	set_vtables(c, self, globals::wonder_movie_vtable, globals::wonder_movie_part_vtable);
	for (const uint32_t at : {0x1484u, 0xdb0u})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, civ3::Button(c, self + at));
	const uint32_t choices = self + 0x714;
	civ3::ui::radio_list_destruct(c, civ3::Form(c, choices + civ3::RadioList::form_at));
	civ3::call_method(c, civ3_list_part_destruct, choices + civ3::RadioList::base_at);
	civ3::call_method(c, civ3_form_destruct, choices + civ3::RadioList::form_at);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(self + 0x57c), Sprite::size, 3,
	                                                       entries::sprite_destruct);
	return civ3::call_method(c, civ3_form_destruct, self);
}
CIV3_THISCALL(wonder_movie_delete, 1) { return delete_with(c, civ3_wonder_movie_destruct, c.ecx, A(0)); }
CIV3_THISCALL(wonder_movie_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_wonder_movie_delete, c.ecx - civ3::Form::surface_at, {A(0)});
}

// The tutorial: a DataIO whose block is its byte `on`, a byte after it and
// 0x58 bytes of flags (0x1c to 0x77), 0x58 bytes more (0x78), its popup
// (0xd0) with a form (0x2208) and a byte (0x2204), and four dwords at
// 0x2784; all clear, its FOURCC "TUTR".
CIV3_THISCALL(tutorial_construct, 0) {
	const uint32_t self = c.ecx;
	constexpr uint32_t popup_at = 0xd0;
	const civ3::DataIO io(c, self);
	civ3::call_method(c, civ3_dataio_construct, self);
	const civ3::Popup popup = civ3::direct<civ3::ui::popup_construct>(c, civ3::Popup(c, self + popup_at));
	civ3::call_method(c, civ3_form_construct, popup.addr + 0x2138);
	rc::wr8(c.mem, popup.addr + 0x2134, 0);
	set_vtables(c, popup.addr, globals::tutorial_popup_vtable, globals::tutorial_popup_part_vtable);
	io.vtable() = globals::tutorial_vtable;
	rc::wr16(c.mem, self + 0x1c, 0);
	civ3::guest_fill(c, self + 0x20, 0, 0x58);
	civ3::guest_fill(c, self + 0x78, 0, 0x58);
	civ3::guest_fill(c, self + 0x2784, 0, 0x10);
	io.fourcc() = civ3::record_code(c.mem + globals::str_tutr, true);
	const civ3::Tutorial t(c, self);
	io.set_block(c, t, CIV3_SAVED(civ3::Tutorial, on, given));
	return self;
}
// Its destructor (0x005b08d0): its vtable; its four dwords' blocks freed
// where its byte `on` is set, which it clears; its popup's destructor (the
// game popup's, inlined as popup_destruct inlines its members), then its
// DataIO's.
CIV3_THISCALL(tutorial_destruct, 0) {
	const uint32_t self = c.ecx;
	civ3::DataIO(c, self).vtable() = globals::tutorial_vtable;
	if (rc::rd8(c.mem, self + 0x1c)) {
		for (uint32_t k = 0; k < 4; ++k) {
			civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(rc::rd32(c.mem, self + 0x2784 + 4 * k)));
			rc::wr32(c.mem, self + 0x2784 + 4 * k, 0);
		}
		rc::wr8(c.mem, self + 0x1c, 0);
	}
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(c, 0, civ3::GamePopup(c, self + 0xd0));
	return civ3::call_method(c, civ3_dataio_destruct, self);
}
CIV3_THISCALL(tutorial_delete, 1) { return delete_with(c, civ3_tutorial_destruct, c.ecx, A(0)); }
// The tutorial's popup's destructor and deleting destructor (its vtable's
// slot 0): its form at 0x2138, then the popup's own destructor, which the
// original inlines.
CIV3_THISCALL(tutorial_popup_destruct, 0) {
	constexpr uint32_t depth = 0x14;
	const uint32_t self = c.ecx;
	civ3::method_at(c, depth, civ3_form_destruct, self + 0x2138);
	set_vtables(c, self, globals::popup_base_vtable, globals::popup_part_base_vtable);
	civ3::method_at(c, depth, civ3_popup_reset, self);
	civ3::method_at(c, depth, civ3_table_destruct, self + 0x1f1c);
	civ3::method_at(c, depth, civ3_popup_choices_destruct_members, self + 0x1674);
	civ3::method_at(c, depth, civ3_list_part_destruct, self + 0x1bec);
	civ3::method_at(c, depth, civ3_form_destruct, self + 0x1674);
	// Its two lists of names, at 0x1418 and 0x13e8: the list's vtables, its
	// clear and its base's end, whose arena the global's again.
	for (const uint32_t list : {self + 0x1418, self + 0x13e8}) {
		rc::wr32(c.mem, list, globals::name_list_vtable);
		rc::wr32(c.mem, list + 4 + rc::rd32(c.mem, rc::rd32(c.mem, list + 4) + 4), globals::name_list_vbase_vtable);
		civ3::method_at(c, depth, civ3_name_list_clear, list);
		rc::wr32(c.mem, list + 0x14, 0);
		civ3::method_at(c, depth, civ3_name_list_base_destruct, list + 0x1c);
		rc::wr32(c.mem, list + 0x28, globals::arena_object_vtable);
		rc::wr32(c.mem, globals::object_arena, rc::rd32(c.mem, list + 0x2c));
	}
	rc::wr32(c.mem, self + 0x13a8, globals::sprite_vtable);
	civ3::method_at(c, depth, civ3_sprite_release, self + 0x13a8);
	for (const uint32_t button : {self + 0xcb0, self + 0x5dc}) {
		set_vtables(c, button, globals::button_vtable, globals::button_part_vtable);
		civ3::method_at(c, depth, civ3_button_destruct_members, button);
		civ3::method_at(c, depth, civ3_button_base_destruct, button);
	}
	civ3::method_at(c, depth, civ3_arena_destruct, self + 0x5a4);
	return civ3::method_at(c, depth, civ3_form_destruct, self);
}
CIV3_THISCALL(tutorial_popup_delete, 1) { return delete_with(c, civ3_tutorial_popup_destruct, c.ecx, A(0)); }
