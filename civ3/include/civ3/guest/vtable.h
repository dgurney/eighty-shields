// The images' vtables and vbtables in source (#483, decision 3 of #440):
// every vtable and vbtable named in [globals] of civ3/overrides.toml and
// jgl/overrides.toml is defined as a constant table in source (civ3/engine/vtables.cpp
// and jgl/vtables.cpp), naming each slot's hand-written function, pure virtual
// call or dropped target, or each virtual base's byte offset.
//
// While the guest backing exists, virtual dispatch still reads the mapped
// images' tables, and `Civ3Remaster --check-literals` (ctest's source_literals)
// verifies every source table against the images: completeness, slot count,
// each slot's function address or vbtable offset, non-overlap and no missing
// trailing slot. On the native build (#443) Vtable points at these tables and
// CIV3_VIRTUAL dispatches through them without mapping either binary.
#pragma once

#include "civ3/guest/hand_written.h"
#include "rc/log.h"

#include <cstdint>

namespace civ3 {

enum class VtableSlotKind : uint8_t {
	function, // hand-written function named in overrides.toml
	purecall, // _purecall on an abstract base vtable
	dropped,  // dropped/unreachable function from areas.toml or jgl-areas.toml
};

struct VtableSlot {
	VtableSlotKind kind;
	const char* name;    // override name, "_purecall", or dropped library name
	uint32_t guest_addr; // expected image slot value for --check-literals
	rc::HostFn host_fn;  // &civ3_<name> or &jgl_<name> for function; null otherwise
	void (*trap)(const char* table, uint32_t slot, const char* target);
};

namespace detail {

[[noreturn]] inline void vtable_purecall_trap(const char* table, uint32_t slot, const char* target) {
	rc::fatal("pure virtual call: %s slot 0x%x (%s)", table, slot, target);
}

[[noreturn]] inline void vtable_dropped_trap(const char* table, uint32_t slot, const char* target) {
	rc::fatal("dropped virtual slot called: %s slot 0x%x (%s)", table, slot, target);
}

struct VtableRecord {
	const char* module;
	const char* name;
	uint32_t addr;
	const VtableSlot* slots;
	uint32_t count;
	const char* alias_of;
	const VtableRecord* next;
};
inline constinit const VtableRecord* vtables = nullptr;

struct VtableCheck {
	VtableCheck(const char* module, const char* name, uint32_t addr, const VtableSlot* slots, uint32_t count,
	            const char* alias_of)
		: record_{module, name, addr, slots, count, alias_of, vtables} {
		vtables = &record_;
	}
	VtableCheck(const VtableCheck&) = delete;
	VtableCheck& operator=(const VtableCheck&) = delete;

private:
	VtableRecord record_{};
};

struct VbtableRecord {
	const char* module;
	const char* name;
	uint32_t addr;
	const int32_t* offsets;
	uint32_t count;
	const char* alias_of;
	const VbtableRecord* next;
};
inline constinit const VbtableRecord* vbtables = nullptr;

struct VbtableCheck {
	VbtableCheck(const char* module, const char* name, uint32_t addr, const int32_t* offsets, uint32_t count,
	             const char* alias_of)
		: record_{module, name, addr, offsets, count, alias_of, vbtables} {
		vbtables = &record_;
	}
	VbtableCheck(const VbtableCheck&) = delete;
	VbtableCheck& operator=(const VbtableCheck&) = delete;

private:
	VbtableRecord record_{};
};

} // namespace detail

// Calls f(module, name, addr, slots, count, alias_of) for each vtable defined in source.
template <class F> void for_each_vtable(F&& f) {
	for (const detail::VtableRecord* r = detail::vtables; r; r = r->next)
		f(r->module, r->name, r->addr, r->slots, r->count, r->alias_of);
}

// Calls f(module, name, addr, offsets, count, alias_of) for each vbtable defined in source.
template <class F> void for_each_vbtable(F&& f) {
	for (const detail::VbtableRecord* r = detail::vbtables; r; r = r->next)
		f(r->module, r->name, r->addr, r->offsets, r->count, r->alias_of);
}

} // namespace civ3

#define CIV3_VSLOT_IN(prefix, ns, fn) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::function, #fn, ::ns::entries::fn, &CIV3_CAT(prefix, fn), nullptr}

#define CIV3_VPURE_IN(addr) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::purecall, "_purecall", (addr), nullptr, &::civ3::detail::vtable_purecall_trap}

#define CIV3_VDROPPED_IN(addr, group) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::dropped, (group), (addr), nullptr, &::civ3::detail::vtable_dropped_trap}

#define CIV3_VTABLE_DEF_IN(ns, name, ...)                                                                        \
	inline const ::civ3::VtableSlot name[] = {__VA_ARGS__};                                                      \
	static const ::civ3::detail::VtableCheck CIV3_CAT(civ3_vtable_check_, name) {                                \
		#ns, #name, ::ns::globals::name, name, static_cast<uint32_t>(sizeof(name) / sizeof(::civ3::VtableSlot)), \
		nullptr                                                                                                  \
	}

#define CIV3_VTABLE_ALIAS_IN(ns, name, target)                                                                       \
	static const ::civ3::detail::VtableCheck CIV3_CAT(civ3_vtable_check_, name) {                                    \
		#ns, #name, ::ns::globals::name, target, static_cast<uint32_t>(sizeof(target) / sizeof(::civ3::VtableSlot)), \
		#target                                                                                                      \
	}

#define CIV3_VBTABLE_DEF_IN(ns, name, ...)                                                                       \
	inline constexpr int32_t name[] = {__VA_ARGS__};                                                             \
	static const ::civ3::detail::VbtableCheck CIV3_CAT(civ3_vbtable_check_, name) {                              \
		#ns, #name, ::ns::globals::name, name, static_cast<uint32_t>(sizeof(name) / sizeof(int32_t)), nullptr    \
	}

#define CIV3_VBTABLE_ALIAS_IN(ns, name, target)                                                                  \
	static const ::civ3::detail::VbtableCheck CIV3_CAT(civ3_vbtable_check_, name) {                              \
		#ns, #name, ::ns::globals::name, target, static_cast<uint32_t>(sizeof(target) / sizeof(int32_t)),        \
		#target                                                                                                  \
	}
