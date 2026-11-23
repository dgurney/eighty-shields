// The setup screen's checks before Launch (civ3/include/civ3/ui/mp_setup_screen.h):
// each shows its popup where the players' slots do not allow the game, and
// answers whether they do.

#include "civ3/ui/mp_setup_screen.h"

#include "platform/timer.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/override.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(mp_layer_local_id);

namespace civ3::ui {

namespace {

bool offline(const rc::Cpu& c) {
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	return type == 3 || type == 4;
}

bool human_leader(const rc::Cpu& c) {
	return Field<int32_t>(c.mem, globals::scenario_leader_count) > 0 &&
	       Field<int32_t>(c.mem, globals::scenario_human_leader) > -1;
}

// The game's popup of the script's `key`, shown.
void refuse(rc::Cpu& c, uint32_t popup, uint32_t key) {
	call_virtual(c, popup, Popup::text_slot, {globals::script_path, key, ~0u, 0, 0, 0});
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
	if (tell) refuse(c, globals::str_mp_no_exit);
	return ok;
}

uint8_t mp_session_check_ready(rc::Cpu& c, MpSession, uint8_t tell) {
	if (offline(c)) return 1;
	for (int32_t k = 1; k <= 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() == mp_player::remote && !r.ready()) {
			if (tell) refuse(c, globals::str_mp_not_everyone_ready);
			return 0;
		}
	}
	return 1;
}

uint8_t mp_session_check_turnless_ai(rc::Cpu& c, MpSession) {
	if (mp_setup::the_mp_setup(c).game_type() != 2) return 1;
	for (int32_t k = 2; k <= 8; ++k) {
		if (mp_player::record(c, k).kind() == mp_player::ai) {
			refuse(c, globals::str_mp_no_ai_in_turnless);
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
			refuse(c, globals::str_mp_two_players_with_same_number);
			return 0;
		}
		taken |= bit;
	}
	return 1;
}

uint8_t mp_session_check_races(rc::Cpu& c, MpSession self) {
	if (self.unknown_ccc()) return 1;
	const int32_t count = Field<int32_t>(c.mem, globals::scenario_civilization_count);
	for (int32_t i = 1; i <= 8; ++i) {
		const mp_player::Record a = mp_player::record(c, i);
		if (!plays(a.kind()) || i + 1 > 8) continue;
		for (int32_t j = i + 1; j <= 8; ++j) {
			const mp_player::Record b = mp_player::record(c, j);
			if (plays(b.kind()) && a.civ() == b.civ() && a.civ() < count) {
				refuse(c, globals::str_mp_no_same_races);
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
				refuse(c, popup, globals::str_mp_hotseat_player_in_normal_game);
				return 0;
			}
		}
		return 1;
	}
	for (int32_t k = 1; k <= 8; ++k) {
		int32_t local = Field<int32_t>(c.mem, globals::screen_player);
		if (the_mp_object(c).unknown_1c()) {
			local = 0;
			for (int32_t m = 1; m <= static_cast<int32_t>(mp_player::machines) && !local; ++m)
				if (mp_player::record(c, m).id() == call(c, civ3_mp_layer_local_id)) local = m;
		}
		if (k == local) continue;
		const mp_player::Record r = mp_player::record(c, k);
		if (r.id() != 0 || r.kind() == mp_player::remote) {
			refuse(c, popup, globals::str_mp_other_players_connected);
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
	const int32_t most = human_leader(c) ? Field<int32_t>(c.mem, globals::scenario_leader_count).get() : 8;
	if (count <= most) return 1;
	refuse(c, globals::str_mp_too_many_players);
	return 0;
}

uint8_t mp_session_check_all_received(rc::Cpu& c, MpSession self) {
	if (mp_setup::the_mp_setup(c).game_type() == 4) return 1;
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!self.unknown_73f9c()[k]) ok = false;
	if (!ok) refuse(c, globals::str_mp_no_exit);
	return ok;
}

void mp_session_fit_world_size(rc::Cpu& c, MpSession self) {
	if (Field<int32_t>(c.mem, globals::scenario_map_sections_loaded) || self.unknown_ccc() ||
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
