#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

// The replay log, which the end-of-game replay shows (civ3/game/replay.cpp):
// a static object (0x00c88588), the saved game's RPLS record, holding a
// std::list of turns (RPLT), each a std::list of entries (RPLE) that the
// game adds as things happen.
namespace civ3 {

struct GameState;

// A node of an MSVC 6 std::list, whose head is a node without a value.
struct ListNode {
	struct ListNode* next;       // 0x0
	struct ListNode* prev;       // 0x4
	void* value;                 // 0x8, the item's address
	CIV3_FIELDS(next, prev, value)
};

// The iterator stores the current node, including the list's sentinel.
struct PtrListIterator {
	ListNode* node;
	CIV3_FIELDS(node)

	PtrListIterator* next(PtrListIterator* out, int32_t unused);
};
// Original PtrListIterator* size = 4.

// An MSVC 6 std::list as the ptr_list helpers take it: its allocator, which
// is empty and takes a byte, its head node and its size.
struct PtrList {
	uint8_t allocator;                 // 0x0
	uint8_t pad0[3];
	ListNode* head;              // 0x4
	int32_t size;                      // 0x8
	CIV3_FIELDS(allocator, head, size)

	PtrListIterator* begin(PtrListIterator* out);
	PtrListIterator* erase(PtrListIterator* out, ListNode* node);
	PtrListIterator* insert(PtrListIterator* out, ListNode* where, const uint32_t* value);
};

// An entry, `new 0x28`: its record is 0x1c to 0x25, which takes in the
// padding and the text's address's low half, then the text.
struct ReplayEntry : DataIO {
	// The DataIO base: 0x00, "RPLE"
	const DataIO& io() const { return *this; }
	ReplayEntry();
	~ReplayEntry() override;
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	uint8_t kind;                      // 0x1c, Replay::Kind
	uint8_t player;                    // 0x1d, whom it happened to (a city's owner, a location's holder)
	int16_t x;                         // 0x1e
	int16_t y;                         // 0x20
	uint8_t other;                     // 0x22, a second player (territory's: the old owner), 0 for most
	uint8_t pad0;
	char* text;                  // 0x24, the text's copy, or 0
	CIV3_FIELDS(io, kind, player, x, y, other, text)
};

// A turn, `new 0x34`: its record is 0x1c to 0x20, then the count and the
// entries.
struct ReplayTurn : DataIO {
	// The DataIO base: 0x00, "RPLT"
	const DataIO& io() const { return *this; }
	ReplayTurn();
	~ReplayTurn() override;
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	int32_t turn;                      // 0x1c
	uint8_t unknown_20;                // 0x20, 1 when made
	uint8_t pad0[3];
	uint8_t entries_allocator;         // 0x24, the list's empty allocator: a byte the constructor copies from its frame or its argument
	uint8_t pad1[3];
	ListNode* entries;           // 0x28, the list's head node
	int32_t entry_count;               // 0x2c
	ListNode* cursor;            // 0x30, the node the write or read is at
	CIV3_FIELDS(io, turn, unknown_20, entries_allocator, entries, entry_count, cursor)
	CIV3_SAVE_FIELDS((turn, 0x1c, 0x4), (unknown_20, 0x20, 0x1))
};

struct Replay : DataIO {
	// The DataIO base: 0x00, "RPLS"
	const DataIO& io() const { return *this; }
	// The log with its first turn, 0. Its byte at 0x1c and its first turn's
	// at 0x24 are a byte of the original's frame that nothing set, which
	// nothing reads either.
	Replay();
	// The log emptied by the clear first, which adds a first turn again.
	~Replay() override;
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	// The records' write, read and size (the DataIO vtable's slots 8, 0xc and
	// 0x10): the bytes written or read, 0 where a nested record's is not above 0.
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	uint8_t turns_allocator;           // 0x1c, as a turn's entries_allocator
	uint8_t pad0[3];
	ListNode* turns;             // 0x20, the list's head node
	int32_t turn_count;                // 0x24
	ListNode* cursor;            // 0x28
	CIV3_FIELDS(io, turns_allocator, turns, turn_count, cursor)

	// The kinds of entry, as the adders' callers give them.
	enum Kind : uint32_t {
		city_founded_0 = 0, city_founded = 1, city_razed = 2, city_razed_own = 3, city_taken = 4, wonder = 5,
		territory = 6, king = 7, princess_captured = 8, princess_picked_up = 9, princess_rescued = 10,
		location_taken = 0xb, location_lost = 0xc,
		leader = 0xd, golden_age = 0xe, scenario_placed = 0xf,
	};

	// An entry for now: first a turn for each turn since the last one's, then
	// the entry, with a copy of `text` where it is not null.
	void add(GameState&, uint8_t kind, int32_t player, int32_t x, int32_t y, const char* text, uint8_t other);
	// The log emptied and given a first turn again, that add, and the turn's and
	// the entry's destructors.
	void clear();
	void add_first_turn();
	// The turns up to the game's added, and that with the cursor set at the
	// first turn, whose turn it returns.
	void catch_up(GameState&);
	ReplayTurn* first_turn_caught_up(GameState&, const void* unused);
	// The cursor's moves through the turns, which the replay screen steps by:
	// on to the next turn and back to the previous (each that turn, or none
	// past the last or at the first), the number of the cursor's turn, and the
	// turns caught up to the game's with the last one's number.
	ReplayTurn* next_turn();
	ReplayTurn* previous_turn();
	int32_t cursor_turn_number();
	int32_t last_turn_number(GameState&);
};

} // namespace civ3

