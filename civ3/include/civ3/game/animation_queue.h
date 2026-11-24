// The network game's queue of animations: arrays of 0x2000 in the network
// object (C3X's p_mp_object), by the order they play in. The original
// inlines its insertion wherever a battle queues an animation for the other
// players.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::mp {

// The two queues' arrays, in the network object from 0x2268 (mp_object's
// queues_at) to its meetings: an entry's fields at the same index of each.
inline constexpr uint32_t queue_entries = 0x2000;
struct QueuesLayout {
	// The queue of animations, by the order they play in (queue_animation).
	uint8_t started[queue_entries];    // 0x00000 (mp_object+0x2268), set as it is taken
	int32_t unit[queue_entries];       // 0x02000, the unit's id, or -1 for none
	int32_t kind[queue_entries];       // 0x0a000, the Animation::Kind it plays
	int32_t player[queue_entries];     // 0x12000, the player it is queued for, or -1
	uint8_t played[queue_entries];     // 0x1a000, set as it plays
	uint8_t flag_b[queue_entries];     // 0x1c000, the attacker's advance's fortifying of the defender
	// What its end sends (mp_play_animations' cases, 0 to 9) and how it
	// plays: 1 to 9 as the unit's attack, an interception's message or
	// none, the others as its kind; -1 for none. The insertion moves the
	// other arrays but not this one.
	int32_t action[queue_entries];     // 0x1e000
	int32_t by[queue_entries];         // 0x26000, an action's other unit's id or a place's x
	int32_t facing[queue_entries];     // 0x2e000, a direction or a place's y
	uint8_t byte_38268[queue_entries]; // 0x36000, what a unit's order (case 1) carries [what: not known]
	uint32_t time[queue_entries];      // 0x38000, when it was queued, 0 for a free entry
	// The queue of moves, after it (queue_move).
	uint8_t move_started[queue_entries]; // 0x40000
	int32_t move_unit[queue_entries];    // 0x42000, the unit's id, or -1
	int32_t move_x[queue_entries];       // 0x4a000, where it moves from
	int32_t move_y[queue_entries];       // 0x52000
	int32_t move_step[queue_entries];    // 0x5a000, the neighbour it moves to
	uint8_t move_follow[queue_entries];  // 0x62000, the direction it faces, which its animation takes as `follow`
	uint8_t move_fast[queue_entries];    // 0x64000
	uint8_t move_done[queue_entries];    // 0x66000, set as it plays
	uint32_t move_time[queue_entries];   // 0x68000
	uint8_t moves_changed;               // 0x70000, set by a move queued, cleared as the animations start
	uint8_t pad[3];
	int32_t other[queue_entries];        // 0x70004, an action 6's other unit's id
};
static_assert(offsetof(QueuesLayout, unit) == 0x4268 - 0x2268);
static_assert(offsetof(QueuesLayout, action) == 0x20268 - 0x2268);
static_assert(offsetof(QueuesLayout, time) == 0x3a268 - 0x2268);
static_assert(offsetof(QueuesLayout, move_unit) == 0x44268 - 0x2268);
static_assert(offsetof(QueuesLayout, move_time) == 0x6a268 - 0x2268);
static_assert(offsetof(QueuesLayout, moves_changed) == 0x72268 - 0x2268);
static_assert(offsetof(QueuesLayout, other) == 0x7226c - 0x2268);
static_assert(sizeof(QueuesLayout) == 0x7a26c - 0x2268);

struct Queues : View<Queues, QueuesLayout> {
	using View::View;
	CIV3_FIELDS(started, unit, kind, player, played, flag_b, action, by, facing, byte_38268, time, move_started,
	            move_unit, move_x, move_y, move_step, move_follow, move_fast, move_done, move_time, moves_changed, other)
	static constexpr uint32_t at = 0x2268;
};

CIV3_GLOBAL(animation_queues, mp_animation_queues, Queues);

// Queues an animation of a kind of the unit of an id, for a player, at a
// time: before the first entry not yet started that is later, else after the
// last of those queued (one with a time). The arrays but one move up past it,
// and it is written in all of them; a full queue's last entry moves into the
// next array's first, as the original's does.
// The capture's death of the last unit has the entry's dword apart, the
// attacker's id and the direction it faces set (2, the id, the direction):
// the others leave all three -1. The attacker's advance's fortifying of the
// defender sets the entry's byte at 0x1e268 (flag_b), the others clear it.
void queue_animation(rc::Cpu& c, int32_t unit, int32_t kind, int32_t player, uint32_t time, uint32_t apart = ~0u,
                     uint32_t by = ~0u, uint32_t facing = ~0u, uint8_t flag_b = 0);
// The same of every field of the entry, as mp_queue_animation (0x0046b9f0)
// takes them: the byte at 0x38268 (flag_c) and the last dword too.
void queue_entry(rc::Cpu& c, int32_t unit, int32_t kind, int32_t player, uint8_t flag_b, uint32_t apart, uint32_t by,
                 uint32_t facing, uint8_t flag_c, uint32_t time, uint32_t last);
// Queues a unit's move from (x, y) to the neighbour `step` (map_neighbor_index's)
// facing `direction`, at a time, in the queue of moves, arrays of 0x2000 after
// the animations': before the first entry with a later time, the entries up to
// the next free one moving up, else after the last with a time. Marks the
// queue as changed.
void queue_move(rc::Cpu& c, int32_t unit, int32_t x, int32_t y, int32_t step, uint8_t direction, uint32_t time);
// Whether the queue of moves holds an entry of the unit of an id, as the
// unit's move asks: all of its 0x2000 entries, used or not; and the same of
// the queue of animations.
bool move_queued(const rc::Cpu& c, int32_t unit);
bool animation_queued(const rc::Cpu& c, int32_t unit);
// Every entry of the unit of an id in both queues emptied (mp_forget_unit,
// 0x0046be70): the ids, players and the dwords of what they do -1, the rest
// 0, as the queues' reset leaves them, but for the animations' started
// bytes, their byte at 0x38268 and last dword, and the queue of moves'
// changed byte, which it leaves.
void forget_unit(rc::Cpu& c, int32_t unit);
// Both queues emptied, as mp_reset (0x00468570..0x004685ff) clears them:
// the moves' changed byte, then every entry's fields, the ids, players,
// places and directions -1 and the rest 0, but the animations' last dword.
void reset_queues(rc::Cpu& c);

} // namespace civ3::mp
