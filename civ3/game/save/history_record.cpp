// The history's HIST record (civ3/include/civ3/game/score.h): its FOURCC, its
// count of turns and the players they have counted, then each turn's turn,
// year and count and its arrays of `count` dwords, the victory points' only in
// games of victory points. Not a DataIO record: the methods write and read
// the bytes themselves, and the read checks neither the FOURCC nor a size.
//
// The write and the read take the game's flags as each turn comes, the size
// once. The read makes each turn as the turn's constructor inlined there does
// (the vtable, no next turn and no arrays) and allocates its arrays unchecked:
// a failed allocation crashes it, as the original.

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/score.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

namespace {

using civ3::History;
using civ3::HistoryTurn;
// Game::flags: a game of victory points, whose turns have them.
constexpr uint32_t point_games = 0x26000;
// The record's header, and each turn's: its turn, year and count.
struct Header {
	uint32_t fourcc;
	int32_t turn_count;
	uint32_t players;
};
struct TurnHeader {
	int32_t turn;
	int32_t year;
	int32_t count;
};
constexpr uint32_t history_header = sizeof(Header), turn_header = sizeof(TurnHeader);
static_assert(history_header == 0xc && turn_header == 0xc);

bool point_game(civ3::GameState& rules_state) { return (rules_state.game.flags & point_games) != 0; }

// A turn's arrays' bytes, its count of dwords as the original shifts it.
uint32_t array_bytes(HistoryTurn* t) { return static_cast<uint32_t>(t->count) << 2; }

// A turn's array field, by its accessor.
using ArrayField = int32_t* HistoryTurn::*;
// The arrays in the record's order, but the victory points'.
constexpr ArrayField arrays[] = {&HistoryTurn::players, &HistoryTurn::power, &HistoryTurn::scores,
                            &HistoryTurn::cultures};

HistoryTurn* new_turn() {
	HistoryTurn* t = static_cast<HistoryTurn*>(civ3::crt::operator_new(sizeof(HistoryTurn)));
	if (!t) return t;
	new (t) civ3::HistoryTurn;
	t->next = nullptr;
	t->players = nullptr;
	t->power = nullptr;
	t->scores = nullptr;
	t->cultures = nullptr;
	t->victory_points = nullptr;
	return t;
}

// A turn's array copied to the record at `at`.
void write_array(HistoryTurn* t, ArrayField array, uint8_t* bytes, uint32_t& at) {
	const uint32_t n = array_bytes(t);
	civ3::copy_forward(bytes + at, civ3::raw_bytes(t->*array), n);
	at += n;
}

// An array of the turn's count allocated into the field, and the record's
// bytes at `at` copied into it.
void read_array(History* h, ArrayField array, const uint8_t* bytes, uint32_t& at) {
	const uint32_t n = array_bytes(h->last);
	h->last->*array = static_cast<int32_t*>(civ3::crt::operator_new(n));
	civ3::copy_forward(civ3::raw_bytes(h->last->*array), bytes + at, array_bytes(h->last));
	at += n;
}

} // namespace

uint32_t civ3::History::write(civ3::GameState& rules_state, void* a0) {
	History* h = this;
	uint8_t* record = static_cast<uint8_t*>(a0);
	uint8_t* const bytes = civ3::raw_bytes(record);
	HistoryTurn* t = h->first;
	civ3::store(bytes, Header{h->fourcc, h->turn_count, h->players});
	uint32_t at = history_header;
	for (int32_t i = 0; i < h->turn_count; ++i) {
		civ3::store(bytes + at, TurnHeader{t->turn, t->year, t->count});
		at += turn_header;
		for (const ArrayField array : arrays) write_array(t, array, bytes, at);
		if (point_game(rules_state)) write_array(t, &HistoryTurn::victory_points, bytes, at);
		t = t->next;
	}
	return static_cast<int32_t>(at);
}

// Each turn goes after the list's last, or starts the list where it has
// none; where its allocation fails the last turn's next and the last are
// cleared, and the reads of the turn crash.
uint32_t civ3::History::read(civ3::GameState& rules_state, void* a0) {
	History* h = this;
	const uint8_t* record = static_cast<const uint8_t*>(a0);
	const uint8_t* const bytes = civ3::raw_bytes(record);
	const Header saved = civ3::load<Header>(bytes);
	h->turn_count = saved.turn_count;
	h->players = saved.players;
	uint32_t at = history_header;
	for (int32_t i = 0; i < h->turn_count; ++i) {
		if (h->last) {
			HistoryTurn* t = new_turn();
			h->last->next = t;
			h->last = h->last->next;
		} else {
			HistoryTurn* t = new_turn();
			h->last = t;
			h->first = t;
		}
		HistoryTurn* t = h->last;
		const TurnHeader turn = civ3::load<TurnHeader>(bytes + at);
		t->turn = turn.turn;
		t->year = turn.year;
		t->count = turn.count;
		at += turn_header;
		for (const ArrayField array : arrays) read_array(h, array, bytes, at);
		if (point_game(rules_state)) read_array(h, &HistoryTurn::victory_points, bytes, at);
	}
	return static_cast<int32_t>(at);
}

// The turns of the list, whatever the count of turns says.
uint32_t civ3::History::record_size(civ3::GameState& rules_state) {
	History* h = this;
	uint32_t n = history_header;
	const bool points = h->first && point_game(rules_state);
	for (HistoryTurn* t = h->first; t; t = t->next) {
		const uint32_t count = static_cast<uint32_t>(t->count);
		n += turn_header + (count << 4);
		if (points) n += count * 4;
	}
	return static_cast<int32_t>(n);
}

