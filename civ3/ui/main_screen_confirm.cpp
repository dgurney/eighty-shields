// The main screen's commands that ask the screen player first or show what
// they did (civ3/include/civ3/ui/main_screen.h): the fortification, the
// confirmations of a disband, a sacrifice and an upgrade, and the founding
// of a city with the name the player gives it.

#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(date_append_text);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(animator_play_unit);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(unit_sacrifice_culture);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

biq::UnitType type_of(rc::Cpu& c, int32_t type) {
	return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(type)];
}

// The unit's own name, or its type's.
uint32_t name_of(rc::Cpu& c, Unit u) { return rc::rd8(c.mem, u.name().addr) ? u.name().addr : type_of(c, u.type()).name().addr; }

// A game popup on the stack, popup_at below the entry esp, where the
// originals have it; their calls go below their frames (`depth`).
constexpr uint32_t popup_at = 0x26c0, depth = 0x26cc;

// Its destructor as each original inlines it: its lists' arena parts only
// (the disband's and the upgrade's) or whole (the sacrifice's), and the
// buttons' members but where an upgrade calls their destructors.
constexpr GamePopupInlines disband_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
constexpr GamePopupInlines sacrifice_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};
constexpr GamePopupInlines upgraded_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::none};
constexpr GamePopupInlines not_upgraded_inlines{Inline::once, Inline::once, Inline::once, Inline::none, Inline::none};

void set_text(rc::Cpu& c, uint32_t popup, uint32_t key) {
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, key, none, 0, 0, 0});
}

bool same_text(const rc::Cpu& c, uint32_t a, uint32_t b) {
	for (;; ++a, ++b) {
		const uint8_t x = rc::rd8(c.mem, a);
		if (x != rc::rd8(c.mem, b)) return false;
		if (!x) return true;
	}
}

} // namespace

void main_screen_fortify(rc::Cpu& c, MainScreen self, Unit u) {
	constexpr int32_t fortify_kind = 7, facing = 3;
	const Animation a = u.animation();
	if (!static_cast<uint8_t>(call_method(c, civ3_main_screen_tile_on_screen, self.addr, {u32(u.x()), u32(u.y()), 0, 0}))) {
		if (a.holds_art()) {
			a.direction() = facing;
			a.queued_kind() = fortify_kind;
		}
	} else if (a.holds_art()) {
		a.direction() = facing;
		if (!static_cast<uint8_t>(call(c, civ3_is_multiplayer))) {
			u.unknown_1dc() = 1;
			call_method(c, civ3_animator_play_unit, self.addr + MainScreen::animator_at, {u.addr, u32(fortify_kind), 0});
			u.unknown_1dc() = 0;
		} else {
			// The other players see it through the network game's queue.
			mp::queue_animation(c, u.id(), fortify_kind, -1, platform::timer::milliseconds(c));
		}
	}
	direct<units::set_state>(c, u, Unit::fortified);
}

uint8_t main_screen_confirm_disband(rc::Cpu& c, MainScreen self, Unit u) {
	if (u.owner() != self.screen_player()) return 0;
	const uint32_t popup = c.esp - popup_at;
	construct_game_popup(c, depth, GamePopup(c, popup));
	call_at(c, depth, civ3_text_param_string, {0, name_of(c, u), none, none});
	// A unit that fights, bombards (and is no ability 3's [guess: a unit
	// that only bombards]) or is of ability 0x10 [guess] is disbanded; else
	// a non-combatant's text.
	const auto key = [&] {
		const auto has = [&](int32_t ability) { return direct_at<units::has_ability>(c, depth, u, ability); };
		if (direct_at<units::attack_strength>(c, depth, u) > 0 || direct_at<units::defence_strength>(c, depth, u) > 0)
			return globals::str_disband;
		if (type_of(c, u.type()).bombard_strength() > 0 && !has(3)) return globals::str_disband;
		if (has(0x10)) return globals::str_disband;
		if (type_of(c, u.type()).bombard_strength() > 0 && has(3)) return globals::str_disband;
		return globals::str_disband_noncom;
	};
	set_text(c, popup, key());
	const bool chosen = method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 0;
	destruct_game_popup<disband_inlines>(c, depth, GamePopup(c, popup));
	return chosen;
}

uint8_t main_screen_confirm_sacrifice(rc::Cpu& c, MainScreen self, Unit u) {
	if (u.owner() != self.screen_player()) return 0;
	const uint32_t popup = c.esp - popup_at;
	construct_game_popup(c, depth, GamePopup(c, popup));
	call_at(c, depth, civ3_play_sound_effect, {0x31});
	call_at(c, depth, civ3_text_param_string, {0, name_of(c, u), none, none});
	call_at(c, depth, civ3_text_param_int, {1, method_at(c, depth, civ3_unit_sacrifice_culture, u.addr)});
	set_text(c, popup, globals::str_sacrifice);
	const bool chosen = method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 0;
	call_at(c, depth, civ3_play_sound_effect, {chosen ? 0x33u : 0x32u});
	destruct_game_popup<sacrifice_inlines>(c, depth, GamePopup(c, popup));
	return chosen;
}

uint8_t main_screen_confirm_upgrade(rc::Cpu& c, MainScreen, Unit u) {
	const uint32_t popup = c.esp - popup_at;
	construct_game_popup(c, depth, GamePopup(c, popup));
	call_at(c, depth, civ3_text_param_string, {0, type_of(c, u.type()).name().addr, none, none});
	const int32_t to = direct_at<units::upgrade_type>(c, depth, u);
	call_at(c, depth, civ3_text_param_string, {1, type_of(c, to).name().addr, none, none});
	call_at(c, depth, civ3_text_param_int, {0, u32(direct_at<units::upgrade_cost>(c, depth, u))});
	set_text(c, popup, globals::str_upgrade);
	if (method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 1) {
		destruct_game_popup<upgraded_inlines>(c, depth, GamePopup(c, popup));
		return 0;
	}
	destruct_game_popup<not_upgraded_inlines>(c, depth, GamePopup(c, popup));
	return 1;
}

void main_screen_found_city(rc::Cpu& c, MainScreen self) {
	// The name, and the player's next one that the popup offers, where the
	// original has them: the callees write them.
	constexpr uint32_t depth = 0x27f4;
	const uint32_t name = c.esp - 0x27c0, offered = c.esp - 0x27d8, popup = c.esp - popup_at;
	rc::wr8(c.mem, name, 0);
	const Unit u(c, self.current_unit());
	if (u.owner() == self.screen_player()) {
		construct_game_popup(c, depth, GamePopup(c, popup));
		for (;;) {
			const Popup form(c, direct_at<get_popup_form>(c, depth).addr);
			direct_at<players::next_city_name>(c, depth, player(c, u32(self.screen_player())), gaddr<char>(offered), City(c, 0));
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
				// A network game's city takes the offered name.
				uint32_t from = offered, to = globals::entered_text;
				for (uint8_t b = 1; b;) rc::wr8(c.mem, to++, b = rc::rd8(c.mem, from++));
			} else {
				direct_at<popup_set_text_key>(c, depth, form, gaddr<const char>(globals::script_path),
				                              gaddr<const char>(globals::str_newcity), 0x17, static_cast<int32_t>(offered), 0x44u);
				if (method_at(c, depth, civ3_popup_show, form.addr, {0, 0})) {
					destroy_game_popup(c, depth, GamePopup(c, popup));
					return;
				}
			}
			uint32_t from = globals::entered_text, to = name;
			for (uint8_t b = 1; b;) rc::wr8(c.mem, to++, b = rc::rd8(c.mem, from++));
			call_at(c, depth, civ3_string_trim, {name});
			// A name that is not empty and no city's of the list.
			bool ok = rc::rd8(c.mem, name) != 0;
			const IdList cities = the_city_list(c);
			for (int32_t id = 0; ok && id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (city && same_text(c, city.name().addr, name)) ok = false;
			}
			if (ok) break;
			set_text(c, popup, globals::str_bad_city_name);
			method_at(c, depth, civ3_popup_show, popup, {0, 0});
		}
		destroy_game_popup(c, depth, GamePopup(c, popup));
	}
	const City city = direct_at<units::found_city>(c, depth, u, gaddr<const char>(name), -1);
	if (!city) return;
	rc::wr8(c.mem, globals::temp_str, 0);
	call_at(c, depth, civ3_date_append_text);
	call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
	call_at(c, depth, civ3_text_param_string, {1, globals::temp_str, none, none});
	const MainScreen screen = the_main_screen(c);
	direct_at<main_screen_map_message>(c, depth, screen, int32_t{city.x()}, int32_t{city.y()},
	                                   gaddr<const char>(globals::str_settlement_founded), 1);
	direct_at<cities::zoom_to>(c, depth, city, 0);
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, screen.addr,
	                                    {u32(city.x()), u32(city.y()), 0, 0})))
		return;
	const Tile tile = direct_at<map::tile_at>(c, depth, city.x(), city.y());
	const uint32_t seer = u32(player(c, u32(Field<int32_t>(c.mem, globals::screen_player))).id());
	if (tile.explored() & 1u << (seer & 31)) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_fortify, civ3::ui::main_screen_fortify);
CIV3_ADAPTER(main_screen_confirm_disband, civ3::ui::main_screen_confirm_disband);
CIV3_ADAPTER(main_screen_confirm_sacrifice, civ3::ui::main_screen_confirm_sacrifice);
CIV3_ADAPTER(main_screen_confirm_upgrade, civ3::ui::main_screen_confirm_upgrade);
CIV3_ADAPTER(main_screen_found_city, civ3::ui::main_screen_found_city);
