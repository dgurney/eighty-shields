// The records' and the setup's changes that the setup's handler and the
// setup screen share (civ3/include/civ3/net/session.h): the scenario's
// leaders, rules and difficulty taken into them, a saved game's players
// matched, a slot emptied, and the log's lines.

#include "civ3/net/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/ui/picker.h"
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
#include "civ3/game/state.h"

#include <cstring>

namespace civ3::net {

namespace {

biq::Leader* leader(uint32_t k) {
	return &civ3::the_scenario().leaders[k];
}

} // namespace

} // namespace civ3::net

// Settings first, then each player's slot and civilization, in the order
// both received-game paths close their pickers.
void civ3::MpSession::close_setup_pickers() {
	MpSession* session = this;
	civ3::MpSession* screen = static_cast<civ3::MpSession*>(session);
	for (uint32_t i = 0; i < std::size(screen->settings); ++i)
		screen->settings[i].close();
	for (uint32_t i = 0; i < mp_player::machines; ++i) {
		screen->players[i].close();
		screen->civs[i].close();
	}
}

namespace civ3::net {

void records_take_leaders() {
	const int32_t n = civ3::the_scenario().leader_count;
	for (int32_t k = 0; k < n; ++k) {
		// The original tests the dword 0x70 bytes into the record, the next
		// record's custom_civ_data (0x00493e2e); past the last record that
		// reads out-of-bounds heap memory, so treat it as 0.
		if (k + 1 >= n || leader(static_cast<uint32_t>(k) + 1)->custom_civ_data == 0) continue;
		biq::Leader* l = leader(static_cast<uint32_t>(k));
		mp_player::Record* r = mp_player::record(static_cast<uint32_t>(k) + 1);
		if (!l->name.empty()) r->name.assign(l->name.view());
		r->gender = l->gender;
	}
}

} // namespace civ3::net

void civ3::MpSession::take_leader_civs() {
	MpSession* self = this;
	for (uint32_t k = 1;; ++k) {
		const int32_t civs = civ3::the_scenario().civilization_count - 1;
		const int32_t map_civs = civ3::the_map().civ_count;
		if (static_cast<int32_t>(k) > (map_civs < civs ? map_civs : civs)) break;
		mp_player::Record* r = mp_player::record(k);
		const int32_t kind = r->kind;
		if (kind != mp_player::remote && kind != mp_player::ai && kind != mp_player::person) continue;
		// The record's leader counts from 1 (0x00493eef: [leaders + 0x6c *
		// player - 0x14], the civ of the one before).
		const int32_t civ = net::leader(static_cast<uint32_t>(r->player) - 1)->civ;
		r->civ = civ;
		static_cast<civ3::MpSession*>(self)->civs[static_cast<int32_t>(k - 1)].select(civ);
		if (r->id == net::mp_local_id()) self->owes_record[static_cast<int32_t>(k)] = 1;
	}
}

namespace civ3::net {

void setup_take_game_rules() {
	biq::GameSetup* g = &civ3::the_scenario().game_setup;
	mp_setup::MpSetup* s = &mp_setup::the_mp_setup();
	if (g->use_time_limit) {
		s->turn_limit = g->turn_limit;
		s->time_limit = g->minute_time_limit;
	}
	s->victory_points = g->victory_point_limit;
	// The GAME record's conditions from the cities' elimination count to the
	// special unit's points, then the gold for its capture.
	int32_t* const from = &g->city_elimination_count;
	for (uint32_t k = 0; k < 11; ++k) s->victory[k] = civ3::load<int32_t>(civ3::raw_bytes(from) + 4 * k);
	s->gold_for_capture = g->gold_for_capture;
}

} // namespace civ3::net

void civ3::MpSession::take_rules_flags() {
	MpSession* self = this;
	biq::GameSetup* g = &civ3::the_scenario().game_setup;
	const bool default_rules = g->use_default_rules != 0;
	if (!(g->default_victory_conditions && default_rules)) {
		// The victory conditions' bits (0x1001f) are the record's unless it
		// keeps the default conditions, the other rules' (0x6ffe0) unless it
		// keeps the default rules.
		const uint32_t victory = (g->default_victory_conditions ? 0u : g->rules) & 0x1001f;
		const uint32_t others = (default_rules ? victory : g->rules) & 0x6ffe0;
		mp_setup::the_mp_setup().rules = victory | others;
	}
	if (self->from_save) the_game().flags |= 0x3ffff;
}

namespace civ3::net {

void setup_take_difficulty() {
	const int32_t d = leader(static_cast<uint32_t>(civ3::the_scenario().first_human_player))->difficulty;
	if (d != biq::Leader::default_difficulty) mp_setup::the_mp_setup().difficulty = d;
}

} // namespace civ3::net

void civ3::MpSession::take_save_players() {
	MpSession* self = this;
	if (!self->from_save) return;
	bool any = false;
	const uint32_t bits = the_game().player_bits;
	for (uint32_t p = 1; p < 32; ++p) {
		Player* pl = player(civ3::game_state, p);
		const int32_t id = pl->id;
		if (!(bits & (1u << (static_cast<uint32_t>(id) & 31))) || id == 0) continue;
		char* const name = pl->leader_name(civ3::game_state);
		if (std::strcmp(name, mp_player::record(static_cast<uint32_t>(mp_player::local_slot()))->name.data()) != 0)
			continue;
		any = true;
		mp_player::record(static_cast<uint32_t>(mp_player::local_slot()))->player = static_cast<int32_t>(p);
	}
	if (any) self->owes_record[mp_player::local_slot()] = 1;
}

civ3::mp_player::Record* civ3::net::SetupRecordsMessage::copy_record(mp_player::Record* out, int32_t k) {
	SetupRecordsMessage* self = this;
	std::memmove(civ3::raw_bytes(out), civ3::raw_bytes(&self->records[k]), mp_player::size);
	return out;
}

void civ3::MpSession::remove_player(int32_t slot) {
	MpSession* self = this;
	const uint32_t k = static_cast<uint32_t>(slot);
	self->joined[static_cast<int32_t>(k)] = 0;
	self->joined_at[static_cast<int32_t>(k)] = ~0u;
	ui::get_popup_form();
	if (slot < 1) return;
	if (slot == mp_player::local_slot() && slot != 1) {
		self->leaving = 1;
		self->result = net::kicked;
		static_cast<::civ3::Window*>(self)->end_modal();
	}
	mp_setup::the_mp_setup().machine_count -= 1;
	mp_player::record(k)->reset();
	self->slot_widget(k)->close();
	if (slot == 1) {
		// The host gone: every record emptied, the setup's type reset.
		self->leaving = 1;
		self->joined[1] = 0;
		self->joined_at[1] = ~0u;
		for (uint32_t r = 0; r < mp_player::records; ++r) mp_player::record(r)->reset();
		net::game_type_reset(&mp_setup::the_mp_setup(), true);
		self->result = net::host_left;
		static_cast<::civ3::Window*>(self)->end_modal();
		return;
	}
	self->hosting = 1;
	if (!self->leaving) self->redraw = 1;
}

void civ3::MpSession::add_line(const char* text, uint32_t colour) {
	MpSession* self = this;
	// The ring's indices wrap as the original's `% 256` of a signed int.
	const auto wrap = [](int32_t v) { return v % 0x100; };
	const uint32_t at = static_cast<uint32_t>(self->last_message);
	// strcpy: a line past the field's 0x103 characters (a name's line of a
	// name of 0x104 bytes) runs on into the ring's next line, and from the
	// last over its padding (pad_72525, 0x72525, 3 bytes, which nothing
	// reads) into message_colors.
	const std::string_view line = text;
	MpSession& session = *self;
	if (at + 1 < MpSession::messages_count)
		spill_text(line, session.messages[at], session.messages[at + 1]);
	else
		spill_text(line, session.messages[at], SpillSkip{sizeof session.pad_72525}, session.message_colors);
	self->message_colors[static_cast<int32_t>(at)] = colour;
	self->message_lines[static_cast<int32_t>(at)] = -1;
	const int32_t count = self->messages_scroll + 1;
	self->last_message = wrap(self->last_message + 1);
	self->messages_scroll = count > 0xff ? 0xff : count;
	const int32_t shown = wrap(self->last_message - self->first_message + 0x100);
	ScrollBar* bar = &self->messages_bar;
	if (shown < 5) {
		static_cast<::civ3::Window*>(bar)->close();
		return;
	}
	// The original goes on to drop the first line shown where 0x100 or more
	// are (0x0049151f), which a count modulo 0x100 never is.
	bar->set_range(0, shown);
	bar->set_position(self->messages_scroll);
	static_cast<::civ3::Window*>(bar)->open(0);
	self->redraw = 1;
}

