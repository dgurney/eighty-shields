// Hand-written functions with C++ signatures (docs/ARCHITECTURE.md, "Native
// functions"): `Tile civ3::map::tile(rc::Cpu& c, Map map, int32_t index)`
// instead of a body that reads A(i) and returns eax.
//
// The header that declares one names its guest convention, which its
// callers and its adapter both need:
//
//   namespace civ3::map {
//   Tile tile(rc::Cpu& c, Map map, int32_t index);
//   }
//   CIV3_NATIVE(thiscall, civ3::map::tile);
//
// Its source file defines the adapter that recompiled callers, indirect calls
// and the tester reach as `civ3_<name>`, the name overrides.toml gives it:
//
//   CIV3_ADAPTER(map_tile, civ3::map::tile);
//
// and hand-written callers call it with civ3::direct, which leaves on the
// stack what the original's call leaves there:
//
//   const Tile t = civ3::direct<civ3::map::tile>(c, depth, map, index);
//
// The function runs with c.esp at the original's return address, through its
// adapter and civ3::direct alike, so what it keeps below the stack
// (civ3::leave) is where the original leaves it, and it returns with c.esp
// where it found it.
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

// A native function's convention, which CIV3_NATIVE gives.
template <auto Fn> inline constexpr Convention convention_of = Convention::none;

namespace detail {

template <class T> concept view = requires(const rc::Cpu& c, T v) {
	typename T::Layout;
	T(c, 0u);
	{ v.addr } -> std::convertible_to<uint32_t>;
};

// A parameter type takes one dword: an integer, an enum, bool or a view.
template <class T> concept dword_param = view<T> || std::is_enum_v<T> || (std::is_integral_v<T> && sizeof(T) <= 4);

// A dword of the guest as a parameter: an integer or an enum keeps its low
// bytes, bool is its low byte, as MSVC tests one, and a view is the structure
// at the address.
template <dword_param T> T from_guest(const rc::Cpu& c, uint32_t v) {
	if constexpr (std::is_same_v<T, bool>) return static_cast<uint8_t>(v) != 0;
	else if constexpr (view<T>) return T(c, v);
	else return static_cast<T>(v);
}

// A parameter or a result as the dword the guest holds it in: bool is 0 or 1,
// a view its address.
template <class T> uint32_t to_guest(const T& v) {
	if constexpr (view<T>) return v.addr;
	else return static_cast<uint32_t>(v);
}

template <auto Fn, class F = decltype(Fn)> struct Native;

template <auto Fn, class R, class... P> struct Native<Fn, R (*)(rc::Cpu&, P...)> {
	static_assert(convention_of<Fn> != Convention::none, "declare the function with CIV3_NATIVE");
	static_assert((dword_param<P> && ...), "a parameter is an integer, an enum, bool or a view");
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

	// civ3_<name>: the result in eax, edx:eax or ST(0), and the arguments
	// popped as the original's `ret` pops them. A function without a result
	// leaves eax as it sets it.
	static void adapter(rc::Cpu& c) {
		if constexpr (std::is_void_v<R>) {
			call_from_guest(c, std::index_sequence_for<P...>{});
		} else {
			const R r = call_from_guest(c, std::index_sequence_for<P...>{});
			if constexpr (std::is_same_v<R, double>) {
				// Rounded by the function as the original's arithmetic is.
				rc::fpush(c, r);
			} else if constexpr (std::is_same_v<R, uint64_t> || std::is_same_v<R, int64_t>) {
				c.eax = static_cast<uint32_t>(r);
				c.edx = static_cast<uint32_t>(static_cast<uint64_t>(r) >> 32);
			} else {
				static_assert(view<R> || std::is_enum_v<R> || (std::is_integral_v<R> && sizeof(R) <= 4),
				              "a result is an integer, an enum, bool, a view, a double in ST(0) or 64 bits in "
				              "edx:eax");
				c.eax = to_guest(r);
			}
		}
		c.esp += 4 + pops;
	}

	// civ3::direct: c.esp lowered to the callee's entry, as the original's
	// call from `depth` bytes below it, with the stack arguments and the
	// return address written where that call pushes them.
	static R direct(rc::Cpu& c, uint32_t depth, uint32_t ret, P... args) {
		const uint32_t esp = c.esp;
		const uint32_t guest[] = {to_guest(args)..., 0};
		c.esp -= depth + 4 * stack_args + 4;
		rc::wr32(c.mem, c.esp, ret);
		for (uint32_t i = 0; i < stack_args; ++i) rc::wr32(c.mem, c.esp + 4 + 4 * i, guest[i + (this_in_ecx ? 1 : 0)]);
		if (this_in_ecx) c.ecx = guest[0];
		if constexpr (std::is_void_v<R>) {
			Fn(c, args...);
			c.esp = esp;
		} else {
			const R r = Fn(c, args...);
			c.esp = esp;
			return r;
		}
	}
};

} // namespace detail

// Where the original makes a call: `depth` bytes below c.esp (a readable
// caller's entry esp, as for civ3::call_at), and the return address `ret` it
// pushes, the original's (civ3::entries::<function> plus the offset after
// the call) where a byte that later code reads holds it.
struct At {
	uint32_t depth = 0;
	uint32_t ret = rc::return_to_host;

	At(uint32_t d, uint32_t r = rc::return_to_host) : depth(d), ret(r) {}
};

// Calls the native function Fn from hand-written code as the original's call
// at `at`: its stack arguments and return address are written where that
// call pushes them and `this` is in ecx, as civ3::call_at and
// civ3::method_at leave them, so that what later code reads of them is
// there, and Fn sees c.esp at the return address, as through its adapter.
template <auto Fn, class... Args> decltype(auto) direct(rc::Cpu& c, At at, Args&&... args) {
	return detail::Native<Fn>::direct(c, at.depth, at.ret, std::forward<Args>(args)...);
}

} // namespace civ3

// Declares the convention of the native function `fn` (cdecl, stdcall or
// thiscall), next to its declaration.
#define CIV3_NATIVE(convention, fn) \
	template <> inline constexpr ::civ3::Convention civ3::convention_of<&::fn> = ::civ3::Convention::convention

// Defines `civ3_<name>`, which the recompiler gives recompiled callers and
// the dispatch table for the function overrides.toml names `name`: it takes
// the arguments of the native function `fn` where its convention has them.
#define CIV3_ADAPTER(name, fn)                                     \
	CIV3_ENTRY(name) { ::civ3::detail::Native<&::fn>::adapter(c); } \
	static_assert(true, "so that a semicolon follows")
