// The replay log, which the end-of-game replay shows: a static object (Steam
// 0x00caada8, GOG 0x00c88588), the saved game's RPLS record, holding a
// std::list of turns (RPLT), each a std::list of entries (RPLE) that the
// game adds as things happen (Steam 0x00598bf0). Its read: Steam 0x00598a10,
// a turn's 0x00598430.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/view.h"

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

// An entry, `new 0x28`: its record is 0x1c to 0x25, which takes in the
// padding and the text's address's low half, then the text.
struct ReplayEntryLayout {
	embed<DataIO> io;                  // 0x00, "RPLE"
	uint8_t kind;                      // 0x1c, as the adder's first argument
	uint8_t unknown_1d;                // 0x1d
	int16_t x;                         // 0x1e [likely]
	int16_t y;                         // 0x20 [likely]
	uint8_t unknown_22;                // 0x22
	uint8_t pad0;
	uint32_t text;                     // 0x24, the text's address, or 0
};
static_assert(offsetof(ReplayEntryLayout, kind) == 0x1c);
static_assert(offsetof(ReplayEntryLayout, x) == 0x1e);
static_assert(offsetof(ReplayEntryLayout, unknown_22) == 0x22);
static_assert(offsetof(ReplayEntryLayout, text) == 0x24);
static_assert(sizeof(ReplayEntryLayout) == 0x28);

struct ReplayEntry : View<ReplayEntry, ReplayEntryLayout> {
	using View::View;
	CIV3_FIELDS(io, kind, unknown_1d, x, y, unknown_22, text)
};

// A turn, `new 0x34`: its record is 0x1c to 0x20, then the count and the
// entries.
struct ReplayTurnLayout {
	embed<DataIO> io;                  // 0x00, "RPLT"
	int32_t turn;                      // 0x1c
	uint8_t unknown_20;                // 0x20, 1 when made
	uint8_t pad0[3];
	uint8_t unset_24;                  // 0x24, a byte the constructor copies from its frame or its argument
	uint8_t pad1[3];
	uint32_t entries;                  // 0x28, the list's head node
	int32_t entry_count;               // 0x2c
	uint32_t cursor;                   // 0x30, the node the write or read is at
};
static_assert(offsetof(ReplayTurnLayout, turn) == 0x1c);
static_assert(offsetof(ReplayTurnLayout, unset_24) == 0x24);
static_assert(offsetof(ReplayTurnLayout, entries) == 0x28);
static_assert(offsetof(ReplayTurnLayout, cursor) == 0x30);
static_assert(sizeof(ReplayTurnLayout) == 0x34);

struct ReplayTurn : View<ReplayTurn, ReplayTurnLayout> {
	using View::View;
	CIV3_FIELDS(io, turn, unknown_20, unset_24, entries, entry_count, cursor)
};

struct ReplayLayout {
	embed<DataIO> io;                  // 0x00, "RPLS"
	uint8_t unset_1c;                  // 0x1c, as unset_24 of a turn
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
	CIV3_FIELDS(io, unset_1c, turns, turn_count, cursor)
};

} // namespace civ3
