// The setup screen's checks before Launch (civ3/include/civ3/ui/mp_setup_screen.h):
// each shows its popup where the players' slots do not allow the game, and
// answers whether they do.

#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/layer.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mp_hotseat_player_in_normal_game, "MP_HOTSEAT_PLAYER_IN_NORMAL_GAME");
CIV3_STRING(str_mp_no_ai_in_turnless, "MP_NO_AI_IN_TURNLESS");
CIV3_STRING(str_mp_no_exit, "MP_NO_EXIT");
CIV3_STRING(str_mp_no_same_races, "MP_NO_SAME_RACES");
CIV3_STRING(str_mp_not_everyone_ready, "MP_NOT_EVERYONE_READY");
CIV3_STRING(str_mp_other_players_connected, "MP_OTHER_PLAYERS_CONNECTED");
CIV3_STRING(str_mp_too_many_players, "MP_TOO_MANY_PLAYERS");
CIV3_STRING(str_mp_two_players_with_same_number, "MP_TWO_PLAYERS_WITH_SAME_NUMBER");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_setup_screen.h"

#include "platform/timer.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/popup.h"


namespace civ3::ui {

namespace {

bool offline(const rc::Cpu& c) {
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	return type == 3 || type == 4;
}

bool human_leader(const rc::Cpu& c) {
	return civ3::the_scenario(c).leader_count() > 0 &&
	       civ3::the_scenario(c).first_human_player() > -1;
}

// The game's popup of the script's `key`, shown.
void refuse(rc::Cpu& c, uint32_t popup, uint32_t key) {
	Popup(c, popup).set_script_text(c, civ3::script_path(c).addr, key, -1, 0, 0, 0);
	direct<popup_show>(c, Popup(c, popup), 0, 0);
}
void refuse(rc::Cpu& c, uint32_t key) { refuse(c, direct<get_popup_form>(c).addr, key); }

bool plays(int32_t kind) {
	return kind == mp_player::remote || kind == mp_player::ai || kind == mp_player::person;
}

// Whether a waited-for player has not answered for 7 s since Launch was
// pressed [guess] (unknown_73f48 is when).
bool launch_timed_out(rc::Cpu& c, MpSession self) {
	return self.unknown_6210d() &&
	       platform::timer::milliseconds(c) - static_cast<uint32_t>(self.unknown_73f48()) > 7000;
}

} // namespace

uint8_t mp_session_check_exit(rc::Cpu& c, MpSession self, uint8_t tell) {
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!self.unknown_73f9c()[k] && (self.unknown_ccc() || self.unknown_ccf())) ok = false;
	if (launch_timed_out(c, self)) ok = false;
	else if (ok) return 1;
	if (tell) refuse(c, ::source_literals::str_mp_no_exit.ptr().addr);
	return ok;
}

uint8_t mp_session_check_ready(rc::Cpu& c, MpSession, uint8_t tell) {
	if (offline(c)) return 1;
	for (int32_t k = 1; k <= 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() == mp_player::remote && !r.ready()) {
			if (tell) refuse(c, ::source_literals::str_mp_not_everyone_ready.ptr().addr);
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_turnless_ai(rc::Cpu& c, MpSession) {
	if (mp_setup::the_mp_setup(c).game_type() != 2) return 1;
	for (int32_t k = 2; k <= 8; ++k) {
		if (mp_player::record(c, k).kind() == mp_player::ai) {
			refuse(c, ::source_literals::str_mp_no_ai_in_turnless.ptr().addr);
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_numbers(rc::Cpu& c, MpSession self) {
	if (!human_leader(c) && !self.unknown_ccc()) return 1;
	uint32_t taken = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() != mp_player::remote && r.kind() != mp_player::ai) continue;
		const int32_t p = r.player();
		const uint32_t bit = 1u << (static_cast<uint32_t>(p) & 31);
		if (p > 0 && (taken & bit)) {
			refuse(c, ::source_literals::str_mp_two_players_with_same_number.ptr().addr);
			return 0;
		}
		taken |= bit;
	}
	return 1;
}

uint8_t mp_session_check_races(rc::Cpu& c, MpSession self) {
	if (self.unknown_ccc()) return 1;
	const int32_t count = civ3::the_scenario(c).civilization_count();
	for (int32_t i = 1; i <= 8; ++i) {
		const mp_player::Record a = mp_player::record(c, i);
		if (!plays(a.kind()) || i + 1 > 8) continue;
		for (int32_t j = i + 1; j <= 8; ++j) {
			const mp_player::Record b = mp_player::record(c, j);
			if (plays(b.kind()) && a.civ() == b.civ() && a.civ() < count) {
				refuse(c, ::source_literals::str_mp_no_same_races.ptr().addr);
				return 0;
			}
		}
	}
	return 1;
}

uint8_t mp_session_check_people(rc::Cpu& c, MpSession) {
	const uint32_t popup = direct<get_popup_form>(c).addr;
	if (!offline(c)) {
		for (int32_t k = 1; k <= 8; ++k) {
			if (mp_player::record(c, k).kind() == mp_player::person) {
				refuse(c, popup, ::source_literals::str_mp_hotseat_player_in_normal_game.ptr().addr);
				return 0;
			}
		}
		return 1;
	}
	for (int32_t k = 1; k <= 8; ++k) {
		int32_t local = civ3::the_main_screen(c).screen_player();
		if (civ3::the_mp_object(c).unknown_1c()) {
			local = 0;
			for (int32_t m = 1; m <= static_cast<int32_t>(mp_player::machines) && !local; ++m)
				if (mp_player::record(c, m).id() == civ3::direct<civ3::net::layer_local_id>(c)) local = m;
		}
		if (k == local) continue;
		const mp_player::Record r = mp_player::record(c, k);
		if (r.id() != 0 || r.kind() == mp_player::remote) {
			refuse(c, popup, ::source_literals::str_mp_other_players_connected.ptr().addr);
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_player_count(rc::Cpu& c, MpSession) {
	int32_t count = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const int32_t kind = mp_player::record(c, k).kind();
		if (kind != mp_player::open && kind != mp_player::closed) ++count;
	}
	const int32_t most = human_leader(c) ? civ3::the_scenario(c).leader_count().get() : 8;
	if (count <= most) return 1;
	refuse(c, ::source_literals::str_mp_too_many_players.ptr().addr);
	return 0;
}

uint8_t mp_session_check_all_received(rc::Cpu& c, MpSession self) {
	if (mp_setup::the_mp_setup(c).game_type() == 4) return 1;
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!self.unknown_73f9c()[k]) ok = false;
	if (!ok) refuse(c, ::source_literals::str_mp_no_exit.ptr().addr);
	return ok;
}

void mp_session_fit_world_size(rc::Cpu& c, MpSession self) {
	if (civ3::the_scenario(c).sections_loaded()[1].get() || self.unknown_ccc() ||
	    mp_setup::the_mp_setup(c).game_kind() == 3)
		return;
	int32_t count = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const int32_t kind = mp_player::record(c, k).kind();
		if (kind != mp_player::closed && kind != mp_player::open) ++count;
	}
	// At least a small world for five players and more, a standard one
	// for seven and more.
	Field<int32_t> size = mp_setup::the_mp_setup(c).world_size();
	int32_t s = size;
	if (count > 4) {
		if (s <= 1) s = 1;
		size = s;
	}
	if (count > 6) {
		if (s <= 2) s = 2;
		size = s;
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_session_check_exit, civ3::ui::mp_session_check_exit);
CIV3_ADAPTER(mp_session_check_ready, civ3::ui::mp_session_check_ready);
CIV3_ADAPTER(mp_session_check_turnless_ai, civ3::ui::mp_session_check_turnless_ai);
CIV3_ADAPTER(mp_session_check_numbers, civ3::ui::mp_session_check_numbers);
CIV3_ADAPTER(mp_session_check_races, civ3::ui::mp_session_check_races);
CIV3_ADAPTER(mp_session_check_people, civ3::ui::mp_session_check_people);
CIV3_ADAPTER(mp_session_check_player_count, civ3::ui::mp_session_check_player_count);
CIV3_ADAPTER(mp_session_check_all_received, civ3::ui::mp_session_check_all_received);
CIV3_ADAPTER(mp_session_fit_world_size, civ3::ui::mp_session_fit_world_size);
