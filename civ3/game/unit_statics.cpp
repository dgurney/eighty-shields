// The units' static objects that the C runtime's initialisers make
// (civ3/include/civ3/game/unit.h): the list of units whose flak an aircraft
// meets, made of four slots, and the destructors that atexit is given for it,
// for the stealth attack's popup and candidates, the telepads' popup and
// the transport's popup; and the int vector's constructor and destructor
// that they and the advisors' rows of units use.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(int_vector_insert);
CIV3_RECOMPILED(vector_out_of_range);
CIV3_HAND_WRITTEN(game_popup_destruct);

namespace {

using civ3::biq::IntVector;
using rc::Cpu;

// The flak list's slots, all 0.
constexpr uint32_t flak_slots = 4;

uint32_t size_of(const IntVector& v) {
	const uint32_t first = v.first().get();
	return first ? static_cast<uint32_t>(static_cast<int32_t>(v.last().get() - first) >> 2) : 0;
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
	v.allocator() = rc::rd8(c.mem, allocator.addr);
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
// empty class, is a byte of the frame that nothing writes: what the stack
// holds there on entry.
IntVector flak_units_construct(rc::Cpu& c, IntVector v) {
	constexpr uint32_t depth = 0x40;
	const uint8_t allocator = rc::rd8(c.mem, c.esp - 0x41);
	v.allocator() = allocator;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	rc::wr32(c.mem, c.esp - depth, 0);
	method_at(c, depth, civ3_int_vector_insert, v.allocator().addr, {0, flak_slots, c.esp - depth});
	for (uint32_t i = 0; i < flak_slots; ++i) {
		if (size_of(v) <= i) method_at(c, depth, civ3_vector_out_of_range, v.allocator().addr);
		rc::wr32(c.mem, v.first().get() + 4 * i, 0);
	}
	return v;
}

} // namespace civ3::units

CIV3_ADAPTER(int_vector_construct, civ3::units::int_vector_construct);
CIV3_ADAPTER(int_vector_destruct, civ3::units::int_vector_destruct);
CIV3_ADAPTER(flak_units_construct, civ3::units::flak_units_construct);

// The destructors that atexit is given.
CIV3_CDECL(flak_units_destroy) {
	return civ3::direct<civ3::units::int_vector_destruct>(c, IntVector(c, civ3::globals::flak_units));
}
CIV3_CDECL(stealth_target_candidates_destroy) {
	destroy(c, IntVector(c, civ3::globals::stealth_target_candidates));
	return 0;
}
CIV3_CDECL(stealth_target_popup_destroy) {
	return civ3::call_method(c, civ3_game_popup_destruct, civ3::globals::stealth_target_popup);
}
CIV3_CDECL(telepad_popup_destroy) { return civ3::call_method(c, civ3_game_popup_destruct, civ3::globals::telepad_popup); }
CIV3_CDECL(popup_destroy) { return civ3::call_method(c, civ3_game_popup_destruct, civ3::globals::popup); }
