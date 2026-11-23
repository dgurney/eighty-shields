// A unit's reference to the other unit of a network game's battle: the part
// at 0x22c of the unit, whose 0x1c is the unit's `opponent` (its id, or -1),
// which mp_fight and fighter_fight set and read.

#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

// unit_opponent_set(unit): the opponent made `unit`'s id, or -1 for none.
// Returns what the original leaves: the id, or 0 for none.
CIV3_THISCALL(unit_opponent_set, 1) {
	const uint32_t unit = A(0);
	const uint32_t id = unit ? rc::rd32(c.mem, unit + offsetof(civ3::Unit::Layout, id)) : 0;
	rc::wr32(c.mem, c.ecx + 0x1c, unit ? id : 0xffffffff);
	return id;
}

// unit_opponent(): the opponent's unit of the unit list, or 0 for none.
CIV3_THISCALL(unit_opponent, 0) {
	return civ3::the_unit_list(c).object(static_cast<int32_t>(rc::rd32(c.mem, c.ecx + 0x1c)));
}
