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

// The flak list's slots, all 0.
constexpr uint32_t flak_slots = 4;

uint32_t size_of(const IntVector& v) {
	const civ3::gaddr<int32_t> first = v.first().get();
	return first ? static_cast<uint32_t>(static_cast<int32_t>(v.last().get().as<uint8_t>() - first.as<uint8_t>()) >> 2) : 0;
}

void destroy(Cpu& c, const IntVector& v) {
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(v.first().get()));
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
}

} // namespace

namespace civ3::units {

IntVector int_vector_construct(rc::Cpu& c, IntVector v, gaddr<const uint8_t> allocator) {
	(void)allocator;
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().ptr(), 1);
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

// Four slots of 0, by the vector's insert from a 0 of the frame (0x40 below
// the entry esp), then each set through the vector's checked subscript,
// whose failure, of a vector without storage after a failed allocation,
// throws the range error that every vector's check throws
// (vector_out_of_range's, which the original inlines). The allocator, an
// empty class's byte that nothing reads, is 0 (the original copies a byte
// of its frame that nothing writes).
IntVector flak_units_construct(rc::Cpu& c, IntVector v) {
	constexpr uint32_t depth = 0x40;
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().ptr(), 1);
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	civ3::Local<int32_t> zero = civ3::Frame(c).local<int32_t>(depth);
	zero = 0;
	civ3::direct_at<civ3::int_vector::insert>(c, depth, civ3::cast<civ3::biq::IntVector>(c, v.allocator()), nullptr, flak_slots,
		zero.ptr());
	for (uint32_t i = 0; i < flak_slots; ++i) {
		if (size_of(v) <= i) civ3::direct_at<civ3::game::vector_out_of_range>(c, depth, v.allocator().ptr());
		v.first()[i].set(static_cast<int32_t>(0));
	}
	return v;
}

} // namespace civ3::units

CIV3_ADAPTER(int_vector_construct, civ3::units::int_vector_construct);
CIV3_ADAPTER(int_vector_destruct, civ3::units::int_vector_destruct);
CIV3_ADAPTER(flak_units_construct, civ3::units::flak_units_construct);

// The destructors that atexit is given.
uint32_t civ3::game::flak_units_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::units::int_vector_destruct>(c, civ3::flak_candidates(c));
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
