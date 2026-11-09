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
#include "civ3/override.h"

namespace {

using civ3::Field;
using civ3::History;
using civ3::HistoryTurn;
using rc::Cpu;

// Game::flags: a game of victory points, whose turns have them.
constexpr uint32_t point_games = 0x26000;
// The record's header and a turn's, its turn, year and count.
constexpr uint32_t header = 0xc, turn_header = 0xc;

bool point_game(const Cpu& c) { return (civ3::the_game(c).flags() & point_games) != 0; }

// A turn's arrays' bytes, its count of dwords as the original shifts it.
uint32_t array_bytes(const HistoryTurn& t) { return static_cast<uint32_t>(t.count().get()) << 2; }

// A turn's array field, by its accessor.
using ArrayField = civ3::Ptr<Field<int32_t>> (HistoryTurn::*)() const;
// The arrays in the record's order, but the victory points'.
constexpr ArrayField arrays[] = {&HistoryTurn::players, &HistoryTurn::unknown_28, &HistoryTurn::scores,
                            &HistoryTurn::cultures};

HistoryTurn new_turn(Cpu& c) {
	const HistoryTurn t{c.mem, civ3::direct<civ3::crt::operator_new>(c, sizeof(HistoryTurn::Layout)).addr};
	if (!t) return t;
	t.vtable() = civ3::globals::history_turn_vtable;
	t.next() = nullptr;
	t.players() = nullptr;
	t.unknown_28() = nullptr;
	t.scores() = nullptr;
	t.cultures() = nullptr;
	t.victory_points() = nullptr;
	return t;
}

// A turn's array copied to the record at `at`.
void write_array(Cpu& c, const HistoryTurn& t, ArrayField array, uint32_t bytes, uint32_t& at) {
	const uint32_t n = array_bytes(t);
	civ3::copy_forward(c, bytes + at, (t.*array)().get(), n);
	at += n;
}

// An array of the turn's count allocated into the field, and the record's
// bytes at `at` copied into it.
void read_array(Cpu& c, const History& h, ArrayField array, uint32_t bytes, uint32_t& at) {
	const uint32_t n = array_bytes(*h.last());
	((*h.last()).*array)().set(civ3::direct<civ3::crt::operator_new>(c, n).addr);
	civ3::copy_forward(c, ((*h.last()).*array)().get(), bytes + at, array_bytes(*h.last()));
	at += n;
}

} // namespace

namespace civ3::history {

int32_t write(Cpu& c, History h, gaddr<uint8_t> bytes) {
	HistoryTurn t = *h.first();
	Field<uint32_t>(c.mem, bytes.addr) = h.io().fourcc();
	Field<int32_t>(c.mem, bytes.addr + 4) = h.turn_count();
	Field<uint32_t>(c.mem, bytes.addr + 8) = h.players();
	uint32_t at = header;
	for (int32_t i = 0; i < h.turn_count(); ++i) {
		Field<int32_t>(c.mem, bytes.addr + at) = t.turn();
		Field<int32_t>(c.mem, bytes.addr + at + 4) = t.year();
		Field<int32_t>(c.mem, bytes.addr + at + 8) = t.count();
		at += turn_header;
		for (const ArrayField array : arrays) write_array(c, t, array, bytes.addr, at);
		if (point_game(c)) write_array(c, t, &HistoryTurn::victory_points, bytes.addr, at);
		t = *t.next();
	}
	return static_cast<int32_t>(at);
}

// Each turn goes after the list's last, or starts the list where it has
// none; where its allocation fails the last turn's next and the last are
// cleared, and the reads of the turn crash.
int32_t read(Cpu& c, History h, gaddr<const uint8_t> bytes) {
	h.turn_count() = Field<int32_t>(c.mem, bytes.addr + 4);
	h.players() = Field<uint32_t>(c.mem, bytes.addr + 8);
	uint32_t at = header;
	for (int32_t i = 0; i < h.turn_count(); ++i) {
		if (h.last()) {
			const HistoryTurn t = new_turn(c);
			h.last()->next().set(t.addr);
			h.last().set(h.last()->next().get());
		} else {
			const HistoryTurn t = new_turn(c);
			h.last() = t;
			h.first() = t;
		}
		const HistoryTurn t = *h.last();
		t.turn() = Field<int32_t>(c.mem, bytes.addr + at);
		t.year() = Field<int32_t>(c.mem, bytes.addr + at + 4);
		t.count() = Field<int32_t>(c.mem, bytes.addr + at + 8);
		at += turn_header;
		for (const ArrayField array : arrays) read_array(c, h, array, bytes.addr, at);
		if (point_game(c)) read_array(c, h, &HistoryTurn::victory_points, bytes.addr, at);
	}
	return static_cast<int32_t>(at);
}

// The turns of the list, whatever the count of turns says.
int32_t record_size(Cpu& c, History h) {
	uint32_t n = header;
	const bool points = h.first() && point_game(c);
	for (HistoryTurn t = *h.first(); t; t = *t.next()) {
		const uint32_t count = static_cast<uint32_t>(t.count().get());
		n += turn_header + (count << 4);
		if (points) n += count * 4;
	}
	return static_cast<int32_t>(n);
}

} // namespace civ3::history

CIV3_ADAPTER(history_write, civ3::history::write);
CIV3_ADAPTER(history_read, civ3::history::read);
CIV3_ADAPTER(history_record_size, civ3::history::record_size);
