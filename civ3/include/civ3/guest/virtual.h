// Named virtual methods (#454): a view's method for a slot of its class's
// vtable, typed as a native function is, so that code calls
// `map.tile_xy(c, x, y)` rather than `call_virtual(c, map.addr,
// Map::tile_xy_slot, {x, y})`. In a view's body,
//
//   CIV3_VIRTUAL(tile_xy, tile_xy_slot, Tile(int32_t, int32_t))
//
// declares tile_xy(c, x, y), the call from c.esp, and tile_xy_at(c, depth,
// x, y), from `depth` bytes below it (as civ3::virtual_at, below the locals
// whose addresses the caller passes on). `this` is the view. The parameters
// and the result are what a native function's may be, and convert as its
// adapter converts them (civ3/guest/native.h); a result the original reads
// as al alone is bool or uint8_t. The slot is the vtable's byte offset,
// which the view's Slot enum names.
//
// On guest memory the call goes through the vtable the object holds, as
// civ3::virtual_at's: whatever the vtable reaches (a hand-written method, an
// HLE thunk, the tester's callbacks and their ANSWER_SITES) sees the same
// call. On the native build (#443) the methods dispatch through the C++
// classes that take the vtables' place.
#pragma once

#include "civ3/guest/native.h"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3::detail {

template <uint32_t Slot, class Sig> struct Virtual;

template <uint32_t Slot, class R, class... P> struct Virtual<Slot, R(P...)> {
	// Checked where a call is made, not where the view's body names the
	// method: a view's own methods take and give the view, which is
	// incomplete in its body.
	static constexpr bool checked() {
		static_assert((dword_param<P> && ...), "a parameter is an integer, an enum, bool, a view or a guest word");
		static_assert(std::is_void_v<R> || dword_param<R>, "a result is void or what a parameter may be");
		return true;
	}

	// A virtual target the original loads before another method runs.
	static auto capture(const rc::Cpu& c, uint32_t self) {
		static_assert(checked());
		const uint32_t target = rc::rd32(c.mem, rc::rd32(c.mem, self) + Slot);
		return [target](rc::Cpu& cpu, uint32_t depth, uint32_t receiver, P... args) -> R {
			cpu.ecx = receiver;
			[[maybe_unused]] const uint32_t result = call_indirect_at(cpu, depth, target, {to_guest(args)...});
			if constexpr (!std::is_void_v<R>) return from_guest<R>(cpu, result);
		};
	}

	static R call(rc::Cpu& c, uint32_t depth, uint32_t self, P... args) {
		static_assert(checked());
		[[maybe_unused]] const uint32_t r = virtual_at(c, depth, self, Slot, {to_guest(args)...});
		if constexpr (!std::is_void_v<R>) return from_guest<R>(c, r);
	}
};

// T, named so that it depends on A: a method's Virtual is instantiated
// where the method is called, when the views of its parameters are
// complete, not where the view that declares it is defined.
template <class T, class...> struct dependent {
	using type = T;
};

} // namespace civ3::detail

#define CIV3_VIRTUAL(name, slot, ...)                                                                 \
	template <class... A> decltype(auto) name(::rc::Cpu& c, A&&... a) const {                        \
		return ::civ3::detail::dependent<::civ3::detail::Virtual<(slot), __VA_ARGS__>, A...>::type::call( \
			c, 0, ::civ3::detail::Backing::addr(*this), std::forward<A>(a)...);                         \
	}                                                                                                 \
	template <class... A> decltype(auto) CIV3_CAT(name, _at)(::rc::Cpu & c, uint32_t depth, A && ... a) const { \
		return ::civ3::detail::dependent<::civ3::detail::Virtual<(slot), __VA_ARGS__>, A...>::type::call( \
			c, depth, ::civ3::detail::Backing::addr(*this), std::forward<A>(a)...);                     \
	}

// Select a named method now, then invoke it on the receiver read at the call.
#define CIV3_CAPTURE_VIRTUAL(name, slot, ...)                                                    \
	template <class Self = void> auto name(const ::rc::Cpu& c) const {                           \
		const auto target = ::civ3::detail::dependent<::civ3::detail::Virtual<(slot), __VA_ARGS__>, Self>::type::capture( \
			c, ::civ3::detail::Backing::addr(*this));                                               \
		return [target](::rc::Cpu& cpu, uint32_t depth, const auto& receiver, auto... args) {     \
			return target(cpu, depth, ::civ3::detail::Backing::addr(receiver), args...);                                  \
		};                                                                                      \
	}
