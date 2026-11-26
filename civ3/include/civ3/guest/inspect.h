// Access to the running game's backing for the value walk, range recorder
// and debug overlay. These observers can run outside a guest call.
#pragma once

#include "civ3/guest/override.h"
#include "rc/log.h"
#include "rc/runtime.h"
#ifdef RC_STACK_AUDIT
#include "rc/audit.h"
#endif

#include <optional>
#include <string_view>

namespace civ3::inspect {

inline GlobalMemory memory() { return GlobalMemory(rc::mem()); }

template<class V> V object(uint32_t a) { return detail::Backing::place<V>(rc::mem(), a); }

// The address that the observers key what they see by (the value walk's
// objects, bases and ranges): where a view, a proxy or Bytes is, or what a
// gaddr, a Code or a Vtable holds. On the native build (#443) it is the host
// pointer's value.
template <class X> uint32_t address(const X& x) { return detail::Backing::addr(x); }
inline const uint8_t* bytes(uint32_t a) { return rc::mem() + a; }

inline bool readable(uint32_t a, uint32_t n) { return rc::vm_is_committed(a, n); }

// A replayed pointer can end at an uncommitted page before its terminator.
inline std::string_view string(uint32_t a) {
	uint32_t n = 0;
	while (readable(a + n, 1) && bytes(a)[n]) ++n;
	return {reinterpret_cast<const char*>(bytes(a)), n};
}

// _getptd (0x0064dc93) installs the original CRT's thread data in TLS.
// Return the field itself so coverage records its address as well as its value.
inline std::optional<Field<uint32_t>> original_holdrand() {
	const rc::GuestThread* t = rc::current_thread();
	if (!t) return {};
	uint8_t* mem = rc::mem();
	const uint32_t tls = t->teb + 0xe10 + 4 * rc::rd32(mem, globals::__tlsindex);
	const uint32_t ptd = rc::rd32(mem, tls);
	if (!ptd) return {};
	return detail::Backing::place<Field<uint32_t>>(mem, ptd + 0x14);
}

inline bool in_exe(uint32_t v) {
	constexpr uint32_t exe = 0x400000;
	static const uint32_t size = rc::rd32(rc::mem(), exe + rc::rd32(rc::mem(), exe + 0x3c) + 0x50);
	return v - exe < size;
}

inline bool is_address(uint32_t v) {
	if (v < 0x10000) return false;
	if (in_exe(v)) return true;
	// Refresh occasionally for modules loaded since the previous sample.
	static std::vector<std::pair<uint32_t, uint32_t>> modules;
	static uint32_t lookups = 0;
	if (lookups++ % 0x100000 == 0) {
		modules.clear();
		for (const rc::LoadedModule* m : rc::loaded_modules()) modules.emplace_back(m->base, m->size);
	}
	for (const auto& [base, size] : modules)
		if (v - base < size) return true;
	return readable(v, 1);
}

struct ModuleOffset {
	std::string_view name;
	uint32_t offset;
};
inline std::optional<ModuleOffset> module_offset(uint32_t a) {
	for (const rc::LoadedModule* m : rc::loaded_modules())
		if (a - m->base < m->size) return ModuleOffset{m->name, a - m->base};
	return {};
}

// The range probes take 1, 2 or 4 bytes. Unmapped probes have no sample.
inline std::optional<uint32_t> probe(uint32_t a, uint32_t size) {
	if (!readable(a, size)) return {};
	return size == 1 ? rc::rd8(rc::mem(), a) : size == 2 ? rc::rd16(rc::mem(), a) : rc::rd32(rc::mem(), a);
}

template<class F> void call_inputs(const rc::Cpu& c, unsigned stack_args, F add) {
	add(0, c.eax);
	add(1, c.ecx);
	add(2, c.edx);
	const bool whole = readable(c.esp + 4, 4 * stack_args);
	for (unsigned k = 0; k < stack_args; ++k) {
		const uint32_t a = c.esp + 4 + 4 * k;
		if (!whole && !readable(a, 4)) break;
		add(3 + k, rc::rd32(c.mem, a));
	}
}

inline const char* heap_mark(uint32_t a, uint32_t n) {
#ifdef RC_STACK_AUDIT
	if (rc::audit::heap_shadow && rc::audit::heap_marked(a, n)) {
		for (uint32_t k = 0; k < n; ++k)
			if (rc::audit::heap_shadow[a + k] & rc::audit::heap_unset) return " (unset)";
		return " (freed)";
	}
#else
	(void)a;
	(void)n;
#endif
	return "";
}

#ifdef RC_STACK_AUDIT
inline bool has_heap_audit() { return rc::audit::heap_shadow != nullptr; }
using rc::audit::write_heap_blocks;
#endif

using rc::at_process_exit;
using rc::process_exit;
using rc::fnv1a64;
using rc::kFnvBasis;

} // namespace civ3::inspect
