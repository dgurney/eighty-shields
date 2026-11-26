// The platform's interface (platform/) still takes and gives guest
// addresses as 32-bit integers, until #487 moves it to host pointers on the
// native branch. These are the one conversion between them and the typed
// pointers hand-written code holds (#481): to_platform(p) is the address
// that a gaddr, a Code, a Vtable or a view points to, and
// from_platform<P>(a) and from_platform<V>(c, a) the pointer or view of an
// address that the platform gives back. Nothing else outside the backing
// directory sees an address as an integer.
#pragma once

#include "civ3/guest/view.h"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

template <class X> uint32_t to_platform(const X& p) {
	static_assert(detail::is_gaddr_v<X> || requires { typename X::Layout; } || requires { X::guest_word; } ||
	                  std::is_same_v<X, Vtable>,
	              "a pointer, a view, a Code or a Vtable");
	return detail::Backing::addr(p);
}
template <class P> P from_platform(uint32_t a) { return detail::Backing::word<P>(a); }

// civ3::platform_at's arguments (civ3/guest/hand_written.h): a pointer as
// to_platform gives it.
template <class T> decltype(auto) detail::platform_arg(T&& v) {
	using U = std::remove_cvref_t<T>;
	if constexpr (detail::is_gaddr_v<U> || requires { typename U::Layout; } || requires { U::guest_word; } ||
	              std::is_same_v<U, Vtable>)
		return detail::Backing::addr(v);
	else
		return std::forward<T>(v);
}
template <class V> V from_platform(const rc::Cpu& c, uint32_t a) { return detail::Backing::place<V>(c, a); }

} // namespace civ3
