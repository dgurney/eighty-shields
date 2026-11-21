// The network game's queue of animations: arrays of 0x2000 in the network
// object (C3X's p_mp_object), by the order they play in. The original
// inlines its insertion wherever a battle queues an animation for the other
// players.
#pragma once

#include "rc/guest.h"

#include <cstdint>

namespace civ3::mp {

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

} // namespace civ3::mp
