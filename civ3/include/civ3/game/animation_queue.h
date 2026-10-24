// The network game's queue of animations (docs/re/combat.md,
// "Bombardment"): arrays of 0x2000 in the network object (C3X's
// p_mp_object), by the order they play in. The original inlines its
// insertion wherever a battle queues an animation for the other players.
#pragma once

#include "rc/guest.h"

#include <cstdint>

namespace civ3::mp {

// Queues an animation of a kind of the unit of an id, for a player, at a
// time: before the first entry not yet started that is later, else after the
// last of those queued (one with a time). The arrays but one move up past it,
// and it is written in all of them; a full queue's last entry moves into the
// next array's first, as the original's does.
void queue_animation(rc::Cpu& c, int32_t unit, int32_t kind, int32_t player, uint32_t time);

} // namespace civ3::mp
