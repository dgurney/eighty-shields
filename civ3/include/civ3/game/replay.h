// The replay log, which the end-of-game replay shows (civ3/game/replay.cpp):
// a static object (0x00c88588), the saved game's RPLS record, holding a
// std::list of turns (RPLT), each a std::list of entries (RPLE) that the
// game adds as things happen.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A node of an MSVC 6 std::list, whose head is a node without a value.
struct ListNodeLayout {
	uint32_t next;                     // 0x0
	uint32_t prev;                     // 0x4
	uint32_t value;                    // 0x8, the item's address
};
static_assert(sizeof(ListNodeLayout) == 0xc);

struct ListNode : View<ListNode, ListNodeLayout> {
	using View::View;
	CIV3_FIELDS(next, prev, value)
};

// The iterator stores the current node, including the list's sentinel.
struct PtrListIteratorLayout {
	gaddr<ListNode> node;
};
static_assert(sizeof(PtrListIteratorLayout) == 4);

struct PtrListIterator : View<PtrListIterator, PtrListIteratorLayout> {
	using View::View;
	CIV3_FIELDS(node)
};

// An MSVC 6 std::list as the ptr_list helpers take it: its allocator, which
// is empty and takes a byte, its head node and its size.
struct PtrListLayout {
	uint8_t allocator;                 // 0x0
	uint8_t pad0[3];
	uint32_t head;                     // 0x4
	int32_t size;                      // 0x8
};
static_assert(offsetof(PtrListLayout, head) == 0x4);
static_assert(offsetof(PtrListLayout, size) == 0x8);
static_assert(sizeof(PtrListLayout) == 0xc);

struct PtrList : View<PtrList, PtrListLayout> {
	using View::View;
	CIV3_FIELDS(allocator, head, size)
};

// An entry, `new 0x28`: its record is 0x1c to 0x25, which takes in the
// padding and the text's address's low half, then the text.
struct ReplayEntryLayout {
	embed<DataIO> io;                  // 0x00, "RPLE"
	uint8_t kind;                      // 0x1c, Replay::Kind
	uint8_t player;                    // 0x1d, whom it happened to (a city's owner, a location's holder)
	int16_t x;                         // 0x1e
	int16_t y;                         // 0x20
	uint8_t other;                     // 0x22, a second player (territory's: the old owner), 0 for most
	uint8_t pad0;
	uint32_t text;                     // 0x24, the text's address, or 0
};
static_assert(offsetof(ReplayEntryLayout, kind) == 0x1c);
static_assert(offsetof(ReplayEntryLayout, x) == 0x1e);
static_assert(offsetof(ReplayEntryLayout, other) == 0x22);
static_assert(offsetof(ReplayEntryLayout, text) == 0x24);
static_assert(sizeof(ReplayEntryLayout) == 0x28);

struct ReplayEntry : View<ReplayEntry, ReplayEntryLayout> {
	using View::View;
	CIV3_FIELDS(io, kind, player, x, y, other, text)
	CIV3_VIRTUAL(delete_with, DataIO::scalar_deleting_destructor, void(uint32_t))
};

// A turn, `new 0x34`: its record is 0x1c to 0x20, then the count and the
// entries.
struct ReplayTurnLayout {
	embed<DataIO> io;                  // 0x00, "RPLT"
	int32_t turn;                      // 0x1c
	uint8_t unknown_20;                // 0x20, 1 when made
	uint8_t pad0[3];
	uint8_t entries_allocator;         // 0x24, the list's empty allocator: a byte the constructor copies from its frame or its argument
	uint8_t pad1[3];
	uint32_t entries;                  // 0x28, the list's head node
	int32_t entry_count;               // 0x2c
	uint32_t cursor;                   // 0x30, the node the write or read is at
};
static_assert(offsetof(ReplayTurnLayout, turn) == 0x1c);
static_assert(offsetof(ReplayTurnLayout, entries_allocator) == 0x24);
static_assert(offsetof(ReplayTurnLayout, entries) == 0x28);
static_assert(offsetof(ReplayTurnLayout, cursor) == 0x30);
static_assert(sizeof(ReplayTurnLayout) == 0x34);

struct ReplayTurn : View<ReplayTurn, ReplayTurnLayout> {
	using View::View;
	CIV3_FIELDS(io, turn, unknown_20, entries_allocator, entries, entry_count, cursor)
	CIV3_VIRTUAL(delete_with, DataIO::scalar_deleting_destructor, void(uint32_t))
};

struct ReplayLayout {
	embed<DataIO> io;                  // 0x00, "RPLS"
	uint8_t turns_allocator;           // 0x1c, as a turn's entries_allocator
	uint8_t pad0[3];
	uint32_t turns;                    // 0x20, the list's head node
	int32_t turn_count;                // 0x24
	uint32_t cursor;                   // 0x28
};
static_assert(offsetof(ReplayLayout, turns) == 0x20);
static_assert(offsetof(ReplayLayout, turn_count) == 0x24);
static_assert(offsetof(ReplayLayout, cursor) == 0x28);
static_assert(sizeof(ReplayLayout) == 0x2c);

struct Replay : View<Replay, ReplayLayout> {
	using View::View;
	CIV3_FIELDS(io, turns_allocator, turns, turn_count, cursor)

	// The kinds of entry, as the adders' callers give them.
	enum Kind : uint32_t {
		city_founded_0 = 0, city_founded = 1, city_razed = 2, city_razed_own = 3, city_taken = 4, wonder = 5,
		territory = 6, king = 7, princess_captured = 8, princess_picked_up = 9, princess_rescued = 10,
		location_taken = 0xb, location_lost = 0xc,
		leader = 0xd, golden_age = 0xe, scenario_placed = 0xf,
	};
};

CIV3_GLOBAL(the_replay, replay, Replay);

namespace replay {

// The log's constructor (with its first turn, 0) and destructor (which
// empties it by the clear first, which adds a first turn again).
Replay construct(rc::Cpu& c, Replay r);
void destruct(rc::Cpu& c, Replay r);
// An entry for now: first a turn for each turn since the last one's, then
// the entry, with a copy of `text` where it is not null.
void add(rc::Cpu& c, Replay r, uint8_t kind, int32_t player, int32_t x, int32_t y, gaddr<const char> text,
         uint8_t other);
// The records' write, read and size (the DataIO vtable's slots 8, 0xc and
// 0x10): the bytes written or read, 0 where a nested record's is not above 0.
int32_t write(rc::Cpu& c, Replay r, gaddr<uint8_t> bytes);
int32_t read(rc::Cpu& c, Replay r, gaddr<const uint8_t> bytes);
int32_t size(rc::Cpu& c, Replay r);
int32_t write_turn(rc::Cpu& c, ReplayTurn t, gaddr<uint8_t> bytes);
int32_t read_turn(rc::Cpu& c, ReplayTurn t, gaddr<const uint8_t> bytes);
int32_t turn_size(rc::Cpu& c, ReplayTurn t);
int32_t write_entry(rc::Cpu& c, ReplayEntry e, gaddr<uint8_t> bytes);
int32_t read_entry(rc::Cpu& c, ReplayEntry e, gaddr<const uint8_t> bytes);
int32_t entry_size(rc::Cpu& c, ReplayEntry e);
// The log emptied and given a first turn again, that add, and the turn's and
// the entry's destructors.
void clear(rc::Cpu& c, Replay r);
void add_first_turn(rc::Cpu& c, Replay r);
// The turns up to the game's added, and that with the cursor set at the
// first turn, whose turn it returns.
void catch_up(rc::Cpu& c, Replay r);
uint32_t first_turn_caught_up(rc::Cpu& c, Replay r, uint32_t unused);
// The cursor's moves through the turns, which the replay screen steps by:
// on to the next turn and back to the previous (each that turn, or none
// past the last or at the first), the number of the cursor's turn, and the
// turns caught up to the game's with the last one's number.
uint32_t next_turn(rc::Cpu& c, Replay r);
uint32_t previous_turn(rc::Cpu& c, Replay r);
int32_t cursor_turn_number(rc::Cpu& c, Replay r);
int32_t last_turn_number(rc::Cpu& c, Replay r);
void destruct_turn(rc::Cpu& c, ReplayTurn t);
uint32_t destruct_entry(rc::Cpu& c, ReplayEntry e);

} // namespace replay

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::replay::construct, replay_construct);
CIV3_NATIVE(thiscall, civ3::replay::destruct, replay_destruct);
CIV3_NATIVE(thiscall, civ3::replay::clear, replay_clear);
CIV3_NATIVE(thiscall, civ3::replay::add_first_turn, replay_add_first_turn);
CIV3_NATIVE(thiscall, civ3::replay::destruct_turn, replay_turn_destruct);
CIV3_NATIVE(thiscall, civ3::replay::destruct_entry, replay_entry_destruct);
CIV3_NATIVE(thiscall, civ3::replay::add, replay_add);
CIV3_NATIVE(thiscall, civ3::replay::catch_up, replay_catch_up);
CIV3_NATIVE(thiscall, civ3::replay::first_turn_caught_up, replay_first_turn_caught_up);
CIV3_NATIVE(thiscall, civ3::replay::next_turn, replay_next_turn);
CIV3_NATIVE(thiscall, civ3::replay::previous_turn, replay_previous_turn);
CIV3_NATIVE(thiscall, civ3::replay::cursor_turn_number, replay_cursor_turn_number);
CIV3_NATIVE(thiscall, civ3::replay::last_turn_number, replay_last_turn_number);
CIV3_NATIVE(thiscall, civ3::replay::write, replay_write);
CIV3_NATIVE(thiscall, civ3::replay::read, replay_read);
CIV3_NATIVE(thiscall, civ3::replay::size, replay_record_size);
CIV3_NATIVE(thiscall, civ3::replay::write_turn, replay_turn_write);
CIV3_NATIVE(thiscall, civ3::replay::read_turn, replay_turn_read);
CIV3_NATIVE(thiscall, civ3::replay::turn_size, replay_turn_size);
CIV3_NATIVE(thiscall, civ3::replay::write_entry, replay_entry_write);
CIV3_NATIVE(thiscall, civ3::replay::read_entry, replay_entry_read);
CIV3_NATIVE(thiscall, civ3::replay::entry_size, replay_entry_size);
