// The main screen's reports of a city or unit (civ3/include/civ3/ui/main_screen.h):
// the disorder's report and its choices.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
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

#include <string_view>

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

CIV3_GLOBAL(zoom_after_disorder, zoom_to_city, uint8_t);

void append(rc::Cpu& c, std::string_view text) {
	const Bytes buffer = civ3::bytes_of(temp_str(c));
	const Bytes end = buffer + static_cast<uint32_t>(buffer.str().size());
	end.copy(text.data(), text.size());
	end.at<int8_t>(static_cast<uint32_t>(text.size())) = 0;
}

} // namespace

void main_screen_disorder_report(rc::Cpu& c, MainScreen self, City city, uint8_t deferred) {
	const Popup form = Popup(c, direct<get_popup_form>(c));
	if (!(city.status() & 1) || self.screen_player() != city.owner()) return;
	// A network game's report is the host's to ask for.
	if (civ3::direct<civ3::net::is_multiplayer>(c)) {
		const MpObject network = the_mp_object(c);
		network.deferred_popup() = 0x80;
		network.deferred_args()[1] = city.id().get();
		network.deferred_args()[0] = deferred;
		network.deferred_args()[2] = -1;
		network.deferred_args()[3] = -1;
		return;
	}
	const Player p = player(c, u32(self.screen_player()));
	const int32_t government = p.government();
	const int32_t gender = direct<players::leader_gender>(c, p);
	const gaddr<char> title = direct<biq::government::leader_title>(c, leader_titles(c).ptr(), government, gender);
	civ3::direct<civ3::engine::text_param_string>(c, 0, title, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	civ3::direct<civ3::engine::text_param_string>(c, 1, city.name().ptr(), static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	// The script's key: the report with entertainers to restore order or
	// not, and of war weariness where the war's and the aggression's unhappy
	// are at least half the city's unhappy citizens.
	const bool entertainers = static_cast<uint8_t>(civ3::direct<civ3::cities::can_add_specialist>(c,
		city, false));
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, entertainers ? "DISORDER_REPORT_ENTERTAINERS" : "DISORDER_REPORT");
	const int32_t war = int32_t{city.unhappiness()[City::unhappy_aggression]} + int32_t{city.unhappiness()[City::unhappy_war_weariness]};
	if (war > 0) {
		const int32_t unhappy = direct<cities::citizens_in_mood>(c, city, 2) / 2;
		if (war >= unhappy) append(c, "_WAR");
	}
	form.set_script_text(c, civ3::script_path(c).ptr(), civ3::temp_str(c).ptr(), none, 0, 0, 0);
	switch (civ3::direct<civ3::ui::popup_show>(c, form, 0, 0)) {
	case 1: civ3::direct<civ3::cities::restore_order>(c, city); return;
	case 2:
		if (deferred)
			zoom_after_disorder(c) = 1;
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
		constexpr uint32_t depth = 0x26dc;
		civ3::storage_t<civ3::GamePopup> popup_storage{};
		const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
		construct_game_popup(c, depth, popup.as<GamePopup>());
		direct_at<engine::text_param_string>(c, depth, 0, direct_at<players::civ_adjective>(c, depth, player(c, u32(u.owner()))).as<const char>(), -1, -1);
		const gaddr<char> type = civ3::the_scenario(c).unit_types()[u32(u.type())].name().ptr();
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, type, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::source_literals::str_enemy_unit_doubleclick.ptr(), none, 0, 0, 0);
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0)) == 1) {
			destruct_game_popup<GamePopupInlines{}>(c, depth, popup.as<GamePopup>());
			return;
		}
		destroy_game_popup(c, depth, popup.as<GamePopup>());
	}
	direct<diplomacy_form_do_diplomacy>(c, civ3::the_diplomacy_form(c), -1, 0, u.owner(), uint8_t{1}, uint8_t{0},
	                                    uint8_t{0}, civ3::TripleList::none(c), civ3::TripleList::none(c));
}

void main_screen_name_unit(rc::Cpu& c, MainScreen, Unit u, uint8_t leader) {
	// The name offered, the unit's or its type's, in the frame where the
	// original has it for the popup's edit field: 0x38 characters, padded.
	constexpr uint32_t depth = 0x2708;

	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	civ3::storage_t<char[0x39]> offered_storage{};
	const Text<0x39> offered = civ3::local_view<char[0x39]>(offered_storage);
	construct_game_popup(c, depth, popup);
	const gaddr<char> name = u.name().bytes()[0] ? u.name().ptr() : the_scenario(c).unit_types()[u32(u.type())].name().ptr();
	offered.set(Bytes(c, name).at<char[0x38]>(0).get());
	// A great leader's name (`leader`), or a rename of the unit.
	gaddr<const char> key = ::source_literals::str_unit_produced_leader.ptr();
	if (!leader) {
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, offered.ptr(), static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		key = ::source_literals::str_rename_unit.ptr();
	}
	popup.popup().set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, 0x38, offered.ptr(), 0x44, 0);
	if (!static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.popup(), 0, 0))) {
		if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
			direct_at<net::send_unit_name>(c, depth, the_mp_object(c), u.id(), civ3::entered_text(c).ptr().as<const char>());
		} else {
			civ3::bytes_of(u.name()).strcpy(civ3::bytes_of(entered_text(c)));
		}
	}
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once}>(c, depth, popup);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_disorder_report, civ3::ui::main_screen_disorder_report);
CIV3_ADAPTER(main_screen_other_unit, civ3::ui::main_screen_other_unit);
CIV3_ADAPTER(main_screen_name_unit, civ3::ui::main_screen_name_unit);
