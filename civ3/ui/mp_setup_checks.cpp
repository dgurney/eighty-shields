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

bool offline() {
	const int32_t type = mp_setup::the_mp_setup().game_type();
	return type == 3 || type == 4;
}

bool human_leader() {
	return civ3::the_scenario().leader_count() > 0 &&
	       civ3::the_scenario().first_human_player() > -1;
}

// The game's popup of the script's `key`, shown.
void refuse(gaddr<Popup> shown, gaddr<const char> key) {
	const Popup popup(shown);
	popup.set_script_text(civ3::script_path().ptr(), key, -1, 0, 0, 0);
	popup_show(popup, 0, 0);
}
void refuse(gaddr<const char> key) { refuse(get_popup_form(), key); }

bool plays(int32_t kind) {
	return kind == mp_player::remote || kind == mp_player::ai || kind == mp_player::person;
}

// Whether a waited-for player has not answered for 7 s since Launch was
// pressed [guess] (unknown_73f48 is when).
bool launch_timed_out(MpSession self) {
	return self.counting_down() &&
	       platform::timer::milliseconds() - static_cast<uint32_t>(self.countdown_began()) > 7000;
}

} // namespace

uint8_t mp_session_check_exit(MpSession self, uint8_t tell) {
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!self.ready()[k] && (self.from_save() || self.sends_scenario())) ok = false;
	if (launch_timed_out(self)) ok = false;
	else if (ok) return 1;
	if (tell) refuse(::source_literals::str_mp_no_exit.ptr());
	return ok;
}

uint8_t mp_session_check_ready(MpSession, uint8_t tell) {
	if (offline()) return 1;
	for (int32_t k = 1; k <= 8; ++k) {
		const mp_player::Record r = mp_player::record(k);
		if (r.kind() == mp_player::remote && !r.ready()) {
			if (tell) refuse(::source_literals::str_mp_not_everyone_ready.ptr());
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_turnless_ai(MpSession) {
	if (mp_setup::the_mp_setup().game_type() != 2) return 1;
	for (int32_t k = 2; k <= 8; ++k) {
		if (mp_player::record(k).kind() == mp_player::ai) {
			refuse(::source_literals::str_mp_no_ai_in_turnless.ptr());
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_numbers(MpSession self) {
	if (!human_leader() && !self.from_save()) return 1;
	uint32_t taken = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const mp_player::Record r = mp_player::record(k);
		if (r.kind() != mp_player::remote && r.kind() != mp_player::ai) continue;
		const int32_t p = r.player();
		const uint32_t bit = 1u << (static_cast<uint32_t>(p) & 31);
		if (p > 0 && (taken & bit)) {
			refuse(::source_literals::str_mp_two_players_with_same_number.ptr());
			return 0;
		}
		taken |= bit;
	}
	return 1;
}

uint8_t mp_session_check_races(MpSession self) {
	if (self.from_save()) return 1;
	const int32_t count = civ3::the_scenario().civilization_count();
	for (int32_t i = 1; i <= 8; ++i) {
		const mp_player::Record a = mp_player::record(i);
		if (!plays(a.kind()) || i + 1 > 8) continue;
		for (int32_t j = i + 1; j <= 8; ++j) {
			const mp_player::Record b = mp_player::record(j);
			if (plays(b.kind()) && a.civ() == b.civ() && a.civ() < count) {
				refuse(::source_literals::str_mp_no_same_races.ptr());
				return 0;
			}
		}
	}
	return 1;
}

uint8_t mp_session_check_people(MpSession) {
	const gaddr<Popup> popup = get_popup_form();
	if (!offline()) {
		for (int32_t k = 1; k <= 8; ++k) {
			if (mp_player::record(k).kind() == mp_player::person) {
				refuse(popup, ::source_literals::str_mp_hotseat_player_in_normal_game.ptr());
				return 0;
			}
		}
		return 1;
	}
	for (int32_t k = 1; k <= 8; ++k) {
		int32_t local = civ3::the_main_screen().screen_player();
		if (civ3::the_mp_object().unknown_1c()) {
			local = 0;
			for (int32_t m = 1; m <= static_cast<int32_t>(mp_player::machines) && !local; ++m)
				if (mp_player::record(m).id() == civ3::net::layer_local_id()) local = m;
		}
		if (k == local) continue;
		const mp_player::Record r = mp_player::record(k);
		if (r.id() != 0 || r.kind() == mp_player::remote) {
			refuse(popup, ::source_literals::str_mp_other_players_connected.ptr());
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_player_count(MpSession) {
	int32_t count = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const int32_t kind = mp_player::record(k).kind();
		if (kind != mp_player::open && kind != mp_player::closed) ++count;
	}
	const int32_t most = human_leader() ? civ3::the_scenario().leader_count().get() : 8;
	if (count <= most) return 1;
	refuse(::source_literals::str_mp_too_many_players.ptr());
	return 0;
}

uint8_t mp_session_check_all_received(MpSession self) {
	if (mp_setup::the_mp_setup().game_type() == 4) return 1;
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!self.ready()[k]) ok = false;
	if (!ok) refuse(::source_literals::str_mp_no_exit.ptr());
	return ok;
}

void mp_session_fit_world_size(MpSession self) {
	if (civ3::the_scenario().sections_loaded()[1].get() || self.from_save() ||
	    mp_setup::the_mp_setup().game_kind() == 3)
		return;
	int32_t count = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const int32_t kind = mp_player::record(k).kind();
		if (kind != mp_player::closed && kind != mp_player::open) ++count;
	}
	// At least a small world for five players and more, a standard one
	// for seven and more.
	Field<int32_t> size = mp_setup::the_mp_setup().world_size();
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

