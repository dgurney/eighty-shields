// The production popups and wonders (#331): the confirmation of a switch of
// production, another player's wonder begun, as the travelers report it on
// the main screen, and a player's golden age once its great wonders cover
// every trait of its civilization.
//
// The original reads the players' fields at their players_ globals, indexed
// by the player, as the tester keeps them.

#include "platform/timer.h"
#include "platform/cp1252.h"
#include "civ3/net/poll.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_link);
CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(main_gui_show_notice);
CIV3_HAND_WRITTEN(advisors_open);
CIV3_HAND_WRITTEN(player_start_golden_age);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(aerial_view_open);
CIV3_HAND_WRITTEN(player_leader_gender);
CIV3_HAND_WRITTEN(government_leader_title);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(player_unit_cost);
CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_set_parent);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(text_param_list);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(unit_icon_index);
CIV3_HAND_WRITTEN(popup_picture_set);
CIV3_HAND_WRITTEN(main_screen_show_tile);

namespace {

using civ3::Field;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The game's preference of the travelers' reports (Game::preferences [likely]).
constexpr uint32_t travelers_reports = 0x4000000;
// The main screen's popup, at 0x1668c, whose text slot the report uses, and
// its message log, at 0x5450 (globals::main_gui).
constexpr uint32_t main_screen_popup = 0x1668c, main_screen_log = 0x5450;
// The culture advisor's index among the advisors [likely].
constexpr uint32_t foreign_advisor = 3, culture_advisor = 4;
// The civilization's traits (its vtable's slot 0 asks of each) and the
// great wonders' characteristic each needs.
constexpr uint32_t trait_count = 8;
constexpr uint32_t trait_wonder_kind[trait_count] = {2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800};

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
civ3::biq::Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<civ3::biq::Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}

} // namespace

// The summary's callback of a travelers' report: the culture advisor opened
// unless the summary was closed [likely].
CIV3_CDECL(summary_open_culture_advisor) {
	if (!A(0)) civ3::call_method(c, civ3_advisors_open, civ3::globals::advisors, {culture_advisor});
	return c.eax;
}

// The same of a civilization destroyed (main_screen_civ_destroyed's): the
// foreign advisor.
CIV3_CDECL(summary_open_foreign_advisor) {
	if (!A(0)) civ3::call_method(c, civ3_advisors_open, civ3::globals::advisors, {foreign_advisor});
	return c.eax;
}

namespace civ3::cities {

// Whether the city switches its production to (type, id): not to what it
// builds, nor to what it cannot build; for another than the screen's
// player, or with no more shields toward its order than the new one costs,
// yes; else as the screen's player answers the popup of the shields it
// loses (CONFIRMSWITCH), a game popup on the frame (the unit's with its
// destructor inlined).
bool confirm_production_switch(rc::Cpu& c, City city, int32_t type, int32_t id) {
	constexpr uint32_t depth = 0x4d98;
	const uint32_t entry = c.esp;
	const gaddr<int32_t> first_type(entry - 0x4d80), first_id(entry - 0x4d84);
	const gaddr<int32_t> unit_type_at(entry - 0x4d78), unit_id_at(entry - 0x4d7c);
	if (type == city.order().type() && id == city.order().id()) return false;
	if (int32_t{city.owner()} != Field<int32_t>(c.mem, globals::screen_player)) return true;
	const uint32_t owner = player(c, city.owner()).addr;
	const auto toward = [&](gaddr<int32_t> t, gaddr<int32_t> i) {
		const int32_t shields = city.shields();
		direct_at<get_order>(c, depth, city, t, i);
		const int32_t extra = Field<int32_t>(c.mem, t.addr) == City::improvement ? city.extra_shields().get() : 0;
		const int32_t sum = static_cast<int32_t>(u32(extra) + u32(shields));
		return sum < 0 ? 0 : sum;
	};
	const auto ask = [&](uint32_t popup, uint32_t name, gaddr<int32_t> t, gaddr<int32_t> i, auto cost, auto destroy) {
		ui::construct_game_popup(c, depth, GamePopup(c, popup));
		call_at(c, depth, civ3_text_param_string, {0, name, none, none});
		const int32_t lost = static_cast<int32_t>(u32(toward(t, i)) - u32(cost()));
		call_at(c, depth, civ3_text_param_int, {0, u32(lost)});
		virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_confirmswitch, none, 0, 0, 0});
		const bool yes = method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 0;
		destroy(GamePopup(c, popup));
		return yes;
	};
	if (type == City::unit) {
		if (!direct_at<can_build_unit>(c, depth, city, id, true, 1, false)) return false;
		const auto cost = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_player_unit_cost, owner, {u32(id), 0})); };
		if (toward(first_type, first_id) <= cost()) return true;
		const uint32_t name = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(id)].name().addr;
		return ask(entry - 0x4d74, name, unit_type_at, unit_id_at, cost,
		           [&](GamePopup p) { ui::destruct_game_popup<ui::GamePopupInlines{}>(c, depth, p); });
	}
	if (type == City::improvement) {
		if (!direct_at<can_build_improvement>(c, depth, city, id, 1u)) return false;
		const auto cost = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, owner, {u32(id), 0})); };
		if (toward(first_type, first_id) <= cost()) return true;
		return ask(entry - 0x26c0, ::building(c, id).name().addr, first_type, first_id, cost,
		           [&](GamePopup p) { ui::destroy_game_popup(c, depth, p); });
	}
	return false;
}

// The popup of the city's (type, id) done (IMPROVEMENT_COMPLETE, with the
// owner's leader's title, the city's name and a link to what it built) and
// its picture, a unit's icon or an improvement's small one, over the map
// centred on the city; its picker of the city's next production
// (city_production_picker), which the city takes as the person leaves it.
// Closed by OK, the map zooms to the city. The game popup and the picker
// are at their places in the original's frame.
void show_production_done(rc::Cpu& c, City city, int32_t type, int32_t id) {
	constexpr uint32_t depth = 0x5b94;
	constexpr int32_t unit_link = 9;
	const uint32_t entry = c.esp;
	const Picker picker(c, entry - 0x34c8);
	const GamePopup popup(c, entry - 0x5b7c);
	method_at(c, depth, civ3_picker_construct, picker.addr);
	picker.vtable() = globals::picker_vtable;
	ui::construct_game_popup(c, depth, popup);
	method_at(c, depth, civ3_picker_set_parent, picker.addr, {globals::main_screen});
	direct_at<ui::city_production_picker>(c, depth, city, picker);
	const uint8_t own = city.owner();
	const int32_t government = Field<int32_t>(c.mem, globals::players_government + u32(own) * player_size);
	const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, player(c, own).addr, {none, none});
	const uint32_t title = method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(government), gender});
	call_at(c, depth, civ3_text_param_string, {0, title, none, none});
	call_at(c, depth, civ3_text_param_string, {1, city.name().addr, none, none});
	const Civilopedia pedia(c, globals::civilopedia);
	const auto link = [&](int32_t t, int32_t k) { return direct_at<ui::civilopedia_link>(c, depth, pedia, t, k); };
	const auto improvement_link = [&](int32_t b) { return link(b, s32(call_at(c, depth, civ3_building_civilopedia_kind, {u32(b)}))); };
	const uint32_t unit_name = type == City::unit ? Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(id)].name().addr : 0;
	if (type == City::improvement) {
		const uint32_t name = ::building(c, id).name().addr;
		call_at(c, depth, civ3_text_param_link, {0, name, u32(improvement_link(id))});
	} else if (type == City::unit) {
		call_at(c, depth, civ3_text_param_link, {0, unit_name, u32(link(id, unit_link))});
	}
	const int32_t next_type = city.order().type(), next = city.order().id();
	if (next_type == City::improvement) call_at(c, depth, civ3_text_param_list, {0, picker.addr, u32(improvement_link(next))});
	else if (next_type == City::unit) call_at(c, depth, civ3_text_param_list, {0, picker.addr, u32(link(next, unit_link))});
	call_at(c, depth, civ3_scroll_bar_defaults_large);
	virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, globals::str_improvement_complete, none, 0, 0, 0});
	const auto picture = [&](uint32_t icon) {
		Popup(c, popup.addr).unknown_13d8() = static_cast<int32_t>(rc::rd32(c.mem, popup.addr + Popup::no_image_at) == 0 ? icon : 0);
		method_at(c, depth, civ3_popup_picture_set, popup.addr + Popup::image_at, {icon, 0, 0});
	};
	if (type == City::improvement) {
		const ImprovementArt art(c, rc::rd32(c.mem, globals::improvement_art) + u32(id) * ImprovementArt::size);
		picture(direct_at<ui::improvement_art_load_icon>(c, depth, art, int32_t{own}, false).addr);
	} else if (type == City::unit) {
		const uint32_t index = call_at(c, depth, civ3_unit_icon_index, {u32(id), own, 0});
		picture(rc::rd32(c.mem, globals::unit_icons) + index * sizeof(SpriteLayout));
	}
	method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(int32_t{city.x()}), u32(int32_t{city.y()})});
	const uint32_t shown = method_at(c, depth, civ3_popup_show, popup.addr, {0, 0});
	const int32_t chosen = picker.chosen();
	const int32_t record = direct_at<ui::civilopedia_link_record>(c, depth, pedia, chosen);
	const int32_t kind = direct_at<ui::civilopedia_link_kind>(c, depth, pedia, chosen);
	direct_at<set_production>(c, depth, city, kind == unit_link ? int32_t{City::unit} : int32_t{City::improvement}, record, 1u);
	if (shown == 0) Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
	// The first text parameter's list, the picker, dropped.
	Field<int32_t>(c.mem, globals::text_param_lists) = 0;
	ui::destruct_game_popup<ui::GamePopupInlines{.choices = ui::Inline::once, .texts = ui::Inline::once, .name_list = ui::Inline::once}>(
		c, depth, popup);
	method_at(c, depth, civ3_picker_destruct, picker.addr);
}

} // namespace civ3::cities

namespace civ3::ui {

// Another `player` in contact with the screen's player begun wonder
// `building` (its absolute value): the travelers' report shown and summed up,
// where the game reports them and the screen's player's turn does not wait.
void main_screen_wonder_started(rc::Cpu& c, MainScreen self, int32_t player, int32_t building) {
	constexpr uint32_t depth = 0xc;
	const int32_t b = building < 0 ? static_cast<int32_t>(0u - u32(building)) : building;
	if (!(the_game(c).preferences() & travelers_reports)) return;
	const int32_t screen = self.screen_player();
	if (player == screen || self.turn_waiting()) return;
	if (!(rc::rd8(c.mem, globals::players_contact + u32(screen) * player_size + u32(player) * 4) & 1)) return;
	const uint32_t noun = method_at(c, depth + 4, civ3_player_civ_noun, civ3::player(c, u32(player)).addr, {none, none});
	call_at(c, depth + 4, civ3_text_param_string, {0, noun, none, none});
	const uint32_t name = ::building(c, b).name().addr;
	call_at(c, depth + 4, civ3_text_param_string, {1, name, none, none});
	const uint32_t kind = call_at(c, depth + 4, civ3_building_civilopedia_kind, {u32(b)});
	const uint32_t link = method_at(c, depth + 4, civ3_civilopedia_link, globals::civilopedia, {u32(b), kind});
	call_at(c, depth + 4, civ3_text_param_link, {0, name, link});
	virtual_at(c, depth + 4, self.addr + main_screen_popup, Popup::text_slot,
	           {globals::script_path, globals::str_verbose_travelers_report, none, 0, 0, 0});
	method_at(c, depth + 4, civ3_main_gui_show_notice, self.addr + main_screen_log,
	          {globals::str_summary_travelers_report, entries::summary_open_culture_advisor});
}

} // namespace civ3::ui

namespace civ3::players {

// Without a golden age begun: one begun where each trait of its civilization
// has a great wonder of its kind in one of its cities.
void wonder_golden_age(rc::Cpu& c, Player p) {
	if (p.golden_age_end() != -1) return;
	const uint32_t civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())].addr;
	int32_t traits = 0, met = 0;
	for (uint32_t t = 0; t < trait_count; ++t) {
		if (!static_cast<uint8_t>(call_virtual(c, civ, 0, {t}))) continue;
		++traits;
		const int32_t count = Field<int32_t>(c.mem, globals::scenario_building_count);
		for (int32_t b = 0; b < count; ++b) {
			const uint32_t kinds = building(c, b).characteristics();
			if ((kinds & biq::Building::wonder) != biq::Building::wonder) continue;
			const City city = find_city(the_city_list(c), direct<game::wonder_city>(c, the_game(c), b));
			if (!city || u32(int32_t{city.owner()}) != u32(p.id())) continue;
			if ((kinds & trait_wonder_kind[t]) == trait_wonder_kind[t]) {
				++met;
				break;
			}
		}
	}
	if (met == traits) direct<start_golden_age>(c, p);
}

} // namespace civ3::players

namespace {

// The wonder splash (wonder_movie_play's `this`, a window): its wonder,
// city, the wonder's picture's fade-in (the level its draw tints the picture
// by, wonder_splash_draw in civ3/ui/advisor_wonders.cpp, which the idle steps
// by a sixteenth each 80 ms until the draw finds it at 1 and sets `faded`),
// whether the city cursor is set, its pictures (the background, the wonder's
// icon and the eye's three), its text, the time it opened or the fade last
// stepped, and its two buttons, the eye's and Close.
constexpr uint32_t splash_building = 0x700, splash_started = 0x704, splash_faded = 0x708, splash_fade = 0x70c,
                   splash_cursor_set = 0x710, splash_city = 0x1b58, splash_background = 0x574, splash_icon = 0x578,
                   splash_eye = 0x57c, splash_text = 0x600, splash_eye_button = 0xdb0, splash_close_button = 0x1484;
constexpr uint32_t sprite_size = sizeof(civ3::SpriteLayout);
// The window's style, the eye's three frames on wondersEye.pcx (0x42 by
// 0x30, from y 1 in steps of 0x30) and the splash's sound.
constexpr uint32_t splash_style = 0x1000020, eye_width = 0x42, eye_height = 0x30, splash_sound = 0x28;
constexpr int32_t splash_w = 0x400, splash_h = 0x300;
constexpr uint32_t line_size = 0x104;

// The originals' inlined strcat: `src`, with its NUL, after `dst`'s text.
void strcat_guest(Cpu& c, uint32_t dst, uint32_t src) {
	while (rc::rd8(c.mem, dst)) ++dst;
	for (;; ++dst, ++src) {
		const uint8_t b = rc::rd8(c.mem, src);
		rc::wr8(c.mem, dst, b);
		if (!b) break;
	}
}

} // namespace

namespace civ3::cities {

// The splash of wonder `building` built in `city`: a window of 1024 by 768 in
// the middle of the screen, of the background picture, the wonder's icon
// (PediaIcons.txt's WON_SPLASH_<its civilopedia key>, an error where it has
// none), the WONDERSPLASH text of the script with the owner's leader's
// title, the city's and the wonder's names, and the eye's and Close's
// buttons; the map centred on the city, the sound played, the window run.
// The surface, the text reader and the line's buffer are at their places in
// the original's frame.
void wonder_movie_play(rc::Cpu& c, uint32_t self, int32_t building, City city) {
	constexpr uint32_t depth = 0x5fc;
	const uint32_t entry = c.esp;
	const uint32_t surface = entry - 0x4e0, reader = entry - 0x228, line = entry - 0x5e4;
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
	};
	const auto rd = [&](uint32_t a) { return rc::rd32(c.mem, a); };
	// The sprite of the whole surface, as its jgl surface's size gives it,
	// none without one; the original reads the jgl surface again before the
	// width.
	const auto whole = [&](uint32_t sprite) {
		const Surface s(c, surface);
		uint32_t width = 0, height = 0;
		if (s.jgl_surface()) {
			height = virtual_at(c, depth, s.jgl_surface(), jgl_surface::height);
			if (s.jgl_surface()) width = virtual_at(c, depth, s.jgl_surface(), jgl_surface::width);
		}
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, 0, 0, width, height, 1, 1});
	};
	const auto new_sprite = [&] {
		const uint32_t at = direct_at<crt::operator_new>(c, depth, sprite_size).addr;
		return at ? method_at(c, depth, civ3_sprite_construct, at) : 0u;
	};
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	method_at(c, depth, civ3_window_create, self,
	          {u32((sw - splash_w) / 2), u32((sh - splash_h) / 2), u32(splash_w), u32(splash_h), 0, splash_style,
	           globals::main_screen, 0, 0});
	rc::wr32(c.mem, self + splash_city, city.addr);
	rc::wr32(c.mem, self + splash_building, u32(building));
	rc::wr32(c.mem, self + splash_fade, 0);
	rc::wr8(c.mem, self + splash_faded, 0);
	rc::wr8(c.mem, self + splash_cursor_set, 0);
	method_at(c, depth, civ3_pcx_read, surface, {resolve(globals::str_wonder_background), 0, 0, 0x100, 1});
	rc::wr32(c.mem, self + splash_background, new_sprite());
	whole(rd(self + splash_background));
	method_at(c, depth, civ3_text_reader_init, reader, {0x820});
	// The icon's key: WON_SPLASH_ and the wonder's civilopedia entry.
	rc::wr8(c.mem, line, 0);
	strcat_guest(c, line, globals::str_won_splash);
	strcat_guest(c, line, ::building(c, building).civilopedia().addr);
	rc::wr32(c.mem, self + splash_icon, 0);
	if (method_at(c, depth, civ3_text_reader_open, reader, {resolve(globals::str_pedia_icons), line}) == 0) {
		rc::wr8(c.mem, line, 0);
		const uint32_t text = method_at(c, depth, civ3_text_reader_read_line, reader);
		civ3::platform_at<platform::cp1252::copy_bounded>(c, depth, line, text, line_size);
		if (method_at(c, depth, civ3_pcx_read, surface, {resolve(line), 0, 0, 0x100, 1}) == 0) {
			rc::wr32(c.mem, self + splash_icon, new_sprite());
			whole(rd(self + splash_icon));
		}
	} else {
		call_at(c, depth, civ3_text_param_string, {0, resolve(globals::str_pedia_icons), none, none});
		call_at(c, depth, civ3_text_param_string, {1, line, none, none});
		call_at(c, depth, civ3_error_message, {globals::str_pedia_icons_missing_entry, 1});
	}
	const int32_t own = city.owner();
	const int32_t government = Field<int32_t>(c.mem, globals::players_government + u32(own) * player_size);
	const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, player(c, u32(own)).addr, {none, none});
	const uint32_t title = method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(government), gender});
	call_at(c, depth, civ3_text_param_string, {0, title, none, none});
	call_at(c, depth, civ3_text_param_string, {1, city.name().addr, none, none});
	const uint32_t kind = call_at(c, depth, civ3_building_civilopedia_kind, {u32(building)});
	const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(building), kind});
	call_at(c, depth, civ3_text_param_link, {0, ::building(c, building).name().addr, link});
	const uint32_t script = resolve(rd(globals::script_file));
	if (method_at(c, depth, civ3_text_reader_open, reader, {script, globals::str_wondersplash}) == 0) {
		rc::wr8(c.mem, line, 0);
		const uint32_t text = method_at(c, depth, civ3_text_reader_read_line, reader);
		civ3::platform_at<platform::cp1252::copy_bounded>(c, depth, line, text, line_size);
		rc::wr8(c.mem, globals::temp_str, 0);
	}
	call_at(c, depth, civ3_process_text_snippet, {line, globals::temp_str});
	rc::wr8(c.mem, self + splash_text, 0);
	strcat_guest(c, self + splash_text, globals::temp_str);
	method_at(c, depth, civ3_pcx_read, surface, {resolve(globals::str_wonders_eye), 0, 0, 0x100, 2});
	for (uint32_t k = 0; k < 3; ++k)
		method_at(c, depth, civ3_sprite_from_surface, self + splash_eye + k * sprite_size,
		          {surface, 1, 1 + k * eye_height, eye_width, eye_height, 1, 1});
	method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 0, 0, 0});
	// Each button made the size of a sprite, its three pictures from
	// `first`, hidden until the window is open.
	const auto button = [&](uint32_t at, uint32_t id, uint32_t x, uint32_t y, uint32_t size_of, uint32_t first) {
		const Sprite size(c, size_of);
		method_at(c, depth, civ3_button_create, at, {0, id, x, y, u32(size.width()), u32(size.height()), self, 0});
		const Button b(c, at);
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = first + k * sprite_size;
		virtual_at(c, depth, at, Window::close_slot);
	};
	button(self + splash_eye_button, 0, 0x288, 0x21a, globals::wonder_splash_eye_sprite, self + splash_eye);
	button(self + splash_close_button, 1, 0x2a6, 0x26c, globals::close_button_sprites, globals::close_button_sprites);
	rc::wr32(c.mem, self + splash_started, civ3::platform_at<platform::timer::milliseconds>(c, depth));
	call_at(c, depth, civ3_play_sound_effect, {splash_sound});
	method_at(c, depth, civ3_window_open, self, {0});
	if (rc::rd8(c.mem, globals::game_setup_unknown_1a72)) {
		virtual_at(c, depth, self + splash_eye_button, Window::close_slot);
	} else {
		virtual_at(c, depth, self + splash_eye_button, Window::open_slot, {0});
	}
	virtual_at(c, depth, self + splash_close_button, Window::open_slot, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self, Window::run_slot, {0, 0, 0});
	rc::wr32(c.mem, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
}

} // namespace civ3::cities

namespace civ3::cities {

namespace {

// The splash's pictures deleted (the icon's, then the background's), the
// window closed, its slot 0x114 called and the cursor put back.
void close_splash(Cpu& c, uint32_t depth, uint32_t self) {
	for (const uint32_t at : {splash_icon, splash_background}) {
		if (const uint32_t sprite = rc::rd32(c.mem, self + at)) {
			virtual_at(c, depth, sprite, 0, {1});
			rc::wr32(c.mem, self + at, 0);
		}
	}
	virtual_at(c, depth, self, Window::close_slot);
	virtual_at(c, depth, self, 0x114);
	method_at(c, depth, civ3_form_reset, self);
}

bool in_movie(Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const auto at = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, self + 0x1b5c + 4 * k)); };
	return at(0) <= x && x <= at(2) && y <= at(3) && at(1) <= y;
}

} // namespace

// Its key (slot 0x8c): Escape closes it with sound 1, and Enter with sound
// 0; where the start-up's byte 0x1a72 is set Enter closes it with both, the
// second finding nothing left to delete.
int32_t wonder_movie_key(Cpu& c, uint32_t self, uint32_t, int32_t key) {
	constexpr uint32_t depth = 0xc;
	if (key == 0x1b || (key == 0xd && rc::rd8(c.mem, globals::game_setup_unknown_1a72))) {
		call_at(c, depth, civ3_play_sound_effect, {1});
		close_splash(c, depth, self);
	}
	if (key == 0xd) {
		call_at(c, depth, civ3_play_sound_effect, {0});
		close_splash(c, depth, self);
	}
	return 1;
}

// Its button (slot 0xd4): the eye's (0) opens the city's view with sound 7;
// either closes it.
void wonder_movie_button(Cpu& c, uint32_t self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id == 0) {
		call_at(c, depth, civ3_play_sound_effect, {7});
		method_at(c, depth, civ3_aerial_view_open, globals::aerial_view, {rc::rd32(c.mem, self + splash_city)});
	}
	close_splash(c, depth, self);
}

// Its idle (slot 0x118): the network polled, and the picture's fade stepped
// and the window refreshed each 80 ms until the fade is done.
int32_t wonder_movie_idle(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 8;
	civ3::direct_at<civ3::net::poll>(c, depth);
	if (!rc::rd8(c.mem, self + splash_faded) &&
	    civ3::platform_at<platform::timer::milliseconds>(c, depth) - rc::rd32(c.mem, self + splash_started) > 0x50) {
		Field<float> fade(c.mem, self + splash_fade);
		fade = static_cast<float>(static_cast<double>(fade.get()) + 0.0625);
		virtual_at(c, depth, self, Window::refresh_slot);
		rc::wr32(c.mem, self + splash_started, civ3::platform_at<platform::timer::milliseconds>(c, depth));
	}
	return 1;
}

// The pointer's move (slot 0x6c): the city cursor over the movie where the
// preferences' 0x80000 has it, the arrow off it.
void wonder_movie_mouse_move(Cpu& c, uint32_t self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	if (in_movie(c, self, x, y)) {
		if (!(the_game(c).preferences() & 0x80000) || rc::rd8(c.mem, self + splash_cursor_set)) return;
		method_at(c, depth, civ3_window_set_cursor_image, self,
		          {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
		rc::wr8(c.mem, self + splash_cursor_set, 1);
		return;
	}
	if (!rc::rd8(c.mem, self + splash_cursor_set)) return;
	method_at(c, depth, civ3_window_set_cursor, self, {0x7f00});
	rc::wr8(c.mem, self + splash_cursor_set, 0);
}

// A click (slots 0x74 and 0x80) on the movie: the wonder's Civilopedia page.
void wonder_movie_click(Cpu& c, uint32_t self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	if (!in_movie(c, self, x, y)) return;
	const uint32_t building = rc::rd32(c.mem, self + splash_building);
	const uint32_t kind = call_at(c, depth + 4, civ3_building_civilopedia_kind, {building});
	const uint32_t link = method_at(c, depth + 4, civ3_civilopedia_link, globals::civilopedia, {building, kind});
	method_at(c, depth, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
}

} // namespace civ3::cities

CIV3_ADAPTER(wonder_movie_play, civ3::cities::wonder_movie_play);
CIV3_ADAPTER(wonder_movie_key, civ3::cities::wonder_movie_key);
CIV3_ADAPTER(wonder_movie_button, civ3::cities::wonder_movie_button);
CIV3_ADAPTER(wonder_movie_idle, civ3::cities::wonder_movie_idle);
CIV3_ADAPTER(wonder_movie_mouse_move, civ3::cities::wonder_movie_mouse_move);
CIV3_ADAPTER(wonder_movie_click, civ3::cities::wonder_movie_click);
CIV3_ADAPTER(city_confirm_production_switch, civ3::cities::confirm_production_switch);
CIV3_ADAPTER(city_show_production_done, civ3::cities::show_production_done);
CIV3_ADAPTER(main_screen_wonder_started, civ3::ui::main_screen_wonder_started);
CIV3_ADAPTER(player_wonder_golden_age, civ3::players::wonder_golden_age);
