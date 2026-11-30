// Named virtual methods: a view's method for a slot of its class's vtable.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/vtable.h"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3::detail {

template <uint32_t Slot, class Sig> struct Virtual;

template <uint32_t Slot, class R, class... P> struct Virtual<Slot, R(P...)> {
	static constexpr bool checked() {
		static_assert((dword_param<P> && ...), "a parameter is an integer, an enum, bool, a view or a guest word");
		static_assert(std::is_void_v<R> || dword_param<R>, "a result is void or what a parameter may be");
		return true;
	}

	// A virtual target the original loads before another method runs.
	using Target = NativeSlot*;
	static Target capture(const void* self) {
		static_assert(checked());
		static_assert(Slot % 4 == 0);
		return virtual_method(*static_cast<const Vtable*>(self), Slot);
	}
	static R invoke(Target target, const void* self, P... args) {
		const std::array<uintptr_t, sizeof...(P) + 1> values{reinterpret_cast<uintptr_t>(self), slot_value(args)...};
		[[maybe_unused]] const uintptr_t result = target(values);
		if constexpr (!std::is_void_v<R>) return slot_argument<R>(result);
	}
	static R call(const void* self, P... args) {
		return invoke(capture(self), self, args...);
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
	template <class... A> decltype(auto) name(A&&... a) const {                                       \
		return ::civ3::detail::dependent<::civ3::detail::Virtual<(slot), __VA_ARGS__>, A...>::type::call( \
			::civ3::detail::Backing::pointer(*this), std::forward<A>(a)...);                          \
	}

// Select a named method now, then invoke it on the receiver read at the call.
#define CIV3_CAPTURE_VIRTUAL(name, slot, ...)                                                    \
	template <class Self = void> auto name() const {                                             \
		const auto target = ::civ3::detail::dependent<::civ3::detail::Virtual<(slot), __VA_ARGS__>, Self>::type::capture( \
			::civ3::detail::Backing::pointer(*this));                                            \
		return [target](const auto& receiver, auto... args) {                                    \
			return ::civ3::detail::Virtual<(slot), __VA_ARGS__>::invoke(target, ::civ3::detail::Backing::pointer(receiver), args...); \
		};                                                                                       \
	}
