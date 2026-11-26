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
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Bytes;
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
using ArrayField = civ3::Ptr<civ3::Field<int32_t>> (HistoryTurn::*)() const;
// The arrays in the record's order, but the victory points'.
constexpr ArrayField arrays[] = {&HistoryTurn::players, &HistoryTurn::power, &HistoryTurn::scores,
                            &HistoryTurn::cultures};

HistoryTurn new_turn(Cpu& c) {
	const HistoryTurn t = HistoryTurn(c, civ3::direct<civ3::crt::operator_new>(c, sizeof(HistoryTurn::Layout)).as<HistoryTurn>());
	if (!t) return t;
	t.vtable() = CIV3_VTABLE(history_turn_vtable);
	t.next() = nullptr;
	t.players() = nullptr;
	t.power() = nullptr;
	t.scores() = nullptr;
	t.cultures() = nullptr;
	t.victory_points() = nullptr;
	return t;
}

// A turn's array copied to the record at `at`.
void write_array(Cpu& c, const HistoryTurn& t, ArrayField array, const Bytes& bytes, uint32_t& at) {
	const uint32_t n = array_bytes(t);
	(bytes + at).copy_forward(c, Bytes((t.*array)()), n);
	at += n;
}

// An array of the turn's count allocated into the field, and the record's
// bytes at `at` copied into it.
void read_array(Cpu& c, const History& h, ArrayField array, const Bytes& bytes, uint32_t& at) {
	const uint32_t n = array_bytes(*h.last());
	((*h.last()).*array)().set(civ3::direct<civ3::crt::operator_new>(c, n).as<int32_t>());
	Bytes(((*h.last()).*array)()).copy_forward(c, bytes + at, array_bytes(*h.last()));
	at += n;
}

} // namespace

namespace civ3::history {

int32_t write(Cpu& c, History h, gaddr<uint8_t> record) {
	const Bytes bytes(c, record);
	HistoryTurn t = *h.first();
	bytes.at<uint32_t>(0) = h.io().fourcc();
	bytes.at<int32_t>(4) = h.turn_count();
	bytes.at<uint32_t>(8) = h.players();
	uint32_t at = header;
	for (int32_t i = 0; i < h.turn_count(); ++i) {
		bytes.at<int32_t>(at) = t.turn();
		bytes.at<int32_t>(at + 4) = t.year();
		bytes.at<int32_t>(at + 8) = t.count();
		at += turn_header;
		for (const ArrayField array : arrays) write_array(c, t, array, bytes, at);
		if (point_game(c)) write_array(c, t, &HistoryTurn::victory_points, bytes, at);
		t = *t.next();
	}
	return static_cast<int32_t>(at);
}

// Each turn goes after the list's last, or starts the list where it has
// none; where its allocation fails the last turn's next and the last are
// cleared, and the reads of the turn crash.
int32_t read(Cpu& c, History h, gaddr<const uint8_t> record) {
	const Bytes bytes(c, record);
	h.turn_count() = bytes.at<int32_t>(4);
	h.players() = bytes.at<uint32_t>(8);
	uint32_t at = header;
	for (int32_t i = 0; i < h.turn_count(); ++i) {
		if (h.last()) {
			const HistoryTurn t = new_turn(c);
			h.last()->next().set(t);
			h.last().set(h.last()->next().get());
		} else {
			const HistoryTurn t = new_turn(c);
			h.last() = t;
			h.first() = t;
		}
		const HistoryTurn t = *h.last();
		t.turn() = bytes.at<int32_t>(at);
		t.year() = bytes.at<int32_t>(at + 4);
		t.count() = bytes.at<int32_t>(at + 8);
		at += turn_header;
		for (const ArrayField array : arrays) read_array(c, h, array, bytes, at);
		if (point_game(c)) read_array(c, h, &HistoryTurn::victory_points, bytes, at);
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
