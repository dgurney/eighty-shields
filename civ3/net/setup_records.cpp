// The records' and the setup's changes that the setup's handler and the
// setup screen share (civ3/include/civ3/net/session.h): the scenario's
// leaders, rules and difficulty taken into them, a saved game's players
// matched, a slot emptied, and the log's lines.

#include "civ3/guest/bytes.h"
#include "civ3/ui/native/picker.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/net/session.h"
#include "civ3/net/setup_resets.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"

#include <cstring>


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

biq::Leader leader(const rc::Cpu& c, uint32_t k) {
	return civ3::the_scenario(c).leaders()[k];
}
int32_t leader_count(const rc::Cpu& c) { return civ3::the_scenario(c).leader_count(); }
biq::GameSetup game_setup(const rc::Cpu& c) { return the_scenario(c).game_setup(); }

} // namespace

// Settings first, then each player's slot and civilization, in the order
// both received-game paths close their pickers.
void close_setup_pickers(rc::Cpu& c, MpSession session) {
	const civ3::MpSession screen = session.as<civ3::MpSession>();
	for (uint32_t i = 0; i < screen.settings().count; ++i)
		direct<ui::picker_close>(c, screen.settings()[i].picker());
	for (uint32_t i = 0; i < mp_player::machines; ++i) {
		direct<ui::picker_close>(c, screen.players()[i].picker());
		direct<ui::picker_close>(c, screen.civs()[i].picker());
	}
}

void records_take_leaders(rc::Cpu& c) {
	const int32_t n = leader_count(c);
	for (int32_t k = 0; k < n; ++k) {
		// The original tests the dword 0x70 bytes into the record, the next
		// record's custom_civ_data (0x00493e2e); past the last record that is
		// the heap's, which the rewrite takes as 0 (docs/re/departures.md,
		// "The leaders' names past the last record").
		if (k + 1 >= n || leader(c, u32(k) + 1).custom_civ_data() == 0) continue;
		const biq::Leader l = leader(c, u32(k));
		const mp_player::Record r = mp_player::record(c, u32(k) + 1);
		if (l.name().bytes()[0].get() != 0) civ3::bytes_of(r.name()).strcpy(civ3::bytes_of(l.name()));
		r.gender() = l.gender().get();
	}
}

void session_take_leader_civs(rc::Cpu& c, MpSession self) {
	for (uint32_t k = 1;; ++k) {
		const int32_t civs = civ3::the_scenario(c).civilization_count() - 1;
		const int32_t map_civs = civ3::the_map(c).civ_count();
		if (static_cast<int32_t>(k) > (map_civs < civs ? map_civs : civs)) break;
		const mp_player::Record r = mp_player::record(c, k);
		const int32_t kind = r.kind();
		if (kind != mp_player::remote && kind != mp_player::ai && kind != mp_player::person) continue;
		// The record's leader counts from 1 (0x00493eef: [leaders + 0x6c *
		// player - 0x14], the civ of the one before).
		const int32_t civ = leader(c, u32(r.player().get()) - 1).civ();
		r.civ() = civ;
		civ3::direct<civ3::ui::picker_select>(c, self.as<civ3::MpSession>().civs()[k - 1].picker(), civ);
		if (r.id() == net_globals::mp_local_id(c).get()) self.owes_record()[k] = 1;
	}
}

void setup_take_game_rules(rc::Cpu& c) {
	const biq::GameSetup g = game_setup(c);
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	if (g.use_time_limit()) {
		s.turn_limit() = g.turn_limit().get();
		s.time_limit() = g.minute_time_limit().get();
	}
	s.victory_points() = g.victory_point_limit().get();
	// The GAME record's conditions from the cities' elimination count to the
	// special unit's points, then the gold for its capture.
	const gaddr<int32_t> from = g.city_elimination_count().ptr();
	for (uint32_t k = 0; k < 11; ++k) s.victory()[k] = Bytes(c, from).at<int32_t>(4 * k).get();
	s.gold_for_capture() = g.gold_for_capture().get();
}

void setup_take_rules_flags(rc::Cpu& c, MpSession self) {
	const biq::GameSetup g = game_setup(c);
	const bool default_rules = g.use_default_rules() != 0;
	if (!(g.default_victory_conditions() && default_rules)) {
		// The victory conditions' bits (0x1001f) are the record's unless it
		// keeps the default conditions, the other rules' (0x6ffe0) unless it
		// keeps the default rules.
		const uint32_t victory = (g.default_victory_conditions() ? 0u : g.rules().get()) & 0x1001f;
		const uint32_t others = (default_rules ? victory : g.rules().get()) & 0x6ffe0;
		mp_setup::the_mp_setup(c).rules() = victory | others;
	}
	if (self.from_save()) the_game(c).flags() |= 0x3ffff;
}

void setup_take_difficulty(rc::Cpu& c) {
	const int32_t d = leader(c, u32(civ3::the_scenario(c).first_human_player())).difficulty();
	if (d != biq::Leader::default_difficulty) mp_setup::the_mp_setup(c).difficulty() = d;
}

void records_take_save_players(rc::Cpu& c, MpSession self) {
	if (!self.from_save()) return;
	bool any = false;
	const uint32_t bits = the_game(c).player_bits();
	for (uint32_t p = 1; p < 32; ++p) {
		const Player pl = player(c, p);
		const int32_t id = pl.id();
		if (!(bits & (1u << (u32(id) & 31))) || id == 0) continue;
		const gaddr<char> name = direct<players::leader_name>(c, pl);
		if (std::strcmp(Bytes(c, name).str().data(), civ3::bytes_of(mp_player::record(c, u32(mp_player::local_slot(c))).name()).str().data()) != 0)
			continue;
		any = true;
		mp_player::record(c, u32(mp_player::local_slot(c))).player() = static_cast<int32_t>(p);
	}
	if (any) self.owes_record()[u32(mp_player::local_slot(c))] = 1;
}

gaddr<mp_player::RecordLayout> setup_records_copy(rc::Cpu& c, SetupRecordsMessage self,
                                                   gaddr<mp_player::RecordLayout> out, int32_t k) {
	Bytes(c, out).copy(civ3::bytes_of(self.records()[u32(k)]), mp_player::size);
	return out;
}

void session_remove_player(rc::Cpu& c, MpSession self, int32_t slot) {
	const uint32_t k = u32(slot);
	self.joined()[k] = 0;
	self.joined_at()[k] = ~0u;
	direct<ui::get_popup_form>(c);
	if (slot < 1) return;
	if (slot == mp_player::local_slot(c) && slot != 1) {
		self.leaving() = 1;
		self.result() = kicked;
		self.as<::civ3::Window>().end_modal(c);
	}
	mp_setup::the_mp_setup(c).machine_count() -= 1;
	mp_player::record(c, k).reset();
	self.slot_widget(k).close(c);
	if (slot == 1) {
		// The host gone: every record emptied, the setup's type reset.
		self.leaving() = 1;
		self.joined()[1] = 0;
		self.joined_at()[1] = ~0u;
		for (uint32_t r = 0; r < mp_player::records; ++r) mp_player::record(c, r).reset();
		direct<game_type_reset>(c, mp_setup::the_mp_setup(c), true);
		self.result() = host_left;
		self.as<::civ3::Window>().end_modal(c);
		return;
	}
	self.hosting() = 1;
	if (!self.leaving()) self.redraw() = 1;
}

void session_add_line(rc::Cpu& c, MpSession self, gaddr<const char> text, uint32_t colour) {
	// The ring's indices wrap as the original's `% 256` of a signed int.
	const auto wrap = [](int32_t v) { return v % 0x100; };
	const uint32_t at = u32(self.last_message());
	civ3::bytes_of(self.messages()[at]).strcpy(Bytes(c, text));
	self.message_colors()[at] = colour;
	self.message_lines()[at] = -1;
	const int32_t count = self.messages_scroll() + 1;
	self.last_message() = wrap(self.last_message() + 1);
	self.messages_scroll() = count > 0xff ? 0xff : count;
	const int32_t shown = wrap(self.last_message() - self.first_message() + 0x100);
	const ScrollBar bar = self.messages_bar();
	if (shown < 5) {
		bar.as<::civ3::Window>().close(c);
		return;
	}
	// The original goes on to drop the first line shown where 0x100 or more
	// are (0x0049151f), which a count modulo 0x100 never is.
	direct<ui::scroll_bar_set_range>(c, bar, 0, shown);
	direct<ui::scroll_bar_set_position>(c, bar, self.messages_scroll());
	bar.as<::civ3::Window>().open(c, 0);
	self.redraw() = 1;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_records_take_leaders, civ3::net::records_take_leaders);
CIV3_ADAPTER(mp_session_take_leader_civs, civ3::net::session_take_leader_civs);
CIV3_ADAPTER(mp_setup_take_game_rules, civ3::net::setup_take_game_rules);
CIV3_ADAPTER(mp_setup_take_rules_flags, civ3::net::setup_take_rules_flags);
CIV3_ADAPTER(mp_setup_take_difficulty, civ3::net::setup_take_difficulty);
CIV3_ADAPTER(mp_records_take_save_players, civ3::net::records_take_save_players);
CIV3_ADAPTER(setup_records_copy, civ3::net::setup_records_copy);
CIV3_ADAPTER(mp_session_remove_player, civ3::net::session_remove_player);
CIV3_ADAPTER(mp_session_add_line, civ3::net::session_add_line);
