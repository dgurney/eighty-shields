// The setup screen's life and its static objects
// (civ3/include/civ3/ui/mp_setup_screen.h): the screen, its pickers and the
// players' records.

#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/window.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/controls.h"
#include "civ3/game/map.h"
#include "civ3/ui/mp_setup_screen.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_load.h"
#include "civ3/exe_names.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

} // namespace civ3::ui

civ3::MpSetupSlot::MpSetupSlot() { id = 0; }
civ3::MpSetupSlot::~MpSetupSlot() { id = 0; }

civ3::MpSession::MpSession() = default;
// The members' destructors the original inlines (the chat field's and its
// scroll bar's) are theirs.
civ3::MpSession::~MpSession() = default;

void civ3::MpSession::delete_instance(uint32_t flags) {
	this->~MpSession();
	if (flags & 1) crt::operator_delete(this);
}

void civ3::MpSession::delete_owned(uint32_t flags) {
	static_cast<MpSession*>(Form::from_surface(static_cast<Surface*>(this)))->MpSession::delete_instance(flags);
}

namespace civ3::ui {

int32_t mp_session_player_limit() {
	const int32_t civs = civ3::the_scenario().civilization_count - 1;
	return std::min(civ3::the_map().civ_count, civs);
}

void mp_player_record_swap(mp_player::Record* self, mp_player::Record* other) {
	std::array<uint8_t, mp_player::size> held;
	std::memcpy(held.data(), raw_bytes(other), held.size());
	std::memmove(raw_bytes(other), raw_bytes(self), held.size());
	std::memmove(raw_bytes(self), held.data(), held.size());
}

namespace {

bool played(int32_t kind) {
	return kind == mp_player::remote || kind == mp_player::person || kind == mp_player::ai;
}
bool unplayed(int32_t kind) { return kind == mp_player::open || kind == mp_player::closed; }

} // namespace

void mp_sort_player_records() {
	MpSession* screen = &the_mp_session();
	Scenario* scenario = &civ3::the_scenario();
	const auto record = [&](int32_t k) { return mp_player::record(k); };
	const auto leaders = [&] {
		return civ3::the_scenario().leader_count > 0 &&
		       civ3::the_scenario().first_human_player > -1;
	};
	const auto leader = [&](int32_t k) {
		return (civ3::the_scenario().leaders + k);
	};
	const auto swap = [&](int32_t a, int32_t b) { mp_player_record_swap(record(a), record(b)); };
	const auto limit = [&] {
		return std::min(civ3::the_map().civ_count,
		                civ3::the_scenario().civilization_count - 1);
	};
	// A new game's played slots moved before the open and closed ones, a
	// played one from the end each time with the first unplayed (whose
	// kinds the searches take without a bound: a kind of neither sort
	// stops the first one for good). Without a scenario's human leaders
	// their players swap in the scenario too, and the records take their
	// places' numbers; with them, the records' numbers [what: not known,
	// unknown_620] where they are set.
	int32_t a = 1, b = 8;
	if (!leaders()) {
		while (!screen->from_save && a < b) {
			while (played(record(a)->kind)) ++a;
			while (unplayed(record(b)->kind) && b > 0) --b;
			if (!unplayed(record(a)->kind) || !played(record(b)->kind) || b <= a) continue;
			if (screen->from_save) break;
			scenario->swap_players(record(a)->player, record(b)->player);
			swap(a, b);
			if (!leaders()) {
				record(a)->player = a;
				record(a)->slot = a;
				record(b)->player = b;
				record(b)->slot = b;
			}
		}
	} else if (!screen->from_save) {
		while (a < b) {
			while (played(record(a)->kind)) ++a;
			while (unplayed(record(b)->kind) && b > 0) --b;
			if (!unplayed(record(a)->kind) || !played(record(b)->kind)) continue;
			if (a >= b) break;
			swap(a, b);
			if (record(a)->slot > 0) record(a)->slot = a;
			if (record(b)->slot > 0) record(b)->slot = b;
		}
	}
	for (;;) {
		if (leaders()) {
			// The played records in their players' order, by adjacent
			// swaps until none is made.
			bool sorted = true;
			for (int32_t i = 1; i < limit(); ++i) {
				mp_player::Record* r = record(i), *next = record(i + 1);
				if (r->player <= next->player || !played(r->kind) || !played(next->kind) || screen->from_save) continue;
				sorted = false;
				swap(i, i + 1);
				record(i)->slot = i;
				record(i + 1)->slot = i + 1;
			}
			if (sorted) break;
		} else {
			// A saved game's records with machines moved to their players'
			// places, until none moves.
			if (!screen->from_save) break;
			bool placed = true;
			for (int32_t i = 1; i <= static_cast<int32_t>(mp_player::machines); ++i) {
				mp_player::Record* r = record(i);
				if (r->player == i || r->id == 0) continue;
				swap(i, r->player);
				placed = false;
			}
			if (placed) break;
		}
	}
	// With a scenario's human leaders, the scenario's leaders swapped so
	// that each played record's civilization has its slot's leader: the
	// first later leader of it moved to the slot.
	if (!leaders()) return;
	for (int32_t i = 1; i < limit(); ++i) {
		mp_player::Record* r = record(i);
		if (!played(r->kind)) continue;
		const int32_t civ = r->civ;
		if (leader(i - 1)->civ == civ) continue;
		for (int32_t j = i; j < civ3::the_scenario().leader_count; ++j) {
			if (leader(j)->civ != civ) continue;
			scenario->swap_players(j, i - 1);
			break;
		}
	}
}

} // namespace civ3::ui

// The static constructor of the global mp_session (in the C runtime's
// table of initialisers), and its destructor registered.
uint32_t civ3::ui::mp_session_static_initialize() {
	new (&civ3::the_mp_session()) MpSession;
	return platform::lifetime::on_exit(&civ3::ui::mp_session_static_destroy);
}

// That destructor, which exit calls.
void civ3::ui::mp_session_static_destroy() { std::destroy_at(&civ3::the_mp_session()); }

// A static object of no constructor and an empty destructor after the
// screen's [what: which global], whose destructor it registers.
uint32_t civ3::ui::mp_empty_static_initialize() { return platform::lifetime::on_exit(&civ3::ui::mp_empty_static_destroy); }
void civ3::ui::mp_empty_static_destroy() {}

// The players' records' static constructor: the 33 records constructed,
// and their destructor registered.
uint32_t civ3::ui::mp_player_records_static_initialize() {
	std::uninitialized_default_construct_n(mp_player::record(0), mp_player::count);
	return platform::lifetime::on_exit(&civ3::ui::mp_player_records_static_destroy);
}

// The records' destructor, an empty one that the linker folded with the
// scenario records' base's.
void civ3::ui::mp_player_records_static_destroy() { std::destroy_n(mp_player::record(0), mp_player::count); }

// The setup's slots of names emptied, in the C runtime's table of
// initialisers.
void civ3::ui::mp_slots_static_initialize() { mp_setup::clear_slots(); }

