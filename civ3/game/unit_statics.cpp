// The units' static objects that the C runtime's initialisers make
// (civ3/include/civ3/game/unit.h): the list of units whose flak an aircraft
// meets, made of four slots, and the destructors that atexit is given for it,
// for the stealth attack's popup and candidates, the telepads' popup and
// the transport's popup; and the int vector's constructor and destructor
// that they and the advisors' rows of units use.

#include "civ3/game/unit_state.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/int_vector.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/unit_statics.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"


namespace {

using civ3::biq::IntVector;
using rc::Cpu;

void destroy(Cpu& c, const IntVector& v) {
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(v.first().get()));
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
}

} // namespace

namespace civ3::units {

IntVector int_vector_construct(rc::Cpu& , IntVector v, gaddr<const uint8_t> allocator) {
	(void)allocator;
	v.allocator() = 0;

	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return v;
}

// Its callers read the 0 the original leaves in eax.
uint32_t int_vector_destruct(rc::Cpu& c, IntVector v) {
	destroy(c, v);
	return 0;
}

// try_flying_over_tile clears and uses exactly four candidates at 0x005c68a0.
void flak_units_construct(rc::Cpu& c) {
	for (uint32_t i = 0; i < flak_slots; ++i) flak_candidates(c)[i] = nullptr;
}

} // namespace civ3::units

CIV3_ADAPTER(int_vector_construct, civ3::units::int_vector_construct);
CIV3_ADAPTER(int_vector_destruct, civ3::units::int_vector_destruct);
CIV3_ADAPTER(flak_units_construct, civ3::units::flak_units_construct);

// The destructors that atexit is given.
uint32_t civ3::game::flak_units_destroy(rc::Cpu& c) {
	units::flak_units_construct(c);
	return 0;
}
CIV3_ADAPTER(flak_units_destroy, civ3::game::flak_units_destroy);
uint32_t civ3::game::stealth_target_candidates_destroy(rc::Cpu& c) {
	destroy(c, civ3::stealth_target_candidates(c));
	return 0;
}
CIV3_ADAPTER(stealth_target_candidates_destroy, civ3::game::stealth_target_candidates_destroy);
void civ3::game::stealth_target_popup_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::game_popup_destruct>(c, civ3::stealth_target_popup(c));
}
CIV3_ADAPTER(stealth_target_popup_destroy, civ3::game::stealth_target_popup_destroy);
void civ3::game::telepad_popup_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::game_popup_destruct>(c, civ3::telepad_popup(c));
}
CIV3_ADAPTER(telepad_popup_destroy, civ3::game::telepad_popup_destroy);
void civ3::game::popup_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::game_popup_destruct>(c, civ3::unit_selection_popup(c));
}
CIV3_ADAPTER(popup_destroy, civ3::game::popup_destroy);
