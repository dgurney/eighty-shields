// The main screen's reports of a city or unit (civ3/include/civ3/ui/main_screen.h):
// the disorder's report and its choices, and the popup of an improvement a
// city needs to grow.

#include "civ3/guest/bytes.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit_state.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_enemy_unit_doubleclick, "ENEMY_UNIT_DOUBLECLICK");
CIV3_STRING(str_rename_unit, "RENAME_UNIT");
CIV3_STRING(str_unit_produced_leader, "UNIT_PRODUCED_LEADER");

} // namespace source_literals
} // namespace

#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/net/senders.h"
#include "civ3/ui/popup.h"
#include "civ3/game/game.h"
#include "civ3/game/biq/building.h"
#include "civ3/source_literals.h"
#include "civ3/game/prefs.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <string_view>

namespace civ3::ui {

namespace {

constexpr uint32_t none = 0xffffffffu;
// The preference that keeps the screen's player from hearing that a city
// needs an improvement to grow, which its popup's fourth choice sets.
constexpr uint32_t no_growth_reports = 0x400000;
// The multiplayer request of that popup (mp_deferred_popup's kind).
constexpr uint32_t mp_request_population_limit = 0x100;

void append(std::string_view text) {
	const Bytes buffer = civ3::bytes_of(temp_str());
	const Bytes end = buffer + static_cast<uint32_t>(buffer.str().size());
	end.copy(text.data(), text.size());
	end.at<int8_t>(static_cast<uint32_t>(text.size())) = 0;
}

} // namespace

void main_screen_disorder_report(MainScreen self, City city, uint8_t deferred) {
	const Popup form = Popup(get_popup_form());
	if (!(city.status() & 1) || self.screen_player() != city.owner()) return;
	// A network game's report is the host's to ask for.
	if (civ3::net::is_multiplayer()) {
		const MpObject network = the_mp_object();
		network.deferred_popup() = 0x80;
		network.deferred_args()[1] = city.id().get();
		network.deferred_args()[0] = deferred;
		network.deferred_args()[2] = -1;
		network.deferred_args()[3] = -1;
		return;
	}
	const Player p = player(self.screen_player());
	const int32_t government = p.government();
	const int32_t gender = players::leader_gender(p);
	const gaddr<char> title = biq::government::leader_title(leader_titles().ptr(), government, gender);
	civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_string(1, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	// The script's key: the report with entertainers to restore order or
	// not, and of war weariness where the war's and the aggression's unhappy
	// are at least half the city's unhappy citizens.
	const bool entertainers = static_cast<uint8_t>(civ3::cities::can_add_specialist(city, false));
	civ3::temp_str().bytes()[0] = 0;
	append(entertainers ? "DISORDER_REPORT_ENTERTAINERS" : "DISORDER_REPORT");
	const int32_t war = int32_t{city.unhappiness()[City::unhappy_aggression]} + int32_t{city.unhappiness()[City::unhappy_war_weariness]};
	if (war > 0) {
		const int32_t unhappy = cities::citizens_in_mood(city, 2) / 2;
		if (war >= unhappy) append("_WAR");
	}
	form.set_script_text(civ3::script_path().ptr(), civ3::temp_str().ptr(), none, 0, 0, 0);
	switch (civ3::ui::popup_show(form, 0, 0)) {
	case 1: civ3::cities::restore_order(city); return;
	case 2:
		if (deferred)
			zoom_to_city() = 1;
		else
			cities::zoom_to(city, 0);
		return;
	default: return;
	}
}

void main_screen_other_unit(MainScreen self, Unit u, uint8_t no_ask) {
	// Not of the barbarians (player 0), nor of ability 0x11 [guess: one that
	// hides its owner] but to its own player; on a tile the screen player
	// sees.
	const int32_t screen = self.screen_player();
	if (units::has_ability(u, 0x11) && screen != -1 && screen != 0 && screen != u.owner()) return;
	if (u.owner() == 0) return;
	const Tile t = map::tile_at(u.x(), u.y());
	const uint32_t seen = t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon();
	if (!(seen & 1u << (static_cast<uint32_t>(player(self.screen_player()).id()) & 31))) return;
	// The popup that offers to talk to its player, but with `no_ask`.
	if (!no_ask) {
		civ3::storage_t<civ3::GamePopup> popup_storage{};
		const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
		construct_game_popup(popup.as<GamePopup>());
		engine::text_param_string(0, players::civ_adjective(player(u.owner())).as<const char>(), -1, -1);
		const gaddr<char> type = civ3::the_scenario().unit_types()[u.type()].name().ptr();
		civ3::engine::text_param_string(1, type, static_cast<int32_t>(none), static_cast<int32_t>(none));
		popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_enemy_unit_doubleclick.ptr(), none, 0, 0, 0);
		if (static_cast<uint32_t>(civ3::ui::popup_show(popup, 0, 0)) == 1) {
			game_popup_destruct(popup.as<GamePopup>());
			return;
		}
		destroy_game_popup(popup.as<GamePopup>());
	}
	diplomacy_form_do_diplomacy(the_diplomacy_form(), -1, 0, u.owner(), uint8_t{1}, uint8_t{0}, uint8_t{0}, civ3::TripleList::none(), civ3::TripleList::none());
}

void main_screen_name_unit(MainScreen, Unit u, uint8_t leader) {
	// The name offered, the unit's or its type's, in the frame where the
	// original has it for the popup's edit field: 0x38 characters, padded.

	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	civ3::storage_t<char[0x39]> offered_storage{};
	const Text<0x39> offered = civ3::local_view<char[0x39]>(offered_storage);
	construct_game_popup(popup);
	const gaddr<char> name = u.name().bytes()[0] ? u.name().ptr() : the_scenario().unit_types()[u.type()].name().ptr();
	offered.set(Bytes(name).at<char[0x38]>(0).get());
	// A great leader's name (`leader`), or a rename of the unit.
	gaddr<const char> key = ::source_literals::str_unit_produced_leader.ptr();
	if (!leader) {
		civ3::engine::text_param_string(0, offered.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		key = ::source_literals::str_rename_unit.ptr();
	}
	popup.popup().set_script_text(civ3::script_path().ptr(), key, 0x38, offered.ptr(), 0x44, 0);
	if (!static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0))) {
		if (civ3::net::is_multiplayer()) {
			net::send_unit_name(the_mp_object(), u.id(), snippet_state::entered_text()[0].ptr().as<const char>());
		} else {
			civ3::bytes_of(u.name()).strcpy(civ3::bytes_of(snippet_state::entered_text()));
		}
	}
	game_popup_destruct(popup);
}

// The screen's player's popup that `city` needs `building` to grow
// (POPULATION_LIMIT, with the leader's title, the city's and the
// building's names and what it builds), where it can build it and has it
// neither queued nor as its order: build it now, queue it first, or (the
// fourth choice) no more such reports, which the preferences keep. A
// network game's request instead.
void main_screen_needs_improvement(MainScreen self, City city, int32_t building) {
	if (civ3::net::is_multiplayer()) {
		const civ3::MpObject mp = civ3::the_mp_object();
		mp.deferred_popup() = mp_request_population_limit;
		mp.deferred_args()[0] = building;
		mp.deferred_args()[1] = city.id();
		mp.deferred_args()[2] = -1;
		mp.deferred_args()[3] = -1;
		return;
	}
	const Popup popup(civ3::ui::get_popup_form());
	if (!cities::can_build_improvement(city, building, 1u)) return;
	const int32_t order = city.order().id(), order_type = city.order().type();
	if (cities::queue_has(city, int32_t{City::improvement}, building)) return;
	if (order_type == City::improvement && order == building) return;
	// Its texts go below one push more.
	const auto text = [&](uint32_t i, gaddr<char> s) { civ3::engine::text_param_string(i, s, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	const int32_t screen = self.screen_player();
	const int32_t government = civ3::player(screen).government();
	const int32_t gender = civ3::players::leader_gender(player(screen));
	text(0, civ3::biq::government::leader_title(leader_titles().ptr(), government, static_cast<int32_t>(gender)));
	text(1, city.name().ptr());
	const Ptr<biq::Building> buildings = civ3::the_scenario().buildings();
	text(2, buildings[building].name().ptr());
	if (order_type == City::improvement) text(3, buildings[order].name().ptr());
	else if (order_type == City::unit) text(3, civ3::the_scenario().unit_types()[order].name().ptr());
	popup.set_script_text(civ3::script_path().ptr().as<const char>(), ::civ3::source_literals::str_population_limit.ptr(), -1, 0, 0, 0);
	switch (static_cast<uint32_t>(civ3::ui::popup_show(popup, 0, 0))) {
	case 0: cities::set_production(city, int32_t{City::improvement}, building, 1u); break;
	case 1: cities::queue_add(city, int32_t{City::improvement}, building, 0, true); break;
	case 3:
		the_game().preferences() |= no_growth_reports;
		prefs::write_setup();
		break;
	default: break;
	}
}

} // namespace civ3::ui
