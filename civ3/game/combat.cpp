// The battle's choice of defender (civ3/include/civ3/game/fighter.h,
// docs/re/combat.md). The code is the same in both releases. The original
// asks a unit for the king's ability and its attack strength twice over;
// the queries read and write nothing, so once is enough.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(unit_carried_count);

namespace {

using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

// The king's ability (biq's "King") and the army's, by has_ability's index.
constexpr int32_t king = 0x1d;
constexpr int32_t army = static_cast<int32_t>(UnitType::army);

bool has(Cpu& c, Unit u, int32_t ability) { return civ3::direct<civ3::units::has_ability>(c, u, ability); }

// An army carries nothing of its own here: its units are in it, not aboard.
int32_t carried(Cpu& c, Unit u) {
	return has(c, u, army) ? 0 : static_cast<int32_t>(civ3::call_method(c, civ3_unit_carried_count, u.addr));
}

int32_t bombard_strength(const Cpu& c, Unit u) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(u.type())]
		.bombard_strength();
}

} // namespace

namespace civ3::fighter {

bool prefer_defender(rc::Cpu& c, Fighter, Unit u, int32_t strength, Unit best, int32_t best_strength,
                     bool positive) {
	if (best && strength > 0) {
		const bool u_king = has(c, u, king), best_king = has(c, best, king);
		if (u_king != best_king) return best_king;
	}
	if (strength > best_strength) return true;
	if (strength == best_strength && strength == 0 && has(c, u, king)) return true;
	if (!(positive ? best_strength > 0 : best_strength >= 0) || strength != best_strength) return false;
	if (!best) return true;
	const int32_t u_carried = carried(c, u), best_carried = carried(c, best);
	if (u_carried != best_carried) return u_carried < best_carried;
	const int32_t u_attack = direct<units::attack_strength>(c, u), best_attack = direct<units::attack_strength>(c, best);
	if (u_attack != best_attack) return u_attack < best_attack;
	const int32_t u_bombard = bombard_strength(c, u), best_bombard = bombard_strength(c, best);
	if (u_bombard != best_bombard) return u_bombard < best_bombard;
	return direct<units::max_hit_points>(c, u) < direct<units::max_hit_points>(c, best);
}

} // namespace civ3::fighter

CIV3_ADAPTER(fighter_prefer_defender, civ3::fighter::prefer_defender);
