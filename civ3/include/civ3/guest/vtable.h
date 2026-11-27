// Constant vtable and vbtable definitions in source.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "platform/log.h"

#include <cstdint>

namespace civ3 {

enum class VtableSlotKind : uint8_t {
	function,
	purecall,
	dropped,
};

struct VtableSlot {
	VtableSlotKind kind;
	const char* name;
	NativeSlot* invoke;
	void (*trap)(const char* table, uint32_t slot, const char* target);
};

namespace detail {

[[noreturn]] inline void vtable_purecall_trap(const char* table, uint32_t slot, const char* target) {
	platform::fatal("pure virtual call: %s slot 0x%x (%s)", table, slot, target);
}

[[noreturn]] inline void vtable_dropped_trap(const char* table, uint32_t slot, const char* target) {
	platform::fatal("dropped virtual slot called: %s slot 0x%x (%s)", table, slot, target);
}

} // namespace detail

inline NativeSlot* virtual_method(Vtable selected, uint32_t slot) {
	const NativeTable* table = selected.table();
	if (!table || !table->methods || slot % 4 || slot / 4 >= table->count)
		platform::fatal("invalid virtual slot %#x (%s)", slot, table ? table->label : "null");
	const auto& method = table->methods[slot / 4];
	if (method.trap) method.trap(table->label, slot, method.name);
	return method.invoke;
}

} // namespace civ3

#define CIV3_VSLOT_IN(fn) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::function, #fn, &::civ3::detail::Native<&::fn>::invoke, nullptr}

#define CIV3_VSLOT_NO_THIS_IN(fn) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::function, #fn, &::civ3::detail::Native<&::fn>::invoke_no_this, nullptr}

#define CIV3_VPURE_IN(addr) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::purecall, "_purecall", nullptr, &::civ3::detail::vtable_purecall_trap}

#define CIV3_VDROPPED_IN(addr, group) \
	::civ3::VtableSlot{::civ3::VtableSlotKind::dropped, (group), nullptr, &::civ3::detail::vtable_dropped_trap}

#define CIV3_BIND_METHODS(ns, name, slots) \
	static const bool CIV3_CAT(bind_, name) = [] { \
		auto& table = ::civ3::native_table<::ns::globals::name>; \
		table.label = #name; \
		table.methods = slots; \
		table.count = sizeof(slots) / sizeof(*slots); \
		return true; \
	}()
#define CIV3_VTABLE_DEF_IN(ns, name, ...) \
	inline constexpr ::civ3::VtableSlot name[] = {__VA_ARGS__}; \
	CIV3_BIND_METHODS(ns, name, name)
#define CIV3_VTABLE_ALIAS_IN(ns, name, target) CIV3_BIND_METHODS(ns, name, target)
#define CIV3_BIND_BASES(ns, name, offsets) \
	static const bool CIV3_CAT(bind_, name) = [] { \
		auto& table = ::civ3::native_table<::ns::globals::name>; \
		table.label = #name; \
		table.bases = offsets; \
		table.count = sizeof(offsets) / sizeof(*offsets); \
		return true; \
	}()
#define CIV3_VBTABLE_DEF_IN(ns, name, ...) \
	inline constexpr int32_t name[] = {__VA_ARGS__}; \
	CIV3_BIND_BASES(ns, name, name)
#define CIV3_VBTABLE_ALIAS_IN(ns, name, target) CIV3_BIND_BASES(ns, name, target)
