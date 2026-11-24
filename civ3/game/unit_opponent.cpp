// A unit's reference to the other unit of a network game's battle: the part
// at 0x22c of the unit, whose 0x1c is the unit's `opponent` (its id, or -1),
// which mp_fight and fighter_fight set and read.

#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

// A missing opponent is stored as -1 and returns zero.
int32_t civ3::units::set_opponent(rc::Cpu&, UnitBattle battle, Unit other) {
	const int32_t id = other ? other.id().get() : 0;
	battle.opponent() = other ? id : -1;
	return id;
}

civ3::Unit civ3::units::opponent(rc::Cpu& c, UnitBattle battle) {
	return find_unit(the_unit_list(c), battle.opponent());
}

CIV3_ADAPTER(unit_opponent_set, civ3::units::set_opponent);
CIV3_ADAPTER(unit_opponent, civ3::units::opponent);
