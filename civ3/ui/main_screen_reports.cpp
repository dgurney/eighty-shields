// The main screen's reports of a city or unit (civ3/include/civ3/ui/main_screen.h):
// the disorder's report and its choices.

#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

#include <string_view>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(popup_show);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(city_entertainers_restore_order);
CIV3_RECOMPILED(city_restore_order);
CIV3_RECOMPILED(mp_send_unit_name);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

// temp_str with `s` appended, as the original's strcat-like copies do.
void append(rc::Cpu& c, std::string_view s) {
	uint32_t at = globals::temp_str;
	while (rc::rd8(c.mem, at)) ++at;
	for (const char ch : s) rc::wr8(c.mem, at++, static_cast<uint8_t>(ch));
	rc::wr8(c.mem, at, 0);
}

} // namespace

void main_screen_disorder_report(rc::Cpu& c, MainScreen self, City city, uint8_t deferred) {
	const Popup form(c, direct<get_popup_form>(c).addr);
	if (!(city.status() & 1) || self.screen_player() != city.owner()) return;
	// A network game's report is the host's to ask for.
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) {
		const uint32_t req = globals::mp_diplomacy_request;
		rc::wr32(c.mem, req, 0x80);
		rc::wr32(c.mem, req + 8, u32(city.id()));
		rc::wr32(c.mem, req + 4, deferred);
		rc::wr32(c.mem, req + 0xc, none);
		rc::wr32(c.mem, req + 0x10, none);
		return;
	}
	const Player p = player(c, u32(self.screen_player()));
	const int32_t government = p.government();
	const int32_t gender = direct<players::leader_gender>(c, p);
	const uint32_t title = direct<biq::government::leader_title>(c, globals::leader_titles, government, gender).addr;
	call(c, civ3_text_param_string, {0, title, none, none});
	call(c, civ3_text_param_string, {1, city.name().addr, none, none});
	// The script's key: the report with entertainers to restore order or
	// not, and of war weariness where the war's and the aggression's unhappy
	// are at least half the city's unhappy citizens.
	const bool entertainers = static_cast<uint8_t>(call_method(c, civ3_city_entertainers_restore_order, city.addr, {0}));
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, entertainers ? "DISORDER_REPORT_ENTERTAINERS" : "DISORDER_REPORT");
	const int32_t war = int32_t{city.unhappiness()[City::unhappy_aggression]} + int32_t{city.unhappiness()[City::unhappy_war_weariness]};
	if (war > 0) {
		const int32_t unhappy = direct<cities::citizens_in_mood>(c, city, 2) / 2;
		if (war >= unhappy) append(c, "_WAR");
	}
	call_virtual(c, form.addr, Popup::text_slot, {globals::script_path, globals::temp_str, none, 0, 0, 0});
	switch (static_cast<int32_t>(call_method(c, civ3_popup_show, form.addr, {0, 0}))) {
	case 1: call_method(c, civ3_city_restore_order, city.addr); return;
	case 2:
		if (deferred)
			Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
		else
			direct<cities::zoom_to>(c, city, 0);
		return;
	default: return;
	}
}

void main_screen_other_unit(rc::Cpu& c, MainScreen self, Unit u, uint8_t no_ask) {
	// Not of the barbarians (player 0), nor of ability 0x11 [guess: one that
	// hides its owner] but to its own player; on a tile the screen player
	// sees.
	const int32_t screen = self.screen_player();
	if (direct<units::has_ability>(c, u, 0x11) && screen != -1 && screen != 0 && screen != u.owner()) return;
	if (u.owner() == 0) return;
	const Tile t = direct<map::tile_at>(c, u.x(), u.y());
	const uint32_t seen = t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon();
	if (!(seen & 1u << (u32(player(c, u32(self.screen_player())).id()) & 31))) return;
	// The popup that offers to talk to its player, but with `no_ask`.
	if (!no_ask) {
		constexpr uint32_t depth = 0x26dc, popup_at = 0x26c0;
		const uint32_t popup = c.esp - popup_at;
		construct_game_popup(c, depth, GamePopup(c, popup));
		call_at(c, depth, civ3_text_param_string, {0, direct_at<players::civ_adjective>(c, depth, player(c, u32(u.owner()))).addr, none, none});
		const uint32_t type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].name().addr;
		call_at(c, depth, civ3_text_param_string, {1, type, none, none});
		virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_enemy_unit_doubleclick, none, 0, 0, 0});
		if (method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 1) {
			destruct_game_popup<GamePopupInlines{}>(c, depth, GamePopup(c, popup));
			return;
		}
		destroy_game_popup(c, depth, GamePopup(c, popup));
	}
	direct<diplomacy_form_do_diplomacy>(c, DiplomacyForm(c, globals::diplomacy_form), -1, 0, u.owner(), uint8_t{1}, uint8_t{0},
	                                    uint8_t{0}, 0u, 0u);
}

void main_screen_name_unit(rc::Cpu& c, MainScreen, Unit u, uint8_t leader) {
	// The name offered, the unit's or its type's, in the frame where the
	// original has it for the popup's edit field: 0x38 characters, padded.
	constexpr uint32_t depth = 0x2708, popup_at = 0x26c0;
	const uint32_t popup = c.esp - popup_at, offered = c.esp - 0x26fc;
	construct_game_popup(c, depth, GamePopup(c, popup));
	const uint32_t name = rc::rd8(c.mem, u.name().addr) ? u.name().addr
	                                                     : Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].name().addr;
	bool ended = false;
	for (uint32_t k = 0; k < 0x38; ++k) {
		const uint8_t b = ended ? 0 : rc::rd8(c.mem, name + k);
		ended = ended || !b;
		rc::wr8(c.mem, offered + k, b);
	}
	rc::wr8(c.mem, offered + 0x38, 0);
	// A great leader's name (`leader`), or a rename of the unit.
	uint32_t key = globals::str_unit_produced_leader;
	if (!leader) {
		call_at(c, depth, civ3_text_param_string, {0, offered, none, none});
		key = globals::str_rename_unit;
	}
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, key, 0x38, offered, 0x44, 0});
	if (!method_at(c, depth, civ3_popup_show, popup, {0, 0})) {
		if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
			method_at(c, depth, civ3_mp_send_unit_name, globals::mp_object, {u32(u.id()), globals::entered_text});
		} else {
			uint32_t from = globals::entered_text, to = u.name().addr;
			for (uint8_t b = 1; b;) rc::wr8(c.mem, to++, b = rc::rd8(c.mem, from++));
		}
	}
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once}>(c, depth,
	                                                                                                       GamePopup(c, popup));
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_disorder_report, civ3::ui::main_screen_disorder_report);
CIV3_ADAPTER(main_screen_other_unit, civ3::ui::main_screen_other_unit);
CIV3_ADAPTER(main_screen_name_unit, civ3::ui::main_screen_name_unit);
