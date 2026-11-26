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
// Its source file defines the adapter that indirect calls, the tester and the
// shadow check's originals reach as `civ3_<name>`:
//
//   CIV3_ADAPTER(map_tile, civ3::map::tile);
//
// and hand-written callers call it with civ3::direct, which pushes its stack
// arguments and a return address as a call through the adapter does:
//
//   const Tile t = civ3::direct<civ3::map::tile>(c, map, index);
//
// A structure that the original passes by value is a by_value<V> parameter.
// The function runs with c.esp at that return address, through its adapter
// and civ3::direct alike, and returns with c.esp where it found it. A direct
// call leaves the result in eax (or edx:eax) as the adapter does, so that it
// changes no register a call through the adapter would leave otherwise; in
// the tester it goes through the adapter, for which a stub or a planted bug
// can take the place.
#pragma once

#include "civ3/guest/hand_written.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"
#ifdef CIV3_RULE_TEST_REFERENCE
#include "civ3_names.h"
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>

namespace civ3 {

// Where a native function takes its arguments, and who pops them: thiscall's
// first parameter is `this`, in ecx, and the rest are on the stack.
enum class Convention { none, cdecl, stdcall, thiscall };

// A native result whose original also leaves a pointer in ECX. The native
// callers use the value. A null pointer leaves ECX as the callee left it.
template <class T> struct ResultWithPointer {
	T value;
	gaddr<const void> pointer;
};

// A byte result written to AL, preserving the upper bytes of EAX.
struct ResultInAl {
	uint8_t value;
};

// A structure passed by value, as MSVC pushes one: its bytes take the
// argument slots, a dword each, and the function sees it in them, as the
// view `in` at their place. A hand-written caller passes the structure to
// copy (civ3::direct copies its bytes into the slots), so that what the
// function writes to its copy stays in the argument area, as the original's.
template <class V> struct by_value {
	static_assert(sizeof(typename V::Layout) % 4 == 0, "a structure passed by value takes whole dwords");
	static constexpr uint32_t dwords = sizeof(typename V::Layout) / 4;
	V in;
};

// A native function's convention and its adapter, `civ3_<name>`, which
// CIV3_NATIVE gives.
template <auto Fn> inline constexpr Convention convention_of = Convention::none;
template <auto Fn> inline constexpr rc::HostFn adapter_of = nullptr;

namespace detail {
// The guest address of a native function's entry, the one its module's
// overrides.toml names (civ3::code_of, civ3/guest/code.h): a function, which
// CIV3_ADAPTER defines where the module's names are, as they are not in
// every header's reach (the views' unit test has none, and in the tester
// some are not constants).
template <auto Fn> inline constexpr uint32_t (*entry_of)() = nullptr;
#ifdef CIV3_RULE_TEST_REFERENCE
// Original guest entry address for the reference recording build
// (rule_tests_reference, deleted in step 5), which links generated_originals
// with no hand-written game code.
template <auto Fn> inline constexpr uint32_t ref_entry_of = 0;
#endif
} // namespace detail

namespace detail {

template <class T> concept view = requires(const rc::Cpu& c, T v) {
	typename T::Layout;
	{ Backing::addr(v) } -> std::convertible_to<uint32_t>;
};

template <class T> struct is_gaddr : std::false_type {};
template <class V> struct is_gaddr<gaddr<V>> : std::true_type {};
template <class T> struct is_by_value : std::false_type {};
template <class V> struct is_by_value<by_value<V>> : std::true_type {};
template <class T> struct native_result { using type = T; };
template <class T> struct native_result<ResultWithPointer<T>> { using type = T; };
template <> struct native_result<ResultInAl> { using type = uint8_t; };

// Another guest address that a parameter can be, kept as its `addr`: a
// guest function pointer (civ3::Code, civ3/guest/code.h) says so.
template <class T> concept guest_word = requires(T v) {
	requires T::guest_word;
	{ Backing::addr(v) } -> std::convertible_to<uint32_t>;
};

// A parameter type takes one dword: an integer, an enum, bool, a view, a
// guest pointer (gaddr) or another guest word.
template <class T> concept dword_param = view<T> || is_gaddr<T>::value || guest_word<T> || std::is_enum_v<T> ||
                                         (std::is_integral_v<T> && sizeof(T) <= 4);

// A dword of the guest as a parameter: an integer or an enum keeps its low
// bytes, bool is its low byte, as MSVC tests one, a view is the structure at
// the address and a gaddr or another guest word the address.
template <dword_param T> T from_guest(const rc::Cpu& c, uint32_t v) {
	if constexpr (std::is_same_v<T, bool>) return static_cast<uint8_t>(v) != 0;
	else if constexpr (view<T>) return Backing::place<T>(c, v);
	else if constexpr (is_gaddr<T>::value || guest_word<T>) return Backing::word<T>(v);
	else return static_cast<T>(v);
}

// A parameter or a result as the dword the guest holds it in: bool is 0 or 1,
// a view, a gaddr or another guest word its address.
template <class T> uint32_t to_guest(const T& v) {
	if constexpr (view<T> || is_gaddr<T>::value || guest_word<T>) return Backing::addr(v);
	else return static_cast<uint32_t>(v);
}

// The argument slots a parameter takes.
template <class T> constexpr uint32_t slots_of() {
	if constexpr (is_by_value<T>::value) return T::dwords;
	else return 1;
}

template <auto Fn, class F = decltype(Fn)> struct Native;

template <auto Fn, class R, class... P> struct Native<Fn, R (*)(rc::Cpu&, P...)> {
	using Value = typename native_result<R>::type;
	static_assert(convention_of<Fn> != Convention::none, "declare the function with CIV3_NATIVE");
	static_assert(((dword_param<P> || is_by_value<P>::value) && ...),
	              "a parameter is an integer, an enum, bool, a view, a gaddr or a structure by value");
	static_assert(convention_of<Fn> != Convention::thiscall || sizeof...(P) > 0, "a thiscall function takes this");

	static constexpr bool this_in_ecx = convention_of<Fn> == Convention::thiscall;
	static_assert(!this_in_ecx || dword_param<std::tuple_element_t<0, std::tuple<P..., int>>>, "this is a dword");
	// The first argument slot of each parameter (the stack's, after `this`),
	// and how many the stack arguments take.
	static constexpr std::array<uint32_t, sizeof...(P) + 1> slot = [] {
		std::array<uint32_t, sizeof...(P) + 1> at{};
		const uint32_t n[] = {slots_of<P>()..., 0};
		uint32_t next = 0;
		for (size_t i = 0; i < sizeof...(P); ++i) {
			at[i] = next;
			if (!(this_in_ecx && i == 0)) next += n[i];
		}
		at[sizeof...(P)] = next;
		return at;
	}();
	static constexpr uint32_t stack_args = slot[sizeof...(P)];
	// What the original's `ret` pops after the return address.
	static constexpr uint32_t pops = convention_of<Fn> == Convention::cdecl ? 0 : 4 * stack_args;

	// Parameter i at the call: the guest dword that holds it, or a structure
	// by value where its slots are.
	template <class T> static T guest_param(const rc::Cpu& c, size_t i) {
		if constexpr (is_by_value<T>::value) {
			return T{Backing::place<decltype(T::in)>(c, c.esp + 4 + 4 * slot[i])};
		} else {
			if (this_in_ecx && i == 0) return from_guest<T>(c, c.ecx);
			return from_guest<T>(c, arg(c, static_cast<int>(slot[i])));
		}
	}

	template <size_t... I> static R call_from_guest(rc::Cpu& c, std::index_sequence<I...>) {
		return Fn(c, guest_param<P>(c, I)...);
	}

	// Parameter i written where the call puts it: in ecx, its argument
	// slots at `at`, or for a structure by value its bytes copied there.
	template <class T> static void put(rc::Cpu& c, uint32_t at, size_t i, const T& v) {
		if constexpr (is_by_value<T>::value) {
			for (uint32_t k = 0; k < 4 * T::dwords; k += 4)
				rc::wr32(c.mem, at + 4 * slot[i] + k, rc::rd32(c.mem, Backing::addr(v.in) + k));
		} else if (this_in_ecx && i == 0) {
			c.ecx = to_guest(v);
		} else {
			rc::wr32(c.mem, at + 4 * slot[i], to_guest(v));
		}
	}
	template <uint32_t Omitted = 0, size_t... I>
	static void put_all([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t at, std::index_sequence<I...>, const P&... args) {
		([&] {
			if constexpr (I < sizeof...(P) - Omitted) put(c, at, I, args);
		}(), ...);
	}

	static constexpr bool in_st0 = std::is_same_v<R, double>;
	static constexpr bool in_edx_eax = std::is_same_v<R, uint64_t> || std::is_same_v<R, int64_t>;
	static_assert(std::is_void_v<R> || in_st0 || in_edx_eax || dword_param<Value>,
	              "a result is an integer, an enum, bool, a view, a gaddr, a double in ST(0) or 64 bits in edx:eax");

	// The result in eax or edx:eax; a double the adapter pushes onto the x87
	// stack, as it is rounded by the function as the original's arithmetic
	// is. A function without a result leaves eax as it sets it.
	template <class T> static void set_result(rc::Cpu& c, const T& r) {
		if constexpr (in_edx_eax) {
			c.eax = static_cast<uint32_t>(r);
			c.edx = static_cast<uint32_t>(static_cast<uint64_t>(r) >> 32);
		} else if constexpr (!in_st0) {
			if constexpr (std::is_same_v<R, ResultInAl>) {
				c.eax = (c.eax & 0xffffff00u) | r.value;
			} else if constexpr (std::is_same_v<R, Value>) {
				c.eax = to_guest(r);
			} else {
				c.eax = to_guest(r.value);
				if (r.pointer) c.ecx = Backing::addr(r.pointer);
			}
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

	// A cdecl tail jump reuses the return address and argument slots.
	static R tail(rc::Cpu& c, P... args) {
		static_assert(convention_of<Fn> == Convention::cdecl);
		static_assert(!(is_by_value<P>::value || ...) && !in_st0 && !in_edx_eax);
		put_all(c, c.esp + 4, std::index_sequence_for<P...>{}, args...);
#ifdef CIV3_RULE_TEST_REFERENCE
		static_assert(ref_entry_of<Fn> != 0, "CIV3_NATIVE must be visible in reference mode");
		const uint32_t esp = c.esp;
		rc::call_indirect(c, ref_entry_of<Fn>);
		c.esp = esp;
		if constexpr (std::is_same_v<R, ResultInAl>) return {from_guest<Value>(c, c.eax)};
		else if constexpr (!std::is_void_v<R>) return from_guest<R>(c, c.eax);
#elif defined(CIV3_TESTER) || defined(CIV3_SHADOW) || defined(CIV3_COVERAGE)
		const uint32_t esp = c.esp;
		adapter_of<Fn>(c);
		c.esp = esp;
		if constexpr (std::is_same_v<R, ResultInAl>) return {from_guest<Value>(c, c.eax)};
		else if constexpr (!std::is_void_v<R>) return from_guest<R>(c, c.eax);
#else
		if constexpr (std::is_void_v<R>) {
			Fn(c, args...);
		} else {
			const R r = Fn(c, args...);
			set_result(c, r);
			return r;
		}
#endif
	}

	// civ3::direct: c.esp lowered to the callee's entry, as a call from
	// `depth` bytes below it, with the stack arguments and a return address
	// written where that call pushes them, and the call guard's fills below
	// that call's esp (detail::scribble), as civ3::call has them.
	template <uint32_t Omitted = 0, size_t Extra = 0>
	static Value direct(rc::Cpu& c, uint32_t depth, const std::array<uint32_t, Extra>& extra, P... args) {
		static_assert(!Extra || (Omitted == 0 && convention_of<Fn> == Convention::cdecl));
		static_assert(Omitted == 0 || (convention_of<Fn> == Convention::cdecl && Omitted <= stack_args &&
		                               !(is_by_value<P>::value || ...)));
		const uint32_t esp = c.esp;
		scribble(c, esp - depth);
		c.esp -= depth + 4 * (stack_args - Omitted + Extra) + 4;
		rc::wr32(c.mem, c.esp, rc::return_to_host);
		put_all<Omitted>(c, c.esp + 4, std::index_sequence_for<P...>{}, args...);
		for (size_t i = 0; i < Extra; ++i) rc::wr32(c.mem, c.esp + 4 * (stack_args + 1 + i), extra[i]);
#ifdef CIV3_RULE_TEST_REFERENCE
		static_assert(ref_entry_of<Fn> != 0, "CIV3_NATIVE must be visible in reference mode");
		rc::call_indirect(c, ref_entry_of<Fn>);
		c.esp = esp;
		scribble(c, esp - depth);
		if constexpr (in_st0) {
			const double r = FST(0);
			rc::fpop(c);
			return r;
		} else if constexpr (in_edx_eax) {
			return static_cast<R>(c.eax | uint64_t{c.edx} << 32);
		} else if constexpr (!std::is_void_v<R>) {
			return from_guest<Value>(c, c.eax);
		}
#elif defined(CIV3_TESTER) || defined(CIV3_SHADOW)
		// Through the adapter, or what takes its place: the stub of a
		// function that needs the rest of the process (the allocator), or a
		// planted bug (tools/tester/crates/tester/src/selfcheck), or in the
		// shadow build the shadow check (civ3/state/shadow.cpp). Its result
		// is where the adapter leaves it, as a direct call leaves it.
		adapter_of<Fn>(c);
		c.esp = esp;
		scribble(c, esp - depth);
		if constexpr (in_st0) {
			const double r = FST(0);
			rc::fpop(c);
			return r;
		} else if constexpr (in_edx_eax) {
			return static_cast<R>(c.eax | uint64_t{c.edx} << 32);
		} else if constexpr (!std::is_void_v<R>) {
			return from_guest<Value>(c, c.eax);
		}
#else
#ifdef CIV3_COVERAGE
		static uint64_t& coverage = rc::coverage::counter(adapter_of<Fn>);
		rc::coverage::hit(coverage);
#endif
		// A structure by value is the function's copy in the argument slots.
		constexpr bool copies = (is_by_value<P>::value || ...);
		if constexpr (std::is_void_v<R>) {
			if constexpr (copies) call_from_guest(c, std::index_sequence_for<P...>{});
			else Fn(c, args...);
			c.esp = esp;
			scribble(c, esp - depth);
		} else {
			const R r = [&] {
				if constexpr (copies) return call_from_guest(c, std::index_sequence_for<P...>{});
				else return Fn(c, args...);
			}();
			set_result(c, r);
			c.esp = esp;
			scribble(c, esp - depth);
			if constexpr (std::is_same_v<R, Value>) return r;
			else return r.value;
		}
#endif
	}
};

} // namespace detail

// A cdecl call that leaves off its last Omitted arguments on a path where
// the callee does not read them. Arguments for those slots are supplied to
// the native body but no guest stack slots are pushed for them.
template <auto Fn, uint32_t Omitted, class... Args> decltype(auto) direct_prefix_at(rc::Cpu& c, uint32_t depth, Args&&... args) {
	return detail::Native<Fn>::template direct<Omitted>(c, depth, {}, std::forward<Args>(args)...);
}

// Calls the native function Fn from hand-written code: its stack arguments
// and a return address are written where a call pushes them and `this` is in
// ecx, as civ3::call and civ3::call_method leave them, and Fn sees c.esp at
// the return address, as through its adapter. The result is in eax
// (edx:eax) too, as the adapter leaves it.
template <auto Fn, class... Args> decltype(auto) direct(rc::Cpu& c, Args&&... args) {
	return detail::Native<Fn>::direct(c, 0, {}, std::forward<Args>(args)...);
}
// The same from `depth` bytes below c.esp, as civ3::call_at.
template <auto Fn, class... Args> decltype(auto) direct_at(rc::Cpu& c, uint32_t depth, Args&&... args) {
	return detail::Native<Fn>::direct(c, depth, {}, std::forward<Args>(args)...);
}

// A cdecl caller that pushed one more word than the callee reads. The word
// is last on the stack, after its fixed arguments; the adapter still
// receives only the fixed arguments.
template <auto Fn, class... Args>
decltype(auto) direct_at_with_unused_arg(rc::Cpu& c, uint32_t depth, Word extra, Args&&... args) {
	return detail::Native<Fn>::template direct<0, 1>(c, depth, {detail::Backing::addr(extra)}, std::forward<Args>(args)...);
}

// The additional words in callee stack order, after the fixed arguments.
template <auto Fn, size_t N, class... Args>
decltype(auto) direct_at_with_unused_args(rc::Cpu& c, uint32_t depth, const std::array<Word, N>& extra, Args&&... args) {
	std::array<uint32_t, N> words{};
	for (size_t i = 0; i < N; ++i) words[i] = detail::Backing::addr(extra[i]);
	return detail::Native<Fn>::template direct<0, N>(c, depth, words, std::forward<Args>(args)...);
}

template <auto Fn, class... Args> decltype(auto) direct_tail(rc::Cpu& c, Args&&... args) {
	return detail::Native<Fn>::tail(c, std::forward<Args>(args)...);
}

// A named cdecl entry that reads its variadic words in the original frame.
template <auto Fn, class... Args>
uint32_t direct_variadic_at(rc::Cpu& c, uint32_t depth, Args... args) {
	static_assert(convention_of<Fn> == Convention::cdecl);
	static_assert((detail::dword_param<Args> && ...));
	return call_at(c, depth, adapter_of<Fn>, {detail::to_guest(args)...});
}

// Forward a variadic frame with one extra leading argument in place of
// the caller's return address, as the MAIN remark entry does. Its saved
// return word is shared with the game's own remark dispatcher.
template <auto Fn, class Prefix, class ReturnSlot>
uint32_t call_with_prefixed_argument(rc::Cpu& c, Prefix prefix, const ReturnSlot& saved_return) {
	const uint32_t entry = c.esp;
	saved_return.set(rc::rd32(c.mem, entry));
	rc::wr32(c.mem, entry, detail::to_guest(prefix));
	push(c, rc::return_to_host);
	adapter_of<Fn>(c);
	rc::wr32(c.mem, entry, saved_return.get());
	return c.eax;
}

} // namespace civ3

// Declares the convention of the native function `fn` (cdecl, stdcall or
// thiscall) and its adapter, `<prefix><name>` for the function its module's
// overrides.toml names `name`, next to its declaration, and that its entry
// is `name`'s (detail::entry_of).
#ifdef CIV3_RULE_TEST_REFERENCE
#define CIV3_NATIVE_IN(prefix, names, convention, fn, name)                                                       \
	template <> inline constexpr ::civ3::Convention civ3::convention_of<&::fn> = ::civ3::Convention::convention; \
	template <> inline constexpr uint32_t civ3::detail::ref_entry_of<&::fn> = ::names::entries::name
#else
#define CIV3_NATIVE_IN(prefix, names, convention, fn, name)                                                       \
	CIV3_DECLARE_IN(prefix, name);                                                                                \
	namespace civ3::detail::entry_fns {                                                                           \
	uint32_t CIV3_CAT(prefix, name)();                                                                            \
	}                                                                                                             \
	template <> inline constexpr ::civ3::Convention civ3::convention_of<&::fn> = ::civ3::Convention::convention; \
	template <> inline constexpr ::rc::HostFn civ3::adapter_of<&::fn> = &CIV3_CAT(prefix, name);                 \
	template <> inline constexpr uint32_t (*civ3::detail::entry_of<&::fn>)() = &::civ3::detail::entry_fns::CIV3_CAT(prefix, name)
#endif

// Defines `<prefix><name>`, which the recompiler gives the thunk at the
// address and the dispatch table for the function its module's
// overrides.toml names `name`: it takes the arguments of the native function
// `fn` where its convention has them. `names` is the namespace of the
// module's names (civ3 or jgl), whose entries give `name`'s entry.
#define CIV3_ADAPTER_IN(prefix, names, name, fn)                                       \
	CIV3_ENTRY_IN(prefix, name) { ::civ3::detail::Native<&::fn>::adapter(c); }          \
	namespace civ3::detail::entry_fns {                                                 \
	uint32_t CIV3_CAT(prefix, name)() { return ::names::entries::name; }                \
	}                                                                                   \
	static_assert(true, "so that a semicolon follows")

// The exe's: `civ3_<name>`, for civ3/overrides.toml's `name`.
#define CIV3_NATIVE(convention, fn, name) CIV3_NATIVE_IN(civ3_, civ3, convention, fn, name)
#define CIV3_ADAPTER(name, fn) CIV3_ADAPTER_IN(civ3_, civ3, name, fn)
