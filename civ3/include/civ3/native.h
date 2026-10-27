// Hand-written functions with C++ signatures (docs/ARCHITECTURE.md, "Native
// functions"): `Tile civ3::map::tile(rc::Cpu& c, Map map, int32_t index)`
// instead of a body that reads A(i) and returns eax.
//
// The header that declares one names its guest convention, which its
// callers and its adapter both need, and the name overrides.toml gives it:
//
//   namespace civ3::map {
//   Tile tile(rc::Cpu& c, Map map, int32_t index);
//   }
//   CIV3_NATIVE(thiscall, civ3::map::tile, map_tile);
//
// Its source file defines the adapter that recompiled callers, indirect calls
// and the tester reach as `civ3_<name>`:
//
//   CIV3_ADAPTER(map_tile, civ3::map::tile);
//
// and hand-written callers call it with civ3::direct, which pushes its stack
// arguments and a return address as a call through the adapter does:
//
//   const Tile t = civ3::direct<civ3::map::tile>(c, map, index);
//
// The function runs with c.esp at that return address, through its adapter
// and civ3::direct alike, and returns with c.esp where it found it. A direct
// call leaves the result in eax (or edx:eax) as the adapter does, so that it
// changes no register a call through the adapter would leave otherwise; in
// the tester it goes through the adapter, for which a stub or a planted bug
// can take the place.
#pragma once

#include "civ3/override.h"
#include "civ3/view.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

// Where a native function takes its arguments, and who pops them: thiscall's
// first parameter is `this`, in ecx, and the rest are on the stack.
enum class Convention { none, cdecl, stdcall, thiscall };

// A native function's convention and its adapter, `civ3_<name>`, which
// CIV3_NATIVE gives.
template <auto Fn> inline constexpr Convention convention_of = Convention::none;
template <auto Fn> inline constexpr rc::HostFn adapter_of = nullptr;

namespace detail {

template <class T> concept view = requires(const rc::Cpu& c, T v) {
	typename T::Layout;
	T(c, 0u);
	{ v.addr } -> std::convertible_to<uint32_t>;
};

template <class T> struct is_gaddr : std::false_type {};
template <class V> struct is_gaddr<gaddr<V>> : std::true_type {};

// A parameter type takes one dword: an integer, an enum, bool, a view or a
// guest pointer (gaddr).
template <class T> concept dword_param =
	view<T> || is_gaddr<T>::value || std::is_enum_v<T> || (std::is_integral_v<T> && sizeof(T) <= 4);

// A dword of the guest as a parameter: an integer or an enum keeps its low
// bytes, bool is its low byte, as MSVC tests one, a view is the structure at
// the address and a gaddr the address.
template <dword_param T> T from_guest(const rc::Cpu& c, uint32_t v) {
	if constexpr (std::is_same_v<T, bool>) return static_cast<uint8_t>(v) != 0;
	else if constexpr (view<T>) return T(c, v);
	else if constexpr (is_gaddr<T>::value) return T(v);
	else return static_cast<T>(v);
}

// A parameter or a result as the dword the guest holds it in: bool is 0 or 1,
// a view or a gaddr its address.
template <class T> uint32_t to_guest(const T& v) {
	if constexpr (view<T> || is_gaddr<T>::value) return v.addr;
	else return static_cast<uint32_t>(v);
}

template <auto Fn, class F = decltype(Fn)> struct Native;

template <auto Fn, class R, class... P> struct Native<Fn, R (*)(rc::Cpu&, P...)> {
	static_assert(convention_of<Fn> != Convention::none, "declare the function with CIV3_NATIVE");
	static_assert((dword_param<P> && ...), "a parameter is an integer, an enum, bool, a view or a gaddr");
	static_assert(convention_of<Fn> != Convention::thiscall || sizeof...(P) > 0, "a thiscall function takes this");

	static constexpr bool this_in_ecx = convention_of<Fn> == Convention::thiscall;
	static constexpr uint32_t stack_args = sizeof...(P) - (this_in_ecx ? 1 : 0);
	// What the original's `ret` pops after the return address.
	static constexpr uint32_t pops = convention_of<Fn> == Convention::cdecl ? 0 : 4 * stack_args;

	// The guest dword that holds parameter i, at the call.
	static uint32_t guest_param(const rc::Cpu& c, size_t i) {
		if (!this_in_ecx) return arg(c, static_cast<int>(i));
		return i == 0 ? c.ecx : arg(c, static_cast<int>(i - 1));
	}

	template <size_t... I> static R call_from_guest(rc::Cpu& c, std::index_sequence<I...>) {
		return Fn(c, from_guest<P>(c, guest_param(c, I))...);
	}

	static constexpr bool in_st0 = std::is_same_v<R, double>;
	static constexpr bool in_edx_eax = std::is_same_v<R, uint64_t> || std::is_same_v<R, int64_t>;
	static_assert(std::is_void_v<R> || in_st0 || in_edx_eax || dword_param<R>,
	              "a result is an integer, an enum, bool, a view, a gaddr, a double in ST(0) or 64 bits in edx:eax");

	// The result in eax or edx:eax; a double the adapter pushes onto the x87
	// stack, as it is rounded by the function as the original's arithmetic
	// is. A function without a result leaves eax as it sets it.
	template <class T> static void set_result(rc::Cpu& c, const T& r) {
		if constexpr (in_edx_eax) {
			c.eax = static_cast<uint32_t>(r);
			c.edx = static_cast<uint32_t>(static_cast<uint64_t>(r) >> 32);
		} else if constexpr (!in_st0) {
			c.eax = to_guest(r);
		}
	}

	// civ3_<name>: the result where the convention puts it, and the
	// arguments popped as the original's `ret` pops them.
	static void adapter(rc::Cpu& c) {
		if constexpr (std::is_void_v<R>) {
			call_from_guest(c, std::index_sequence_for<P...>{});
		} else {
			const R r = call_from_guest(c, std::index_sequence_for<P...>{});
			if constexpr (in_st0) rc::fpush(c, r);
			else set_result(c, r);
		}
		c.esp += 4 + pops;
	}

	// civ3::direct: c.esp lowered to the callee's entry, as a call from
	// `depth` bytes below it, with the stack arguments and a return address
	// written where that call pushes them.
	static R direct(rc::Cpu& c, uint32_t depth, P... args) {
		const uint32_t esp = c.esp;
		const uint32_t guest[] = {to_guest(args)..., 0};
		c.esp -= depth + 4 * stack_args + 4;
		rc::wr32(c.mem, c.esp, rc::return_to_host);
		for (uint32_t i = 0; i < stack_args; ++i) rc::wr32(c.mem, c.esp + 4 + 4 * i, guest[i + (this_in_ecx ? 1 : 0)]);
		if (this_in_ecx) c.ecx = guest[0];
#if defined(CIV3_TESTER) || defined(CIV3_SHADOW)
		// Through the adapter, or what takes its place: the stub of a
		// function that needs the rest of the process (the allocator), or a
		// planted bug (tools/recomp/tests/gen_overrides.py), or in the
		// shadow build the shadow check (civ3/state/shadow.cpp). Its result
		// is where the adapter leaves it, as a direct call leaves it.
		adapter_of<Fn>(c);
		c.esp = esp;
		if constexpr (in_st0) {
			const double r = FST(0);
			rc::fpop(c);
			return r;
		} else if constexpr (in_edx_eax) {
			return static_cast<R>(c.eax | uint64_t{c.edx} << 32);
		} else if constexpr (!std::is_void_v<R>) {
			return from_guest<R>(c, c.eax);
		}
#else
#ifdef CIV3_COVERAGE
		static uint64_t& coverage = rc::coverage::counter(adapter_of<Fn>);
		rc::coverage::hit(coverage);
#endif
		if constexpr (std::is_void_v<R>) {
			Fn(c, args...);
			c.esp = esp;
		} else {
			const R r = Fn(c, args...);
			set_result(c, r);
			c.esp = esp;
			return r;
		}
#endif
	}
};

} // namespace detail

// Calls the native function Fn from hand-written code: its stack arguments
// and a return address are written where a call pushes them and `this` is in
// ecx, as civ3::call and civ3::call_method leave them, and Fn sees c.esp at
// the return address, as through its adapter. The result is in eax
// (edx:eax) too, as the adapter leaves it.
template <auto Fn, class... Args> decltype(auto) direct(rc::Cpu& c, Args&&... args) {
	return detail::Native<Fn>::direct(c, 0, std::forward<Args>(args)...);
}
// The same from `depth` bytes below c.esp, as civ3::call_at.
template <auto Fn, class... Args> decltype(auto) direct_at(rc::Cpu& c, uint32_t depth, Args&&... args) {
	return detail::Native<Fn>::direct(c, depth, std::forward<Args>(args)...);
}

} // namespace civ3

// Declares the convention of the native function `fn` (cdecl, stdcall or
// thiscall) and its adapter, `civ3_<name>` for the function overrides.toml
// names `name`, next to its declaration.
#define CIV3_NATIVE(convention, fn, name)                                                                         \
	CIV3_HAND_WRITTEN(name);                                                                                       \
	template <> inline constexpr ::civ3::Convention civ3::convention_of<&::fn> = ::civ3::Convention::convention; \
	template <> inline constexpr ::rc::HostFn civ3::adapter_of<&::fn> = &CIV3_CAT(civ3_, name)

// Defines `civ3_<name>`, which the recompiler gives recompiled callers and
// the dispatch table for the function overrides.toml names `name`: it takes
// the arguments of the native function `fn` where its convention has them.
#define CIV3_ADAPTER(name, fn)                                     \
	CIV3_ENTRY(name) { ::civ3::detail::Native<&::fn>::adapter(c); } \
	static_assert(true, "so that a semicolon follows")
